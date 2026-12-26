/*
 * drivers_test.c - serialxt over the serial drivers of a real Linux kernel,
 * with devices that are made up.
 *
 * The other tests stop where the system begins: a pseudo terminal is not a
 * device, and a /sys/class/tty made by a test is not a kernel's. Here the
 * kernel is real, and what is made up is on the far side of its drivers.
 *
 * USB BOARDS THAT ARE THIS PROGRAM. The kernel's vhci_hcd module is a USB
 * controller whose devices speak USB/IP over a socket where others have a
 * cable, and the devices are threads of this test. One of them answers what
 * an Arduino Uno answers (the descriptors are the Uno's), so the kernel
 * finds an Arduino, gives it to its cdc_acm driver and makes /dev/ttyACM0.
 * From there on it is as it is with a board on the desk, except that the
 * board can be asked what the driver told it, and does at once what a board
 * does on its worst day. It holds:
 *   - the list: an Uno with its maker, its numbers and its place, found by
 *     each; two boards told apart; another board under the same name
 *   - what opening a port tells the board: the speed, the format, DTR and
 *     RTS on; every later change of them; a break
 *   - bytes whole both ways, and lines
 *   - the board's own lines, a ring, a break, framing and parity errors and
 *     an overrun, as events and as counts, by the driver's own counting
 *   - breaks and bytes in the order they were asked for
 *   - a board that stops taking bytes: neither a break nor closing its port
 *     waits for it
 *   - a board pulled out, with the port idle and with bytes on their way
 *
 * AN FTDI ADAPTER THAT IS THIS PROGRAM, for what no board shows: its chip
 * sends what it is given at the speed the port has, takes more as that
 * leaves it, and stops while its far end holds it off. The kernel's driver
 * for it (ftdi_sio, and what it shares with those for the CP210x, CH340 and
 * PL2303) cannot take back what it has. So this one holds breaks among bytes
 * that take their time, and how much still goes out after a stack has thrown
 * its output away or closed the port.
 *
 * AN FTDI ADAPTER AND A 16550 UART that the virtual machine has (QEMU's, so
 * the kernel's ftdi_sio and 8250 drivers): the speeds each takes and
 * refuses, and a break heard by a UART.
 *
 * THE PORT OF A MACHINE THAT IS ITSELF A USB DEVICE, which the kernel lists
 * in another way than the rest.
 *
 * It needs Linux, root, the kernel's modules and a machine that nobody minds
 * plugging things into. run.py, beside this file, makes one and runs this in
 * it; ctest does not run it, and nothing should run it on a machine somebody
 * uses.
 *
 *   serialxt_drivers          the test
 *   serialxt_drivers --pair   plugs in two boards that are each other's far
 *                             end (DTR at one is DSR at the other, a break
 *                             is a break), prints their ports, and stays
 *                             until it is told to end: for serialxt_smoke's
 *                             two-port test
 *
 * A line of its output that begins with "@host" asks run.py, outside the
 * machine, for something only it can do.
 */
#include "guest.h"

#include <dirent.h>
#include <poll.h>
#include <pthread.h>
#include <sched.h>
#include <signal.h>

/* ------------------------------------------------------------------------- */
/* a board                                                                    */
/* ------------------------------------------------------------------------- */

/* The serial state a CDC device reports (USB CDC PSTN 1.2, table 31). */
#define STATE_DCD 1
#define STATE_DSR 2
#define STATE_BREAK 4
#define STATE_RING 8
#define STATE_FRAMING 16
#define STATE_PARITY 32
#define STATE_OVERRUN 64

#define ROOM (1 << 19)
#define WAITING_ROOM 64

/* What an FTDI adapter's chip has room for of what it is to send. */
#define CHIP 128

typedef struct {
    uint32_t seq[WAITING_ROOM];
    uint32_t length[WAITING_ROOM];
    int count;
} requests;

typedef struct board {
    unsigned vendor, product;
    const char *maker, *name, *serial;

    int sock;
    pthread_t thread;
    pthread_mutex_t lock;

    /* what the driver has told it */
    int baud, data_bits, parity, stop_bits, dtr, rts;
    int breaks, break_on;

    unsigned char *got; /* bytes the computer sent, and how many */
    size_t got_n;
    unsigned char *say; /* bytes for the computer that it has not taken */
    size_t say_n;
    int deaf; /* takes no more bytes: the driver's requests stay open */

    requests reads, notes, writes; /* the driver's requests that wait */
    int state;                     /* the lines, as last reported */
    struct {
        unsigned char bytes[8];
        uint32_t length;
    } packets[WAITING_ROOM]; /* reports the driver has not asked for yet */
    int packets_n;

    int marks;   /* a break is noted among the bytes it got: [ where it begins, ] where it ends */
    int spoiled; /* breaks that came over bytes, and bytes that came in a break */

    int adapter; /* it is an FTDI adapter, */
    int flow;    /* told to mind its far end (1: by its CTS), */
    int cts;     /* which lets it send, or not */
    int starts;  /* how often it had nothing to send, and then got something */
    double sending_until; /* when the last byte it has will have left it (now_ms); */
    double held_with;     /* or, while it may not send: how long it would take from now */

    struct board *far_end;
} board;

static void put16(unsigned char *p, unsigned v)
{
    p[0] = (unsigned char)(v & 255u);
    p[1] = (unsigned char)(v >> 8);
}

static void put32(unsigned char *p, uint32_t v) /* USB/IP is big-endian */
{
    p[0] = (unsigned char)(v >> 24);
    p[1] = (unsigned char)(v >> 16);
    p[2] = (unsigned char)(v >> 8);
    p[3] = (unsigned char)v;
}

static uint32_t get32(const unsigned char *p)
{
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | (uint32_t)p[3];
}

static int read_all(int fd, unsigned char *into, size_t n)
{
    while (n > 0) {
        ssize_t k = read(fd, into, n);
        if (k < 0 && errno == EINTR) continue;
        if (k <= 0) return 0;
        into += k;
        n -= (size_t)k;
    }
    return 1;
}

static void write_all(int fd, const unsigned char *from, size_t n)
{
    while (n > 0) {
        ssize_t k = send(fd, from, n, MSG_NOSIGNAL);
        if (k < 0 && errno == EINTR) continue;
        if (k <= 0) return; /* unplugged: the reading side notices */
        from += k;
        n -= (size_t)k;
    }
}

#define USBIP_CMD_SUBMIT 1u
#define USBIP_CMD_UNLINK 2u
#define USBIP_RET_SUBMIT 3u
#define USBIP_RET_UNLINK 4u
#define USBIP_HEADER 48

/* A request is answered: `status` 0 or an errno below zero; the bytes only
 * for a request that reads. With the lock held. */
static void answer(board *b, uint32_t seq, int status, const void *bytes, uint32_t length, int with_bytes)
{
    unsigned char head[USBIP_HEADER];
    memset(head, 0, sizeof head);
    put32(head, USBIP_RET_SUBMIT);
    put32(head + 4, seq);
    put32(head + 20, (uint32_t)status);
    put32(head + 24, length);
    write_all(b->sock, head, sizeof head);
    if (with_bytes && length > 0) write_all(b->sock, (const unsigned char *)bytes, length);
}

static void hold(requests *q, uint32_t seq, uint32_t length)
{
    if (q->count >= WAITING_ROOM) {
        printf("FAIL the driver has more than %d requests open\n", WAITING_ROOM);
        exit(3);
    }
    q->seq[q->count] = seq;
    q->length[q->count++] = length;
}

