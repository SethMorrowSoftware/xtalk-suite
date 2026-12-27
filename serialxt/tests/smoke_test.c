/*
 * smoke_test.c - the runtime test of the serialxt shim.
 *
 * Links against the serialxt library and drives it through the same C entry
 * points the LCB binding calls.
 *
 * Most of it runs on the SIMULATED PORTS, which are the same handles, the
 * same buffers, the same event queue and the same refusals as a real port,
 * with a clock this file steps. So it is exact (a byte at 9600 baud arrives
 * 1041.67 microseconds after it was written, and the test says so) and it
 * gives the same answer on a laptop, in a container, on a CI runner and on
 * every platform. It proves what a compile cannot: that bytes arrive whole,
 * in order and at the speed the port is set to, that text is split at
 * characters and lines at their endings, that a full buffer holds the
 * sender off with flow control and loses bytes (counted) without it, that
 * the signal lines of one end are what the other end set, that every event
 * arrives in order with its time, that a device pulled out is reported
 * once and refuses further writes, that every bad argument is refused with
 * a sentence, and that a stale handle is harmless.
 *
 * Then THE SYSTEM'S OWN SERIAL CODE runs for real, where there is something
 * to run it on:
 *   - Linux and macOS: a pseudo terminal, which is a real tty to the kernel
 *     and to serial_posix.c (open, lock, raw mode, the port's thread, both
 *     directions under load, a full buffer, a hang-up when its far end
 *     closes). It has no signal lines and no UART, so the lines, a break
 *     and the error counts are asked for and whatever the kernel answers is
 *     checked for being consistent, not for a value. On Linux one is also
 *     opened while it is still on its way to its user, as a board is in the
 *     moment after it was plugged in.
 *   - any platform: SERIALXT_TEST_PORT names a port to open, and
 *     SERIALXT_TEST_PEER the port at its other end (a null-modem cable, a
 *     com0com pair, two ends of a socat link): bytes cross both ways, a
 *     small buffer fills and empties, the speed changes, and the handshake
 *     lines are followed where the pair carries them. This is how the
 *     Windows code is run without Windows hardware: built with MinGW and
 *     run under Wine, whose COM1 and COM2 are two pseudo terminals.
 *   - SERIALXT_TEST_PORT alone: that port is opened, set, listened to and
 *     closed, and nothing is written to it.
 *   - SERIALXT_TEST_ECHO beside SERIALXT_TEST_PORT: that port hears itself,
 *     so that one port does what a pair does. "wire" says that its two data
 *     pins are joined outside it, as by a wire from TX to RX on a USB
 *     adapter. "chip" has the test ask the driver to join them inside the
 *     UART, and then nothing leaves the port.
 *   - SERIALXT_TEST_SEND beside SERIALXT_TEST_PORT: that port may be written
 *     to though nobody answers, and its sending half is tried: held back,
 *     thrown away, sent, and closed with bytes still to go.
 *     The member's native lane does these three to the one port that
 *     GitHub's Windows machines have, which is how the Windows code meets
 *     Windows' own serial driver.
 *   - SERIALXT_TEST_UNPLUG beside SERIALXT_TEST_PORT: the port is opened
 *     and the test waits for it to be taken away.
 * Without those the section says what it skipped. The listing calls run
 * everywhere and print what the machine has.
 *
 * EVERY export of src/serial_shim.c is called here:
 * tools/check-shim-coverage.py refuses an export this file never calls.
 *
 * Enable with -DSERIALXT_BUILD_TESTS=ON, then run `ctest` (or the binary).
 */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#if defined(_WIN32)
    #include <windows.h>
    #include <winioctl.h>
    static void sleep_ms(int ms) { Sleep((DWORD)ms); }
    static double now_ms(void) /* the clock the library goes by; GetTickCount64 is up to 17 behind it */
    {
        LARGE_INTEGER now, frequency;
        QueryPerformanceFrequency(&frequency);
        QueryPerformanceCounter(&now);
        return (double)now.QuadPart * 1e3 / (double)frequency.QuadPart;
    }
    static double wall_seconds(void) /* the time of day, as an event's is told: seconds since 1970 */
    {
        FILETIME ft;
        ULARGE_INTEGER t;
        GetSystemTimeAsFileTime(&ft);
        t.LowPart = ft.dwLowDateTime;
        t.HighPart = ft.dwHighDateTime;
        return (double)t.QuadPart / 1e7 - 11644473600.0;
    }
#else
    #include <errno.h>
    #include <fcntl.h>
    #include <poll.h>
    #include <pthread.h>
    #include <sys/file.h>
    #include <sys/ioctl.h>
    #include <sys/stat.h>
    #include <unistd.h>
    static void sleep_ms(int ms)
    {
        struct timespec t;
        t.tv_sec = ms / 1000;
        t.tv_nsec = (long)(ms % 1000) * 1000000L;
        nanosleep(&t, NULL);
    }
    static double now_ms(void)
    {
        struct timespec t;
        clock_gettime(CLOCK_MONOTONIC, &t);
        return (double)t.tv_sec * 1000.0 + (double)t.tv_nsec / 1e6;
    }
    static double wall_seconds(void) /* the time of day, as an event's is told: seconds since 1970 */
    {
        struct timespec t;
        clock_gettime(CLOCK_REALTIME, &t);
        return (double)t.tv_sec + (double)t.tv_nsec / 1e9;
    }
#endif

#include "srx_exports.h"

/* The numbers the binding passes (src/serialxt.lcb names the same ones). */
#define SXP_NONE 0
#define SXP_ODD 1
#define SXP_EVEN 2
#define SXP_MARK 3
#define SXP_SPACE 4
#define SXF_NONE 0
#define SXF_HARDWARE 1
#define SXF_SOFTWARE 2
#define LINE_CTS 1
#define LINE_DSR 2
#define LINE_DCD 4
#define LINE_RING 8
#define LINE_DTR 16
#define LINE_RTS 32
#define LINE_BREAK 64
#define EVT_CTS 1
#define EVT_DSR 2
#define EVT_DCD 3
#define EVT_RING 4
#define EVT_BREAK 5
#define EVT_FRAMING 6
#define EVT_PARITY 7
#define EVT_OVERRUN 8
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

/* A refusal: the call's "no" value, and a sentence saying why. */
#define REFUSED(call, no) \
    do { \
        CHECK((call) == (no)); \
        CHECK(srx_text_length(srx_last_error()) > 0); \
    } while (0)

static int text_is(const char *got, const char *want) { return got != NULL && strcmp(got, want) == 0; }

static int error_has(const char *part) { return strstr(srx_last_error(), part) != NULL; }

static int close_to(double a, double b) { return a - b < 1e-9 && b - a < 1e-9; }

static int put(int port, const char *text) { return srx_write(port, (const unsigned char *)text, (int)strlen(text)); }

static void step(int port, double ms) { CHECK(srx_sim_step(port, ms) == 1); }

/* The next event is of this kind with this value. */
#define EVENT(port, kind, value) \
    do { \
        CHECK(srx_event_next(port) == 1); \
        CHECK(srx_event_kind(port) == (kind)); \
        CHECK(srx_event_value(port) == (value)); \
    } while (0)

#define NO_EVENTS(port) CHECK(srx_event_count(port) == 0)

static void drop_events(int port)
{
    while (srx_event_next(port)) {
    }
}

/* The next whole line is this text. */
#define LINE(port, want) \
    do { \
        CHECK(srx_read_line(port, 0) == 1); \
        CHECK(text_is(srx_text(), want)); \
    } while (0)

/* What has arrived is exactly these bytes. */
static int arrived_is(int port, const char *want)
{
    int n = (int)strlen(want);
    if (srx_read(port, 0) != n) return 0;
    if (srx_bytes_length() != n) return 0;
    return n == 0 || memcmp(srx_bytes(), want, (size_t)n) == 0;
}

/* ------------------------------------------------------------------------- */

static void test_library(void)
{
    const char *version;
    CHECK(srx_abi_version() == 1);
    version = srx_library_version();
    CHECK(strncmp(version, "serialxt ABI 1; ", 16) == 0);
    CHECK(srx_text_length(version) == (int)strlen(version));
    CHECK(srx_text_length(NULL) == 0);
#if defined(_WIN32)
    CHECK(strstr(version, "Windows") != NULL);
#elif defined(__APPLE__)
    CHECK(strstr(version, "macOS") != NULL);
#elif defined(__linux__)
    CHECK(strstr(version, "Linux") != NULL);
#endif
    CHECK(srx_open_count() == 0);
    CHECK(text_is(srx_open_text(), ""));
    CHECK(text_is(srx_sim_ports_text(), "sim:loopback\nsim:board\nsim:link-a\nsim:link-b"));
    CHECK(srx_text_size() == (int)strlen("sim:loopback\nsim:board\nsim:link-a\nsim:link-b"));
    CHECK(srx_bytes_length() == 0);
    CHECK(srx_bytes() != NULL);
    CHECK(srx_text() != NULL);
}

/* How many bytes the character that begins at s is, by the table of
 * well-formed UTF-8 in the Unicode Standard (table 3-7), or 0 if none does:
 * looked up here, where the library works it out. */
static size_t by_the_table(const unsigned char *s, size_t n)
{
    static const unsigned char row[9][5] = {/* the first byte, from and to; the second; how many in all */
                                            {0x00, 0x7F, 0x00, 0x00, 1}, {0xC2, 0xDF, 0x80, 0xBF, 2},
                                            {0xE0, 0xE0, 0xA0, 0xBF, 3}, {0xE1, 0xEC, 0x80, 0xBF, 3},
                                            {0xED, 0xED, 0x80, 0x9F, 3}, {0xEE, 0xEF, 0x80, 0xBF, 3},
                                            {0xF0, 0xF0, 0x90, 0xBF, 4}, {0xF1, 0xF3, 0x80, 0xBF, 4},
                                            {0xF4, 0xF4, 0x80, 0x8F, 4}};
    size_t r, k, count;
    for (r = 0; r < 9; r++) {
        if (s[0] < row[r][0] || s[0] > row[r][1]) continue;
        count = row[r][4];
        if (count > n) return 0;
        if (count > 1 && (s[1] < row[r][2] || s[1] > row[r][3])) return 0;
        for (k = 2; k < count; k++) {
            if (s[k] < 0x80 || s[k] > 0xBF) return 0;
        }
        return count;
    }
    return 0;
}

/* Bytes as text: a character of one to four bytes stays what it is, and
 * every byte that is no part of one becomes the character of its number,
 * tried at each edge of what UTF-8 allows. It runs before anything has made
 * the text buffer larger than the 256 bytes it begins with. */
static void test_text(void)
{
    static const unsigned char first[] = {0x00, 0x41, 0x7F, 0x80, 0xBF, 0xC0, 0xC1, 0xC2, 0xDF, 0xE0, 0xE1,
                                          0xEC, 0xED, 0xEE, 0xEF, 0xF0, 0xF1, 0xF3, 0xF4, 0xF5, 0xFF};
    static const unsigned char second[] = {0x7F, 0x80, 0x8F, 0x90, 0x9F, 0xA0, 0xBF, 0xC0};
    static const unsigned char later[] = {0x7F, 0x80, 0xBF, 0xC0};
    static const char *const whole[] = {"\xC2\x80",     "\xDF\xBF",     "\xE0\xA0\x80",     "\xED\x9F\xBF",
                                        "\xEE\x80\x80", "\xEF\xBF\xBF", "\xF0\x90\x80\x80", "\xF4\x8F\xBF\xBF"};
    static const char *const no_beginning[] = {"\x80",     "\xBF",         "\xC0",             "\xC1",     "\xF5",
                                               "\xFF",     "\xE1" "A",     "\xF1\x80" "A",     "\xF1\x80\x80" "A"};
    static unsigned char in[21 * 8 * 4 * 4 * 5];
    static unsigned char want[2 * 21 * 8 * 4 * 4 * 5];
    size_t a, b, c, d, i, k, n = 0, size = 0;
    int port = srx_open("sim:loopback:text", 20000000);
    CHECK(port > 0);
    step(port, 0);

    /* 256 bytes of text, and with the zero at its end one more than fits */
    memset(in, 0xFF, 128);
    CHECK(srx_write(port, in, 128) == 1);
    step(port, 1);
    CHECK(srx_read_text(port) == 128);
    CHECK(srx_text_size() == 256);
    CHECK(strlen(srx_text()) == 256);
    CHECK(memcmp(srx_text(), "\xC3\xBF\xC3\xBF", 4) == 0 && memcmp(srx_text() + 252, "\xC3\xBF\xC3\xBF", 4) == 0);

    /* every first byte at an edge, before every second and later one */
    for (a = 0; a < sizeof first; a++) {
        for (b = 0; b < sizeof second; b++) {
            for (c = 0; c < sizeof later; c++) {
                for (d = 0; d < sizeof later; d++) {
                    in[n++] = first[a];
                    in[n++] = second[b];
                    in[n++] = later[c];
                    in[n++] = later[d];
                    in[n++] = 'A';
                }
            }
        }
    }
    CHECK(n == sizeof in);
    for (i = 0; i < n; i += k) {
        k = by_the_table(in + i, n - i);
        if (k > 0) {
            memcpy(want + size, in + i, k);
            size += k;
        } else { /* U+0080 to U+00BF are C2 and the byte, U+00C0 to U+00FF are C3 and the byte less 40 */
            want[size++] = in[i] < 0xC0 ? 0xC2 : 0xC3;
            want[size++] = (unsigned char)(in[i] < 0xC0 ? in[i] : in[i] - 0x40);
            k = 1;
        }
    }
    CHECK(srx_write(port, in, (int)n) == 1);
    step(port, 10);
    CHECK(srx_read_text(port) == (int)n);
    CHECK(srx_text_size() == (int)size);
    CHECK(memcmp(srx_text(), want, size) == 0);

    /* a character cut short waits for the rest of it, however much of it
     * there is, and what came before it does not wait */
    for (i = 0; i < sizeof whole / sizeof whole[0]; i++) {
        size_t all = strlen(whole[i]);
        for (k = 1; k < all; k++) {
            CHECK(put(port, "x") == 1 && srx_write(port, (const unsigned char *)whole[i], (int)k) == 1);
            step(port, 1);
            CHECK(srx_read_text(port) == 1 && text_is(srx_text(), "x"));
            CHECK(srx_available(port) == (int)k);
            CHECK(put(port, whole[i] + k) == 1);
            step(port, 1);
            CHECK(srx_read_text(port) == (int)all && text_is(srx_text(), whole[i]));
        }
    }
    /* what is not the beginning of one waits for nothing */
    for (i = 0; i < sizeof no_beginning / sizeof no_beginning[0]; i++) {
        CHECK(put(port, no_beginning[i]) == 1);
        step(port, 1);
        CHECK(srx_read_text(port) == (int)strlen(no_beginning[i]));
    }
    srx_close(port);
}

/* The whole lines in n bytes, and where the first one ends, found by looking
 * at one place after another. */
static int lines_in(const unsigned char *d, int n, const char *ending, int *first)
{
    int i = 0, m = (int)strlen(ending), lines = 0;
    *first = -1;
    while (i + m <= n) {
        if (memcmp(d + i, ending, (size_t)m) == 0) {
            if (lines++ == 0) *first = i;
            i += m;
        } else {
            i++;
        }
    }
    return lines;
}

/* The same reads from the port and from a plain array of what was written,
 * six thousand of them in no order: pieces of nothing to three thousand
 * bytes, part of them still on the way, of four letters that make the line
 * endings overlap, begin inside a line and come in two halves. */
static void test_reading(void)
{
    static const char letters[] = "aab\r\n";
    static const char *const endings[] = {"\n", "\r\n", "\r", "aa", "aba", "\r\r\n", "a\na\nb"};
    static unsigned char sent[600000];
    const char *ending = "\n";
    unsigned state = 20261226u;
    int port, turn, wrote = 0, taken = 0, wrong = 0, lines_read = 0;
    #define RANDOM(n) ((int)((state = state * 1103515245u + 12345u) >> 16) % (n))
    #define SAME(condition) do { if (!(condition) && !wrong) wrong = __LINE__; } while (0)

    port = srx_open("sim:loopback:reading", 20000000); /* half a microsecond a byte */
    CHECK(port > 0);
    step(port, 0);
    for (turn = 0; turn < 6000 && !wrong; turn++) {
        const unsigned char *d = sent + taken;
        int have = wrote - srx_write_pending(port) - taken;
        int first, i, count, lines = lines_in(d, have, ending, &first);
        SAME(srx_available(port) == have);
        switch (RANDOM(10)) {
        case 0:
        case 1:
        case 2:
            count = RANDOM(6) == 0 ? RANDOM(3000) : RANDOM(9);
            if (wrote + count > (int)sizeof sent) count = 0;
            for (i = 0; i < count; i++) sent[wrote + i] = (unsigned char)letters[RANDOM(5)];
            SAME(srx_write(port, sent + wrote, count) == 1);
            wrote += count;
            break;
        case 3:
        case 4:
            SAME(srx_sim_step(port, RANDOM(1500) / 2000.0) == 1);
            break;
        case 5:
            SAME(srx_line_count(port) == lines);
            break;
        case 6:
        case 7:
            i = RANDOM(2); /* as bytes, or as text */
            SAME(srx_read_line(port, i) == (lines > 0));
            count = first;
            if (count > 0 && strcmp(ending, "\n") == 0 && d[count - 1] == '\r') count--;
            if (lines == 0) count = 0;
            SAME((i ? srx_bytes_length() : srx_text_size()) == count);
            SAME(count == 0 || memcmp(i ? (const void *)srx_bytes() : (const void *)srx_text(), d, (size_t)count) == 0);
            if (lines > 0) taken += first + (int)strlen(ending);
            lines_read += lines > 0;
            break;
        case 8:
            i = RANDOM(3); /* some of it, or all of it, or all of it as text */
            count = i == 0 ? 1 + RANDOM(400) : 0;
            SAME((i == 2 ? srx_read_text(port) : srx_read(port, count)) == (count > 0 && count < have ? count : have));
            count = count > 0 && count < have ? count : have;
            SAME(count == 0 || memcmp(i == 2 ? (const void *)srx_text() : (const void *)srx_bytes(), d, (size_t)count) == 0);
            taken += count;
            break;
        default:
            if (RANDOM(8) == 0) {
                SAME(srx_discard(port, 1) == 1);
                taken += have;
            } else {
                ending = endings[RANDOM((int)(sizeof endings / sizeof endings[0]))];
                SAME(srx_set_line_ending(port, (const unsigned char *)ending, (int)strlen(ending)) == 1);
            }
            break;
        }
    }
    if (wrong) printf("NOTE reading: turn %d is wrong at line %d (%d bytes written, %d taken)\n", turn, wrong, wrote, taken);
    CHECK(!wrong);
    CHECK(lines_read > 500 && wrote > 100000); /* it did do something */
    #undef RANDOM
    #undef SAME
    srx_close(port);
}

