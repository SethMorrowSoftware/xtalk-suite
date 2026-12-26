/*
 * bluetooth_test.c - serialxt over the Bluetooth serial ports of a real
 * Linux kernel, with a radio and an HC-05 that are this program.
 *
 * On Linux a Bluetooth serial port is made by `rfcomm bind`: /dev/rfcomm0, a
 * name for the address of a device and a channel on it. Nothing is connected
 * until the port is opened. That differs from every other kind of port in
 * three ways a stack notices, and none of them can be seen without a radio,
 * a device, and a device that is switched off:
 *   - the kernel lists it unlike the others (it has no device in sysfs)
 *   - opening it returns at once, and the connection is made behind it
 *   - a device that does not answer is told seconds later, as a port that
 *     was lost
 *
 * The kernel's hci_vhci module gives a program the wire between the computer
 * and its radio. This one plays the radio (HCI: it is asked to connect to an
 * address, and says who answered) and, over it, the one device that is near
 * (L2CAP and RFCOMM, as far as one serial channel needs them). The device can
 * be switched off, talk, listen, change its lines and go out of range. The
 * kernel's part, between the port and that wire, is all its own.
 *
 * It needs Linux, root and the modules hci_vhci and rfcomm; run.py, beside
 * this file, runs it in a virtual machine of its own.
 */
#include "guest.h"

#include <fcntl.h>
#include <pthread.h>

#define PORT "/dev/rfcomm0"
#define ADDRESS "98:D3:31:F5:1A:2B"
#define CHANNEL 1

/* ------------------------------------------------------------------------- */
/* the radio                                                                  */
/* ------------------------------------------------------------------------- */

#define HCI_COMMAND 1
#define HCI_ACL 2
#define HCI_EVENT 4
#define LINK 0x0001    /* the radio's number for the one connection it makes */
#define OUR_CID 0x0040 /* the device's end of its one L2CAP channel */

#define ROOM (1 << 17)
#define DATA_MOST 120 /* bytes in one frame of the device's */

/* the lines as RFCOMM carries them (GSM 07.10): RTC is a DTE's DTR and a
 * DCE's DSR, RTR is RTS and CTS, DV is carrier */
#define V24_RTC 0x04
#define V24_RTR 0x08
#define V24_DV 0x80

static const unsigned char k_device[6] = {0x2B, 0x1A, 0xF5, 0x31, 0xD3, 0x98}; /* its address, last byte first */

static int g_wire = -1;
static pthread_mutex_t g_lock = PTHREAD_MUTEX_INITIALIZER;
static unsigned char g_crc[256];

/* The device. */
static struct {
    int is_near; /* switched on and in range */
    int calls;   /* how often the computer tried to connect */
    unsigned their_cid;
    int open;             /* the serial channel is through, both ways */
    int lines, told;      /* its lines, and whether the computer knows them */
    int computer_lines;   /* the computer's, as V.24 bits; -1 before it said */
    int credits;          /* frames the computer still takes */
    int byes;             /* how often the computer closed the channel */
    int slow;             /* milliseconds it takes to agree to an end */
    unsigned char *got;   /* what arrived */
    size_t got_n;
    unsigned char *say;   /* what it has not said yet */
    size_t say_n;
} g_device;

static void put16(unsigned char *p, unsigned v) /* Bluetooth is little-endian */
{
    p[0] = (unsigned char)(v & 255u);
    p[1] = (unsigned char)((v >> 8) & 255u);
}

static unsigned get16(const unsigned char *p) { return (unsigned)p[0] | ((unsigned)p[1] << 8); }

static void to_computer(const unsigned char *packet, size_t n)
{
    if (write(g_wire, packet, n) != (ssize_t)n) printf("     the radio's wire took no packet (%s)\n", strerror(errno));
}

static void hci_event(int code, const void *parameters, size_t n)
{
    unsigned char packet[3 + 255];
    packet[0] = HCI_EVENT;
    packet[1] = (unsigned char)code;
    packet[2] = (unsigned char)n;
    memcpy(packet + 3, parameters, n);
    to_computer(packet, n + 3);
}

/* A command is done: its number, and what it answers. */
static void command_complete(unsigned command, const unsigned char *answer, size_t n)
{
    unsigned char p[255];
    p[0] = 1;
    put16(p + 1, command);
    memcpy(p + 3, answer, n);
    hci_event(0x0E, p, n + 3);
}