static void drop(requests *q, int at)
{
    int i;
    q->count--;
    for (i = at; i < q->count; i++) {
        q->seq[i] = q->seq[i + 1];
        q->length[i] = q->length[i + 1];
    }
}

/* The bytes that wait for the computer go to the requests that wait for
 * bytes. With the lock held. */
static void serve_reads(board *b)
{
    while (b->reads.count > 0 && b->say_n > 0) {
        uint32_t n = b->reads.length[0];
        if (n > b->say_n) n = (uint32_t)b->say_n;
        answer(b, b->reads.seq[0], 0, b->say, n, 1);
        b->say_n -= n;
        memmove(b->say, b->say + n, b->say_n);
        drop(&b->reads, 0);
    }
}

static void serve_notes(board *b)
{
    while (b->notes.count > 0 && b->packets_n > 0) {
        answer(b, b->notes.seq[0], 0, b->packets[0].bytes, b->packets[0].length, 1);
        drop(&b->notes, 0);
        b->packets_n--;
        memmove(b->packets, b->packets + 1, sizeof b->packets[0] * (size_t)b->packets_n);
    }
}

/* The board says how its lines are now, or that a byte was damaged: ten
 * bytes, on an endpoint that carries eight at a time, so in two packets. */
static void report(board *b, int state)
{
    unsigned char note[10] = {0xA1, 0x20, 0, 0, 0, 0, 2, 0, 0, 0};
    put16(note + 8, (unsigned)state);
    pthread_mutex_lock(&b->lock);
    b->state = state & (STATE_DCD | STATE_DSR | STATE_RING);
    if (b->packets_n + 2 <= WAITING_ROOM) {
        memcpy(b->packets[b->packets_n].bytes, note, 8);
        b->packets[b->packets_n++].length = 8;
        memcpy(b->packets[b->packets_n].bytes, note + 8, 2);
        b->packets[b->packets_n++].length = 2;
        serve_notes(b);
    }
    pthread_mutex_unlock(&b->lock);
}

static void say(board *b, const void *bytes, size_t n)
{
    pthread_mutex_lock(&b->lock);
    if (b->say_n + n <= ROOM) {
        memcpy(b->say + b->say_n, bytes, n);
        b->say_n += n;
        serve_reads(b);
    } else {
        printf("FAIL the board has too much to say\n");
        g_failures++;
    }
    pthread_mutex_unlock(&b->lock);
}

static void say_line(board *b, const char *text) { say(b, text, strlen(text)); }

/* One number the driver told the board. */
static int told(board *b, const int *what)
{
    int value;
    pthread_mutex_lock(&b->lock);
    value = *what;
    pthread_mutex_unlock(&b->lock);
    return value;
}

static size_t got_count(board *b)
{
    size_t n;
    pthread_mutex_lock(&b->lock);
    n = b->got_n;
    pthread_mutex_unlock(&b->lock);
    return n;
}

static int got_is(board *b, const char *want)
{
    int same;
    pthread_mutex_lock(&b->lock);
    same = b->got_n == strlen(want) && memcmp(b->got, want, b->got_n) == 0;
    pthread_mutex_unlock(&b->lock);
    return same;
}

static void forget(board *b)
{
    pthread_mutex_lock(&b->lock);
    b->got_n = 0;
    pthread_mutex_unlock(&b->lock);
}

/* The descriptors of an Arduino Uno's USB chip (arduino-usbserial): a
 * communications device with one interface for control and one for bytes. */
static const unsigned char k_config[62] = {
    9, 2, 62, 0, 2, 1, 0, 0xC0, 50,                   /* the configuration: two interfaces, 100 mA */
    9, 4, 0, 0, 1, 0x02, 0x02, 0x01, 0,               /* interface 0: communications, abstract control */
    5, 0x24, 0x00, 0x10, 0x01,                        /*   CDC 1.10 */
    4, 0x24, 0x02, 0x06,                              /*   it takes a line coding, and a break */
    5, 0x24, 0x06, 0, 1,                              /*   interface 1 carries its bytes */
    7, 5, 0x82, 0x03, 8, 0, 0xFF,                     /*   endpoint 2 in: its lines */
    9, 4, 1, 0, 2, 0x0A, 0x00, 0x00, 0,               /* interface 1: data */
    7, 5, 0x04, 0x02, 64, 0, 1,                       /*   endpoint 4 out */
    7, 5, 0x83, 0x02, 64, 0, 1};                      /*   endpoint 3 in */

static uint32_t string_descriptor(const char *text, unsigned char *into)
{
    uint32_t n = 2;
    for (; *text && n < 254; text++) {
        into[n++] = (unsigned char)*text;
        into[n++] = 0;
    }
    into[0] = (unsigned char)n;
    into[1] = 3;
    return n;
}

/* An FT232R's: one interface, of a kind that only its maker's driver knows. */
static const unsigned char k_adapter_config[32] = {
    9, 2, 32, 0, 1, 1, 0, 0xA0, 45,
    9, 4, 0, 0, 2, 0xFF, 0xFF, 0xFF, 2,
    7, 5, 0x81, 0x02, 64, 0, 0,                       /*   endpoint 1 in */
    7, 5, 0x02, 0x02, 64, 0, 0};                      /*   endpoint 2 out */

static double byte_ms(const board *b) { return 10000.0 / (b->baud > 0 ? b->baud : 9600); }

static int may_send(const board *b) { return b->cts || b->flow != 1; }

/* How long the adapter would send on with nothing more to come. The lock is
 * held for this, and for all that follows. */
static double still_sending(const board *b)
{
    double left = may_send(b) ? b->sending_until - now_ms() : b->held_with;
    return left > 0 ? left : 0;
}

/* How many bytes have left the adapter's chip. */
static size_t gone_out(board *b)
{
    size_t n;
    pthread_mutex_lock(&b->lock);
    n = b->got_n - (size_t)(still_sending(b) / byte_ms(b));
    pthread_mutex_unlock(&b->lock);
    return n;
}

static void sends_for(board *b, double ms)
{
    b->held_with = ms;
    b->sending_until = now_ms() + ms;
}

/* The writes whose last byte the chip has room for by now are answered.
 * Returns whether any is left. */
static int serve_writes(board *b)
{
    while (b->writes.count > 0) {
        double behind = CHIP;
        int i;
        for (i = 1; i < b->writes.count; i++) behind += b->writes.length[i];
        if (still_sending(b) > behind * byte_ms(b)) return 1;
        answer(b, b->writes.seq[0], 0, NULL, b->writes.length[0], 0);
        drop(&b->writes, 0);
    }
    return 0;
}

static void got_bytes(board *b, const void *bytes, size_t n)
{
    if (b->got_n + n > ROOM) return;
    memcpy(b->got + b->got_n, bytes, n);
    b->got_n += n;
}

static void set_break(board *b, int on)
{
    if (on && b->adapter && still_sending(b) > 0) b->spoiled++;
    if (b->marks && on != b->break_on) got_bytes(b, on ? "[" : "]", 1);
    if (on) b->breaks++;
    b->break_on = on;
}

/* What an FTDI adapter is asked by its driver, in its maker's own words: 0 if
 * it is none of them, otherwise how many bytes it says to it, and one. */