static void test_names(void)
{
    char longname[400];
    int port, again, i;

    REFUSED(srx_open(NULL, 9600), 0);
    REFUSED(srx_open("", 9600), 0);
    REFUSED(srx_open("   ", 9600), 0);
    REFUSED(srx_open("\t \r\n", 9600), 0);
    CHECK(error_has("no port was named"));
    memset(longname, 'x', sizeof longname - 1);
    longname[sizeof longname - 1] = 0;
    REFUSED(srx_open(longname, 9600), 0);
    CHECK(error_has("too long"));
    REFUSED(srx_open("sim:nothing", 9600), 0);
    CHECK(error_has("there is no simulated port named sim:nothing"));
    REFUSED(srx_open("sim:board:not a word", 9600), 0);
    REFUSED(srx_open("sim:board:", 9600), 0);
    REFUSED(srx_open("sim:loopbackx", 9600), 0);
    REFUSED(srx_open("sim:loopback", 49), 0);
    CHECK(error_has("50 to 20000000"));
    REFUSED(srx_open("sim:loopback", 20000001), 0);
    REFUSED(srx_open("sim:loopback", 0), 0);
    REFUSED(srx_open("sim:loopback", -9600), 0);
    CHECK(srx_open_count() == 0);
    /* the slowest and the fastest there are, both from the start and later */
    port = srx_open("sim:loopback", 50);
    CHECK(port > 0);
    CHECK(srx_set_baud(port, 20000000) == 1);
    CHECK(srx_set_baud(port, 50) == 1);
    srx_close(port);
    port = srx_open("sim:loopback", 20000000);
    CHECK(srx_setting(port, 0) == 20000000);
    srx_close(port);

    /* the word after the colon: letters, digits and - _ . and no other sign,
     * tried with the neighbours of each in ASCII; 47 of them at most */
    CHECK(srx_port_known("sim:board:abcxyzABCXYZ0189-_.") == 1);
    for (i = 33; i < 127; i++) {
        int may = (i >= '0' && i <= '9') || (i >= 'A' && i <= 'Z') || (i >= 'a' && i <= 'z') || i == '-' || i == '_' || i == '.';
        snprintf(longname, sizeof longname, "sim:loopback:x%cx", i);
        CHECK(srx_port_known(longname) == may);
    }
    CHECK(srx_port_known("sim:link-a:12345678901234567890123456789012345678901234567") == 1);
    REFUSED(srx_port_known("sim:link-a:123456789012345678901234567890123456789012345678"), 0);
    /* and 255 letters in all, the blanks around them not counted */
    memset(longname, ' ', sizeof longname - 1);
    longname[sizeof longname - 1] = 0;
    memset(longname + 3, 'x', 255);
    memcpy(longname + 3, "sim:", 4); /* a real port's name is each system's own matter */
    CHECK(srx_port_known(longname) == 0 && error_has("there is no simulated port named sim:xxx"));
    longname[3 + 255] = 'x';
    REFUSED(srx_port_known(longname), 0);
    CHECK(error_has("too long"));

    /* what is known of a simulated port, open or not */
    CHECK(srx_port_known("sim:loopback") == 1);
    CHECK(srx_port_known("  SIM:Board:lab-1  ") == 1);
    REFUSED(srx_port_known("sim:nothing"), 0);
    REFUSED(srx_port_known(NULL), 0);
    CHECK(text_is(srx_port_info("SIM:LoopBack", 0), "sim:loopback"));
    CHECK(strstr(srx_port_info("sim:loopback", 1), "loopback") != NULL);
    CHECK(text_is(srx_port_info("sim:loopback", 2), "serialxt"));
    CHECK(text_is(srx_port_info("sim:loopback", 3), "Loopback plug"));
    CHECK(text_is(srx_port_info("sim:board", 3), "Simulated board"));
    CHECK(strstr(srx_port_info("sim:board", 1), "9600") != NULL);
    CHECK(text_is(srx_port_info("sim:link-a", 1), "Simulated cable, end A"));
    CHECK(text_is(srx_port_info("sim:link-b:x", 1), "Simulated cable, end B"));
    CHECK(text_is(srx_port_info("sim:link-b:x", 0), "sim:link-b:x"));
    CHECK(text_is(srx_port_info("sim:loopback", 4), ""));
    CHECK(text_is(srx_port_info("sim:loopback", 5), ""));
    CHECK(text_is(srx_port_info("sim:loopback", 6), ""));
    CHECK(text_is(srx_port_info("sim:loopback", 7), "simulated"));
    CHECK(text_is(srx_port_info("sim:loopback", 8), ""));
    CHECK(text_is(srx_port_info("sim:loopback", 99), ""));
    CHECK(text_is(srx_port_info("sim:nothing", 0), ""));
    CHECK(srx_text_length(srx_last_error()) > 0);
    CHECK(text_is(srx_port_info(NULL, 0), ""));

    /* a name is one port: its case and the blanks around it do not matter */
    port = srx_open(" \t Sim:LoopBack:Names \t\r\n", 9600);
    CHECK(port > 0);
    CHECK(text_is(srx_name(port), "sim:loopback:names"));
    again = srx_open("sim:loopback:names", 9600);
    CHECK(again == 0);
    CHECK(error_has("already open here"));
    CHECK(srx_open_count() == 1);
    srx_close(port);
    CHECK(srx_open_count() == 0);
    again = srx_open("sim:loopback:names", 9600);
    CHECK(again > 0);
    CHECK(again != port);
    srx_close(again);
}

/* A loopback plug: every byte written comes back, one frame later. */
static void test_loopback(void)
{
    static const unsigned char e_acute[2] = {0xC3, 0xA9};
    static const unsigned char lead_only[1] = {0xC3};
    static const unsigned char not_utf8[2] = {0xFF, 0x41};
    static const unsigned char crlf[2] = {'\r', '\n'};
    static const unsigned char nul[1] = {0};
    static const unsigned char with_nul[4] = {'a', 0, 'b', '\n'};
    static const unsigned char high[2] = {0xC1, 0xFF};
    unsigned char seventeen[17];
    unsigned char block[300];
    double was_at;
    int port, i;

    port = srx_open("sim:loopback", 9600);
    CHECK(port > 0);
    step(port, 0); /* its clock is at 0 and now moves only when told */
    CHECK(srx_is_valid(port) == 1);
    CHECK(srx_open_count() == 1);
    CHECK(text_is(srx_name(port), "sim:loopback"));
    CHECK(srx_setting(port, 0) == 9600);
    CHECK(srx_setting(port, 1) == 8);
    CHECK(srx_setting(port, 2) == SXP_NONE);
    CHECK(srx_setting(port, 3) == 1);
    CHECK(srx_setting(port, 4) == SXF_NONE);
    CHECK(srx_setting(port, 5) == 1);
    CHECK(srx_setting(port, 6) == 1024 * 1024);
    CHECK(srx_setting(port, 7) == 1024 * 1024);
    REFUSED(srx_setting(port, 8), -1);
    REFUSED(srx_setting(port, -1), -1);

    /* a loopback plug joins RTS to CTS, and DTR to DSR and DCD; the lines
     * that are on when the port opens are told as events */
    CHECK(srx_signals(port) == (LINE_CTS | LINE_DSR | LINE_DCD | LINE_DTR | LINE_RTS));
    CHECK(srx_event_count(port) == 3);
    EVENT(port, EVT_CTS, 1);
    EVENT(port, EVT_DSR, 1);
    EVENT(port, EVT_DCD, 1);
    CHECK(srx_event_time(port) > 1.0e9); /* told before the clock was stepped: the time of day */
    CHECK(srx_event_next(port) == 0);
    CHECK(srx_event_kind(port) == 0);
    CHECK(srx_event_value(port) == 0);
    CHECK(srx_event_time(port) == 0.0);

    /* 9600 baud, 8N1: ten bits a byte, 1041.67 microseconds */
    CHECK(put(port, "Hi") == 1);
    CHECK(srx_write_pending(port) == 2);
    CHECK(srx_available(port) == 0);
    step(port, 1.0);
    CHECK(srx_available(port) == 0);
    CHECK(srx_write_pending(port) == 2);
    step(port, 0.1);
    CHECK(srx_available(port) == 1);
    CHECK(srx_write_pending(port) == 1);
    NO_EVENTS(port);
    step(port, 1.0);
    CHECK(srx_available(port) == 2);
    CHECK(srx_write_pending(port) == 0);
    EVENT(port, EVT_SENT, 0);
    CHECK(close_to(srx_event_time(port), 20.0 / 9600.0)); /* when the second byte ended, on the port's clock */
    NO_EVENTS(port);
    CHECK(arrived_is(port, "Hi"));
    CHECK(srx_available(port) == 0);
    CHECK(srx_read(port, 0) == 0);
    CHECK(srx_bytes_length() == 0);
    CHECK(srx_status(port, 0) == 1.0);
    CHECK(srx_status(port, 1) == 2.0);
    CHECK(srx_status(port, 2) == 2.0);
    CHECK(srx_status(port, 7) == 0.0);
    REFUSED(srx_status(port, 8), -1.0);

    /* writing nothing is not an error, and nothing is no news */
    CHECK(srx_write(port, (const unsigned char *)"", 0) == 1);
    CHECK(srx_write(port, NULL, 0) == 1);
    REFUSED(srx_write(port, NULL, 3), 0);
    REFUSED(srx_write(port, (const unsigned char *)"x", -1), 0);
    step(port, 5);
    NO_EVENTS(port);

    /* read by number */
    CHECK(put(port, "abcdef") == 1);
    step(port, 10);
    CHECK(srx_available(port) == 6);
    CHECK(srx_read(port, 4) == 4);
    CHECK(srx_bytes_length() == 4);
    CHECK(memcmp(srx_bytes(), "abcd", 4) == 0);
    CHECK(srx_available(port) == 2);
    CHECK(srx_read(port, 100) == 2);
    CHECK(memcmp(srx_bytes(), "ef", 2) == 0);
    drop_events(port);

    /* text: a character whose last byte has not come yet waits for it */
    CHECK(srx_write(port, e_acute, 2) == 1);
    step(port, 1.1);
    CHECK(srx_available(port) == 1);
    CHECK(srx_read_text(port) == 0);
    CHECK(text_is(srx_text(), ""));
    CHECK(srx_text_size() == 0);
    CHECK(srx_available(port) == 1);
    step(port, 1.1);
    CHECK(srx_read_text(port) == 2);
    CHECK(text_is(srx_text(), "\xC3\xA9"));
    CHECK(srx_text_size() == 2);
    /* ...for a quarter of a second after it came, however often it is asked
     * for; then nothing is coming, and it is taken as it is */
    CHECK(srx_write(port, lead_only, 1) == 1);
    step(port, 2);
    CHECK(srx_read_text(port) == 0);
    CHECK(srx_read_text(port) == 0);
    step(port, 249); /* it came at 1.04: 249.96 ago */
    CHECK(srx_read_text(port) == 0);
    CHECK(srx_available(port) == 1);
    step(port, 0.1); /* 250.06 */
    CHECK(srx_read_text(port) == 1);
    CHECK(text_is(srx_text(), "\xC3\x83")); /* byte C3 as the character of that number */
    /* ...and what is whole before it does not wait with it */
    CHECK(put(port, "ab\xC3") == 1);
    step(port, 4);
    CHECK(srx_read_text(port) == 2);
    CHECK(text_is(srx_text(), "ab"));
    CHECK(srx_available(port) == 1);
    CHECK(put(port, "\xA9z") == 1);
    step(port, 3);
    CHECK(srx_read_text(port) == 3);
    CHECK(text_is(srx_text(), "\xC3\xA9z"));
    /* bytes that are not UTF-8 are not dropped and not refused */
    CHECK(srx_write(port, not_utf8, 2) == 1);
    step(port, 3);
    CHECK(srx_read_text(port) == 2);
    CHECK(text_is(srx_text(), "\xC3\xBF" "A"));
    CHECK(srx_text_size() == 3);
    CHECK(srx_read_text(port) == 0);
    CHECK(text_is(srx_text(), ""));
    drop_events(port);

    /* lines: a line feed ends one, and a carriage return before it goes too */
    CHECK(srx_line_count(port) == 0);
    CHECK(srx_read_line(port, 0) == 0);
    CHECK(put(port, "one\r\ntwo\nthr") == 1);
    step(port, 20);
    CHECK(srx_line_count(port) == 2);
    LINE(port, "one");
    CHECK(srx_text_size() == 3);
    CHECK(srx_line_count(port) == 1);
    LINE(port, "two");
    CHECK(srx_line_count(port) == 0);
    CHECK(srx_read_line(port, 0) == 0);
    CHECK(text_is(srx_text(), ""));
    CHECK(srx_available(port) == 3);
    CHECK(put(port, "ee\n\n") == 1);
    step(port, 5);
    CHECK(srx_line_count(port) == 2);
    LINE(port, "three");
    LINE(port, ""); /* an empty line is a line */
    CHECK(srx_available(port) == 0);

    /* an ending of the script's own, arriving in two pieces */
    CHECK(srx_set_line_ending(port, crlf, 2) == 1);
    CHECK(put(port, "a\nb\r\nc\r") == 1);
    step(port, 10);
    CHECK(srx_line_count(port) == 1);
    LINE(port, "a\nb");
    CHECK(srx_line_count(port) == 0);
    CHECK(put(port, "\n") == 1);
    step(port, 2);
    CHECK(srx_line_count(port) == 1);
    LINE(port, "c");
    REFUSED(srx_set_line_ending(port, crlf, 0), 0);
    memset(seventeen, '-', sizeof seventeen);
    REFUSED(srx_set_line_ending(port, seventeen, 17), 0);
    REFUSED(srx_set_line_ending(port, NULL, 1), 0);
    CHECK(srx_set_line_ending(port, seventeen, 16) == 1);

    /* counting them does not change how many there are, whatever follows the last */
    CHECK(srx_set_line_ending(port, (const unsigned char *)"\n", 1) == 1);
    CHECK(put(port, "p\nq") == 1);
    step(port, 10);
    CHECK(srx_line_count(port) == 1);
    CHECK(srx_line_count(port) == 1);
    CHECK(put(port, "r\n\n") == 1);
    step(port, 10);
    CHECK(srx_line_count(port) == 3);
    CHECK(srx_line_count(port) == 3);
    LINE(port, "p");
    LINE(port, "qr");
    LINE(port, "");
    drop_events(port);

    /* a line as bytes, ended by a NUL */
    CHECK(srx_set_line_ending(port, nul, 1) == 1);
    CHECK(srx_write(port, (const unsigned char *)"x\0yz\0", 5) == 1);
    step(port, 10);
    CHECK(srx_line_count(port) == 2);
    CHECK(srx_read_line(port, 1) == 1);
    CHECK(srx_bytes_length() == 1 && srx_bytes()[0] == 'x');
    CHECK(srx_read_line(port, 1) == 1);
    CHECK(srx_bytes_length() == 2 && memcmp(srx_bytes(), "yz", 2) == 0);
    CHECK(srx_read_line(port, 1) == 0);
    CHECK(srx_bytes_length() == 0);

    /* a line of text may hold a NUL: its size says how long it is */
    CHECK(srx_set_line_ending(port, (const unsigned char *)"\n", 1) == 1);
    CHECK(srx_write(port, with_nul, 4) == 1);
    step(port, 10);
    CHECK(srx_read_line(port, 0) == 1);
    CHECK(srx_text_size() == 3);
    CHECK(memcmp(srx_text(), "a\0b", 3) == 0);

    /* changing the ending counts the lines again from what is waiting */
    CHECK(put(port, "k;l;m\n") == 1);
    step(port, 10);
    CHECK(srx_line_count(port) == 1);
    CHECK(srx_set_line_ending(port, (const unsigned char *)";", 1) == 1);
    CHECK(srx_line_count(port) == 2);
    LINE(port, "k");
    CHECK(srx_read(port, 1) == 1); /* bytes taken by number: the count starts again */
    CHECK(srx_line_count(port) == 1);
    LINE(port, "");
    CHECK(arrived_is(port, "m\n"));
    CHECK(srx_set_line_ending(port, (const unsigned char *)"\n", 1) == 1);
    drop_events(port);

    /* throwing away: output before it left, input after it came */
    CHECK(put(port, "zzz") == 1);
    CHECK(srx_discard(port, 2) == 1);
    CHECK(srx_write_pending(port) == 0);
    step(port, 10);
    CHECK(srx_available(port) == 0);
    NO_EVENTS(port); /* nothing was sent, so nothing says "sent" */
    CHECK(put(port, "a") == 1);
    step(port, 0.5);
    CHECK(srx_discard(port, 2) == 1); /* half of it is on the wire */
    CHECK(put(port, "b") == 1);       /* and this one is not sooner there for it */
    step(port, 1.0);
    CHECK(srx_available(port) == 0);
    step(port, 0.1);
    CHECK(arrived_is(port, "b"));
    EVENT(port, EVT_SENT, 0);
    NO_EVENTS(port);
    CHECK(put(port, "abc") == 1);
    step(port, 10);
    CHECK(srx_available(port) == 3);
    CHECK(srx_discard(port, 1) == 1);
    CHECK(srx_available(port) == 0);
    CHECK(put(port, "abc\n") == 1);
    step(port, 2.5);
    CHECK(srx_discard(port, 3) == 1);
    step(port, 10);
    CHECK(srx_available(port) == 0);
    CHECK(srx_line_count(port) == 0);
    REFUSED(srx_discard(port, 0), 0);
    REFUSED(srx_discard(port, 4), 0);
    drop_events(port);

    /* another speed: 19200 baud is 520.83 microseconds a byte */
    CHECK(srx_set_baud(port, 19200) == 1);
    CHECK(srx_setting(port, 0) == 19200);
    CHECK(put(port, "12") == 1);
    step(port, 0.6);
    CHECK(srx_available(port) == 1);
    step(port, 0.5);
    CHECK(srx_available(port) == 2);
    CHECK(arrived_is(port, "12"));
    REFUSED(srx_set_baud(port, 49), 0);
    REFUSED(srx_set_baud(port, 20000001), 0);
    CHECK(srx_setting(port, 0) == 19200);
    CHECK(srx_set_baud(port, 250000) == 1); /* any speed, not a table of them */
    CHECK(srx_set_baud(port, 9600) == 1);
    drop_events(port);

    /* another shape: 7 data bits, even parity, 2 stop bits is eleven bits,
     * and the eighth bit of a byte does not cross */
    REFUSED(srx_set_format(port, 4, SXP_NONE, 1), 0);
    REFUSED(srx_set_format(port, 9, SXP_NONE, 1), 0);
    REFUSED(srx_set_format(port, 8, -1, 1), 0);
    REFUSED(srx_set_format(port, 8, 5, 1), 0);
    REFUSED(srx_set_format(port, 8, SXP_NONE, 0), 0);
    REFUSED(srx_set_format(port, 8, SXP_NONE, 3), 0);
    CHECK(srx_setting(port, 1) == 8);
    CHECK(srx_set_format(port, 7, SXP_EVEN, 2) == 1);
    CHECK(srx_setting(port, 1) == 7);
    CHECK(srx_setting(port, 2) == SXP_EVEN);
    CHECK(srx_setting(port, 3) == 2);
    CHECK(srx_write(port, high, 1) == 1);
    step(port, 1.1);
    CHECK(srx_available(port) == 0); /* 11 bits at 9600 is 1145.83 microseconds */
    step(port, 0.1);
    CHECK(srx_available(port) == 1);
    CHECK(arrived_is(port, "A")); /* 0xC1 without its top bit */
    CHECK(srx_set_format(port, 5, SXP_MARK, 1) == 1);
    CHECK(srx_write(port, high + 1, 1) == 1);
    step(port, 1);
    CHECK(srx_read(port, 0) == 1 && srx_bytes()[0] == 0x1F); /* 0xFF, five bits of it, in 833 microseconds */
    CHECK(srx_set_format(port, 6, SXP_SPACE, 2) == 1);
    CHECK(srx_write(port, high + 1, 1) == 1);
    step(port, 1.1);
    CHECK(srx_read(port, 0) == 1 && srx_bytes()[0] == 0x3F); /* and six */
    CHECK(srx_set_format(port, 8, SXP_ODD, 1) == 1);
    CHECK(srx_set_format(port, 8, SXP_NONE, 1) == 1);
    drop_events(port);

    /* the buffers: how much the port keeps */
    for (i = 0; i < (int)sizeof block; i++) block[i] = (unsigned char)('0' + i % 10);
    REFUSED(srx_set_buffers(port, 63, 1024), 0);
    REFUSED(srx_set_buffers(port, 1024, 63), 0);
    REFUSED(srx_set_buffers(port, 64 * 1024 * 1024 + 1, 1024), 0);
    REFUSED(srx_set_buffers(port, 1024, 64 * 1024 * 1024 + 1), 0);
    CHECK(srx_set_buffers(port, 64 * 1024 * 1024, 64 * 1024 * 1024) == 1);
    CHECK(srx_setting(port, 6) == 64 * 1024 * 1024 && srx_setting(port, 7) == 64 * 1024 * 1024);
    CHECK(srx_write(port, block, 100) == 1);
    step(port, 200);
    REFUSED(srx_set_buffers(port, 99, 1024), 0); /* a hundred wait to be read */
    CHECK(error_has("waiting to be read"));
    CHECK(srx_set_buffers(port, 100, 1024) == 1);
    CHECK(srx_read(port, 0) == 100);
    drop_events(port);
    CHECK(srx_set_buffers(port, 64, 100) == 1);
    CHECK(srx_setting(port, 6) == 64);
    CHECK(srx_setting(port, 7) == 100);
    REFUSED(srx_write(port, block, 101), 0);
    CHECK(error_has("send it in pieces"));
    CHECK(srx_write(port, block, 100) == 1);
    REFUSED(srx_write(port, block, 1), 0); /* whole or not at all */
    CHECK(error_has("write queue is full"));
    CHECK(srx_write_pending(port) == 100);
    REFUSED(srx_set_buffers(port, 64, 99), 0);
    CHECK(error_has("waiting to be sent"));
    CHECK(srx_set_buffers(port, 64, 100) == 1);

    /* no flow control: 64 bytes fit, the other 36 are lost and counted */
    step(port, 200);
    CHECK(srx_available(port) == 64);
    CHECK(srx_write_pending(port) == 0);
    CHECK(srx_status(port, 7) == 1.0);
    CHECK(srx_status(port, 5) == 36.0);
    EVENT(port, EVT_FULL, 0); /* told when the 65th byte found no room */
    was_at = srx_event_time(port);
    EVENT(port, EVT_SENT, 0); /* and the 100th left 35 bytes later */
    CHECK(close_to(srx_event_time(port) - was_at, 350.0 / 9600.0));
    EVENT(port, EVT_OVERRUN, 36);
    NO_EVENTS(port);
    CHECK(srx_read(port, 0) == 64);
    CHECK(memcmp(srx_bytes(), block, 64) == 0);
    CHECK(srx_status(port, 7) == 0.0);

    /* hardware flow control: the plug's RTS is its own CTS, so a full
     * buffer holds its own sender off and nothing is lost */
    CHECK(srx_set_flow(port, SXF_HARDWARE) == 1);
    CHECK(srx_setting(port, 4) == SXF_HARDWARE);
    REFUSED(srx_set_signal(port, 2, 0), 0);
    CHECK(error_has("hardware flow control"));
    drop_events(port);
    CHECK(srx_write(port, block, 100) == 1);
    step(port, 200);
    CHECK(srx_available(port) == 64);
    CHECK(srx_write_pending(port) == 36);
    CHECK((srx_signals(port) & (LINE_CTS | LINE_RTS)) == 0);
    EVENT(port, EVT_FULL, 0);
    EVENT(port, EVT_CTS, 0);
    NO_EVENTS(port);
    CHECK(srx_status(port, 5) == 36.0); /* no more were lost */
    CHECK(srx_read(port, 0) == 64);
    CHECK(memcmp(srx_bytes(), block, 64) == 0);
    EVENT(port, EVT_CTS, 1);
    CHECK((srx_signals(port) & (LINE_CTS | LINE_RTS)) == (LINE_CTS | LINE_RTS));
    step(port, 200);
    CHECK(srx_available(port) == 36);
    CHECK(srx_write_pending(port) == 0);
    EVENT(port, EVT_SENT, 0);
    NO_EVENTS(port);
    CHECK(srx_read(port, 0) == 36);
    CHECK(memcmp(srx_bytes(), block + 64, 36) == 0);
    REFUSED(srx_set_flow(port, 3), 0);
    REFUSED(srx_set_flow(port, -1), 0);
    /* a buffer filled to the last byte is no news until something waits for it */
    CHECK(srx_write(port, block, 64) == 1);
    step(port, 200);
    EVENT(port, EVT_SENT, 0);
    EVENT(port, EVT_CTS, 0);
    NO_EVENTS(port);
    CHECK(srx_write(port, block, 1) == 1);
    EVENT(port, EVT_FULL, 0);
    CHECK(srx_read(port, 0) == 64);
    step(port, 200);
    CHECK(srx_read(port, 0) == 1);
    drop_events(port);
    /* whatever makes room lets the sender go on: input thrown away, */
    CHECK(srx_write(port, block, 100) == 1);
    step(port, 200);
    CHECK(srx_available(port) == 64 && srx_write_pending(port) == 36);
    CHECK(srx_discard(port, 1) == 1);
    step(port, 200);
    CHECK(srx_read(port, 0) == 36 && memcmp(srx_bytes(), block + 64, 36) == 0);
    /* read as text, or as a line, */
    CHECK(srx_write(port, block, 100) == 1);
    step(port, 200);
    CHECK(srx_available(port) == 64 && srx_write_pending(port) == 36);
    drop_events(port);
    CHECK(srx_read_text(port) == 64);
    EVENT(port, EVT_CTS, 1);
    step(port, 200);
    CHECK(srx_read_text(port) == 36 && memcmp(srx_text(), block + 64, 36) == 0);
    CHECK(srx_set_line_ending(port, block + 9, 1) == 1); /* the 9 that ends every ten */
    CHECK(srx_write(port, block, 100) == 1);
    step(port, 200);
    CHECK(srx_available(port) == 64 && srx_write_pending(port) == 36);
    drop_events(port);
    LINE(port, "012345678");
    EVENT(port, EVT_CTS, 1);
    step(port, 200);
    CHECK(srx_available(port) == 64 && srx_write_pending(port) == 26);
    CHECK(srx_set_line_ending(port, (const unsigned char *)"\n", 1) == 1);
    CHECK(srx_read(port, 0) == 64);
    step(port, 200);
    CHECK(srx_read(port, 0) == 26 && memcmp(srx_bytes(), block + 74, 26) == 0);
    /* a larger buffer, which is told of again when it is full too, */
    CHECK(srx_write(port, block, 100) == 1);
    step(port, 200);
    CHECK(srx_available(port) == 64 && srx_write_pending(port) == 36);
    drop_events(port);
    CHECK(srx_set_buffers(port, 80, 100) == 1);
    EVENT(port, EVT_CTS, 1);
    step(port, 200);
    CHECK(srx_available(port) == 80 && srx_write_pending(port) == 20);
    EVENT(port, EVT_FULL, 0);
    EVENT(port, EVT_CTS, 0);
    NO_EVENTS(port);
    /* and flow control turned off, when what does not fit is lost again */
    CHECK(srx_set_flow(port, SXF_NONE) == 1);
    step(port, 200);
    CHECK(srx_available(port) == 80 && srx_write_pending(port) == 0);
    CHECK(srx_status(port, 5) == 56.0);
    CHECK(srx_read(port, 0) == 80 && memcmp(srx_bytes(), block, 80) == 0);
    CHECK(srx_set_flow(port, SXF_SOFTWARE) == 1);
    CHECK(srx_set_flow(port, SXF_NONE) == 1);
    CHECK(srx_set_buffers(port, 1024 * 1024, 1024 * 1024) == 1);
    drop_events(port);

    /* the lines this end sets, and what the plug makes of them */
    CHECK(srx_set_signal(port, 1, 0) == 1); /* DTR off */
    EVENT(port, EVT_DSR, 0);
    EVENT(port, EVT_DCD, 0);
    CHECK(srx_signals(port) == (LINE_CTS | LINE_RTS));
    CHECK(srx_set_signal(port, 2, 0) == 1); /* RTS off */
    EVENT(port, EVT_CTS, 0);
    CHECK(srx_signals(port) == 0);
    CHECK(srx_set_signal(port, 2, 0) == 1); /* again: no news */
    NO_EVENTS(port);
    /* RTS is this end's to set unless hardware flow control runs it: a
     * change of flow control that leaves the hardware kind out of it leaves
     * RTS where it was */
    CHECK(srx_set_flow(port, SXF_SOFTWARE) == 1);
    CHECK(srx_signals(port) == 0);
    CHECK(srx_set_flow(port, SXF_NONE) == 1);
    CHECK(srx_signals(port) == 0);
    NO_EVENTS(port);
    CHECK(srx_set_flow(port, SXF_HARDWARE) == 1); /* now it is the driver's: on while there is room */
    EVENT(port, EVT_CTS, 1);
    CHECK(srx_signals(port) == (LINE_CTS | LINE_RTS));
    CHECK(srx_set_flow(port, SXF_NONE) == 1); /* and it is handed back on */
    CHECK(srx_signals(port) == (LINE_CTS | LINE_RTS));
    NO_EVENTS(port);
    CHECK(srx_set_signal(port, 2, 0) == 1);
    EVENT(port, EVT_CTS, 0);
    CHECK(srx_set_signal(port, 1, 1) == 1);
    CHECK(srx_set_signal(port, 2, 7) == 1); /* any number but 0 is on */
    CHECK(srx_signals(port) == (LINE_CTS | LINE_DSR | LINE_DCD | LINE_DTR | LINE_RTS));
    REFUSED(srx_set_signal(port, 0, 1), 0);
    REFUSED(srx_set_signal(port, 4, 1), 0);
    drop_events(port);

    /* a break: held, and timed (after each, the wire rests for the time of a
     * byte: test_breaks_in_turn) */
    CHECK(srx_set_signal(port, 3, 1) == 1);
    CHECK((srx_signals(port) & LINE_BREAK) != 0);
    EVENT(port, EVT_BREAK, 1); /* the plug hears its own */
    CHECK(srx_status(port, 6) == 1.0);
    CHECK(srx_set_signal(port, 3, 1) == 1); /* still the same break */
    NO_EVENTS(port);
    CHECK(srx_set_signal(port, 3, 0) == 1);
    CHECK((srx_signals(port) & LINE_BREAK) == 0);
    step(port, 2);
    REFUSED(srx_send_break(port, 0), 0);
    REFUSED(srx_send_break(port, 10001), 0);
    CHECK(srx_send_break(port, 250) == 1);
    CHECK((srx_signals(port) & LINE_BREAK) != 0);
    step(port, 249);
    CHECK((srx_signals(port) & LINE_BREAK) != 0);
    step(port, 1);
    CHECK((srx_signals(port) & LINE_BREAK) == 0);
    EVENT(port, EVT_BREAK, 1);
    CHECK(srx_status(port, 6) == 2.0);
    NO_EVENTS(port);
    step(port, 2);
    CHECK(srx_send_break(port, 1) == 1); /* the shortest and the longest */
    step(port, 1);
    CHECK((srx_signals(port) & LINE_BREAK) == 0);
    step(port, 2);
    CHECK(srx_send_break(port, 10000) == 1);
    step(port, 9999);
    CHECK((srx_signals(port) & LINE_BREAK) != 0);
    CHECK(srx_set_signal(port, 3, 0) == 1); /* cut short */
    CHECK((srx_signals(port) & LINE_BREAK) == 0);
    step(port, 2);
    CHECK(srx_send_break(port, 100) == 1);
    CHECK(srx_set_signal(port, 3, 1) == 1); /* made one that is held: it does not end by itself */
    step(port, 200);
    CHECK((srx_signals(port) & LINE_BREAK) != 0);
    CHECK(srx_send_break(port, 100) == 1); /* and given an end again: still the same break */
    step(port, 100);
    CHECK((srx_signals(port) & LINE_BREAK) == 0);
    CHECK(srx_status(port, 6) == 5.0);
    drop_events(port);

    /* what the outside world can do to a simulated port */
    CHECK(srx_sim_inject(port, 1, 0) == 1);
    CHECK(srx_sim_inject(port, 2, 0) == 1);
    CHECK(srx_sim_inject(port, 3, 0) == 1);
    CHECK(srx_sim_inject(port, 4, 0) == 1);
    EVENT(port, EVT_FRAMING, 1);
    EVENT(port, EVT_PARITY, 1);
    EVENT(port, EVT_OVERRUN, 1);
    EVENT(port, EVT_BREAK, 1);
    CHECK(srx_status(port, 3) == 1.0);
    CHECK(srx_status(port, 4) == 1.0);
    CHECK(srx_status(port, 5) == 57.0);
    CHECK(srx_status(port, 6) == 6.0);
    CHECK(srx_sim_inject(port, 5, 1) == 1);
    EVENT(port, EVT_RING, 1);
    CHECK((srx_signals(port) & LINE_RING) != 0);
    CHECK(srx_sim_inject(port, 5, 0) == 1);
    EVENT(port, EVT_RING, 0);
    REFUSED(srx_sim_inject(port, 0, 0), 0);
    REFUSED(srx_sim_inject(port, 7, 0), 0);
    REFUSED(srx_sim_step(port, -1.0), 0);
    REFUSED(srx_sim_step(port, 3600001.0), 0);

    /* more events than the queue holds: the oldest go, and are counted */
    for (i = 0; i < 5000; i++) srx_sim_inject(port, 1, 0);
    CHECK(srx_event_count(port) == 4096);
    CHECK(srx_events_dropped(port) == 904.0);
    CHECK(srx_status(port, 3) == 5001.0);
    drop_events(port);
    CHECK(srx_event_count(port) == 0);
    step(port, 0);
    CHECK(srx_sim_inject(port, 5, 1) == 1);
    EVENT(port, EVT_RING, 1);
    was_at = srx_event_time(port);
    for (i = 0; i < 4100; i++) { /* one a millisecond, and the first four go */
        srx_sim_step(port, 1);
        srx_sim_inject(port, 5, i % 2);
    }
    CHECK(srx_event_count(port) == 4096);
    CHECK(srx_events_dropped(port) == 908.0);
    for (i = 4; i < 4100; i++) {
        if (srx_event_next(port) != 1 || srx_event_value(port) != i % 2 || !close_to(srx_event_time(port) - was_at, (i + 1) / 1000.0)) break;
    }
    CHECK(i == 4100);
    NO_EVENTS(port);
    CHECK(srx_sim_inject(port, 5, 0) == 1);
    drop_events(port);
    CHECK(srx_sim_step(port, 3600000.0) == 1); /* the longest step there is */

    /* the device pulled out: told once, reads of what had come still work,
     * and nothing more goes out */
    CHECK(put(port, "last words\n") == 1);
    step(port, 50);
    drop_events(port);
    CHECK(text_is(srx_lost_reason(port), ""));
    CHECK(srx_set_signal(port, 3, 1) == 1); /* in the middle of a break, which ends with it */
    EVENT(port, EVT_BREAK, 1);
    CHECK(srx_sim_inject(port, 6, 0) == 1);
    CHECK((srx_signals(port) & LINE_BREAK) == 0);
    EVENT(port, EVT_LOST, 0);
    NO_EVENTS(port);
    CHECK(srx_status(port, 0) == 0.0);
    CHECK(text_is(srx_lost_reason(port), "the simulated device was unplugged"));
    CHECK((srx_signals(port) & (LINE_CTS | LINE_DSR | LINE_DCD | LINE_RING)) == 0);
    REFUSED(put(port, "more"), 0);
    CHECK(error_has("the port is gone"));
    REFUSED(srx_set_baud(port, 19200), 0);
    REFUSED(srx_set_signal(port, 1, 0), 0);
    REFUSED(srx_send_break(port, 10), 0);
    REFUSED(srx_sim_inject(port, 1, 0), 0);
    CHECK(srx_is_valid(port) == 1); /* gone, but still open until closed */
    LINE(port, "last words");
    srx_close(port);
    CHECK(srx_is_valid(port) == 0);
    CHECK(srx_open_count() == 0);
}

