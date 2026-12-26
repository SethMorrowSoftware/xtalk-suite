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
 * bits (or, when the test says so, something else). How a driver says so
 * differs, and so do the ways it goes wrong:
 *   Linux     tcsetattr says yes and leaves the bits that were there; a
 *             speed it lacks leaves the speed that was there, or becomes
 *             the nearest that it has
 *   macOS     tcsetattr takes the speeds it has a constant for and refuses
 *             everything if it is given another; IOSSIOSPEED sets those,
 *             and fails at one the device cannot do. (Here the driver also
 *             says what it made of the data bits, as few do on a Mac.)
 *   Windows   SetCommState sets the speed, then the shape, then the lines,
 *             and stops at the first the driver refuses: the worst it may
 *             do. A driver may also refuse a list of events for one of them.
 *
 * And what a driver is told is held to the letter: every speed by the name
 * the system has for it, every shape of a byte, and a port that was a
 * terminal a moment ago, as the systems hand them out, left with nothing of
 * a terminal's manners.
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
static int g_lacks = 7; /* data bits it cannot do */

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

/* A record that does not say how long it is is not taken. */
static int is_dcb(const DCB *it)
{
    if (it->DCBlength == sizeof *it) return 1;
    SetLastError(ERROR_INVALID_PARAMETER);
    return 0;
}

static BOOL device_get(HANDLE h, DCB *into)
{
    (void)h;
    if (!is_dcb(into)) return FALSE;
    *into = g_dcb;
    into->BaudRate = (DWORD)g_speed;
    return TRUE;
}

