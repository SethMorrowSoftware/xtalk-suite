/*
 * fuzz_test.c - random calls with random arguments, on the simulated ports.
 *
 * The smoke test proves the answers; this one proves there is no sequence
 * of calls, with whatever numbers, that crashes the library, reads outside
 * a buffer, leaks or leaves a port behind (it is built and run under ASan
 * and UBSan, and under TSan). A stack is script: it WILL pass a baud rate
 * of -1, a handle closed long ago, a line ending of 400 bytes and a step of
 * a million years.
 *
 * Only simulated ports and names that are no device are opened: a random
 * test has no business with whatever is plugged into the machine it runs
 * on.
 *
 * Deterministic: a fixed list of seeds (or the ones named on the command
 * line), so a failure is a seed that can be run again. A simulated port's
 * clock moves only when it is stepped here, bar the few real microseconds
 * between calls that a port which was never stepped catches up on.
 */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "srx_exports.h"

static uint64_t g_state;
static uint64_t g_seed;

static uint32_t rnd(void)
{
    g_state ^= g_state << 13;
    g_state ^= g_state >> 7;
    g_state ^= g_state << 17;
    return (uint32_t)(g_state >> 16);
}

/* Mostly sensible numbers, sometimes absurd ones. */
static int num(int sensible)
{
    switch (rnd() % 12) {
    case 0:
        return -1;
    case 1:
        return 0;
    case 2:
        return (int)rnd();
    case 3:
        return -(int)(rnd() & 0xffff);
    case 4:
        return sensible + 1;
    case 5:
        return 0x7fffffff;
    default:
        return sensible > 0 ? (int)(rnd() % (uint32_t)sensible) : 0;
    }
}

static double real(double top)
{
    switch (rnd() % 12) {
    case 0:
        return -1.0;
    case 1:
        return 0.0;
    case 2:
        return 1e300;
    case 3:
        return top * 2.0;
    default:
        return top * (double)(rnd() % 10001) / 10000.0;
    }
}

static void fail(const char *what)
{
    printf("FAIL seed %llu: %s\n", (unsigned long long)g_seed, what);
    exit(1);
}

/* Whatever text the library hands back must be a string that ends where
 * srx_text_length says it does. */
static void look(const char *text)
{
    if (text == NULL) fail("a text was NULL");
    if (srx_text_length(text) != (int)strlen(text)) fail("a text's length is not its length");
}

/* The text a read left behind may hold a NUL of its own, so it has a size;
 * one more NUL ends it all the same. */
static void held_text(void)
{
    if (srx_text() == NULL || srx_text_size() < 0) fail("no text where a read left one");
    if (srx_text()[srx_text_size()] != 0) fail("a text that does not end where its size says");
}

static const char *const k_names[] = {
    "sim:loopback",
    "sim:board",
    "sim:link-a",
    "sim:link-b",
    "sim:loopback:two",
    "sim:board:two",
    "sim:link-a:two",
    "sim:link-b:two",
    "SIM:Loopback:Three",
    /* and what is not a port at all */
    "",
    "sim:",
    "sim:nothing",
    "sim:loopback:",
    "sim:board:not a name!",
    "sim:link-c",
    "serialxt-no-such-port",
    "sim:loopback:0123456789012345678901234567890123456789012345678901234567890123456789",
};
#define NAMES (int)(sizeof k_names / sizeof k_names[0])

static const int k_bauds[] = {300, 1200, 9600, 19200, 57600, 115200, 250000, 1000000};

static const char *const k_board[] = {"PING\n",   "ID\r\n",     "LED ON\n", "LED OFF\n",   "LED?\n",     "RATE 10\n",
                                      "RATE 0\n", "RATE 100\n", "HELP\n",   "ECHO hi\r\n", "NONSENSE\n", "RATE x\n"};

#define POOL 12

