/*
 * winlist_test.c - how the Windows listing reads what Windows says of a
 * device, on devices this machine does not have.
 *
 * Windows has the names of its COM ports in one key of the registry, and
 * what it knows of the devices behind them in the setup database. It names
 * every device with an INSTANCE ID, and most of what a listing tells of a
 * port is read out of one: a USB device's numbers and serial number, and
 * which of a Bluetooth device's two ports reaches it. No machine that runs
 * the tests has an Arduino, an FTDI adapter or a Bluetooth board, so
 * src/serial_win.c is compiled into this program (the #include below) with
 * the calls that read the registry and the database answered from tables of
 * the test's own. The listing is then asked for through the library's own
 * calls, and the functions that read an id are given ids of each kind.
 *
 * The devices:
 *   COM1           the PC's own port; and a printer's, which is in the same
 *                  setup class and is no serial port
 *   COM3           an Arduino Uno: a serial number, and no product string,
 *                  as an Uno has none; and an adapter that had COM3 before it
 *                  and is no longer plugged in
 *   COM4           a clone with a CH340: a product string and nothing else,
 *                  behind a hub that has a name and a serial number of its
 *                  own, which must not be taken for the board's
 *   COM12          an Arduino Leonardo: one function of a device with
 *                  several, whose number and name are those of the whole
 *   COM6           an FTDI adapter: the port is a device of FTDI's own
 *                  driver, and what the adapter calls itself is told of the
 *                  USB device above that; and its maker's name comes with the
 *                  place in the driver's files where it stands
 *   COM15          one of the two ports of an FTDI chip that has two: two
 *                  steps below the USB device
 *   COM16          a part of a device that Windows does not name, with no list
 *                  of hardware ids
 *   COM17          a board whose numbers are in that list alone
 *   COM8, COM9     the two ports of a paired Bluetooth device, one of which
 *                  waits for devices that call this PC
 *   COM10          a modem, which is in a setup class of its own
 *   COM11          an adapter with the longest name that Windows is asked for,
 *                  which is too long for its room
 *   COM13, COM14   two that the database cannot say anything of
 *   CNCA0, CNCB0   a virtual pair that is in no setup class
 *
 * and a card with dozens of ports, when the test says so.
 *
 * The test counts what it hands out: every list of devices and every key it
 * opens is given back, once. And the listing's own memory has a fence behind
 * it, for no sanitizer sees what is written beyond a list on Windows.
 *
 * This shows the reading of a table, not that Windows writes such a table:
 * the kinds here are the documented ones and ones seen on machines with such
 * devices. The serial numbers and addresses are made up. The classes and the
 * properties are named by Windows' own headers here, and by their numbers in
 * serial_win.c.
 *
 * Windows only; built and run by ctest. It opens nothing.
 */
#define INITGUID /* <devguid.h> and <devpkey.h> then hold the values, and no library has to */
#include <windows.h>

#include <devpropdef.h>

#include <devguid.h>
#include <devpkey.h>
#include <setupapi.h>
#include <stdio.h>
#include <stdlib.h>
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
/* the registry's list of ports, and the setup database                       */
/* ------------------------------------------------------------------------- */

typedef struct {
    const wchar_t *device;
    const wchar_t *port;
    DWORD kind; /* 0: a text, as every port's is */
} named;

typedef struct {
    const GUID *in_class;
    const wchar_t *instance;
    const wchar_t *port; /* PortName in the device's own key; NULL: the key has none */
    const wchar_t *friendly;
    const wchar_t *description;
    const wchar_t *maker;
    const wchar_t *place;
    const wchar_t *enumerator;
    const wchar_t *hardware; /* a list: every one ends in a 0, and the list in another */
    const wchar_t *reported; /* what the device calls itself, if the bus asked it */
    const wchar_t *parent;
    int away; /* 1: known, and not here now; 2: its key cannot be opened */
} known;

#define SERIAL_PORT_CLASS L"{00001101-0000-1000-8000-00805F9B34FB}"
#define THE_HUB L"USB\\VID_2109&PID_2813\\000000000003"
#define ROOT_HUB L"USB\\ROOT_HUB30\\4&2A3B4C5D&0&0"
/* letters of three bytes each: five hundred and ten of them, and room for forty-two */
#define TEN_LETTERS L"\x4E32\x53E3\x8BBE\x5907\x4E32\x53E3\x8BBE\x5907\x4E32\x53E3"
#define A_HUNDRED \
    TEN_LETTERS TEN_LETTERS TEN_LETTERS TEN_LETTERS TEN_LETTERS TEN_LETTERS TEN_LETTERS TEN_LETTERS TEN_LETTERS TEN_LETTERS
#define LONGEST A_HUNDRED A_HUNDRED A_HUNDRED A_HUNDRED A_HUNDRED TEN_LETTERS
#define TOO_LONG LONGEST L"??"
#define FIFTY_EIGHT_LETTERS L"TEN_LETTERTEN_LETTERTEN_LETTERTEN_LETTERTEN_LETTER_AND_8_S"
#define TEN_IN_UTF8 \
    "\xE4\xB8\xB2\xE5\x8F\xA3\xE8\xAE\xBE\xE5\xA4\x87\xE4\xB8\xB2\xE5\x8F\xA3\xE8\xAE\xBE\xE5\xA4\x87\xE4\xB8\xB2\xE5\x8F\xA3"

/* the port of each device, as HARDWARE\DEVICEMAP\SERIALCOMM has them */
enum { COM1, COM4, COM3 }; /* those that change */
static named g_ports[] = {
    {L"\\Device\\Serial0", L"COM1", 0},
    {L"\\Device\\Serial2", L"COM4", 0},
    {L"\\Device\\USBSER000", L"COM3", 0},
    {L"\\Device\\VCP0", L"COM6", 0},
    {L"\\Device\\VCP1", L"COM15", 0},
    {L"\\Device\\USBSER001", L"COM12", 0},
    {L"\\Device\\USBSER002", L"COM16", 0},
    {L"\\Device\\USBSER003", L"COM17", 0},
    {L"\\Device\\BthModem0", L"COM8", 0},
    {L"\\Device\\BtPort1", L"COM9", 0}, /* as another maker's Bluetooth may name one */
    {L"\\Device\\QCUSB_COM10_1", L"COM10", 0},
    {L"\\Device\\Serial3", L"COM11", 0},
    {L"\\Device\\VCP7", L"COM13", 0},
    {L"\\Device\\Whatever0", L"COM14", 0},
    {L"\\Device\\com0com10", L"CNCA0", 0},
    {L"\\Device\\com0com20", L"CNCB0", 0},
    {L"\\Device\\Counter", L"COM77", REG_DWORD}, /* no text, and so no name */
    {LONGEST, L"COM78", 0},                      /* too long, and so, by a letter or two, is the port of the next */
    {L"\\Device\\Long", L"COM79_" FIFTY_EIGHT_LETTERS, 0},
    {L"\\Device\\Whatever1", L"com14", 0}, /* a port that has a name twice is one port */
};
#define PORTS ((int)(sizeof g_ports / sizeof g_ports[0]))
static int g_hidden[PORTS]; /* not in the key now */
static int g_more;          /* so many follow: COM101, COM102 and so on */