/* A simulated port whose clock follows the real one. */
static void test_real_time(void)
{
    unsigned char block[100];
    double deadline, began, before, after, sent;
    int port = srx_open("sim:loopback:real-time", 115200);
    int i, most;
    CHECK(port > 0);
    for (i = 0; i < 100; i++) block[i] = (unsigned char)i;
    CHECK(srx_write(port, block, 100) == 1); /* 8.7 milliseconds of bytes */
    deadline = now_ms() + 5000;
    while (srx_available(port) < 100 && now_ms() < deadline) sleep_ms(5);
    CHECK(srx_available(port) == 100);
    CHECK(srx_read(port, 0) == 100);
    CHECK(memcmp(srx_bytes(), block, 100) == 0);
    drop_events(port);
    CHECK(srx_sim_inject(port, 5, 1) == 1);
    EVENT(port, EVT_RING, 1);
    CHECK(srx_event_time(port) > (double)time(NULL) - 60.0);
    CHECK(srx_event_time(port) < (double)time(NULL) + 60.0);

    /* it keeps time however often it is asked: 960 bytes a second at 9600
     * baud and never more. And what happened between two calls is told with
     * the time it happened at, not the time it was asked for. */
    CHECK(srx_set_baud(port, 9600) == 1);
    began = now_ms();
    before = wall_seconds();
    CHECK(srx_write(port, block, 48) == 1); /* 50 milliseconds of bytes */
    after = wall_seconds();
    most = 1;
    for (i = 0; i < 12; i++) {
        int have;
        sleep_ms(2);
        have = srx_available(port); /* first, and then the time: the two sides of a comparison come in any order */
        if (have > (now_ms() - began) * 0.96 + 1.0) most = 0;
    }
    CHECK(most);
    sleep_ms(150);
    EVENT(port, EVT_SENT, 0);
    sent = srx_event_time(port) - 480.0 / 9600.0;
    CHECK(sent > before - 0.02 && sent < after + 0.02);
    srx_close(port);

    /* a break lasts its time, and what is written meanwhile comes after it */
    port = srx_open("sim:loopback:real-time", 9600);
    began = now_ms();
    CHECK(srx_send_break(port, 60) == 1);
    CHECK(put(port, "x") == 1);
    while (srx_available(port) == 0 && now_ms() - began < 5000.0) sleep_ms(1);
    CHECK(srx_available(port) == 1);
    CHECK(now_ms() - began > 60.0);
    srx_close(port);

    /* a far end that is plugged in later does not get what went before it */
    port = srx_open("sim:link-a:real-time", 115200);
    CHECK(port > 0);
    CHECK(srx_write(port, block, 20) == 1); /* 1.7 milliseconds of bytes */
    sleep_ms(40);
    i = srx_open("sim:link-b:real-time", 115200);
    CHECK(i > 0);
    CHECK(srx_available(i) == 0);
    srx_close(port);
    CHECK(srx_available(i) == 0);
    srx_close(i);

    /* and it begins when it is opened: a board says nothing for a second */
    began = now_ms();
    port = srx_open("sim:board:real-time", 9600);
    CHECK(port > 0);
    i = srx_available(port);
    CHECK(i == 0 || now_ms() - began > 900.0);
    srx_close(port);
}

/* The simulated board: starts up a second after the port opens, sends a
 * reading every second and answers commands, at 9600 baud. */
