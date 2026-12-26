/*
 * maclist_test.c - how the Mac listing reads the registry of devices, on
 * devices no test machine has.
 *
 * macOS keeps every driver and every device in one tree (the I/O Registry),
 * and src/serial_posix.c finds the serial ports at its leaves and says what
 * each is from what stands above it. A machine that runs the tests has no
 * Arduino and no Bluetooth board, and GitHub's Macs have no serial port at
 * all, so here that file is compiled into this program (the #include below)
 * with the calls that read the registry answered from a tree of the test's
 * own. The listing is then asked for through the library's own calls.
 *
 * The devices:
 *   cu.usbmodem14201          an Arduino Uno: a maker and a serial number,
 *                             and no product string, as an Uno has none
 *   cu.usbserial-1430         a clone with a CH340: a product string and
 *                             nothing else, behind a hub that has a maker, a
 *                             name and a serial number of its own, which
 *                             must not be taken for the board's
 *   cu.usbmodem14401          a board on a cable that has Bluetooth in its
 *                             own name: a USB device all the same
 *   cu.usbmodem14501          a board with a name too long for its room
 *   cu.HC-05-DevB             a paired Bluetooth device on a Mac whose own
 *                             radio is a USB device: the radio's numbers
 *                             must not be taken for the port's
 *   cu.HC-06, cu.ESP32test    two more, by drivers that run outside the
 *                             kernel, as those of later systems do: each of
 *                             the three shows in one way only what it is
 *   cu.Bluetooth-Incoming-Port, cu.BLTH   the Bluetooth system's own ports
 *   cu.debug-console          a port of the machine itself
 *   and a service with no device file to open: not listed
 * and, as boards do, one of them is pulled out and plugged in again, which a
 * stack that watches the ports has to be told of.
 *
 * The test counts what it hands out: every entry of the registry and every
 * value read from one is given back, once.
 *
 * This shows the reading of a tree, and the tree is written here from
 * Apple's documents and from listings of machines with such devices, not
 * read from a device while the test runs; the serial numbers are nobody's.
 * macOS only; built and run by ctest.
 */
#include <CoreFoundation/CoreFoundation.h>
#include <IOKit/IOBSD.h>
#include <IOKit/IOKitLib.h>
#include <IOKit/serial/IOSerialKeys.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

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

/* ------------------------------------------------------------------------- */
/* the tree                                                                   */
/* ------------------------------------------------------------------------- */

typedef struct {
    const char *key;
    const char *text; /* NULL: a number */
    long long number;
} property;

typedef struct {
    int parent; /* the entry it hangs from; 0 for the top */
    const char *name;
    const char *kind;     /* its class */
    const char *conforms; /* a class above that one, or NULL */
    property has[8];
} entry;

#define TEXT(key, text) {key, text, 0}
#define NUMBER(key, number) {key, NULL, number}
#define PORT(tty) TEXT("IOTTYDevice", tty), TEXT("IOCalloutDevice", "/dev/cu." tty), TEXT("IODialinDevice", "/dev/tty." tty)

/* a name of fifty letters, each of three bytes, and what of it there is room for */
#define TEN_LETTERS \
    "\xE4\xB8\xB2\xE5\x8F\xA3\xE8\xAE\xBE\xE5\xA4\x87\xE4\xB8\xB2\xE5\x8F\xA3\xE8\xAE\xBE\xE5\xA4\x87\xE4\xB8\xB2\xE5\x8F\xA3"
#define FIFTY_LETTERS TEN_LETTERS TEN_LETTERS TEN_LETTERS TEN_LETTERS TEN_LETTERS
#define FORTY_TWO TEN_LETTERS TEN_LETTERS TEN_LETTERS TEN_LETTERS "\xE4\xB8\xB2\xE5\x8F\xA3"

