/*
 * winlist_test.c - how the Windows listing reads what Windows says of a
 * device, on devices this machine does not have.
 *
 * Windows names every device with an INSTANCE ID, and most of what a
 * listing tells of a COM port is read out of one: a USB device's numbers
 * and serial number, and which of a Bluetooth device's two ports reaches
 * it. No machine that runs the tests has an Arduino, an FTDI adapter or a
 * Bluetooth board, so this file gives the functions that read those ids the
 * ids themselves, one of each kind. They are private to src/serial_win.c,
 * which is compiled into this program for that (the #include below).
 *
 * This shows the reading of an id, not that Windows gives such an id: the
 * kinds here are the documented ones and ones seen on machines with such
 * devices. The serial numbers and addresses are made up.
 *
 * Windows only; built and run by ctest. It opens nothing.
 */
#include "../src/serial_win.c"

#include "srx_exports.h"

static int g_checks = 0;
static int g_failures = 0;

#define CHECK(condition) \
    do { \
        g_checks++; \
        if (!(condition)) { \
            g_failures++; \
            printf("FAIL line %d: %s\n", __LINE__, #condition); \
        } \
    } while (0)

static void same(int line, const char *what, const char *got, const char *want)
{
    g_checks++;
    if (strcmp(got, want) == 0) return;
    g_failures++;
    printf("FAIL line %d: %s is [%s] and not [%s]\n", line, what, got, want);
}

static const char *number(const char *text, const char *key)
{
    static char into[8];
    hex4_after(text, key, into, sizeof into);
    return into;
}

static const char *serial(const char *instance)
{
    static char into[128];
    serial_from_instance(instance, into, sizeof into);
    return into;
}

#define NUMBERS(text, vendor, product) \
    do { \
        same(__LINE__, "the vendor in " text, number(text, "VID"), vendor); \
        same(__LINE__, "the product in " text, number(text, "PID"), product); \
    } while (0)

#define SERIAL(instance, want) same(__LINE__, "the serial number in " instance, serial(instance), want)

static void test_usb(void)
{
    /* hardware ids, as the setup database lists them */
    NUMBERS("USB\\VID_2341&PID_0043&REV_0001", "2341", "0043");
    NUMBERS("USB\\VID_2341&PID_8036&REV_0100&MI_00", "2341", "8036");
    NUMBERS("usb\\vid_1a86&pid_7523", "1A86", "7523");
    NUMBERS("FTDIBUS\\COMPORT&VID_0403&PID_6001", "0403", "6001");
    NUMBERS("FTDIBUS\\VID_0403+PID_6010+FT5ABCDEB\\0000", "0403", "6010");
    NUMBERS("ACPI\\PNP0501", "", "");
    NUMBERS("USB\\VID_12", "", "");
    NUMBERS("", "", "");

    /* an Arduino Uno has a number of its own */
    SERIAL("USB\\VID_2341&PID_0043\\55736303831351F0D1C2", "55736303831351F0D1C2");
    /* a CH340 has none, and what Windows puts there instead is its own */
    SERIAL("USB\\VID_1A86&PID_7523\\5&1D2F3A4B&0&2", "");
    /* one function of a board with several: the number is its parent's */
    SERIAL("USB\\VID_2341&PID_8036&MI_00\\6&2A3B4C5D&0&0000", "");
    SERIAL("USB\\VID_2341&PID_8036\\HIDPC", "HIDPC");
    /* FTDI's driver writes its own ids: the number, then the port's letter */
    SERIAL("FTDIBUS\\VID_0403+PID_6001+A50285BIA\\0000", "A50285BI");
    SERIAL("FTDIBUS\\VID_0403+PID_6010+FT5ABCDEA\\0000", "FT5ABCDE");
    SERIAL("FTDIBUS\\VID_0403+PID_6010+FT5ABCDEB\\0000", "FT5ABCDE");
    /* and for a chip that has none, what Windows made up, which changes with
     * the socket the adapter is plugged into */
    SERIAL("FTDIBUS\\VID_0403+PID_6001+5&2E1B8CF2&0&1\\0000", "");
    SERIAL("FTDIBUS\\VID_0403+PID_6001\\0000", "");
    SERIAL("ACPI\\PNP0501\\1", "1");
    SERIAL("", "");
}

#define BLUETOOTH "BTHENUM\\{00001101-0000-1000-8000-00805F9B34FB}_LOCALMFG&0000\\7&2A4F5D3C&0&"

static void test_bluetooth(void)
{
    char address[32];
    srx_listed_port port;

    CHECK(address_from_instance(BLUETOOTH "98D331F51A2B_C00000000", address, sizeof address) == 1);
    same(__LINE__, "the address", address, "98:D3:31:F5:1A:2B");
    CHECK(address_from_instance("BTHENUM\\{00001101-0000-1000-8000-00805F9B34FB}_VID&00010001_PID&0001\\8&1b2c3d4e&0&00066 67d800c_C00000000",
                                address, sizeof address) == -1);
    same(__LINE__, "the address", address, "");
    CHECK(address_from_instance("bthenum\\{00001101-0000-1000-8000-00805f9b34fb}_vid&00010001_pid&0001\\8&1b2c3d4e&0&0006667d800c_c00000000",
                                address, sizeof address) == 1);
    same(__LINE__, "the address", address, "00:06:66:7D:80:0C");
    CHECK(address_from_instance(BLUETOOTH "000000000000_00000001", address, sizeof address) == 0);
    same(__LINE__, "the address", address, "");
    CHECK(address_from_instance("USB\\VID_1A86&PID_7523\\5&1D2F3A4B&0&2", address, sizeof address) == -1);
    CHECK(address_from_instance(BLUETOOTH "98D331F51A2B", address, sizeof address) == -1);
    same(__LINE__, "the address", address, "");
    CHECK(address_from_instance(BLUETOOTH "98D331F51A2B_C00000000", address, 17) == -1);
    CHECK(address_from_instance("", address, sizeof address) == -1);

    /* the port that waits for devices to connect says that it does */
    memset(&port, 0, sizeof port);
    snprintf(port.description, sizeof port.description, "Standard Serial over Bluetooth link");
    describe_bluetooth(BLUETOOTH "000000000000_00000001", &port);
    same(__LINE__, "the incoming port", port.description, "Standard Serial over Bluetooth link (for incoming connections)");
    same(__LINE__, "its place", port.location, "");
    same(__LINE__, "its product", port.product, "");
    /* the one that reaches a device says where the device is, and its name if
     * this PC is paired with it (it is not: nobody has this address) */
    memset(&port, 0, sizeof port);
    snprintf(port.description, sizeof port.description, "Standard Serial over Bluetooth link");
    describe_bluetooth(BLUETOOTH "0000000000FE_C00000000", &port);
    same(__LINE__, "the outgoing port", port.description, "Standard Serial over Bluetooth link");
    same(__LINE__, "its place", port.location, "00:00:00:00:00:FE");
    same(__LINE__, "its product", port.product, "");
    /* an id of a kind never seen changes nothing */
    memset(&port, 0, sizeof port);
    snprintf(port.description, sizeof port.description, "Something else");
    describe_bluetooth("BTHENUM\\SOMETHING\\1", &port);
    same(__LINE__, "a port of no known kind", port.description, "Something else");
}

static void test_names(void)
{
    static const char *const good[][2] = {{"COM3", "COM3"},       {"com3", "COM3"},  {"COM3:", "COM3"}, {"\\\\.\\COM12", "COM12"},
                                          {"//./com4", "COM4"},   {"CNCA0", "CNCA0"}, {"cncb0:", "CNCB0"}};
    static const char *const bad[] = {"", ":", "C:\\port", "COM3 COM4", "\\\\.\\", "COM3\\..\\COM4", "\\\\server\\COM3", "caf\xC3\xA9"};
    char canonical[256], why[256], cut[6];
    size_t i;
    for (i = 0; i < sizeof good / sizeof good[0]; i++) {
        CHECK(srxi_native_canonical(good[i][0], canonical, sizeof canonical, why, sizeof why) == 1);
        same(__LINE__, good[i][0], canonical, good[i][1]);
    }
    for (i = 0; i < sizeof bad / sizeof bad[0]; i++) {
        why[0] = 0;
        CHECK(srxi_native_canonical(bad[i], canonical, sizeof canonical, why, sizeof why) == 0);
        CHECK(strstr(why, "is not the name of a serial port") != NULL);
    }
    /* text too long for its room is cut between two characters */
    utf8_from_wide(L"\x00E9\x00E9\x00E9", cut, sizeof cut);
    same(__LINE__, "three letters of two bytes in room for five", cut, "\xC3\xA9\xC3\xA9");
    utf8_from_wide(L"abcde", cut, sizeof cut);
    same(__LINE__, "five letters in room for five", cut, "abcde");
}

/* The set of ports is stamped by all of it: a port's device and its name. */
static void test_stamp(void)
{
    unsigned a = 1, b = 1, c = 1;
    stamp_one("\\Device\\USBSER000", "COM3", &a);
    stamp_one("\\Device\\Serial0", "COM1", &a);
    stamp_one("\\Device\\Serial0", "COM1", &b);
    stamp_one("\\Device\\USBSER000", "COM3", &b);
    stamp_one("\\Device\\VCP0", "COM3", &c);
    stamp_one("\\Device\\Serial0", "COM1", &c);
    CHECK(a == b); /* in whatever order they are listed */
    CHECK(a != c); /* another device under the same name */
}

int main(void)
{
    /* what was printed survives a crash (not _IOLBF: Microsoft's runtime has
     * no line buffering, and ends a program that asks for it with size 0) */
    setvbuf(stdout, NULL, _IONBF, 0);
    test_usb();
    test_bluetooth();
    test_names();
    test_stamp();
    if (g_failures) {
        printf("serialxt Windows listing test: %d of %d checks FAILED\n", g_failures, g_checks);
        return 1;
    }
    printf("serialxt Windows listing test: OK - %d checks\n", g_checks);
    return 0;
}