static known g_devices[] = {
    /* the PC's own port, and its printer's */
    {&GUID_DEVCLASS_PORTS, L"ACPI\\PNP0400\\1", L"LPT1", L"Printer Port (LPT1)", L"Printer Port", L"(Standard port types)", NULL,
     L"ACPI", L"ACPI\\VEN_PNP&DEV_0400\0ACPI\\PNP0400\0*PNP0400\0", NULL, L"ACPI\\PNP0A05\\1", 0},
    {&GUID_DEVCLASS_PORTS, L"ACPI\\PNP0501\\1", L"COM1", L"Communications Port (COM1)", L"Communications Port",
     L"(Standard port types)", NULL, L"ACPI", L"ACPI\\VEN_PNP&DEV_0501\0ACPI\\PNP0501\0*PNP0501\0", NULL, L"ACPI\\PNP0A05\\1", 0},
    /* an adapter that had COM3 once, and the Uno that has it now */
    {&GUID_DEVCLASS_PORTS, L"USB\\VID_067B&PID_2303\\5&1D2F3A4B&0&4", L"COM3", L"Prolific USB-to-Serial Comm Port (COM3)",
     L"Prolific USB-to-Serial Comm Port", L"Prolific", L"Port_#0004.Hub_#0001", L"USB", L"USB\\VID_067B&PID_2303\0", L"USB-Serial Controller",
     ROOT_HUB, 1},
    {&GUID_DEVCLASS_PORTS, L"USB\\VID_2341&PID_0043\\55000000000000000001", L"COM3", L"USB Serial Device (COM3)", L"USB Serial Device",
     L"Microsoft", L"Port_#0002.Hub_#0001", L"USB", L"USB\\VID_2341&PID_0043&REV_0001\0USB\\VID_2341&PID_0043\0", NULL, ROOT_HUB, 0},
    {&GUID_DEVCLASS_PORTS, L"USB\\VID_067B&PID_2303\\5&1D2F3A4B&0&5", L"COM3", L"Prolific USB-to-Serial Comm Port (COM3)",
     L"Prolific USB-to-Serial Comm Port", L"Prolific", L"Port_#0005.Hub_#0001", L"USB", L"USB\\VID_067B&PID_2303\0", L"USB-Serial Controller",
     ROOT_HUB, 1},
    /* a hub with a clone behind it */
    {&GUID_DEVCLASS_USB, THE_HUB, NULL, NULL, L"Generic USB Hub", L"(Standard USB HUBs)", L"Port_#0003.Hub_#0001", L"USB",
     L"USB\\VID_2109&PID_2813&REV_9011\0USB\\VID_2109&PID_2813\0", L"USB2.0 Hub", ROOT_HUB, 0},
    {&GUID_DEVCLASS_PORTS, L"USB\\VID_1A86&PID_7523\\6&1D2F3A4B&0&3", L"COM4", L"USB-SERIAL CH340 (COM4)", L"USB-SERIAL CH340", L"wch.cn",
     L"Port_#0003.Hub_#0003", L"USB", L"USB\\VID_1A86&PID_7523&REV_0264\0USB\\VID_1A86&PID_7523\0", L"USB Serial", THE_HUB, 0},
    /* a Leonardo, and the function of it that is a port */
    {&GUID_DEVCLASS_USB, L"USB\\VID_2341&PID_8036\\HIDPC", NULL, NULL, L"USB Composite Device", L"(Standard USB Host Controller)",
     L"Port_#0001.Hub_#0001", L"USB", L"USB\\VID_2341&PID_8036&REV_0100\0USB\\VID_2341&PID_8036\0", L"Arduino Leonardo", ROOT_HUB, 0},
    {&GUID_DEVCLASS_PORTS, L"USB\\VID_2341&PID_8036&MI_00\\7&2A3B4C5D&0&0000", L"COM12", L"Arduino Leonardo (COM12)", L"Arduino Leonardo",
     L"Arduino LLC (www.arduino.cc)", L"0000.0014.0000.001.000.000.000.000.000", L"USB",
     L"USB\\VID_2341&PID_8036&REV_0100&MI_00\0USB\\VID_2341&PID_8036&MI_00\0", NULL, L"USB\\VID_2341&PID_8036\\HIDPC", 0},
    /* an FTDI adapter, and the port of it */
    {&GUID_DEVCLASS_USB, L"USB\\VID_0403&PID_6001\\A50285BI", NULL, NULL, L"USB Serial Converter", L"FTDI", L"Port_#0006.Hub_#0001", L"USB",
     L"USB\\VID_0403&PID_6001&REV_0600\0USB\\VID_0403&PID_6001\0", L"FT232R USB UART", ROOT_HUB, 0},
    {&GUID_DEVCLASS_PORTS, L"FTDIBUS\\VID_0403+PID_6001+A50285BIA\\0000", L"COM6", L"USB Serial Port (COM6)", L"USB Serial Port", L"@oem5.inf,%ftdi%;FTDI",
     NULL, L"FTDIBUS", L"FTDIBUS\\COMPORT&VID_0403&PID_6001\0", NULL, L"USB\\VID_0403&PID_6001\\A50285BI", 0},
    /* an FTDI chip with two ports: the device, a function of it, and the port of that function */
    {&GUID_DEVCLASS_USB, L"USB\\VID_0403&PID_6010\\FT5ABCDE", NULL, NULL, L"USB Composite Device", L"(Standard USB Host Controller)",
     L"Port_#0008.Hub_#0001", L"USB", L"USB\\VID_0403&PID_6010\0", L"Dual RS232-HS", ROOT_HUB, 0},
    {&GUID_DEVCLASS_USB, L"USB\\VID_0403&PID_6010&MI_01\\7&4C5D6E7F&0&0001", NULL, NULL, L"USB Serial Converter B", L"FTDI", NULL, L"USB",
     L"USB\\VID_0403&PID_6010&MI_01\0", NULL, L"USB\\VID_0403&PID_6010\\FT5ABCDE", 0},
    {&GUID_DEVCLASS_PORTS, L"FTDIBUS\\VID_0403+PID_6010+FT5ABCDEB\\0000", L"COM15", L"USB Serial Port (COM15)", L"USB Serial Port", L"FTDI",
     NULL, L"FtdiBus", L"FTDIBUS\\COMPORT&VID_0403&PID_6010\0", NULL, L"USB\\VID_0403&PID_6010&MI_01\\7&4C5D6E7F&0&0001", 0},
    /* a part of a device that Windows does not say what it is a part of */
    {&GUID_DEVCLASS_PORTS, L"USB\\VID_1A86&PID_55D2&MI_00\\7&5D6E7F80&0&0000", L"COM16", L"USB-Enhanced-SERIAL-A CH342 (COM16)",
     L"USB-Enhanced-SERIAL-A CH342", L"wch.cn", NULL, L"USB", NULL, NULL, NULL, 0},
    /* a board that Windows was told to name in a way of its own */
    {&GUID_DEVCLASS_PORTS, L"USB\\A_BOARD\\0002", L"COM17", L"STMicroelectronics Virtual COM Port (COM17)",
     L"STMicroelectronics Virtual COM Port", L"STMicroelectronics", NULL, L"USB", L"USB\\VID_0483&PID_5740&REV_0200\0USB\\VID_0483&PID_5740\0",
     NULL, ROOT_HUB, 0},
    /* two paired Bluetooth devices, neither of them connected, and the two ports of the second */
    {&GUID_DEVCLASS_BLUETOOTH, L"BTHENUM\\DEV_0006667D800C\\7&2A4F5D3C&0&BLUETOOTHDEVICE_0006667D800C", NULL, L"Headphones", L"Bluetooth Device",
     L"Microsoft", NULL, L"BTHENUM", L"BTHENUM\\DEV_0006667D800C\0", NULL, NULL, 1},
    {&GUID_DEVCLASS_BLUETOOTH, L"BTHENUM\\DEV_98D331F51A2B\\7&2A4F5D3C&0&BLUETOOTHDEVICE_98D331F51A2B", NULL, L"HC-05", L"Bluetooth Device",
     L"Microsoft", NULL, L"BTHENUM", L"BTHENUM\\DEV_98D331F51A2B\0", NULL, NULL, 1},
    {&GUID_DEVCLASS_PORTS, L"BTHENUM\\" SERIAL_PORT_CLASS L"_LOCALMFG&0000\\7&2A4F5D3C&0&000000000000_00000001", L"COM8",
     L"Standard Serial over Bluetooth link (COM8)", L"Standard Serial over Bluetooth link", L"Microsoft", NULL, L"BTHENUM",
     L"BTHENUM\\" SERIAL_PORT_CLASS L"_LOCALMFG&0000\0", NULL, NULL, 0},
    {&GUID_DEVCLASS_PORTS, L"BTHENUM\\" SERIAL_PORT_CLASS L"_VID&00010001_PID&0001\\7&2A4F5D3C&0&98D331F51A2B_C00000000", L"COM9",
     L"Standard Serial over Bluetooth link (COM9)", L"Standard Serial over Bluetooth link", L"Microsoft", NULL, L"BTHENUM",
     L"BTHENUM\\" SERIAL_PORT_CLASS L"_VID&00010001_PID&0001\0", NULL, NULL, 0},
    /* a modem, with no friendly name */
    {&GUID_DEVCLASS_MODEM, L"USB\\VID_12D1&PID_1001&MI_00\\7&3B4C5D6E&0&0000", L"com10", NULL, L"Mobile Connect - 3G Modem", L"Huawei",
     L"0000.0014.0000.005.000.000.000.000.000", L"USB", L"USB\\VID_12D1&PID_1001&REV_0000&MI_00\0", L"HUAWEI Mobile",
     L"USB\\VID_12D1&PID_1001\\5&1D2F3A4B&0&5", 0},
    /* one with a long name */
    {&GUID_DEVCLASS_PORTS, L"USB\\VID_10C4&PID_EA60\\0001", L"COM11", L"Silicon Labs CP210x USB to UART Bridge (COM11)",
     L"Silicon Labs CP210x USB to UART Bridge", L"Silicon Labs", L"Port_#0007.Hub_#0001", L"USB", L"USB\\VID_10C4&PID_EA60\0",
     LONGEST, ROOT_HUB, 0},
    /* two whose own keys say nothing: one has no name of a port in it, the other cannot be opened */
    {&GUID_DEVCLASS_PORTS, L"ROOT\\PORTS\\0000", NULL, L"Nobody's port", NULL, NULL, NULL, L"ROOT", NULL, NULL, NULL, 0},
    {&GUID_DEVCLASS_PORTS, L"ROOT\\PORTS\\0001", L"COM13", L"A locked port (COM13)", NULL, NULL, NULL, L"ROOT", NULL, NULL, NULL, 2},
    /* and one of a kind that no list of kinds has, with a text that is longer than any that is taken */
    {&GUID_DEVCLASS_PORTS, L"ROOT\\PORTS\\0002", L"COM14", L"Virtual Serial Port 14", NULL, L"Somebody", TOO_LONG, L"ROOT", NULL, NULL, NULL, 0},
};
#define DEVICES ((int)(sizeof g_devices / sizeof g_devices[0]))