/* An entry's number in this table is its handle. 0 is no entry. */
static const entry k_tree[] = {
    {0, "", "", NULL, {{NULL, NULL, 0}}},
    /* 1, 2: the machine and its USB controller */
    {0, "Root", "IORegistryEntry", NULL, {{NULL, NULL, 0}}},
    {1, "XHC1@14", "AppleIntelCNLUSBXHCI", "AppleUSBXHCI",
     {TEXT("CFBundleIdentifier", "com.apple.driver.usb.AppleUSBXHCIPCI"), NUMBER("locationID", 0x14000000)}},

    /* 3 to 6: an Arduino Uno */
    {2, "IOUSBHostDevice@14200000", "AppleUSBDevice", "IOUSBHostDevice",
     {NUMBER("idVendor", 0x2341), NUMBER("idProduct", 0x0043), NUMBER("locationID", 0x14200000),
      TEXT("USB Vendor Name", "Arduino (www.arduino.cc)"), TEXT("USB Serial Number", "55000000000000000001"), NUMBER("bDeviceClass", 2)}},
    {3, "IOUSBHostInterface@1", "IOUSBHostInterface", NULL,
     {NUMBER("idVendor", 0x2341), NUMBER("idProduct", 0x0043), NUMBER("bInterfaceNumber", 1), NUMBER("locationID", 0x14200000)}},
    {4, "AppleUSBACMData", "AppleUSBACMData", "IOSerialDriverSync", {TEXT("CFBundleIdentifier", "com.apple.driver.usb.cdc.acm")}},
    {5, "IOSerialBSDClient", "IOSerialBSDClient", NULL, {PORT("usbmodem14201"), TEXT("CFBundleIdentifier", "com.apple.iokit.IOSerialFamily")}},

    /* 7 to 11: a hub with a CH340 behind it */
    {2, "USB2.0 Hub@14300000", "AppleUSBDevice", "IOUSBHostDevice",
     {NUMBER("idVendor", 0x2109), NUMBER("idProduct", 0x2813), NUMBER("locationID", 0x14300000), TEXT("USB Vendor Name", "VIA Labs, Inc."),
      TEXT("USB Product Name", "USB2.0 Hub"), TEXT("USB Serial Number", "000000000003"), NUMBER("bDeviceClass", 9)}},
    {7, "USB Serial@14330000", "AppleUSBDevice", "IOUSBHostDevice",
     {NUMBER("idVendor", 0x1A86), NUMBER("idProduct", 0x7523), NUMBER("locationID", 0x14330000), TEXT("kUSBProductString", "USB Serial"),
      NUMBER("iSerialNumber", 0), NUMBER("bDeviceClass", 255)}},
    {8, "IOUSBHostInterface@0", "IOUSBHostInterface", NULL, {NUMBER("idVendor", 0x1A86), NUMBER("idProduct", 0x7523)}},
    {9, "AppleUSBCHCOM", "IOUserSerial", NULL, {TEXT("CFBundleIdentifier", "com.apple.DriverKit-AppleUSBCHCOM"), TEXT("IOUserClass", "AppleUSBCHCOM")}},
    {10, "IOSerialBSDClient", "IOSerialBSDClient", NULL, {PORT("usbserial-1430")}},

    /* 12 to 15: a board on a cable, with Bluetooth in its name */
    {2, "nRF52840 Bluetooth Dongle@14400000", "AppleUSBDevice", "IOUSBHostDevice",
     {NUMBER("idVendor", 0x1915), NUMBER("idProduct", 0x520F), NUMBER("locationID", 0x14400000), TEXT("USB Vendor Name", "Nordic Semiconductor"),
      TEXT("USB Product Name", "nRF52840 Bluetooth Dongle"), TEXT("USB Serial Number", "000000000002")}},
    {12, "Bluetooth HCI over CDC@0", "IOUSBHostInterface", NULL, {NUMBER("idVendor", 0x1915), NUMBER("idProduct", 0x520F)}},
    {13, "AppleUSBACMData", "AppleUSBACMData", NULL, {TEXT("CFBundleIdentifier", "com.apple.driver.usb.cdc.acm")}},
    {14, "IOSerialBSDClient", "IOSerialBSDClient", NULL, {PORT("usbmodem14401")}},

    /* 16 to 20: the Mac's own radio, on USB, and a paired HC-05 */
    {2, "Bluetooth USB Host Controller@14700000", "AppleUSBDevice", "IOUSBHostDevice",
     {NUMBER("idVendor", 0x05AC), NUMBER("idProduct", 0x8290), NUMBER("locationID", 0x14700000), TEXT("USB Vendor Name", "Broadcom Corp."),
      TEXT("USB Product Name", "Bluetooth USB Host Controller")}},
    {16, "IOBluetoothHCIController", "AppleBroadcomBluetoothHostController", NULL, {{NULL, NULL, 0}}},
    {17, "IOBluetoothSerialManager", "IOBluetoothSerialManager", NULL, {{NULL, NULL, 0}}},
    {18, "IOBluetoothSerialClientSerialStreamSync", "IOBluetoothSerialClientSerialStreamSync", "IOSerialStreamSync", {{NULL, NULL, 0}}},
    {19, "IOSerialBSDClient", "IOSerialBSDClient", NULL, {PORT("HC-05-DevB")}},

    /* 21 to 23: a paired HC-06, by a driver outside the kernel */
    {1, "IOUserService", "IOUserService", NULL, {TEXT("IOUserClass", "IOUserSerialDriver")}},
    {21, "IOUserSerial", "IOUserSerial", NULL, {TEXT("CFBundleIdentifier", "com.apple.IOUserBluetoothSerialDriver")}},
    {22, "IOSerialBSDClient", "IOSerialBSDClient", NULL, {PORT("HC-06")}},

    /* 24, 25: the Bluetooth system's own two, with nothing above that says so */
    {1, "IOSerialBSDClient", "IOSerialBSDClient", NULL, {PORT("Bluetooth-Incoming-Port")}},
    {1, "IOSerialBSDClient", "IOSerialBSDClient", NULL, {PORT("BLTH")}},

    /* 26, 27: a port of the machine itself */
    {1, "uart0", "AppleSamsungSerial", NULL, {TEXT("CFBundleIdentifier", "com.apple.driver.AppleSamsungSerial")}},
    {26, "IOSerialBSDClient", "IOSerialBSDClient", NULL, {PORT("debug-console")}},

    /* 28: a service that has no device file */
    {1, "IOSerialBSDClient", "IOSerialBSDClient", NULL, {TEXT("IOTTYDevice", "half-made")}},

    /* 29, 30: a paired ESP32, by another such driver */
    {1, "IOUserSerial", "IOUserSerial", NULL, {TEXT("CFBundleIdentifier", "com.apple.IOUserSerial"), TEXT("IOUserClass", "IOUserBluetoothSerialDriver")}},
    {29, "IOSerialBSDClient", "IOSerialBSDClient", NULL, {PORT("ESP32test")}},

    /* 31, 32: a board with a long name */
    {2, "USB JTAG/serial debug unit@14500000", "AppleUSBDevice", "IOUSBHostDevice",
     {NUMBER("idVendor", 0x303A), NUMBER("idProduct", 0x1001), NUMBER("locationID", 0x14500000), TEXT("USB Vendor Name", "Espressif"),
      TEXT("USB Product Name", FIFTY_LETTERS), TEXT("USB Serial Number", "0002")}},
    {31, "IOSerialBSDClient", "IOSerialBSDClient", NULL, {PORT("usbmodem14501")}},
};
#define ENTRIES ((int)(sizeof k_tree / sizeof k_tree[0]))
#define ITERATOR 1000u

