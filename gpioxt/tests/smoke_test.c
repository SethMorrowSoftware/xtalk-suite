/*
 * smoke_test.c - the runtime test of the gpioxt shim.
 *
 * Links against the gpioxt library and drives it through the same C entry
 * points the LCB binding calls. Nearly all of it runs on the SIMULATOR,
 * which is the same argument checks, the same line bookkeeping and the same
 * event queue as hardware, with this file playing the outside world. So it
 * gives the same answer on a laptop, in a container, on a CI runner and on
 * Windows and macOS, where the simulator is the whole library. It proves
 * what a compile cannot: that a pin reads what is put on it and what its
 * pull makes of it, that a watched pin's changes become events in order
 * with their times, that debounce swallows a bounce and a watchdog fires on
 * silence, that PWM, servo and pulse settings arrive whole, that I2C
 * registers and SPI transfers carry their bytes, that every bad argument is
 * refused with a sentence, and that a stale handle is harmless.
 *
 * The last section meets HARDWARE when the environment names some:
 *   GPIOXT_TEST_CHIP=<n>        open /dev/gpiochip<n>, read its name and lines
 *   GPIOXT_TEST_SIM_DIR=<path>  that chip is the kernel's gpio-sim: <path> is
 *                               its sysfs folder (holding sim_gpio<N>/pull
 *                               and sim_gpio<N>/value), and lines 0 and 1
 *                               are driven and read through the kernel
 *   GPIOXT_TEST_I2C=<bus>:<addr>  an i2c-stub device: registers round-trip
 * Without them the section says what it skipped; on a build with no
 * hardware it checks that each open is refused with the sentence.
 *
 * EVERY export of src/gpio_shim.c is called here:
 * tools/check-shim-coverage.py refuses an export this file never calls.
 *
 * Enable with -DGPIOXT_BUILD_TESTS=ON, then run `ctest` (or the binary).
 */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#if defined(_WIN32)
    #include <windows.h>
    static void sleep_ms(int ms) { Sleep((DWORD)ms); }
#else
    #include <time.h>
    static void sleep_ms(int ms)
    {
        struct timespec t;
        t.tv_sec = ms / 1000;
        t.tv_nsec = (long)(ms % 1000) * 1000000L;
        nanosleep(&t, NULL);
    }
#endif

#include "gpx_exports.h"

static int g_checks = 0;
static int g_failures = 0;