static void run(uint64_t seed, int steps)
{
    int handles[POOL];
    unsigned char bytes[4096];
    int i, step;

    g_seed = seed;
    g_state = seed * 0x9E3779B97F4A7C15ull + 0x1234567ull;
    for (i = 0; i < POOL; i++) handles[i] = 0;
    for (i = 0; i < (int)sizeof bytes; i++) bytes[i] = (unsigned char)rnd();

    for (step = 0; step < steps; step++) {
        int slot = (int)(rnd() % POOL);
        int h = handles[slot];
        int count;
        /* now and then a handle that was never given, or one long closed */
        if (rnd() % 40 == 0) h = (int)rnd();
        if (rnd() % 60 == 0) h = -h;
        switch (rnd() % 46) {
        case 0:
        case 1:
        case 2: {
            int baud = (rnd() % 6) ? k_bauds[rnd() % 8] : num(115200);
            if (handles[slot] != 0 && rnd() % 3) break; /* keep most of them a while */
            if (handles[slot] != 0) srx_close(handles[slot]);
            handles[slot] = srx_open(k_names[rnd() % NAMES], baud);
            if (handles[slot] < 0) fail("srx_open gave a negative handle");
            if (handles[slot] == 0 && srx_text_length(srx_last_error()) == 0) fail("a refused open gave no reason");
            break;
        }
        case 3:
            srx_close(h);
            if (srx_is_valid(h)) fail("a closed handle is still valid");
            if (h == handles[slot]) handles[slot] = 0;
            break;
        case 4:
            srx_set_baud(h, (rnd() % 4) ? k_bauds[rnd() % 8] : num(115200));
            break;
        case 5:
            srx_set_format(h, (rnd() % 4) ? 5 + (int)(rnd() % 4) : num(8), num(4), num(2));
            break;
        case 6:
            srx_set_flow(h, num(2));
            break;
        case 7:
            for (i = -1; i <= 8; i++) (void)srx_setting(h, i);
            (void)srx_setting(h, num(7));
            break;
        case 8:
            srx_set_buffers(h, (rnd() % 3) ? 64 + (int)(rnd() % 8192) : num(1 << 20),
                            (rnd() % 3) ? 64 + (int)(rnd() % 8192) : num(1 << 20));
            break;
        case 9:
        case 10:
        case 11:
            /* never more than this test's own array holds past the offset */
            count = (rnd() % 8) ? (int)(rnd() % 600) : num((int)sizeof bytes - 64);
            if (count > (int)sizeof bytes - 64) count = (int)sizeof bytes - 64;
            srx_write(h, (rnd() % 30) ? bytes + (rnd() % 64) : NULL, count);
            break;
        case 12: {
            const char *line = k_board[rnd() % 12];
            srx_write(h, (const unsigned char *)line, (int)strlen(line));
            break;
        }
        case 13:
        case 14:
        case 15:
            count = srx_read(h, num(4096));
            if (count < 0) fail("srx_read gave a negative count");
            if (count != srx_bytes_length()) fail("srx_read's count is not the length of what it left");
            if (count > 0 && srx_bytes() == NULL) fail("srx_read left no bytes");
            for (i = 0; i < count; i++) bytes[(i * 7) % (int)sizeof bytes] ^= srx_bytes()[i];
            break;
        case 16:
            /* bytes that are not UTF-8 are read as ISO 8859-1, and those
             * make two bytes of one: the text is never the shorter */
            count = srx_read_text(h);
            if (count < 0 || srx_text_size() < count) fail("srx_read_text's text is shorter than the bytes it took");
            held_text();
            break;
        case 17:
        case 18:
            if (srx_read_line(h, (int)(rnd() % 2)) < 0) fail("srx_read_line gave a negative answer");
            held_text();
            if (srx_bytes_length() < 0) fail("a negative length");
            break;
        case 19:
            if (srx_line_count(h) < 0 || srx_available(h) < 0 || srx_write_pending(h) < 0) fail("a negative count");
            break;
        case 20:
            count = (rnd() % 6) ? 1 + (int)(rnd() % 3) : num(20);
            srx_set_line_ending(h, (rnd() % 20) ? bytes + (rnd() % 32) : NULL, count);
            break;
        case 21:
            srx_set_line_ending(h, (const unsigned char *)((rnd() % 2) ? "\n" : "\r\n"), (rnd() % 2) ? 1 : 2);
            break;
        case 22:
            srx_discard(h, num(3));
            break;
        case 23:
            srx_set_signal(h, num(3), num(1));
            break;
        case 24:
            srx_send_break(h, (rnd() % 3) ? 1 + (int)(rnd() % 50) : num(10000));
            break;
        case 25:
            /* -1 is "no such port" */
            if (srx_signals(h) < -1 || srx_signals(h) > 127) fail("no such set of signal lines");
            if (srx_is_valid(h) && srx_signals(h) < 0) fail("an open port with no signal lines to tell");
            break;
        case 26:
        case 27:
            count = srx_event_count(h);
            if (count < 0 || count > 4096) fail("no such count of events");
            for (i = 0; i < 6 && srx_event_next(h); i++) {
                int kind = srx_event_kind(h);
                if (kind < 1 || kind > 11) fail("no such kind of event");
                if (srx_event_time(h) < 0.0) fail("an event before its port was opened");
                (void)srx_event_value(h);
            }
            if (srx_events_dropped(h) < 0.0) fail("fewer than no events dropped");
            break;
        case 28:
            for (i = -1; i <= 8; i++) {
                double value = srx_status(h, i);
                /* -1 is "no such port" and "no such count"; a count is never below 0 */
                if (value < 0.0 && value != -1.0) fail("a negative count in srx_status");
            }
            look(srx_lost_reason(h));
            look(srx_name(h));
            break;
        case 29:
        case 30:
        case 31:
        case 32:
        case 33:
            srx_sim_step(h, (rnd() % 10) ? (double)(rnd() % 400) : real(4000.0));
            break;
        case 34:
            srx_sim_inject(h, (rnd() % 8) ? 1 + (int)(rnd() % 5) : num(6), num(1));
            break;
        case 35:
            /* unplugged, once in a long while: everything after must refuse quietly */
            if (rnd() % 12 == 0) srx_sim_inject(h, 6, 0);
            break;
        case 36: {
            /* a burst of line changes: the event queue's wrap */
            int n = (int)(rnd() % 3000);
            for (i = 0; i < n; i++) srx_set_signal(h, 1 + (i & 1), (i >> 1) & 1);
            break;
        }
        case 37:
            look(srx_sim_ports_text());
            look(srx_open_text());
            /* the machine's own list is asked for now and then only: it is
             * the system's work, and slow on some systems */
            if (rnd() % 64 == 0) look(srx_ports_find((rnd() % 2) ? "usb" : k_names[rnd() % NAMES]));
            if (rnd() % 64 == 0) look(srx_ports_text());
            if (rnd() % 64 == 0) (void)srx_ports_changed();
            break;
        case 38: {
            /* a simulated name is answered without asking the system */
            const char *name = k_names[rnd() % ((rnd() % 64) ? 9 : NAMES)];
            (void)srx_port_known(name);
            look(srx_port_info(name, num(8)));
            break;
        }
        case 39:
            look(srx_library_version());
            look(srx_last_error());
            if (srx_abi_version() != 1) fail("the ABI changed");
            if (srx_text_length(NULL) != 0) fail("no text has a length");
            break;
        case 40:
            /* opened and closed at once, many times: nothing of a port stays */
            for (i = 0; i < 20; i++) srx_close(srx_open(k_names[rnd() % 9], 9600));
            break;
        case 41:
            if (rnd() % 200 == 0) {
                srx_close_all();
                for (i = 0; i < POOL; i++) handles[i] = 0;
                if (srx_open_count() != 0) fail("ports were left open by srx_close_all");
            }
            break;
        case 42: {
            /* a full conversation with whatever is at the other end */
            int n = 1 + (int)(rnd() % 40);
            for (i = 0; i < n; i++) {
                srx_write(h, bytes + (rnd() % 256), 1 + (int)(rnd() % 200));
                srx_sim_step(h, (double)(rnd() % 30));
                srx_read(h, (int)(rnd() % 300));
                while (srx_read_line(h, 0) > 0) {
                }
            }
            break;
        }
        default:
            if (srx_open_count() < 0 || srx_open_count() > 64) fail("no such count of open ports");
            if (srx_is_valid(h) != 0 && srx_is_valid(h) != 1) fail("srx_is_valid is neither 0 nor 1");
            break;
        }
    }
    for (i = 0; i < POOL; i++) srx_close(handles[i]);
    if (srx_open_count() != 0) {
        printf("FAIL seed %llu: %d ports left open\n", (unsigned long long)seed, srx_open_count());
        exit(1);
    }
}

int main(int argc, char **argv)
{
    int i, seeds = 0;
    /* what was printed survives a crash (not _IOLBF: Microsoft's runtime has
     * no line buffering, and ends a program that asks for it with size 0) */
    setvbuf(stdout, NULL, _IONBF, 0);
    if (argc > 1) {
        for (i = 1; i < argc; i++) {
            run(strtoull(argv[i], NULL, 10), 20000);
            seeds++;
        }
    } else {
        for (i = 1; i <= 40; i++) {
            run((uint64_t)i, 20000);
            seeds++;
        }
    }
    if (srx_close_all() != 0) {
        printf("FAIL: ports were still open at the end\n");
        return 1;
    }
    printf("serialxt fuzz test: OK - %d seeds\n", seeds);
    return 0;
}