static int g_held[ENTRIES]; /* references the listing holds, by entry */
static int g_iterators; /* and iterators */
static int g_values; /* values handed out and not given back */
static int g_misuse; /* an entry used or released that was not held */
static int g_at;     /* where the iterator is */
static int g_no_ports;
static int g_refuses;       /* the registry will not be asked */
static int g_gone[ENTRIES]; /* pulled out */
static uint64_t g_number[ENTRIES]; /* what the registry numbers an entry with: a new number each time it comes */
static uint64_t g_last_number = 0x100000A00ull;

static int holds(io_object_t object)
{
    if (object > 0 && object < (io_object_t)ENTRIES && g_held[object] > 0) return 1;
    g_misuse++;
    return 0;
}

static int same_key(CFStringRef key, const char *name)
{
    char text[128];
    return CFStringGetCString(key, text, (CFIndex)sizeof text, kCFStringEncodingUTF8) && strcmp(text, name) == 0;
}

/* ------------------------------------------------------------------------- */
/* the calls that read it                                                     */
/* ------------------------------------------------------------------------- */

static kern_return_t tree_matching(CFDictionaryRef match, io_iterator_t *found)
{
    CFRelease(match); /* the call takes the caller's reference, whatever it answers */
    if (g_refuses) return -1;
    g_at = 0;
    g_iterators++;
    *found = ITERATOR;
    return KERN_SUCCESS;
}

