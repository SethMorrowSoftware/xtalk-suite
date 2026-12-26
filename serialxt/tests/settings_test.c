/*
 * settings_test.c - what a port is left with when it refuses what it was
 * asked for, on a device that is made up.
 *
 * A script that asks for a speed or a shape a device cannot do gets an
 * error, and the port goes on as it was. No system sees to that by itself.
 * Linux takes what the driver can do of a request and says yes. Windows
 * makes several requests of one, the speed first, and does not say that
 * those before the refused one are taken back. macOS refuses its own
 * answer: once a port has a speed of its own, the settings the system gives
 * out cannot be given back. So src/serial_posix.c and src/serial_win.c put
 * back what was there, and here they are, compiled into this program (the
 * #include below), with the calls that carry settings to a driver answered
 * by the test, under the rules of the system it is built on.
 *
 * The device runs at up to 3 million baud, any speed, and cannot do 7 data
 * bits. How a driver says so differs, and so do the ways it goes wrong:
 *   Linux     tcsetattr says yes and leaves the bits that were there; a
 *             speed it lacks leaves the speed that was there
 *   macOS     tcsetattr takes the speeds it has a constant for and refuses
 *             everything if it is given another; IOSSIOSPEED sets those,
 *             and fails at one the device cannot do. (Here the driver also
 *             says what it made of the data bits, as few do on a Mac.)
 *   Windows   SetCommState sets the speed, then the shape, then the lines,
 *             and stops at the first the driver refuses: the worst it may
 *             do. A driver may also refuse a list of events for one of them.
 *
 * These rules are written here from the systems' documents and sources and
 * from what was seen on them, not read from a driver while the test runs.
 * Every platform; built and run by ctest. It opens nothing.
 */
#if defined(__linux__) && !defined(_GNU_SOURCE)
    #define _GNU_SOURCE /* before the first header: CRTSCTS, and what serial_posix.c wants */
#endif
#include <stdio.h>
#include <string.h>

#if defined(_WIN32)
    #include <windows.h>
#else
    #include <errno.h>
    #include <stdarg.h>
    #include <sys/ioctl.h>
    #include <termios.h>
    #if defined(__APPLE__)
        #include <IOKit/serial/ioss.h>
    #endif
#endif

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
/* the device                                                                 */
/* ------------------------------------------------------------------------- */

#define TOP_SPEED 3000000

static int g_speed; /* what it runs at */
static int g_asked; /* how often it was given settings */

static int can_run_at(int baud) { return baud > 0 && baud <= TOP_SPEED; }

#if defined(_WIN32)

static DCB g_dcb;        /* the settings it has, its speed in g_speed */
static int g_dtr, g_rts; /* how its lines stand, which EscapeCommFunction
                          * moves and g_dcb does not hear of */
static int g_line_moves; /* how often either changed because of settings */
static DWORD g_events;
static int g_knows_txempty;

static void lines_as_in(const DCB *want)
{
    int dtr = want->fDtrControl == DTR_CONTROL_HANDSHAKE ? g_dtr : want->fDtrControl == DTR_CONTROL_ENABLE;
    int rts = want->fRtsControl == RTS_CONTROL_HANDSHAKE ? g_rts : want->fRtsControl == RTS_CONTROL_ENABLE;
    g_line_moves += (dtr != g_dtr) + (rts != g_rts);
    g_dtr = dtr;
    g_rts = rts;
}

static BOOL device_get(HANDLE h, DCB *into)
{
    (void)h;
    *into = g_dcb;
    into->BaudRate = (DWORD)g_speed;
    return TRUE;
}

static BOOL device_set(HANDLE h, const DCB *want)
{
    (void)h;
    g_asked++;
    if (!can_run_at((int)want->BaudRate)) {
        SetLastError(ERROR_INVALID_PARAMETER);
        return FALSE;
    }
    g_speed = (int)want->BaudRate;
    if (want->ByteSize == 7) {
        SetLastError(ERROR_INVALID_PARAMETER);
        return FALSE;
    }
    lines_as_in(want);
    g_dcb = *want;
    return TRUE;
}