static int g_sets;   /* lists of devices the listing holds */
static int g_keys;   /* and keys */
static int g_misuse; /* calls with what was not theirs */
static LONG g_registry = ERROR_SUCCESS; /* what the registry answers when it is asked for the ports */
static LONG g_breaks = ERROR_SUCCESS;   /* and what it answers from the fourth of them on */
static int g_asked;                     /* how often it was asked for one */
static int g_no_database;
static int g_memory = -1; /* so often there is memory for a list, or for a longer one (-1: always) */
static int g_given_back;  /* how often a list was given back by the listing itself */
static int g_unended; /* its texts end where they end, with no 0 behind them, as a driver may have written them */

/* The list that is being made, with a fence behind it. */
#define FENCE 65536
static unsigned char *g_block;
static size_t g_block_size;

static void look_at_fence(void)
{
    int i;
    for (i = 0; g_block != NULL && i < FENCE; i++) {
        if (g_block[g_block_size + (size_t)i] == 0xA5) continue;
        g_misuse++;
        printf("NOTE the listing wrote beyond its memory\n");
        g_block = NULL;
    }
}

static void *with_fence(void *block, size_t size)
{
    if (block != NULL) look_at_fence(); /* or it is a new list, and the one before it is gone */
    if (g_memory == 0) return NULL;
    if (g_memory > 0) g_memory--;
    g_block = (unsigned char *)realloc(block, size + FENCE);
    g_block_size = size;
    if (g_block != NULL) memset(g_block + size, 0xA5, FENCE);
    return g_block;
}