static io_object_t tree_next(io_iterator_t iterator)
{
    if (iterator != ITERATOR || g_iterators == 0) g_misuse++;
    while (!g_no_ports && ++g_at < ENTRIES) {
        if (strcmp(k_tree[g_at].kind, "IOSerialBSDClient") != 0 || g_gone[g_at]) continue;
        g_held[g_at]++;
        return (io_object_t)g_at;
    }
    return 0;
}

static kern_return_t tree_number(io_registry_entry_t object, uint64_t *number)
{
    if (!holds(object)) return -1;
    if (g_number[object] == 0) g_number[object] = ++g_last_number;
    *number = g_number[object];
    return KERN_SUCCESS;
}

static kern_return_t tree_retain(io_object_t object)
{
    if (!holds(object)) return -1;
    g_held[object]++;
    return KERN_SUCCESS;
}

static kern_return_t tree_release(io_object_t object)
{
    if (object == ITERATOR) {
        if (g_iterators-- == 0) g_misuse++;
        return KERN_SUCCESS;
    }
    if (!holds(object)) return -1;
    g_held[object]--;
    return KERN_SUCCESS;
}

static kern_return_t tree_class(io_object_t object, char *into)
{
    if (!holds(object)) return -1;
    snprintf(into, sizeof(io_name_t), "%s", k_tree[object].kind);
    return KERN_SUCCESS;
}

static boolean_t tree_conforms(io_object_t object, const char *kind)
{
    if (!holds(object)) return 0;
    return strcmp(k_tree[object].kind, kind) == 0 || (k_tree[object].conforms != NULL && strcmp(k_tree[object].conforms, kind) == 0);
}

static kern_return_t tree_parent(io_registry_entry_t object, const char *plane, io_registry_entry_t *parent)
{
    if (!holds(object) || strcmp(plane, "IOService") != 0) return -1;
    if (k_tree[object].parent == 0) return -1;
    *parent = (io_registry_entry_t)k_tree[object].parent;
    g_held[*parent]++;
    return KERN_SUCCESS;
}

static CFTypeRef tree_property(io_registry_entry_t object, CFStringRef key)
{
    int i;
    if (!holds(object)) return NULL;
    for (i = 0; i < 8 && k_tree[object].has[i].key != NULL; i++) {
        const property *p = &k_tree[object].has[i];
        if (!same_key(key, p->key)) continue;
        g_values++;
        if (p->text != NULL) return CFStringCreateWithCString(kCFAllocatorDefault, p->text, kCFStringEncodingUTF8);
        return CFNumberCreate(kCFAllocatorDefault, kCFNumberLongLongType, &p->number);
    }
    return NULL;
}

static void value_release(CFTypeRef value)
{
    g_values--;
    CFRelease(value);
}

#define IOServiceGetMatchingServices(port, match, found) tree_matching(match, found)
#define IOIteratorNext(iterator) tree_next(iterator)
#define IOObjectRetain(object) tree_retain(object)
#define IOObjectRelease(object) tree_release(object)
#define IOObjectGetClass(object, into) tree_class(object, into)
#define IOObjectConformsTo(object, kind) tree_conforms(object, kind)
#define IORegistryEntryGetParentEntry(object, plane, parent) tree_parent(object, plane, parent)
#define IORegistryEntryCreateCFProperty(object, key, allocator, options) tree_property(object, key)
#define IORegistryEntryGetRegistryEntryID(object, number) tree_number(object, number)
#define CFRelease(value) value_release(value)

#include "../src/serial_posix.c"

#include "srx_exports.h"

