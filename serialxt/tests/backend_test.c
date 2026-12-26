/*
 * backend_test.c - the portable half of serialxt over a system that is made up.
 *
 * src/serial_shim.c is compiled into this program with a BACKEND of the
 * test's own where the system's would be (src/serial_internal.h says what
 * one is). So the machine has the ports this file gives it (an Arduino, two
 * adapters of one make, a Bluetooth pair, COM3 beside COM10), which no
 * machine that runs the tests has, and finding a board on such a list is
 * the first thing a stack does. And what cannot be asked of a real system
 * happens when this file says: a board pulled out between two calls,
 * another plugged in under its name, a listing that fails, a device that
 * will not open and gives no reason, a device that goes away.
 *
 * It holds:
 *   - the list's order (COM3 before COM10), every field of a port, and a
 *     port found by each of them, by "2341:0043" and by "2341:"
 *   - that a port which was pulled out is not described from memory, that
 *     one which took its name is described as itself, and that asking about
 *     every port of a list asks the system once
 *   - that srx_ports_changed compares with what the STACK was last told,
 *     whatever was looked up in between, and that a port which comes or goes
 *     while the ports are being listed is neither missed nor kept
 *   - what a real port's calls do with each answer a device can give, on
 *     every platform (the smoke test has a real tty only on Linux and
 *     macOS), and that the device is opened and closed without the lock
 *   - when a port's thread is told to turn a break on and off, and how long
 *     it is told to wait before it asks again
 *
 * Built and run by ctest beside the other tests; it opens nothing.
 */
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

#include "serial_internal.h"
#include "srx_exports.h"

#define EVT_FRAMING 6
#define EVT_FULL 9
#define EVT_SENT 10
#define EVT_LOST 11

static int g_checks = 0;
static int g_failures = 0;