static void give_back(void *block)
{
    if (block != NULL) {
        look_at_fence();
        g_block = NULL;
        g_given_back++;
    }
    free(block);
}

/* A list of devices is a class (its number below, or 0 for one that is empty
 * and has devices opened in it) and whether those that are away are in it. */
static const GUID *const k_classes[] = {NULL, &GUID_DEVCLASS_PORTS, &GUID_DEVCLASS_MODEM, &GUID_DEVCLASS_BLUETOOTH, &GUID_DEVCLASS_USB};
#define SET(number, all) ((HDEVINFO)(INT_PTR)(0x5E70 + (number) * 2 + (all)))
#define THE_PORTS ((HKEY)(INT_PTR)0x4B00)
#define KEY_OF(device) ((HKEY)(INT_PTR)(0x4C00 + (device)))

static int is_set(HDEVINFO set)
{
    int number = (int)(INT_PTR)set - 0x5E70;
    if (g_sets > 0 && number >= 0 && number < 10) return 1;
    g_misuse++;
    return 0;
}

/* The device a call is about, or -1. */
static int which(HDEVINFO set, const SP_DEVINFO_DATA *data)
{
    int number = (int)data->DevInst - 1;
    if (is_set(set) && data->cbSize == sizeof *data && number >= 0 && number < DEVICES) return number;
    g_misuse++;
    return -1;
}

static HDEVINFO WINAPI db_class(const GUID *wanted, PCWSTR enumerator, HWND window, DWORD flags)
{
    int i;
    if (enumerator != NULL || window != NULL || (flags & ~(DWORD)DIGCF_PRESENT)) g_misuse++;
    for (i = 1; i < 5 && !g_no_database; i++) {
        if (memcmp(k_classes[i], wanted, sizeof *wanted) != 0) continue;
        g_sets++;
        return SET(i, flags == 0);
    }
    SetLastError(ERROR_INVALID_CLASS);
    return INVALID_HANDLE_VALUE;
}

static HDEVINFO WINAPI db_empty(const GUID *wanted, HWND window)
{
    if (wanted != NULL || window != NULL) g_misuse++;
    if (g_no_database) return INVALID_HANDLE_VALUE;
    g_sets++;
    return SET(0, 0);
}

static BOOL WINAPI db_free(HDEVINFO set)
{
    if (is_set(set)) g_sets--;
    look_at_fence();
    return TRUE;
}

static BOOL WINAPI db_next(HDEVINFO set, DWORD index, SP_DEVINFO_DATA *data)
{
    int number = (int)(INT_PTR)set - 0x5E70, i;
    if (!is_set(set) || data->cbSize != sizeof *data) return FALSE;
    for (i = 0; i < DEVICES; i++) {
        if (g_devices[i].in_class != k_classes[number / 2] || (g_devices[i].away == 1 && number % 2 == 0)) continue;
        if (index-- > 0) continue;
        data->DevInst = (DWORD)i + 1;
        return TRUE;
    }
    SetLastError(ERROR_NO_MORE_ITEMS);
    return FALSE;
}

/* One device by its instance id, whatever class it is in. */
static BOOL WINAPI db_open(HDEVINFO set, PCWSTR instance, HWND window, DWORD flags, SP_DEVINFO_DATA *data)
{
    int i;
    if (!is_set(set) || window != NULL || flags != 0 || (data != NULL && data->cbSize != sizeof *data)) return FALSE;
    for (i = 0; i < DEVICES; i++) {
        if (_wcsicmp(g_devices[i].instance, instance) != 0) continue;
        if (data != NULL) data->DevInst = (DWORD)i + 1;
        return TRUE;
    }
    SetLastError(ERROR_NO_SUCH_DEVINST);
    return FALSE;
}

/* A text (or a list of them) as the calls hand one out: whole or not at all.
 * What was in its place before is not theirs to clear. */
static BOOL hand_out(const wchar_t *text, int is_list, void *into, DWORD size, DWORD *needs)
{
    size_t length;
    if (text == NULL) {
        SetLastError(ERROR_INVALID_DATA);
        return FALSE;
    }
    length = wcslen(text) + 1;
    while (is_list && text[length] != 0) length += wcslen(text + length) + 1;
    length = (length + (is_list ? 1u : 0u) - (g_unended ? 1u : 0u)) * sizeof(wchar_t);
    if (needs != NULL) *needs = (DWORD)length;
    if (length > size) {
        SetLastError(ERROR_INSUFFICIENT_BUFFER);
        return FALSE;
    }
    memcpy(into, text, length);
    return TRUE;
}

static BOOL WINAPI db_text(HDEVINFO set, SP_DEVINFO_DATA *data, DWORD property, DWORD *type, BYTE *into, DWORD size, DWORD *needs)
{
    int i = which(set, data);
    const wchar_t *text = NULL;
    if (i < 0) return FALSE;
    switch (property) {
    case SPDRP_FRIENDLYNAME: text = g_devices[i].friendly; break;
    case SPDRP_DEVICEDESC: text = g_devices[i].description; break;
    case SPDRP_MFG: text = g_devices[i].maker; break;
    case SPDRP_LOCATION_INFORMATION: text = g_devices[i].place; break;
    case SPDRP_ENUMERATOR_NAME: text = g_devices[i].enumerator; break;
    case SPDRP_HARDWAREID: text = g_devices[i].hardware; break;
    default: g_misuse++; break;
    }
    if (type != NULL) *type = property == SPDRP_HARDWAREID ? REG_MULTI_SZ : REG_SZ;
    return hand_out(text, property == SPDRP_HARDWAREID, into, size, needs);
}

