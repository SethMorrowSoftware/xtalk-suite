/*
 * sysfs_test.c - how the Linux listing reads the kernel, on devices this
 * machine does not have.
 *
 * src/serial_posix.c finds the serial ports in /sys/class/tty and says what
 * each is from the folders behind it. A machine that runs the tests has no
 * Arduino, no USB adapter and no Bluetooth board, so here that file is
 * compiled with two folders of the test's own in their place
 * (SRX_SYSFS_TTY and SRX_DEV_NODES), and this program lays the folders out
 * as the kernel does: the class folder of links, the device tree they lead
 * into, and each tty's `device` link back up to what it belongs to. The
 * listing is then asked for through the library's own calls.
 *
 * The devices:
 *   ttyACM0   an Arduino Uno, a USB modem device (the interface itself is
 *             the tty's device), with no product string, as an Uno has none
 *   ttyUSB0   a CP2102 adapter behind a hub (the usb-serial kind, one
 *             folder deeper), whose hub must not be taken for it
 *   ttyUSB10  the second port of one FT2232H: the interface says which
 *   ttyUSB2   an adapter whose node in /dev is not there: not listed
 *   ttyACM1   a board with a name too long for its room
 *   ttyS0     a UART on the board, by the older layout and
 *   ttyAMA0   a Raspberry Pi's, by the newer one
 *   ttyS1     the 8250 driver's place for a UART that is not there
 *   rfcomm0   a Bluetooth port that is bound and not connected: no device
 *   rfcomm1   one that is connected through a radio on USB: the radio's
 *             numbers must not be taken for the port's
 *   ttyGS0    this machine as somebody's USB device: never a device behind it
 *   console, ptmx, tty1: no serial ports
 *
 * This shows the reading of a layout, and the layout is written here from
 * the kernel's sources and from machines with such devices, not read from a
 * device while the test runs. Linux only; built and run by ctest.
 */
#include <errno.h>
#include <fcntl.h>
#include <ftw.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include "srx_exports.h"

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