#define CHECK(condition) \
    do { \
        g_checks++; \
        if (!(condition)) { \
            g_failures++; \
            printf("FAIL line %d: %s   (last error: %s)\n", __LINE__, #condition, gpx_last_error()); \
        } \
    } while (0)

/* A refusal: the call's "no" value, and a sentence saying why. */
#define REFUSED(call, no) \
    do { \
        CHECK((call) == (no)); \
        CHECK(gpx_text_length(gpx_last_error()) > 0); \
    } while (0)

static int text_is(const char *got, const char *want) { return got != NULL && strcmp(got, want) == 0; }

static void test_library(void)
{
    const char *version;
    CHECK(gpx_abi_version() == 1);
    version = gpx_library_version();
    CHECK(strncmp(version, "gpioxt ABI 1; ", 14) == 0);
    CHECK(gpx_text_length(version) == (int)strlen(version));
    CHECK(gpx_text_length(NULL) == 0);
    CHECK(gpx_has_hardware() == 0 || gpx_has_hardware() == 1);
    if (gpx_has_hardware()) CHECK(strstr(version, "lg 0.2.2") != NULL);
    else CHECK(strstr(version, "simulator only") != NULL);
    CHECK(gpx_open_count() == 0);
}

static void test_pins(void)
{
    int chip = gpx_chip_open_sim(28);
    CHECK(chip > 0);
    CHECK(gpx_is_valid(chip) == 1);
    CHECK(gpx_kind(chip) == 1);
    CHECK(gpx_is_sim(chip) == 1);
    CHECK(gpx_open_count() == 1);
    CHECK(gpx_chip_lines(chip) == 28);
    CHECK(text_is(gpx_chip_text(chip, 0), "gpiochip-sim"));
    CHECK(text_is(gpx_chip_text(chip, 1), "gpioxt simulator"));
    CHECK(text_is(gpx_line_text(chip, 17, 0), "SIM17"));
    CHECK(text_is(gpx_line_text(chip, 17, 1), ""));
    CHECK(gpx_line_mode(chip, 17) == 0);

    /* nothing is read or written before it is claimed */
    REFUSED(gpx_read(chip, 17), -1);
    REFUSED(gpx_write(chip, 17, 1), 0);
    REFUSED(gpx_release(chip, 17), 0);

    /* an output drives, and reads back what it drives */
    CHECK(gpx_claim_output(chip, 17, 1) == 1);
    CHECK(gpx_line_mode(chip, 17) == 2);
    CHECK(text_is(gpx_line_text(chip, 17, 1), "gpioxt"));
    CHECK(gpx_read(chip, 17) == 1);
    CHECK(gpx_sim_value(chip, 17, 0) == 1.0);
    CHECK(gpx_write(chip, 17, 0) == 1);
    CHECK(gpx_read(chip, 17) == 0);
    CHECK(gpx_sim_value(chip, 17, 0) == 0.0);
    CHECK(gpx_write(chip, 17, 7) == 1); /* any non-zero is high */
    CHECK(gpx_sim_value(chip, 17, 0) == 1.0);
    /* the outside world cannot move an output */
    CHECK(gpx_sim_drive(chip, 17, 0) == 1);
    CHECK(gpx_read(chip, 17) == 1);
    CHECK(gpx_sim_drive(chip, 17, -1) == 1);

    /* an input reads its pull until something drives it */
    CHECK(gpx_claim_input(chip, 4, 1) == 1);
    CHECK(gpx_line_mode(chip, 4) == 1);
    CHECK(gpx_read(chip, 4) == 1);
    CHECK(gpx_sim_drive(chip, 4, 0) == 1);
    CHECK(gpx_read(chip, 4) == 0);
    CHECK(gpx_sim_drive(chip, 4, -1) == 1);
    CHECK(gpx_read(chip, 4) == 1);
    CHECK(gpx_claim_input(chip, 5, 2) == 1);
    CHECK(gpx_read(chip, 5) == 0);
    CHECK(gpx_sim_drive(chip, 5, 1) == 1);
    CHECK(gpx_read(chip, 5) == 1);
    CHECK(gpx_claim_input(chip, 6, 0) == 1);
    CHECK(gpx_read(chip, 6) == 0);
    REFUSED(gpx_write(chip, 4, 1), 0); /* an input is not written */
    CHECK(gpx_event_count(chip) == 0); /* a plain input queues nothing */

    /* a line is re-claimed in place */
    CHECK(gpx_claim_output(chip, 4, 0) == 1);
    CHECK(gpx_line_mode(chip, 4) == 2);
    CHECK(gpx_release(chip, 4) == 1);
    CHECK(gpx_line_mode(chip, 4) == 0);
    CHECK(gpx_sim_value(chip, 4, 0) == -1.0);

    /* bad arguments */
    REFUSED(gpx_claim_input(chip, 28, 0), 0);
    REFUSED(gpx_claim_input(chip, -1, 0), 0);
    REFUSED(gpx_claim_input(chip, 3, 3), 0);
    REFUSED(gpx_claim_input(chip, 3, -1), 0);
    REFUSED(gpx_claim_output(chip, 99, 0), 0);
    REFUSED(gpx_claim_alert(chip, 3, 0, 0), 0);
    REFUSED(gpx_claim_alert(chip, 3, 4, 0), 0);
    REFUSED(gpx_claim_alert(chip, 3, 1, 9), 0);
    REFUSED(gpx_claim_alert(chip, 300, 1, 0), 0);
    REFUSED(gpx_line_mode(chip, 28), -1);
    REFUSED(gpx_read(chip, 28), -1);
    REFUSED(gpx_sim_drive(chip, 3, 2), 0);
    REFUSED(gpx_sim_drive(chip, 28, 1), 0);
    REFUSED(gpx_sim_value(chip, 3, 99), -1.0);
    REFUSED(gpx_sim_value(chip, 28, 0), -1.0);
    CHECK(text_is(gpx_line_text(chip, 28, 0), ""));
    /* a success clears the last error */
    CHECK(gpx_claim_input(chip, 3, 0) == 1);
    CHECK(gpx_text_length(gpx_last_error()) == 0);

    gpx_close(chip);
    CHECK(gpx_is_valid(chip) == 0);
    CHECK(gpx_open_count() == 0);
    REFUSED(gpx_chip_open_sim(0), 0);
    REFUSED(gpx_chip_open_sim(257), 0);
}

static void test_events(void)
{
    int chip = gpx_chip_open_sim(8);
    int i;
    CHECK(chip > 0);
    CHECK(gpx_event_next(chip) == 0);
    CHECK(gpx_event_gpio(chip) == -1);
    CHECK(gpx_event_level(chip) == -1);
    CHECK(gpx_event_time(chip) == 0.0);

    /* both edges, pulled up: a button to ground */
    CHECK(gpx_claim_alert(chip, 2, 3, 1) == 1);
    CHECK(gpx_line_mode(chip, 2) == 3);
    CHECK(gpx_read(chip, 2) == 1);
    CHECK(gpx_sim_advance(chip, 1000000.0) == 1);
    CHECK(gpx_sim_drive(chip, 2, 0) == 1); /* pressed */
    CHECK(gpx_sim_advance(chip, 250000.0) == 1);
    CHECK(gpx_sim_drive(chip, 2, 0) == 1); /* still pressed: not a change */
    CHECK(gpx_sim_drive(chip, 2, -1) == 1); /* let go: the pull lifts it */
    CHECK(gpx_event_count(chip) == 2);
    CHECK(gpx_event_next(chip) == 1);
    CHECK(gpx_event_gpio(chip) == 2);
    CHECK(gpx_event_level(chip) == 0);
    CHECK(gpx_event_time(chip) == 1.0);
    CHECK(gpx_event_next(chip) == 1);
    CHECK(gpx_event_level(chip) == 1);
    CHECK(gpx_event_time(chip) == 1.25);
    CHECK(gpx_event_next(chip) == 0);
    CHECK(gpx_event_gpio(chip) == -1); /* no current event once the queue is empty */
    CHECK(gpx_sim_value(chip, 0, 8) == 1250000.0);

    /* one edge only */
    CHECK(gpx_claim_alert(chip, 3, 1, 2) == 1); /* rising */
    CHECK(gpx_claim_alert(chip, 4, 2, 2) == 1); /* falling */
    CHECK(gpx_sim_drive(chip, 3, 1) == 1);
    CHECK(gpx_sim_drive(chip, 4, 1) == 1);
    CHECK(gpx_sim_drive(chip, 3, 0) == 1);
    CHECK(gpx_sim_drive(chip, 4, 0) == 1);
    CHECK(gpx_event_count(chip) == 2);
    CHECK(gpx_event_next(chip) == 1);
    CHECK(gpx_event_gpio(chip) == 3 && gpx_event_level(chip) == 1);
    CHECK(gpx_event_next(chip) == 1);
    CHECK(gpx_event_gpio(chip) == 4 && gpx_event_level(chip) == 0);

    /* debounce: a level must hold before it counts */
    REFUSED(gpx_set_debounce(chip, 0, 1000), 0);        /* not watched */
    REFUSED(gpx_set_debounce(chip, 2, -1), 0);
    REFUSED(gpx_set_debounce(chip, 2, 5000001), 0);
    REFUSED(gpx_set_debounce(chip, 9, 1000), 0);
    CHECK(gpx_set_debounce(chip, 2, 10000) == 1);
    CHECK(gpx_sim_drive(chip, 2, 0) == 1);
    CHECK(gpx_event_count(chip) == 0);                  /* not yet */
    CHECK(gpx_sim_advance(chip, 4000.0) == 1);
    CHECK(gpx_sim_drive(chip, 2, 1) == 1);              /* it bounced back */
    CHECK(gpx_sim_advance(chip, 20000.0) == 1);
    CHECK(gpx_event_count(chip) == 0);                  /* a bounce is nothing */
    CHECK(gpx_sim_drive(chip, 2, 0) == 1);
    CHECK(gpx_sim_advance(chip, 9999.0) == 1);
    CHECK(gpx_event_count(chip) == 0);
    CHECK(gpx_sim_advance(chip, 50000.0) == 1);
    CHECK(gpx_event_count(chip) == 1);
    CHECK(gpx_event_next(chip) == 1);
    CHECK(gpx_event_gpio(chip) == 2 && gpx_event_level(chip) == 0);
    /* its time is when it had held for the debounce, not when the clock was read */
    CHECK(gpx_event_time(chip) > 1.2839 && gpx_event_time(chip) < 1.2841);
    CHECK(gpx_read(chip, 2) == 0);
    CHECK(gpx_set_debounce(chip, 2, 0) == 1);
    CHECK(gpx_sim_drive(chip, 2, 1) == 1);
    CHECK(gpx_event_count(chip) == 1);                  /* at once again */
    CHECK(gpx_event_next(chip) == 1);

    /* watchdog: silence is an event of level 2, again and again */
    REFUSED(gpx_set_watchdog(chip, 0, 1000), 0);
    REFUSED(gpx_set_watchdog(chip, 2, -5), 0);
    REFUSED(gpx_set_watchdog(chip, 2, 300000001), 0);
    CHECK(gpx_set_watchdog(chip, 2, 100000) == 1);
    CHECK(gpx_sim_advance(chip, 99000.0) == 1);
    CHECK(gpx_event_count(chip) == 0);
    CHECK(gpx_sim_advance(chip, 1000.0) == 1);
    CHECK(gpx_event_count(chip) == 1);
    CHECK(gpx_event_next(chip) == 1);
    CHECK(gpx_event_gpio(chip) == 2 && gpx_event_level(chip) == 2);
    CHECK(gpx_sim_advance(chip, 250000.0) == 1);
    CHECK(gpx_event_count(chip) == 2);                  /* two more periods of silence */
    CHECK(gpx_event_next(chip) == 1 && gpx_event_next(chip) == 1);
    CHECK(gpx_sim_drive(chip, 2, 0) == 1);              /* a change restarts it */
    CHECK(gpx_sim_advance(chip, 60000.0) == 1);
    CHECK(gpx_event_count(chip) == 1);
    CHECK(gpx_event_next(chip) == 1 && gpx_event_level(chip) == 0);
    CHECK(gpx_set_watchdog(chip, 2, 0) == 1);
    CHECK(gpx_sim_advance(chip, 10000000.0) == 1);
    CHECK(gpx_event_count(chip) == 0);
    REFUSED(gpx_sim_advance(chip, -1.0), 0);
    REFUSED(gpx_sim_advance(chip, 1e12), 0);

    /* a released line is silent */
    CHECK(gpx_release(chip, 2) == 1);
    CHECK(gpx_sim_drive(chip, 2, 1) == 1);
    CHECK(gpx_sim_drive(chip, 2, 0) == 1);
    CHECK(gpx_event_count(chip) == 0);

    /* a flood keeps the newest 10000 and counts the rest */
    CHECK(gpx_claim_alert(chip, 7, 3, 0) == 1);
    CHECK(gpx_events_dropped(chip) == 0.0);
    for (i = 0; i < 10100; i++) gpx_sim_drive(chip, 7, (i + 1) & 1);
    CHECK(gpx_event_count(chip) == 10000);
    CHECK(gpx_events_dropped(chip) == 100.0);
    CHECK(gpx_event_next(chip) == 1);
    CHECK(gpx_event_gpio(chip) == 7 && gpx_event_level(chip) == 1); /* the 101st change went high */
    for (i = 0; i < 9999; i++) gpx_event_next(chip);
    CHECK(gpx_event_count(chip) == 0);
    CHECK(gpx_event_level(chip) == 0); /* the last one */

    gpx_close(chip);
    CHECK(gpx_event_count(chip) == 0);
    CHECK(gpx_events_dropped(chip) == 0.0);
}

static void test_outputs(void)
{
    int chip = gpx_chip_open_sim(8);
    CHECK(chip > 0);
    REFUSED(gpx_pwm(chip, 1, 100.0, 50.0), 0); /* not an output yet */
    REFUSED(gpx_servo(chip, 1, 1500), 0);
    REFUSED(gpx_pulse(chip, 1, 100, 100, 0), 0);
    REFUSED(gpx_tx_stop(chip, 1), 0);
    CHECK(gpx_tx_busy(chip, 1) == 0);
    CHECK(gpx_claim_output(chip, 1, 0) == 1);
    CHECK(gpx_tx_busy(chip, 1) == 0);
    CHECK(gpx_sim_value(chip, 1, 1) == 0.0);

    CHECK(gpx_pwm(chip, 1, 1000.0, 25.5) == 1);
    CHECK(gpx_tx_busy(chip, 1) == 1);
    CHECK(gpx_sim_value(chip, 1, 1) == 1.0);
    CHECK(gpx_sim_value(chip, 1, 2) == 1000.0);
    CHECK(gpx_sim_value(chip, 1, 3) == 25.5);
    CHECK(gpx_sim_value(chip, 1, 4) == 0.0);
    REFUSED(gpx_pwm(chip, 1, 0.05, 50.0), 0);
    REFUSED(gpx_pwm(chip, 1, 10001.0, 50.0), 0);
    REFUSED(gpx_pwm(chip, 1, 100.0, -1.0), 0);
    REFUSED(gpx_pwm(chip, 1, 100.0, 100.5), 0);
    CHECK(gpx_sim_value(chip, 1, 2) == 1000.0); /* a refusal changes nothing */

    CHECK(gpx_servo(chip, 1, 1500) == 1);
    CHECK(gpx_sim_value(chip, 1, 1) == 2.0);
    CHECK(gpx_sim_value(chip, 1, 4) == 1500.0);
    CHECK(gpx_sim_value(chip, 1, 2) == 0.0);
    REFUSED(gpx_servo(chip, 1, 499), 0);
    REFUSED(gpx_servo(chip, 1, 2501), 0);

    CHECK(gpx_pulse(chip, 1, 200, 800, 0) == 1);
    CHECK(gpx_sim_value(chip, 1, 1) == 3.0);
    CHECK(gpx_sim_value(chip, 1, 5) == 200.0);
    CHECK(gpx_sim_value(chip, 1, 6) == 800.0);
    CHECK(gpx_sim_value(chip, 1, 7) == 0.0);
    CHECK(gpx_sim_advance(chip, 1e7) == 1);
    CHECK(gpx_tx_busy(chip, 1) == 1); /* until stopped */
    REFUSED(gpx_pulse(chip, 1, 0, 100, 1), 0);
    REFUSED(gpx_pulse(chip, 1, 100, 0, 1), 0);
    REFUSED(gpx_pulse(chip, 1, 100, 100, -1), 0);
    REFUSED(gpx_pulse(chip, 1, 100, 100, 1000001), 0);
    REFUSED(gpx_pulse(chip, 1, 60000001, 100, 1), 0);

    /* a counted train ends by itself when its time has passed */
    CHECK(gpx_pulse(chip, 1, 200, 800, 5) == 1);
    CHECK(gpx_sim_value(chip, 1, 7) == 5.0);
    CHECK(gpx_sim_advance(chip, 4999.0) == 1);
    CHECK(gpx_tx_busy(chip, 1) == 1);
    CHECK(gpx_sim_advance(chip, 1.0) == 1);
    CHECK(gpx_tx_busy(chip, 1) == 0);

    /* stop, and a plain write, both end what was running */
    CHECK(gpx_pwm(chip, 1, 50.0, 10.0) == 1);
    CHECK(gpx_tx_stop(chip, 1) == 1);
    CHECK(gpx_tx_busy(chip, 1) == 0);
    CHECK(gpx_tx_stop(chip, 1) == 1); /* stopping nothing is fine */
    CHECK(gpx_pwm(chip, 1, 50.0, 10.0) == 1);
    CHECK(gpx_write(chip, 1, 1) == 1);
    CHECK(gpx_tx_busy(chip, 1) == 0);
    CHECK(gpx_read(chip, 1) == 1);
    /* a release ends it too */
    CHECK(gpx_servo(chip, 1, 2000) == 1);
    CHECK(gpx_release(chip, 1) == 1);
    CHECK(gpx_tx_busy(chip, 1) == 0);
    CHECK(gpx_sim_value(chip, 1, 1) == 0.0);
    gpx_close(chip);
}

static void test_i2c(void)
{
    unsigned char out[40];
    const unsigned char *in;
    int i, dev = gpx_i2c_open_sim(0x48);
    CHECK(dev > 0);
    CHECK(gpx_kind(dev) == 2);
    CHECK(gpx_is_sim(dev) == 1);
    REFUSED(gpx_i2c_open_sim(-1), 0);
    REFUSED(gpx_i2c_open_sim(128), 0);

    CHECK(gpx_i2c_read_byte(dev, 0x10) == 0);
    CHECK(gpx_i2c_write_byte(dev, 0x10, 0xA5) == 1);
    CHECK(gpx_i2c_read_byte(dev, 0x10) == 0xA5);
    CHECK(gpx_i2c_write_word(dev, 0x20, 0xBEEF) == 1);
    CHECK(gpx_i2c_read_word(dev, 0x20) == 0xBEEF);
    CHECK(gpx_i2c_read_byte(dev, 0x20) == 0xEF); /* low byte first */
    CHECK(gpx_i2c_read_byte(dev, 0x21) == 0xBE);
    REFUSED(gpx_i2c_read_byte(dev, 256), -1);
    REFUSED(gpx_i2c_read_byte(dev, -1), -1);
    REFUSED(gpx_i2c_write_byte(dev, 0, 256), 0);
    REFUSED(gpx_i2c_write_byte(dev, 0, -1), 0);
    REFUSED(gpx_i2c_read_word(dev, 300), -1);
    REFUSED(gpx_i2c_write_word(dev, 0, 65536), 0);

    /* a block to a register, and back */
    for (i = 0; i < 40; i++) out[i] = (unsigned char)(i * 7 + 1);
    CHECK(gpx_i2c_write(dev, 0x40, out, 32) == 1);
    CHECK(gpx_i2c_read(dev, 0x40, 32) == 32);
    CHECK(gpx_bytes_length() == 32);
    in = gpx_bytes();
    CHECK(memcmp(in, out, 32) == 0);
    REFUSED(gpx_i2c_write(dev, 0x40, out, 33), 0);
    REFUSED(gpx_i2c_write(dev, 0x40, out, 0), 0);
    REFUSED(gpx_i2c_write(dev, 0x40, NULL, 4), 0);
    REFUSED(gpx_i2c_write(dev, -2, out, 4), 0);
    REFUSED(gpx_i2c_read(dev, 0x40, 33), -1);
    CHECK(gpx_bytes_length() == 0); /* a refused read leaves no bytes */
    REFUSED(gpx_i2c_read(dev, 0x40, 0), -1);
    REFUSED(gpx_i2c_read(dev, -2, 4), -1);
    REFUSED(gpx_i2c_read(dev, 256, 4), -1);

    /* straight to the device: the first byte is where to go on from */
    out[0] = 0x80;
    CHECK(gpx_i2c_write(dev, -1, out, 5) == 1); /* registers 0x80..0x83 = out[1..4] */
    CHECK(gpx_i2c_read_byte(dev, 0x80) == out[1]);
    CHECK(gpx_i2c_read_byte(dev, 0x83) == out[4]);
    CHECK(gpx_i2c_write(dev, -1, out, 1) == 1); /* only the pointer */
    CHECK(gpx_i2c_read(dev, -1, 2) == 2);
    in = gpx_bytes();
    CHECK(in[0] == out[1] && in[1] == out[2]);
    CHECK(gpx_i2c_read(dev, -1, 2) == 2);       /* and it goes on from there */
    in = gpx_bytes();
    CHECK(in[0] == out[3] && in[1] == out[4]);
    CHECK(gpx_i2c_read(dev, -1, 600) == 600);   /* a long read wraps round the 256 */
    CHECK(gpx_bytes_length() == 600);
    REFUSED(gpx_i2c_read(dev, -1, 65537), -1);

    /* the wrong kind of handle */
    REFUSED(gpx_read(dev, 0), -1);
    REFUSED(gpx_chip_lines(dev), 0);
    REFUSED(gpx_spi_transfer(dev, out, 4), -1);
    gpx_close(dev);
    REFUSED(gpx_i2c_read_byte(dev, 0), -1);
    REFUSED(gpx_i2c_write_byte(dev, 0, 1), 0);
    REFUSED(gpx_i2c_read(dev, 0, 1), -1);
}

static void test_spi(void)
{
    unsigned char out[300];
    const unsigned char *in;
    int i, dev = gpx_spi_open_sim();
    CHECK(dev > 0);
    CHECK(gpx_kind(dev) == 3);
    for (i = 0; i < 300; i++) out[i] = (unsigned char)(255 - (i & 0xff));
    CHECK(gpx_spi_transfer(dev, out, 300) == 300);
    CHECK(gpx_bytes_length() == 300);
    in = gpx_bytes();
    CHECK(memcmp(in, out, 300) == 0);
    /* the bytes of the last read, sent straight back: the buffer is copied first */
    CHECK(gpx_spi_transfer(dev, gpx_bytes(), 300) == 300);
    CHECK(memcmp(gpx_bytes(), out, 300) == 0);
    REFUSED(gpx_spi_transfer(dev, out, 0), -1);
    CHECK(gpx_bytes_length() == 0);
    REFUSED(gpx_spi_transfer(dev, out, 65537), -1);
    REFUSED(gpx_spi_transfer(dev, NULL, 4), -1);
    REFUSED(gpx_i2c_read_byte(dev, 0), -1); /* not an I2C device */
    gpx_close(dev);
    REFUSED(gpx_spi_transfer(dev, out, 4), -1);
}

static void test_handles(void)
{
    int handles[70];
    int i, opened = 0, chip, again;
    /* a stale handle is harmless everywhere */
    chip = gpx_chip_open_sim(4);
    CHECK(gpx_claim_output(chip, 0, 1) == 1);
    gpx_close(chip);
    gpx_close(chip); /* twice */
    again = gpx_chip_open_sim(4);
    CHECK(again > 0 && again != chip); /* the slot is reused, the handle is not */
    CHECK(gpx_is_valid(chip) == 0);
    CHECK(gpx_kind(chip) == 0);
    CHECK(gpx_is_sim(chip) == 0);
    CHECK(gpx_line_mode(again, 0) == 0); /* and it is a fresh chip */
    REFUSED(gpx_claim_input(chip, 0, 0), 0);
    REFUSED(gpx_claim_output(chip, 0, 0), 0);
    REFUSED(gpx_claim_alert(chip, 0, 3, 0), 0);
    REFUSED(gpx_release(chip, 0), 0);
    REFUSED(gpx_read(chip, 0), -1);
    REFUSED(gpx_write(chip, 0, 1), 0);
    REFUSED(gpx_set_debounce(chip, 0, 1), 0);
    REFUSED(gpx_set_watchdog(chip, 0, 1), 0);
    REFUSED(gpx_pwm(chip, 0, 100.0, 50.0), 0);
    REFUSED(gpx_servo(chip, 0, 1500), 0);
    REFUSED(gpx_pulse(chip, 0, 1, 1, 1), 0);
    REFUSED(gpx_tx_stop(chip, 0), 0);
    REFUSED(gpx_sim_drive(chip, 0, 1), 0);
    REFUSED(gpx_sim_advance(chip, 1.0), 0);
    REFUSED(gpx_sim_value(chip, 0, 0), -1.0);
    CHECK(gpx_tx_busy(chip, 0) == 0);
    CHECK(gpx_chip_lines(chip) == 0);
    CHECK(text_is(gpx_chip_text(chip, 0), ""));
    CHECK(text_is(gpx_line_text(chip, 0, 0), ""));
    CHECK(gpx_event_next(chip) == 0);
    CHECK(gpx_is_valid(0) == 0);
    CHECK(gpx_is_valid(-5) == 0);
    CHECK(gpx_is_valid(0x7fffffff) == 0);
    gpx_close(0);
    gpx_close(-1);
    gpx_close(again);

    /* 64 at once, of any kind; the 65th is refused, and closing one frees a place */
    for (i = 0; i < 70; i++) {
        int h = (i % 3 == 0) ? gpx_chip_open_sim(2) : (i % 3 == 1) ? gpx_i2c_open_sim(i) : gpx_spi_open_sim();
        if (h == 0) break;
        handles[opened++] = h;
    }
    CHECK(opened == 64);
    CHECK(gpx_open_count() == 64);
    REFUSED(gpx_chip_open_sim(2), 0);
    REFUSED(gpx_i2c_open_sim(1), 0);
    REFUSED(gpx_spi_open_sim(), 0);
    gpx_close(handles[10]);
    handles[10] = gpx_spi_open_sim();
    CHECK(handles[10] > 0);
    for (i = 0; i < opened; i++) gpx_close(handles[i]);
    CHECK(gpx_open_count() == 0);
}

/* Writes a short text to a file of the kernel's gpio-sim. 1 if it took. */
static int put_file(const char *dir, int gpio, const char *leaf, const char *text)
{
    char path[512];
    FILE *f;
    int ok;
    snprintf(path, sizeof path, "%s/sim_gpio%d/%s", dir, gpio, leaf);
    f = fopen(path, "w");
    if (f == NULL) return 0;
    ok = fputs(text, f) >= 0;
    return fclose(f) == 0 && ok;
}

static int get_file(const char *dir, int gpio, const char *leaf)
{
    char path[512];
    FILE *f;
    int c;
    snprintf(path, sizeof path, "%s/sim_gpio%d/%s", dir, gpio, leaf);
    f = fopen(path, "r");
    if (f == NULL) return -1;
    c = fgetc(f);
    fclose(f);
    return c == '1' ? 1 : c == '0' ? 0 : -1;
}

static void test_hardware(void)
{
    const char *chip_env = getenv("GPIOXT_TEST_CHIP");
    const char *sim_dir = getenv("GPIOXT_TEST_SIM_DIR");
    const char *i2c_env = getenv("GPIOXT_TEST_I2C");
    int before = gpx_open_count();

    /* the hardware opens check their arguments on every build */
    REFUSED(gpx_chip_open(-1), 0);
    REFUSED(gpx_chip_open(256), 0);
    REFUSED(gpx_i2c_open(-1, 0x20), 0);
    REFUSED(gpx_i2c_open(1, 200), 0);
    REFUSED(gpx_spi_open(-1, 0, 1000000, 0), 0);
    REFUSED(gpx_spi_open(0, 0, 0, 0), 0);
    REFUSED(gpx_spi_open(0, 0, 1000000, 4), 0);

    if (!gpx_has_hardware()) {
        REFUSED(gpx_chip_open(0), 0);
        CHECK(strstr(gpx_last_error(), "only on Linux") != NULL);
        REFUSED(gpx_i2c_open(1, 0x20), 0);
        CHECK(strstr(gpx_last_error(), "only on Linux") != NULL);
        REFUSED(gpx_spi_open(0, 0, 1000000, 0), 0);
        CHECK(strstr(gpx_last_error(), "only on Linux") != NULL);
        printf("NOTE hardware: this build is the simulator alone\n");
        return;
    }

    /* a device that is not there is a refusal with lg's reason, not a crash */
    REFUSED(gpx_chip_open(250), 0);
    REFUSED(gpx_i2c_open(250, 0x20), 0);
    REFUSED(gpx_spi_open(250, 250, 1000000, 0), 0);
    CHECK(gpx_open_count() == before);
    {
        /* a simulated chip refuses nothing a hardware chip would take, and
         * a hardware-only question about a simulated chip has an answer */
        int sim = gpx_chip_open_sim(2);
        CHECK(gpx_is_sim(sim) == 1);
        gpx_close(sim);
    }

    if (chip_env == NULL) {
        printf("NOTE hardware: no GPIOXT_TEST_CHIP, so no real chip was opened\n");
    } else {
        int chip = gpx_chip_open(atoi(chip_env));
        CHECK(chip > 0);
        if (chip > 0) {
            int lines = gpx_chip_lines(chip);
            CHECK(lines > 0);
            CHECK(gpx_is_sim(chip) == 0);
            CHECK(gpx_text_length(gpx_chip_text(chip, 0)) > 0);
            printf("NOTE hardware: %s", gpx_chip_text(chip, 0));
            printf(" \"%s\"", gpx_chip_text(chip, 1));
            printf(", %d lines\n", lines);
            REFUSED(gpx_sim_drive(chip, 0, 1), 0); /* not the simulator */
            REFUSED(gpx_sim_advance(chip, 1.0), 0);
            REFUSED(gpx_sim_value(chip, 0, 0), -1.0);
            REFUSED(gpx_claim_input(chip, lines, 0), 0);
            if (sim_dir != NULL && lines >= 2) {
                int waited;
                /* line 0, an input the kernel's simulator pulls up and down */
                CHECK(put_file(sim_dir, 0, "pull", "pull-down"));
                CHECK(gpx_claim_input(chip, 0, 0) == 1);
                CHECK(gpx_read(chip, 0) == 0);
                CHECK(put_file(sim_dir, 0, "pull", "pull-up"));
                CHECK(gpx_read(chip, 0) == 1);
                CHECK(text_is(gpx_line_text(chip, 0, 1), "gpioxt"));
                CHECK(gpx_release(chip, 0) == 1);
                /* line 1, an output the kernel's simulator reads back */
                CHECK(gpx_claim_output(chip, 1, 1) == 1);
                CHECK(get_file(sim_dir, 1, "value") == 1);
                CHECK(gpx_write(chip, 1, 0) == 1);
                CHECK(get_file(sim_dir, 1, "value") == 0);
                CHECK(gpx_read(chip, 1) == 0);
                /* software PWM runs on lg's thread and stops when told */
                CHECK(gpx_pwm(chip, 1, 200.0, 50.0) == 1);
                CHECK(gpx_tx_busy(chip, 1) == 1);
                sleep_ms(50);
                CHECK(gpx_tx_stop(chip, 1) == 1);
                CHECK(gpx_write(chip, 1, 0) == 1);
                CHECK(gpx_release(chip, 1) == 1);
                /* line 0 again, watched: the kernel's edges arrive on lg's
                 * thread and are read here from the queue */
                CHECK(put_file(sim_dir, 0, "pull", "pull-down"));
                CHECK(gpx_claim_alert(chip, 0, 3, 0) == 1);
                sleep_ms(50);
                CHECK(put_file(sim_dir, 0, "pull", "pull-up"));
                for (waited = 0; waited < 2000 && gpx_event_count(chip) < 1; waited += 10) sleep_ms(10);
                CHECK(put_file(sim_dir, 0, "pull", "pull-down"));
                for (waited = 0; waited < 2000 && gpx_event_count(chip) < 2; waited += 10) sleep_ms(10);
                CHECK(gpx_event_count(chip) == 2);
                CHECK(gpx_event_next(chip) == 1);
                CHECK(gpx_event_gpio(chip) == 0 && gpx_event_level(chip) == 1);
                /* a real clock: seconds since 1970, and within a minute of now */
                CHECK(gpx_event_time(chip) > 1.0e9);
                CHECK(gpx_event_time(chip) > (double)time(NULL) - 60.0 && gpx_event_time(chip) < (double)time(NULL) + 60.0);
                CHECK(gpx_event_next(chip) == 1);
                CHECK(gpx_event_level(chip) == 0);
                CHECK(gpx_release(chip, 0) == 1);
                /* a watched line claimed again without a release between,
                 * as a watch and then as an input: lg leaked two small
                 * blocks at each of these and at the release above, which
                 * this job's LeakSanitizer reports at exit */
                CHECK(gpx_claim_alert(chip, 0, 3, 0) == 1);
                CHECK(gpx_claim_alert(chip, 0, 1, 0) == 1);
                CHECK(gpx_claim_input(chip, 0, 0) == 1);
                CHECK(gpx_read(chip, 0) == 0);
                CHECK(gpx_claim_alert(chip, 0, 3, 0) == 1);
                CHECK(gpx_release(chip, 0) == 1);
                printf("NOTE hardware: the kernel's gpio-sim drove and read lines 0 and 1\n");
            } else {
                printf("NOTE hardware: no GPIOXT_TEST_SIM_DIR, so no line was claimed\n");
            }
            gpx_close(chip);
        }
    }

    if (i2c_env == NULL) {
        printf("NOTE hardware: no GPIOXT_TEST_I2C, so no real I2C device was opened\n");
    } else {
        int bus = 0, address = 0;
        if (sscanf(i2c_env, "%d:%i", &bus, &address) == 2) {
            int dev = gpx_i2c_open(bus, address);
            CHECK(dev > 0);
            if (dev > 0) {
                CHECK(gpx_is_sim(dev) == 0);
                CHECK(gpx_i2c_write_byte(dev, 0x10, 0x5A) == 1);
                CHECK(gpx_i2c_read_byte(dev, 0x10) == 0x5A);
                CHECK(gpx_i2c_write_word(dev, 0x20, 0x1234) == 1);
                CHECK(gpx_i2c_read_word(dev, 0x20) == 0x1234);
                printf("NOTE hardware: I2C bus %d address %d round-tripped a byte and a word\n", bus, address);
                gpx_close(dev);
            }
        } else {
            CHECK(!"GPIOXT_TEST_I2C must be <bus>:<address>");
        }
    }
    CHECK(gpx_open_count() == before);
}

int main(void)
{
    test_library();
    test_pins();
    test_events();
    test_outputs();
    test_i2c();
    test_spi();
    test_handles();
    test_hardware();
    if (g_failures) {
        printf("gpioxt smoke test: %d of %d checks FAILED\n", g_failures, g_checks);
        return 1;
    }
    printf("gpioxt smoke test: OK - %d checks\n", g_checks);
    return 0;
}