static BOOL WINAPI db_instance(HDEVINFO set, SP_DEVINFO_DATA *data, PWSTR into, DWORD letters, DWORD *needs)
{
    int i = which(set, data);
    return i >= 0 && hand_out(g_devices[i].instance, 0, into, letters * (DWORD)sizeof(wchar_t), needs);
}

static int same_property(const DEVPROPKEY *a, const DEVPROPKEY *b)
{
    return a->pid == b->pid && memcmp(&a->fmtid, &b->fmtid, sizeof a->fmtid) == 0;
}

static BOOL WINAPI db_property(HDEVINFO set, SP_DEVINFO_DATA *data, const DEVPROPKEY *key, DEVPROPTYPE *type, BYTE *into, DWORD size,
                               DWORD *needs, DWORD flags)
{
    int i = which(set, data);
    if (i < 0 || flags != 0) return FALSE;
    *type = DEVPROP_TYPE_STRING;
    if (same_property(key, &DEVPKEY_Device_BusReportedDeviceDesc)) return hand_out(g_devices[i].reported, 0, into, size, needs);
    if (same_property(key, &DEVPKEY_Device_Parent)) return hand_out(g_devices[i].parent, 0, into, size, needs);
    g_misuse++;
    SetLastError(ERROR_NOT_FOUND);
    return FALSE;
}

static HKEY WINAPI db_key(HDEVINFO set, SP_DEVINFO_DATA *data, DWORD scope, DWORD profile, DWORD kind, REGSAM access)
{
    int i = which(set, data);
    if (i < 0 || g_devices[i].away == 2 || scope != DICS_FLAG_GLOBAL || profile != 0 || kind != DIREG_DEV || access != KEY_QUERY_VALUE) {
        SetLastError(ERROR_ACCESS_DENIED);
        return INVALID_HANDLE_VALUE;
    }
    g_keys++;
    return KEY_OF(i);
}

static LONG WINAPI key_open(HKEY under, PCWSTR path, DWORD options, REGSAM access, HKEY *key)
{
    if (under != HKEY_LOCAL_MACHINE || options != 0 || access != KEY_QUERY_VALUE ||
        _wcsicmp(path, L"HARDWARE\\DEVICEMAP\\SERIALCOMM") != 0) {
        g_misuse++;
        return ERROR_FILE_NOT_FOUND;
    }
    if (g_registry != ERROR_SUCCESS) return g_registry;
    g_keys++;
    *key = THE_PORTS;
    return ERROR_SUCCESS;
}

static LONG WINAPI key_close(HKEY key)
{
    if (g_keys == 0 || (key != THE_PORTS && (key < KEY_OF(0) || key >= KEY_OF(DEVICES)))) g_misuse++;
    else g_keys--;
    return ERROR_SUCCESS;
}

static LONG WINAPI key_value(HKEY key, PCWSTR name, DWORD *reserved, DWORD *type, BYTE *into, DWORD *size)
{
    int i = (int)((INT_PTR)key - (INT_PTR)KEY_OF(0));
    if (g_keys == 0 || reserved != NULL || i < 0 || i >= DEVICES || _wcsicmp(name, L"PortName") != 0) {
        g_misuse++;
        return ERROR_INVALID_HANDLE;
    }
    if (g_devices[i].port == NULL) return ERROR_FILE_NOT_FOUND;
    *type = REG_SZ;
    return hand_out(g_devices[i].port, 0, into, *size, size) ? ERROR_SUCCESS : ERROR_MORE_DATA;
}

static LONG WINAPI key_list(HKEY key, DWORD index, PWSTR name, DWORD *letters, DWORD *reserved, DWORD *type, BYTE *into, DWORD *size)
{
    wchar_t port[16];
    int i;
    if (g_keys == 0 || key != THE_PORTS || reserved != NULL) {
        g_misuse++;
        return ERROR_INVALID_HANDLE;
    }
    if (index == 0) g_asked = 0;
    if (++g_asked > 1000) {
        g_misuse++; /* it would never end */
        return ERROR_NO_MORE_ITEMS;
    }
    if (g_breaks != ERROR_SUCCESS && index >= 3) return g_breaks;
    for (i = 0; i < PORTS; i++) {
        if (g_hidden[i] || index-- > 0) continue;
        if (wcslen(g_ports[i].device) + 1 > *letters) return ERROR_MORE_DATA;
        wcscpy(name, g_ports[i].device);
        *letters = (DWORD)wcslen(name);
        *type = g_ports[i].kind ? g_ports[i].kind : REG_SZ;
        return hand_out(g_ports[i].port, 0, into, *size, size) ? ERROR_SUCCESS : ERROR_MORE_DATA;
    }
    if ((int)index >= g_more) return ERROR_NO_MORE_ITEMS;
    *letters = (DWORD)swprintf(name, *letters, L"\\Device\\Card%d", (int)index);
    swprintf(port, 16, L"COM%d", 101 + (int)index);
    *type = REG_SZ;
    return hand_out(port, 0, into, *size, size) ? ERROR_SUCCESS : ERROR_MORE_DATA;
}

#define SetupDiGetClassDevsW(wanted, enumerator, window, flags) db_class(wanted, enumerator, window, flags)
#define SetupDiCreateDeviceInfoList(wanted, window) db_empty(wanted, window)
#define SetupDiDestroyDeviceInfoList(set) db_free(set)
#define SetupDiEnumDeviceInfo(set, index, data) db_next(set, index, data)
#define SetupDiOpenDeviceInfoW(set, instance, window, flags, data) db_open(set, instance, window, flags, data)
#define SetupDiGetDeviceRegistryPropertyW(set, data, property, type, into, size, needs) db_text(set, data, property, type, into, size, needs)
#define SetupDiGetDeviceInstanceIdW(set, data, into, letters, needs) db_instance(set, data, into, letters, needs)
#define SetupDiGetDevicePropertyW(set, data, key, type, into, size, needs, flags) db_property(set, data, key, type, into, size, needs, flags)
#define SetupDiOpenDevRegKey(set, data, scope, profile, kind, access) db_key(set, data, scope, profile, kind, access)
#define RegOpenKeyExW(under, path, options, access, key) key_open(under, path, options, access, key)
#define RegCloseKey(key) key_close(key)
#define RegQueryValueExW(key, name, reserved, type, into, size) key_value(key, name, reserved, type, into, size)
#define RegEnumValueW(key, index, name, letters, reserved, type, into, size) key_list(key, index, name, letters, reserved, type, into, size)
#define realloc(block, size) with_fence(block, size)
#define free(block) give_back(block)

