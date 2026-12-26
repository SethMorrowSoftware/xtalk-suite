/*
 * avr-uno-pty - an Arduino Uno with no Arduino: runs a sketch built for one on simavr's
 * ATmega328P and joins its serial port to a pseudo terminal, so that a test can open
 * the "board" by a name, as it would open /dev/ttyACM0.
 *
 * As on an Uno, opening the port restarts the sketch, and it starts a second later. On
 * the board the DTR line restarts it and its loader waits about that long for an
 * upload; here the restart is the pseudo terminal being opened, which is the same
 * moment. Pins A0 and A1 are held at two fixed voltages, so the sketch's readings are
 * the same on every run.
 *
 *   avr-uno-pty <sketch.elf> <link>
 *
 * The pseudo terminal's name is linked at <link>, and "ready" is printed once it is.
 * It runs until it is killed.
 *
 * WHAT THIS IS NOT. It is an emulated processor and an emulated UART behind a pseudo
 * terminal: no USB, no wire, no real speed and no real board. It proves that the
 * sketch, as compiled for an Uno, says what it should. (serialxt's CLAUDE.md, rule 6.)
 *
 * A test tool only: built where the test runs, linked there against simavr (which is
 * GPL), and never shipped.
 */
#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <pty.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <termios.h>
#include <time.h>
#include <unistd.h>

#include <simavr/avr_adc.h>
#include <simavr/avr_uart.h>
#include <simavr/sim_avr.h>
#include <simavr/sim_elf.h>

#define UNO_HZ 16000000UL
#define SLICE_CYCLES (UNO_HZ / 1000) /* a millisecond of the board's time */
#define LOADER_SECONDS 1.0           /* from the port opening to the sketch starting */
#define LIGHT_MILLIVOLTS 1466        /* pin A0: analogRead gives about 300 */
#define TEMP_MILLIVOLTS 715          /* pin A1: a TMP36 at about 21 degrees */

static int g_master = -1; /* our end of the pseudo terminal */
static int g_open = 0;    /* somebody has the other end open */
static int g_room = 1;    /* the UART can take a byte */

static void uart_says(struct avr_irq_t *irq, uint32_t value, void *param)
{
    unsigned char byte = (unsigned char)value;
    (void)irq;
    (void)param;
    /* what a board says to nobody is lost, as on a wire */
    if (g_open && write(g_master, &byte, 1) < 0) return;
}

static void uart_has_room(struct avr_irq_t *irq, uint32_t value, void *param)
{
    (void)irq;
    (void)value;
    (void)param;
    g_room = 1;
}

static void uart_is_full(struct avr_irq_t *irq, uint32_t value, void *param)
{
    (void)irq;
    (void)value;
    (void)param;
    g_room = 0;
}

static double now_seconds(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (double)t.tv_sec + (double)t.tv_nsec / 1e9;
}

/* simavr prints what the UART says on the console unless told not to, and a restart
 * puts that back */
static void quiet_uart(avr_t *avr)
{
    uint32_t flags = 0;
    avr_ioctl(avr, AVR_IOCTL_UART_GET_FLAGS('0'), &flags);
    flags &= ~(uint32_t)AVR_UART_FLAG_STDIO;
    avr_ioctl(avr, AVR_IOCTL_UART_SET_FLAGS('0'), &flags);
}

static void hold_pins(avr_t *avr)
{
    avr_irq_t *adc = avr_io_getirq(avr, AVR_IOCTL_ADC_GETIRQ, ADC_IRQ_ADC0);
    if (!adc) return;
    avr_raise_irq(adc + 0, LIGHT_MILLIVOLTS);
    avr_raise_irq(adc + 1, TEMP_MILLIVOLTS);
}