/* A command has begun, and an event will say how it went. */
static void command_begun(unsigned command)
{
    unsigned char p[4] = {0, 1, 0, 0};
    put16(p + 2, command);
    hci_event(0x0F, p, sizeof p);
}

static void hci_command(const unsigned char *packet)
{
    unsigned command = get16(packet + 1);
    const unsigned char *given = packet + 4;
    unsigned char answer[250], p[255];
    memset(answer, 0, sizeof answer);
    memset(p, 0, sizeof p);
    switch (command) {
    case 0x0405: { /* connect to an address */
        int is_near;
        pthread_mutex_lock(&g_lock);
        g_device.calls++;
        is_near = g_device.is_near;
        pthread_mutex_unlock(&g_lock);
        command_begun(command);
        if (!is_near) sleep_ms(700); /* it calls for a while (a real radio, five seconds) */
        p[0] = is_near ? 0 : 0x04;   /* 4: nobody answered */
        put16(p + 1, LINK);
        memcpy(p + 3, given, 6);
        p[9] = 1; /* a link for data */
        hci_event(0x03, p, 11);
        break;
    }
    case 0x0406: /* hang up */
        command_begun(command);
        put16(p + 1, LINK);
        p[3] = 0x16;
        hci_event(0x05, p, 4);
        break;
    case 0x0419: /* what is the device called */
        command_begun(command);
        memcpy(p + 1, given, 6);
        memcpy(p + 7, "HC-05", 5);
        hci_event(0x07, p, 255);
        break;
    case 0x041B: /* what can it do: nothing special */
        command_begun(command);
        put16(p + 1, LINK);
        hci_event(0x0B, p, 11);
        break;
    case 0x1005: /* how much the radio holds */
        put16(answer + 1, 1021);
        answer[3] = 96;
        put16(answer + 4, 8);
        put16(answer + 6, 6);
        command_complete(command, answer, 8);
        break;
    case 0x1009: /* the radio's own address */
        memset(answer + 1, 0x11, 6);
        command_complete(command, answer, 7);
        break;
    default: /* the rest: done, and zeros where it asked for something */
        command_complete(command, answer, 249);
    }
}

/* ------------------------------------------------------------------------- */
/* the device                                                                 */
/* ------------------------------------------------------------------------- */

static void l2cap(unsigned cid, const unsigned char *bytes, size_t n)
{
    unsigned char packet[9 + 1100];
    packet[0] = HCI_ACL;
    put16(packet + 1, LINK | 0x2000u); /* the first and only piece */
    put16(packet + 3, (unsigned)n + 4);
    put16(packet + 5, (unsigned)n);
    put16(packet + 7, cid);
    memcpy(packet + 9, bytes, n);
    to_computer(packet, n + 9);
}

static void l2cap_signal(int code, int ident, const unsigned char *data, size_t n)
{
    unsigned char p[64];
    p[0] = (unsigned char)code;
    p[1] = (unsigned char)ident;
    put16(p + 2, (unsigned)n);
    memcpy(p + 4, data, n);
    l2cap(1, p, n + 4);
}

/* One RFCOMM frame of the device's. `credits` above zero go with it. */
static void rfcomm(int dlci, int type, int answers, const unsigned char *data, size_t n, int credits)
{
    unsigned char f[8 + 256];
    size_t at = 0;
    unsigned char sum;
    /* a frame that answers carries the bit of the one who asked */
    f[at++] = (unsigned char)((dlci << 2) | (answers ? 2 : 0) | 1);
    f[at++] = (unsigned char)(credits > 0 ? type | 0x10 : type);
    f[at++] = (unsigned char)((n << 1) | 1);
    sum = g_crc[g_crc[0xFF ^ f[0]] ^ f[1]];
    if (type != 0xEF) sum = g_crc[sum ^ f[2]];
    if (credits > 0) f[at++] = (unsigned char)credits;
    if (n > 0) memcpy(f + at, data, n);
    at += n;
    f[at++] = (unsigned char)(0xFF - sum);
    l2cap(OUR_CID, f, at);
}

static void answer_ua(int dlci)
{
    rfcomm(dlci, 0x63 | 0x10, 1, NULL, 0, 0);
}

/* The device's lines, in a message of the multiplexer's. */
static void send_lines(void)
{
    unsigned char p[4] = {(0x38 << 2) | 2 | 1, (2 << 1) | 1, (2 * CHANNEL << 2) | 2 | 1, 0};
    p[3] = (unsigned char)(g_device.lines | 1);
    rfcomm(0, 0xEF, 0, p, sizeof p, 0);
    g_device.told = 1;
}