/* ------------------------------------------------------------------------- */
/* the listing                                                                */
/* ------------------------------------------------------------------------- */

/* what srx_port_info tells, by its number */
enum { DESCRIPTION = 1, MANUFACTURER = 2, PRODUCT = 3, SERIAL_NUMBER = 4, VENDOR = 5, PRODUCT_ID = 6, TRANSPORT = 7, LOCATION = 8 };

static void is(int line, const char *port, int which, const char *want)
{
    const char *got = srx_port_info(port, which);
    g_checks++;
    if (got != NULL && strcmp(got, want) == 0) return;
    g_failures++;
    printf("FAIL line %d: item %d of %s is [%s] and not [%s]\n", line, which, port, got ? got : "NULL", want);
}
#define IS(port, which, want) is(__LINE__, port, which, want)

static void nothing_kept(int line)
{
    int i, held = 0;
    for (i = 0; i < ENTRIES; i++) held += g_held[i];
    g_checks++;
    if (held == 0 && g_values == 0 && g_iterators == 0 && g_misuse == 0) return;
    g_failures++;
    printf("FAIL line %d: after a listing %d entries, %d values and %d iterators are kept, and %d calls used what was not theirs\n",
           line, held, g_values, g_iterators, g_misuse);
}

static void test_usb(void)
{
    const char *uno = "/dev/cu.usbmodem14201", *clone = "/dev/cu.usbserial-1430", *dongle = "/dev/cu.usbmodem14401";
    const char *board = "/dev/cu.usbmodem14501";

    IS(uno, TRANSPORT, "usb");
    IS(uno, VENDOR, "2341");
    IS(uno, PRODUCT_ID, "0043");
    IS(uno, MANUFACTURER, "Arduino (www.arduino.cc)");
    IS(uno, PRODUCT, "");
    IS(uno, SERIAL_NUMBER, "55000000000000000001");
    IS(uno, LOCATION, "0x14200000");
    IS(uno, DESCRIPTION, "USB serial device 2341:0043");

    /* what the clone does not say stays unsaid: none of it is the hub's */
    IS(clone, TRANSPORT, "usb");
    IS(clone, VENDOR, "1A86");
    IS(clone, PRODUCT_ID, "7523");
    IS(clone, MANUFACTURER, "");
    IS(clone, PRODUCT, "USB Serial");
    IS(clone, SERIAL_NUMBER, "");
    IS(clone, LOCATION, "0x14330000");
    IS(clone, DESCRIPTION, "USB Serial");

    /* a device's own name does not make it Bluetooth */
    IS(dongle, TRANSPORT, "usb");
    IS(dongle, VENDOR, "1915");
    IS(dongle, PRODUCT_ID, "520F");
    IS(dongle, MANUFACTURER, "Nordic Semiconductor");
    IS(dongle, DESCRIPTION, "nRF52840 Bluetooth Dongle");
    IS(dongle, SERIAL_NUMBER, "000000000002");

    /* as much of a name as there is room for, cut between two letters */
    IS(board, PRODUCT, FORTY_TWO);
    IS(board, DESCRIPTION, FORTY_TWO);
    IS(board, SERIAL_NUMBER, "0002");
}

static void test_bluetooth(void)
{
    static const char *const ports[] = {"/dev/cu.HC-05-DevB", "/dev/cu.HC-06", "/dev/cu.ESP32test", "/dev/cu.Bluetooth-Incoming-Port", "/dev/cu.BLTH"};
    static const char *const names[] = {"HC-05-DevB", "HC-06", "ESP32test", "Bluetooth-Incoming-Port", "BLTH"};
    int i;
    for (i = 0; i < 5; i++) {
        IS(ports[i], TRANSPORT, "bluetooth");
        IS(ports[i], DESCRIPTION, names[i]);
        /* the radio's numbers are not the port's */
        IS(ports[i], VENDOR, "");
        IS(ports[i], PRODUCT_ID, "");
        IS(ports[i], MANUFACTURER, "");
        IS(ports[i], PRODUCT, "");
        IS(ports[i], LOCATION, "");
    }
}