static uint32_t adapter_control(board *b, const unsigned char *setup, unsigned char *reply)
{
    unsigned value = setup[2] | ((unsigned)setup[3] << 8), index = setup[4] | ((unsigned)setup[5] << 8);
    static const int eighths[8] = {0, 4, 2, 1, 3, 5, 6, 7};
    double left;
    switch (((unsigned)setup[0] << 8) | setup[1]) {
    case 0x4001: /* DTR and RTS: which of them, and how */
        if (value & 0x100u) b->dtr = (value & 1u) != 0;
        if (value & 0x200u) b->rts = (value & 2u) != 0;
        return 1;
    case 0x4002: /* flow control */
        left = still_sending(b);
        b->flow = (int)(index >> 8);
        sends_for(b, left);
        return 1;
    case 0x4003: /* the speed: what 3 million is divided by, in eighths */
        if ((value & 0x3FFFu) > 1u)
            b->baud = (int)(3e6 / ((value & 0x3FFFu) + eighths[(value >> 14) | ((index & 1u) << 2)] / 8.0) + 0.5);
        return 1;
    case 0x4004: /* the format, and a break */
        set_break(b, (value & 0x4000u) != 0);
        return 1;
    case 0xC005: /* its lines, and whether it has anything left to send */
        reply[0] = (unsigned char)(0x01 | (b->cts ? 0x10 : 0));
        reply[1] = still_sending(b) > 0 ? 0x00 : 0x60;
        return 3;
    case 0xC00A: /* its latency timer */
        reply[0] = 16;
        return 2;
    case 0xC090: /* two bytes of its memory */
        reply[0] = reply[1] = 0;
        return 3;
    default:
        return setup[0] == 0x40;
    }
}

/* A request on endpoint 0. `data` is what came with it. Lock held. */
static void control(board *b, uint32_t seq, const unsigned char *setup, const unsigned char *data, uint32_t length)
{
    unsigned char reply[256];
    uint32_t n = 0;
    unsigned type = setup[0], request = setup[1], value = setup[2] | ((unsigned)setup[3] << 8);
    int status = 0;

    if (b->adapter && (n = adapter_control(b, setup, reply)) > 0) {
        n--;
    } else if (type == 0x80 && request == 6) { /* GET_DESCRIPTOR */
        switch (value >> 8) {
        case 1: {
            unsigned char device[18] = {18, 1, 0x10, 0x01, 2, 0, 0, 8, 0, 0, 0, 0, 0x01, 0x00, 1, 2, 220, 1};
            put16(device + 8, b->vendor);
            put16(device + 10, b->product);
            if (b->adapter) {
                device[4] = 0; /* what it is, its interface says */
                put16(device + 12, 0x0600); /* its version, which makes it an FT232R */
                device[16] = 3;
            }
            memcpy(reply, device, n = sizeof device);
            break;
        }
        case 2:
            if (b->adapter) memcpy(reply, k_adapter_config, n = sizeof k_adapter_config);
            else memcpy(reply, k_config, n = sizeof k_config);
            break;
        case 3:
            if ((value & 255u) == 0) {
                static const unsigned char english[4] = {4, 3, 0x09, 0x04};
                memcpy(reply, english, n = sizeof english);
            } else {
                n = string_descriptor((value & 255u) == 1 ? b->maker : (value & 255u) == 2 ? b->name : b->serial, reply);
            }
            break;
        default: /* it is a full-speed device: no qualifier, no BOS */
            status = -EPIPE;
        }
    } else if (type == 0x80 && request == 0) { /* GET_STATUS */
        reply[0] = 1;
        reply[1] = 0;
        n = 2;
    } else if (type == 0x21 && request == 0x20 && length >= 7) { /* SET_LINE_CODING */
        b->baud = (int)(data[0] | ((uint32_t)data[1] << 8) | ((uint32_t)data[2] << 16) | ((uint32_t)data[3] << 24));
        b->stop_bits = data[4] == 2 ? 2 : 1;
        b->parity = data[5];
        b->data_bits = data[6];
    } else if (type == 0x21 && request == 0x22) { /* SET_CONTROL_LINE_STATE */
        b->dtr = (value & 1u) != 0;
        b->rts = (value & 2u) != 0;
    } else if (type == 0x21 && request == 0x23) { /* SEND_BREAK */
        set_break(b, value != 0);
    } else if (type == 0x00 || type == 0x01 || type == 0x02) {
        n = 0; /* set the address, the configuration, a feature: done */
    } else {
        status = -EPIPE;
    }
    if (n > length) n = length;
    if (type & 0x80) answer(b, seq, status, reply, status ? 0 : n, 1);
    else answer(b, seq, status, NULL, status ? 0 : length, 0);
}

/* What one board's far end sees of it: the other board's lines. */
static void carry_over(board *b, int had_dtr, int breaks, const unsigned char *bytes, size_t n)
{
    board *far_end = b->far_end;
    int state;
    if (far_end == NULL) return;
    if (n > 0) say(far_end, bytes, n);
    if (told(b, &b->breaks) != breaks) report(far_end, told(far_end, &far_end->state) | STATE_BREAK);
    if (told(b, &b->dtr) != had_dtr) {
        state = told(far_end, &far_end->state) & ~STATE_DSR;
        report(far_end, told(b, &b->dtr) ? state | STATE_DSR : state);
    }
}

/* Waits for the driver to ask for something. An adapter goes on sending, and
 * answers a write when it has come to its end. */
static void await_request(board *b)
{
    struct pollfd p;
    int more = 0;
    p.fd = b->sock;
    p.events = POLLIN;
    do {
        pthread_mutex_lock(&b->lock);
        if (b->adapter) more = serve_writes(b);
        pthread_mutex_unlock(&b->lock);
    } while (poll(&p, 1, more ? 2 : b->adapter ? 50 : -1) == 0);
}

static void *board_thread(void *arg)
{
    board *b = (board *)arg;
    static const int k_connection_reset = -104;
    unsigned char head[USBIP_HEADER];
    unsigned char *data = (unsigned char *)malloc(ROOM);

    while (data != NULL && (await_request(b), read_all(b->sock, head, sizeof head))) {
        uint32_t command = get32(head), seq = get32(head + 4), in = get32(head + 12), ep = get32(head + 16);
        uint32_t length = get32(head + 24);
        int had_dtr, breaks;
        size_t carried = 0;
        if (command == USBIP_CMD_UNLINK) {
            uint32_t which = get32(head + 20);
            requests *all[3];
            int q, i, status = 0;
            pthread_mutex_lock(&b->lock);
            all[0] = &b->reads;
            all[1] = &b->notes;
            all[2] = &b->writes;
            for (q = 0; q < 3; q++) {
                for (i = 0; i < all[q]->count; i++) {
                    if (all[q]->seq[i] != which) continue;
                    drop(all[q], i);
                    status = k_connection_reset;
                    break;
                }
            }
            memset(head, 0, sizeof head);
            put32(head, USBIP_RET_UNLINK);
            put32(head + 4, seq);
            put32(head + 20, (uint32_t)status);
            write_all(b->sock, head, sizeof head);
            pthread_mutex_unlock(&b->lock);
            continue;
        }
        if (command != USBIP_CMD_SUBMIT || (!in && length > ROOM)) break;
        if (!in && length > 0 && !read_all(b->sock, data, length)) break;

        pthread_mutex_lock(&b->lock);
        had_dtr = b->dtr;
        breaks = b->breaks;
        if (ep == 0) {
            control(b, seq, head + 40, data, length);
        } else if (!in) {
            if (b->deaf) {
                hold(&b->writes, seq, length);
            } else {
                if (b->break_on && length > 0) b->spoiled++;
                if (b->far_end != NULL) carried = length;
                else got_bytes(b, data, length);
                if (b->adapter) {
                    if (still_sending(b) == 0) b->starts++;
                    sends_for(b, still_sending(b) + length * byte_ms(b));
                    hold(&b->writes, seq, length);
                    serve_writes(b);
                } else {
                    answer(b, seq, 0, NULL, length, 0);
                }
            }
        } else if (ep == 3 || b->adapter) {
            hold(&b->reads, seq, length);
            serve_reads(b);
        } else {
            hold(&b->notes, seq, length);
            serve_notes(b);
        }
        pthread_mutex_unlock(&b->lock);
        carry_over(b, had_dtr, breaks, data, carried);
    }
    free(data);
    return NULL;
}