/* What the device wants to say goes as the computer has room. */
static void serve_say(void)
{
    while (g_device.open && g_device.say_n > 0 && g_device.credits > 0) {
        size_t n = g_device.say_n > DATA_MOST ? DATA_MOST : g_device.say_n;
        rfcomm(2 * CHANNEL, 0xEF, 0, g_device.say, n, 0);
        g_device.credits--;
        g_device.say_n -= n;
        memmove(g_device.say, g_device.say + n, g_device.say_n);
    }
}

/* A message to the multiplexer: how big a frame may be, the lines, the
 * speed of a port that has none. */
static void multiplexer(unsigned char *m, size_t n)
{
    int kind = m[0] >> 2, asks = (m[0] & 2) != 0;
    if (kind == 0x38 && asks && n >= 4) { /* the computer's lines */
        g_device.computer_lines = m[3] & 0xFE;
        m[0] &= (unsigned char)~2;
        rfcomm(0, 0xEF, 0, m, n, 0);
        if (!g_device.told) send_lines();
    } else if (kind == 0x38) { /* it has heard ours: the channel is through */
        g_device.open = 1;
        serve_say();
    } else if (asks) {
        m[0] &= (unsigned char)~2;
        if (kind == 0x20 && n >= 10) { /* the frame size, and that we count credits too */
            g_device.credits = m[9];
            m[3] = 0xE0;
            m[9] = 7;
        }
        rfcomm(0, 0xEF, 0, m, n, 0);
    }
}

static void rfcomm_frame(unsigned char *f, size_t n)
{
    int dlci = f[0] >> 2, type = f[1] & 0xEF, with_credits = (f[1] & 0x10) != 0;
    size_t length = f[2] >> 1, at = 3;
    if (n < 4) return;
    if ((f[2] & 1) == 0) length |= (size_t)f[at++] << 7;
    switch (type) {
    case 0x2F: /* open a channel */
        if (dlci != 0) {
            g_device.told = g_device.open = 0;
            g_device.computer_lines = -1;
        }
        answer_ua(dlci);
        break;
    case 0x43: /* close one */
        if (g_device.slow) sleep_ms(g_device.slow);
        if (dlci != 0) {
            g_device.open = 0;
            g_device.byes++;
        }
        answer_ua(dlci);
        break;
    case 0xEF:
        if (dlci == 0) {
            if (at + length < n + 1 && length >= 2) multiplexer(f + at, length);
            break;
        }
        if (with_credits) g_device.credits += f[at++];
        if (at + length > n || g_device.got_n + length > ROOM) break;
        memcpy(g_device.got + g_device.got_n, f + at, length);
        g_device.got_n += length;
        if (length > 0) rfcomm(2 * CHANNEL, 0xEF, 0, NULL, 0, 1); /* room for another */
        serve_say();
        break;
    default:
        break;
    }
}

/* What is said about the connection itself. */
static void l2cap_signals(const unsigned char *p, size_t n)
{
    while (n >= 4) {
        unsigned length = get16(p + 2);
        const unsigned char *data = p + 4;
        unsigned char r[16];
        int code = p[0], ident = p[1];
        if (length + 4 > n) return;
        memset(r, 0, sizeof r);
        switch (code) {
        case 0x02: /* connect, to RFCOMM */
            g_device.their_cid = get16(data + 2);
            put16(r, OUR_CID);
            put16(r + 2, g_device.their_cid);
            l2cap_signal(0x03, ident, r, 8);
            memset(r, 0, sizeof r);
            put16(r, g_device.their_cid);
            l2cap_signal(0x04, 0x51, r, 4);
            break;
        case 0x04: /* its settings: as you like */
            put16(r, g_device.their_cid);
            l2cap_signal(0x05, ident, r, 6);
            break;
        case 0x06: /* disconnect */
            memcpy(r, data, 4);
            l2cap_signal(0x07, ident, r, 4);
            break;
        case 0x0A: /* what more can you do: nothing */
            memcpy(r, data, 2);
            put16(r + 2, 1);
            l2cap_signal(0x0B, ident, r, 4);
            break;
        default:
            break;
        }
        p += length + 4;
        n -= length + 4;
    }
}