static void test_board(void)
{
    char longline[100];
    int port = srx_open("sim:board", 9600);
    int i, lines;
    CHECK(port > 0);
    step(port, 0);
    CHECK(srx_signals(port) == (LINE_CTS | LINE_DSR | LINE_DCD | LINE_DTR | LINE_RTS));
    drop_events(port);

    step(port, 999);
    CHECK(srx_available(port) == 0);
    step(port, 1); /* one second: it starts to say so */
    CHECK(srx_available(port) == 0);
    step(port, 33); /* 32 bytes take 33.33 milliseconds */
    CHECK(srx_available(port) == 31);
    CHECK(srx_line_count(port) == 0);
    step(port, 1);
    CHECK(srx_line_count(port) == 1);
    LINE(port, "READY serialxt simulated board");

    /* the first reading, one second after it started */
    step(port, 965);
    CHECK(srx_available(port) == 0);
    step(port, 1 + 33);
    LINE(port, "n=1 temp=18.5 light=341 led=0");
    step(port, 1000);
    LINE(port, "n=2 temp=18.8 light=412 led=0");
    CHECK(srx_status(port, 3) == 0.0);

    /* commands, in either case, ended by LF, CR or both */
    CHECK(put(port, "PING\n") == 1);
    step(port, 12); /* 5 bytes in, 6 bytes out, at 1041.67 microseconds each */
    LINE(port, "PONG");
    CHECK(put(port, "ping\r\n") == 1);
    step(port, 20);
    LINE(port, "PONG");
    CHECK(put(port, "ID\r") == 1);
    step(port, 50);
    LINE(port, "ID serialxt simulated board 1");
    CHECK(put(port, "LED?\n") == 1);
    step(port, 20);
    LINE(port, "LED OFF");
    CHECK(put(port, "LED ON\n") == 1);
    step(port, 20);
    LINE(port, "OK LED ON");
    CHECK(put(port, "led?\n") == 1);
    step(port, 20);
    LINE(port, "LED ON");
    CHECK(put(port, "ECHO Hello, board\n") == 1);
    step(port, 50);
    LINE(port, "Hello, board");
    CHECK(put(port, "HELP\n") == 1);
    step(port, 100);
    LINE(port, "COMMANDS PING, ID, LED ON, LED OFF, LED?, RATE ms, ECHO text, HELP");
    CHECK(put(port, "what\n") == 1);
    step(port, 50);
    LINE(port, "ERR unknown command: what");
    CHECK(put(port, "RATE 5\n") == 1);
    step(port, 70);
    LINE(port, "ERR RATE takes 0, or 10 to 60000 milliseconds");
    CHECK(put(port, "RATE x\n") == 1);
    step(port, 70);
    LINE(port, "ERR RATE takes 0, or 10 to 60000 milliseconds");
    memset(longline, 'q', 90);
    longline[90] = '\n';
    longline[91] = 0;
    CHECK(put(port, longline) == 1);
    step(port, 150);
    LINE(port, "ERR line too long");
    LINE(port, "ERR unknown command: qqqqqqqqq"); /* what came after the 81st letter */

    /* no readings, then ten a second */
    CHECK(put(port, "RATE 0\n") == 1);
    step(port, 500);
    drop_events(port);
    lines = srx_line_count(port);
    CHECK(lines >= 1);
    for (i = 0; i < lines - 1; i++) CHECK(srx_read_line(port, 0) == 1); /* readings on the way */
    LINE(port, "OK RATE 0");
    step(port, 5000);
    CHECK(srx_available(port) == 0);
    CHECK(put(port, "RATE 100\n") == 1);
    step(port, 30);
    LINE(port, "OK RATE 100");
    step(port, 1050);
    CHECK(srx_line_count(port) == 10);
    CHECK(srx_read_line(port, 0) == 1);
    CHECK(strncmp(srx_text(), "n=", 2) == 0);
    CHECK(strstr(srx_text(), " led=1") != NULL);
    CHECK(srx_discard(port, 1) == 1);

    /* readings asked for faster than 9600 baud carries them: one behind the
     * other with nothing between them and none left out, however long it
     * goes on, as a board's do that waits for its line (3 seconds are 2880
     * bytes; this one used to run 2048 ahead and leave out what came then) */
    CHECK(put(port, "RATE 10\n") == 1);
    step(port, 200);
    CHECK(srx_discard(port, 1) == 1);
    step(port, 3000);
    CHECK(srx_available(port) == 2880);
    lines = srx_line_count(port);
    CHECK(lines >= 80 && lines <= 96);
    CHECK(srx_read_line(port, 0) == 1); /* the end of the one it was in */
    {
        int before = 0, now = 0, in_order = 1;
        for (i = 1; i < lines; i++) {
            if (srx_read_line(port, 0) != 1 || sscanf(srx_text(), "n=%d temp=", &now) != 1) in_order = 0;
            if (i > 1 && now != before + 1) in_order = 0;
            before = now;
        }
        CHECK(in_order);
    }
    /* and it still listens: an answer waits for 64 bytes at most */
    CHECK(srx_discard(port, 1) == 1);
    CHECK(put(port, "PING\n") == 1);
    step(port, 79); /* 5 bytes in, 64 that wait, 6 out */
    {
        int answers = 0;
        while (srx_read_line(port, 0) == 1) {
            if (text_is(srx_text(), "PONG")) answers++;
        }
        CHECK(answers == 1);
    }
    CHECK(put(port, "RATE 0\n") == 1);
    step(port, 86); /* 7 in, 64 that wait, 11 out */
    CHECK(srx_line_count(port) >= 1);
    for (i = srx_line_count(port); i > 1; i--) CHECK(srx_read_line(port, 0) == 1);
    LINE(port, "OK RATE 0");
    step(port, 1000);
    CHECK(srx_available(port) == 0);

    /* DTR off and on starts the board again, as it does an Arduino */
    CHECK(srx_set_signal(port, 1, 0) == 1);
    CHECK(srx_set_signal(port, 1, 1) == 1);
    step(port, 990);
    CHECK(srx_available(port) == 0);
    step(port, 50);
    LINE(port, "READY serialxt simulated board");
    step(port, 1000);
    CHECK(srx_read_line(port, 0) == 1);
    CHECK(strncmp(srx_text(), "n=1 ", 4) == 0);
    CHECK(strstr(srx_text(), " led=0") != NULL);

    /* the wrong speed: bytes still come, as rubbish, with framing errors */
    CHECK(srx_discard(port, 3) == 1);
    drop_events(port);
    CHECK(srx_set_baud(port, 115200) == 1);
    step(port, 1100);
    CHECK(srx_available(port) == 31); /* as many as the reading had */
    CHECK(srx_status(port, 3) == 31.0);
    EVENT(port, EVT_FRAMING, 31);
    CHECK(srx_read(port, 0) == 31);
    CHECK(memcmp(srx_bytes(), "n=2 temp=", 9) != 0);
    /* and what is SENT at the wrong speed the board does not hear: a whole
     * command, and half of one. It answers nothing, not even as rubbish. */
    CHECK(put(port, "LED ON\n") == 1);
    CHECK(put(port, "PI") == 1);
    step(port, 50);
    CHECK(srx_available(port) == 0);
    CHECK(srx_set_baud(port, 9600) == 1);
    CHECK(srx_discard(port, 3) == 1);
    drop_events(port);
    /* the next line at its own speed is heard whole: the half line was
     * dropped (or this would be PING), and the lamp was never lit */
    CHECK(put(port, "NG\n") == 1);
    step(port, 60);
    LINE(port, "ERR unknown command: NG");
    CHECK(put(port, "LED?\n") == 1);
    step(port, 30);
    LINE(port, "LED OFF");

    /* the wrong parity: the bytes, and a parity error for each */
    CHECK(srx_set_format(port, 8, SXP_EVEN, 1) == 1);
    CHECK(put(port, "PING\n") == 1); /* the board does not check parity */
    step(port, 20);
    LINE(port, "PONG");
    CHECK(srx_status(port, 4) == 6.0);
    drop_events(port);
    CHECK(srx_set_format(port, 8, SXP_NONE, 1) == 1);

    /* closing with a command still on its way: the board gets it (it has
     * nobody to answer) and nothing is left behind */
    CHECK(put(port, "LED OFF\n") == 1);
    srx_close(port);
    CHECK(srx_open_count() == 0);

    /* two boards at once are two boards */
    {
        int one = srx_open("sim:board:one", 9600);
        int two = srx_open("sim:board:two", 9600);
        CHECK(one > 0 && two > 0 && one != two);
        step(one, 0);
        step(two, 0);
        step(one, 1100);
        CHECK(srx_line_count(one) == 1);
        CHECK(srx_line_count(two) == 0); /* its clock has not moved */
        step(two, 1100);
        CHECK(srx_line_count(two) == 1);
        srx_close(one);
        srx_close(two);
    }
}

/* Whether the board answers a line with another, the readings it sends
 * meanwhile left out. */
static int answers(int port, const char *command, const char *want)
{
    int found = 0;
    CHECK(put(port, command) == 1);
    step(port, 250);
    while (srx_read_line(port, 0) == 1) {
        if (strncmp(srx_text(), "n=", 2) == 0) continue;
        if (found || !text_is(srx_text(), want)) printf("NOTE board: it answered %s\n", srx_text());
        found = !found && text_is(srx_text(), want);
        if (!found) return 0;
    }
    return found;
}

/* What the board takes and what it does not, to the number and the letter,
 * and starting it again in the middle of everything. */
static void test_board_edges(void)
{
    static const char *const no_rate[] = {"RATE 9\n", "RATE 60001\n", "RATE 100001\n", "RATE 99999999999999999999\n",
                                          "RATE \n",  "RATE -5\n",    "RATE 1/\n",     "RATE 1:\n"};
    char line[100];
    int port = srx_open("sim:board:edges", 9600);
    int i, n;
    CHECK(port > 0);
    step(port, 0);

    /* its two readings rise and fall evenly, once a minute and every 17
     * seconds: 31 and 46 seconds after it was plugged in */
    step(port, 46040);
    CHECK(srx_line_count(port) == 46); /* what it says when it starts, and 45 of them */
    for (i = 0; i < 46 && srx_read_line(port, 0) == 1; i++) {
        if (i == 30) CHECK(text_is(srx_text(), "n=30 temp=25.7 light=412 led=0"));
        if (i == 45) CHECK(text_is(srx_text(), "n=45 temp=21.7 light=553 led=0"));
    }

    CHECK(answers(port, "RATE 0\n", "OK RATE 0"));
    CHECK(answers(port, "LED ON\n", "OK LED ON"));
    CHECK(answers(port, "LED OFF\n", "OK LED OFF"));
    CHECK(answers(port, "LED?\n", "LED OFF"));
    CHECK(put(port, "\n\r\n\r") == 1); /* a line with nothing in it is no command */
    step(port, 200);
    CHECK(srx_available(port) == 0);
    /* 80 letters are a line; every printable one is taken and no other */
    memcpy(line, "ECHO ", 5);
    memset(line + 5, 'z', 75);
    line[80] = '\n';
    line[81] = 0;
    {
        char echo[76];
        memset(echo, 'z', 75);
        echo[75] = 0;
        CHECK(answers(port, line, echo));
    }
    CHECK(answers(port, "ECHO ~ ! ~\n", "~ ! ~"));
    CHECK(answers(port, "P\x01I\t\x1FN\x7F\xC3\xA9G\n", "PONG"));
    /* the slowest and the fastest readings, and what is neither */
    for (i = 0; i < (int)(sizeof no_rate / sizeof no_rate[0]); i++)
        CHECK(answers(port, no_rate[i], "ERR RATE takes 0, or 10 to 60000 milliseconds"));
    CHECK(answers(port, "RATE\n", "ERR unknown command: RATE"));
    step(port, 5000);
    CHECK(srx_available(port) == 0); /* none of those started them */
    CHECK(answers(port, "RATE 60000\n", "OK RATE 60000"));
    step(port, 59700);
    CHECK(srx_available(port) == 0);
    step(port, 200);
    CHECK(srx_line_count(port) == 1);
    CHECK(srx_discard(port, 1) == 1);
    CHECK(answers(port, "RATE 10\n", "OK RATE 10"));
    CHECK(answers(port, "LED ON\n", "OK LED ON"));

    /* half a command given, readings queued behind each other: DTR going
     * off changes nothing, coming on again stops everything there and then */
    CHECK(put(port, "PI") == 1);
    step(port, 100);
    CHECK(srx_set_signal(port, 1, 0) == 1);
    CHECK(srx_discard(port, 1) == 1);
    step(port, 100);
    CHECK(srx_available(port) == 96);
    CHECK(srx_set_signal(port, 1, 1) == 1);
    CHECK(srx_discard(port, 1) == 1);
    step(port, 500);
    CHECK(put(port, "LED ON\nECHO") == 1); /* it is not listening yet */
    step(port, 499);
    CHECK(srx_available(port) == 0);
    step(port, 1 + 34);
    LINE(port, "READY serialxt simulated board");
    CHECK(answers(port, "NG\n", "ERR unknown command: NG"));
    step(port, 900);
    CHECK(srx_read_line(port, 0) == 1); /* a reading a second again, the first of them, the lamp off */
    CHECK(strncmp(srx_text(), "n=1 temp=", 9) == 0 && strstr(srx_text(), " led=0") != NULL);
    CHECK(srx_read_line(port, 0) == 0);

    /* and nothing else starts it again */
    CHECK(srx_set_signal(port, 1, 1) == 1); /* DTR, on already */
    CHECK(srx_set_signal(port, 2, 0) == 1);
    CHECK(srx_set_signal(port, 2, 1) == 1);
    CHECK(srx_set_signal(port, 3, 1) == 1);
    CHECK(srx_set_signal(port, 3, 0) == 1);
    step(port, 1000);
    n = srx_line_count(port);
    CHECK(n == 1);
    CHECK(srx_read_line(port, 0) == 1 && strncmp(srx_text(), "n=2 temp=", 9) == 0);
    srx_close(port);
}

/* A cable between two ports. */
static void test_link(void)
{
    unsigned char block[200];
    int a, b, i, n;

    for (i = 0; i < (int)sizeof block; i++) block[i] = (unsigned char)(i + 1);

    a = srx_open("sim:link-a", 9600);
    CHECK(a > 0);
    step(a, 0);
    /* nothing at the far end yet: no line is held on */
    CHECK(srx_signals(a) == (LINE_DTR | LINE_RTS));
    NO_EVENTS(a);
    CHECK(put(a, "into the void") == 1);
    step(a, 100);
    CHECK(srx_write_pending(a) == 0); /* a cable with nothing on it takes bytes all the same */
    drop_events(a);

    b = srx_open("sim:link-b", 9600);
    CHECK(b > 0);
    CHECK(srx_available(b) == 0);
    EVENT(a, EVT_CTS, 1);
    EVENT(a, EVT_DSR, 1);
    EVENT(a, EVT_DCD, 1);
    EVENT(b, EVT_CTS, 1);
    EVENT(b, EVT_DSR, 1);
    EVENT(b, EVT_DCD, 1);
    CHECK(srx_signals(a) == (LINE_CTS | LINE_DSR | LINE_DCD | LINE_DTR | LINE_RTS));
    CHECK(srx_signals(b) == (LINE_CTS | LINE_DSR | LINE_DCD | LINE_DTR | LINE_RTS));

    /* one clock for both ends: stepping either moves both */
    CHECK(put(a, "ping\n") == 1);
    CHECK(put(b, "pong\n") == 1);
    step(b, 6);
    LINE(b, "ping");
    LINE(a, "pong");
    CHECK(srx_available(a) == 0 && srx_available(b) == 0);
    drop_events(a);
    drop_events(b);

    /* each end's lines are what the other end set */
    CHECK(srx_set_signal(a, 1, 0) == 1);
    EVENT(b, EVT_DSR, 0);
    EVENT(b, EVT_DCD, 0);
    NO_EVENTS(a);
    CHECK(srx_set_signal(a, 2, 0) == 1);
    EVENT(b, EVT_CTS, 0);
    CHECK(srx_signals(b) == (LINE_DTR | LINE_RTS));
    CHECK(srx_set_signal(a, 1, 1) == 1);
    CHECK(srx_set_signal(a, 2, 1) == 1);
    drop_events(b);
    CHECK(srx_send_break(a, 100) == 1);
    EVENT(b, EVT_BREAK, 1);
    NO_EVENTS(a);
    step(a, 101);
    CHECK((srx_signals(a) & LINE_BREAK) == 0);

    /* two speeds on one cable: as many bytes, none of them right */
    CHECK(srx_set_baud(b, 19200) == 1);
    CHECK(put(a, "0123456789") == 1);
    step(a, 20);
    CHECK(srx_available(b) == 10);
    CHECK(srx_read(b, 0) == 10);
    CHECK(memcmp(srx_bytes(), "0123456789", 10) != 0);
    CHECK(srx_status(b, 3) == 10.0);
    EVENT(b, EVT_FRAMING, 10);
    CHECK(srx_set_baud(b, 9600) == 1);
    /* two parities: the bytes, and an error for each */
    CHECK(srx_set_format(a, 8, SXP_ODD, 1) == 1);
    CHECK(put(a, "abc") == 1);
    step(a, 20);
    CHECK(arrived_is(b, "abc"));
    CHECK(srx_status(b, 4) == 3.0);
    EVENT(b, EVT_PARITY, 3);
    CHECK(srx_set_format(a, 8, SXP_NONE, 1) == 1);
    drop_events(a);
    drop_events(b);

    /* no flow control and a small buffer: what does not fit is lost */
    CHECK(srx_set_buffers(b, 64, 1024) == 1);
    CHECK(srx_write(a, block, 100) == 1);
    step(a, 200);
    CHECK(srx_available(b) == 64);
    CHECK(srx_status(b, 5) == 36.0);
    EVENT(b, EVT_FULL, 0);
    EVENT(b, EVT_OVERRUN, 36);
    NO_EVENTS(b);
    EVENT(a, EVT_SENT, 0);
    CHECK(srx_read(b, 0) == 64);
    CHECK(memcmp(srx_bytes(), block, 64) == 0);

    /* hardware flow control at both ends: B's full buffer drops its RTS,
     * which is A's CTS, and A waits; all 200 arrive, in order */
    CHECK(srx_set_flow(a, SXF_HARDWARE) == 1);
    CHECK(srx_set_flow(b, SXF_HARDWARE) == 1);
    drop_events(a);
    drop_events(b);
    CHECK(srx_write(a, block, 200) == 1);
    n = 0;
    for (i = 0; i < 10 && n < 200; i++) {
        int got;
        step(a, 100);
        got = srx_read(b, 0);
        CHECK(got <= 64);
        CHECK(got == 0 || memcmp(srx_bytes(), block + n, (size_t)got) == 0);
        n += got;
    }
    CHECK(n == 200);
    CHECK(srx_status(b, 5) == 36.0); /* none lost this time */
    CHECK(srx_write_pending(a) == 0);
    EVENT(b, EVT_FULL, 0);
    EVENT(a, EVT_CTS, 0);
    EVENT(a, EVT_CTS, 1);
    drop_events(a);
    drop_events(b);

    /* software flow control at both ends holds off the same way, with no
     * line to show for it */
    CHECK(srx_set_flow(a, SXF_SOFTWARE) == 1);
    CHECK(srx_set_flow(b, SXF_SOFTWARE) == 1);
    CHECK(srx_write(a, block, 100) == 1);
    step(a, 200);
    CHECK(srx_available(b) == 64);
    CHECK(srx_write_pending(a) == 36);
    CHECK((srx_signals(a) & LINE_CTS) != 0);
    EVENT(b, EVT_FULL, 0);
    NO_EVENTS(a);
    CHECK(srx_read(b, 0) == 64);
    step(a, 200);
    CHECK(srx_read(b, 0) == 36);
    CHECK(memcmp(srx_bytes(), block + 64, 36) == 0);
    CHECK(srx_status(b, 5) == 36.0);
    EVENT(a, EVT_SENT, 0);
    CHECK(srx_set_flow(a, SXF_NONE) == 1);
    CHECK(srx_set_flow(b, SXF_NONE) == 1);
    CHECK(srx_set_buffers(b, 1024 * 1024, 1024 * 1024) == 1);
    drop_events(a);
    drop_events(b);

    /* a port closed with bytes still to send sends them first */
    CHECK(put(a, "goodbye\n") == 1);
    srx_close(a);
    EVENT(b, EVT_CTS, 0);
    EVENT(b, EVT_DSR, 0);
    EVENT(b, EVT_DCD, 0);
    LINE(b, "goodbye");
    CHECK(srx_signals(b) == (LINE_DTR | LINE_RTS));

    /* with hardware flow control and nothing at the far end, nothing goes */
    CHECK(srx_set_flow(b, SXF_HARDWARE) == 1);
    CHECK(put(b, "held") == 1);
    step(b, 100);
    CHECK(srx_write_pending(b) == 4);
    a = srx_open("sim:link-a", 9600);
    CHECK(a > 0);
    step(a, 10);
    CHECK(arrived_is(a, "held"));

    /* one end pulled out: the other sees every line drop */
    drop_events(a);
    drop_events(b);
    CHECK(srx_sim_inject(a, 6, 0) == 1);
    EVENT(a, EVT_LOST, 0);
    EVENT(b, EVT_CTS, 0);
    EVENT(b, EVT_DSR, 0);
    EVENT(b, EVT_DCD, 0);
    CHECK(srx_status(b, 0) == 1.0);
    srx_close(a);
    srx_close(b);
    CHECK(srx_open_count() == 0);

    /* either end can go first, and the cable is still there for the other,
     * whatever else is opened meanwhile */
    for (i = 0; i < 2; i++) {
        static const char *const ends[2] = {"sim:link-a:right", "sim:link-b:right"};
        int c;
        a = srx_open(ends[i], 9600);
        b = srx_open(ends[1 - i], 9600);
        step(a, 0);
        srx_close(b);
        c = srx_open("sim:loopback:right", 9600);
        step(c, 0);
        CHECK(a > 0 && b > 0 && c > 0);
        b = srx_open(ends[1 - i], 9600);
        CHECK(put(a, "still") == 1);
        CHECK(put(c, "here") == 1);
        step(b, 10);
        step(c, 10);
        CHECK(arrived_is(b, "still"));
        CHECK(arrived_is(c, "here"));
        CHECK(srx_available(a) == 0);
        CHECK(srx_close_all() == 3);
    }

    /* by the real clock: what had time to go before the port was closed has
     * gone, and a second's worth goes then */
    a = srx_open("sim:link-a:left", 115200);
    b = srx_open("sim:link-b:left", 115200);
    CHECK(a > 0 && b > 0);
    for (i = 0; i < 60; i++) CHECK(srx_write(a, block, 200) == 1);
    sleep_ms(100);
    srx_close(a);
    CHECK(srx_available(b) == 12000);
    srx_close(b);

    /* closed with more to send than a second carries: 960 bytes go, at 9600
     * baud (and at no speed is it one less by rounding); and with a far end
     * that is full, as many as it has room for */
    for (n = 0; n < 6; n++) {
        static const int speeds[6] = {300, 14400, 19200, 57600, 115200, 9600};
        const int most = speeds[n] / 10;
        a = srx_open("sim:link-a:left", speeds[n]);
        b = srx_open("sim:link-b:left", speeds[n]);
        CHECK(a > 0 && b > 0);
        step(a, 0);
        for (i = 0; i <= most / 200; i++) CHECK(srx_write(a, block, 200) == 1);
        srx_close(a);
        CHECK(srx_available(b) == most);
        CHECK(srx_read(b, 0) == most);
        for (i = 0; i < most && srx_bytes()[i] == block[i % 200]; i++) {}
        CHECK(i == most);
        if (n < 5) srx_close(b);
    }
    a = srx_open("sim:link-a:left", 9600);
    CHECK(srx_set_buffers(b, 64, 64) == 1);
    CHECK(srx_set_flow(a, SXF_HARDWARE) == 1);
    CHECK(srx_set_flow(b, SXF_HARDWARE) == 1);
    CHECK(srx_write(a, block, 100) == 1);
    srx_close(a);
    CHECK(srx_available(b) == 64);
    CHECK(srx_status(b, 5) == 0.0);
    CHECK(srx_read(b, 0) == 64 && memcmp(srx_bytes(), block, 64) == 0);
    srx_close(b);

    /* two cables with two names do not meet */
    a = srx_open("sim:link-a:left", 9600);
    b = srx_open("sim:link-b:right", 9600);
    CHECK(a > 0 && b > 0);
    step(a, 0);
    step(b, 0);
    CHECK(put(a, "x") == 1);
    step(a, 10);
    step(b, 10);
    CHECK(srx_available(b) == 0);
    CHECK(srx_write_pending(a) == 0); /* it went, to nobody */
    srx_close(a);
    srx_close(b);
}