/* ------------------------------------------------------------------------- */
/* the socket the machine has for it                                          */
/* ------------------------------------------------------------------------- */

#define VHCI "/sys/devices/platform/vhci_hcd.0"

/* A free place on the virtual controller; -1 if there is none. */
static int free_port(void)
{
    char line[256], hub[8];
    int port, state, found = -1;
    FILE *f = fopen(VHCI "/status", "r");
    if (f == NULL) return -1;
    while (found < 0 && fgets(line, sizeof line, f) != NULL) {
        if (sscanf(line, "%7s %d %d", hub, &port, &state) == 3 && strcmp(hub, "hs") == 0 && state == 4) found = port;
    }
    fclose(f);
    return found;
}

/* What a board has before it is plugged in. Two that are each other's far end
 * are both made ready before either is: the first one's thread uses the
 * second one's lock. */
static int make_ready(board *b)
{
    pthread_mutex_init(&b->lock, NULL);
    b->got = (unsigned char *)malloc(ROOM);
    b->say = (unsigned char *)malloc(ROOM);
    b->got_n = b->say_n = 0;
    b->reads.count = b->notes.count = b->writes.count = 0;
    b->baud = b->data_bits = b->parity = b->stop_bits = -1;
    b->dtr = b->rts = b->breaks = b->break_on = b->deaf = b->state = b->packets_n = 0;
    b->marks = b->spoiled = b->flow = b->starts = 0;
    b->cts = 1;
    b->sending_until = b->held_with = 0;
    return b->got != NULL && b->say != NULL;
}

static int connect_ready(board *b)
{
    int ends[2], port = -1;
    double until = now_ms() + 5000;
    FILE *f;

    if (socketpair(AF_UNIX, SOCK_STREAM, 0, ends) != 0) return 0;
    /* a place is free again a moment after its last device went */
    while ((port = free_port()) < 0 && now_ms() < until) sleep_ms(10);
    if (port < 0) return 0;
    b->sock = ends[0];
    if (pthread_create(&b->thread, NULL, board_thread, b) != 0) return 0;
    f = fopen(VHCI "/attach", "w");
    if (f == NULL) return 0;
    /* the place, the socket, a number of ours for the device, full speed */
    fprintf(f, "%d %d %d 2", port, ends[1], 0x10002 + port);
    if (fclose(f) != 0) return 0;
    close(ends[1]); /* the kernel has it now */
    return 1;
}

static int plug_in(board *b) { return make_ready(b) && connect_ready(b); }

static void disconnect(board *b)
{
    shutdown(b->sock, SHUT_RDWR);
    pthread_join(b->thread, NULL);
}

static void let_go(board *b)
{
    close(b->sock);
    free(b->got);
    free(b->say);
    b->got = b->say = NULL;
}

static void pull_out(board *b)
{
    disconnect(b);
    let_go(b);
}

static board uno(const char *serial)
{
    board b;
    memset(&b, 0, sizeof b);
    b.vendor = 0x2341;
    b.product = 0x0043;
    b.maker = "Arduino (www.arduino.cc)";
    b.name = "Arduino Uno";
    b.serial = serial;
    return b;
}

static board ftdi_adapter(const char *serial)
{
    board b;
    memset(&b, 0, sizeof b);
    b.vendor = 0x0403;
    b.product = 0x6001;
    b.maker = "FTDI";
    b.name = "FT232R USB UART";
    b.serial = serial;
    b.adapter = 1;
    return b;
}

/* ------------------------------------------------------------------------- */
/* the test                                                                   */
/* ------------------------------------------------------------------------- */

/* The port of the board with this serial number, once there is one. */
static int port_of(const char *serial, char *into, size_t size)
{
    double until = now_ms() + 15000;
    into[0] = 0;
    while (now_ms() < until) {
        snprintf(into, size, "%s", srx_ports_find(serial));
        if (into[0]) return 1;
        sleep_ms(10);
    }
    return 0;
}

#define SERIAL_A "55736303831351F0D1C2"
#define SERIAL_B "7573530313435120A1B2"
#define SERIAL_C "A10K5X7Q"

static void test_list_and_open(board *b, char *name, size_t size)
{
    char list[4096];
    int port;

    snprintf(list, sizeof list, "%s", srx_ports_text());
    CHECK(srx_ports_find("2341:0043")[0] == 0);
    CHECK(srx_ports_changed() == 0);
    CHECK(plug_in(b));
    SOON(srx_ports_changed() == 1, 15000);
    CHECK(port_of(SERIAL_A, name, size));
    CHECK(text_is(name, "/dev/ttyACM0"));
    CHECK(text_is(srx_ports_find("2341:0043"), name));
    CHECK(text_is(srx_ports_find("2341:"), name));
    CHECK(text_is(srx_ports_find("arduino"), name));
    CHECK(text_is(srx_port_info(name, 1), "Arduino Uno"));
    CHECK(text_is(srx_port_info(name, 2), "Arduino (www.arduino.cc)"));
    CHECK(text_is(srx_port_info(name, 3), "Arduino Uno"));
    CHECK(text_is(srx_port_info(name, 4), SERIAL_A));
    CHECK(text_is(srx_port_info(name, 5), "2341"));
    CHECK(text_is(srx_port_info(name, 6), "0043"));
    CHECK(text_is(srx_port_info(name, 7), "usb"));
    CHECK(strchr(srx_port_info(name, 8), '-') != NULL);
    printf("NOTE drivers: %s is an %s at %s\n", name, "Arduino Uno", srx_port_info(name, 8));

    /* opening it tells the board the speed and the format, and that
     * somebody is there: on a real Uno, DTR is what restarts the sketch */
    CHECK(told(b, &b->dtr) == 0);
    port = srx_open(name, 9600);
    CHECK(port > 0);
    if (port <= 0) return;
    CHECK(told(b, &b->baud) == 9600);
    CHECK(told(b, &b->data_bits) == 8);
    CHECK(told(b, &b->parity) == 0);
    CHECK(told(b, &b->stop_bits) == 1);
    CHECK(told(b, &b->dtr) == 1);
    CHECK(told(b, &b->rts) == 1);
    CHECK(srx_status(port, 0) == 1.0);
    srx_close(port);
    /* and closing it tells the board that nobody is */
    SOON(told(b, &b->dtr) == 0, 1000);
    CHECK(srx_open_count() == 0);
}