static void *radio(void *unused)
{
    static unsigned char packet[4096];
    (void)unused;
    for (;;) {
        ssize_t n = read(g_wire, packet, sizeof packet);
        if (n < 0 && errno == EINTR) continue;
        if (n <= 0) return NULL;
        if (packet[0] == HCI_COMMAND) {
            hci_command(packet);
        } else if (packet[0] == HCI_ACL && n >= 9) {
            unsigned char sent[5] = {1, 0, 0, 1, 0};
            unsigned cid = get16(packet + 7);
            size_t length = get16(packet + 5);
            put16(sent + 1, LINK);
            hci_event(0x13, sent, sizeof sent); /* it went out: room for another */
            if (length + 9 > (size_t)n) continue;
            pthread_mutex_lock(&g_lock);
            if (cid == 1) l2cap_signals(packet + 9, length);
            else if (cid == g_device.their_cid || cid == OUR_CID) rfcomm_frame(packet + 9, length);
            pthread_mutex_unlock(&g_lock);
        }
    }
}

static int told(const int *what)
{
    int value;
    pthread_mutex_lock(&g_lock);
    value = *what;
    pthread_mutex_unlock(&g_lock);
    return value;
}

static size_t got_count(void)
{
    size_t n;
    pthread_mutex_lock(&g_lock);
    n = g_device.got_n;
    pthread_mutex_unlock(&g_lock);
    return n;
}

static int got_is(const void *want, size_t n)
{
    int same;
    pthread_mutex_lock(&g_lock);
    same = g_device.got_n == n && memcmp(g_device.got, want, n) == 0;
    pthread_mutex_unlock(&g_lock);
    return same;
}

static void device_says(const void *bytes, size_t n)
{
    pthread_mutex_lock(&g_lock);
    memcpy(g_device.say + g_device.say_n, bytes, n);
    g_device.say_n += n;
    serve_say();
    pthread_mutex_unlock(&g_lock);
}

static void device_lines(int lines)
{
    pthread_mutex_lock(&g_lock);
    g_device.lines = lines;
    send_lines();
    pthread_mutex_unlock(&g_lock);
}

/* Switched on or off, with nothing left over from before. */
static void device_is(int is_near)
{
    pthread_mutex_lock(&g_lock);
    g_device.is_near = is_near;
    g_device.open = g_device.told = 0;
    g_device.lines = V24_RTC | V24_RTR | V24_DV;
    g_device.computer_lines = -1;
    g_device.got_n = g_device.say_n = 0;
    pthread_mutex_unlock(&g_lock);
}

/* The computer gets a Bluetooth radio. */
static int plug_radio_in(void)
{
    unsigned char hello[2] = {0xFF, 0}, answer[8];
    struct {
        uint16_t id;
        char name[8];
        unsigned char address[6];
        uint32_t flags;
        unsigned char rest[256];
    } info;
    double until = now_ms() + 10000;
    pthread_t thread;
    int i, bit, control;

    for (i = 0; i < 256; i++) {
        g_crc[i] = (unsigned char)i;
        for (bit = 0; bit < 8; bit++) g_crc[i] = (unsigned char)((g_crc[i] >> 1) ^ ((g_crc[i] & 1) ? 0xE0 : 0));
    }
    g_device.got = (unsigned char *)malloc(ROOM);
    g_device.say = (unsigned char *)malloc(ROOM);
    g_wire = open("/dev/vhci", O_RDWR | O_CLOEXEC);
    if (g_wire < 0 || g_device.got == NULL || g_device.say == NULL) return 0;
    if (write(g_wire, hello, sizeof hello) != 2 || read(g_wire, answer, sizeof answer) < 4) return 0;
    if (pthread_create(&thread, NULL, radio, NULL) != 0) return 0;
    control = socket(AF_BLUETOOTH, SOCK_RAW, 1 /* HCI */);
    if (control < 0) return 0;
    ioctl(control, _IOW('H', 201, int), (int)get16(answer + 2)); /* HCIDEVUP: or it already is */
    do {
        memset(&info, 0, sizeof info);
        info.id = (uint16_t)get16(answer + 2);
        if (ioctl(control, _IOR('H', 211, int), &info) == 0 && (info.flags & 1)) break; /* HCIGETDEVINFO: up */
        sleep_ms(10);
    } while (now_ms() < until);
    close(control);
    return (info.flags & 1) != 0;
}

/* ------------------------------------------------------------------------- */
/* the test                                                                   */
/* ------------------------------------------------------------------------- */