/* ------------------------------------------------------------------------- */
/* A BREAK TAKES ITS TURN: it begins when what was written before it has gone,
 * and what is written after it goes when it has ended and the wire has been
 * at rest for the time of one byte. At 10000 baud that time is a millisecond,
 * so that all of this happens on whole ones. */

static int g_near, g_far; /* a cable, and the two ports at its ends */

static void new_cable(void)
{
    g_near = srx_open("sim:link-a:turns", 10000);
    g_far = srx_open("sim:link-b:turns", 10000);
    CHECK(g_near > 0 && g_far > 0);
    step(g_near, 0);
    drop_events(g_near);
    drop_events(g_far);
}

static void no_cable(void)
{
    srx_close(g_near);
    srx_close(g_far);
    CHECK(srx_open_count() == 0);
}

static int breaks_heard(void)
{
    int count = 0;
    while (srx_event_next(g_far)) {
        if (srx_event_kind(g_far) == EVT_BREAK) count += srx_event_value(g_far);
    }
    return count;
}

/* What the far end hears in the next `ms` milliseconds, one after the other:
 * the byte that came in it, or a dot; and an exclamation mark where a break
 * began. */
static int hears(int ms, const char *want)
{
    static char heard[1000];
    int i, n = 0;
    for (i = 0; i <= ms; i++) {
        int count;
        if (i > 0) {
            step(g_near, 1);
            count = srx_read(g_far, 0);
            if (count == 0) heard[n++] = '.';
            memcpy(heard + n, srx_bytes(), (size_t)count);
            n += count;
        }
        for (count = breaks_heard(); count > 0; count--) heard[n++] = '!';
    }
    heard[n] = 0;
    if (strcmp(heard, want) == 0) return 1;
    printf("NOTE the far end heard [%s], not [%s]\n", heard, want);
    return 0;
}

static int breaking(void) { return (srx_signals(g_near) & LINE_BREAK) != 0; }

static void test_breaks_in_turn(void)
{
    static unsigned char many[1000];
    char want[400] = "";
    int i;
    memset(many, 'm', sizeof many);

    /* written while one is on: it waits, and goes a byte's time after it */
    new_cable();
    CHECK(srx_send_break(g_near, 3) == 1);
    CHECK(put(g_near, "HI") == 1);
    CHECK(hears(2, "!.."));
    CHECK(breaking() && srx_write_pending(g_near) == 2);
    CHECK(hears(1, ".") && !breaking());
    CHECK(srx_write_pending(g_near) == 2);
    CHECK(hears(3, ".HI"));

    /* asked for while something is still to go: it waits for that, and is
     * said to be on from the moment it was asked for */
    CHECK(put(g_near, "AB") == 1);
    CHECK(srx_send_break(g_near, 3) == 1);
    CHECK(put(g_near, "CD") == 1);
    CHECK(breaking());
    CHECK(hears(1, "A") && breaking());
    CHECK(hears(4, "B!...") && !breaking());
    CHECK(hears(3, ".CD"));

    /* so frames with a break between them can be written ahead */
    for (i = 0; i < 3; i++) CHECK(put(g_near, "xyz") == 1 && srx_send_break(g_near, 1) == 1);
    CHECK(hears(15, "xyz!..xyz!..xyz!.."));

    /* "sent" is told when all that was written has gone, and not before a
     * break that some of it waits for; but the break itself is not waited for */
    drop_events(g_near);
    CHECK(put(g_near, "A") == 1 && srx_send_break(g_near, 2) == 1 && put(g_near, "B") == 1);
    CHECK(hears(4, "A!..."));
    NO_EVENTS(g_near);
    CHECK(hears(1, "B"));
    EVENT(g_near, EVT_SENT, 0);
    CHECK(put(g_near, "C") == 1 && srx_send_break(g_near, 2) == 1);
    CHECK(hears(1, "C!"));
    EVENT(g_near, EVT_SENT, 0);
    CHECK(hears(4, "...."));
    NO_EVENTS(g_near);

    /* two with nothing written between them are one, and it ends when the
     * second does: one that is on, one that still waits, one with no end of
     * its own, and one that is given none */
    CHECK(srx_send_break(g_near, 5) == 1 && hears(2, "!.."));
    CHECK(srx_send_break(g_near, 5) == 1 && put(g_near, "A") == 1);
    CHECK(hears(4, "....") && breaking());
    CHECK(hears(3, "..A") && !breaking());
    CHECK(put(g_near, "AB") == 1 && srx_send_break(g_near, 9) == 1 && srx_send_break(g_near, 1) == 1 && put(g_near, "C") == 1);
    CHECK(hears(5, "AB!..C"));
    CHECK(srx_set_signal(g_near, 3, 1) == 1 && hears(3, "!..."));
    CHECK(srx_send_break(g_near, 2) == 1 && put(g_near, "A") == 1);
    CHECK(hears(4, "...A"));
    CHECK(srx_send_break(g_near, 1) == 1 && srx_set_signal(g_near, 3, 1) == 1);
    CHECK(hears(5, "!.....") && breaking());
    CHECK(put(g_near, "A") == 1 && hears(2, "..") && breaking());
    CHECK(srx_set_signal(g_near, 3, 0) == 1 && hears(2, ".A"));
    /* (one of two that wait takes the other's place, not that of the one that
     * is on) */
    CHECK(srx_send_break(g_near, 3) == 1 && hears(1, "!."));
    CHECK(put(g_near, "A") == 1 && srx_send_break(g_near, 1) == 1 && srx_send_break(g_near, 9) == 1 && put(g_near, "B") == 1);
    CHECK(hears(4, "...A!") && hears(11, "..........B"));

    /* from either end of the cable, and in one step as in many */
    for (i = 0; i < 2; i++) {
        const int this_end = g_near;
        CHECK(srx_send_break(g_near, 2) == 1 && put(g_near, "AB") == 1 && srx_send_break(g_near, 1) == 1 && put(g_near, "C") == 1);
        CHECK(hears(8, "!...AB!..C"));
        CHECK(srx_send_break(g_near, 2) == 1 && put(g_near, "AB") == 1 && srx_send_break(g_near, 1) == 1 && put(g_near, "C") == 1);
        step(g_near, 7);
        CHECK(arrived_is(g_far, "AB") && breaks_heard() == 2);
        step(g_near, 1);
        CHECK(arrived_is(g_far, "C") && breaks_heard() == 0);
        g_near = g_far;
        g_far = this_end;
        drop_events(g_near);
        drop_events(g_far);
    }
    CHECK(srx_set_signal(g_near, 3, 1) == 1 && put(g_near, "A") == 1 && hears(2, "!.."));

    /* ended by the stack: at once, and those that wait for their turn are
     * taken back with it. Ending none is no fault. */
    CHECK(srx_set_signal(g_near, 3, 0) == 1 && !breaking());
    CHECK(hears(2, ".A"));
    CHECK(srx_set_signal(g_near, 3, 1) == 1 && put(g_near, "B") == 1 && srx_send_break(g_near, 4) == 1 && put(g_near, "C") == 1);
    CHECK(hears(2, "!.."));
    CHECK(srx_set_signal(g_near, 3, 0) == 1 && !breaking());
    CHECK(hears(4, ".BC."));
    CHECK(put(g_near, "A") == 1 && srx_set_signal(g_near, 3, 1) == 1 && put(g_near, "B") == 1 && srx_send_break(g_near, 4) == 1);
    CHECK(breaking());
    CHECK(srx_set_signal(g_near, 3, 0) == 1 && !breaking());
    CHECK(put(g_near, "C") == 1 && srx_set_signal(g_near, 3, 0) == 1);
    CHECK(hears(4, "ABC."));
    /* and one that is begun right after another was ended is another */
    CHECK(srx_set_signal(g_near, 3, 1) == 1 && hears(1, "!."));
    CHECK(srx_set_signal(g_near, 3, 0) == 1 && srx_set_signal(g_near, 3, 1) == 1 && breaking());
    CHECK(hears(2, ".!."));
    CHECK(srx_set_signal(g_near, 3, 0) == 1);
    CHECK(hears(2, ".."));

    /* output thrown away: the breaks that wait go with it, and one that is
     * on lasts as long as it was meant to */
    CHECK(srx_send_break(g_near, 3) == 1 && put(g_near, "B") == 1 && srx_send_break(g_near, 2) == 1 && put(g_near, "C") == 1);
    CHECK(hears(1, "!."));
    CHECK(srx_discard(g_near, 2) == 1);
    CHECK(srx_write_pending(g_near) == 0 && breaking());
    CHECK(put(g_near, "D") == 1);
    CHECK(hears(2, "..") && !breaking());
    CHECK(hears(4, ".D.."));
    CHECK(put(g_near, "AB") == 1 && srx_send_break(g_near, 3) == 1);
    CHECK(srx_discard(g_near, 2) == 1 && !breaking());
    CHECK(hears(5, "....."));
    /* (the input is another matter) */
    CHECK(put(g_near, "AB") == 1 && srx_send_break(g_near, 1) == 1 && srx_discard(g_near, 1) == 1 && breaking());
    CHECK(hears(4, "AB!.."));

    /* there is an end to how many can wait */
    for (i = 0; i < 64; i++) {
        CHECK(put(g_near, "x") == 1 && srx_send_break(g_near, 1) == 1);
        if (i < 63) strcat(want, "x!..");
    }
    CHECK(srx_send_break(g_near, 2) == 1); /* (in the last one's place) */
    CHECK(put(g_near, "y") == 1);
    REFUSED(srx_send_break(g_near, 1), 0);
    CHECK(text_is(srx_last_error(), "too many breaks are waiting for their turn (64 at most)"));
    REFUSED(srx_set_signal(g_near, 3, 1), 0);
    CHECK(put(g_near, "z") == 1);
    strcat(want, "x!...yz");
    CHECK(hears(63 * 3 + 6, want) && !breaking());
    CHECK(srx_send_break(g_near, 1) == 1 && hears(2, "!.."));

    /* flow control holds text back, and with it a break that comes after
     * some; one with nothing before it goes */
    CHECK(srx_set_flow(g_near, SXF_HARDWARE) == 1);
    CHECK(srx_set_signal(g_far, 2, 0) == 1);
    CHECK(srx_send_break(g_near, 2) == 1 && put(g_near, "A") == 1 && srx_send_break(g_near, 1) == 1 && put(g_near, "B") == 1);
    CHECK(hears(6, "!......") && breaking());
    CHECK(srx_set_signal(g_far, 2, 1) == 1);
    CHECK(hears(4, "A!..B"));
    CHECK(srx_set_signal(g_far, 2, 0) == 1 && put(g_near, "C") == 1 && srx_send_break(g_near, 2) == 1);
    CHECK(hears(3, "...") && breaking());
    CHECK(srx_set_flow(g_near, SXF_NONE) == 1);
    CHECK(hears(4, "C!..."));
    no_cable();

    /* a port that is pulled out sends none, and has none to end */
    for (i = 0; i < 2; i++) {
        new_cable();
        if (i) CHECK(put(g_near, "A") == 1);
        CHECK(srx_send_break(g_near, 5) == 1 && put(g_near, "B") == 1 && breaking());
        CHECK(srx_sim_inject(g_near, 6, 0) == 1 && !breaking());
        REFUSED(srx_send_break(g_near, 5), 0);
        REFUSED(srx_set_signal(g_near, 3, 0), 0);
        CHECK(hears(12, i ? "............" : "!............"));
        no_cable();
    }

    /* closed: what waits goes in its turn, as far as a second goes. A break
     * that only the stack could end is ended by that. */
    new_cable();
    CHECK(put(g_near, "AB") == 1 && srx_send_break(g_near, 3) == 1 && put(g_near, "CD") == 1);
    srx_close(g_near);
    CHECK(arrived_is(g_far, "ABCD") && breaks_heard() == 1);
    g_near = srx_open("sim:link-a:turns", 10000);
    CHECK(srx_set_signal(g_near, 3, 1) == 1 && put(g_near, "E") == 1);
    srx_close(g_near);
    CHECK(arrived_is(g_far, "E") && breaks_heard() == 1);
    g_near = srx_open("sim:link-a:turns", 10000);
    CHECK(put(g_near, "F") == 1 && srx_set_signal(g_near, 3, 1) == 1 && put(g_near, "G") == 1 && srx_send_break(g_near, 1) == 1);
    srx_close(g_near);
    CHECK(arrived_is(g_far, "FG") && breaks_heard() == 1);
    g_near = srx_open("sim:link-a:turns", 10000);
    CHECK(srx_send_break(g_near, 2000) == 1 && put(g_near, "H") == 1);
    srx_close(g_near);
    CHECK(srx_available(g_far) == 0 && breaks_heard() == 1);
    g_near = srx_open("sim:link-a:turns", 10000);
    CHECK(srx_send_break(g_near, 500) == 1 && srx_write(g_near, many, 1000) == 1);
    srx_close(g_near);
    CHECK(srx_read(g_far, 0) == 1000 - 500 - 1 && breaks_heard() == 1);
    g_near = srx_open("sim:link-a:turns", 10000);
    CHECK(srx_send_break(g_near, 800) == 1 && srx_write(g_near, many, 1000) == 1);
    step(g_near, 700);
    srx_close(g_near);
    CHECK(srx_read(g_far, 0) == 1000 - 100 - 1 && breaks_heard() == 1);
    /* (one without an end is left out from among those that have one, which
     * keep their lengths and what goes before each) */
    g_near = srx_open("sim:link-a:turns", 10000);
    CHECK(put(g_near, "A") == 1 && srx_set_signal(g_near, 3, 1) == 1 && put(g_near, "B") == 1);
    CHECK(srx_send_break(g_near, 400) == 1 && put(g_near, "CC") == 1);
    CHECK(srx_send_break(g_near, 2000) == 1 && put(g_near, "DDD") == 1);
    srx_close(g_near);
    CHECK(arrived_is(g_far, "ABCC") && breaks_heard() == 2);
    g_near = srx_open("sim:link-a:turns", 10000);
    CHECK(put(g_near, "A") == 1 && srx_send_break(g_near, 5) == 1 && put(g_near, "B") == 1);
    CHECK(srx_set_signal(g_near, 3, 1) == 1 && put(g_near, "C") == 1);
    srx_close(g_near);
    CHECK(arrived_is(g_far, "ABC") && breaks_heard() == 1);
    /* and nothing that comes after what the flow control holds back */
    for (i = 0; i < 2; i++) {
        g_near = srx_open("sim:link-a:turns", 10000);
        CHECK(srx_set_flow(g_near, SXF_HARDWARE) == 1 && srx_set_signal(g_far, 2, 0) == 1);
        if (i) CHECK(srx_send_break(g_near, 5) == 1);
        CHECK(put(g_near, "I") == 1 && srx_send_break(g_near, 5) == 1);
        srx_close(g_near);
        CHECK(srx_available(g_far) == 0 && breaks_heard() == i);
    }
    srx_close(g_far);

    /* a board hears the command that comes after one */
    i = srx_open("sim:board:turns", 9600);
    step(i, 1100);
    CHECK(srx_discard(i, 1) == 1);
    CHECK(srx_send_break(i, 50) == 1 && put(i, "PING\n") == 1);
    step(i, 50);
    CHECK(srx_available(i) == 0);
    step(i, 20);
    LINE(i, "PONG");
    srx_close(i);
}