static void test_bytes(board *b, const char *name)
{
    static unsigned char block[65536];
    int port = srx_open(name, 115200), i, total = 0, ok = 1;
    double until;
    size_t n;

    CHECK(port > 0);
    if (port <= 0) return;
    forget(b);
    CHECK(write_text(port, "PING\n") == 1);
    SOON(got_count(b) == 5, 2000);
    CHECK(got_is(b, "PING\n"));
    CHECK(event_of(port, EVT_SENT, 2000) >= 0);
    say_line(b, "OK PI");
    say_line(b, "NG\r\nn=1 temp=20.5\r\nn=2 te");
    SOON(srx_line_count(port) == 2, 2000);
    CHECK(srx_read_line(port, 0) == 1 && text_is(srx_text(), "OK PING"));
    CHECK(srx_read_line(port, 0) == 1 && text_is(srx_text(), "n=1 temp=20.5"));
    CHECK(srx_read_line(port, 0) == 0);
    say_line(b, "mp=20.6\r\n");
    SOON(srx_line_count(port) == 1, 2000);
    CHECK(srx_read_line(port, 0) == 1 && text_is(srx_text(), "n=2 temp=20.6"));

    /* every value of a byte, 64 KiB each way at once */
    for (i = 0; i < (int)sizeof block; i++) block[i] = (unsigned char)((i * 7 + i / 251) & 255);
    forget(b);
    say(b, block, sizeof block);
    CHECK(srx_write(port, block, (int)sizeof block) == 1);
    until = now_ms() + 30000;
    while (total < (int)sizeof block && now_ms() < until) {
        int k = srx_read(port, 0);
        if (k > 0 && (total + k > (int)sizeof block || memcmp(srx_bytes(), block + total, (size_t)k) != 0)) ok = 0;
        total += k > 0 ? k : 0;
        if (k <= 0) sleep_ms(1);
    }
    CHECK(total == (int)sizeof block);
    CHECK(ok);
    SOON(got_count(b) == sizeof block, 30000);
    pthread_mutex_lock(&b->lock);
    n = b->got_n;
    ok = n == sizeof block && memcmp(b->got, block, n) == 0;
    pthread_mutex_unlock(&b->lock);
    CHECK(ok);
    CHECK(srx_status(port, 2) == 65536.0 + 5.0);
    CHECK(srx_status(port, 5) == 0.0);
    srx_close(port);
}

/* A board that is a USB device itself (a Leonardo, a Pico) takes what it is
 * sent as fast as USB brings it, whatever the speed it was opened at: there
 * is no wire that has one. The thread hands it the next bytes as soon as it
 * has taken the last ones, and not at its next look. */
static void test_a_fast_one(board *b, const char *name)
{
    static unsigned char block[48000];
    int port = srx_open(name, 9600);
    double began;
    CHECK(port > 0);
    if (port <= 0) return;
    forget(b);
    memset(block, 'f', sizeof block);
    began = now_ms();
    CHECK(srx_write(port, block, (int)sizeof block) == 1);
    SOON(got_count(b) == sizeof block, 20000);
    printf("NOTE 48000 bytes to a board that is a USB device, opened at 9600 baud: %.0f ms\n", now_ms() - began);
    CHECK(now_ms() - began < 1500.0);
    srx_close(port);
}

static void test_settings(board *b, const char *name)
{
    /* 31250 is MIDI's, 250000 the 3D printers': neither has a constant */
    static const int speeds[] = {300, 1200, 31250, 57600, 74880, 250000, 460800, 1000000, 2000000};
    static const struct {
        int data_bits, parity, stop_bits;
    } formats[] = {{7, PARITY_EVEN, 2}, {8, PARITY_ODD, 1}, {8, PARITY_MARK, 1}, {7, PARITY_SPACE, 1}, {5, PARITY_NONE, 1}, {8, PARITY_NONE, 1}};
    int port = srx_open(name, 9600);
    size_t i;

    CHECK(port > 0);
    if (port <= 0) return;
    for (i = 0; i < sizeof speeds / sizeof speeds[0]; i++) {
        CHECK(srx_set_baud(port, speeds[i]) == 1);
        CHECK(srx_setting(port, 0) == speeds[i]);
        if (told(b, &b->baud) != speeds[i]) printf("     the board was told %d baud, not %d\n", told(b, &b->baud), speeds[i]);
        CHECK(told(b, &b->baud) == speeds[i]);
    }
    for (i = 0; i < sizeof formats / sizeof formats[0]; i++) {
        CHECK(srx_set_format(port, formats[i].data_bits, formats[i].parity, formats[i].stop_bits) == 1);
        CHECK(told(b, &b->data_bits) == formats[i].data_bits);
        CHECK(told(b, &b->parity) == formats[i].parity); /* the same numbers, USB's and ours */
        CHECK(told(b, &b->stop_bits) == formats[i].stop_bits);
        CHECK(told(b, &b->baud) == 2000000); /* and the speed stays */
    }
    CHECK(srx_set_signal(port, 1, 0) == 1);
    CHECK(told(b, &b->dtr) == 0 && told(b, &b->rts) == 1);
    CHECK(srx_set_signal(port, 2, 0) == 1);
    CHECK(told(b, &b->dtr) == 0 && told(b, &b->rts) == 0);
    CHECK(srx_set_signal(port, 1, 1) == 1);
    CHECK(srx_set_signal(port, 2, 1) == 1);
    CHECK(told(b, &b->dtr) == 1 && told(b, &b->rts) == 1);
    srx_close(port);
}

/* What a board, or an adapter, is told to do for `one`, a break, `two`, a
 * break and `three`, written in one go: that, in that order, and none of it
 * at the same time as another. */
static void test_breaks(board *b, const char *name)
{
    int port = srx_open(name, 9600);
    double began;

    CHECK(port > 0);
    if (port <= 0) return;
    forget(b);
    pthread_mutex_lock(&b->lock);
    b->marks = 1;
    b->spoiled = b->breaks = 0;
    pthread_mutex_unlock(&b->lock);

    CHECK(srx_send_break(port, 300) == 1);
    SOON(told(b, &b->break_on) == 1, 2000);
    CHECK((srx_signals(port) & LINE_BREAK) != 0);
    SOON(told(b, &b->break_on) == 0, 2000);
    SOON((srx_signals(port) & LINE_BREAK) == 0, 2000);
    CHECK(srx_set_signal(port, 3, 1) == 1);
    SOON(told(b, &b->break_on) == 1, 2000);
    sleep_ms(100);
    CHECK(told(b, &b->break_on) == 1);
    CHECK(srx_set_signal(port, 3, 0) == 1);
    SOON(told(b, &b->break_on) == 0, 2000);
    CHECK(got_is(b, "[][]"));

    forget(b);
    began = now_ms();
    CHECK(write_text(port, "the first of three frames") == 1);
    CHECK(srx_send_break(port, 30) == 1);
    CHECK(write_text(port, "two") == 1);
    CHECK(srx_send_break(port, 30) == 1);
    CHECK(write_text(port, "three") == 1);
    CHECK(now_ms() - began < 1000.0);
    SOON(got_count(b) == 37, 5000);
    CHECK(got_is(b, "the first of three frames[]two[]three"));
    CHECK(told(b, &b->breaks) == 4 && told(b, &b->spoiled) == 0);
    pthread_mutex_lock(&b->lock);
    b->marks = 0;
    pthread_mutex_unlock(&b->lock);
    srx_close(port);
}