static BOOL device_set(HANDLE h, const DCB *want)
{
    (void)h;
    g_asked++;
    if (!is_dcb(want)) return FALSE;
    if (!can_run_at((int)want->BaudRate)) {
        SetLastError(ERROR_INVALID_PARAMETER);
        return FALSE;
    }
    g_speed = (int)want->BaudRate;
    if (want->ByteSize == g_lacks) {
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

/* As the last program left it, which may have been a terminal: every byte
 * that means something to one is acted on, a parity error is a question
 * mark, and the far end's lines hold the output off. */
static void plug_in(void)
{
    memset(&g_dcb, 0, sizeof g_dcb);
    g_dcb.DCBlength = sizeof g_dcb;
    g_dcb.ByteSize = 8;
    g_dcb.StopBits = ONESTOPBIT;
    g_dcb.fOutxDsrFlow = g_dcb.fDsrSensitivity = g_dcb.fErrorChar = g_dcb.fNull = 1;
    g_dcb.fAbortOnError = g_dcb.fOutX = g_dcb.fInX = 1;
    g_dcb.ErrorChar = '?';
    g_dcb.XonChar = 'a';
    g_dcb.XoffChar = 'b';
    g_speed = 1200;
}

/* Software flow control: the far end is stopped while there is still room for
 * what it has on its way, and told to go on before all of it is read; and
 * that this end has stopped the other does not stop this one. */
static int is_sensible(void)
{
    return g_dcb.XoffLim >= 256 && g_dcb.XonLim >= 256 && g_dcb.XonLim + g_dcb.XoffLim < 4096 && g_dcb.fTXContinueOnXoff;
}

static int has_shape(int bits, int parity, int stop_bits, int flow)
{
    static const BYTE k_parity[] = {NOPARITY, ODDPARITY, EVENPARITY, MARKPARITY, SPACEPARITY};
    return g_dcb.ByteSize == bits && g_dcb.Parity == k_parity[parity] && (g_dcb.fParity != 0) == (parity != SRX_PARITY_NONE) &&
           g_dcb.StopBits == (stop_bits == 1 ? ONESTOPBIT : (bits == 5 ? ONE5STOPBITS : TWOSTOPBITS)) &&
           (g_dcb.fOutxCtsFlow != 0) == (flow == SRX_FLOW_HARDWARE) && (g_dcb.fOutX != 0) == (flow == SRX_FLOW_SOFTWARE) &&
           (g_dcb.fInX != 0) == (flow == SRX_FLOW_SOFTWARE) &&
           (flow != SRX_FLOW_SOFTWARE || (g_dcb.XonChar == 0x11 && g_dcb.XoffChar == 0x13 && is_sensible()));
}

/* Every byte as it arrives, and nothing done about any. */
static int is_raw(void)
{
    return g_dcb.fBinary && !g_dcb.fOutxDsrFlow && !g_dcb.fDsrSensitivity && !g_dcb.fErrorChar && !g_dcb.fNull && !g_dcb.fAbortOnError;
}

#else /* Linux and macOS */

static struct termios g_termios; /* the settings it has; its speed is in g_speed */
static tcflag_t g_lacks_bits;    /* and what of a shape it leaves as it was, besides g_lacks */
static int g_own_door;           /* how often a speed came by number and not by name */
static int g_two_speeds;         /* how often it was to hear at one speed and speak at another */
static int g_fails;              /* it takes the settings and says that it did not */

/* The speeds that have a name (a B constant), those of both systems first. */
#define SPEED(baud) {baud, B##baud}
static const struct {
    int baud;
    speed_t constant;
} k_speeds[] = {SPEED(50),     SPEED(75),     SPEED(110),     SPEED(134),     SPEED(150),     SPEED(200),     SPEED(300),
                SPEED(600),    SPEED(1200),   SPEED(1800),    SPEED(2400),    SPEED(4800),    SPEED(9600),    SPEED(19200),
                SPEED(38400),  SPEED(57600),  SPEED(115200),  SPEED(230400),
    #if defined(__linux__)
                SPEED(460800), SPEED(500000), SPEED(576000),  SPEED(921600),  SPEED(1000000), SPEED(1152000), SPEED(1500000),
                SPEED(2000000), SPEED(2500000), SPEED(3000000), SPEED(3500000), SPEED(4000000),
    #endif
};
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

static int size_of(tcflag_t c) { return (c & CSIZE) == CS8 ? 8 : ((c & CSIZE) == CS7 ? 7 : ((c & CSIZE) == CS6 ? 6 : 5)); }

static int device_set(int fd, int when, const struct termios *want)
{
    int i, speed = 0;
    tcflag_t bits = g_termios.c_cflag & CSIZE, lacked;
    (void)fd;
    (void)when;
    g_asked++;
    g_two_speeds += cfgetispeed(want) != cfgetospeed(want);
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
    if (can_run_at(speed)) g_speed = speed; /* on Linux: no constant, or not a speed it has, no change */
    lacked = g_termios.c_cflag & g_lacks_bits;
    g_termios = *want;
    if (size_of(want->c_cflag) == g_lacks) g_termios.c_cflag = (g_termios.c_cflag & ~(tcflag_t)CSIZE) | bits;
    g_termios.c_cflag = (g_termios.c_cflag & ~g_lacks_bits) | lacked;
    if (g_fails) {
        g_fails = 0;
        errno = EIO;
        return -1;
    }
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
        g_own_door++;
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
static int g_makes = 0;  /* what the driver makes of the next such speed */
static int g_silent = 0; /* and the kernel will not say what */
int srxi_linux_set_speed(int fd, int baud)
{
    (void)fd;
    g_asked++;
    g_own_door++;
    if (can_run_at(baud)) g_speed = g_makes ? g_makes : baud;
    g_makes = 0;
    return 1;
}
int srxi_linux_get_speed(int fd)
{
    (void)fd;
    return g_silent ? 0 : g_speed;
}
    #endif
    #define tcgetattr(fd, into) device_get(fd, into)
    #define tcsetattr(fd, when, want) device_set(fd, when, want)

    #include "../src/serial_posix.c"

    #undef tcgetattr
    #undef tcsetattr

/* What a terminal does with what is typed at it, and a port must not: each
 * of these eats a byte, changes one, adds one, answers one, or waits for the
 * end of a line. */
#define TERMINAL_IN (BRKINT | PARMRK | INPCK | ISTRIP | INLCR | IGNCR | ICRNL | IXON | IXOFF | IXANY | IMAXBEL)
#define TERMINAL_LINE (ICANON | ECHO | ECHOE | ECHOK | ECHONL | ISIG | IEXTEN | TOSTOP | ECHOCTL | ECHOKE | ECHOPRT)
    #if defined(IUCLC)
        #define TERMINAL_UPPER IUCLC
    #else
        #define TERMINAL_UPPER 0
    #endif

/* As the system hands a port out: a terminal of the most eager kind. */
static void plug_in(void)
{
    memset(&g_termios, 0, sizeof g_termios);
    g_termios.c_iflag = TERMINAL_IN | TERMINAL_UPPER;
    g_termios.c_oflag = OPOST;
    g_termios.c_lflag = TERMINAL_LINE;
    g_termios.c_cflag = CS8 | HUPCL; /* it does not read, hangs up when the line does, and lets DTR go when it is closed */
    g_termios.c_cc[VMIN] = 4;
    g_termios.c_cc[VTIME] = 5;
    g_termios.c_cc[VSTART] = 'a';
    g_termios.c_cc[VSTOP] = 'b';
    g_termios.c_cc[VINTR] = 'c';
    g_speed = 9600;
    g_lacks_bits = 0;
}

    #if defined(CMSPAR)
        #define STUCK_PARITY CMSPAR
    #else
        #define STUCK_PARITY 0
    #endif

static int has_shape(int bits, int parity, int stop_bits, int flow)
{
    tcflag_t c = g_termios.c_cflag, p = c & (PARENB | PARODD | STUCK_PARITY);
    const tcflag_t k_parity[] = {0, PARENB | PARODD, PARENB, PARENB | PARODD | STUCK_PARITY, PARENB | STUCK_PARITY};
    return size_of(c) == bits && p == k_parity[parity] && ((c & CSTOPB) != 0) == (stop_bits == 2) &&
           (c & CRTSCTS) == (flow == SRX_FLOW_HARDWARE ? CRTSCTS : 0) &&
           (g_termios.c_iflag & (IXON | IXOFF)) == (tcflag_t)(flow == SRX_FLOW_SOFTWARE ? IXON | IXOFF : 0) &&
           (flow != SRX_FLOW_SOFTWARE || (g_termios.c_cc[VSTART] == 0x11 && g_termios.c_cc[VSTOP] == 0x13));
}

/* Every byte as it arrives, none added, and a read that has nothing says so. */
/* Bytes pass as they are, both ways; and what is no business of a serial
 * port's settings is as it was. */
static int is_raw(void)
{
    tcflag_t in = g_termios.c_iflag & (TERMINAL_IN | TERMINAL_UPPER);
    return (in & ~(tcflag_t)(IXON | IXOFF)) == 0 && (g_termios.c_iflag & IGNBRK) && (g_termios.c_oflag & OPOST) == 0 &&
           (g_termios.c_lflag & TERMINAL_LINE) == 0 && (g_termios.c_cflag & (CREAD | CLOCAL)) == (CREAD | CLOCAL) &&
           g_termios.c_cc[VMIN] == 1 && g_termios.c_cc[VTIME] == 0 && (g_termios.c_cflag & HUPCL) && g_termios.c_cc[VINTR] == 'c';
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

/* What it says begins so. (The rest is the system's own words.) */
static int begins(const char *words)
{
    if (strncmp(g_why, words, strlen(words)) == 0) return 1;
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
    CHECK(begins("the port cannot do 9000000 baud"));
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
    CHECK(begins("the port cannot do 9000000 baud"));
    CHECK(open_at(250000));
    CHECK(says(""));
    CHECK(g_speed == 250000);

    /* settings the device has already are given to it all the same: it may
     * have been asked by another program since */
    before = g_asked;
    CHECK(ask(250000, 8, NONE, 1, FREE));
    CHECK(g_asked > before);
}

/* What the driver is told, of everything a stack can ask for. */
static void test_every_shape(void)
{
    int bits, parity, stop_bits, flow;
    g_lacks = 0;
    CHECK(open_at(9600));
    CHECK(is_raw());
    for (bits = 5; bits <= 8; bits++) {
        for (parity = SRX_PARITY_NONE; parity <= SRX_PARITY_SPACE; parity++) {
            for (stop_bits = 1; stop_bits <= 2; stop_bits++) {
                for (flow = FREE; flow <= SOFT; flow++) {
#if !defined(_WIN32) && !defined(CMSPAR) /* a Mac */
                    if (parity >= SRX_PARITY_MARK) {
                        CHECK(!ask(9600, bits, parity, stop_bits, flow));
                        CHECK(says("this system does not do mark or space parity"));
                        CHECK(is_raw());
                        continue;
                    }
#endif
                    CHECK(ask(9600, bits, parity, stop_bits, flow));
                    CHECK(is_at(9600, bits, parity, stop_bits, flow));
                    CHECK(is_raw());
                }
            }
        }
    }
    g_lacks = 7;
}

#if !defined(_WIN32)
/* A speed that has a name goes to the driver by it, and by no other. */
static void test_every_speed(void)
{
    char words[64];
    int i;
    for (i = 0; i < SPEEDS; i++) {
        g_own_door = 0;
        if (can_run_at(k_speeds[i].baud)) {
            CHECK(open_at(k_speeds[i].baud));
            CHECK(g_speed == k_speeds[i].baud && g_own_door == 0);
            CHECK(ask(k_speeds[i].baud == 9600 ? 1200 : 9600, 8, NONE, 1, FREE));
            CHECK(ask(k_speeds[i].baud, 8, NONE, 1, FREE));
            CHECK(g_speed == k_speeds[i].baud && g_own_door == 0);
        } else {
            /* the device has not got it: a shape that came with it goes, too */
            CHECK(open_at(9600));
            CHECK(!ask(k_speeds[i].baud, 8, EVEN, 2, HARD));
            snprintf(words, sizeof words, "the port cannot do %d baud", k_speeds[i].baud);
            CHECK(says(words));
            CHECK(is_at(9600, 8, NONE, 1, FREE));
        }
    }
    /* and one that has none does not */
    g_own_door = 0;
    CHECK(open_at(31250));
    CHECK(g_speed == 31250 && g_own_door == 1);
}

/* A driver that leaves one part of a shape as it was is not believed, and
 * the part it lacks is named. */
static void test_a_part_it_lacks(void)
{
    static const struct {
        tcflag_t bits;
        int data_bits, parity, stop_bits, flow;
        const char *says;
    } k_parts[] = {
        {CSIZE, 5, EVEN, 2, HARD, "the port does not do 5 data bits"},
        {CSIZE, 6, ODD, 1, FREE, "the port does not do 6 data bits"},
        {CSTOPB, 8, EVEN, 2, HARD, "the port does not do 2 stop bits"},
        {CRTSCTS, 8, EVEN, 2, HARD, "the port does not do hardware flow control"},
        {PARENB | PARODD, 8, EVEN, 2, HARD, "the port does not do even parity"},
        {PARENB | PARODD, 8, ODD, 1, FREE, "the port does not do odd parity"},
        {PARODD, 8, ODD, 1, FREE, "the port does not do odd parity"},
    #if defined(CMSPAR)
        {CMSPAR, 8, SRX_PARITY_MARK, 1, FREE, "the port does not do mark parity"},
        {CMSPAR, 8, SRX_PARITY_SPACE, 1, FREE, "the port does not do space parity"},
    #endif
    };
    size_t i;
    for (i = 0; i < sizeof k_parts / sizeof k_parts[0]; i++) {
        CHECK(open_at(9600));
        g_lacks_bits = k_parts[i].bits;
        CHECK(!ask(57600, k_parts[i].data_bits, k_parts[i].parity, k_parts[i].stop_bits, k_parts[i].flow));
        CHECK(says(k_parts[i].says));
        CHECK(is_at(9600, 8, NONE, 1, FREE));
    }
    /* what it leaves was two stop bits: so it does not do one */
    CHECK(open_at(9600));
    CHECK(ask(9600, 8, NONE, 2, HARD));
    g_lacks_bits = CSTOPB;
    CHECK(!ask(9600, 8, NONE, 1, FREE));
    CHECK(says("the port does not do 1 stop bit"));
    CHECK(is_at(9600, 8, NONE, 2, HARD));

    /* a driver that takes the settings and then fails */
    CHECK(open_at(9600));
    g_fails = 1;
    CHECK(!ask(57600, 8, EVEN, 2, HARD));
    CHECK(says("the port refused those settings (input/output error)"));
    CHECK(is_at(9600, 8, NONE, 1, FREE));
}
#endif

#if defined(__linux__)
/* A driver that makes something else of a speed: near enough is taken, for
 * the two ends of a line may differ by two parts in a hundred, and what is
 * not is named with what it made instead. */
static void test_nearly(void)
{
    CHECK(open_at(9600));
    g_makes = 254900;
    CHECK(ask(250000, 8, NONE, 1, FREE));
    g_makes = 245100;
    CHECK(ask(250000, 8, NONE, 1, FREE));
    g_makes = 255100;
    CHECK(!ask(250000, 8, EVEN, 1, FREE));
    CHECK(says("the port cannot do 250000 baud (its driver chose 255100 instead)"));
    CHECK(is_at(250000, 8, NONE, 1, FREE));
    g_makes = 244900;
    CHECK(!ask(250000, 8, EVEN, 1, FREE));
    CHECK(says("the port cannot do 250000 baud (its driver chose 244900 instead)"));
    CHECK(is_at(250000, 8, NONE, 1, FREE));
    /* a kernel that will not say is believed */
    g_silent = 1;
    CHECK(ask(31250, 8, NONE, 1, FREE));
    g_silent = 0;
    CHECK(is_at(31250, 8, NONE, 1, FREE));
}
#endif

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
    CHECK(g_events == (EV_RXCHAR | EV_CTS | EV_DSR | EV_RLSD | EV_RING | EV_ERR | EV_BREAK | EV_TXEMPTY));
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
    test_every_shape();
#if !defined(_WIN32)
    test_every_speed();
    test_a_part_it_lacks();
#endif
#if defined(__linux__)
    test_nearly();
#endif
    test_only_speed();
#if !defined(_WIN32)
    CHECK(g_two_speeds == 0); /* a port has one, both ways */
#endif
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