/* A text the library returned, and what it should be. */
#define IS(got, want) \
    do { \
        const char *value = (got); \
        g_checks++; \
        if (value == NULL || strcmp(value, (want)) != 0) { \
            g_failures++; \
            printf("FAIL line %d: %s is [%s] and not [%s]\n", __LINE__, #got, value ? value : "NULL", (want)); \
        } \
    } while (0)

static void stop(const char *what, const char *path)
{
    printf("FAIL setting up: %s %s: %s\n", what, path, strerror(errno));
    exit(1);
}

/* The folder of a path, and every folder above it. */
static void folders_for(const char *path)
{
    char part[PATH_MAX];
    size_t i;
    for (i = 1; path[i]; i++) {
        if (path[i] != '/') continue;
        snprintf(part, sizeof part, "%.*s", (int)i, path);
        if (mkdir(part, 0755) != 0 && errno != EEXIST) stop("mkdir", part);
    }
}

static void file(const char *path, const char *text)
{
    FILE *f;
    folders_for(path);
    f = fopen(path, "w");
    if (f == NULL) stop("write", path);
    fputs(text, f);
    fclose(f);
}

static void link_to(const char *path, const char *target)
{
    folders_for(path);
    if (symlink(target, path) != 0) stop("link", path);
}

/* A tty: its folder in the device tree, the class's link to it, its node.
 * `device` is where its `device` link leads (NULL for none), from inside
 * that folder. */
static void tty(const char *name, const char *folder, const char *device, int node)
{
    char path[PATH_MAX], target[PATH_MAX];
    snprintf(path, sizeof path, "sys/devices/%s/%s/uevent", folder, name);
    file(path, "");
    if (device != NULL) {
        snprintf(path, sizeof path, "sys/devices/%s/%s/device", folder, name);
        link_to(path, device);
        if (access(path, F_OK) != 0) stop("a device link that leads nowhere:", path);
    }
    snprintf(path, sizeof path, "sys/class/tty/%s", name);
    snprintf(target, sizeof target, "../../devices/%s/%s", folder, name);
    link_to(path, target);
    if (node) {
        snprintf(path, sizeof path, "dev/%s", name);
        file(path, "");
    }
}

/* What a USB device says of itself (NULL: it has no such string). */
static void usb(const char *folder, const char *vendor, const char *product_id, const char *manufacturer,
                const char *product, const char *serial)
{
    static const char *const names[5] = {"idVendor", "idProduct", "manufacturer", "product", "serial"};
    const char *values[5];
    char path[PATH_MAX], text[256];
    int i;
    values[0] = vendor;
    values[1] = product_id;
    values[2] = manufacturer;
    values[3] = product;
    values[4] = serial;
    for (i = 0; i < 5; i++) {
        if (values[i] == NULL) continue;
        snprintf(path, sizeof path, "sys/devices/%s/%s", folder, names[i]);
        snprintf(text, sizeof text, "%s\n", values[i]);
        file(path, text);
    }
}

#define USB_BUS "pci0000:00/0000:00:14.0/usb1"

/* a name of fifty letters, each of three bytes, and what of it there is room for */
#define TEN_LETTERS \
    "\xE4\xB8\xB2\xE5\x8F\xA3\xE8\xAE\xBE\xE5\xA4\x87\xE4\xB8\xB2\xE5\x8F\xA3\xE8\xAE\xBE\xE5\xA4\x87\xE4\xB8\xB2\xE5\x8F\xA3"
#define FIFTY_LETTERS TEN_LETTERS TEN_LETTERS TEN_LETTERS TEN_LETTERS TEN_LETTERS
#define FORTY_TWO TEN_LETTERS TEN_LETTERS TEN_LETTERS TEN_LETTERS "\xE4\xB8\xB2\xE5\x8F\xA3"

static void lay_out(void)
{
    usb(USB_BUS, "1d6b", "0002", "Linux 6.8.0 xhci-hcd", "xHCI Host Controller", "0000:00:14.0");

    usb(USB_BUS "/1-2", "2341", "0043", "Arduino (www.arduino.cc)", NULL, "55736303831351F0D1C2");
    file("sys/devices/" USB_BUS "/1-2/1-2:1.0/bInterfaceNumber", "00\n");
    tty("ttyACM0", USB_BUS "/1-2/1-2:1.0/tty", "../../../1-2:1.0", 1);

    usb(USB_BUS "/1-4", "05e3", "0608", "GenesysLogic", "USB2.0 Hub", NULL);
    usb(USB_BUS "/1-4/1-4.2", "10c4", "ea60", "Silicon Labs", "CP2102 USB to UART Bridge Controller", "0001");
    file("sys/devices/" USB_BUS "/1-4/1-4.2/1-4.2:1.0/bInterfaceNumber", "00\n");
    tty("ttyUSB0", USB_BUS "/1-4/1-4.2/1-4.2:1.0/ttyUSB0/tty", "../../../ttyUSB0", 1);

    usb(USB_BUS "/1-3", "0403", "6010", "FTDI", "Dual RS232-HS", NULL);
    file("sys/devices/" USB_BUS "/1-3/1-3:1.1/bInterfaceNumber", "01\n");
    tty("ttyUSB10", USB_BUS "/1-3/1-3:1.1/ttyUSB10/tty", "../../../ttyUSB10", 1);

    /* (its maker's name ends in a blank, as Prolific's does, and it has a serial number with nothing in it) */
    usb(USB_BUS "/1-5", "067b", "2303", "Prolific Technology Inc. ", "USB-Serial Controller \r", "");
    file("sys/devices/" USB_BUS "/1-5/1-5:1.0/bInterfaceNumber", "00\n");
    tty("ttyUSB2", USB_BUS "/1-5/1-5:1.0/ttyUSB2/tty", "../../../ttyUSB2", 0);

    usb(USB_BUS "/1-6", "303a", "1001", "Espressif", FIFTY_LETTERS, "0002");
    file("sys/devices/" USB_BUS "/1-6/1-6:1.0/bInterfaceNumber", "00\n");
    tty("ttyACM1", USB_BUS "/1-6/1-6:1.0/tty", "../../../1-6:1.0", 1);

    tty("ttyS0", "pnp0/00:05/tty", "../../../00:05", 1);
    file("sys/devices/pnp0/00:05/tty/ttyS0/type", "4\n");
    tty("ttyS1", "platform/serial8250/tty", "../../../serial8250", 1);
    file("sys/devices/platform/serial8250/tty/ttyS1/type", "0\n");
    tty("ttyAMA0", "platform/soc/fe201000.serial/fe201000.serial:0/fe201000.serial:0.0/tty", "../../../fe201000.serial:0.0", 1);
    file("sys/devices/platform/soc/fe201000.serial/fe201000.serial:0/fe201000.serial:0.0/tty/ttyAMA0/type", "32\n");

    tty("rfcomm0", "virtual/tty", NULL, 1);
    file("sys/devices/virtual/tty/rfcomm0/address", "98:d3:31:f5:1a:2b\n");
    usb(USB_BUS "/1-7", "8087", "0a2b", NULL, NULL, NULL);
    file("sys/devices/" USB_BUS "/1-7/1-7:1.0/bInterfaceNumber", "00\n");
    tty("rfcomm1", USB_BUS "/1-7/1-7:1.0/bluetooth/hci0/hci0:256", "../../hci0:256", 1);
    file("sys/devices/" USB_BUS "/1-7/1-7:1.0/bluetooth/hci0/hci0:256/rfcomm1/address", "00:06:66:7d:80:0c\n");

    tty("ttyGS0", "virtual/tty", NULL, 1);
    tty("console", "virtual/tty", NULL, 1);
    tty("ptmx", "virtual/tty", NULL, 1);
    tty("tty1", "virtual/tty", NULL, 1);
}

/* The nine things known of a port, in srx_port_info's order. */
static void port_is(int line, const char *name, const char *const want[9])
{
    int i;
    g_checks++;
    if (srx_port_known(name) != 1) {
        g_failures++;
        printf("FAIL line %d: %s is not known: %s\n", line, name, srx_last_error());
        return;
    }
    for (i = 0; i < 9; i++) {
        const char *got = srx_port_info(name, i);
        g_checks++;
        if (strcmp(got, want[i]) != 0) {
            g_failures++;
            printf("FAIL line %d: %s, field %d is [%s] and not [%s]\n", line, name, i, got, want[i]);
        }
    }
}

/* name, description, manufacturer, product, serial number, vendor, product id, transport, location */
#define PORT(name, ...) \
    do { \
        static const char *const want[9] = {name, __VA_ARGS__}; \
        port_is(__LINE__, name, want); \
    } while (0)

static void test_listing(void)
{
    IS(srx_ports_text(), "/dev/rfcomm0\n/dev/rfcomm1\n/dev/ttyACM0\n/dev/ttyACM1\n/dev/ttyAMA0\n/dev/ttyGS0\n/dev/ttyS0\n/dev/ttyUSB0\n/dev/ttyUSB10");
    CHECK(srx_text_length(srx_last_error()) == 0);

    PORT("/dev/ttyACM0", "USB serial device 2341:0043", "Arduino (www.arduino.cc)", "", "55736303831351F0D1C2", "2341", "0043", "usb",
         "1-2:1.0");
    PORT("/dev/ttyUSB0", "CP2102 USB to UART Bridge Controller", "Silicon Labs", "CP2102 USB to UART Bridge Controller", "0001", "10C4",
         "EA60", "usb", "1-4.2:1.0");
    PORT("/dev/ttyUSB10", "Dual RS232-HS", "FTDI", "Dual RS232-HS", "", "0403", "6010", "usb", "1-3:1.1");
    /* as much of a name as there is room for, cut between two letters */
    PORT("/dev/ttyACM1", FORTY_TWO, "Espressif", FORTY_TWO, "0002", "303A", "1001", "usb", "1-6:1.0");
    PORT("/dev/ttyS0", "Serial port", "", "", "", "", "", "native", "00:05");
    PORT("/dev/ttyAMA0", "Serial port", "", "", "", "", "", "native", "fe201000.serial:0.0");
    PORT("/dev/rfcomm0", "Bluetooth serial port", "", "", "", "", "", "bluetooth", "98:D3:31:F5:1A:2B");
    PORT("/dev/rfcomm1", "Bluetooth serial port", "", "", "", "", "", "bluetooth", "00:06:66:7D:80:0C");
    PORT("/dev/ttyGS0", "USB gadget serial port", "", "", "", "", "", "usb", "");

    /* named as a person names them */
    CHECK(srx_port_known("ttyACM0") == 1);
    IS(srx_port_info("ttyACM0", 0), "/dev/ttyACM0");
    /* what is on no list */
    CHECK(srx_port_known("/dev/ttyUSB2") == 0);
    CHECK(srx_port_known("/dev/ttyS1") == 0);
    CHECK(srx_port_known("/dev/tty1") == 0);
    CHECK(srx_port_known("/dev/console") == 0);
    IS(srx_last_error(), "there is no serial port named /dev/console");

    IS(srx_ports_find("2341:0043"), "/dev/ttyACM0");
    IS(srx_ports_find("arduino"), "/dev/ttyACM0");
    IS(srx_ports_find("10c4:ea60"), "/dev/ttyUSB0");
    IS(srx_ports_find("bluetooth"), "/dev/rfcomm0\n/dev/rfcomm1");
    IS(srx_ports_find("98:d3:31"), "/dev/rfcomm0");
    IS(srx_ports_find("8087"), ""); /* the machine's own radio is nobody's port */
    IS(srx_ports_find("hub"), "");
}

/* A device pulled out, and another one that gets its name. */
static void test_comings_and_goings(void)
{
    IS(srx_ports_find("Arduino"), "/dev/ttyACM0");
    CHECK(srx_ports_changed() == 0);
    if (unlink("sys/class/tty/ttyACM0") != 0) stop("unlink", "ttyACM0");
    CHECK(srx_ports_changed() == 1);
    CHECK(srx_port_known("/dev/ttyACM0") == 0);
    CHECK(srx_ports_changed() == 1);
    IS(srx_ports_find("Arduino"), "");
    CHECK(srx_ports_changed() == 0);

    /* the same name on another device between two looks: no name came or
     * went, but the kernel has made a new node for it. (Made elsewhere here,
     * while the old one is still there, and then moved over it: a file
     * system may hand a number out again once it is free.) */
    IS(srx_port_info("ttyUSB0", 5), "10C4");
    IS(srx_ports_text(), "/dev/rfcomm0\n/dev/rfcomm1\n/dev/ttyACM1\n/dev/ttyAMA0\n/dev/ttyGS0\n/dev/ttyS0\n/dev/ttyUSB0\n/dev/ttyUSB10");
    link_to("sys/class/next", "../../devices/" USB_BUS "/1-5/1-5:1.0/ttyUSB2/tty/ttyUSB2");
    CHECK(srx_ports_changed() == 0);
    if (rename("sys/class/next", "sys/class/tty/ttyUSB0") != 0) stop("rename", "ttyUSB0");
    CHECK(srx_ports_changed() == 1);
    PORT("/dev/ttyUSB0", "USB-Serial Controller", "Prolific Technology Inc.", "USB-Serial Controller", "", "067B", "2303", "usb", "1-5:1.0");

    /* the Arduino again. The kernel names a tty first and makes its node
     * after that, and a stack that watches may ask for the list in between:
     * no port yet, and nothing to be told of; and once there is a node,
     * there is */
    if (rename("dev/ttyACM0", "dev/later") != 0) stop("rename", "dev/ttyACM0");
    link_to("sys/class/tty/ttyACM0", "../../devices/" USB_BUS "/1-2/1-2:1.0/tty/ttyACM0");
    IS(srx_ports_find("Arduino"), "");
    CHECK(srx_port_known("/dev/ttyACM0") == 0);
    CHECK(srx_ports_changed() == 0);
    if (rename("dev/later", "dev/ttyACM0") != 0) stop("rename", "dev/later");
    CHECK(srx_ports_changed() == 1);
    IS(srx_ports_find("Arduino"), "/dev/ttyACM0");
    CHECK(srx_ports_changed() == 0);
    /* when a device goes, its node goes first */
    if (unlink("dev/ttyACM0") != 0) stop("unlink", "dev/ttyACM0");
    CHECK(srx_ports_changed() == 1);
    IS(srx_ports_find("Arduino"), "");
    CHECK(srx_ports_changed() == 0);
    if (unlink("sys/class/tty/ttyACM0") != 0) stop("unlink", "ttyACM0");
    CHECK(srx_ports_changed() == 0);
    IS(srx_ports_find("Arduino"), "");
}

/* A machine that shows no such folder (some containers): no ports, and that
 * is no error. */
static void test_nothing_there(void)
{
    if (rename("sys/class/tty", "sys/class/hidden") != 0) stop("rename", "sys/class/tty");
    IS(srx_ports_text(), "");
    CHECK(srx_text_length(srx_last_error()) == 0);
    CHECK(srx_ports_changed() == 0);
    CHECK(srx_port_known("/dev/ttyS0") == 0);
}

/* A stack that watches for boards asks every second, for as long as it is
 * open: whatever is opened for that is closed again. */
static int held_open(void)
{
    int fd, count = 0;
    for (fd = 0; fd < 1024; fd++) count += fcntl(fd, F_GETFD) != -1;
    return count;
}

static void test_watching(void)
{
    int before = held_open(), i;
    for (i = 0; i < 20; i++) {
        srx_ports_text();
        srx_ports_changed();
    }
    CHECK(held_open() == before);
}

static int remove_one(const char *path, const struct stat *info, int kind, struct FTW *where)
{
    (void)info;
    (void)kind;
    (void)where;
    return remove(path);
}

int main(void)
{
    const char *base = getenv("TMPDIR");
    char folder[PATH_MAX];
    setvbuf(stdout, NULL, _IONBF, 0);
    snprintf(folder, sizeof folder, "%.200s/serialxt-sysfs-XXXXXX", base != NULL && base[0] ? base : "/tmp");
    if (mkdtemp(folder) == NULL) stop("mkdtemp", folder);
    if (chdir(folder) != 0) stop("chdir", folder);
    lay_out();
    test_listing();
    test_comings_and_goings();
    test_watching();
    test_nothing_there();
    test_watching();
    if (chdir("/") != 0) stop("chdir", "/");
    if (nftw(folder, remove_one, 16, FTW_DEPTH | FTW_PHYS) != 0) printf("NOTE could not remove %s\n", folder);
    if (g_failures) {
        printf("serialxt sysfs test: %d of %d checks FAILED\n", g_failures, g_checks);
        return 1;
    }
    printf("serialxt sysfs test: OK - %d checks\n", g_checks);
    return 0;
}