/* What the board says of its own lines and of damaged bytes. */
static void test_reports(board *b, const char *name)
{
    int port = srx_open(name, 9600), i, breaks = 0, framings = 0;

    CHECK(port > 0);
    if (port <= 0) return;
    /* the driver has counted since long before this port was opened, and
     * what happens in the very first moment is told all the same. The port
     * may find the two in one look at the driver's counts, and then tells
     * the framing error first: so neither is waited for before the other. */
    report(b, STATE_BREAK);
    report(b, STATE_FRAMING);
    SOON(srx_status(port, 6) == 1.0 && srx_status(port, 3) == 1.0, 2000);
    while (srx_event_next(port) == 1) {
        if (srx_event_kind(port) == EVT_BREAK) breaks++;
        if (srx_event_kind(port) == EVT_FRAMING) framings++;
    }
    CHECK(breaks == 1 && framings == 1);
    srx_close(port);

    /* and what happened before it was opened is not this port's */
    port = srx_open(name, 9600);
    CHECK(port > 0);
    if (port <= 0) return;
    sleep_ms(100);
    CHECK(srx_status(port, 6) == 0.0 && srx_status(port, 3) == 0.0);
    CHECK((srx_signals(port) & (LINE_DSR | LINE_DCD | LINE_RING)) == 0);
    report(b, STATE_DSR);
    CHECK(event_of(port, EVT_DSR, 2000) == 1);
    CHECK((srx_signals(port) & (LINE_DSR | LINE_DCD)) == LINE_DSR);
    report(b, STATE_DSR | STATE_DCD);
    CHECK(event_of(port, EVT_DCD, 2000) == 1);
    report(b, STATE_DSR | STATE_DCD | STATE_RING);
    CHECK(event_of(port, EVT_RING, 2000) == 1);
    CHECK((srx_signals(port) & LINE_RING) != 0);
    report(b, STATE_DSR);
    CHECK(event_of(port, EVT_DCD, 2000) == 0); /* and the port is still there */
    CHECK(srx_status(port, 0) == 1.0);
    report(b, 0);
    CHECK(event_of(port, EVT_DSR, 2000) == 0);

    for (i = 0; i < 3; i++) {
        report(b, STATE_FRAMING);
        sleep_ms(5);
    }
    SOON(srx_status(port, 3) == 3.0, 2000);
    CHECK(event_of(port, EVT_FRAMING, 2000) >= 1);
    report(b, STATE_PARITY);
    CHECK(event_of(port, EVT_PARITY, 2000) == 1);
    CHECK(srx_status(port, 4) == 1.0);
    report(b, STATE_OVERRUN);
    CHECK(event_of(port, EVT_OVERRUN, 2000) == 1);
    CHECK(srx_status(port, 5) == 1.0);
    report(b, STATE_BREAK);
    CHECK(event_of(port, EVT_BREAK, 2000) >= 0);
    CHECK(srx_status(port, 6) == 1.0);
    CHECK(srx_status(port, 3) == 3.0 && srx_status(port, 0) == 1.0);
    srx_close(port);
}

/* A sketch that hangs takes no more bytes. A program that asks for a break,
 * or closes its port, must not hang with it: the kernel, left alone, waits
 * for bytes that will never go, for ever in the one case and half a minute
 * in the other. */
static void test_deaf(board *b, const char *name)
{
    static unsigned char block[32768];
    int port = srx_open(name, 9600);
    double began;

    CHECK(port > 0);
    if (port <= 0) return;
    memset(block, 'x', sizeof block);
    pthread_mutex_lock(&b->lock);
    b->deaf = 1;
    pthread_mutex_unlock(&b->lock);
    CHECK(srx_write(port, block, (int)sizeof block) == 1);
    sleep_ms(300);
    CHECK(srx_write_pending(port) > 0);
    CHECK(srx_status(port, 0) == 1.0);
    CHECK(srx_signals(port) >= 0); /* and the port still answers */
    began = now_ms();
    CHECK(srx_send_break(port, 50) == 1);
    CHECK(now_ms() - began < 1000.0);
    sleep_ms(100);
    CHECK(srx_signals(port) >= LINE_BREAK && told(b, &b->break_on) == 0); /* it waits for its turn */
    began = now_ms();
    srx_close(port);
    printf("NOTE drivers: a port whose board takes no more bytes closed in %.0f ms\n", now_ms() - began);
    CHECK(now_ms() - began < 3000.0);
    CHECK(srx_open_count() == 0);
}

static void test_pulled_out(board *b, const char *name, int with_bytes)
{
    static unsigned char block[32768];
    int port;
    double began;

    port = srx_open(name, 9600);
    CHECK(port > 0);
    if (port <= 0) return;
    say_line(b, "the last word\n");
    SOON(srx_line_count(port) == 1, 2000);
    if (with_bytes) {
        pthread_mutex_lock(&b->lock);
        b->deaf = 1;
        pthread_mutex_unlock(&b->lock);
        CHECK(srx_write(port, block, (int)sizeof block) == 1);
        sleep_ms(50);
    }
    drop_events(port);
    pull_out(b);
    began = now_ms();
    CHECK(event_of(port, EVT_LOST, 5000) >= 0);
    printf("NOTE drivers: pulled out %s, and the port said so after %.0f ms: %s\n", with_bytes ? "with bytes on their way" : "while idle",
           now_ms() - began, srx_lost_reason(port));
    CHECK(srx_lost_reason(port)[0] != 0);
    CHECK(srx_status(port, 0) == 0.0);
    /* what it said before it went can still be read */
    CHECK(srx_read_line(port, 0) == 1 && text_is(srx_text(), "the last word"));
    CHECK(write_text(port, "anyone?") == 0);
    CHECK(strstr(srx_last_error(), "the port is gone") != NULL);
    CHECK(srx_event_next(port) == 0); /* told once */
    began = now_ms();
    srx_close(port);
    CHECK(now_ms() - began < 1000.0);
    SOON(srx_ports_find("2341:0043")[0] == 0, 5000);
    CHECK(srx_port_known(name) == 0);
    CHECK(srx_open(name, 9600) == 0);
    CHECK(strstr(srx_last_error(), "there is no serial port named") != NULL);
}

static void test_two_boards(void)
{
    board a = uno(SERIAL_A), b = uno(SERIAL_B);
    char name_a[64], name_b[64], both[4096];
    int port_a, port_b;

    b.product = 0x0042;
    b.name = "Arduino Mega 2560";
    CHECK(plug_in(&a));
    CHECK(port_of(SERIAL_A, name_a, sizeof name_a));
    CHECK(plug_in(&b));
    CHECK(port_of(SERIAL_B, name_b, sizeof name_b));
    CHECK(strcmp(name_a, name_b) != 0);
    CHECK(text_is(srx_ports_find("2341:0042"), name_b));
    CHECK(text_is(srx_ports_find("2341:0043"), name_a));
    snprintf(both, sizeof both, "%s\n%s", strcmp(name_a, name_b) < 0 ? name_a : name_b, strcmp(name_a, name_b) < 0 ? name_b : name_a);
    CHECK(text_is(srx_ports_find("arduino"), both));
    CHECK(text_is(srx_port_info(name_b, 1), "Arduino Mega 2560"));

    port_a = srx_open(name_a, 9600);
    port_b = srx_open(name_b, 115200);
    CHECK(port_a > 0 && port_b > 0);
    CHECK(told(&a, &a.baud) == 9600 && told(&b, &b.baud) == 115200);
    CHECK(write_text(port_a, "to the Uno\n") == 1 && write_text(port_b, "to the Mega\n") == 1);
    SOON(got_count(&a) == 11 && got_count(&b) == 12, 2000);
    CHECK(got_is(&a, "to the Uno\n") && got_is(&b, "to the Mega\n"));
    /* one goes, the other stays */
    pull_out(&a);
    CHECK(event_of(port_a, EVT_LOST, 5000) >= 0);
    CHECK(srx_status(port_b, 0) == 1.0);
    say_line(&b, "still here\n");
    SOON(srx_line_count(port_b) == 1, 2000);
    CHECK(srx_close_all() == 2);
    pull_out(&b);
    SOON(srx_ports_find("2341:")[0] == 0, 5000);
}