static BOOL device_escape(HANDLE h, DWORD what)
{
    (void)h;
    if (what == SETDTR || what == CLRDTR) g_dtr = what == SETDTR;
    if (what == SETRTS || what == CLRRTS) g_rts = what == SETRTS;
    return TRUE;
}

static BOOL device_events(HANDLE h, DWORD events)
{
    (void)h;
    if (!g_knows_txempty && (events & EV_TXEMPTY)) {
        SetLastError(ERROR_INVALID_PARAMETER);
        return FALSE;
    }
    g_events = events;
    return TRUE;
}

    #define GetCommState(h, into) device_get(h, into)
    #define SetCommState(h, want) device_set(h, want)
    #define EscapeCommFunction(h, what) device_escape(h, what)
    #define SetCommMask(h, events) device_events(h, events)

    #include "../src/serial_win.c"

    #undef GetCommState
    #undef SetCommState
    #undef EscapeCommFunction
    #undef SetCommMask

static void plug_in(void)
{
    memset(&g_dcb, 0, sizeof g_dcb);
    g_dcb.DCBlength = sizeof g_dcb;
    g_dcb.ByteSize = 8;
    g_dcb.StopBits = ONESTOPBIT;
    g_speed = 1200;
}

static int has_shape(int bits, int parity, int stop_bits, int flow)
{
    static const BYTE k_parity[] = {NOPARITY, ODDPARITY, EVENPARITY, MARKPARITY, SPACEPARITY};
    return g_dcb.ByteSize == bits && g_dcb.Parity == k_parity[parity] &&
           g_dcb.StopBits == (stop_bits == 2 ? TWOSTOPBITS : ONESTOPBIT) &&
           (g_dcb.fOutxCtsFlow != 0) == (flow == SRX_FLOW_HARDWARE) && (g_dcb.fOutX != 0) == (flow == SRX_FLOW_SOFTWARE);
}

#else /* Linux and macOS */

static struct termios g_termios; /* the settings it has; its speed is in g_speed */

/* The speeds that have a B constant on both systems. */
static const struct {
    int baud;
    speed_t constant;
} k_speeds[] = {{1200, B1200},   {2400, B2400},     {4800, B4800},     {9600, B9600},    {19200, B19200},
                {38400, B38400}, {57600, B57600},   {115200, B115200}, {230400, B230400}};
#define SPEEDS ((int)(sizeof k_speeds / sizeof k_speeds[0]))

    #if defined(__linux__) && !defined(CBAUD)
        #define CBAUD 0010017
    #endif

static int device_get(int fd, struct termios *into)
{
    int i;
    (void)fd;
    *into = g_termios;
    for (i = 0; i < SPEEDS; i++) {
        if (k_speeds[i].baud == g_speed) {
            cfsetispeed(into, k_speeds[i].constant);
            cfsetospeed(into, k_speeds[i].constant);
            return 0;
        }
    }
    /* a speed of its own */
    into->c_ispeed = into->c_ospeed = (speed_t)g_speed;
    #if defined(__linux__)
    into->c_cflag = (into->c_cflag & ~(tcflag_t)CBAUD) | 0010000; /* BOTHER */
    #endif
    return 0;
}

static int device_set(int fd, int when, const struct termios *want)
{
    int i, speed = 0;
    tcflag_t bits = g_termios.c_cflag & CSIZE;
    (void)fd;
    (void)when;
    g_asked++;
    for (i = 0; i < SPEEDS; i++) {
    #if defined(__APPLE__)
        if (k_speeds[i].constant == want->c_ospeed) speed = k_speeds[i].baud;
    #else
        if (k_speeds[i].constant == cfgetospeed(want)) speed = k_speeds[i].baud;
    #endif
    }
    #if defined(__APPLE__)
    if (speed == 0) {
        errno = EINVAL;
        return -1;
    }
    #endif
    if (speed != 0) g_speed = speed; /* on Linux: no constant, no change */
    g_termios = *want;
    if ((want->c_cflag & CSIZE) == CS7) g_termios.c_cflag = (g_termios.c_cflag & ~(tcflag_t)CSIZE) | bits;
    return 0;
}

    #if defined(__APPLE__)