#define CHECK(condition) \
    do { \
        g_checks++; \
        if (!(condition)) { \
            g_failures++; \
            printf("FAIL line %d: %s   (last error: %s)\n", __LINE__, #condition, srx_last_error()); \
        } \
    } while (0)

static int text_is(const char *got, const char *want) { return got != NULL && strcmp(got, want) == 0; }

static int error_is(const char *want) { return text_is(srx_last_error(), want); }

static int put(int port, const char *text) { return srx_write(port, (const unsigned char *)text, (int)strlen(text)); }

/* ------------------------------------------------------------------------- */
/* the made-up machine                                                        */
/* ------------------------------------------------------------------------- */

static srx_listed_port g_machine[16];
static int g_machine_count = 0;
static unsigned g_machine_stamp = 100;
static int g_listings = 0;             /* how often the system was asked for its ports */
static const char *g_list_fails = NULL; /* not NULL: it will not say, and this is why */
static void (*g_meanwhile)(void) = NULL; /* what happens on the machine while it answers, */
static int g_meanwhile_first = 0;        /* before it has read its ports, or once it has */

static void plug_in(const char *name, const char *description, const char *manufacturer, const char *product,
                    const char *serial_number, const char *vendor_id, const char *product_id, const char *transport,
                    const char *location)
{
    srx_listed_port *p = &g_machine[g_machine_count++];
    memset(p, 0, sizeof *p);
    snprintf(p->name, sizeof p->name, "%s", name);
    snprintf(p->description, sizeof p->description, "%s", description);
    snprintf(p->manufacturer, sizeof p->manufacturer, "%s", manufacturer);
    snprintf(p->product, sizeof p->product, "%s", product);
    snprintf(p->serial_number, sizeof p->serial_number, "%s", serial_number);
    snprintf(p->vendor_id, sizeof p->vendor_id, "%s", vendor_id);
    snprintf(p->product_id, sizeof p->product_id, "%s", product_id);
    snprintf(p->transport, sizeof p->transport, "%s", transport);
    snprintf(p->location, sizeof p->location, "%s", location);
    g_machine_stamp++;
}

static void pull_out(const char *name)
{
    int i;
    for (i = 0; i < g_machine_count; i++) {
        if (strcmp(g_machine[i].name, name) == 0) {
            memmove(&g_machine[i], &g_machine[i + 1], sizeof g_machine[0] * (size_t)(g_machine_count - i - 1));
            g_machine_count--;
            g_machine_stamp++;
            return;
        }
    }
    printf("FAIL pull_out: there is no %s\n", name);
    g_failures++;
}

/* One made-up device. The test is its other end, and its thread. */
struct srx_native {
    srx_port *port;
    srx_settings set;
};

static struct srx_native g_device;
static int g_opens = 0, g_closes = 0, g_wakes = 0, g_discards = 0;
static const char *g_open_fails = NULL;      /* not NULL: it will not open, and this is why */
static const char *g_configure_fails = NULL; /* the same for new settings, */
static const char *g_signal_fails = NULL;    /* for DTR and RTS, */
static const char *g_break_fails = NULL;     /* and for breaks */
static int g_signal = 0, g_signal_on = -1;   /* the last line set, and to what */
static int g_break_asked = 0;  /* how often it was asked whether it has breaks */
static int g_close_break = 0;  /* what was to be done about a break when it was closed, */
static size_t g_close_free = 0; /* and how much was to be sent then */
static int g_discarded = 0;     /* what it was last told to throw away: 1 what came in, 2 what goes out */
static int g_lines_in = 0;     /* what the device answers when it is asked for its lines; -1 = it cannot say */
static size_t g_system_has = 0; /* bytes the system has taken and not sent, */
static size_t g_system_keeps = 0; /* and how many of them it cannot throw away */

const char *srxi_native_name(void) { return "a made-up system"; }

int srxi_native_canonical(const char *name, char *canonical, size_t size, char *why, size_t why_size)
{
    size_t i;
    if (strchr(name, '?') != NULL) {
        snprintf(why, why_size, "%s", strcmp(name, "??") == 0 ? "" : "a name has no question mark in it");
        return 0;
    }
    for (i = 0; name[i] && i + 1 < size; i++) canonical[i] = (char)(name[i] >= 'a' && name[i] <= 'z' ? name[i] - 32 : name[i]);
    canonical[i] = 0;
    return 1;
}

srx_native *srxi_native_open(const char *canonical, const srx_settings *settings, srx_port *port, char *why,
                             size_t why_size)
{
    (void)canonical;
    /* a port's thread is started in here and wants the lock at once: this
     * hangs if the shim were holding it */
    srxi_lock();
    srxi_unlock();
    if (g_open_fails != NULL) {
        snprintf(why, why_size, "%s", g_open_fails);
        return NULL;
    }
    g_opens++;
    g_device.port = port;
    g_device.set = *settings;
    return &g_device;
}

void srxi_native_close(srx_native *native)
{
    /* the thread is joined in here, and may want the lock to finish */
    srxi_lock();
    g_close_break = srxi_break_now(native->port, 0);
    g_close_free = srxi_tx_waiting(native->port);
    srxi_unlock();
    if (native == &g_device) g_closes++;
}

int srxi_native_configure(srx_native *native, const srx_settings *settings, char *why, size_t why_size)
{
    if (g_configure_fails != NULL) {
        snprintf(why, why_size, "%s", g_configure_fails);
        return 0;
    }
    native->set = *settings;
    return 1;
}

void srxi_native_wake(srx_native *native)
{
    (void)native;
    g_wakes++;
}

int srxi_native_set_signal(srx_native *native, int signal, int on, char *why, size_t why_size)
{
    (void)native;
    if (g_signal_fails != NULL) {
        snprintf(why, why_size, "%s", g_signal_fails);
        return 0;
    }
    g_signal = signal;
    g_signal_on = on;
    return 1;
}

int srxi_native_has_breaks(srx_native *native, char *why, size_t why_size)
{
    (void)native;
    g_break_asked++;
    if (g_break_fails != NULL) snprintf(why, why_size, "%s", g_break_fails);
    return g_break_fails == NULL;
}

int srxi_native_signals(srx_native *native)
{
    (void)native;
    return g_lines_in;
}

void srxi_native_discard(srx_native *native, int input, int output)
{
    (void)native;
    if (input || output) g_discards++;
    g_discarded = (input ? 1 : 0) + (output ? 2 : 0);
    if (output && g_system_has > g_system_keeps) g_system_has = g_system_keeps;
}

size_t srxi_native_out_waiting(srx_native *native)
{
    (void)native;
    return g_system_has;
}

int srxi_native_list(srx_listed_port **list, char *why, size_t why_size)
{
    int count;
    g_listings++;
    *list = NULL;
    if (g_list_fails != NULL) {
        snprintf(why, why_size, "%s", g_list_fails);
        return -1;
    }
    if (g_meanwhile != NULL && g_meanwhile_first) g_meanwhile();
    count = g_machine_count;
    if (count > 0) {
        *list = (srx_listed_port *)malloc(sizeof g_machine[0] * (size_t)count);
        if (*list == NULL) return -1;
        memcpy(*list, g_machine, sizeof g_machine[0] * (size_t)count);
    }
    if (g_meanwhile != NULL && !g_meanwhile_first) g_meanwhile();
    return count;
}

unsigned srxi_native_list_stamp(void) { return g_machine_stamp; }

/* What the device's thread does when bytes come in. */
static size_t arrive(const char *text)
{
    size_t taken;
    srxi_lock();
    taken = srxi_rx_deliver(g_device.port, (const unsigned char *)text, strlen(text));
    srxi_unlock();
    return taken;
}

/* And when the device takes what was written: up to `max` bytes of it, which
 * it was given at `when`. */
static size_t take_at(char *into, size_t max, double when)
{
    unsigned generation = 0;
    size_t count;
    srxi_lock();
    count = srxi_tx_peek(g_device.port, (unsigned char *)into, max, &generation);
    srxi_tx_done(g_device.port, count, generation, when);
    srxi_unlock();
    into[count] = 0;
    return count;
}

static size_t take(char *into, size_t max) { return take_at(into, max, srxi_monotonic_us()); }

/* ------------------------------------------------------------------------- */
/* the list                                                                   */
/* ------------------------------------------------------------------------- */

static void test_list(void)
{
    int before;

    /* a machine with no ports, and nothing asked yet */
    CHECK(srx_ports_changed() == 1);
    CHECK(srx_ports_changed() == 1);
    CHECK(text_is(srx_ports_text(), ""));
    CHECK(error_is(""));
    CHECK(srx_ports_changed() == 0);
    CHECK(text_is(srx_ports_find("Arduino"), ""));
    CHECK(srx_port_known("COM3") == 0);
    CHECK(error_is("there is no serial port named COM3"));

    /* ports, given in no order */
    plug_in("COM10", "USB Serial Port (COM10)", "FTDI", "FT232R USB UART", "A50285BI", "0403", "6001", "usb", "Port_#0002.Hub_#0001");
    plug_in("COM3", "Arduino Uno (COM3)", "Arduino LLC", "Arduino Uno", "55736303831351F0D1C2", "2341", "0043", "usb",
            "Port_#0001.Hub_#0001");
    plug_in("COM1", "Communications Port (COM1)", "(Standard port types)", "", "", "", "", "native", "");
    plug_in("COM12", "USB Serial Port (COM12)", "FTDI", "FT232R USB UART", "A50285BJ", "0403", "6001", "usb", "Port_#0003.Hub_#0001");
    plug_in("COM5", "Standard Serial over Bluetooth link (COM5)", "Microsoft", "", "", "", "", "bluetooth", "");
    CHECK(srx_ports_changed() == 1);
    CHECK(srx_ports_changed() == 1); /* asking is not being told */
    CHECK(text_is(srx_ports_text(), "COM1\nCOM3\nCOM5\nCOM10\nCOM12"));
    CHECK(srx_ports_changed() == 0);

    /* a port found by each thing that is known of it, in any case */
    CHECK(text_is(srx_ports_find("arduino uno"), "COM3"));
    CHECK(text_is(srx_ports_find("ARDUINO LLC"), "COM3"));
    CHECK(text_is(srx_ports_find("ft232r"), "COM10\nCOM12"));
    CHECK(text_is(srx_ports_find("a50285bj"), "COM12"));
    CHECK(text_is(srx_ports_find("2341:0043"), "COM3"));
    CHECK(text_is(srx_ports_find("0403:"), "COM10\nCOM12"));
    CHECK(text_is(srx_ports_find(":6001"), "COM10\nCOM12"));
    CHECK(text_is(srx_ports_find("bluetooth"), "COM5"));
    CHECK(text_is(srx_ports_find("native"), "COM1"));
    CHECK(text_is(srx_ports_find("Hub_#0001"), "COM3\nCOM10\nCOM12"));
    CHECK(text_is(srx_ports_find("COM1"), "COM1\nCOM10\nCOM12"));
    CHECK(text_is(srx_ports_find(":"), "COM3\nCOM10\nCOM12")); /* the two numbers' colon, and only where there are numbers */
    CHECK(text_is(srx_ports_find(""), "COM1\nCOM3\nCOM5\nCOM10\nCOM12"));
    CHECK(text_is(srx_ports_find("no such thing"), ""));
    CHECK(error_is(""));

    /* everything about one */
    CHECK(srx_port_known("com3") == 1);
    CHECK(text_is(srx_port_info("com3", 0), "COM3"));
    CHECK(text_is(srx_port_info("COM3", 1), "Arduino Uno (COM3)"));
    CHECK(text_is(srx_port_info("COM3", 2), "Arduino LLC"));
    CHECK(text_is(srx_port_info("COM3", 3), "Arduino Uno"));
    CHECK(text_is(srx_port_info("COM3", 4), "55736303831351F0D1C2"));
    CHECK(text_is(srx_port_info("COM3", 5), "2341"));
    CHECK(text_is(srx_port_info("COM3", 6), "0043"));
    CHECK(text_is(srx_port_info("COM3", 7), "usb"));
    CHECK(text_is(srx_port_info("COM3", 8), "Port_#0001.Hub_#0001"));
    CHECK(text_is(srx_port_info("COM3", 9), ""));
    CHECK(text_is(srx_port_info("COM3", -1), ""));

    /* asking about every port of a list asks the system once, not once each */
    CHECK(text_is(srx_ports_text(), "COM1\nCOM3\nCOM5\nCOM10\nCOM12"));
    before = g_listings;
    CHECK(srx_port_known("COM1") == 1 && srx_port_known("COM3") == 1 && srx_port_known("COM12") == 1);
    CHECK(text_is(srx_port_info("COM12", 4), "A50285BJ"));
    CHECK(text_is(srx_port_info("COM10", 4), "A50285BI"));
    CHECK(g_listings == before);
}

/* The order of a list is the one a person would put it in: digits by their
 * number, letters whatever their case, and a name before a longer one that
 * begins with it. The same from any order the system gives its ports in. */
static void test_order(void)
{
    static const char *const sorted[16] = {"COM1",
                                           "COM2",
                                           "COM9",
                                           "COM10",
                                           "COM11",
                                           "COM19",
                                           "COM20",
                                           "COM100",
                                           "CU.BLTH",
                                           "CU.BLUETOOTH-INCOMING-PORT",
                                           "CU.USBMODEM1101",
                                           "CU.USBMODEM14101",
                                           "CU.USBMODEM14101A",
                                           "CU.USBMODEMA1", /* a digit before a letter */
                                           "TTYACM0",
                                           "TTYUSB0"};
    char want[400] = "";
    int from, by, i, wrong = 0;
    for (i = 0; i < 16; i++) snprintf(want + strlen(want), sizeof want - strlen(want), "%s%s", i ? "\n" : "", sorted[i]);
    for (by = 1; by < 16; by += 2) { /* every odd stride meets all sixteen */
        for (from = 0; from < 16; from++) {
            g_machine_count = 0;
            for (i = 0; i < 16; i++) plug_in(sorted[(from + i * by) % 16], "", "", "", "", "", "", "native", "");
            if (!text_is(srx_ports_text(), want)) wrong++;
            if (srx_text_size() != (int)strlen(want)) wrong++;
        }
    }
    CHECK(wrong == 0);
    /* found is in the same order, and the case of a letter makes none */
    CHECK(text_is(srx_ports_find("usb"), "CU.USBMODEM1101\nCU.USBMODEM14101\nCU.USBMODEM14101A\nCU.USBMODEMA1\nTTYUSB0"));
    CHECK(srx_text_size() == (int)strlen(srx_text()));
    g_machine_count = 0;
    plug_in("cu.b", "", "", "", "", "", "", "native", "");
    plug_in("cu.C", "", "", "", "", "", "", "native", "");
    plug_in("cu.A", "", "", "", "", "", "", "native", "");
    plug_in("CU.d", "", "", "", "", "", "", "native", "");
    CHECK(text_is(srx_ports_text(), "cu.A\ncu.b\ncu.C\nCU.d"));
    g_machine_count = 0;
    g_machine_stamp++;
}

/* The Arduino is pulled out, and then another board is given its name. */
static void test_comings_and_goings(void)
{
    int before;

    CHECK(text_is(srx_ports_text(), "COM1\nCOM3\nCOM5\nCOM10\nCOM12"));
    CHECK(srx_port_known("COM3") == 1);
    pull_out("COM3");
    /* it is not there, whatever the last listing remembers of it */
    CHECK(srx_port_known("COM3") == 0);
    CHECK(error_is("there is no serial port named COM3"));
    CHECK(text_is(srx_port_info("COM3", 3), ""));
    CHECK(error_is("there is no serial port named COM3"));
    CHECK(srx_port_known("COM10") == 1);
    /* the stack has still to be told: looking one port up is not a list */
    CHECK(srx_ports_changed() == 1);
    CHECK(text_is(srx_ports_find("Arduino"), ""));
    CHECK(srx_ports_changed() == 0);

    plug_in("COM3", "USB-SERIAL CH340 (COM3)", "wch.cn", "USB Serial", "", "1A86", "7523", "usb", "Port_#0001.Hub_#0001");
    CHECK(srx_ports_changed() == 1);
    CHECK(srx_port_known("COM3") == 1);
    CHECK(text_is(srx_port_info("COM3", 5), "1A86"));
    CHECK(srx_ports_changed() == 1);

    /* one board gone and another under the same name, between two calls */
    CHECK(text_is(srx_ports_text(), "COM1\nCOM3\nCOM5\nCOM10\nCOM12"));
    pull_out("COM3");
    plug_in("COM3", "Arduino Mega 2560 (COM3)", "Arduino LLC", "Arduino Mega 2560", "7543931323335150F0A1", "2341", "0042", "usb",
            "Port_#0001.Hub_#0001");
    CHECK(text_is(srx_port_info("COM3", 3), "Arduino Mega 2560"));
    CHECK(srx_ports_changed() == 1);

    /* back to a set of ports the stack has seen: nothing to tell it */
    CHECK(text_is(srx_ports_text(), "COM1\nCOM3\nCOM5\nCOM10\nCOM12"));
    g_machine_stamp += 5;
    CHECK(srx_ports_changed() == 1);
    CHECK(srx_port_known("COM5") == 1);
    g_machine_stamp -= 5;
    CHECK(srx_ports_changed() == 0);

    /* a system that will not say: its reason, or one of the shim's */
    g_machine_stamp++;
    g_list_fails = "the setup database is locked";
    CHECK(text_is(srx_ports_text(), ""));
    CHECK(error_is("the setup database is locked"));
    CHECK(text_is(srx_ports_find("Arduino"), ""));
    CHECK(error_is("the setup database is locked"));
    CHECK(srx_port_known("COM3") == 0);
    CHECK(error_is("the setup database is locked"));
    CHECK(text_is(srx_port_info("COM3", 0), ""));
    CHECK(error_is("the setup database is locked"));
    CHECK(srx_ports_changed() == 1);
    g_list_fails = "";
    CHECK(text_is(srx_ports_text(), ""));
    CHECK(error_is("the system could not list its serial ports"));
    g_list_fails = NULL;
    before = g_listings;
    CHECK(srx_port_known("COM3") == 1);
    CHECK(g_listings == before + 1);

    /* a name that cannot be one */
    CHECK(srx_port_known("COM?") == 0);
    CHECK(error_is("a name has no question mark in it"));
    CHECK(srx_port_known("??") == 0);
    CHECK(error_is("that is not the name of a serial port"));
    CHECK(srx_open("COM?", 9600) == 0);
    CHECK(error_is("a name has no question mark in it"));
}

/* What can happen while the system lists its ports. */
static void a_board_comes(void)
{
    g_meanwhile = NULL; /* once */
    plug_in("COM4", "Arduino Leonardo (COM4)", "Arduino LLC", "Arduino Leonardo", "", "2341", "8036", "usb", "Port_#0004.Hub_#0001");
}

static void a_board_goes(void)
{
    g_meanwhile = NULL;
    pull_out("COM4");
}

static void never_still(void) { g_machine_stamp++; }

/* Ports that come and go WHILE they are listed. A stack that keeps a menu
 * lists them when it is told that they changed, and only then: what it was
 * told must be what the machine had when it was told, or its menu stays
 * wrong until something else is plugged in. */
static void test_while_listing(void)
{
    unsigned without;
    int before;

    /* one comes before the system has read its ports: the stack is told of
     * it, so its coming is no news, and its going is, although the machine
     * is then as it was before */
    CHECK(text_is(srx_ports_text(), "COM1\nCOM3\nCOM5\nCOM10\nCOM12"));
    without = g_machine_stamp;
    g_meanwhile = a_board_comes;
    g_meanwhile_first = 1;
    CHECK(text_is(srx_ports_find("Leonardo"), "COM4"));
    CHECK(srx_ports_changed() == 0);
    pull_out("COM4");
    g_machine_stamp = without;
    CHECK(srx_ports_changed() == 1);

    /* one comes once they are read: they are read again */
    CHECK(text_is(srx_ports_text(), "COM1\nCOM3\nCOM5\nCOM10\nCOM12"));
    g_meanwhile = a_board_comes;
    g_meanwhile_first = 0;
    before = g_listings;
    CHECK(text_is(srx_ports_text(), "COM1\nCOM3\nCOM4\nCOM5\nCOM10\nCOM12"));
    CHECK(g_listings == before + 2);
    CHECK(srx_ports_changed() == 0);

    /* one goes, before and after */
    g_meanwhile = a_board_goes;
    CHECK(text_is(srx_ports_find("Leonardo"), ""));
    CHECK(srx_ports_changed() == 0);
    a_board_comes();
    CHECK(srx_ports_changed() == 1);
    g_meanwhile = a_board_goes;
    g_meanwhile_first = 1;
    CHECK(text_is(srx_ports_find("Leonardo"), ""));
    CHECK(srx_ports_changed() == 0);

    /* and while one port is asked about */
    g_meanwhile = a_board_comes;
    g_meanwhile_first = 0;
    g_machine_stamp++;
    CHECK(srx_port_known("COM4") == 1);
    CHECK(text_is(srx_port_info("COM4", 3), "Arduino Leonardo"));
    CHECK(srx_ports_changed() == 1);
    pull_out("COM4");

    /* a machine whose ports never hold still is not asked for ever. The
     * stack has the last it said, and is told that there is more to know,
     * until they do */
    g_meanwhile = never_still;
    before = g_listings;
    CHECK(text_is(srx_ports_text(), "COM1\nCOM3\nCOM5\nCOM10\nCOM12"));
    CHECK(g_listings == before + 5);
    CHECK(srx_ports_changed() == 1);
    CHECK(srx_port_known("COM5") == 1);
    CHECK(text_is(srx_port_info("COM5", 7), "bluetooth"));
    CHECK(srx_ports_changed() == 1);
    g_meanwhile = NULL;
    CHECK(srx_ports_changed() == 1);
    before = g_listings;
    CHECK(text_is(srx_ports_text(), "COM1\nCOM3\nCOM5\nCOM10\nCOM12"));
    CHECK(g_listings == before + 1);
    CHECK(srx_ports_changed() == 0);
}

/* ------------------------------------------------------------------------- */
/* a device, and every answer it can give                                     */
/* ------------------------------------------------------------------------- */

static void test_device(void)
{
    char got[64], names[80];
    int port, again, i;

    /* it will not open */
    g_open_fails = "COM3 is in use by another program";
    CHECK(srx_open("com3", 9600) == 0);
    CHECK(error_is("COM3 is in use by another program"));
    g_open_fails = "";
    CHECK(srx_open("com3", 9600) == 0);
    CHECK(error_is("the port could not be opened"));
    CHECK(srx_open_count() == 0);
    CHECK(g_opens == 0 && g_closes == 0);
    g_open_fails = NULL;

    /* it does, as the settings say */
    port = srx_open(" com3 ", 57600);
    CHECK(port > 0);
    CHECK(error_is(""));
    CHECK(g_opens == 1);
    CHECK(g_device.set.baud == 57600 && g_device.set.data_bits == 8 && g_device.set.parity == SRX_PARITY_NONE);
    CHECK(g_device.set.stop_bits == 1 && g_device.set.flow == SRX_FLOW_NONE);
    CHECK(text_is(srx_name(port), "COM3"));
    CHECK(srx_setting(port, 5) == 0);
    CHECK(srx_open("COM3", 9600) == 0);
    snprintf(names, sizeof names, "COM3 is already open here (it is port %d); close that first", port);
    CHECK(error_is(names));
    snprintf(names, sizeof names, "%d,COM3", port);
    CHECK(text_is(srx_open_text(), names));
    CHECK(srx_sim_step(port, 1) == 0);
    CHECK(error_is("that is a real port: only a simulated one can be stepped"));
    CHECK(srx_sim_inject(port, 1, 1) == 0);
    CHECK(error_is("that is a real port: only a simulated one takes this"));

    /* new settings, taken and refused: refused, the port keeps the old ones */
    CHECK(srx_set_baud(port, 9600) == 1);
    CHECK(srx_set_format(port, 7, SRX_PARITY_EVEN, 2) == 1);
    CHECK(g_device.set.baud == 9600 && g_device.set.data_bits == 7 && g_device.set.parity == SRX_PARITY_EVEN && g_device.set.stop_bits == 2);
    g_configure_fails = "the driver takes no such speed";
    CHECK(srx_set_baud(port, 12345678) == 0);
    CHECK(error_is("the driver takes no such speed"));
    CHECK(srx_setting(port, 0) == 9600);
    g_configure_fails = "";
    CHECK(srx_set_format(port, 5, SRX_PARITY_MARK, 1) == 0);
    CHECK(error_is("the port refused those settings"));
    CHECK(srx_setting(port, 1) == 7 && srx_setting(port, 2) == SRX_PARITY_EVEN && srx_setting(port, 3) == 2);
    CHECK(srx_set_flow(port, SRX_FLOW_HARDWARE) == 0);
    CHECK(srx_setting(port, 4) == SRX_FLOW_NONE);
    g_configure_fails = NULL;

    /* RTS is the driver's while it runs the flow, and given back on */
    g_signal = 0;
    CHECK(srx_set_signal(port, 2, 0) == 1);
    CHECK(g_signal == SRX_SIGNAL_RTS && g_signal_on == 0);
    CHECK(srx_set_flow(port, SRX_FLOW_HARDWARE) == 1);
    CHECK(srx_set_signal(port, 2, 0) == 0);
    CHECK(error_is("RTS is run by hardware flow control while that is on"));
    g_signal = 0;
    CHECK(srx_set_flow(port, SRX_FLOW_NONE) == 1);
    CHECK(g_signal == SRX_SIGNAL_RTS && g_signal_on == 1);
    CHECK((srx_signals(port) & SRX_SIGNAL_RTS) != 0);

    /* the lines: as the device answers now, or as last told if it cannot say */
    while (srx_event_next(port)) {}
    g_lines_in = SRX_SIGNAL_CTS | SRX_SIGNAL_DCD;
    CHECK((srx_signals(port) & SRX_SIGNALS_IN) == (SRX_SIGNAL_CTS | SRX_SIGNAL_DCD));
    CHECK(srx_event_count(port) == 2);
    g_lines_in = -1;
    CHECK((srx_signals(port) & SRX_SIGNALS_IN) == (SRX_SIGNAL_CTS | SRX_SIGNAL_DCD));
    CHECK(srx_event_count(port) == 2); /* and that is no news */
    CHECK(srx_set_signal(port, 1, 0) == 1);
    CHECK(g_signal == SRX_SIGNAL_DTR && g_signal_on == 0);
    g_lines_in = SRX_SIGNAL_CTS | SRX_SIGNAL_DCD | SRX_SIGNAL_DTR | SRX_SIGNAL_BREAK | 0x4000;
    CHECK(srx_signals(port) == (SRX_SIGNAL_CTS | SRX_SIGNAL_DCD | SRX_SIGNAL_RTS)); /* what goes out is this end's */
    CHECK(srx_event_count(port) == 2);
    g_lines_in = 0;
    CHECK((srx_signals(port) & SRX_SIGNALS_IN) == 0); /* none on is an answer too */
    CHECK(srx_event_count(port) == 4);
    CHECK(srx_set_signal(port, 1, 2) == 1);
    CHECK(g_signal == SRX_SIGNAL_DTR && g_signal_on == 1); /* on is 1 to a device, whatever number was given */
    g_signal_fails = "the driver has no DTR";
    CHECK(srx_set_signal(port, 1, 0) == 0);
    CHECK(error_is("the driver has no DTR"));
    CHECK((srx_signals(port) & SRX_SIGNAL_DTR) != 0);
    g_signal_fails = "";
    CHECK(srx_set_signal(port, 2, 0) == 0);
    CHECK(error_is("the port refused that"));
    CHECK((srx_signals(port) & SRX_SIGNAL_RTS) != 0);
    g_signal_fails = NULL;

    /* bytes out: queued, taken in pieces, and told of once they have gone */
    while (srx_event_next(port)) {}
    g_wakes = 0;
    CHECK(put(port, "hello") == 1);
    CHECK(g_wakes == 1);
    CHECK(srx_write_pending(port) == 5);
    CHECK(take(got, 4) == 4 && text_is(got, "hell"));
    g_system_has = 4;
    CHECK(srx_write_pending(port) == 5); /* one here, four in the system's own queue */
    srxi_lock();
    srxi_report_sent(g_device.port);
    srxi_unlock();
    CHECK(srx_event_count(port) == 0); /* not while one is still here */
    CHECK(take(got, 60) == 1 && text_is(got, "o"));
    g_system_has = 0;
    srxi_lock();
    srxi_report_sent(g_device.port);
    srxi_report_sent(g_device.port);
    srxi_unlock();
    CHECK(srx_event_next(port) == 1 && srx_event_kind(port) == EVT_SENT);
    CHECK(srx_event_count(port) == 0);
    CHECK(srx_status(port, 2) == 5.0);
    /* thrown away here, and in the system: what that had not sent of what it
     * had taken was not sent after all */
    CHECK(put(port, "never") == 1);
    g_system_has = 2;
    g_discards = 0;
    CHECK(srx_discard(port, 2) == 1);
    CHECK(g_discards == 1 && g_discarded == 2);
    CHECK(srx_write_pending(port) == 0);
    CHECK(srx_status(port, 2) == 3.0);
    /* (and what it cannot take back of that goes out, so it was) */
    for (i = 0; i < 2; i++) {
        CHECK(put(port, "12345") == 1 && take(got, 60) == 5);
        g_system_has = 4;
        g_system_keeps = i ? 9 : 3;
        CHECK(srx_discard(port, 2) == 1);
        CHECK(srx_write_pending(port) == (i ? 4 : 3));
        CHECK(srx_status(port, 2) == (i ? 12.0 : 7.0));
        g_system_has = g_system_keeps = 0;
        CHECK(srx_discard(port, 2) == 1);
        CHECK(srx_status(port, 2) == (i ? 12.0 : 7.0));
    }
    g_system_has = 90; /* more than was ever written: a system that does not count well */
    CHECK(srx_discard(port, 2) == 1);
    CHECK(srx_status(port, 2) == 0.0);
    srxi_lock();
    srxi_report_sent(g_device.port);
    srxi_unlock();
    CHECK(srx_event_count(port) == 0); /* the queue is empty, and nothing was sent */
    CHECK(srx_discard(port, 1) == 1 && g_discarded == 1);
    CHECK(srx_discard(port, 3) == 1 && g_discarded == 3);
    /* thrown away while the thread has a copy of it in its hands: what it
     * says it sent then went out, and is not taken off what was written
     * since */
    {
        unsigned generation = 0;
        CHECK(put(port, "old") == 1);
        srxi_lock();
        CHECK(srxi_tx_peek(g_device.port, (unsigned char *)got, 60, &generation) == 3);
        srxi_unlock();
        CHECK(srx_discard(port, 2) == 1);
        CHECK(put(port, "newer") == 1);
        srxi_lock();
        srxi_tx_done(g_device.port, 3, generation, srxi_monotonic_us());
        srxi_unlock();
        CHECK(srx_write_pending(port) == 5);
        CHECK(srx_status(port, 2) == 3.0);
        /* and it cannot have sent more than there was */
        srxi_lock();
        CHECK(srxi_tx_peek(g_device.port, (unsigned char *)got, 60, &generation) == 5 && memcmp(got, "newer", 5) == 0);
        srxi_tx_done(g_device.port, 9, generation, srxi_monotonic_us());
        srxi_unlock();
        CHECK(srx_write_pending(port) == 0);
        CHECK(srx_status(port, 2) == 8.0);
    }

    /* bytes in: a letter whose second byte is late waits a quarter of a
     * second by the machine's own clock, however often it is asked for */
    CHECK(arrive("na\xC3") == 3);
    CHECK(srx_read_text(port) == 2 && text_is(srx_text(), "na"));
    for (i = 0; i < 20; i++) CHECK(srx_read_text(port) == 0);
    CHECK(arrive("\xAFve") == 3);
    CHECK(srx_read_text(port) == 4 && text_is(srx_text(), "\xC3\xAFve"));
    CHECK(arrive("\xC3") == 1);
    CHECK(srx_read_text(port) == 0);
    sleep_ms(300);
    CHECK(srx_read_text(port) == 1 && text_is(srx_text(), "\xC3\x83"));

    /* a buffer that fills: what did not fit is the device's to keep */
    CHECK(srx_set_buffers(port, 64, 64) == 1);
    CHECK(arrive("0123456789012345678901234567890123456789012345678901234567890123456789") == 64);
    CHECK(srx_status(port, 7) == 1.0);
    srxi_lock();
    CHECK(srxi_rx_space(g_device.port) == 0);
    srxi_report_full(g_device.port);
    srxi_report_full(g_device.port);
    srxi_unlock();
    CHECK(srx_event_next(port) == 1 && srx_event_kind(port) == EVT_FULL);
    CHECK(srx_event_count(port) == 0);
    g_wakes = 0;
    CHECK(srx_read(port, 10) == 10);
    CHECK(g_wakes == 1); /* there is room: the thread is told to look again */
    CHECK(srx_status(port, 7) == 0.0);
    CHECK(arrive("0123456789") == 10);
    srxi_lock();
    srxi_report_full(g_device.port);
    srxi_unlock();
    CHECK(srx_event_next(port) == 1 && srx_event_kind(port) == EVT_FULL); /* full again, and told again */
    g_wakes = 0;
    CHECK(srx_set_buffers(port, 65, 64) == 1);
    CHECK(g_wakes == 1); /* room is made this way too */
    CHECK(arrive("ab") == 1);
    srxi_lock();
    srxi_report_full(g_device.port);
    srxi_unlock();
    CHECK(srx_event_next(port) == 1 && srx_event_kind(port) == EVT_FULL);
    CHECK(srx_status(port, 1) == 82.0); /* bytes in all that found room: 7 of text before, 64, 10 and 1 */
    CHECK(srx_discard(port, 1) == 1);

    /* errors, as counts */
    srxi_lock();
    srxi_report_errors(g_device.port, 3, 0, 0, 0);
    srxi_unlock();
    CHECK(srx_event_next(port) == 1 && srx_event_kind(port) == EVT_FRAMING && srx_event_value(port) == 3);
    CHECK(srx_status(port, 3) == 3.0);

    /* the device goes: told once, with its reason; what had come is still
     * there to read, and everything else is refused with that reason */
    CHECK(arrive("last words\nand h") == 16);
    g_lines_in = SRX_SIGNALS_IN;
    srxi_lock();
    srxi_report_lost(g_device.port, "it was unplugged");
    srxi_report_lost(g_device.port, "and then again");
    srxi_unlock();
    CHECK(srx_event_next(port) == 1 && srx_event_kind(port) == EVT_LOST);
    CHECK(srx_event_count(port) == 0);
    CHECK(text_is(srx_lost_reason(port), "it was unplugged"));
    CHECK(srx_status(port, 0) == 0.0);
    CHECK((srx_signals(port) & SRX_SIGNALS_IN) == 0); /* and the device is not asked */
    CHECK(put(port, "x") == 0);
    CHECK(error_is("the port is gone (it was unplugged); close it"));
    CHECK(srx_set_baud(port, 9600) == 0);
    CHECK(error_is("the port is gone (it was unplugged); close it"));
    CHECK(srx_set_signal(port, 1, 0) == 0);
    CHECK(srx_send_break(port, 5) == 0);
    g_discards = 0;
    CHECK(srx_discard(port, 2) == 1);
    CHECK(g_discards == 0);
    CHECK(srx_read_line(port, 0) == 1 && text_is(srx_text(), "last words"));
    CHECK(srx_read_text(port) == 5 && text_is(srx_text(), "and h"));
    CHECK(srx_is_valid(port) == 1);

    /* closed once, however often it is asked for */
    srx_close(port);
    srx_close(port);
    CHECK(g_closes == 1);
    CHECK(srx_is_valid(port) == 0);
    CHECK(srx_open_count() == 0);
    CHECK(text_is(srx_open_text(), ""));
    /* and its name can be opened again, as another port */
    again = srx_open("COM3", 9600);
    CHECK(again > 0 && again != port);
    CHECK(text_is(srx_lost_reason(again), ""));
    CHECK(srx_setting(port, 0) == -1);
    CHECK(srx_close_all() == 1);
    CHECK(g_opens == 2 && g_closes == 2);

    /* lost with no reason given */
    port = srx_open("COM3", 9600);
    srxi_lock();
    srxi_report_lost(g_device.port, "");
    srxi_unlock();
    CHECK(text_is(srx_lost_reason(port), "the device went away"));
    srx_close(port);
    CHECK(srx_open_count() == 0);
}

/* ------------------------------------------------------------------------- */
/* breaks: what the thread of a real port is told of them                     */
/* ------------------------------------------------------------------------- */

static int break_now(size_t held)
{
    int what;
    srxi_lock();
    what = srxi_break_now(g_device.port, held);
    srxi_unlock();
    return what;
}

static double break_wait(double longest)
{
    double wait;
    srxi_lock();
    wait = srxi_break_wait(g_device.port, longest);
    srxi_unlock();
    return wait;
}

/* The thread has turned one on (or could not), or off: when, for the clock. */
static double began(int ok)
{
    srxi_lock();
    srxi_report_break_began(g_device.port, ok);
    srxi_unlock();
    return srxi_monotonic_us();
}

static double ended(void)
{
    srxi_lock();
    srxi_report_break_ended(g_device.port);
    srxi_unlock();
    return srxi_monotonic_us();
}

static size_t may_go(void)
{
    size_t count;
    srxi_lock();
    count = srxi_tx_waiting(g_device.port);
    srxi_unlock();
    return count;
}

static int out_left(void)
{
    int left;
    srxi_lock();
    left = srxi_out_left(g_device.port);
    srxi_unlock();
    return left;
}

/* The thread is told to wait until a moment that lies between these two (or
 * not at all, if that has gone by). */
static int waits_until(double from, double to)
{
    double before = srxi_monotonic_us(), wait = break_wait(1e12), after = srxi_monotonic_us();
    from = from > after ? from - after : 0.0;
    to = to > before ? to - before : 0.0;
    if (wait > from - 2.0 && wait < to + 2.0) return 1;
    printf("NOTE it is to wait %.0f microseconds, and not %.0f to %.0f\n", wait, from, to);
    return 0;
}

static int g_port;
static int has_break(void) { return (srx_signals(g_port) & SRX_SIGNAL_BREAK) != 0; }

/* A break is asked for, and the thread told to turn it on at once. */
static int begins(int milliseconds) { return srx_send_break(g_port, milliseconds) == 1 && break_now(0) == 1; }

#define A_REST 40 /* longer than the wire rests after a break at 300 baud */

/* The one that is on is ended, and all is quiet again. */
static void quiet(void)
{
    CHECK(srx_set_signal(g_port, 3, 0) == 1 && break_now(0) == -1);
    ended();
    sleep_ms(A_REST);
    CHECK(srx_discard(g_port, 2) == 1 && !out_left() && break_now(0) == 0);
}

static void test_breaks(void)
{
    static unsigned char many[5000];
    static char got[5001];
    const double byte_us = 10e6 / 300.0; /* at 300 baud */
    double before, after, wait;
    int i, what;

    g_port = srx_open("COM3", 300);
    CHECK(break_now(0) == 0 && break_wait(5000.0) == 5000.0);
    CHECK(!out_left() && !has_break());
    CHECK(put(g_port, "x") == 1 && out_left());
    CHECK(srx_discard(g_port, 2) == 1 && !out_left());

    /* a device that has none says so when one is asked for, and then none waits */
    g_break_fails = "the driver has no breaks";
    CHECK(srx_send_break(g_port, 100) == 0 && error_is("the driver has no breaks"));
    CHECK(srx_set_signal(g_port, 3, 1) == 0 && error_is("the driver has no breaks"));
    CHECK(srx_set_signal(g_port, 3, 0) == 1); /* (and none is on) */
    g_break_fails = "";
    CHECK(srx_send_break(g_port, 100) == 0 && error_is("the port refused that"));
    CHECK(break_now(0) == 0 && !out_left() && !has_break());
    g_break_fails = NULL;

    /* one with nothing before it: on now, for as long as was asked from when
     * it is on, and then off, whatever the system holds */
    g_wakes = g_break_asked = 0;
    CHECK(srx_send_break(g_port, 100) == 1);
    CHECK(g_wakes == 1 && g_break_asked == 1);
    CHECK(has_break() && out_left());
    CHECK(break_wait(5000.0) == 0.0);
    CHECK(break_now(0) == 1);
    CHECK(has_break() && out_left());
    CHECK(put(g_port, "HI") == 1);
    CHECK(may_go() == 0);
    sleep_ms(20);
    before = srxi_monotonic_us();
    after = began(1);
    CHECK(waits_until(before + 100000.0, after + 100000.0));
    CHECK(break_wait(0.0) == 0.0);
    while ((what = break_now(0)) == 0) {
        CHECK(may_go() == 0 && has_break());
        sleep_ms(1);
    }
    CHECK(what == -1 && srxi_monotonic_us() - before >= 100000.0);
    CHECK(!has_break() && out_left() && may_go() == 0);
    CHECK(break_wait(5000.0) == 0.0); /* it is to be turned off now */
    /* and then the wire rests for the time of a byte */
    before = srxi_monotonic_us();
    after = ended();
    CHECK(waits_until(before + byte_us, after + byte_us));
    while (may_go() == 0) {
        CHECK(break_now(0) == 0);
        sleep_ms(1);
    }
    CHECK(srxi_monotonic_us() - before >= byte_us);
    CHECK(may_go() == 2 && break_wait(5000.0) == 5000.0);

    /* one that comes after bytes waits until the device has taken them, and
     * then until they have gone at the port's speed */
    CHECK(srx_send_break(g_port, 10000) == 1 && put(g_port, "JKL") == 1);
    CHECK(may_go() == 2 && break_now(0) == 0 && break_wait(5000.0) == 5000.0);
    before = srxi_monotonic_us();
    CHECK(take(got, 60) == 2 && strcmp(got, "HI") == 0);
    after = srxi_monotonic_us();
    CHECK(may_go() == 0);
    CHECK(waits_until(before + 2 * byte_us, after + 2 * byte_us)); /* the system has them still, or has not been asked */
    while ((what = break_now(0)) == 0) {
        CHECK(waits_until(before + 2 * byte_us, after + 2 * byte_us));
        sleep_ms(1);
    }
    CHECK(what == 1 && srxi_monotonic_us() - before >= 2 * byte_us);
    began(1);
    quiet();

    /* a device that says yes and then refuses: there was no break, and what
     * was written after it goes at once */
    CHECK(begins(10000) && put(g_port, "x") == 1);
    began(0);
    CHECK(!has_break() && may_go() == 1 && break_now(0) == 0);
    CHECK(srx_discard(g_port, 2) == 1);

    /* asked for in the middle of another, or right after it: the device is
     * not asked again whether it has them */
    g_break_asked = 0;
    CHECK(begins(10000) && srx_send_break(g_port, 9000) == 1);
    before = srxi_monotonic_us();
    after = began(1);
    CHECK(waits_until(before + 9000000.0, after + 9000000.0));
    before = srxi_monotonic_us();
    CHECK(srx_send_break(g_port, 8000) == 1);
    after = srxi_monotonic_us();
    CHECK(waits_until(before + 8000000.0, after + 8000000.0));
    CHECK(srx_set_signal(g_port, 3, 1) == 1); /* no end */
    CHECK(break_now(0) == 0 && break_wait(1e12) == 1e12);
    CHECK(put(g_port, "x") == 1 && srx_send_break(g_port, 7000) == 1);
    CHECK(break_wait(1e12) == 1e12);
    CHECK(srx_set_signal(g_port, 3, 0) == 1 && srx_send_break(g_port, 6000) == 1);
    CHECK(g_break_asked == 1);
    CHECK(break_now(0) == -1 && has_break());
    ended();
    while (may_go() == 0) sleep_ms(1);
    CHECK(may_go() == 1 && take_at(got, 60, srxi_monotonic_us() - 1e6) == 1);
    CHECK(break_now(0) == 1);

    /* ended by the stack while the thread is still turning it on: it is
     * turned off next, if the device did it, and is no matter if not */
    g_wakes = 0;
    CHECK(srx_set_signal(g_port, 3, 0) == 1 && !has_break() && out_left());
    CHECK(g_wakes == 1);
    began(1);
    CHECK(!has_break() && may_go() == 0);
    CHECK(break_now(0) == -1);
    ended();
    sleep_ms(A_REST);
    CHECK(begins(10000) && srx_set_signal(g_port, 3, 0) == 1);
    began(0);
    CHECK(!out_left() && break_now(0) == 0 && put(g_port, "x") == 1 && may_go() == 1);
    CHECK(srx_discard(g_port, 2) == 1);
    /* another that was asked for in that moment comes after it */
    CHECK(begins(10000) && srx_set_signal(g_port, 3, 0) == 1 && srx_send_break(g_port, 5000) == 1);
    began(1);
    CHECK(break_now(0) == -1 && has_break());
    before = srxi_monotonic_us();
    after = ended();
    CHECK(waits_until(before + byte_us, after + byte_us));
    while ((what = break_now(0)) == 0) sleep_ms(1);
    CHECK(what == 1 && srxi_monotonic_us() - before >= byte_us);
    before = srxi_monotonic_us();
    after = began(1);
    CHECK(waits_until(before + 5000000.0, after + 5000000.0));
    /* thrown away output does not end it, nor bring on one that waits */
    CHECK(put(g_port, "x") == 1 && srx_send_break(g_port, 7000) == 1);
    CHECK(srx_discard(g_port, 2) == 1 && has_break() && break_now(0) == 0);
    CHECK(waits_until(before + 5000000.0, after + 5000000.0));
    quiet();
    CHECK(begins(9999) && srx_discard(g_port, 2) == 1 && has_break());
    began(1);
    CHECK(has_break() && break_now(0) == 0);
    quiet();

    /* THE WIRE. Bytes that the device was given a while ago have gone, */
    CHECK(put(g_port, "0123456789") == 1 && srx_send_break(g_port, 5000) == 1);
    before = srxi_monotonic_us();
    CHECK(take_at(got, 60, before - 8 * byte_us) == 10);
    CHECK(waits_until(before + 2 * byte_us, before + 2 * byte_us));
    CHECK(srx_discard(g_port, 2) == 1);
    CHECK(put(g_port, "0123456789") == 1 && srx_send_break(g_port, 5000) == 1);
    CHECK(take_at(got, 60, srxi_monotonic_us() - 10 * byte_us - 1.0) == 10);
    /* unless the system says that it still has some: then it is asked
     * again soon, and after a tenth of a second as ever */
    before = srxi_monotonic_us();
    wait = break_wait(25000.0);
    CHECK(wait == 3000.0 || (wait == 25000.0 && srxi_monotonic_us() - before > 90000.0));
    CHECK(break_now(1) == 0);
    wait = break_wait(25000.0);
    CHECK(wait == 3000.0 || (wait == 25000.0 && srxi_monotonic_us() - before > 90000.0));
    CHECK(break_wait(2000.0) == 2000.0);
    sleep_ms(110);
    CHECK(break_now(1) == 0 && break_wait(25000.0) == 25000.0);
    CHECK(break_now(0) == 1);
    began(1);
    quiet();
    /* two lots one after the other take the time of both */
    before = srxi_monotonic_us();
    CHECK(put(g_port, "0123456789") == 1 && take_at(got, 60, before) == 10);
    CHECK(put(g_port, "01234") == 1 && take_at(got, 60, before + 3 * byte_us) == 5);
    CHECK(srx_send_break(g_port, 5000) == 1);
    CHECK(waits_until(before + 15 * byte_us, before + 15 * byte_us));
    /* one that is to go at once goes when the output has been thrown away */
    CHECK(srx_discard(g_port, 2) == 1 && !has_break());
    CHECK(begins(5000));
    began(1);
    quiet();
    /* A board that is a USB device itself takes them as fast as it likes. It
     * is not waited for any longer than a chip can have something left: 640
     * bytes, or as many as it was given since the wire was last free. */
    before = srxi_monotonic_us();
    CHECK(srx_write(g_port, many, 5000) == 1 && take_at(got, 5000, before) == 5000);
    CHECK(srx_send_break(g_port, 5000) == 1);
    CHECK(waits_until(before + 5000 * byte_us, before + 5000 * byte_us));
    before = srxi_monotonic_us();
    CHECK(break_now(0) == 0);
    after = srxi_monotonic_us();
    CHECK(waits_until(before + 640 * byte_us, after + 640 * byte_us));
    CHECK(srx_discard(g_port, 2) == 1 && break_now(0) == 0);
    before = srxi_monotonic_us();
    for (i = 0; i < 2; i++) CHECK(srx_write(g_port, many, 500) == 1 && take_at(got, 5000, before) == 500);
    CHECK(srx_send_break(g_port, 5000) == 1);
    before = srxi_monotonic_us();
    CHECK(break_now(0) == 0);
    after = srxi_monotonic_us();
    CHECK(waits_until(before + 640 * byte_us, after + 640 * byte_us));
    CHECK(srx_discard(g_port, 2) == 1);

    /* FLOW CONTROL can hold bytes up on the way, and nobody says for how
     * long: then only what a chip can have left counts, from when the system
     * has nothing. By the line for that it is known while it lasts. */
    CHECK(srx_set_flow(g_port, SRX_FLOW_SOFTWARE) == 1);
    for (i = 0; i < 4; i++) {
        static const int flows[4] = {SRX_FLOW_SOFTWARE, SRX_FLOW_HARDWARE, SRX_FLOW_HARDWARE, SRX_FLOW_HARDWARE};
        CHECK(srx_set_flow(g_port, flows[i]) == 1);
        g_lines_in = i < 2 ? -1 : (i == 2 ? 0 : SRX_SIGNAL_CTS);
        srx_signals(g_port); /* (the thread asks for them and tells of them) */
        CHECK(put(g_port, "0123456789") == 1 && take_at(got, 60, srxi_monotonic_us() - 1e6) == 10);
        CHECK(srx_send_break(g_port, 5000) == 1);
        before = srxi_monotonic_us();
        CHECK(break_now(0) == 0);
        after = srxi_monotonic_us();
        CHECK(waits_until(before + 10 * byte_us, after + 10 * byte_us));
        sleep_ms(20);
        if (i == 2) before = srxi_monotonic_us();
        what = break_now(0);
        CHECK(what == 0 || srxi_monotonic_us() - before > 10 * byte_us);
        if (i == 2) after = srxi_monotonic_us();
        if (what == 0) CHECK(waits_until(before + 10 * byte_us, after + 10 * byte_us));
        /* a system that has something again was not done yet: from when it is */
        CHECK(srx_discard(g_port, 2) == 1 && break_now(0) == 0);
        CHECK(put(g_port, "0123456789") == 1 && take_at(got, 60, srxi_monotonic_us() - 1e6) == 10);
        CHECK(srx_send_break(g_port, 5000) == 1 && break_now(0) == 0);
        sleep_ms(2);
        CHECK(break_now(4) == 0);
        before = srxi_monotonic_us();
        CHECK(break_now(0) == 0);
        after = srxi_monotonic_us();
        CHECK(waits_until(before + 10 * byte_us, after + 10 * byte_us));
        CHECK(srx_discard(g_port, 2) == 1);
        /* (with nothing before it, none is held up) */
        CHECK(begins(5000));
        began(1);
        quiet();
    }
    /* once the wire was free, what went before is not counted again */
    CHECK(srx_write(g_port, many, 600) == 1 && take(got, 5000) == 600);
    CHECK(break_now(0) == 0);
    CHECK(srx_discard(g_port, 2) == 1 && break_now(0) == 0);
    CHECK(put(g_port, "012") == 1 && take(got, 60) == 3 && srx_send_break(g_port, 5000) == 1);
    before = srxi_monotonic_us();
    CHECK(break_now(0) == 0);
    after = srxi_monotonic_us();
    CHECK(waits_until(before + 3 * byte_us, after + 3 * byte_us));
    while (break_now(0) == 0) sleep_ms(1);
    began(1);
    quiet();
    CHECK(put(g_port, "0") == 1 && take(got, 60) == 1);
    CHECK(break_now(0) == 0);
    sleep_ms(A_REST);
    CHECK(break_now(0) == 0); /* (it has been seen to be free) */
    CHECK(put(g_port, "01") == 1 && take(got, 60) == 2 && srx_send_break(g_port, 5000) == 1);
    before = srxi_monotonic_us();
    CHECK(break_now(0) == 0);
    after = srxi_monotonic_us();
    CHECK(waits_until(before + 2 * byte_us, after + 2 * byte_us));
    CHECK(srx_discard(g_port, 2) == 1);
    CHECK(srx_set_flow(g_port, SRX_FLOW_NONE) == 1);

    /* a thread that says it sent more than was before the break */
    {
        unsigned generation = 0;
        CHECK(put(g_port, "abc") == 1 && srx_send_break(g_port, 5000) == 1 && put(g_port, "def") == 1);
        srxi_lock();
        CHECK(srxi_tx_peek(g_device.port, (unsigned char *)got, 60, &generation) == 3);
        srxi_tx_done(g_device.port, 5, generation, srxi_monotonic_us() - 1e6);
        srxi_unlock();
        CHECK(may_go() == 0 && break_now(0) == 1);
        began(1);
        CHECK(srx_set_signal(g_port, 3, 0) == 1 && break_now(0) == -1);
        ended();
        while (may_go() == 0) sleep_ms(1);
        CHECK(may_go() == 1);
        CHECK(take(got, 60) == 1 && strcmp(got, "f") == 0);
        CHECK(srx_discard(g_port, 2) == 1);
    }

    /* CLOSED. One that only the stack could have ended is over, and one of
     * those that has not begun does not; one with a time is let go on. */
    for (i = 0; i < 4; i++) {
        CHECK(i & 1 ? srx_send_break(g_port, 5000) == 1 : srx_set_signal(g_port, 3, 1) == 1);
        CHECK(put(g_port, "ab") == 1);
        CHECK(srx_set_signal(g_port, 3, 1) == 1 && put(g_port, "cd") == 1 && srx_send_break(g_port, 5) == 1);
        if (i < 2) {
            CHECK(break_now(0) == 1);
            began(1);
        }
        srx_close(g_port);
        CHECK(g_close_break == (i == 0 ? -1 : (i == 1 ? 0 : (i == 2 ? 0 : 1))));
        CHECK(g_close_free == (i == 2 ? 4 : 0));
        g_port = srx_open("COM3", 300);
    }

    /* the device goes, and with it the break and those that wait */
    CHECK(begins(5000));
    began(1);
    CHECK(put(g_port, "x") == 1 && srx_send_break(g_port, 5000) == 1);
    srxi_lock();
    srxi_report_lost(g_device.port, "it was unplugged");
    srxi_unlock();
    CHECK(!has_break() && break_now(0) == 0 && break_wait(5000.0) == 5000.0);
    CHECK(srx_send_break(g_port, 5) == 0 && error_is("the port is gone (it was unplugged); close it"));
    CHECK(srx_set_signal(g_port, 3, 0) == 0);
    srx_close(g_port);
    CHECK(srx_open_count() == 0);
}

int main(void)
{
    /* what was printed survives a crash (not _IOLBF: Microsoft's runtime has
     * no line buffering, and ends a program that asks for it with size 0) */
    setvbuf(stdout, NULL, _IONBF, 0);
    CHECK(strstr(srx_library_version(), "a made-up system") != NULL);
    test_order();
    test_list();
    test_comings_and_goings();
    test_while_listing();
    test_device();
    test_breaks();
    if (g_failures) {
        printf("serialxt backend test: %d of %d checks FAILED\n", g_failures, g_checks);
        return 1;
    }
    printf("serialxt backend test: OK - %d checks\n", g_checks);
    return 0;
}