/* Another board on the same name: what is known of the port is of the board
 * that is there now, and a stack that watches for changes sees one. */
static void test_another_board(const char *name)
{
    board b = uno(SERIAL_B);
    char again[64];

    srx_ports_text();
    CHECK(srx_ports_changed() == 0);
    CHECK(plug_in(&b));
    CHECK(port_of(SERIAL_B, again, sizeof again));
    CHECK(text_is(again, name));
    CHECK(text_is(srx_port_info(name, 4), SERIAL_B));
    CHECK(srx_ports_changed() == 0); /* the find above told it */
    pull_out(&b);
    SOON(srx_port_known(name) == 0, 5000);
    CHECK(srx_ports_changed() == 1);
}

/* What a stack that keeps a menu of ports does (docs/getting-started.md):
 * lists them when it is told that they changed, and only then. 1 once the
 * menu has `name` in it (or, for `there` 0, has not) and nothing more has
 * been said for a while; 0 if it has not come to that in time. */
static int menu_settles(const char *name, int there, char *menu, size_t size)
{
    double until = now_ms() + 15000, quiet = 0;
    while (now_ms() < until) {
        if (srx_ports_changed()) {
            snprintf(menu, size, "%s", srx_ports_text());
            quiet = 0;
        } else if ((access(name, F_OK) == 0) == there) {
            /* the system is done; what the menu says from now on, it keeps */
            if (quiet == 0) quiet = now_ms();
            else if (now_ms() - quiet > 200) return (strstr(menu, name) != NULL) == there;
        }
    }
    return 0;
}

/* A computer with other things to do: threads that keep every processor busy,
 * and the kernel's own thread that makes the nodes in /dev (kdevtmpfs) last
 * in the queue behind them. What takes it microseconds takes it long enough
 * to be seen. */
static int g_busy = 0;
static pthread_t g_busy_threads[16];
static int g_busy_count = 0;

static void *keep_busy(void *unused)
{
    (void)unused;
    while (__atomic_load_n(&g_busy, __ATOMIC_RELAXED)) continue;
    return NULL;
}

static int kernel_thread_policy(const char *name, int policy)
{
    static const struct sched_param none = {0};
    DIR *d = opendir("/proc");
    struct dirent *e;
    int found = 0;
    if (d == NULL) return 0;
    while (!found && (e = readdir(d)) != NULL) {
        char path[300], comm[64] = "";
        FILE *f;
        snprintf(path, sizeof path, "/proc/%s/comm", e->d_name);
        if (atoi(e->d_name) <= 0 || (f = fopen(path, "r")) == NULL) continue;
        if (fgets(comm, sizeof comm, f) != NULL) comm[strcspn(comm, "\n")] = 0;
        fclose(f);
        if (strcmp(comm, name) == 0) found = sched_setscheduler(atoi(e->d_name), policy, &none) == 0;
    }
    closedir(d);
    return found;
}

static void busy(int on)
{
    long processors = sysconf(_SC_NPROCESSORS_ONLN);
    CHECK(kernel_thread_policy("kdevtmpfs", on ? SCHED_IDLE : SCHED_OTHER));
    __atomic_store_n(&g_busy, on, __ATOMIC_RELAXED);
    while (on && g_busy_count < processors && g_busy_count < 16) {
        if (pthread_create(&g_busy_threads[g_busy_count], NULL, keep_busy, NULL) != 0) break;
        g_busy_count++;
    }
    while (!on && g_busy_count > 0) pthread_join(g_busy_threads[--g_busy_count], NULL);
}

/* However often such a stack asks, and whenever it does, its menu ends up
 * right. The moments that matter are the ones in which the system has not
 * finished: a port is named among the kernel's ttys before it has a node in
 * /dev and can be opened, and it can come or go while it is being listed. A
 * listing that falls there must not be taken for the last word. */
static void test_a_menu_of_ports(const char *name)
{
    char menu[4096];
    int round;

    snprintf(menu, sizeof menu, "%s", srx_ports_text());
    CHECK(strstr(menu, name) == NULL);
    busy(1);
    for (round = 0; round < 5; round++) {
        board b = uno(SERIAL_A);
        CHECK(plug_in(&b));
        CHECK(menu_settles(name, 1, menu, sizeof menu));
        pull_out(&b);
        CHECK(menu_settles(name, 0, menu, sizeof menu));
    }
    busy(0);
}

/* The driver of an FTDI adapter keeps what it is given until its chip has
 * room for it, and has no way to throw any of it away. */
static void test_adapter(void)
{
    static unsigned char block[20000];
    board b = ftdi_adapter(SERIAL_C);
    char name[64];
    double began;
    size_t before;
    int port;

    CHECK(plug_in(&b));
    CHECK(port_of(SERIAL_C, name, sizeof name));
    CHECK(text_is(srx_port_info(name, 1), "FT232R USB UART"));
    CHECK(text_is(srx_port_info(name, 7), "usb"));
    test_breaks(&b, name);

    /* a stack that throws its output away: it went without a gap until then,
     * and what still goes out is what the chip has and what Linux has, which is
     * to be no more than half a second's (480 bytes at this speed) */
    memset(block, 'x', sizeof block);
    port = srx_open(name, 9600);
    CHECK(port > 0);
    if (port <= 0) return;
    CHECK(told(&b, &b.baud) == 9600);
    pthread_mutex_lock(&b.lock);
    b.starts = 0;
    pthread_mutex_unlock(&b.lock);
    forget(&b);
    CHECK(srx_write(port, block, (int)sizeof block) == 1);
    sleep_ms(2000);
    CHECK(srx_discard(port, 2) == 1);
    before = gone_out(&b);
    CHECK(before >= 1800);
    CHECK(told(&b, &b.starts) == 1);
    SOON(srx_write_pending(port) == 0, 10000);
    sleep_ms(200);
    printf("NOTE drivers: of 20000 bytes for an adapter at 9600 baud, thrown away after two seconds, %d had gone and %d more went\n",
           (int)before, (int)(got_count(&b) - before));
    CHECK(got_count(&b) - before <= 480 + CHIP);

    /* a program that closes its port with more to send than goes in a second */
    CHECK(srx_write(port, block, (int)sizeof block) == 1);
    sleep_ms(300);
    began = now_ms();
    srx_close(port);
    printf("NOTE drivers: the adapter's port, with twenty seconds' worth to send, closed in %.0f ms\n", now_ms() - began);
    CHECK(now_ms() - began >= 900.0 && now_ms() - began < 2500.0);

    /* and one whose far end holds it off, with a break that waits for its
     * turn behind the bytes that do not go */
    port = srx_open(name, 9600);
    CHECK(port > 0);
    if (port <= 0) return;
    CHECK(srx_set_flow(port, 1) == 1);
    CHECK(told(&b, &b.flow) == 1);
    CHECK(event_of(port, EVT_CTS, 2000) == 1);
    pthread_mutex_lock(&b.lock);
    b.cts = 0;
    b.breaks = b.spoiled = 0;
    pthread_mutex_unlock(&b.lock);
    CHECK(event_of(port, EVT_CTS, 2000) == 0);
    CHECK(srx_write(port, block, 300) == 1);
    began = now_ms();
    CHECK(srx_send_break(port, 50) == 1);
    CHECK(now_ms() - began < 1000.0);
    sleep_ms(300);
    CHECK(told(&b, &b.breaks) == 0);
    CHECK((srx_signals(port) & (LINE_CTS | LINE_BREAK)) == LINE_BREAK);
    began = now_ms();
    srx_close(port);
    printf("NOTE drivers: the adapter's port, held off by its far end, closed in %.0f ms\n", now_ms() - began);
    CHECK(now_ms() - began < 3500.0);
    CHECK(told(&b, &b.break_on) == 0 && told(&b, &b.spoiled) == 0);
    pull_out(&b);
    SOON(srx_ports_find(SERIAL_C)[0] == 0, 5000);
}