static int device_ioctl(int fd, unsigned long request, ...)
{
    va_list args;
    (void)fd;
    if (request == (unsigned long)IOSSIOSPEED) {
        speed_t speed;
        va_start(args, request);
        speed = *va_arg(args, speed_t *);
        va_end(args);
        g_asked++;
        if (can_run_at((int)speed)) {
            g_speed = (int)speed;
            return 0;
        }
        errno = EINVAL;
        return -1;
    }
    errno = ENOTTY;
    return -1;
}
        #define ioctl device_ioctl
    #else
/* in place of src/serial_linux_termios2.c: the kernel's TCSETS2 says yes
 * whatever the driver made of it, and TCGETS2 says what that was */
int srxi_linux_set_speed(int fd, int baud)
{
    (void)fd;
    g_asked++;
    if (can_run_at(baud)) g_speed = baud;
    return 1;
}
int srxi_linux_get_speed(int fd)
{
    (void)fd;
    return g_speed;
}
    #endif
    #define tcgetattr(fd, into) device_get(fd, into)
    #define tcsetattr(fd, when, want) device_set(fd, when, want)

    #include "../src/serial_posix.c"

    #undef tcgetattr
    #undef tcsetattr

static void plug_in(void)
{
    memset(&g_termios, 0, sizeof g_termios);
    g_termios.c_cflag = CS8 | CREAD;
    g_speed = 9600;
}

static int has_shape(int bits, int parity, int stop_bits, int flow)
{
    tcflag_t c = g_termios.c_cflag;
    int size = (c & CSIZE) == CS8 ? 8 : ((c & CSIZE) == CS7 ? 7 : ((c & CSIZE) == CS6 ? 6 : 5));
    int even_or_odd = (c & PARENB) == 0 ? SRX_PARITY_NONE : ((c & PARODD) ? SRX_PARITY_ODD : SRX_PARITY_EVEN);
    return size == bits && even_or_odd == parity && ((c & CSTOPB) != 0) == (stop_bits == 2) &&
           ((c & CRTSCTS) != 0) == (flow == SRX_FLOW_HARDWARE) && ((g_termios.c_iflag & IXON) != 0) == (flow == SRX_FLOW_SOFTWARE);
}

#endif

/* ------------------------------------------------------------------------- */
/* asking                                                                     */
/* ------------------------------------------------------------------------- */

static srx_native g_native;
static char g_why[256];

/* A port that was just opened: its first settings, with nothing to go back to. */
static int open_at(int baud)
{
    srx_settings first = {0, 8, SRX_PARITY_NONE, 1, SRX_FLOW_NONE};
    first.baud = baud;
    memset(&g_native, 0, sizeof g_native);
    g_native.set = first;
    g_why[0] = 0;
    plug_in();
#if defined(_WIN32)
    g_native.dtr = g_native.rts = g_dtr = g_rts = 1;
    return apply_settings(&g_native, &first, NULL, g_why, sizeof g_why);
#else
    return apply_settings(3, &first, NULL, g_why, sizeof g_why);
#endif
}

static int ask(int baud, int data_bits, int parity, int stop_bits, int flow)
{
    srx_settings want;
    want.baud = baud;
    want.data_bits = data_bits;
    want.parity = parity;
    want.stop_bits = stop_bits;
    want.flow = flow;
    g_why[0] = 0;
    return srxi_native_configure(&g_native, &want, g_why, sizeof g_why);
}