static void test_handles(void)
{
    char name[40];
    int ports[64];
    int port, old, i, lines;
    const char *text;

    /* a handle that never was */
    CHECK(srx_is_valid(0) == 0);
    CHECK(srx_is_valid(-1) == 0);
    CHECK(srx_is_valid(123456789) == 0);
    REFUSED(srx_available(0), 0);
    CHECK(error_has("not a serialxt handle"));

    port = srx_open("sim:loopback", 9600);
    CHECK(port > 0);
    CHECK(put(port, "x") == 1);
    srx_close(port);
    srx_close(port); /* twice is nothing */
    srx_close(0);
    srx_close(-5);
    old = port;

    /* a handle that was closed is harmless everywhere */
    CHECK(srx_is_valid(old) == 0);
    CHECK(text_is(srx_name(old), ""));
    REFUSED(srx_set_baud(old, 9600), 0);
    CHECK(error_has("has been closed"));
    REFUSED(srx_set_format(old, 8, SXP_NONE, 1), 0);
    REFUSED(srx_set_flow(old, SXF_NONE), 0);
    REFUSED(srx_setting(old, 0), -1);
    REFUSED(srx_set_buffers(old, 1024, 1024), 0);
    REFUSED(srx_available(old), 0);
    /* and a read that is refused leaves nothing of the one before it */
    port = srx_open("sim:loopback:last", 9600);
    step(port, 0);
    CHECK(put(port, "last") == 1);
    step(port, 10);
    CHECK(srx_read(port, 0) == 4);
    CHECK(text_is(srx_name(port), "sim:loopback:last"));
    REFUSED(srx_read(old, 0), 0);
    CHECK(srx_bytes_length() == 0);
    REFUSED(srx_read_text(old), 0);
    CHECK(text_is(srx_text(), "") && srx_text_size() == 0);
    CHECK(text_is(srx_name(port), "sim:loopback:last"));
    REFUSED(srx_read_line(old, 0), 0);
    CHECK(text_is(srx_text(), "") && srx_text_size() == 0);
    srx_close(port);
    REFUSED(srx_set_line_ending(old, (const unsigned char *)"\n", 1), 0);
    REFUSED(srx_line_count(old), 0);
    REFUSED(srx_read_line(old, 0), 0);
    REFUSED(srx_read_line(old, 1), 0);
    REFUSED(srx_discard(old, 3), 0);
    REFUSED(put(old, "x"), 0);
    REFUSED(srx_write_pending(old), 0);
    REFUSED(srx_set_signal(old, 1, 1), 0);
    REFUSED(srx_send_break(old, 10), 0);
    REFUSED(srx_signals(old), -1);
    REFUSED(srx_event_count(old), 0);
    REFUSED(srx_event_next(old), 0);
    REFUSED(srx_event_kind(old), 0);
    REFUSED(srx_event_value(old), 0);
    REFUSED(srx_event_time(old), 0.0);
    REFUSED(srx_events_dropped(old), 0.0);
    REFUSED(srx_status(old, 0), -1.0);
    CHECK(text_is(srx_lost_reason(old), ""));
    REFUSED(srx_sim_step(old, 1), 0);
    REFUSED(srx_sim_inject(old, 1, 0), 0);

    /* what went wrong is what went wrong in the last call: every one that
     * works leaves no error behind it */
    #define CLEARS(call) do { REFUSED(srx_open("", 9600), 0); (void)(call); CHECK(text_is(srx_last_error(), "")); } while (0)
    port = srx_open("sim:loopback", 9600);
    CLEARS(srx_ports_text());
    CLEARS(srx_ports_find("x"));
    CLEARS(srx_ports_changed());
    CLEARS(srx_sim_ports_text());
    CLEARS(srx_port_known("sim:board"));
    CLEARS(srx_port_info("sim:board", 1));
    CLEARS(srx_open_text());
    CLEARS(srx_is_valid(port));
    CLEARS(srx_is_valid(old));
    CLEARS(srx_name(port));
    CLEARS(srx_set_baud(port, 9600));
    CLEARS(srx_set_format(port, 8, SXP_NONE, 1));
    CLEARS(srx_set_flow(port, SXF_NONE));
    CLEARS(srx_setting(port, 0));
    CLEARS(srx_set_buffers(port, 1024, 1024));
    CLEARS(srx_available(port));
    CLEARS(srx_read(port, 0));
    CLEARS(srx_read_text(port));
    CLEARS(srx_set_line_ending(port, (const unsigned char *)"\n", 1));
    CLEARS(srx_line_count(port));
    CLEARS(srx_read_line(port, 0));
    CLEARS(srx_discard(port, 3));
    CLEARS(put(port, "x"));
    CLEARS(srx_write_pending(port));
    CLEARS(srx_set_signal(port, 1, 1));
    CLEARS(srx_send_break(port, 10));
    CLEARS(srx_signals(port));
    CLEARS(srx_event_count(port));
    CLEARS(srx_event_next(port));
    CLEARS(srx_event_kind(port));
    CLEARS(srx_event_value(port));
    CLEARS(srx_event_time(port));
    CLEARS(srx_events_dropped(port));
    CLEARS(srx_status(port, 0));
    CLEARS(srx_lost_reason(port));
    CLEARS(srx_sim_step(port, 1));
    CLEARS(srx_sim_inject(port, 1, 0));
    CLEARS(srx_close(port));
    CLEARS(srx_close(old));
    CLEARS(srx_close_all());
    #undef CLEARS

    /* the same slot opened again is another handle, and the old one stays dead */
    port = srx_open("sim:loopback", 9600);
    CHECK(port > 0);
    CHECK(port != old);
    CHECK((port & 0xff) == (old & 0xff));
    CHECK(srx_is_valid(old) == 0);
    CHECK(srx_available(port) == 0); /* and nothing of the last port is in it */
    CHECK(srx_write_pending(port) == 0);
    CHECK(srx_event_count(port) == 3); /* only its own lines coming on */
    srx_close(port);

    /* sixty-four at once, and not one more */
    for (i = 0; i < 64; i++) {
        snprintf(name, sizeof name, "sim:loopback:%d", i);
        ports[i] = srx_open(name, 9600);
        CHECK(ports[i] > 0);
    }
    CHECK(srx_open_count() == 64);
    REFUSED(srx_open("sim:loopback:one-more", 9600), 0);
    CHECK(error_has("too many ports"));
    text = srx_open_text();
    lines = 1;
    for (i = 0; text[i]; i++) lines += text[i] == '\n';
    CHECK(lines == 64);
    snprintf(name, sizeof name, "%d,sim:loopback:0\n", ports[0]);
    CHECK(strncmp(text, name, strlen(name)) == 0);
    CHECK(srx_close_all() == 64);
    CHECK(srx_open_count() == 0);
    CHECK(srx_close_all() == 0);
    for (i = 0; i < 64; i++) CHECK(srx_is_valid(ports[i]) == 0);
}

/* ------------------------------------------------------------------------- */
/* the system's own ports                                                     */
/* ------------------------------------------------------------------------- */

/* Whether a detail of a port says whose device it is. What this test prints
 * gets sent to other people when something fails, so a serial number, and
 * the name and the address of a Bluetooth device, are told by their length. */
static int tells_whose(const char *transport, int detail)
{
    if (detail == 4) return 1;
    return strcmp(transport, "bluetooth") == 0 && (detail == 1 || detail == 3 || detail == 8);
}

static void test_listing(void)
{
    static const char *const what[9] = {"name",     "description", "manufacturer", "product", "serial number",
                                        "vendor",   "product id",  "transport",    "location"};
    char names[8192];
    char *name, *end;
    const char *text;
    int count = 0, i;

    CHECK(srx_ports_changed() == 0 || srx_ports_changed() == 1);
    text = srx_ports_text();
    CHECK(text != NULL);
    if (srx_text_length(srx_last_error()) > 0) {
        printf("NOTE listing: the system could not list its ports: %s\n", srx_last_error());
        return;
    }
    CHECK(srx_ports_changed() == 0); /* nothing was plugged in since the line above */
    snprintf(names, sizeof names, "%s", text);
    CHECK(text_is(srx_ports_find("no port has this in its name or description"), ""));
    for (name = names; *name; name = end) {
        char line[1200], transport[32];
        size_t at = 0;
        end = strchr(name, '\n');
        if (end != NULL) *end++ = 0;
        else end = name + strlen(name);
        count++;
        CHECK(srx_port_known(name) == 1);
        CHECK(text_is(srx_port_info(name, 0), name));
        CHECK(strstr(srx_ports_find(name), name) != NULL);
        line[0] = 0;
        snprintf(transport, sizeof transport, "%s", srx_port_info(name, 7));
        for (i = 1; i < 9; i++) {
            const char *value = srx_port_info(name, i);
            if (value[0] == 0 || at >= sizeof line - 300) continue;
            if (tells_whose(transport, i))
                at += (size_t)snprintf(line + at, sizeof line - at, "%s%s=(%d characters)", at ? ", " : "", what[i],
                                       srx_text_length(value));
            else at += (size_t)snprintf(line + at, sizeof line - at, "%s%s=%.200s", at ? ", " : "", what[i], value);
        }
        printf("NOTE listing: %s (%s)\n", name, line);
    }
    if (count == 0) printf("NOTE listing: this machine has no serial ports to list\n");
    /* every port is found by nothing at all, in the same order */
    snprintf(names, sizeof names, "%s", srx_ports_text());
    CHECK(text_is(srx_ports_find(""), names));
    CHECK(text_is(srx_ports_find(NULL), names));
    /* a name that is no port of the machine */
    REFUSED(srx_port_known("serialxt-no-such-port"), 0);
    CHECK(text_is(srx_port_info("serialxt-no-such-port", 1), ""));
    CHECK(srx_text_length(srx_last_error()) > 0);
    REFUSED(srx_open("serialxt-no-such-port", 9600), 0);
    printf("NOTE listing: no such port is refused with: %s\n", srx_last_error());
    CHECK(srx_open_count() == 0);
}

/* Waits until the port has at least `count` bytes, or `ms` pass. */
static int wait_available(int port, int count, int ms)
{
    double deadline = now_ms() + ms;
    while (srx_available(port) < count && now_ms() < deadline) sleep_ms(2);
    return srx_available(port) >= count;
}

static int wait_event(int port, int kind, int ms)
{
    double deadline = now_ms() + ms;
    for (;;) {
        while (srx_event_next(port)) {
            if (srx_event_kind(port) == kind) return 1;
        }
        if (now_ms() >= deadline) return 0;
        sleep_ms(2);
    }
}

/* Whether turning `signal` off at one port turns the line `bit` off at the
 * other, within half a second. A line that is on and stays on is not the
 * pair's: a plug can be wired back on itself, and an emulated port holds its
 * lines on. If it stays, the signal is turned on again. */
static int line_falls(int from, int signal, int to, int bit)
{
    double deadline;
    if ((srx_signals(to) & bit) == 0 || srx_set_signal(from, signal, 0) != 1) return 0;
    deadline = now_ms() + 500;
    while ((srx_signals(to) & bit) != 0 && now_ms() < deadline) sleep_ms(5);
    if ((srx_signals(to) & bit) == 0) return 1;
    CHECK(srx_set_signal(from, signal, 1) == 1);
    return 0;
}

/* All of `sent`, which went out at `from`, arrives at `to`, each byte in its
 * place, within `ms`. Where it does not, what was wrong is printed. */
static void arrives_whole(const char *what, int from, int to, const unsigned char *sent, int count, int ms)
{
    double deadline = now_ms() + ms;
    int total = 0, wrong = -1, got, at;
    while (total < count && now_ms() < deadline) {
        got = srx_read(to, 0);
        for (at = total; at < total + got && wrong < 0; at++) {
            if (at >= count || srx_bytes()[at - total] != sent[at]) wrong = at;
        }
        total += got;
        if (got == 0) sleep_ms(2);
    }
    CHECK(total == count);
    CHECK(wrong < 0);
    if (total != count || wrong >= 0) {
        printf("NOTE %s: %s was sent %d bytes and gave %d; ", what, srx_name(to), count, total);
        if (wrong < 0) printf("each of those was in its place");
        else printf("byte %d was the first that was not in its place", wrong);
        printf("; the sender still had %d, and the reader counts %.0f lost\n", srx_write_pending(from), srx_status(to, 5));
    }
}

/* What two open ports do that are each other's far end; or one that is its
 * own, which is then both `a` and `b`. What every such pair does is CHECKed.
 * What only a pair with handshake lines does is CHECKed when the line is
 * seen to be carried, and NOTEd when it is not. */
static void test_joined(const char *what, int a, int b)
{
    static unsigned char stream[16 * 4096];
    unsigned char block[4096];
    double deadline;
    int i, got, at, ok;

    /* 64 KiB each way at once, every byte checked. The bytes do not repeat
     * from one page to the next, so where some are missing can be said. */
    for (i = 0; i < (int)sizeof stream; i++) stream[i] = (unsigned char)((i * 7 + 3) ^ (i >> 8));
    for (i = 0; i < 16; i++) {
        CHECK(srx_write(a, stream + i * 4096, 4096) == 1);
        if (b != a) CHECK(srx_write(b, stream + i * 4096, 4096) == 1);
    }
    if (b != a) arrives_whole(what, b, a, stream, (int)sizeof stream, 60000);
    arrives_whole(what, a, b, stream, (int)sizeof stream, 60000);
    CHECK(srx_status(a, 2) >= 16.0 * 4096.0);
    CHECK(srx_status(a, 5) == 0.0 && srx_status(b, 5) == 0.0); /* nothing was lost */

    /* another speed at both ends, and bytes still cross */
    CHECK(srx_set_baud(a, 57600) == 1);
    CHECK(srx_set_baud(b, 57600) == 1);
    CHECK(srx_setting(a, 0) == 57600);
    CHECK(put(a, "at another speed\n") == 1);
    CHECK(wait_available(b, 17, 5000));
    LINE(b, "at another speed");
    REFUSED(srx_set_baud(a, 0), 0);
    CHECK(srx_setting(a, 0) == 57600);
    CHECK(srx_set_baud(a, 115200) == 1);
    CHECK(srx_set_baud(b, 115200) == 1);

    /* what arrived and is not wanted */
    CHECK(put(a, "unwanted") == 1);
    CHECK(wait_available(b, 8, 5000));
    CHECK(srx_discard(b, 1) == 1);
    CHECK(srx_available(b) == 0);

    /* a small buffer at one end: it fills and says so, the rest wait in
     * the system, and every byte arrives in its place once there is room */
    for (i = 0; i < (int)sizeof block; i++) block[i] = (unsigned char)(i * 7 + 3);
    CHECK(srx_set_buffers(b, 1024, 1024 * 1024) == 1);
    drop_events(b);
    CHECK(srx_write(a, block, 3000) == 1);
    CHECK(wait_event(b, EVT_FULL, 5000));
    CHECK(srx_available(b) == 1024);
    got = at = 0;
    ok = 1;
    deadline = now_ms() + 10000;
    while (got < 3000 && now_ms() < deadline) {
        int n = srx_read(b, 0), k;
        for (k = 0; k < n; k++) {
            if (srx_bytes()[k] != block[at++]) ok = 0;
        }
        got += n;
        if (n == 0) sleep_ms(1);
    }
    CHECK(got == 3000);
    CHECK(ok);
    CHECK(srx_set_buffers(b, 1024 * 1024, 1024 * 1024) == 1);

    /* a break: sent and ended here; heard there only where a UART is */
    drop_events(b);
    if (srx_send_break(a, 30) == 1) {
        CHECK((srx_signals(a) & LINE_BREAK) != 0);
        deadline = now_ms() + 5000;
        while ((srx_signals(a) & LINE_BREAK) != 0 && now_ms() < deadline) sleep_ms(5);
        CHECK((srx_signals(a) & LINE_BREAK) == 0);
        if (wait_event(b, EVT_BREAK, 300)) printf("NOTE %s: a 30 millisecond break was sent, and heard at the other end\n", what);
        else printf("NOTE %s: a 30 millisecond break was sent; this pair does not carry one to the other end\n", what);
        sleep_ms(40);
        CHECK(srx_discard(b, 1) == 1); /* a UART reads a break as a zero byte */
    } else {
        printf("NOTE %s: a break was refused: %s\n", what, srx_last_error());
        CHECK(srx_text_length(srx_last_error()) > 0);
    }

    /* the handshake lines, where the pair has them */
    drop_events(b);
    if (line_falls(a, 1, b, LINE_DSR)) {
        CHECK(wait_event(b, EVT_DSR, 2000));
        CHECK(srx_set_signal(a, 1, 1) == 1);
        deadline = now_ms() + 2000;
        while ((srx_signals(b) & LINE_DSR) == 0 && now_ms() < deadline) sleep_ms(5);
        CHECK((srx_signals(b) & LINE_DSR) != 0);
        CHECK(wait_event(b, EVT_DSR, 2000));
        printf("NOTE %s: DTR at one end moved DSR at the other\n", what);
    } else {
        printf("NOTE %s: this pair does not carry DTR to DSR\n", what);
    }
    if (line_falls(a, 2, b, LINE_CTS)) {
        CHECK(srx_set_signal(a, 2, 1) == 1);
        deadline = now_ms() + 2000;
        while ((srx_signals(b) & LINE_CTS) == 0 && now_ms() < deadline) sleep_ms(5);
        CHECK((srx_signals(b) & LINE_CTS) != 0);
        printf("NOTE %s: RTS at one end moved CTS at the other\n", what);
    } else {
        printf("NOTE %s: this pair does not carry RTS to CTS\n", what);
    }
    sleep_ms(40);
    CHECK(srx_discard(a, 1) == 1);
    CHECK(srx_discard(b, 1) == 1);
}

/* Two real ports joined end to end (SERIALXT_TEST_PORT and _PEER): a
 * null-modem cable, a com0com pair, two pseudo terminals joined by socat. */
static void test_pair(const char *name, const char *peer_name)
{
    unsigned char block[2048];
    int a, b, i;

    a = srx_open(name, 115200);
    CHECK(a > 0);
    if (a <= 0) {
        printf("NOTE pair: %s was not opened: %s\n", name, srx_last_error());
        return;
    }
    b = srx_open(peer_name, 115200);
    CHECK(b > 0);
    if (b <= 0) {
        printf("NOTE pair: %s was not opened: %s\n", peer_name, srx_last_error());
        srx_close(a);
        return;
    }
    CHECK(srx_setting(a, 5) == 0);
    CHECK(srx_status(a, 0) == 1.0);
    REFUSED(srx_open(name, 9600), 0);
    CHECK(error_has("already open here"));
    /* an adapter may say a byte or two as it wakes: not this test's */
    sleep_ms(60);
    CHECK(srx_discard(a, 1) == 1);
    CHECK(srx_discard(b, 1) == 1);
    printf("NOTE pair: %s lines %d, %s lines %d\n", srx_name(a), srx_signals(a), peer_name, srx_signals(b));
    CHECK(put(a, "over the cable\n") == 1);
    CHECK(wait_available(b, 15, 5000));
    LINE(b, "over the cable");
    CHECK(put(b, "and back\n") == 1);
    CHECK(wait_available(a, 9, 5000));
    LINE(a, "and back");
    CHECK(wait_event(a, EVT_SENT, 5000));
    CHECK(srx_write_pending(a) == 0);
    test_joined("pair", a, b);

    /* written, then closed at once: the bytes still go, and the name can
     * be opened again straight away */
    for (i = 0; i < (int)sizeof block; i++) block[i] = (unsigned char)(i * 7 + 3);
    CHECK(srx_write(a, block, 2048) == 1);
    srx_close(a);
    CHECK(srx_is_valid(a) == 0);
    CHECK(wait_available(b, 2048, 5000));
    CHECK(srx_read(b, 0) == 2048);
    CHECK(memcmp(srx_bytes(), block, 2048) == 0);
    for (i = 0; i < 12; i++) {
        a = srx_open(name, 115200);
        CHECK(a > 0);
        if (a <= 0) printf("NOTE pair: opening %s again was refused: %s\n", name, srx_last_error());
        if (i < 11) srx_close(a);
    }
    sleep_ms(60);
    srx_discard(a, 1);
    srx_discard(b, 1);
    CHECK(put(a, "again\n") == 1);
    CHECK(wait_available(b, 6, 5000));
    LINE(b, "again");
    CHECK(srx_close_all() == 2);
    CHECK(srx_open_count() == 0);
}

/* Asks the driver to join an open port's output to its input inside the chip
 * or, for 0, to part them again. A 16550 can do that, to be tested by: what
 * it sends it hears, its DTR is its DSR and its RTS its CTS, and NOTHING
 * LEAVES the port. The library has no call for it and a port opens once, so
 * the driver is asked through the library's own handle of the port, which is
 * looked for among this process's. 0 if there is no asking or nothing came
 * of it; 1 says no more than that the driver did not refuse, for some take
 * the request and have no such chip. */
#if defined(_WIN32)
static DWORD modem_control(HANDLE h, DWORD request, DWORD *bits)
{
    OVERLAPPED call;
    DWORD got = 0, error = 0;
    memset(&call, 0, sizeof call);
    call.hEvent = CreateEventW(NULL, TRUE, FALSE, NULL);
    if (!DeviceIoControl(h, request, bits, sizeof *bits, bits, sizeof *bits, &got, &call)) error = GetLastError();
    if (error == ERROR_IO_PENDING) error = GetOverlappedResult(h, &call, &got, TRUE) ? 0 : GetLastError();
    CloseHandle(call.hEvent);
    return error;
}