static void test_the_rest(void)
{
    const char *console = "/dev/cu.debug-console";
    const char *all = srx_ports_text();

    /* the device file to dial out through, never its tty. twin, which waits
     * for a carrier when it is opened; and not the service that has none */
    CHECK(all != NULL && strcmp(all, "/dev/cu.BLTH\n/dev/cu.Bluetooth-Incoming-Port\n/dev/cu.debug-console\n/dev/cu.ESP32test\n/dev/cu.HC-05-DevB\n"
                                     "/dev/cu.HC-06\n/dev/cu.usbmodem14201\n/dev/cu.usbmodem14401\n/dev/cu.usbmodem14501\n/dev/cu.usbserial-1430") == 0);

    IS(console, TRANSPORT, "");
    IS(console, DESCRIPTION, "debug-console");
    IS(console, VENDOR, "");

    /* a port is found by what is known of it, and by the device's own words */
    CHECK(strcmp(srx_ports_find("Arduino"), "/dev/cu.usbmodem14201") == 0);
    CHECK(strcmp(srx_ports_find("1A86"), "/dev/cu.usbserial-1430") == 0);
    CHECK(strcmp(srx_ports_find("HC-05"), "/dev/cu.HC-05-DevB") == 0);
    CHECK(strcmp(srx_ports_find("VIA Labs"), "") == 0);
}

/* The Uno pulled out, and plugged in again; and then so quickly that no look
 * falls in between. The ports are watched where they are listed, in the
 * registry: this machine's /dev has never had a node for any of them. */
static void test_comings_and_goings(void)
{
    enum { UNO = 6 }; /* its serial service */

    CHECK(strcmp(srx_ports_find("Arduino"), "/dev/cu.usbmodem14201") == 0);
    CHECK(srx_ports_changed() == 0);
    CHECK(srx_ports_changed() == 0);
    g_gone[UNO] = 1;
    CHECK(srx_ports_changed() == 1);
    CHECK(srx_port_known("/dev/cu.usbmodem14201") == 0);
    CHECK(srx_ports_changed() == 1);
    CHECK(strcmp(srx_ports_find("Arduino"), "") == 0);
    CHECK(srx_ports_changed() == 0);
    g_gone[UNO] = 0;
    g_number[UNO] = ++g_last_number;
    CHECK(srx_ports_changed() == 1);
    CHECK(strcmp(srx_ports_find("Arduino"), "/dev/cu.usbmodem14201") == 0);
    CHECK(srx_ports_changed() == 0);
    g_number[UNO] = ++g_last_number;
    CHECK(srx_ports_changed() == 1);
    CHECK(srx_ports_text()[0] != 0);
    CHECK(srx_ports_changed() == 0);
}

/* A registry that cannot be asked is not a Mac without ports. */
static void test_no_answer(void)
{
    g_refuses = 1;
    CHECK(strcmp(srx_ports_text(), "") == 0);
    CHECK(strcmp(srx_last_error(), "the system could not be asked for its serial ports") == 0);
    CHECK(srx_port_known("/dev/cu.BLTH") == 0);
    CHECK(srx_ports_changed() == 1);
    g_refuses = 0;
    CHECK(srx_port_known("/dev/cu.BLTH") == 1);
}

int main(void)
{
    const char *all;
    setvbuf(stdout, NULL, _IONBF, 0);
    test_usb();
    nothing_kept(__LINE__);
    test_bluetooth();
    nothing_kept(__LINE__);
    test_the_rest();
    nothing_kept(__LINE__);
    test_comings_and_goings();
    nothing_kept(__LINE__);
    test_no_answer();
    nothing_kept(__LINE__);

    g_no_ports = 1; /* a Mac with nothing plugged in */
    CHECK(srx_ports_changed() == 1);
    all = srx_ports_text();
    CHECK(all != NULL && all[0] == 0);
    CHECK(srx_ports_changed() == 0);
    nothing_kept(__LINE__);

    if (g_failures) {
        printf("serialxt Mac listing test: %d of %d checks FAILED\n", g_failures, g_checks);
        return 1;
    }
    printf("serialxt Mac listing test: OK - %d checks\n", g_checks);
    return 0;
}
