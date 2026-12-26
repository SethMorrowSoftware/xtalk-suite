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
static const char *g_signal_fails = NULL;    /* for DTR, RTS and breaks */
static int g_signal = 0, g_signal_on = -1;   /* the last line set, and to what */
static int g_break_ms = -1;
static int g_discarded = 0;     /* what it was last told to throw away: 1 what came in, 2 what goes out */
static int g_lines_in = 0;     /* what the device answers when it is asked for its lines; -1 = it cannot say */
static size_t g_system_has = 0; /* bytes the system has taken and not sent */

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

int srxi_native_break(srx_native *native, int on, int milliseconds, char *why, size_t why_size)
{
    if (!srxi_native_set_signal(native, SRX_SIGNAL_BREAK, on, why, why_size)) return 0;
    g_break_ms = milliseconds;
    return 1;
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
    if (output) g_system_has = 0;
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

/* And when the device takes what was written: up to `max` bytes of it. */
static size_t take(char *into, size_t max)
{
    unsigned generation = 0;
    size_t count;
    srxi_lock();
    count = srxi_tx_peek(g_device.port, (unsigned char *)into, max, &generation);
    srxi_tx_done(g_device.port, count, generation);
    srxi_unlock();
    into[count] = 0;
    return count;
}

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
    CHECK(srx_set_signal(port, 3, 1) == 0);
    CHECK(error_is("the port refused that"));
    CHECK(srx_send_break(port, 100) == 0);
    CHECK(error_is("the port refused that"));
    CHECK((srx_signals(port) & SRX_SIGNAL_BREAK) == 0);
    g_signal_fails = NULL;
    CHECK(srx_set_signal(port, 3, 1) == 1); /* held: no time is given with it */
    CHECK(g_signal == SRX_SIGNAL_BREAK && g_signal_on == 1 && g_break_ms == 0);
    g_break_ms = -1;
    CHECK(srx_set_signal(port, 3, 0) == 1);
    CHECK(g_signal == SRX_SIGNAL_BREAK && g_signal_on == 0 && g_break_ms == 0);
    CHECK(srx_send_break(port, 100) == 1);
    CHECK(g_signal_on == 1 && g_break_ms == 100);
    CHECK((srx_signals(port) & SRX_SIGNAL_BREAK) != 0);
    srxi_lock();
    srxi_report_break_ended(g_device.port);
    srxi_unlock();
    CHECK((srx_signals(port) & SRX_SIGNAL_BREAK) == 0);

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
    g_system_has = 9; /* more than was ever written: a system that does not count well */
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
        srxi_tx_done(g_device.port, 3, generation);
        srxi_unlock();
        CHECK(srx_write_pending(port) == 5);
        CHECK(srx_status(port, 2) == 3.0);
        /* and it cannot have sent more than there was */
        srxi_lock();
        CHECK(srxi_tx_peek(g_device.port, (unsigned char *)got, 60, &generation) == 5 && memcmp(got, "newer", 5) == 0);
        srxi_tx_done(g_device.port, 9, generation);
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
    if (g_failures) {
        printf("serialxt backend test: %d of %d checks FAILED\n", g_failures, g_checks);
        return 1;
    }
    printf("serialxt backend test: OK - %d checks\n", g_checks);
    return 0;
}