/* What the device has, and what this side says it has, are one thing. */
static int is_at(int baud, int data_bits, int parity, int stop_bits, int flow)
{
    const srx_settings *s = &g_native.set;
    if (g_speed != baud || !has_shape(data_bits, parity, stop_bits, flow)) {
        printf("NOTE the device runs at %d baud, %sin the shape asked about\n", g_speed,
               has_shape(data_bits, parity, stop_bits, flow) ? "" : "not ");
        return 0;
    }
    return s->baud == baud && s->data_bits == data_bits && s->parity == parity && s->stop_bits == stop_bits && s->flow == flow;
}

static int says(const char *words)
{
    if (strcmp(g_why, words) == 0) return 1;
    printf("NOTE it says [%s]\n", g_why);
    return 0;
}

#define NONE SRX_PARITY_NONE
#define EVEN SRX_PARITY_EVEN
#define ODD SRX_PARITY_ODD
#define FREE SRX_FLOW_NONE
#define HARD SRX_FLOW_HARDWARE
#define SOFT SRX_FLOW_SOFTWARE

/* One port through its life, from `start` baud: every refusal leaves it as
 * it was, and what it can do it still does afterwards. */
static void test_from(int start)
{
    printf("NOTE from %d baud\n", start);
    CHECK(open_at(start));
    CHECK(is_at(start, 8, NONE, 1, FREE));

    /* a speed no device has, by itself */
    CHECK(!ask(9000000, 8, NONE, 1, FREE));
    CHECK(strncmp(g_why, "the port cannot do 9000000 baud", 31) == 0);
    CHECK(is_at(start, 8, NONE, 1, FREE));

    /* a shape it lacks, with a part of it that it has: even parity went in
     * before 7 data bits were refused, and comes out again */
    CHECK(!ask(start, 7, EVEN, 1, FREE));
    CHECK(g_why[0] != 0 && strstr(g_why, "baud") == NULL); /* the speed is not to blame */
    CHECK(is_at(start, 8, NONE, 1, FREE));

    /* everything at once: a new speed, a new shape and flow control */
    CHECK(!ask(start == 115200 ? 57600 : 115200, 7, ODD, 2, HARD));
    CHECK(is_at(start, 8, NONE, 1, FREE));
    CHECK(!ask(300000, 7, EVEN, 2, SOFT));
    CHECK(is_at(start, 8, NONE, 1, FREE));
    CHECK(!ask(9000000, 8, EVEN, 2, SOFT));
    CHECK(is_at(start, 8, NONE, 1, FREE));

    /* what it can do, it does: a shape, a speed of its own, and back */
    CHECK(ask(start, 8, EVEN, 2, FREE));
    CHECK(is_at(start, 8, EVEN, 2, FREE));
    CHECK(!ask(9000000, 8, EVEN, 2, FREE));
    CHECK(is_at(start, 8, EVEN, 2, FREE));
    CHECK(ask(31250, 8, EVEN, 2, FREE));
    CHECK(is_at(31250, 8, EVEN, 2, FREE));
    CHECK(!ask(31250, 7, NONE, 1, HARD));
    CHECK(is_at(31250, 8, EVEN, 2, FREE));
    CHECK(ask(31250, 8, ODD, 1, HARD));
    CHECK(is_at(31250, 8, ODD, 1, HARD));
    CHECK(!ask(19200, 7, NONE, 1, FREE));
    CHECK(is_at(31250, 8, ODD, 1, HARD));
    CHECK(ask(9600, 8, NONE, 1, FREE));
    CHECK(is_at(9600, 8, NONE, 1, FREE));
}

/* A port that refuses the settings it is opened with says which. */
static void test_opening(void)
{
    int before;
    CHECK(!open_at(9000000));
    CHECK(strncmp(g_why, "the port cannot do 9000000 baud", 31) == 0);
    CHECK(open_at(250000));
    CHECK(says(""));
    CHECK(g_speed == 250000);

    /* settings the device has already are given to it all the same: it may
     * have been asked by another program since */
    before = g_asked;
    CHECK(ask(250000, 8, NONE, 1, FREE));
    CHECK(g_asked > before);
}