/* The virtual machine's own two ports: an FTDI adapter on USB (whose driver
 * makes any speed up to 3 million) and a UART on the board (whose clock
 * ends at 115200). A speed that is refused leaves the port as it was. */
static void test_speeds(void)
{
    static const int any[] = {300, 9600, 31250, 74880, 250000, 460800, 921600, 1000000, 2000000, 3000000};
    static const int usual[] = {50, 300, 1200, 9600, 19200, 38400, 57600, 115200};
    const char *uart = getenv("SERIALXT_TEST_UART");
    char adapter[64];
    size_t i;
    int port;

    snprintf(adapter, sizeof adapter, "%s", srx_ports_find("0403:6001"));
    CHECK(text_is(srx_port_info(adapter, 7), "usb"));
    port = srx_open(adapter, 9600);
    CHECK(port > 0);
    if (port > 0) {
        for (i = 0; i < sizeof any / sizeof any[0]; i++) {
            CHECK(srx_set_baud(port, any[i]) == 1);
            CHECK(srx_setting(port, 0) == any[i]);
        }
        CHECK(srx_set_baud(port, 4000000) == 0);
        printf("NOTE drivers: %s, asked for 4000000 baud: %s\n", adapter, srx_last_error());
        CHECK(strstr(srx_last_error(), "the port cannot do 4000000 baud") != NULL);
        CHECK(srx_setting(port, 0) == 3000000);
        CHECK(srx_set_format(port, 7, PARITY_EVEN, 2) == 1);
        CHECK(srx_set_format(port, 8, PARITY_MARK, 1) == 1);
        CHECK(srx_set_flow(port, 1) == 1);
        CHECK(srx_set_flow(port, 0) == 1);
        srx_close(port);
    }

    CHECK(uart != NULL);
    if (uart == NULL) return;
    CHECK(text_is(srx_port_info(uart, 7), "native"));
    port = srx_open(uart, 9600);
    CHECK(port > 0);
    if (port <= 0) return;
    for (i = 0; i < sizeof usual / sizeof usual[0]; i++) {
        CHECK(srx_set_baud(port, usual[i]) == 1);
        CHECK(srx_setting(port, 0) == usual[i]);
    }
    CHECK(srx_set_baud(port, 19200) == 1);
    CHECK(srx_set_baud(port, 250000) == 0);
    printf("NOTE drivers: %s, asked for 250000 baud: %s\n", uart, srx_last_error());
    CHECK(text_is(srx_last_error(), "the port cannot do 250000 baud (its driver chose 19200 instead)"));
    CHECK(srx_set_baud(port, 460800) == 0);
    CHECK(strstr(srx_last_error(), "the port cannot do 460800 baud") != NULL);
    CHECK(srx_setting(port, 0) == 19200);
    CHECK(srx_set_format(port, 7, PARITY_ODD, 2) == 1);
    CHECK(srx_set_format(port, 8, PARITY_SPACE, 1) == 1);
    CHECK(srx_set_format(port, 8, PARITY_NONE, 1) == 1);
    drop_events(port);
    printf("@host break\n");
    CHECK(event_of(port, EVT_BREAK, 10000) >= 0);
    CHECK(srx_status(port, 6) == 1.0);
    srx_close(port);
}

/* A machine that is itself a USB device (a Raspberry Pi Zero on a PC's USB
 * socket) has the near end of that cable as a port. */
static void test_gadget(void)
{
    CHECK(srx_port_known("/dev/ttyGS0") == 1);
    printf("NOTE drivers: /dev/ttyGS0 is described as: %s (%s)\n", srx_port_info("/dev/ttyGS0", 1), srx_text());
    CHECK(srx_port_info("/dev/ttyGS0", 1)[0] != 0);
    CHECK(srx_port_info("/dev/ttyGS0", 7)[0] != 0);
}

static volatile sig_atomic_t g_end = 0;
static void on_term(int signal_number)
{
    (void)signal_number;
    g_end = 1;
}

static int pair(void)
{
    static board a, b;
    char name_a[64], name_b[64];
    a = uno(SERIAL_A);
    b = uno(SERIAL_B);
    a.far_end = &b;
    b.far_end = &a;
    signal(SIGTERM, on_term);
    if (!make_ready(&a) || !make_ready(&b) || !connect_ready(&a) || !port_of(SERIAL_A, name_a, sizeof name_a) ||
        !connect_ready(&b) || !port_of(SERIAL_B, name_b, sizeof name_b)) {
        printf("PAIR failed: %s\n", strerror(errno));
        return 1;
    }
    printf("PAIR %s %s\n", name_a, name_b);
    while (!g_end) sleep_ms(50);
    disconnect(&a);
    disconnect(&b); /* until now it could say something to the other */
    let_go(&a);
    let_go(&b);
    return 0;
}

int main(int argc, char **argv)
{
    board first = uno(SERIAL_A);
    char name[64];

    setvbuf(stdout, NULL, _IONBF, 0); /* what was printed survives a crash */
    if (access(VHCI "/attach", W_OK) != 0) {
        printf("serialxt drivers test: no " VHCI " to plug a board into (root, and the module vhci_hcd)\n");
        return 2;
    }
    if (argc > 1 && strcmp(argv[1], "--pair") == 0) return pair();

    test_list_and_open(&first, name, sizeof name);
    test_bytes(&first, name);
    test_a_fast_one(&first, name);
    test_settings(&first, name);
    test_breaks(&first, name);
    test_reports(&first, name);
    test_deaf(&first, name);
    pull_out(&first);
    SOON(srx_ports_find("2341:")[0] == 0, 5000);

    first = uno(SERIAL_A);
    CHECK(plug_in(&first) && port_of(SERIAL_A, name, sizeof name));
    test_pulled_out(&first, name, 0);
    first = uno(SERIAL_A);
    CHECK(plug_in(&first) && port_of(SERIAL_A, name, sizeof name));
    test_pulled_out(&first, name, 1);
    test_another_board(name);
    test_a_menu_of_ports(name);
    test_two_boards();
    test_adapter();
    test_speeds();
    test_gadget();

    return verdict("drivers");
}