int main(int argc, char **argv)
{
    elf_firmware_t firmware;
    avr_t *avr;
    avr_irq_t *to_board;
    char name[256];
    int slave = -1;
    struct termios raw;
    double started, board_seconds;
    double starts_at = 0; /* when the sketch starts after a restart; 0 while it runs */
    avr_cycle_count_t first_cycle;

    if (argc != 3) {
        fprintf(stderr, "usage: avr-uno-pty <sketch.elf> <link>\n");
        return 2;
    }
    memset(&firmware, 0, sizeof firmware);
    if (elf_read_firmware(argv[1], &firmware) != 0) {
        fprintf(stderr, "avr-uno-pty: cannot read %s\n", argv[1]);
        return 2;
    }
    avr = avr_make_mcu_by_name("atmega328p");
    if (!avr) {
        fprintf(stderr, "avr-uno-pty: this simavr has no atmega328p\n");
        return 2;
    }
    avr_init(avr);
    firmware.frequency = UNO_HZ;
    avr_load_firmware(avr, &firmware);
    avr->frequency = UNO_HZ;
    avr->vcc = 5000;
    avr->avcc = 5000;
    avr->aref = 5000;
    avr->log = LOG_ERROR;
    quiet_uart(avr);
    to_board = avr_io_getirq(avr, AVR_IOCTL_UART_GETIRQ('0'), UART_IRQ_INPUT);
    avr_irq_register_notify(avr_io_getirq(avr, AVR_IOCTL_UART_GETIRQ('0'), UART_IRQ_OUTPUT), uart_says, NULL);
    avr_irq_register_notify(avr_io_getirq(avr, AVR_IOCTL_UART_GETIRQ('0'), UART_IRQ_OUT_XON), uart_has_room, NULL);
    avr_irq_register_notify(avr_io_getirq(avr, AVR_IOCTL_UART_GETIRQ('0'), UART_IRQ_OUT_XOFF), uart_is_full, NULL);
    hold_pins(avr);

    if (openpty(&g_master, &slave, name, NULL, NULL) != 0) {
        fprintf(stderr, "avr-uno-pty: no pseudo terminal: %s\n", strerror(errno));
        return 2;
    }
    if (tcgetattr(slave, &raw) == 0) {
        cfmakeraw(&raw);
        tcsetattr(slave, TCSANOW, &raw);
    }
    /* Once the other end has been opened and closed one time, the system says "hung
     * up" on ours whenever nobody has it open, and stops saying so when somebody
     * does. That is how the board knows its port was opened. */
    close(slave);
    fcntl(g_master, F_SETFL, fcntl(g_master, F_GETFL) | O_NONBLOCK);
    unlink(argv[2]);
    if (symlink(name, argv[2]) != 0) {
        fprintf(stderr, "avr-uno-pty: cannot link %s: %s\n", argv[2], strerror(errno));
        return 2;
    }
    printf("ready %s\n", name);
    fflush(stdout);

    started = now_seconds();
    first_cycle = avr->cycle;
    for (;;) {
        struct pollfd seen;
        unsigned char byte;
        int open_now;
        if (starts_at == 0) {
            avr_cycle_count_t until = avr->cycle + SLICE_CYCLES;
            while (avr->cycle < until) {
                int state = avr_run(avr);
                if (state == cpu_Done || state == cpu_Crashed) {
                    fprintf(stderr, "avr-uno-pty: the sketch stopped (state %d)\n", state);
                    return 1;
                }
            }
        }
        seen.fd = g_master;
        seen.events = POLLIN;
        seen.revents = 0;
        if (poll(&seen, 1, 0) < 0) seen.revents = 0;
        open_now = (seen.revents & POLLHUP) == 0;
        if (open_now && !g_open) {
            /* the port was opened: the board restarts, as an Uno does, and its
             * sketch starts when the loader has waited */
            starts_at = now_seconds() + LOADER_SECONDS;
        }
        g_open = open_now;
        if (starts_at != 0) {
            struct timespec nap = {0, 1000000L};
            /* what reaches a board whose sketch is not running is lost */
            if (seen.revents & POLLIN) (void)!read(g_master, &byte, 1);
            if (now_seconds() < starts_at) {
                nanosleep(&nap, NULL);
                continue;
            }
            starts_at = 0;
            avr_reset(avr);
            quiet_uart(avr);
            hold_pins(avr);
            g_room = 1;
            started = now_seconds();
            first_cycle = avr->cycle;
            continue;
        }
        if (g_open && g_room && (seen.revents & POLLIN)) {
            /* a byte each millisecond: about 9600 baud */
            if (read(g_master, &byte, 1) == 1) avr_raise_irq(to_board, byte);
        }
        /* keep the board's clock from running ahead of the real one */
        board_seconds = (double)(avr->cycle - first_cycle) / (double)UNO_HZ;
        if (board_seconds > now_seconds() - started + 0.001) {
            struct timespec nap;
            double ahead = board_seconds - (now_seconds() - started);
            nap.tv_sec = 0;
            nap.tv_nsec = (long)(ahead * 1e9);
            if (nap.tv_nsec > 20000000L) nap.tv_nsec = 20000000L;
            nanosleep(&nap, NULL);
        }
    }
}