/* What `rfcomm bind 0 98:D3:31:F5:1A:2B` and `rfcomm release 0` do. */
static int rfcomm_tool(int bind)
{
    struct {
        int16_t id;
        uint32_t flags;
        unsigned char from[6], to[6], channel;
    } request;
    int control = socket(AF_BLUETOOTH, SOCK_RAW, 3 /* RFCOMM */), result;
    if (control < 0) return 0;
    memset(&request, 0, sizeof request);
    memcpy(request.to, k_device, sizeof k_device);
    request.channel = CHANNEL;
    result = ioctl(control, bind ? _IOW('R', 200, int) : _IOW('R', 201, int), &request);
    close(control);
    return result >= 0;
}

static void test_bound(void)
{
    double began;
    int port;

    srx_ports_text();
    CHECK(rfcomm_tool(1));
    SOON(srx_ports_changed() == 1, 5000);
    CHECK(srx_port_known(PORT) == 1);
    CHECK(text_is(srx_port_info(PORT, 1), "Bluetooth serial port"));
    CHECK(text_is(srx_port_info(PORT, 7), "bluetooth"));
    CHECK(text_is(srx_port_info(PORT, 8), ADDRESS));
    CHECK(text_is(srx_ports_find(ADDRESS), PORT));
    CHECK(text_is(srx_ports_find("bluetooth"), PORT));

    /* no radio: this is known at once, and said in words */
    began = now_ms();
    port = srx_open(PORT, 9600);
    CHECK(port == 0);
    CHECK(text_is(srx_last_error(), PORT " could not be opened (the device could not be reached)"));
    CHECK(now_ms() - began < 1000.0);
    if (port > 0) srx_close(port);
}

static void test_switched_off(void)
{
    double began = now_ms();
    int port;

    device_is(0);
    port = srx_open(PORT, 9600);
    CHECK(port > 0);
    if (port <= 0) return;
    printf("NOTE bluetooth: the port opened in %.0f ms, with the device switched off\n", now_ms() - began);
    CHECK(now_ms() - began < 500.0);
    CHECK((srx_signals(port) & (LINE_CTS | LINE_DSR | LINE_DCD)) == 0); /* nobody there yet */
    CHECK(write_text(port, "hello?\n") == 1);
    CHECK(srx_status(port, 0) == 1.0);
    CHECK(event_of(port, EVT_LOST, 8000) >= 0);
    printf("NOTE bluetooth: nobody answered, and after %.0f ms the port said: %s\n", now_ms() - began, srx_lost_reason(port));
    CHECK(srx_status(port, 0) == 0.0);
    CHECK(write_text(port, "hello?\n") == 0);
    CHECK(told(&g_device.calls) == 1);
    srx_close(port);

    /* closing it while it still calls does not wait for the answer */
    port = srx_open(PORT, 9600);
    CHECK(port > 0);
    SOON(told(&g_device.calls) == 2, 2000);
    began = now_ms();
    srx_close(port);
    CHECK(now_ms() - began < 1500.0);
    sleep_ms(1000); /* the radio gives up on that call too */
}