static void test_only_speed(void)
{
    const srx_settings now = {9600, 8, NONE, 1, FREE};
    srx_settings want = now;
    CHECK(!srxi_only_speed(&want, &now)); /* nothing is new */
    want.baud = 57600;
    CHECK(srxi_only_speed(&want, &now));
    CHECK(srxi_only_speed(&want, NULL));
    want.parity = EVEN;
    CHECK(!srxi_only_speed(&want, &now));
    CHECK(!srxi_only_speed(&want, NULL));
    want = now;
    want.baud = 57600;
    want.data_bits = 7;
    CHECK(!srxi_only_speed(&want, &now));
    want.data_bits = 8;
    want.stop_bits = 2;
    CHECK(!srxi_only_speed(&want, &now));
    want.stop_bits = 1;
    want.flow = HARD;
    CHECK(!srxi_only_speed(&want, &now));
}

#if defined(_WIN32)
/* On Windows DTR and RTS are among the settings, and a script may have moved
 * one since they were last given: neither a change nor a refusal may move it
 * back (a pulse on DTR restarts an Arduino). */
static void test_lines(void)
{
    char why[256];
    CHECK(open_at(9600));
    CHECK(g_dtr == 1 && g_rts == 1);
    CHECK(srxi_native_set_signal(&g_native, SRX_SIGNAL_DTR, 0, why, sizeof why));
    CHECK(g_dtr == 0);
    g_line_moves = 0;
    CHECK(!ask(9000000, 8, NONE, 1, FREE));
    CHECK(!ask(57600, 7, NONE, 1, FREE));
    CHECK(ask(57600, 8, NONE, 1, FREE));
    CHECK(g_line_moves == 0 && g_dtr == 0 && g_rts == 1);

    CHECK(srxi_native_set_signal(&g_native, SRX_SIGNAL_DTR, 1, why, sizeof why));
    CHECK(srxi_native_set_signal(&g_native, SRX_SIGNAL_RTS, 0, why, sizeof why));
    CHECK(!ask(9000000, 8, NONE, 1, FREE));
    CHECK(!ask(9600, 7, NONE, 1, FREE));
    CHECK(ask(9600, 8, NONE, 1, FREE));
    CHECK(g_line_moves == 0 && g_dtr == 1 && g_rts == 0);

    /* hardware flow control: the driver runs RTS, and goes on running it */
    CHECK(ask(9600, 8, NONE, 1, HARD));
    CHECK(g_dcb.fRtsControl == RTS_CONTROL_HANDSHAKE);
    CHECK(!ask(9000000, 8, NONE, 1, HARD));
    CHECK(!ask(57600, 7, NONE, 1, FREE));
    CHECK(g_dcb.fRtsControl == RTS_CONTROL_HANDSHAKE);
    CHECK(is_at(9600, 8, NONE, 1, HARD));
    CHECK(g_line_moves == 0);
}

static void test_events(void)
{
    g_knows_txempty = 1;
    g_events = 0;
    choose_events(NULL);
    CHECK((g_events & EV_RXCHAR) && (g_events & EV_CTS) && (g_events & EV_BREAK) && (g_events & EV_TXEMPTY));
    g_knows_txempty = 0;
    g_events = 0;
    choose_events(NULL);
    CHECK(g_events == EV_RXCHAR);
}
#endif

int main(void)
{
    setvbuf(stdout, NULL, _IONBF, 0);
    test_opening();
    test_from(9600);
    test_from(115200);
    test_from(250000);
    test_only_speed();
#if defined(_WIN32)
    test_lines();
    test_events();
#endif
    if (g_failures) {
        printf("serialxt settings test: %d of %d checks FAILED\n", g_failures, g_checks);
        return 1;
    }
    printf("serialxt settings test: OK - %d checks\n", g_checks);
    return 0;
}