#include "../src/serial_win.c"

#undef realloc
#undef free

#include "srx_exports.h"

/* ------------------------------------------------------------------------- */
/* the reading of an id                                                       */
/* ------------------------------------------------------------------------- */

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
    NUMBERS("USB\\VID_1B4F&PID_9206&REV_0100", "1B4F", "9206");
    NUMBERS("USB\\VID_G234&PID_:123", "", "");
    NUMBERS("USB\\VID_/234&PID_@123", "", "");
    /* the other way of writing them, with the kind of the number before it */
    NUMBERS("BTHENUM\\{00001101-0000-1000-8000-00805F9B34FB}_VID&0001004C_PID&A027\\8", "004C", "A027");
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
    SERIAL("FTDIBUS\\VID_0403+PID_6001+10&2E1B8CF2&0&1\\0000", "");
    SERIAL("FTDIBUS\\VID_0403+PID_6001\\0000", "");
    SERIAL("ACPI\\PNP0501\\1", "1");
    SERIAL("", "");
}

#define BLUETOOTH "BTHENUM\\{00001101-0000-1000-8000-00805F9B34FB}_LOCALMFG&0000\\7&2A4F5D3C&0&"

static void test_bluetooth(void)
{
    static const char *const none[] = {/* twelve that are not all hex digits */
                                       BLUETOOTH "98D331F51A2G_C00000000", BLUETOOTH "@8D331F51A2B_C00000000",
                                       BLUETOOTH "98D3/1F51A2B_C00000000", BLUETOOTH "98D331F51:2B_C00000000"};
    char address[32];
    srx_listed_port port;
    int i;

    for (i = 0; i < (int)(sizeof none / sizeof none[0]); i++) {
        CHECK(address_from_instance(none[i], address, sizeof address) == -1);
        same(__LINE__, "the address", address, "");
    }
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
    same(__LINE__, "the incoming port", port.description, "Bluetooth (incoming)");
    same(__LINE__, "its place", port.location, "");
    same(__LINE__, "its product", port.product, "");
    /* the one that reaches a device says where the device is, and its name if
     * this PC is paired with it (which it is not with this one) */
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

static void test_letters(void)
{
    char text[] = "az AZ `{@[ 09";
    make_upper(text);
    same(__LINE__, "in capitals", text, "AZ AZ `{@[ 09");
    CHECK(has_nocase("a port of FTDI's", "ftdi") == 1);
    CHECK(has_nocase("a port of FTDI's", "ftdi's") == 1);
    CHECK(has_nocase("a port of FTDI's", "xtdi") == 0);
    CHECK(has_nocase("a port of FTDI's", "ftdi's!") == 0);
    CHECK(has_nocase("", "ftdi") == 0);
}

static void test_names(void)
{
    static const char *const good[][2] = {{"COM3", "COM3"},       {"com3", "COM3"},  {"COM3:", "COM3"}, {"\\\\.\\COM12", "COM12"},
                                          {"//./com4", "COM4"},   {"CNCA0", "CNCA0"}, {"cncb0:", "CNCB0"},
                                          {"AZaz09-_.", "AZAZ09-_."}};
    static const char *const bad[] = {"", ":", "C:\\port", "COM3 COM4", "\\\\.\\", "COM3\\..\\COM4", "\\\\server\\COM3", "caf\xC3\xA9",
                                      /* the neighbours of what a name can have in it */
                                      "COM@", "COM[", "COM`", "COM{", "COM/", "COM:3", "COM,", "COM^"};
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

/* ------------------------------------------------------------------------- */
/* the listing                                                                */
/* ------------------------------------------------------------------------- */

/* what srx_port_info tells, by its number */
enum { DESCRIPTION = 1, MANUFACTURER = 2, PRODUCT = 3, SERIAL_NUMBER = 4, VENDOR = 5, PRODUCT_ID = 6, TRANSPORT = 7, LOCATION = 8 };

/* The eight things known of a port, in that order. */
static void port_is(int line, const char *port, const char *const want[8])
{
    int i;
    for (i = 0; i < 8; i++) {
        const char *got = srx_port_info(port, DESCRIPTION + i);
        g_checks++;
        if (got != NULL && strcmp(got, want[i]) == 0) continue;
        g_failures++;
        printf("FAIL line %d: item %d of %s is [%s] and not [%s]\n", line, DESCRIPTION + i, port, got ? got : "NULL", want[i]);
    }
}

/* description, manufacturer, product, serial number, vendor, product id, transport, location */
#define PORT(name, ...) \
    do { \
        static const char *const want[8] = {__VA_ARGS__}; \
        port_is(__LINE__, name, want); \
    } while (0)

static void nothing_kept(int line)
{
    g_checks++;
    if (g_sets == 0 && g_keys == 0 && g_misuse == 0) return;
    g_failures++;
    printf("FAIL line %d: after a listing %d lists of devices and %d keys are kept, and %d calls used what was not theirs\n", line,
           g_sets, g_keys, g_misuse);
}

static void test_listing(void)
{
    same(__LINE__, "the list", srx_ports_text(),
         "CNCA0\nCNCB0\nCOM1\nCOM3\nCOM4\nCOM6\nCOM8\nCOM9\nCOM10\nCOM11\nCOM12\nCOM13\nCOM14\nCOM15\nCOM16\nCOM17");
    CHECK(srx_text_length(srx_last_error()) == 0);

    PORT("COM1", "Communications Port", "(Standard port types)", "", "", "", "", "native", "");
    /* the device that has the name now, and not one that had it */
    PORT("COM3", "USB Serial Device", "Microsoft", "", "55000000000000000001", "2341", "0043", "usb", "Port_#0002.Hub_#0001");
    /* what the clone does not say stays unsaid: none of it is the hub's */
    PORT("COM4", "USB-SERIAL CH340", "wch.cn", "USB Serial", "", "1A86", "7523", "usb", "Port_#0003.Hub_#0003");
    /* a port that is a part of a USB device has the number and the name of the whole */
    PORT("COM12", "Arduino Leonardo", "Arduino LLC (www.arduino.cc)", "Arduino Leonardo", "HIDPC", "2341", "8036", "usb",
         "0000.0014.0000.001.000.000.000.000.000");
    PORT("COM6", "USB Serial Port", "FTDI", "FT232R USB UART", "A50285BI", "0403", "6001", "usb", "");
    PORT("COM15", "USB Serial Port", "FTDI", "Dual RS232-HS", "FT5ABCDE", "0403", "6010", "usb", "");
    PORT("COM16", "USB-Enhanced-SERIAL-A CH342", "wch.cn", "", "", "1A86", "55D2", "usb", "");
    PORT("COM17", "STMicroelectronics Virtual COM Port", "STMicroelectronics", "", "0002", "0483", "5740", "usb", "");
    /* of the two ports of a Bluetooth device, the one that reaches it */
    PORT("COM8", "Bluetooth (incoming)", "Microsoft", "", "", "", "", "bluetooth", "");
    PORT("COM9", "HC-05 (Bluetooth)", "Microsoft", "HC-05", "", "", "", "bluetooth", "98:D3:31:F5:1A:2B");
    /* a modem says what it is in its description, having no other name */
    PORT("COM10", "Mobile Connect - 3G Modem", "Huawei", "HUAWEI Mobile", "", "12D1", "1001", "usb",
         "0000.0014.0000.005.000.000.000.000.000");
    /* as much of a name as there is room for, cut between two letters */
    PORT("COM11", "Silicon Labs CP210x USB to UART Bridge", "Silicon Labs",
         TEN_IN_UTF8 TEN_IN_UTF8 TEN_IN_UTF8 TEN_IN_UTF8 "\xE4\xB8\xB2\xE5\x8F\xA3", "0001", "10C4", "EA60", "usb", "Port_#0007.Hub_#0001");
    /* what the database does not know, or cannot be asked, is as the name of the device has it */
    PORT("COM13", "\\Device\\VCP7", "", "", "", "", "", "usb", "");
    PORT("COM14", "Virtual Serial Port 14", "Somebody", "", "", "", "", "virtual", "");
    PORT("CNCA0", "\\Device\\com0com10", "", "", "", "", "", "virtual", "");

    /* a port is found by what is known of it, and by the device's own words */
    same(__LINE__, "an Arduino", srx_ports_find("Arduino"), "COM12");
    same(__LINE__, "an Uno", srx_ports_find("2341:0043"), "COM3");
    same(__LINE__, "an FTDI adapter", srx_ports_find("FT232R"), "COM6");
    same(__LINE__, "a Bluetooth board", srx_ports_find("HC-05"), "COM9");
    same(__LINE__, "the hub", srx_ports_find("USB2.0 Hub"), "");
    same(__LINE__, "the hub's number", srx_ports_find("000000000003"), "");
    CHECK(srx_port_known("com9") == 1);
    CHECK(srx_port_known("LPT1") == 0);
    CHECK(srx_port_known("COM77") == 0);
    CHECK(srx_port_known("COM78") == 0);
}

/* The Uno pulled out and plugged in again, and another device that gets its
 * name between two looks. */
static void test_comings_and_goings(void)
{
    const wchar_t *device = g_ports[COM3].device;

    CHECK(srx_ports_changed() == 0);
    g_hidden[COM3] = 1;
    CHECK(srx_ports_changed() == 1);
    CHECK(srx_port_known("COM3") == 0);
    CHECK(srx_ports_changed() == 1);
    CHECK(strstr(srx_ports_text(), "COM3") == NULL);
    CHECK(srx_ports_changed() == 0);
    g_hidden[COM3] = 0;
    CHECK(srx_ports_changed() == 1);
    same(__LINE__, "the Uno", srx_ports_find("2341:0043"), "COM3");
    CHECK(srx_ports_changed() == 0);

    g_ports[COM3].device = L"\\Device\\ProlificSerial0";
    CHECK(srx_ports_changed() == 1);
    CHECK(srx_ports_text()[0] != 0);
    CHECK(srx_ports_changed() == 0);
    g_ports[COM3].device = device;
    CHECK(srx_ports_changed() == 1);
    CHECK(srx_ports_text()[0] != 0);
}

/* What a port is taken for when all there is to go by is its device's name. */
static void test_drivers(void)
{
    static const struct {
        const wchar_t *device;
        const char *said;
        const char *transport;
    } k_drivers[] = {
        {L"\\Device\\USBSER000", "\\Device\\USBSER000", "usb"},
        {L"\\Device\\VCP0", "\\Device\\VCP0", "usb"},
        {L"\\Device\\Silabser0", "\\Device\\Silabser0", "usb"},
        {L"\\Device\\ProlificSerial0", "\\Device\\ProlificSerial0", "usb"},
        {L"\\Device\\USBPDO-5", "\\Device\\USBPDO-5", "usb"},
        {L"\\Device\\BthModem0", "\\Device\\BthModem0", "bluetooth"},
        {L"\\Device\\Serial0", "\\Device\\Serial0", "native"},
        {L"\\Device\\com0com10", "\\Device\\com0com10", "virtual"},
        {L"\\Device\\VSerial7_0", "\\Device\\VSerial7_0", "virtual"},
        {L"\\Device\\Other", "\\Device\\Other", ""},
    };
    const wchar_t *device = g_ports[COM3].device;
    int i;
    g_no_database = 1;
    for (i = 0; i < (int)(sizeof k_drivers / sizeof k_drivers[0]); i++) {
        g_ports[COM3].device = k_drivers[i].device;
        CHECK(srx_ports_text()[0] != 0);
        same(__LINE__, "the description", srx_port_info("COM3", DESCRIPTION), k_drivers[i].said);
        same(__LINE__, k_drivers[i].said, srx_port_info("COM3", TRANSPORT), k_drivers[i].transport);
    }
    g_no_database = 0;
    g_ports[COM3].device = device;
    CHECK(srx_ports_text()[0] != 0);
}

/* What a port is taken for by what its device is plugged into. */
static void test_buses(void)
{
    static const struct {
        const wchar_t *enumerator;
        const char *transport;
    } k_buses[] = {
        {L"ACPI", "native"},   {L"PCI", "native"}, {L"ISAPNP", "native"},    {L"MF", "native"},          {L"PCMCIA", "native"},
        {L"pci", "native"},    {L"USB", "usb"},    {L"FTDIBUS", "usb"},      {L"BTHENUM", "bluetooth"},  {L"BTHLEDEVICE", "bluetooth"},
        {L"ROOT", "virtual"},  {L"R", "virtual"},  {L"PCIE", "virtual"},     {NULL, ""},
    };
    known *it = &g_devices[DEVICES - 1];
    const wchar_t *enumerator = it->enumerator;
    int i;
    for (i = 0; i < (int)(sizeof k_buses / sizeof k_buses[0]); i++) {
        it->enumerator = k_buses[i].enumerator;
        CHECK(srx_ports_text()[0] != 0);
        same(__LINE__, "the transport", srx_port_info("COM14", TRANSPORT), k_buses[i].transport);
    }
    it->enumerator = enumerator;
    CHECK(srx_ports_text()[0] != 0);
}

/* A device's name in the system often ends in the name of its port, which
 * is told elsewhere. That is left out, and nothing else is. */
static void test_words(void)
{
    static const struct {
        const wchar_t *friendly;
        const char *said;
    } k_words[] = {
        {L"A port (COM14)", "A port"},
        {L"A port (com14)", "A port"},
        {L"A port (COM14) (COM14)", "A port (COM14)"},
        {L"A port (COM14) of a card", "A port (COM14) of a card"},
        {L"A port of a card (COM14", "A port of a card (COM14"},
        {L"A card (of 8 ports)", "A card (of 8 ports)"},
        {L"A port(COM14)", "A port(COM14)"},
        {L"A port COM14)", "A port COM14)"},
        {L"(COM14)", "(COM14)"},
        {L" (COM14)", " (COM14)"},
        {L"P", "P"},
        {L")", ")"},
    };
    known *it = &g_devices[DEVICES - 1];
    const wchar_t *friendly = it->friendly;
    int i;
    for (i = 0; i < (int)(sizeof k_words / sizeof k_words[0]); i++) {
        it->friendly = k_words[i].friendly;
        CHECK(srx_ports_text()[0] != 0);
        same(__LINE__, "the description", srx_port_info("COM14", DESCRIPTION), k_words[i].said);
    }
    it->friendly = friendly;
    CHECK(srx_ports_text()[0] != 0);
}

/* More ports than the listing has room for at first, and again more. */
static void test_many(void)
{
    static const int k_more[] = {1, 2, 17, 18, 100, 0};
    int i, ports;
    const char *at;
    for (i = 0; i < (int)(sizeof k_more / sizeof k_more[0]); i++) {
        g_more = k_more[i];
        for (at = srx_ports_text(), ports = 1; *at; at++) ports += *at == '\n';
        CHECK(ports == 16 + g_more);
        CHECK(srx_port_known("COM16") == 1); /* the last of the others */
        CHECK(srx_port_known("COM101") == (g_more >= 1));
        CHECK(srx_port_known("COM200") == (g_more >= 100));
    }
}

/* A registry that cannot be asked is not a PC without ports; and one that
 * has no such key is one. */
static void test_no_answer(void)
{
    int i;
    g_registry = ERROR_ACCESS_DENIED;
    same(__LINE__, "the list", srx_ports_text(), "");
    same(__LINE__, "the error", srx_last_error(), "the system would not list its serial ports");
    CHECK(srx_port_known("COM1") == 0);
    for (i = 0; i < 2; i++) {
        g_registry = i == 0 ? ERROR_FILE_NOT_FOUND : ERROR_PATH_NOT_FOUND;
        same(__LINE__, "the list", srx_ports_text(), "");
        same(__LINE__, "the error", srx_last_error(), "");
        CHECK(srx_ports_changed() == 0);
    }
    g_registry = ERROR_SUCCESS;
    CHECK(srx_ports_changed() == 1);
    CHECK(srx_port_known("COM1") == 1);
    /* one that stops answering in the middle: no list is better than a part
     * of one, or than asking for ever */
    g_breaks = ERROR_KEY_DELETED;
    same(__LINE__, "the list", srx_ports_text(), "");
    same(__LINE__, "the error", srx_last_error(), "the system would not list its serial ports");
    g_breaks = ERROR_SUCCESS;
    CHECK(srx_ports_text()[0] != 0);
    CHECK(srx_port_known("COM16") == 1);
    /* the same of a system that has no memory for them, or not for all */
    g_more = 40;
    for (i = 0; i < 3; i++) {
        g_memory = i;
        g_given_back = 0;
        same(__LINE__, "the list", srx_ports_text(), "");
        same(__LINE__, "the error", srx_last_error(), "the system would not list its serial ports");
        CHECK(g_given_back == (i > 0)); /* what there was of a list */
    }
    g_memory = -1;
    g_more = 0;
    CHECK(srx_ports_text()[0] != 0);
    CHECK(srx_port_known("COM16") == 1);
}

/* The set of ports is stamped by all of it: a port's device and its name. */
static void test_stamp(void)
{
    unsigned a = 1, b = 1, c = 1, e = 1;
    stamp_one("\\Device\\USBSER000", "COM3", &a);
    stamp_one("\\Device\\Serial0", "COM1", &a);
    stamp_one("\\Device\\Serial0", "COM1", &b);
    stamp_one("\\Device\\USBSER000", "COM3", &b);
    stamp_one("\\Device\\VCP0", "COM3", &c);
    stamp_one("\\Device\\Serial0", "COM1", &c);
    stamp_one("\\Device\\USBSER000", "COM4", &e);
    stamp_one("\\Device\\Serial0", "COM1", &e);
    CHECK(a == b); /* in whatever order they are listed */
    CHECK(a != c); /* another device under the same name */
    CHECK(a != e); /* and the same one under another */
}

int main(void)
{
    /* what was printed survives a crash (not _IOLBF: Microsoft's runtime has
     * no line buffering, and ends a program that asks for it with size 0) */
    setvbuf(stdout, NULL, _IONBF, 0);
    test_usb();
    test_bluetooth();
    test_letters();
    test_names();
    test_stamp();
    nothing_kept(__LINE__);
    for (g_unended = 1; g_unended >= 0; g_unended--) test_listing();
    nothing_kept(__LINE__);
    test_comings_and_goings();
    nothing_kept(__LINE__);
    test_drivers();
    nothing_kept(__LINE__);
    test_buses();
    nothing_kept(__LINE__);
    test_words();
    nothing_kept(__LINE__);
    test_many();
    nothing_kept(__LINE__);
    test_no_answer();
    nothing_kept(__LINE__);
    if (g_failures) {
        printf("serialxt Windows listing test: %d of %d checks FAILED\n", g_failures, g_checks);
        return 1;
    }
    printf("serialxt Windows listing test: OK - %d checks\n", g_checks);
    return 0;
}