static void test_talk(void)
{
    static unsigned char block[32768];
    unsigned char line[64];
    double until;
    int port, i, byes, total = 0, ok = 1;

    device_is(1);
    port = srx_open(PORT, 9600);
    CHECK(port > 0);
    if (port <= 0) return;
    /* written before anything is connected: it is sent when it is */
    CHECK(write_text(port, "hello\n") == 1);
    SOON(told(&g_device.open) == 1, 8000);
    SOON(got_count() == 6, 5000);
    CHECK(got_is("hello\n", 6));
    /* the device's lines come on, which is how a stack sees that it is there */
    SOON((srx_signals(port) & (LINE_CTS | LINE_DSR | LINE_DCD)) == (LINE_CTS | LINE_DSR | LINE_DCD), 3000);
    CHECK(event_of(port, EVT_DSR, 3000) == 1);
    CHECK((told(&g_device.computer_lines) & (V24_RTC | V24_RTR)) == (V24_RTC | V24_RTR));
    device_says("OK hello\r\nn=1 te", 16);
    SOON(srx_line_count(port) == 1, 3000);
    CHECK(srx_read_line(port, 0) == 1 && text_is(srx_text(), "OK hello"));
    device_says("mp=20.5\r\n", 9);
    SOON(srx_line_count(port) == 1, 3000);
    CHECK(srx_read_line(port, 0) == 1 && text_is(srx_text(), "n=1 temp=20.5"));

    /* connected, it is still a Bluetooth port, and not the radio it goes by */
    CHECK(text_is(srx_port_info(PORT, 7), "bluetooth"));
    CHECK(text_is(srx_port_info(PORT, 8), ADDRESS));

    /* the lines, both ways */
    CHECK(srx_set_signal(port, 1, 0) == 1);
    SOON((told(&g_device.computer_lines) & V24_RTC) == 0, 3000);
    CHECK(srx_set_signal(port, 1, 1) == 1);
    SOON((told(&g_device.computer_lines) & V24_RTC) != 0, 3000);
    drop_events(port);
    device_lines(V24_RTC | V24_RTR);
    CHECK(event_of(port, EVT_DCD, 3000) == 0);
    CHECK(srx_status(port, 0) == 1.0); /* losing carrier is not losing the port */
    device_lines(V24_RTC | V24_RTR | V24_DV);
    CHECK(event_of(port, EVT_DCD, 3000) == 1);

    /* 32 KiB each way at once, every byte checked */
    for (i = 0; i < (int)sizeof block; i++) block[i] = (unsigned char)((i * 7 + i / 251) & 255);
    pthread_mutex_lock(&g_lock);
    g_device.got_n = 0;
    pthread_mutex_unlock(&g_lock);
    CHECK(srx_write(port, block, (int)sizeof block) == 1);
    device_says(block, sizeof block);
    until = now_ms() + 30000;
    while (total < (int)sizeof block && now_ms() < until) {
        int k = srx_read(port, 0);
        if (k > 0 && (total + k > (int)sizeof block || memcmp(srx_bytes(), block + total, (size_t)k) != 0)) ok = 0;
        total += k > 0 ? k : 0;
        if (k <= 0) sleep_ms(1);
    }
    CHECK(total == (int)sizeof block);
    CHECK(ok);
    SOON(got_count() == sizeof block, 30000);
    CHECK(got_is(block, sizeof block));

    /* closed, and opened again at once, as a stack does that goes from one
     * card to another. Bluetooth takes a moment to end a connection, and the
     * kernel ends with it whatever was opened meanwhile. */
    device_is(1);
    g_device.slow = 50;
    byes = told(&g_device.byes);
    srx_close(port);
    until = now_ms();
    port = srx_open(PORT, 115200); /* no radio has a speed: any will do */
    CHECK(port > 0);
    CHECK(now_ms() - until < 1500.0);
    CHECK(told(&g_device.byes) == byes + 1); /* the device had heard the end of it */
    snprintf((char *)line, sizeof line, "%s", "back again\n");
    CHECK(write_text(port, (const char *)line) == 1);
    SOON(got_count() == 11, 8000);
    CHECK(got_is(line, 11));

    /* and the device goes out of range */
    drop_events(port);
    {
        unsigned char gone[4] = {0, 0, 0, 0x08}; /* 8: it stopped answering */
        put16(gone + 1, LINK);
        device_is(0);
        until = now_ms();
        hci_event(0x05, gone, sizeof gone);
    }
    CHECK(event_of(port, EVT_LOST, 5000) >= 0);
    printf("NOTE bluetooth: out of range, and the port said so after %.0f ms: %s\n", now_ms() - until, srx_lost_reason(port));
    CHECK(srx_status(port, 0) == 0.0);

    /* a stack that keeps trying is not held up: this connection is over */
    until = now_ms();
    srx_close(port);
    port = srx_open(PORT, 9600);
    CHECK(port > 0);
    CHECK(now_ms() - until < 500.0);
    CHECK(event_of(port, EVT_LOST, 8000) >= 0);
    srx_close(port);
    CHECK(srx_port_known(PORT) == 1); /* the name stays, as `rfcomm bind` made it */
}

int main(void)
{
    setvbuf(stdout, NULL, _IONBF, 0); /* what was printed survives a crash */
    test_bound();
    if (!plug_radio_in()) {
        printf("serialxt bluetooth test: no radio (root, and the modules hci_vhci and rfcomm): %s\n", strerror(errno));
        return 2;
    }
    test_switched_off();
    test_talk();
    CHECK(rfcomm_tool(0));
    SOON(srx_port_known(PORT) == 0, 5000);
    CHECK(srx_open_count() == 0);
    return verdict("bluetooth");
}