static int join_in_chip(int port, int on)
{
    /* these are ntddser.h's, which not every compiler's folders have */
    const DWORD get = CTL_CODE(FILE_DEVICE_SERIAL_PORT, 37, METHOD_BUFFERED, FILE_ANY_ACCESS); /* ..._GET_MODEM_CONTROL */
    const DWORD set = CTL_CODE(FILE_DEVICE_SERIAL_PORT, 38, METHOD_BUFFERED, FILE_ANY_ACCESS); /* ..._SET_MODEM_CONTROL */
    const DWORD loop = 0x10;                                                                   /* SERIAL_IOC_MCR_LOOP */
    HANDLE h = NULL;
    DWORD bits = 0, error;
    DCB dcb;
    uintptr_t at;
    for (at = 4; at < 0x10000 && h == NULL; at += 4) {
        memset(&dcb, 0, sizeof dcb);
        dcb.DCBlength = sizeof dcb;
        if (GetFileType((HANDLE)at) == FILE_TYPE_CHAR && GetCommState((HANDLE)at, &dcb)) h = (HANDLE)at;
    }
    if (h == NULL) {
        printf("NOTE echo: %s is open, and no handle of this process is a serial port's\n", srx_name(port));
        return 0;
    }
    error = modem_control(h, get, &bits);
    if (error == 0) {
        bits = on ? bits | loop : bits & ~loop;
        error = modem_control(h, set, &bits);
    }
    if (error == 0) error = modem_control(h, get, &bits);
    if (error != 0) {
        printf("NOTE echo: the driver of %s refused (Windows error %lu)\n", srx_name(port), (unsigned long)error);
        return 0;
    }
    /* GitHub's Windows machines have such a port: nothing it sends comes back */
    if (on && (bits & loop) == 0) {
        printf("NOTE echo: the driver of %s took the request, and the chip did not keep it\n", srx_name(port));
        return 0;
    }
    return 1;
}
#elif defined(__linux__)
    #ifndef TIOCM_LOOP
        #define TIOCM_LOOP 0x8000 /* <linux/termios.h>'s, which <termios.h> does not go together with */
    #endif
static int join_in_chip(int port, int on)
{
    struct stat want, have;
    int fd, bits = TIOCM_LOOP;
    if (stat(srx_name(port), &want) != 0) return 0;
    for (fd = 3; fd < 1024; fd++) {
        if (fstat(fd, &have) != 0 || !S_ISCHR(have.st_mode) || have.st_rdev != want.st_rdev) continue;
        if (ioctl(fd, on ? TIOCMBIS : TIOCMBIC, &bits) == 0) return 1;
        printf("NOTE echo: the driver of %s refused (%s)\n", srx_name(port), strerror(errno));
        return 0;
    }
    printf("NOTE echo: %s is open, and no file of this process is it\n", srx_name(port));
    return 0;
}
#else
static int join_in_chip(int port, int on)
{
    (void)on;
    printf("NOTE echo: this system has no way to ask the driver of %s\n", srx_name(port));
    return 0;
}
#endif

/* A write that nobody reads, with the port's RTS wired to its own CTS and
 * hardware flow control on. Everything on the way fills up, the library's
 * buffer and then the driver's; the driver lowers RTS, so CTS falls, and the
 * same driver stops sending, with the rest still to go. Then it is read, RTS
 * comes up, and the rest follows, each byte in its place. */
static void test_held_off(int port)
{
#if defined(_WIN32)
    enum { WRITTEN = 90000 }; /* the driver holds 65536: what serial_win.c asks of it */
#else
    enum { WRITTEN = 20000 }; /* the kernel lowers RTS when its 4096 are full */
#endif
    static unsigned char sent[WRITTEN];
    double deadline;
    int i, left, before;
    for (i = 0; i < WRITTEN; i++) sent[i] = (unsigned char)((i * 11 + 5) ^ (i >> 8));
    CHECK(srx_set_buffers(port, 1024, 1024 * 1024) == 1);
    CHECK(srx_set_flow(port, SXF_HARDWARE) == 1);
    drop_events(port);
    CHECK(srx_write(port, sent, WRITTEN) == 1);
    /* until none has gone for half a second, or all have */
    deadline = now_ms() + 30000;
    left = WRITTEN;
    do {
        before = left;
        sleep_ms(500);
        left = srx_write_pending(port);
    } while (left > 0 && left != before && now_ms() < deadline);
    if (left > 0) {
        printf("NOTE echo: with hardware flow control and nobody reading, it stopped with %d of %d bytes to go\n", left, WRITTEN);
        CHECK((srx_signals(port) & LINE_CTS) == 0);
        CHECK(srx_set_buffers(port, 1024 * 1024, 1024 * 1024) == 1);
        arrives_whole("echo", port, port, sent, WRITTEN, 30000);
        CHECK(srx_status(port, 5) == 0.0); /* nothing was lost */
        CHECK((srx_signals(port) & LINE_CTS) != 0);
    } else {
        printf("NOTE echo: with hardware flow control and nobody reading, it sent all %d bytes: this driver does not see its own CTS\n",
               WRITTEN);
        CHECK(srx_set_buffers(port, 1024 * 1024, 1024 * 1024) == 1);
    }
    CHECK(srx_set_flow(port, SXF_NONE) == 1);
    sleep_ms(60);
    CHECK(srx_discard(port, 1) == 1);
}

/* One port that hears itself (SERIALXT_TEST_ECHO beside SERIALXT_TEST_PORT),
 * and so is a pair: through a `wire` between its two data pins, which
 * somebody has put there, or inside its `chip`, which this asks for. Nothing
 * is written before the lines have shown that the chip does it: until then,
 * whatever is at the far end is not this test's to talk to. */
static void test_echo(const char *name, const char *how)
{
    static const int SPEED[] = {1200, 9600, 38400, 250000, 921600};
    static unsigned char block[4096];
    const int chip = strcmp(how, "chip") == 0;
    double began;
    int port, i, count;

    CHECK(chip || strcmp(how, "wire") == 0);
    port = srx_open(name, 115200);
    CHECK(port > 0);
    if (port <= 0) {
        printf("NOTE echo: %s was not opened: %s\n", name, srx_last_error());
        return;
    }
    sleep_ms(60);
    printf("NOTE echo: %s lines %d\n", srx_name(port), srx_signals(port));
    if (chip) {
        if (!join_in_chip(port, 1)) {
            srx_close(port);
            return;
        }
        sleep_ms(60);
        printf("NOTE echo: %s lines %d, joined to itself\n", srx_name(port), srx_signals(port));
        if (!line_falls(port, 1, port, LINE_DSR)) {
            printf("NOTE echo: the driver of %s took the request, and the port does not hear itself: nothing was sent\n", srx_name(port));
            join_in_chip(port, 0);
            srx_close(port);
            return;
        }
        CHECK(srx_set_signal(port, 1, 1) == 1);
    }
    CHECK(srx_discard(port, 1) == 1);

    CHECK(put(port, "to itself\n") == 1);
    if (!wait_available(port, 10, 5000)) {
        CHECK(!"what was sent did not come back");
        printf("NOTE echo: of 10 bytes sent %d came back%s\n", srx_available(port), chip ? "" : ": does a wire join TX and RX?");
        if (chip) join_in_chip(port, 0);
        srx_close(port);
        return;
    }
    LINE(port, "to itself");
    CHECK(wait_event(port, EVT_SENT, 5000));
    CHECK(srx_write_pending(port) == 0);
    /* byte by byte, each sent when the last has come: whether the port's
     * thread is woken by a byte, or only finds it at its next look */
    began = now_ms();
    for (i = 0; i < 100; i++) {
        block[0] = (unsigned char)(i + 1);
        if (srx_write(port, block, 1) != 1 || !wait_available(port, 1, 5000)) break;
        if (srx_read(port, 0) != 1 || srx_bytes()[0] != block[0]) break;
    }
    CHECK(i == 100);
    printf("NOTE echo: %d bytes, each sent when the last had come: %.1f ms each\n", i, (now_ms() - began) / 100);

    test_joined("echo", port, port);

    /* half a second's bytes at each speed the port takes, and how long they
     * were on their way (an emulated port may not keep to a speed) */
    for (i = 0; i < (int)sizeof block; i++) block[i] = (unsigned char)(i * 13 + 1);
    for (i = 0; i < (int)(sizeof SPEED / sizeof SPEED[0]); i++) {
        if (srx_set_baud(port, SPEED[i]) != 1) {
            printf("NOTE echo: %d baud was refused: %s\n", SPEED[i], srx_last_error());
            continue;
        }
        count = SPEED[i] / 20 < (int)sizeof block ? SPEED[i] / 20 : (int)sizeof block;
        began = now_ms();
        CHECK(srx_write(port, block, count) == 1);
        arrives_whole("echo", port, port, block, count, 10000);
        printf("NOTE echo: %d bytes at %d baud came back in %.0f ms (the line needs %.0f)\n", count, SPEED[i], now_ms() - began,
               count * 10000.0 / SPEED[i]);
    }
    CHECK(srx_set_baud(port, 115200) == 1);

    /* another shape of a byte */
    if (srx_set_format(port, 7, SXP_EVEN, 1) == 1) {
        CHECK(put(port, "seven bits and even parity\n") == 1);
        CHECK(wait_available(port, 27, 5000));
        LINE(port, "seven bits and even parity");
        CHECK(srx_set_format(port, 8, SXP_NONE, 1) == 1);
    } else {
        printf("NOTE echo: 7E1 was refused: %s\n", srx_last_error());
    }

    if (chip) {
        test_held_off(port);
        CHECK(join_in_chip(port, 0) == 1);
    }
    CHECK(srx_status(port, 0) == 1.0);
    srx_close(port);
    CHECK(srx_is_valid(port) == 0);
    CHECK(srx_open_count() == 0);
}

/* One port that may be written to, whoever is or is not at its far end
 * (SERIALXT_TEST_SEND beside SERIALXT_TEST_PORT): the half of a port that
 * sends. Where the far end's CTS is off, hardware flow control has the
 * driver hold everything back, and what is asked of a write that a driver
 * has and does not end is tried first: that it is thrown away, that the next
 * one is taken, and that the port closes and opens again. Then bytes go:
 * counted, "sent" said once, thrown away on their way, around a break, and
 * left to go by a port that is closed at once. */
static void test_send(const char *name)
{
    static unsigned char stream[16 * 4096];
    double began, sent, deadline;
    int port, i, left;

    port = srx_open(name, 115200);
    CHECK(port > 0);
    if (port <= 0) {
        printf("NOTE send: %s was not opened: %s\n", name, srx_last_error());
        return;
    }
    for (i = 0; i < (int)sizeof stream; i++) stream[i] = (unsigned char)((i * 7 + 3) ^ (i >> 8));
    sleep_ms(60);
    printf("NOTE send: %s lines %d\n", srx_name(port), srx_signals(port));

    if ((srx_signals(port) & LINE_CTS) == 0) {
        CHECK(srx_set_flow(port, SXF_HARDWARE) == 1);
        drop_events(port);
        CHECK(srx_write(port, stream, 10000) == 1);
        sleep_ms(400);
        left = srx_write_pending(port);
        if (left == 10000) {
            CHECK(srx_status(port, 2) == 0.0);
            CHECK(!wait_event(port, EVT_SENT, 0));
            began = now_ms();
            CHECK(srx_discard(port, 2) == 1);
            while (srx_write_pending(port) > 0 && now_ms() - began < 2000) sleep_ms(2);
            CHECK(srx_write_pending(port) == 0);
            sleep_ms(60);
            CHECK(srx_status(port, 0) == 1.0);
            CHECK(srx_status(port, 2) == 0.0);
            CHECK(srx_write(port, stream, 100) == 1);
            sleep_ms(100);
            CHECK(srx_write_pending(port) == 100);
            /* it has a second to go, and does not */
            began = now_ms();
            srx_close(port);
            began = now_ms() - began;
            CHECK(began > 800 && began < 5000);
            printf("NOTE send: 10000 bytes were held back with CTS off, and thrown away; closed with 100 more waiting in %.0f ms\n", began);
            port = srx_open(name, 115200);
            CHECK(port > 0);
            if (port <= 0) return;
        } else {
            printf("NOTE send: with CTS off and hardware flow control %d of 10000 bytes waited\n", left);
            CHECK(srx_discard(port, 2) == 1);
            CHECK(srx_set_flow(port, SXF_NONE) == 1);
        }
    } else {
        printf("NOTE send: CTS is on, so nothing holds bytes back\n");
    }

    /* 64 KiB: every one of them counted, and "sent" said once, at the end.
     * In ONE write: "sent" is said when all that was written has gone, and
     * between two writes a fast port and a busy machine make that true */
    drop_events(port);
    sent = srx_status(port, 2);
    began = now_ms();
    CHECK(srx_write(port, stream, (int)sizeof stream) == 1);
    CHECK(wait_event(port, EVT_SENT, 30000));
    printf("NOTE send: 65536 bytes went in %.0f ms (the line needs 5689)\n", now_ms() - began);
    CHECK(srx_write_pending(port) == 0);
    CHECK(srx_status(port, 2) - sent == 65536.0);
    CHECK(!wait_event(port, EVT_SENT, 100));

    /* thrown away on their way, and the port goes on */
    sent = srx_status(port, 2);
    CHECK(srx_write(port, stream, (int)sizeof stream) == 1);
    sleep_ms(50);
    CHECK(srx_discard(port, 2) == 1);
    deadline = now_ms() + 2000;
    while (srx_write_pending(port) > 0 && now_ms() < deadline) sleep_ms(2);
    CHECK(srx_write_pending(port) == 0);
    printf("NOTE send: of 65536 bytes thrown away after 50 ms %.0f had gone\n", srx_status(port, 2) - sent);
    CHECK(srx_status(port, 2) - sent <= 65536.0);
    drop_events(port);
    CHECK(put(port, "and on\n") == 1);
    CHECK(wait_event(port, EVT_SENT, 5000));

    /* bytes, a break in its turn, bytes */
    sent = srx_status(port, 2);
    CHECK(srx_write(port, stream, 1000) == 1);
    if (srx_send_break(port, 30) == 1) {
        CHECK((srx_signals(port) & LINE_BREAK) != 0);
        CHECK(put(port, "after it\n") == 1);
        deadline = now_ms() + 5000;
        while ((srx_signals(port) & LINE_BREAK) != 0 && now_ms() < deadline) sleep_ms(2);
        CHECK((srx_signals(port) & LINE_BREAK) == 0);
        while (srx_write_pending(port) > 0 && now_ms() < deadline) sleep_ms(2);
        CHECK(srx_status(port, 2) - sent == 1009.0);
        printf("NOTE send: a break took its turn between 1000 bytes and 9\n");
    } else {
        printf("NOTE send: a break was refused: %s\n", srx_last_error());
    }

    /* closed at once: they go first, and the port opens again */
    CHECK(srx_write(port, stream, 2048) == 1);
    srx_close(port);
    CHECK(srx_is_valid(port) == 0);
    port = srx_open(name, 115200);
    CHECK(port > 0);
    srx_close(port);
    CHECK(srx_open_count() == 0);
}

/* A port that is taken away while it is open (SERIALXT_TEST_UNPLUG beside
 * SERIALXT_TEST_PORT): a USB adapter pulled out by hand, or, where a test
 * script made the port, the program behind it ended. The port must say so
 * once, with a reason, and then refuse. */
static void test_unplug(const char *name)
{
    int port = srx_open(name, 115200);
    CHECK(port > 0);
    if (port <= 0) {
        printf("NOTE unplug: %s was not opened: %s\n", name, srx_last_error());
        return;
    }
    drop_events(port);
    printf("NOTE unplug: %s is open; take it away now\n", srx_name(port));
    fflush(stdout);
    CHECK(wait_event(port, EVT_LOST, 30000));
    CHECK(srx_status(port, 0) == 0.0);
    CHECK(srx_text_length(srx_lost_reason(port)) > 0);
    printf("NOTE unplug: the port said: %s\n", srx_lost_reason(port));
    REFUSED(put(port, "anyone?"), 0);
    CHECK(error_has("the port is gone"));
    sleep_ms(80);
    NO_EVENTS(port); /* told once */
    srx_close(port);
    CHECK(srx_is_valid(port) == 0);
    CHECK(srx_open_count() == 0);
}

#if !defined(_WIN32)

/* A pseudo terminal: the kernel's tty code with this test at its far end.
 * Returns the far end (non-blocking) and the name of the end to open. */
static int pty_make(char *name, size_t size)
{
    int far_end = posix_openpt(O_RDWR | O_NOCTTY);
    const char *slave;
    if (far_end < 0) return -1;
    if (grantpt(far_end) != 0 || unlockpt(far_end) != 0 || (slave = ptsname(far_end)) == NULL) {
        close(far_end);
        return -1;
    }
    snprintf(name, size, "%s", slave);
    fcntl(far_end, F_SETFL, fcntl(far_end, F_GETFL) | O_NONBLOCK);
    return far_end;
}

/* Reads up to `count` bytes from the far end, waiting at most `ms`. */
static int far_read(int far_end, unsigned char *into, int count, int ms)
{
    double deadline = now_ms() + ms;
    int got = 0;
    while (got < count) {
        ssize_t n = read(far_end, into + got, (size_t)(count - got));
        if (n > 0) {
            got += (int)n;
            continue;
        }
        if (now_ms() >= deadline) break;
        sleep_ms(1);
    }
    return got;
}

static int far_write(int far_end, const unsigned char *bytes, int count, int ms)
{
    double deadline = now_ms() + ms;
    int put_so_far = 0;
    while (put_so_far < count) {
        ssize_t n = write(far_end, bytes + put_so_far, (size_t)(count - put_so_far));
        if (n > 0) {
            put_so_far += (int)n;
            continue;
        }
        if (now_ms() >= deadline) break;
        sleep_ms(1);
    }
    return put_so_far;
}

/* A reader at the far end that takes whatever comes, on a thread of its
 * own: what a device does. (On macOS a pseudo terminal keeps what was
 * written to it only until its writer closes, so a close that sends its
 * last bytes needs somebody reading them.) */
typedef struct {
    pthread_t thread;
    pthread_mutex_t lock;
    int far_end;
    int stop;
    int count;
    unsigned char got[4096];
} sink;

static void *sink_run(void *arg)
{
    sink *s = (sink *)arg;
    for (;;) {
        unsigned char some[256];
        ssize_t n = read(s->far_end, some, sizeof some);
        int stop;
        pthread_mutex_lock(&s->lock);
        if (n > 0) {
            ssize_t k;
            for (k = 0; k < n && s->count < (int)sizeof s->got; k++) s->got[s->count++] = some[k];
        }
        stop = s->stop;
        pthread_mutex_unlock(&s->lock);
        if (n > 0) continue; /* take all there is before going */
        if (stop) break;
        sleep_ms(1);
    }
    return NULL;
}

static void sink_start(sink *s, int far_end)
{
    memset(s, 0, sizeof *s);
    pthread_mutex_init(&s->lock, NULL);
    s->far_end = far_end;
    pthread_create(&s->thread, NULL, sink_run, s);
}

static int sink_wait(sink *s, int count, int ms)
{
    double deadline = now_ms() + ms;
    int have;
    for (;;) {
        pthread_mutex_lock(&s->lock);
        have = s->count;
        pthread_mutex_unlock(&s->lock);
        if (have >= count || now_ms() >= deadline) return have >= count;
        sleep_ms(1);
    }
}

static void sink_stop(sink *s)
{
    pthread_mutex_lock(&s->lock);
    s->stop = 1;
    pthread_mutex_unlock(&s->lock);
    pthread_join(s->thread, NULL);
    pthread_mutex_destroy(&s->lock);
}

static void test_pty(void)
{
    enum { BIG = 200000 };
    static unsigned char big[BIG], back[BIG];
    static sink reader;
    unsigned char small[64];
    char name[256], other[256];
    double deadline;
    int far_end, port, i, sent, got, at, ok, second, was;

    if (getenv("SERIALXT_TEST_NO_PTY") != NULL) {
        printf("NOTE pty: SERIALXT_TEST_NO_PTY is set, so the system's serial code was not run\n");
        return;
    }
    far_end = pty_make(name, sizeof name);
    CHECK(far_end >= 0);
    if (far_end < 0) {
        printf("NOTE pty: this system gave no pseudo terminal (set SERIALXT_TEST_NO_PTY to pass without one)\n");
        return;
    }

    /* what is not a serial port is refused, by name */
    REFUSED(srx_open("/dev/null", 9600), 0);
    CHECK(error_has("is not a serial port"));
    REFUSED(srx_open("/dev/serialxt-no-such-port", 9600), 0);
    CHECK(error_has("there is no serial port named /dev/serialxt-no-such-port"));
    REFUSED(srx_open("/", 9600), 0);

    port = srx_open(name, 115200);
    CHECK(port > 0);
    if (port <= 0) {
        close(far_end);
        return;
    }
    printf("NOTE pty: opened %s as %s\n", name, srx_name(port));
    CHECK(srx_is_valid(port) == 1);
    CHECK(srx_setting(port, 5) == 0);
    CHECK(srx_setting(port, 0) == 115200);
    CHECK(srx_status(port, 0) == 1.0);
    CHECK(text_is(srx_lost_reason(port), ""));
    REFUSED(srx_sim_step(port, 1), 0);
    CHECK(error_has("real port"));
    REFUSED(srx_sim_inject(port, 1, 0), 0);
    /* the same device under the same name is one port */
    REFUSED(srx_open(name, 9600), 0);
    CHECK(error_has("already open here"));
    /* and it is this program's alone: another opening finds it locked */
    second = open(name, O_RDWR | O_NOCTTY | O_NONBLOCK);
    if (second >= 0) {
        CHECK(flock(second, LOCK_EX | LOCK_NB) != 0);
        close(second);
    } else {
        CHECK(errno == EBUSY);
    }

    /* in: a line from the far end */
    CHECK(far_write(far_end, (const unsigned char *)"hello\r\n", 7, 2000) == 7);
    CHECK(wait_available(port, 7, 5000));
    CHECK(srx_line_count(port) == 1);
    LINE(port, "hello");
    CHECK(srx_status(port, 1) == 7.0);

    /* out: a line to the far end, raw (no newline made into two bytes) */
    CHECK(put(port, "world\n") == 1);
    CHECK(far_read(far_end, small, 6, 5000) == 6);
    CHECK(memcmp(small, "world\n", 6) == 0);
    CHECK(wait_event(port, EVT_SENT, 5000));
    CHECK(srx_write_pending(port) == 0);
    CHECK(srx_status(port, 2) == 6.0);
    /* raw the other way too: every byte value comes in as it was sent */
    for (i = 0; i < 64; i++) small[i] = (unsigned char)(i * 4 + (i & 3));
    small[0] = 0x03; /* would be an interrupt */
    small[1] = 0x11; /* would be XON */
    small[2] = 0x13; /* would be XOFF */
    small[3] = 0x0D; /* would become a line feed */
    small[4] = 0xFF;
    small[5] = 0x00;
    small[6] = 0x04; /* would be end of file */
    small[7] = 0x7F;
    CHECK(far_write(far_end, small, 64, 2000) == 64);
    CHECK(wait_available(port, 64, 5000));
    CHECK(srx_read(port, 0) == 64);
    CHECK(memcmp(srx_bytes(), small, 64) == 0);

    /* 200,000 bytes out through a kernel buffer of a few thousand: the
     * port's thread sends them as the far end takes them */
    for (i = 0; i < BIG; i++) big[i] = (unsigned char)((i * 31 + (i >> 8)) & 0xFF);
    CHECK(srx_write(port, big, BIG) == 1);
    CHECK(far_read(far_end, back, BIG, 60000) == BIG);
    CHECK(memcmp(big, back, BIG) == 0);
    CHECK(wait_event(port, EVT_SENT, 5000));
    CHECK(srx_status(port, 2) == 6.0 + BIG);

    /* and 200,000 in, read while they come */
    sent = got = at = 0;
    ok = 1;
    deadline = now_ms() + 60000;
    while (got < BIG && now_ms() < deadline) {
        int n, k;
        if (sent < BIG) {
            ssize_t w = write(far_end, big + sent, (size_t)(BIG - sent > 4096 ? 4096 : BIG - sent));
            if (w > 0) sent += (int)w;
        }
        n = srx_read(port, 0);
        for (k = 0; k < n; k++) {
            if (srx_bytes()[k] != big[at++]) ok = 0;
        }
        got += n;
        if (n == 0) sleep_ms(1);
    }
    CHECK(got == BIG);
    CHECK(ok);
    CHECK(srx_status(port, 5) == 0.0); /* nothing was lost on the way */

    /* a small buffer, filled: the port stops taking bytes and says so, the
     * rest wait in the kernel, and all of them arrive once there is room */
    CHECK(srx_set_buffers(port, 1024, 1024) == 1);
    drop_events(port);
    sent = far_write(far_end, big, 3000, 300); /* as much of it as the kernel will hold for now */
    CHECK(sent > 1024);
    CHECK(wait_event(port, EVT_FULL, 5000));
    CHECK(srx_available(port) == 1024);
    CHECK(srx_status(port, 7) == 1.0);
    got = at = 0;
    ok = 1;
    deadline = now_ms() + 10000;
    while (got < 3000 && now_ms() < deadline) {
        int n, k;
        if (sent < 3000) {
            ssize_t w = write(far_end, big + sent, (size_t)(3000 - sent));
            if (w > 0) sent += (int)w;
        }
        n = srx_read(port, 0);
        for (k = 0; k < n; k++) {
            if (srx_bytes()[k] != big[at++]) ok = 0;
        }
        got += n;
        if (n == 0) sleep_ms(1);
    }
    CHECK(got == 3000);
    CHECK(ok);
    REFUSED(srx_write(port, big, 1025), 0);
    CHECK(srx_set_buffers(port, 1024 * 1024, 1024 * 1024) == 1);

    /* throwing away what the kernel holds too */
    CHECK(far_write(far_end, (const unsigned char *)"unwanted", 8, 2000) == 8);
    CHECK(wait_available(port, 8, 5000));
    CHECK(srx_discard(port, 3) == 1);
    CHECK(srx_available(port) == 0);

    /* settings. A pseudo terminal has no UART: the kernel keeps what it is
     * told of the speed and refuses a shape it cannot keep. Whatever it
     * answers, a refusal must leave the old settings in place. */
    CHECK(srx_set_baud(port, 9600) == 1);
    CHECK(srx_setting(port, 0) == 9600);
    was = srx_setting(port, 0);
    if (srx_set_baud(port, 250000) == 1) {
        CHECK(srx_setting(port, 0) == 250000);
        printf("NOTE pty: took 250000 baud, a speed with no constant of its own\n");
    } else {
        printf("NOTE pty: 250000 baud was refused: %s\n", srx_last_error());
        CHECK(srx_text_length(srx_last_error()) > 0);
        CHECK(srx_setting(port, 0) == was);
    }
    if (srx_set_format(port, 7, SXP_EVEN, 2) == 1) {
        CHECK(srx_setting(port, 1) == 7 && srx_setting(port, 2) == SXP_EVEN && srx_setting(port, 3) == 2);
        printf("NOTE pty: took 7 data bits, even parity, 2 stop bits\n");
    } else {
        printf("NOTE pty: 7E2 was refused: %s\n", srx_last_error());
        CHECK(srx_text_length(srx_last_error()) > 0);
        CHECK(srx_setting(port, 1) == 8 && srx_setting(port, 2) == SXP_NONE && srx_setting(port, 3) == 1);
    }
    if (srx_set_format(port, 8, SXP_MARK, 1) == 1) printf("NOTE pty: took mark parity\n");
    else printf("NOTE pty: mark parity was refused: %s\n", srx_last_error());
    CHECK(srx_set_format(port, 8, SXP_NONE, 1) == 1);
    if (srx_set_flow(port, SXF_HARDWARE) == 1) printf("NOTE pty: took hardware flow control\n");
    else printf("NOTE pty: hardware flow control was refused: %s\n", srx_last_error());
    CHECK(srx_set_flow(port, SXF_NONE) == 1);
    CHECK(srx_set_baud(port, 115200) == 1);
    /* bytes still cross after all of that */
    CHECK(far_write(far_end, (const unsigned char *)"still here\n", 11, 2000) == 11);
    CHECK(wait_available(port, 11, 5000));
    LINE(port, "still here");

    /* the lines and a break: no value to check on a pseudo terminal, but
     * what is refused says why and changes nothing */
    was = srx_signals(port);
    CHECK(was >= 0);
    CHECK((was & (LINE_DTR | LINE_RTS)) == (LINE_DTR | LINE_RTS));
    if (srx_set_signal(port, 1, 0) == 1) {
        CHECK((srx_signals(port) & LINE_DTR) == 0);
        CHECK(srx_set_signal(port, 1, 1) == 1);
        printf("NOTE pty: DTR was set and cleared\n");
    } else {
        printf("NOTE pty: DTR was refused: %s\n", srx_last_error());
        CHECK(srx_text_length(srx_last_error()) > 0);
        CHECK((srx_signals(port) & LINE_DTR) != 0);
    }
    if (srx_send_break(port, 40) == 1) {
        CHECK((srx_signals(port) & LINE_BREAK) != 0);
        deadline = now_ms() + 5000;
        while ((srx_signals(port) & LINE_BREAK) != 0 && now_ms() < deadline) sleep_ms(5);
        CHECK((srx_signals(port) & LINE_BREAK) == 0);
        printf("NOTE pty: a 40 millisecond break was sent and ended\n");
    } else {
        printf("NOTE pty: a break was refused: %s\n", srx_last_error());
        CHECK(srx_text_length(srx_last_error()) > 0);
    }
    if (srx_set_signal(port, 3, 1) == 1) CHECK(srx_set_signal(port, 3, 0) == 1);

    /* the far end goes away: the port says so once, keeps what had come,
     * and takes no more */
    CHECK(far_write(far_end, (const unsigned char *)"last\n", 5, 2000) == 5);
    CHECK(wait_available(port, 5, 5000));
    drop_events(port);
    close(far_end);
    CHECK(wait_event(port, EVT_LOST, 5000));
    CHECK(srx_status(port, 0) == 0.0);
    CHECK(srx_text_length(srx_lost_reason(port)) > 0);
    printf("NOTE pty: the far end closed, and the port said: %s\n", srx_lost_reason(port));
    REFUSED(put(port, "anyone?"), 0);
    CHECK(error_has("the port is gone"));
    LINE(port, "last");
    sleep_ms(60);
    NO_EVENTS(port); /* told once */
    srx_close(port);
    CHECK(srx_is_valid(port) == 0);
    CHECK(srx_open_count() == 0);

    /* written, then closed at once: the bytes still go */
    far_end = pty_make(name, sizeof name);
    CHECK(far_end >= 0);
    port = srx_open(name, 9600);
    CHECK(port > 0);
    sink_start(&reader, far_end);
    CHECK(put(port, "sent before the close\n") == 1);
    srx_close(port);
    CHECK(sink_wait(&reader, 22, 5000));
    sink_stop(&reader);
    CHECK(reader.count == 22);
    CHECK(memcmp(reader.got, "sent before the close\n", 22) == 0);

    /* the name it was opened under can be opened again at once, and many
     * times over: nothing of a closed port is left behind */
    sink_start(&reader, far_end);
    for (i = 0; i < 40; i++) {
        port = srx_open(name, 115200);
        CHECK(port > 0);
        if (i % 2) CHECK(put(port, "x") == 1);
        if (i % 3 == 0) far_write(far_end, (const unsigned char *)"y", 1, 100);
        srx_close(port);
    }
    sink_stop(&reader);
    CHECK(reader.count <= 20);

    /* two real ports at once, each with its own thread */
    {
        int far_two = pty_make(other, sizeof other);
        int one = srx_open(name, 115200), two;
        CHECK(far_two >= 0);
        two = srx_open(other, 115200);
        CHECK(one > 0 && two > 0);
        CHECK(srx_open_count() == 2);
        CHECK(far_write(far_end, (const unsigned char *)"to one\n", 7, 2000) == 7);
        CHECK(far_write(far_two, (const unsigned char *)"to two\n", 7, 2000) == 7);
        CHECK(wait_available(one, 7, 5000));
        CHECK(wait_available(two, 7, 5000));
        LINE(one, "to one");
        LINE(two, "to two");
        CHECK(srx_close_all() == 2);
        close(far_two);
    }
    close(far_end);
    CHECK(srx_open_count() == 0);
}

#if defined(__linux__)
/* A port that has just come is root's, until the system has given it to
 * those who may use it (udev does, a moment later), and a stack that opens a
 * board as soon as it sees it comes in between. Here the port is a pseudo
 * terminal that nobody may open. */
static double g_given_ms;

static void *give_it(void *name)
{
    sleep_ms(200);
    chmod((const char *)name, 0600);
    g_given_ms = now_ms();
    return NULL;
}

static void test_just_come(void)
{
    const uid_t me = geteuid(), somebody = 65534;
    char name[256];
    pthread_t giver;
    double began;
    int far_end = pty_make(name, sizeof name), port = 0, tries;

    if (far_end < 0) return; /* test_pty has said why */
    /* root may open anything, so for this root is somebody else */
    if (me == 0 && (chown(name, somebody, (gid_t)-1) != 0 || seteuid(somebody) != 0)) {
        printf("NOTE pty: root could not be somebody else here, so a port that nobody may open yet was not tried\n");
        close(far_end);
        return;
    }
    /* given a moment later, it is waited for. (A computer so busy that the
     * moment was the best part of a second proves nothing: again.) */
    for (tries = 0; tries < 5 && port == 0; tries++) {
        if (chmod(name, 0) != 0 || pthread_create(&giver, NULL, give_it, name) != 0) break;
        began = now_ms();
        port = srx_open(name, 9600);
        pthread_join(giver, NULL);
        if (port == 0 && g_given_ms - began < 800) break;
    }
    CHECK(port > 0);
    CHECK(put(port, "mine\n") == 1);
    srx_close(port);
    /* never given, it is refused, and says what to do about it */
    CHECK(chmod(name, 0) == 0);
    REFUSED(srx_open(name, 9600), 0);
    CHECK(error_has("this user may not open"));
    /* and one that has been there for a while is not waited for */
    sleep_ms(1100);
    began = now_ms();
    REFUSED(srx_open(name, 9600), 0);
    CHECK(now_ms() - began < 800);
    CHECK(error_has("this user may not open"));
    CHECK(geteuid() == me || seteuid(me) == 0);
    close(far_end);
}
#endif

#endif /* !_WIN32 */

/* One real port and nothing known of its far end (SERIALXT_TEST_PORT with
 * no peer): opened, set, listened to and closed, twice over. NOTHING IS
 * WRITTEN to it and no break is sent, and its lines are as opening a port
 * leaves them: whatever is plugged in there is not this test's to talk to.
 * A device may refuse a speed or a shape; a refusal says why and leaves the
 * port as it was. */
static void test_one(const char *name)
{
    static const int SPEED[] = { 9600, 57600, 31250, 250000, 115200 };
    int round, i, port, was;
    for (round = 0; round < 2; round++) {
        port = srx_open(name, 115200);
        CHECK(port > 0);
        if (port <= 0) {
            printf("NOTE port: %s was not opened: %s\n", name, srx_last_error());
            return;
        }
        CHECK(srx_setting(port, 5) == 0);
        CHECK(srx_setting(port, 0) == 115200);
        CHECK(srx_status(port, 0) == 1.0);
        REFUSED(srx_open(name, 9600), 0);
        CHECK(error_has("already open here"));
        for (i = 0; i < (int)(sizeof SPEED / sizeof SPEED[0]); i++) {
            was = srx_setting(port, 0);
            if (srx_set_baud(port, SPEED[i]) == 1) {
                CHECK(srx_setting(port, 0) == SPEED[i]);
                if (round == 0) printf("NOTE port: took %d baud\n", SPEED[i]);
            } else {
                CHECK(srx_text_length(srx_last_error()) > 0);
                if (round == 0) printf("NOTE port: %d baud was refused: %s\n", SPEED[i], srx_last_error());
                CHECK(srx_setting(port, 0) == was);
            }
        }
        if (srx_set_format(port, 7, SXP_EVEN, 2) == 1) {
            CHECK(srx_setting(port, 1) == 7 && srx_setting(port, 2) == SXP_EVEN && srx_setting(port, 3) == 2);
            if (round == 0) printf("NOTE port: took 7 data bits, even parity, 2 stop bits\n");
        } else {
            CHECK(srx_text_length(srx_last_error()) > 0);
            if (round == 0) printf("NOTE port: 7E2 was refused: %s\n", srx_last_error());
            CHECK(srx_setting(port, 1) == 8 && srx_setting(port, 2) == SXP_NONE && srx_setting(port, 3) == 1);
        }
        CHECK(srx_set_format(port, 8, SXP_NONE, 1) == 1);
        CHECK(srx_set_buffers(port, 4096, 4096) == 1);
        /* its thread has been waiting for a byte all this while: it goes on
         * waiting, and the port stays open */
        sleep_ms(120);
        was = srx_signals(port);
        CHECK(was >= 0);
        CHECK((was & (LINE_DTR | LINE_RTS)) == (LINE_DTR | LINE_RTS));
        CHECK(srx_status(port, 0) == 1.0);
        CHECK(srx_status(port, 2) == 0.0); /* it wrote nothing */
        printf("NOTE port: opened %s, lines %d, %d bytes waiting, closed again\n", srx_name(port), was, srx_available(port));
        CHECK(srx_discard(port, 1) == 1);
        srx_close(port);
        CHECK(srx_is_valid(port) == 0);
        CHECK(srx_open_count() == 0);
    }
}

static void test_system(void)
{
    const char *name = getenv("SERIALXT_TEST_PORT");
    const char *peer = getenv("SERIALXT_TEST_PEER");
    const char *echo = getenv("SERIALXT_TEST_ECHO");
    test_listing();
#if !defined(_WIN32)
    test_pty();
    #if defined(__linux__)
    if (getenv("SERIALXT_TEST_NO_PTY") == NULL) test_just_come();
    #endif
#else
    REFUSED(srx_open("COM", 9600), 0);
    REFUSED(srx_open("C:\\not-a-port", 9600), 0);
    REFUSED(srx_open("\\\\.\\", 9600), 0);
    printf("NOTE system: Windows has no pseudo terminal; a real port is opened only when SERIALXT_TEST_PORT names one\n");
#endif
    if (name == NULL || name[0] == 0) {
        printf("NOTE system: no SERIALXT_TEST_PORT, so no named port was opened\n");
    } else if (getenv("SERIALXT_TEST_UNPLUG") != NULL) {
        test_unplug(name);
    } else if (echo != NULL && echo[0] != 0) {
        test_echo(name, echo);
    } else if (getenv("SERIALXT_TEST_SEND") != NULL) {
        test_send(name);
    } else if (peer == NULL || peer[0] == 0) {
        test_one(name);
    } else {
        test_pair(name, peer);
    }
}

int main(void)
{
    /* what was printed survives a crash (not _IOLBF: Microsoft's runtime has
     * no line buffering, and ends a program that asks for it with size 0) */
    setvbuf(stdout, NULL, _IONBF, 0);
    test_library();
    test_text();
    test_reading();
    test_names();
    test_loopback();
    test_real_time();
    test_board();
    test_board_edges();
    test_link();
    test_breaks_in_turn();
    test_handles();
    test_system();
    CHECK(srx_close_all() == 0);
    if (g_failures) {
        printf("serialxt smoke test: %d of %d checks FAILED\n", g_failures, g_checks);
        return 1;
    }
    printf("serialxt smoke test: OK - %d checks\n", g_checks);
    return 0;
}
