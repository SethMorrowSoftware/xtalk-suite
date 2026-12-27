/*
 * device_test.c - the system's half of serialxt over a device that is made up.
 *
 * src/serial_posix.c (Linux, macOS) or src/serial_win.c (Windows) is
 * compiled into this program (the #include below) with the calls that reach
 * a driver answered by the test, and the shim on top of it as it is. So a
 * stack's call goes all the way down, to a device that does what no test
 * machine's does and says what was done to it:
 *   - each of its lines goes on and off by itself, and bytes arrive broken
 *   - it refuses a break, or has no lines at all, as some adapters do
 *   - its driver sends what it is given at once, or takes a little and no
 *     more, or takes everything and keeps it
 *   - a break is a thing it takes its time over, or never gets to
 *   - it is gone, in each of the ways a device says so
 *   - it cannot be opened, for each of the reasons a system has
 *
 * And what takes luck to meet happens every time here: the stack and the
 * port's thread at the device in one moment (meet, below).
 *
 * How the device behaves is written here from the systems' documents and
 * from what was seen on them. Real drivers are met elsewhere: tests/vm has
 * Linux's, the smoke test whatever ports a machine has.
 *
 * Every platform; built and run by ctest. It opens nothing.
 */
#if defined(__linux__) && !defined(_GNU_SOURCE)
    #define _GNU_SOURCE /* before the first header: pipe2, CRTSCTS */
#endif
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

/* every header the included file asks for, before its calls are renamed */
#if defined(_WIN32)
    #ifndef _WIN32_WINNT
        #define _WIN32_WINNT 0x0601
    #endif
    #ifndef WIN32_LEAN_AND_MEAN
        #define WIN32_LEAN_AND_MEAN
    #endif
    #include <windows.h>
    #include <process.h>
#else
    #include <errno.h>
    #include <fcntl.h>
    #include <pthread.h>
    #include <sched.h>
    #include <signal.h>
    #include <stdarg.h>
    #include <sys/file.h>
    #include <sys/ioctl.h>
    #include <sys/resource.h>
    #include <sys/select.h>
    #include <sys/socket.h>
    #include <sys/stat.h>
    #include <sys/time.h>
    #include <termios.h>
    #include <unistd.h>
    #if defined(__APPLE__)
        #include <CoreFoundation/CoreFoundation.h>
        #include <IOKit/IOBSD.h>
        #include <IOKit/IOKitLib.h>
        #include <IOKit/serial/IOSerialKeys.h>
        #include <IOKit/serial/ioss.h>
    #else
        #include <linux/serial.h>
        #include <poll.h>
    #endif
#endif

#include "serial_internal.h"
#include "srx_exports.h"

#define EVT_CTS 1
#define EVT_BREAK 5
#define EVT_FRAMING 6
#define EVT_PARITY 7
#define EVT_OVERRUN 8
#define EVT_FULL 9
#define EVT_SENT 10
#define EVT_LOST 11

#define DTR SRX_SIGNAL_DTR
#define RTS SRX_SIGNAL_RTS
#define BREAK SRX_SIGNAL_BREAK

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

/* True within five seconds: the port's thread needs a moment for it. */
#define SOON(condition) \
    do { \
        double since = srxi_monotonic_us(); \
        while (srxi_monotonic_us() - since < 5000000.0 && !(condition)) a_moment(since); \
        CHECK(condition); \
    } while (0)

/* Long enough for the port's thread to have looked at its device four times. */
#define FOUR_LOOKS 110

/* ------------------------------------------------------------------------- */
/* the device                                                                 */
/* ------------------------------------------------------------------------- */

#define HOLD 131072

/* How a device that was pulled out says so: to every call, or only to the
 * one named. (A driver is not bound to notice it in all of them.) */
#define GONE_ALL 1
#define GONE_READ 2
#define GONE_WRITE 3
#define GONE_LINES 4
#define GONE_QUIET 5 /* the far end hangs up, and reads end */

/* Where the port's thread can be met. */
#define IN_READ 1      /* it has bytes of the device's, and has not said so */
#define IN_WRITE 2     /* it is about to hand the device some */
#define IN_LINES 3     /* it knows how the lines were, and has not said so */
#define IN_BREAK_END 4 /* it is about to end a break, */
#define IN_BREAK 5     /* or to begin one */
#define IN_WAIT 6      /* Linux and macOS: it was told that the device is ready for more, and has given it none yet, */
#define IN_COMING 7    /* or that it has something, and has taken none yet */

static struct {
    /* what it does */
    int lines;      /* the lines that come in, SRX_SIGNAL_ bits; -1: it has none */
    int no_lines;   /* it refuses to set DTR and RTS, */
    int no_break;   /* and breaks, */
    int break_fails; /* or it says that it has them, and then does not begin one; */
    int break_waits; /* or it does not until its chip is empty, which flow control keeps it from */
    int no_counts;  /* its driver does not count what goes wrong */
    int keeps;      /* its driver holds what it is given until device_sends() */
    int leaks;      /* but sends a byte of it whenever it is asked how much it holds */
    int no_flush;   /* Linux: and sends it all the same when it is told to throw it away; */
    int room;       /* and it holds this many bytes at most */
    int eager;      /* Linux and macOS: it says that it is ready for more, whatever it has; */
    int sips;       /* it gives one byte at a time, however many it has; */
    int ends;       /* it is at its end, which nothing but a read tells */
    int pends;      /* Windows: a write ends when its bytes are sent, not when they are taken */
    int reads_pend; /* Windows: a read ends a moment after it was asked for */
    int keeps_reads; /* Windows: it does not, until it is called off */
    int no_abort;   /* Windows: a write on its way does not end when it is thrown away, until it is called off */
    int never_ends; /* Windows: a read or a write on its way cannot be called off, */
    int never_tells; /* and neither can the wait for an event */
    int tells_nothing; /* Windows: the wait for an event ends at once, with none */
    int no_empty;   /* Windows: that all is sent is no event of its driver's, */
    int counts_none; /* and it does not say how much of a write on its way it still has */
    int fails;      /* Windows: so many more reads and writes fail, for the reason below, and then they go well again */
    int fails_late; /* Windows: they are taken, and fail a moment later */
    int gone;       /* GONE_ */
    int gone_error; /* the system's number for that */
    int open_error;
    double given_at;    /* Linux: until then (on the library's clock) this user may not open it, */
    int given_error;    /* which is one of two numbers */
    int number_from;    /* Linux and macOS: its descriptor is this number, or the next that is free */
    int settings_error; /* it takes no settings at all, */
    int telling_error;  /* it does not tell those it has, but for this reason, */
    int tells;          /* or tells them so many times first */
    int not_serial;     /* it can be opened, and is something else */
    int no_thread;      /* the system has no thread to give, */
    int no_memory;      /* or no memory, */
    int events_left;    /* Windows: or, after so many (0: no end to them), no event */
    /* what was done to it */
    int dtr, rts, breaking;
    int breaks; /* how often one was begun */
    int opens, closes;
    int set_up;   /* Windows: it was told how much its driver should hold, */
    int timed;    /* and that no read or write is to wait */
    int refusals; /* how often it was not opened, being somebody else's */
    int ours;    /* Linux and macOS: nobody else can open it */
    int looks;   /* how often it was asked for its lines */
    int rounds;  /* how often the port's thread went round, and came back to waiting */
    int asked;   /* how often it asked the driver for bytes, or to take some, */
    int counted; /* and how many of them it still holds */
    int pressed; /* Linux and macOS: how often it was given bytes that it had no room for */
    int flushes; /* how often its output was thrown away */
    int own_speed; /* the last speed it was given by number (Linux and macOS: one that has no name) */
    int misuse;  /* a rule of the system that was not kept */
    /* what passed through it */
    unsigned char kept[HOLD]; /* its driver's: taken, not sent */
    int kept_count;
    unsigned char sent[HOLD]; /* on the wire */
    int sent_count;
} d;

static void guard(void);
static void unguard(void);
static int is_test_thread(void);

/* A look at the device while the port's thread is at it. For the test's own
 * thread only: the answer is in one place. */
static int g_is;
#define IS(condition) (guard(), g_is = (condition) ? 1 : 0, unguard(), g_is)

static void sleep_ms(int ms);

/* HOW LATE THE SYSTEM IS. It ends a wait some time after it was asked to:
 * Windows at the next tick of its clock, up to a sixtieth of a second on, and
 * a Mac of GitHub's, which puts its timers together, up to a tenth. That is
 * no doing of the library's. So the waits of its thread are measured, and
 * those of this one, and where a check is about how soon a thing happens,
 * what the system has added to them is taken off. */
static double g_added = 0.0;
static void waited(double since, double asked)
{
    double added = srxi_monotonic_us() - since - asked;
    guard();
    if (added > 0.0) g_added += added;
    unguard();
}

/* When such a thing begins, */
static double from_now(void)
{
    guard();
    g_added = 0.0;
    unguard();
    return srxi_monotonic_us();
}

/* and the time since then, without what the system has added. */
static double net(double since)
{
    double us = srxi_monotonic_us() - since;
    guard();
    us -= g_added;
    unguard();
    return us;
}

/* Waiting for something since then. At first it is only another thread's
 * turn, so that what happens at once is seen at once: Windows sleeps for a
 * sixtieth of a second when it is asked for a thousandth. */
static void a_moment(double since)
{
    if (srxi_monotonic_us() - since > 30000.0) sleep_ms(1);
#if defined(_WIN32)
    else Sleep(0);
#else
    else sched_yield();
#endif
}

static void sleep_ms(int ms)
{
    const double since = srxi_monotonic_us();
#if defined(_WIN32)
    Sleep((DWORD)ms);
#else
    struct timespec t;
    t.tv_sec = ms / 1000;
    t.tv_nsec = (long)(ms % 1000) * 1000000L;
    nanosleep(&t, NULL);
#endif
    waited(since, ms * 1000.0);
}

/* THE STACK AND THE PORT'S THREAD AT ONE DEVICE. meet_in() says where the
 * port's thread is to stop; meeting() waits until it is there; what the
 * test does then, it does while the thread stands there; part() lets it go
 * on. If the library does such a thing in one hold of its lock, the test's
 * call waits for the lock instead: the thread goes on by itself after a
 * quarter of a second, and the call comes after it. Which of the two a
 * library does is its own affair, and what is checked is what came of it. */
static int g_meet_in = 0, g_met = 0;
static int g_meetings = 0, g_parted = 0; /* the last one, and the last one that is over */

#if defined(_MSC_VER)
    #define A_THREADS_OWN static __declspec(thread)
#else
    #define A_THREADS_OWN static __thread
#endif
A_THREADS_OWN int t_locks = 0; /* how many times over this thread has the library's lock */

static void meet_in(int place)
{
    guard();
    g_meet_in = place;
    g_met = 0;
    g_meetings++;
    unguard();
}

static void meeting(void) { SOON(IS(g_met)); }

static void part(void)
{
    guard();
    g_parted = g_meetings;
    g_meet_in = 0;
    unguard();
}

static void meet(int place)
{
    double since = srxi_monotonic_us(), longest = t_locks > 0 ? 250000.0 : 5000000.0;
    int here, over = 0, mine;
    if (is_test_thread()) return;
    guard();
    here = g_meet_in == place;
    if (here) {
        g_meet_in = 0;
        g_met = 1;
    }
    mine = g_meetings; /* (the next one may be wanted before this thread sees that this one is over) */
    unguard();
    while (here && !over && srxi_monotonic_us() - since < longest) {
        a_moment(since);
        guard();
        over = g_parted >= mine;
        unguard();
    }
}

/* THE ONE LOCK. The port's thread holds it for whatever it asks the shim or
 * tells it, and takes it once at a time. Where it did not, two threads would
 * be at one thing, which shows once in a long while; so it is counted. (On
 * Linux and macOS a sanitizer finds the same. Windows has none for it.) */
static int broken(const char *what)
{
    guard();
    if (d.misuse++ == 0) printf("NOTE %s\n", what);
    unguard();
    return 0;
}

static void take_lock(void)
{
    if (t_locks++ != 0) broken("the lock was taken by a thread that has it");
    srxi_lock();
}

static void give_lock(void)
{
    if (t_locks == 0) {
        broken("the lock was given back by a thread that has not got it");
        return;
    }
    t_locks--;
    srxi_unlock();
}

static int has_lock(void) { return t_locks == 1 || broken("the shim was asked, or told something, without the lock"); }

#define srxi_lock take_lock
#define srxi_unlock give_lock
#define srxi_rx_space(port) (has_lock(), srxi_rx_space(port))
#define srxi_rx_deliver(port, bytes, count) (has_lock(), srxi_rx_deliver(port, bytes, count))
#define srxi_tx_waiting(port) (has_lock(), srxi_tx_waiting(port))
#define srxi_tx_peek(port, into, max, generation) (has_lock(), srxi_tx_peek(port, into, max, generation))
#define srxi_tx_done(port, count, generation, given_at) (has_lock(), srxi_tx_done(port, count, generation, given_at))
#define srxi_out_left(port) (has_lock(), srxi_out_left(port))
#define srxi_break_now(port, held) (has_lock(), srxi_break_now(port, held))
#define srxi_break_wait(port, longest) (has_lock(), srxi_break_wait(port, longest))
#define srxi_report_break_began(port, ok) (has_lock(), srxi_report_break_began(port, ok))
#define srxi_report_signals(port, signals) (has_lock(), srxi_report_signals(port, signals))
#define srxi_report_errors(port, framing, parity, overrun, breaks) (has_lock(), srxi_report_errors(port, framing, parity, overrun, breaks))
#define srxi_report_full(port) (has_lock(), srxi_report_full(port))
#define srxi_report_sent(port) (has_lock(), srxi_report_sent(port))
#define srxi_report_break_ended(port) (has_lock(), srxi_report_break_ended(port))
#define srxi_report_lost(port, why) (has_lock(), srxi_report_lost(port, why))

/* Bytes a driver takes. Guarded. */
static int take(const unsigned char *bytes, int count)
{
    if (d.breaking && d.misuse++ == 0) printf("NOTE the device was given text while a break was on\n");
    if (d.keeps) {
        if (count > d.room - d.kept_count) count = d.room - d.kept_count;
        if (count <= 0) return 0;
        memcpy(d.kept + d.kept_count, bytes, (size_t)count);
        d.kept_count += count;
    } else {
        memcpy(d.sent + d.sent_count, bytes, (size_t)count);
        d.sent_count += count;
    }
    return count;
}

static int holds_break(void);

/* A break is begun, or ended: 0 if the device does not do that. What went out
 * tells of it, with [ where one began and ] where it was over. Only the port's
 * thread does it: the stack's may ask whether the device has breaks, by ending
 * one when none is on, for that is over at once. */
static int set_break(int on)
{
    double since = srxi_monotonic_us();
    int does;
    meet(on ? IN_BREAK : IN_BREAK_END);
    while (on && holds_break() && srxi_monotonic_us() - since < 20e6) sleep_ms(1);
    guard();
    does = !d.no_break && !(on && d.break_fails) && d.gone != GONE_ALL;
    if (is_test_thread() ? on || d.breaking : on && d.kept_count > 0) {
        if (d.misuse++ == 0) printf("NOTE a break was begun by the stack's thread, or over text that waits\n");
    }
    if (does && on != d.breaking) {
        d.breaking = on;
        d.breaks += on;
        d.sent[d.sent_count++] = on ? '[' : ']';
    }
    unguard();
    return does;
}

#if defined(_WIN32)
/* ------------------------------------------------------------------------- */
/* Windows                                                                    */
/* ------------------------------------------------------------------------- */

    #define NAME "COM5"

static CRITICAL_SECTION g_guard;
static DWORD g_test_thread;
static void guard(void) { EnterCriticalSection(&g_guard); }
static void unguard(void) { LeaveCriticalSection(&g_guard); }
static int is_test_thread(void) { return GetCurrentThreadId() == g_test_thread; }

static HANDLE g_handle = NULL; /* the open device: an event, so that it is a handle and does nothing */
static DCB g_dcb;
static unsigned char g_in[HOLD]; /* its driver's: arrived, not read */
static int g_in_count;
static DWORD g_errors;          /* since they were last asked for */
static DWORD g_mask, g_happened; /* what is waited for, and what of it came with nobody waiting */
static OVERLAPPED *g_wait = NULL;
static DWORD *g_wait_into;
static OVERLAPPED *g_write = NULL;
static unsigned char g_writing[HOLD];
static int g_writing_count, g_writing_sent;
static OVERLAPPED *g_read = NULL;
static unsigned char *g_read_into;
static int g_read_max;
static int g_held = 0; /* handles and blocks of memory that the library has and has not given back */
static int g_wait_fails = 0; /* the system does not wait for anything */

static void holds(int more)
{
    guard();
    g_held += more;
    unguard();
}

/* A call that reaches the device is for the device that is open. */
static void on_device(HANDLE h)
{
    guard();
    if (h == NULL || h != g_handle) d.misuse++;
    unguard();
}

/* A call that may take its time comes with a record of its own, in which
 * the places to read from and write to, which a port has not, are 0. */
static void on_record(const OVERLAPPED *call)
{
    if (call == NULL || call->hEvent == NULL || call->Offset != 0 || call->OffsetHigh != 0) broken("a call's record is not as Windows wants it");
}

/* An overlapped call comes to its end. Guarded. */
static void end_call(OVERLAPPED *call, DWORD error, int count)
{
    call->Internal = error;
    call->InternalHigh = (ULONG_PTR)count;
    SetEvent(call->hEvent);
}

static void happen(DWORD events)
{
    events &= g_mask;
    if (events == 0) return;
    if (g_wait == NULL) {
        g_happened |= events;
        return;
    }
    *g_wait_into = events;
    end_call(g_wait, 0, 4);
    g_wait = NULL;
}

/* What has arrived, as much of it as a read asked for. Guarded. */
static int hand_over(unsigned char *into, int max)
{
    int count = g_in_count < max ? g_in_count : max;
    memcpy(into, g_in, (size_t)count);
    memmove(g_in, g_in + count, (size_t)(g_in_count - count));
    g_in_count -= count;
    return count;
}

/* A read that was kept ends, with what has arrived by then. */
static void read_ends(DWORD error)
{
    guard();
    if (g_read != NULL) end_call(g_read, error, hand_over(g_read_into, g_read_max));
    g_read = NULL;
    unguard();
}

/* Gone, for this call. Guarded; it leaves the reason. */
static int is_gone(int call)
{
    if (d.gone != GONE_ALL && d.gone != call) return 0;
    SetLastError((DWORD)d.gone_error);
    return 1;
}

/* The same of a read or a write, which may also fail and work again. */
static int has_failed(int way, OVERLAPPED *call)
{
    if (!is_gone(way)) {
        if (d.fails == 0) return 0;
        d.fails--;
    }
    if (d.fails_late) end_call(call, (DWORD)d.gone_error, 0);
    SetLastError(d.fails_late ? ERROR_IO_PENDING : (DWORD)d.gone_error);
    return 1;
}

static void plug_in(void)
{
    memset(&d, 0, sizeof d);
    d.room = HOLD;
    memset(&g_dcb, 0, sizeof g_dcb);
    g_dcb.DCBlength = sizeof g_dcb;
    g_dcb.BaudRate = 1200;
    g_dcb.ByteSize = 8;
    g_in_count = 0;
    g_errors = 0;
    g_mask = g_happened = 0;
    g_wait = g_write = g_read = NULL;
}

static void far_sends(const char *bytes, int count)
{
    guard();
    memcpy(g_in + g_in_count, bytes, (size_t)count);
    g_in_count += count;
    happen(EV_RXCHAR);
    unguard();
}

static void lines_become(int lines)
{
    int moved;
    guard();
    moved = d.lines ^ lines;
    d.lines = lines;
    happen(((moved & SRX_SIGNAL_CTS) ? EV_CTS : 0) | ((moved & SRX_SIGNAL_DSR) ? EV_DSR : 0) |
           ((moved & SRX_SIGNAL_DCD) ? EV_RLSD : 0) | ((moved & SRX_SIGNAL_RING) ? EV_RING : 0));
    unguard();
}

/* What its driver holds goes out, up to `count` bytes of it. */
static void device_sends(int count)
{
    int n;
    guard();
    n = count < d.kept_count ? count : d.kept_count;
    memcpy(d.sent + d.sent_count, d.kept, (size_t)n);
    memmove(d.kept, d.kept + n, (size_t)(d.kept_count - n));
    d.sent_count += n;
    d.kept_count -= n;
    if (g_write != NULL) {
        n = g_writing_count - g_writing_sent;
        if (n > count) n = count;
        memcpy(d.sent + d.sent_count, g_writing + g_writing_sent, (size_t)n);
        d.sent_count += n;
        g_writing_sent += n;
        if (g_writing_sent == g_writing_count) {
            end_call(g_write, 0, g_writing_count);
            g_write = NULL;
        }
    }
    if (d.kept_count == 0 && g_write == NULL && !d.no_empty) happen(EV_TXEMPTY);
    unguard();
}

static int device_holds(void) { return IS(d.kept_count > 0 || g_write != NULL); }

/* The write on its way fails when one byte of it has gone. */
static void fails_after_one(void)
{
    guard();
    if (g_write != NULL) {
        d.sent[d.sent_count++] = g_writing[g_writing_sent++];
        end_call(g_write, (DWORD)d.gone_error, g_writing_sent);
        g_write = NULL;
    }
    unguard();
}

static void leak(void)
{
    int leaks;
    guard();
    leaks = d.leaks;
    unguard();
    if (leaks) device_sends(1);
}

/* Pulled out: the calls on their way end, and those that follow fail. */
static void pull_out(int how, int error)
{
    guard();
    d.gone = how;
    d.gone_error = error;
    if (g_write != NULL) end_call(g_write, (DWORD)error, g_writing_sent);
    if (g_wait != NULL && how == GONE_ALL) end_call(g_wait, (DWORD)error, 0);
    if (g_wait != NULL && how == GONE_ALL) g_wait = NULL;
    g_write = NULL;
    unguard();
}

static HANDLE dev_create(const wchar_t *path, DWORD access, DWORD share, SECURITY_ATTRIBUTES *security, DWORD how,
                         DWORD flags, HANDLE template_file)
{
    (void)security;
    (void)template_file;
    if (d.open_error != 0) {
        SetLastError((DWORD)d.open_error);
        return INVALID_HANDLE_VALUE;
    }
    if (wcscmp(path, L"\\\\.\\COM5") != 0 || access != (GENERIC_READ | GENERIC_WRITE) || share != 0 ||
        how != OPEN_EXISTING || flags != FILE_FLAG_OVERLAPPED)
        d.misuse++;
    d.opens++;
    d.dtr = d.rts = 0;
    g_handle = CreateEventW(NULL, TRUE, FALSE, NULL);
    holds(1);
    return g_handle;
}

static BOOL dev_close(HANDLE h)
{
    BOOL closed;
    guard();
    if (h == g_handle) {
        d.closes++;
        g_handle = NULL;
        /* a call was left behind */
        if ((g_wait != NULL && !d.never_tells) || ((g_write != NULL || g_read != NULL) && !d.never_ends)) d.misuse++;
    }
    closed = CloseHandle(h);
    if (closed) g_held--;
    else d.misuse++; /* it was closed before */
    unguard();
    return closed;
}

static BOOL dev_get_state(HANDLE h, DCB *into)
{
    on_device(h);
    if (into->DCBlength != sizeof *into) d.misuse++;
    if (d.not_serial) {
        SetLastError(ERROR_INVALID_FUNCTION);
        return FALSE;
    }
    if (d.telling_error != 0 && d.tells-- <= 0) {
        SetLastError((DWORD)d.telling_error);
        return FALSE;
    }
    *into = g_dcb;
    return TRUE;
}

static BOOL dev_set_state(HANDLE h, DCB *want)
{
    on_device(h);
    if (want->DCBlength != sizeof *want) d.misuse++;
    if (d.settings_error != 0) {
        SetLastError((DWORD)d.settings_error);
        return FALSE;
    }
    guard();
    g_dcb = *want;
    d.dtr = want->fDtrControl == DTR_CONTROL_ENABLE;
    d.rts = want->fRtsControl == RTS_CONTROL_ENABLE;
    unguard();
    return TRUE;
}

static BOOL dev_setup(HANDLE h, DWORD in, DWORD out)
{
    on_device(h);
    if (in >= 4096 && out >= 4096) d.set_up = 1; /* a tenth of a second of a fast port */
    return TRUE;
}

/* A read that returns at once with what there is, and a write that ends
 * when it is done: nothing else will do. */
static BOOL dev_timeouts(HANDLE h, COMMTIMEOUTS *t)
{
    on_device(h);
    if (t->ReadIntervalTimeout != MAXDWORD || t->ReadTotalTimeoutMultiplier != 0 || t->ReadTotalTimeoutConstant != 0 ||
        t->WriteTotalTimeoutMultiplier != 0 || t->WriteTotalTimeoutConstant != 0)
        d.misuse++;
    d.timed = 1;
    return TRUE;
}

static BOOL dev_purge(HANDLE h, DWORD what)
{
    on_device(h);
    guard();
    if (what & PURGE_RXCLEAR) g_in_count = 0;
    if (what & PURGE_TXCLEAR) {
        d.kept_count = 0;
        d.flushes++;
    }
    if ((what & PURGE_TXABORT) && g_write != NULL && !d.no_abort && !d.never_ends) {
        end_call(g_write, ERROR_OPERATION_ABORTED, g_writing_sent);
        g_write = NULL;
    }
    unguard();
    return TRUE;
}

static BOOL dev_clear_error(HANDLE h, DWORD *errors, COMSTAT *stat)
{
    on_device(h);
    leak();
    guard();
    d.counted++;
    if (is_gone(GONE_LINES)) {
        unguard();
        return FALSE;
    }
    *errors = g_errors;
    g_errors = 0;
    if (stat != NULL) {
        memset(stat, 0, sizeof *stat);
        stat->cbInQue = (DWORD)g_in_count;
        stat->cbOutQue = (DWORD)(d.kept_count + (g_write != NULL && !d.counts_none ? g_writing_count - g_writing_sent : 0));
    }
    unguard();
    return TRUE;
}

/* A new mask ends the wait for the old one, with nothing. */
static BOOL dev_set_mask(HANDLE h, DWORD mask)
{
    on_device(h);
    guard();
    g_mask = mask;
    g_happened = 0;
    if (g_wait != NULL && !d.never_tells) {
        *g_wait_into = 0;
        end_call(g_wait, 0, 4);
        g_wait = NULL;
    }
    unguard();
    return TRUE;
}

static BOOL dev_wait_event(HANDLE h, DWORD *into, OVERLAPPED *call)
{
    on_device(h);
    on_record(call);
    guard();
    if (is_gone(GONE_ALL)) {
        unguard();
        return FALSE;
    }
    if (g_wait != NULL) d.misuse++; /* one at a time */
    if (g_happened != 0 || d.tells_nothing) {
        *into = g_happened;
        g_happened = 0;
        end_call(call, 0, 4);
        unguard();
        return TRUE;
    }
    g_wait = call;
    g_wait_into = into;
    call->Internal = STATUS_PENDING;
    unguard();
    SetLastError(ERROR_IO_PENDING);
    return FALSE;
}

static BOOL dev_result(HANDLE h, OVERLAPPED *call, DWORD *count, BOOL wait)
{
    DWORD error;
    on_device(h);
    if (wait) WaitForSingleObject(call->hEvent, INFINITE);
    guard();
    error = (DWORD)call->Internal;
    *count = (DWORD)call->InternalHigh;
    unguard();
    if (error == 0) return TRUE;
    SetLastError(error == STATUS_PENDING ? ERROR_IO_INCOMPLETE : error);
    return FALSE;
}

static BOOL dev_read(HANDLE h, void *into, DWORD max, DWORD *got, OVERLAPPED *call)
{
    int count, pends;
    on_device(h);
    on_record(call);
    guard();
    d.asked++;
    if (has_failed(GONE_READ, call)) {
        unguard();
        return FALSE;
    }
    if (g_read != NULL) d.misuse++; /* the same record for two calls */
    if (!d.timed || !d.set_up) d.misuse++;
    if (d.keeps_reads) {
        g_read = call;
        g_read_into = (unsigned char *)into;
        g_read_max = (int)max;
        call->Internal = STATUS_PENDING;
        unguard();
        SetLastError(ERROR_IO_PENDING);
        return FALSE;
    }
    count = hand_over((unsigned char *)into, (int)max);
    pends = d.reads_pend;
    end_call(call, 0, count);
    unguard();
    meet(IN_READ);
    if (pends) {
        SetLastError(ERROR_IO_PENDING);
        return FALSE;
    }
    *got = (DWORD)count;
    return TRUE;
}

static BOOL dev_write(HANDLE h, const void *bytes, DWORD count, DWORD *wrote, OVERLAPPED *call)
{
    on_device(h);
    on_record(call);
    meet(IN_WRITE);
    guard();
    d.asked++;
    if (has_failed(GONE_WRITE, call)) {
        unguard();
        return FALSE;
    }
    if (g_write != NULL) d.misuse++; /* the same record for two calls */
    if (d.pends && d.keeps) {
        memcpy(g_writing, bytes, count);
        g_writing_count = (int)count;
        g_writing_sent = 0;
        g_write = call;
        call->Internal = STATUS_PENDING;
        unguard();
        SetLastError(ERROR_IO_PENDING);
        return FALSE;
    }
    *wrote = (DWORD)take((const unsigned char *)bytes, (int)count);
    end_call(call, 0, (int)*wrote);
    unguard();
    return TRUE;
}

static BOOL dev_cancel(HANDLE h, OVERLAPPED *only)
{
    on_device(h);
    guard();
    if (g_write != NULL && !d.never_ends && (only == NULL || only == g_write)) {
        end_call(g_write, ERROR_OPERATION_ABORTED, g_writing_sent);
        g_write = NULL;
    }
    if (g_wait != NULL && !d.never_tells && (only == NULL || only == g_wait)) {
        end_call(g_wait, ERROR_OPERATION_ABORTED, 0);
        g_wait = NULL;
    }
    unguard();
    if (!d.never_ends && (only == NULL || only == g_read)) read_ends(ERROR_OPERATION_ABORTED);
    return TRUE;
}

/* The record of a call that is still on its way is the driver's to write
 * to: memory that holds it is not to be given back. */
static int is_in(const void *record, const void *block)
{
    const char *r = (const char *)record, *b = (const char *)block;
    return r != NULL && r >= b && r < b + HOLD;
}

static void dev_free(void *block)
{
    guard();
    if (block != NULL && (is_in(g_write, block) || is_in(g_read, block) || is_in(g_wait, block))) d.misuse++;
    if (block != NULL) g_held--;
    unguard();
    free(block);
}

static BOOL dev_lines(HANDLE h, DWORD *into)
{
    int lines;
    on_device(h);
    guard();
    if (!is_test_thread()) {
        d.looks++;
        d.rounds++; /* the library asks for the lines every time round */
    }
    if (d.lines < 0 || is_gone(GONE_LINES)) {
        unguard();
        SetLastError(ERROR_INVALID_FUNCTION);
        return FALSE;
    }
    lines = d.lines;
    unguard();
    *into = ((lines & SRX_SIGNAL_CTS) ? MS_CTS_ON : 0) | ((lines & SRX_SIGNAL_DSR) ? MS_DSR_ON : 0) |
            ((lines & SRX_SIGNAL_DCD) ? MS_RLSD_ON : 0) | ((lines & SRX_SIGNAL_RING) ? MS_RING_ON : 0);
    meet(IN_LINES);
    return TRUE;
}

static BOOL dev_escape(HANDLE h, DWORD what)
{
    on_device(h);
    guard();
    if (d.no_lines) {
        unguard();
        SetLastError(ERROR_INVALID_FUNCTION);
        return FALSE;
    }
    if (what == SETDTR || what == CLRDTR) d.dtr = what == SETDTR;
    if (what == SETRTS || what == CLRRTS) d.rts = what == SETRTS;
    unguard();
    return TRUE;
}

static int holds_break(void)
{
    int holds;
    guard();
    holds = d.break_waits;
    unguard();
    return holds;
}

static BOOL dev_break(HANDLE h, int on)
{
    on_device(h);
    if (set_break(on)) return TRUE;
    SetLastError(ERROR_INVALID_FUNCTION);
    return FALSE;
}

static uintptr_t dev_thread(void *security, unsigned stack, unsigned(__stdcall *run)(void *), void *arg, unsigned flags,
                            unsigned *id)
{
    uintptr_t thread = d.no_thread ? 0 : _beginthreadex(security, stack, run, arg, flags, id);
    if (thread != 0) holds(1);
    return thread;
}

static DWORD dev_wait(DWORD count, const HANDLE *of, BOOL all, DWORD ms)
{
    const double since = srxi_monotonic_us();
    DWORD result;
    int fails;
    guard();
    fails = g_wait_fails;
    unguard();
    if (fails) return WAIT_FAILED;
    result = WaitForMultipleObjects(count, of, all, ms);
    if (result == WAIT_TIMEOUT) waited(since, ms * 1000.0);
    return result;
}

static DWORD dev_wait_one(HANDLE of, DWORD ms)
{
    const double since = srxi_monotonic_us();
    DWORD result = WaitForSingleObject(of, ms);
    if (result == WAIT_TIMEOUT) waited(since, ms * 1000.0);
    return result;
}

static void dev_sleep(DWORD ms)
{
    const double since = srxi_monotonic_us();
    Sleep(ms);
    waited(since, ms * 1000.0);
}

static void *dev_calloc(size_t count, size_t size)
{
    void *block = d.no_memory ? NULL : calloc(count, size);
    if (block != NULL) holds(1);
    return block;
}

static HANDLE dev_event(SECURITY_ATTRIBUTES *security, BOOL by_hand, BOOL is_set, const wchar_t *name)
{
    HANDLE event;
    if (d.events_left > 0 && --d.events_left == 0) return NULL;
    event = CreateEventW(security, by_hand, is_set, name);
    if (event != NULL) holds(1);
    return event;
}

    #define CreateEventW dev_event
    #define CreateFileW dev_create
    #define CloseHandle dev_close
    #define GetCommState dev_get_state
    #define SetCommState dev_set_state
    #define SetupComm dev_setup
    #define SetCommTimeouts dev_timeouts
    #define PurgeComm dev_purge
    #define ClearCommError dev_clear_error
    #define SetCommMask dev_set_mask
    #define WaitCommEvent dev_wait_event
    #define WaitForMultipleObjects dev_wait
    #define WaitForSingleObject dev_wait_one
    #define Sleep dev_sleep
    #define GetOverlappedResult dev_result
    #define ReadFile dev_read
    #define WriteFile dev_write
    #define CancelIoEx dev_cancel
    #define GetCommModemStatus dev_lines
    #define EscapeCommFunction dev_escape
    #define SetCommBreak(h) dev_break(h, 1)
    #define ClearCommBreak(h) dev_break(h, 0)
    #define _beginthreadex dev_thread
    #define calloc dev_calloc
    #define free dev_free

    #include "../src/serial_win.c"

    #undef CloseHandle
    #undef CreateEventW
    #undef calloc
    #undef free


static int held_open(void)
{
    int count;
    guard();
    count = g_held;
    unguard();
    return count;
}

#else
/* ------------------------------------------------------------------------- */
/* Linux and macOS                                                            */
/* ------------------------------------------------------------------------- */

    #define NAME "/dev/ttyMADEUP"
    #define RADIO "/dev/rfcomm77" /* on Linux, a Bluetooth port */
    #define BY_ID "/dev/serial/by-id/usb-made_up-if00" /* a link that leads to the first */
    #define FAR_OFF "/dev/far-off"                     /* one that leads to a path too long for a port's name */

static pthread_mutex_t g_guard = PTHREAD_MUTEX_INITIALIZER;
static pthread_t g_test_thread;
static void guard(void) { pthread_mutex_lock(&g_guard); }
static void unguard(void) { pthread_mutex_unlock(&g_guard); }
static int is_test_thread(void) { return pthread_equal(pthread_self(), g_test_thread); }

/* What arrives comes through a pair of sockets, so that poll, select and
 * read are the system's own. What goes out ends in d. */
static int g_far = -1, g_near = -1;
static int g_fd = -1; /* the open device: a copy of g_near */
static struct termios g_termios;
static int g_lock_error; /* EWOULDBLOCK: another program has it */
static int g_no_pipe;
static int g_pipe_from;  /* the pipe's descriptors are at least this */
static int g_wait_error; /* what poll or select fails with */
    #if defined(__linux__)
static struct serial_icounter_struct g_counts;
static struct timespec g_wall;  /* what the clock on the wall showed when the device came, */
static double g_wall_from;      /* and when that was, on the library's clock (0: it stands still) */
static struct timespec g_node;  /* when the device's node was made, on the wall's (0: it has none) */
    #endif

/* A call that went well may leave any number in errno, and here it leaves
 * the worst one. */
static int well(int result, int number)
{
    errno = number;
    return result;
}

static int is_gone(int call)
{
    if (d.gone != GONE_ALL && d.gone != call) return 0;
    errno = d.gone_error;
    return 1;
}

/* The device, or something else that the library has open: the pipe that
 * wakes its thread. */
static int is_device(int fd)
{
    int is;
    guard();
    is = fd == g_fd;
    unguard();
    return is;
}

static int can_wait(void)
{
    int error;
    guard();
    d.rounds++;
    error = g_wait_error;
    unguard();
    errno = error;
    return error == 0;
}

/* Whether the system says that the device takes more. Linux does not before
 * fewer than 256 bytes are left of what it has. */
static int has_room(void)
{
    int has;
    guard();
    has = !d.keeps || d.kept_count < d.room;
    #if defined(__linux__)
    if (d.kept_count >= 256) has = 0;
    #endif
    if (d.eager) has = 1;
    unguard();
    return has;
}

static void plug_in(void)
{
    int pair[2];
    if (g_far >= 0) close(g_far);
    if (g_near >= 0) close(g_near);
    if (socketpair(AF_UNIX, SOCK_STREAM, 0, pair) != 0) {
        printf("FAIL there is no pair of sockets to test with\n");
        exit(1);
    }
    g_near = fcntl(pair[0], F_DUPFD, 3); /* 0 is for the library (test_nought) */
    g_far = fcntl(pair[1], F_DUPFD, 3);
    close(pair[0]);
    close(pair[1]);
    fcntl(g_near, F_SETFL, O_NONBLOCK);
    memset(&d, 0, sizeof d);
    d.room = HOLD;
    memset(&g_termios, 0, sizeof g_termios);
    g_termios.c_cflag = CS8 | CREAD;
    g_lock_error = g_no_pipe = g_pipe_from = g_wait_error = 0;
    #if defined(__linux__)
    memset(&g_counts, 0, sizeof g_counts);
    memset(&g_wall, 0, sizeof g_wall);
    memset(&g_node, 0, sizeof g_node);
    g_wall_from = 0.0;
    #endif
}

static void far_sends(const char *bytes, int count)
{
    if (write(g_far, bytes, (size_t)count) != count) printf("NOTE the test could not send its bytes\n");
}

static void lines_become(int lines)
{
    guard();
    d.lines = lines;
    unguard();
}

static void device_sends(int count)
{
    guard();
    if (count > d.kept_count) count = d.kept_count;
    memcpy(d.sent + d.sent_count, d.kept, (size_t)count);
    memmove(d.kept, d.kept + count, (size_t)(d.kept_count - count));
    d.sent_count += count;
    d.kept_count -= count;
    unguard();
}

static int device_holds(void) { return IS(d.kept_count > 0); }

static void leak(void)
{
    int leaks;
    guard();
    leaks = d.leaks;
    unguard();
    if (leaks) device_sends(1);
}

static void pull_out(int how, int error)
{
    guard();
    d.gone = how;
    d.gone_error = error;
    unguard();
    if (how == GONE_QUIET) {
        close(g_far);
        g_far = -1;
    }
}

static int dev_open(const char *path, int flags, ...)
{
    if (srxi_monotonic_us() < d.given_at) {
        d.refusals++;
        return well(-1, d.given_error);
    }
    if (d.open_error != 0) return well(-1, d.open_error);
    if ((strcmp(path, NAME) != 0 && strcmp(path, RADIO) != 0) || (flags & O_ACCMODE) != O_RDWR || !(flags & O_NOCTTY) || !(flags & O_NONBLOCK) ||
        !(flags & O_CLOEXEC))
        d.misuse++;
    d.opens++;
    g_fd = fcntl(g_near, (flags & O_CLOEXEC) ? F_DUPFD_CLOEXEC : F_DUPFD, d.number_from);
    return well(g_fd, EACCES);
}

    #if defined(__linux__)
static int dev_clock(clockid_t which, struct timespec *into)
{
    long long ns = g_wall.tv_nsec;
    if (which != CLOCK_REALTIME) d.misuse++;
    if (g_wall_from != 0.0) ns += (long long)((srxi_monotonic_us() - g_wall_from) * 1000.0);
    into->tv_sec = g_wall.tv_sec + (time_t)(ns / 1000000000);
    into->tv_nsec = (long)(ns % 1000000000);
    return 0;
}

static int dev_stat(const char *path, struct stat *into)
{
    if (strcmp(path, NAME) != 0) d.misuse++;
    if (g_node.tv_sec == 0) return well(-1, ENOENT);
    memset(into, 0, sizeof *into);
    into->st_ctim = g_node;
    return 0;
}
        #define clock_gettime dev_clock
        #define stat(path, into) dev_stat(path, into) /* and not the struct of that name */
    #endif

static char *dev_resolve(const char *path, char *into)
{
    if (strcmp(path, NAME) == 0 || strcmp(path, BY_ID) == 0) return strcpy(into, NAME);
    if (strcmp(path, FAR_OFF) == 0) {
        memset(into, 'f', 300);
        into[0] = '/';
        into[300] = 0;
        return into;
    }
    into[0] = '?'; /* what is in it then, no system says */
    into[1] = 0;
    errno = ENOENT;
    return NULL;
}

static int dev_close(int fd)
{
    int closed;
    guard();
    if (fd == g_fd) {
        d.closes++;
        g_fd = -1;
    }
    closed = close(fd);
    if (closed != 0) d.misuse++; /* it was closed before, and might be another's by now */
    unguard();
    return closed;
}

/* A call that reaches the device is for the device that is open. */
static void on_device(int fd)
{
    guard();
    if (fd < 0 || fd != g_fd) d.misuse++;
    unguard();
}

static int dev_isatty(int fd)
{
    on_device(fd);
    return well(!d.not_serial, ENOTTY);
}

static int dev_flock(int fd, int what)
{
    on_device(fd);
    if (!(what & LOCK_EX)) return 0;
    if (!(what & LOCK_NB)) d.misuse++; /* it would wait for the other program */
    return g_lock_error != 0 ? well(-1, g_lock_error) : well(0, EWOULDBLOCK);
}

static int dev_get(int fd, struct termios *into)
{
    on_device(fd);
    if (d.telling_error != 0 && d.tells-- <= 0) return well(-1, d.telling_error);
    *into = g_termios;
    return well(0, EINVAL);
}

static int dev_set(int fd, int when, const struct termios *want)
{
    on_device(fd);
    (void)when;
    if (d.settings_error != 0) return well(-1, d.settings_error);
    guard();
    /* the library wants both of every port: without them these are not the
     * settings that the device told, changed, but some that nobody made */
    if (!(want->c_cflag & CREAD) || !(want->c_cflag & CLOCAL)) d.misuse++;
    g_termios = *want;
    unguard();
    return well(0, EINVAL);
}

/* Linux waits for what the chip has, and with flow control on that may be
 * for as long as the other end likes. */
static int holds_break(void)
{
    int holds;
    guard();
    holds = d.break_waits && ((g_termios.c_cflag & CRTSCTS) || (g_termios.c_iflag & IXON));
    unguard();
    return holds;
}

static int dev_flush(int fd, int what)
{
    unsigned char scrap[256];
    on_device(fd);
    if (what == TCIFLUSH || what == TCIOFLUSH) {
        while (read(fd, scrap, sizeof scrap) > 0) {
        }
    }
    if (what == TCOFLUSH || what == TCIOFLUSH) {
        guard();
        if (!d.no_flush) d.kept_count = 0;
        d.flushes++;
        unguard();
    }
    return 0;
}

static ssize_t dev_read(int fd, void *into, size_t max)
{
    ssize_t got;
    int error;
    if (!is_device(fd)) return read(fd, into, max);
    guard();
    d.asked++;
    if (is_gone(GONE_READ)) {
        unguard();
        return -1;
    }
    unguard();
    if (d.ends) return well(0, EAGAIN);
    got = read(fd, into, d.sips && max > 1 ? 1 : max);
    error = errno;
    if (got > 0) meet(IN_READ);
    errno = got >= 0 ? EAGAIN : error;
    return got;
}

static ssize_t dev_write(int fd, const void *bytes, size_t count)
{
    int took;
    if (!is_device(fd)) return write(fd, bytes, count);
    meet(IN_WRITE);
    guard();
    d.asked++;
    if (is_gone(GONE_WRITE)) {
        unguard();
        return -1;
    }
    took = take((const unsigned char *)bytes, (int)count);
    if (took <= 0) d.pressed++;
    unguard();
    return took > 0 ? well(took, EIO) : well(-1, EAGAIN);
}

static int dev_ioctl(int fd, unsigned long request, ...)
{
    va_list args;
    void *arg;
    int *number, lines, no;
    va_start(args, request);
    arg = va_arg(args, void *);
    va_end(args);
    number = (int *)arg;
    on_device(fd);
    if (request == (unsigned long)TIOCMGET) {
        guard();
        if (is_gone(GONE_LINES)) {
            unguard();
            return -1;
        }
        lines = d.lines;
        if (!is_test_thread()) d.looks++;
        unguard();
        if (lines < 0) {
            errno = ENOTTY;
            return -1;
        }
        *number = ((lines & SRX_SIGNAL_CTS) ? TIOCM_CTS : 0) | ((lines & SRX_SIGNAL_DSR) ? TIOCM_DSR : 0) |
                  ((lines & SRX_SIGNAL_DCD) ? TIOCM_CAR : 0) | ((lines & SRX_SIGNAL_RING) ? TIOCM_RNG : 0);
        meet(IN_LINES);
        return well(0, ENXIO);
    }
    if (request == (unsigned long)TIOCMBIS || request == (unsigned long)TIOCMBIC) {
        guard();
        no = d.no_lines;
        if (!no && (*number & TIOCM_DTR)) d.dtr = request == (unsigned long)TIOCMBIS;
        if (!no && (*number & TIOCM_RTS)) d.rts = request == (unsigned long)TIOCMBIS;
        unguard();
        if (!no) return 0;
        errno = ENOTTY;
        return -1;
    }
    if (request == (unsigned long)TIOCSBRK || request == (unsigned long)TIOCCBRK)
        return set_break(request == (unsigned long)TIOCSBRK) ? well(0, EIO) : well(-1, ENOTTY);
    if (request == (unsigned long)TIOCEXCL || request == (unsigned long)TIOCNXCL) {
        guard();
        d.ours = request == (unsigned long)TIOCEXCL;
        unguard();
        return 0;
    }
    if (request == (unsigned long)TIOCOUTQ) {
        leak();
        guard();
        d.counted++;
        *number = d.kept_count;
        unguard();
        return 0;
    }
    if (request == (unsigned long)FIONREAD) return ioctl(fd, FIONREAD, number);
    #if defined(__APPLE__)
    if (request == (unsigned long)IOSSIOSPEED) d.own_speed = (int)*(speed_t *)arg;
    #endif
    #if defined(__linux__)
    if (request == (unsigned long)TIOCGICOUNT) {
        guard();
        no = d.no_counts;
        if (!no) *(struct serial_icounter_struct *)arg = g_counts;
        unguard();
        if (!no) return 0;
        errno = ENOTTY;
        return -1;
    }
    #endif
    return 0;
}

static int move_up(int ends[2], int how)
{
    int i, higher;
    for (i = 0; i < 2; i++) {
        higher = fcntl(ends[i], how, g_pipe_from);
        close(ends[i]);
        ends[i] = higher;
    }
    return ends[1] < 0 ? -1 : 0;
}

    #if defined(__linux__)
int srxi_linux_set_speed(int fd, int baud)
{
    on_device(fd);
    d.own_speed = baud;
    return 1;
}
int srxi_linux_get_speed(int fd)
{
    (void)fd;
    return 0;
}

/* Writable means that the driver has room, which it can come to have while
 * the thread waits for it. */
static int dev_poll(struct pollfd *p, nfds_t count, int ms)
{
    const short asked = p[0].events;
    const double since = srxi_monotonic_us(), until = since + ms * 1000.0;
    int ready;
    if (!can_wait()) return -1;
    while ((asked & POLLOUT) && !has_room() && srxi_monotonic_us() < until) {
        p[0].events = (short)(asked & ~POLLOUT);
        ready = poll(p, count, 1);
        if (ready != 0) return ready;
    }
    p[0].events = has_room() ? asked : (short)(asked & ~POLLOUT);
    ms = until > srxi_monotonic_us() ? (int)((until - srxi_monotonic_us() + 999.0) / 1000.0) : 0;
    ready = poll(p, count, ms);
    if (ready == 0) waited(since, until - since);
    if (ready > 0 && (p[0].revents & POLLOUT)) meet(IN_WAIT);
    if (ready > 0 && (p[0].revents & POLLIN)) meet(IN_COMING);
    if (ready >= 0) errno = EBADF;
    return ready;
}
        #define poll dev_poll

/* (this is how it naps) */
static int dev_select(int top, fd_set *in, fd_set *out, fd_set *odd, struct timeval *time)
{
    const double since = srxi_monotonic_us(), asked = (double)time->tv_sec * 1e6 + (double)time->tv_usec;
    int ready = select(top, in, out, odd, time);
    waited(since, asked);
    return ready;
}
        #define select dev_select

static int dev_pipe(int ends[2], int flags)
{
    int made = g_no_pipe ? well(-1, EMFILE) : pipe2(ends, flags);
    return made == 0 && g_pipe_from ? move_up(ends, F_DUPFD_CLOEXEC) : made;
}
        #define pipe2 dev_pipe
    #else
static int dev_select(int top, fd_set *in, fd_set *out, fd_set *odd, struct timeval *time)
{
    const double since = srxi_monotonic_us(), asked = (double)time->tv_sec * 1e6 + (double)time->tv_usec;
    int ready;
    if (in != NULL && !can_wait()) return -1; /* (a nap has nothing to wait for) */
    if (out != NULL && !has_room()) FD_ZERO(out);
    ready = select(top, in, out, odd, time);
    if (ready == 0) waited(since, asked);
    if (ready > 0 && out != NULL && FD_ISSET(g_fd, out)) meet(IN_WAIT);
    if (ready > 0 && in != NULL && FD_ISSET(g_fd, in)) meet(IN_COMING);
    if (ready >= 0) errno = EBADF;
    return ready;
}
        #define select dev_select

static int dev_pipe(int ends[2])
{
    int made = g_no_pipe ? well(-1, EMFILE) : pipe(ends);
    return made == 0 && g_pipe_from ? move_up(ends, F_DUPFD) : made;
}
        #define pipe dev_pipe
    #endif

static int dev_thread(pthread_t *thread, const pthread_attr_t *how, void *(*run)(void *), void *arg)
{
    return d.no_thread ? EAGAIN : pthread_create(thread, how, run, arg);
}

static void *dev_calloc(size_t count, size_t size) { return d.no_memory ? NULL : calloc(count, size); }

    #define realpath dev_resolve
    #define open dev_open
    #define close dev_close
    #define isatty dev_isatty
    #define flock(fd, what) dev_flock(fd, what)
    #define tcgetattr dev_get
    #define tcsetattr dev_set
    #define tcflush dev_flush
    #define read dev_read
    #define write dev_write
    #define ioctl dev_ioctl
    #define pthread_create dev_thread
    #define calloc dev_calloc

    #include "../src/serial_posix.c"

    #undef realpath
    #undef close
    #undef read
    #undef write
    #undef calloc
    #undef stat
    #undef clock_gettime

/* What this program holds of the system's, and what of that another program
 * gets that a stack starts (shell, open process). */
    #define HIGHEST (FD_SETSIZE + 64)
static int held_open(void)
{
    int fd, count = 0;
    for (fd = 0; fd < HIGHEST; fd++) count += fcntl(fd, F_GETFD) != -1;
    return count;
}
static int handed_down(void)
{
    int fd, count = 0, flags;
    for (fd = 0; fd < HIGHEST; fd++) {
        flags = fcntl(fd, F_GETFD);
        count += flags != -1 && !(flags & FD_CLOEXEC);
    }
    return count;
}

#endif

/* ------------------------------------------------------------------------- */
/* asking                                                                     */
/* ------------------------------------------------------------------------- */

static int g_left = 0; /* what a driver keeps for good, and the library leaves to it */
static unsigned char g_lots[15 * SRX_OUT_CHUNK]; /* more than goes to a driver at once */

static int says(const char *words)
{
    if (strcmp(srx_last_error(), words) == 0) return 1;
    printf("NOTE it says [%s]\n", srx_last_error());
    return 0;
}

/* The next event of the port, waited for: is it this one? */
static int next_is(int port, int kind, int value)
{
    double since = srxi_monotonic_us();
    while (srxi_monotonic_us() - since < 5000000.0) {
        if (srx_event_next(port)) {
            if (srx_event_kind(port) == kind && srx_event_value(port) == value) return 1;
            printf("NOTE the next event is %d, %d\n", srx_event_kind(port), srx_event_value(port));
            return 0;
        }
        a_moment(since);
    }
    printf("NOTE no event came\n");
    return 0;
}

/* Nothing happens at the port for four looks of its thread (for two at the
 * least, if the machine stood still meanwhile). */
static int is_quiet(int port)
{
    const double since = srxi_monotonic_us();
    int looks;
    guard();
    looks = d.looks;
    unguard();
    sleep_ms(FOUR_LOOKS);
    while (srx_status(port, 0) == 1.0 && IS(d.looks < looks + 2) && srxi_monotonic_us() - since < 5000000.0) a_moment(since);
    if (!srx_event_next(port)) return 1;
    printf("NOTE event %d, %d\n", srx_event_kind(port), srx_event_value(port));
    return 0;
}

/* No more often than twice in `every` microseconds, by the time that has
 * gone by: a machine that is busy stops a program for longer than it asked
 * to sleep. */
static double most_since(double before, double every) { return 2 + 2 * (srxi_monotonic_us() - before) / every; }

/* The port's thread goes round, but not in circles as fast as it can; nor
 * does it press a driver that takes no bytes, or gives none. */
static int goes_round(double every)
{
    double before = srxi_monotonic_us(), most;
    int rounds, asked;
    guard();
    d.rounds = d.asked = 0;
    unguard();
    sleep_ms(FOUR_LOOKS);
    do {
        a_moment(before);
        guard();
        rounds = d.rounds;
        asked = d.asked;
        unguard();
    } while (rounds == 0 && srxi_monotonic_us() - before < 5000000.0);
    most = most_since(before, every);
    if (rounds > 0 && rounds <= most && asked <= most) return 1;
    printf("NOTE the port's thread went round %d times, and asked its driver %d times\n", rounds, asked);
    return 0;
}

/* With nothing new to do it waits, and goes round forty times a second. */
static int is_calm(void) { return goes_round(25000.0); }

static int put(int port, const char *text) { return srx_write(port, (const unsigned char *)text, (int)strlen(text)); }

static int was_sent(const char *text)
{
    return IS(d.sent_count == (int)strlen(text) && memcmp(d.sent, text, strlen(text)) == 0);
}

static int reads(int port, const char *text)
{
    int count = srx_read(port, 0);
    return count == (int)strlen(text) && memcmp(srx_bytes(), text, (size_t)count) == 0;
}

/* ------------------------------------------------------------------------- */
/* the tests                                                                  */
/* ------------------------------------------------------------------------- */

/* One port, one name, whatever it was called by: so it is not opened twice. */
static void test_names(void)
{
    static const char *const names[] = {
#if defined(_WIN32)
        "COM5", "com5", "COM5:", "\\\\.\\COM5", "//./com5:", " COM5\t",
#else
        NAME, "ttyMADEUP", BY_ID, "serial/by-id/usb-made_up-if00", " " NAME "\n",
#endif
    };
    const int longest = NAME[0] == '/' ? 250 : 200; /* (/dev/ is put before it) */
    char many[300], words[400];
    int port, i;
    for (i = 0; i < (int)(sizeof names / sizeof names[0]); i++) {
        plug_in();
        port = srx_open(names[i], 9600);
        CHECK(port > 0);
        CHECK(strcmp(srx_name(port), NAME) == 0);
        CHECK(srx_open(NAME, 9600) == 0 && strstr(srx_last_error(), NAME " is already open here") != NULL);
        srx_close(port);
        port = srx_open(NAME, 9600);
        CHECK(port > 0);
        CHECK(srx_open(names[i], 9600) == 0 && strstr(srx_last_error(), NAME " is already open here") != NULL);
        srx_close(port);
        CHECK(d.opens == 2 && d.misuse == 0);
    }

    /* a name can be long, and too long */
    memset(many, 'X', sizeof many);
    many[longest] = 0;
    plug_in();
#if defined(_WIN32)
    d.open_error = ERROR_FILE_NOT_FOUND;
    snprintf(words, sizeof words, "there is no serial port named %s", many);
#else
    d.open_error = ENOENT;
    snprintf(words, sizeof words, "there is no serial port named /dev/%s", many);
#endif
    CHECK(srx_open(many, 9600) == 0);
    CHECK(says(words));
    many[longest] = 'X';
    many[longest + 1] = 0;
    CHECK(srx_open(many, 9600) == 0);
    CHECK(says("that port name is too long"));
#if !defined(_WIN32)
    /* a link to what is too long for a name is left as it was typed */
    CHECK(srx_open(FAR_OFF, 9600) == 0);
    CHECK(says("there is no serial port named " FAR_OFF));
#endif
    CHECK(d.opens == 0 && srx_open_count() == 0);
}

static void test_opening(void)
{
    static const struct {
        int error;
        const char *says;
    } k_refusals[] = {
#if defined(_WIN32)
        {ERROR_FILE_NOT_FOUND, "there is no serial port named COM5"},
        {ERROR_PATH_NOT_FOUND, "there is no serial port named COM5"},
        {ERROR_INVALID_NAME, "there is no serial port named COM5"},
        {ERROR_BAD_PATHNAME, "there is no serial port named COM5"},
        {ERROR_ACCESS_DENIED, "COM5 is in use by another program (or this user may not open it)"},
        {ERROR_SHARING_VIOLATION, "COM5 is in use by another program (or this user may not open it)"},
        {ERROR_GEN_FAILURE, "COM5 could not be opened (the device is not there)"},
        {ERROR_NOT_ENOUGH_MEMORY, "COM5 could not be opened (out of memory)"},
        {ERROR_INVALID_FUNCTION, "COM5 could not be opened (the device does not do that)"},
        {ERROR_INVALID_PARAMETER, "COM5 could not be opened (the device does not take that)"},
        {ERROR_BUSY, "COM5 is in use by another program (or this user may not open it)"},
        {ERROR_IO_DEVICE, "COM5 could not be opened (input/output error)"},
        {ERROR_DEV_NOT_EXIST, "COM5 could not be opened (the device is not there)"},
        {ERROR_SEM_TIMEOUT, "COM5 could not be opened (the device did not answer)"},
        {ERROR_TIMEOUT, "COM5 could not be opened (the device did not answer)"},
        {ERROR_NOT_FOUND, "COM5 could not be opened (the device could not be reached)"},
        {ERROR_HOST_DOWN, "COM5 could not be opened (the device could not be reached)"},
        {ERROR_HOST_UNREACHABLE, "COM5 could not be opened (the device could not be reached)"},
        {ERROR_NETWORK_UNREACHABLE, "COM5 could not be opened (the device could not be reached)"},
        {ERROR_CONNECTION_REFUSED, "COM5 could not be opened (the device refused the connection)"},
        {ERROR_NETNAME_DELETED, "COM5 could not be opened (the device ended the connection)"},
        {ERROR_CONNECTION_ABORTED, "COM5 could not be opened (the device ended the connection)"},
        {9999, "COM5 could not be opened (system error 9999)"},
    };
    static const struct {
        int error;
        const char *says;
    } k_words[] = {
        /* what an opening has whole sentences for, and the rest */
        {ERROR_FILE_NOT_FOUND, "there is no such device"},
        {ERROR_PATH_NOT_FOUND, "there is no such device"},
        {ERROR_ACCESS_DENIED, "access was denied"},
        {ERROR_SHARING_VIOLATION, "the device is busy"},
        {ERROR_BUSY, "the device is busy"},
        {ERROR_CRC, "input/output error"},
        {ERROR_NOT_SUPPORTED, "the device does not do that"},
        {ERROR_CALL_NOT_IMPLEMENTED, "the device does not do that"},
        {ERROR_BAD_COMMAND, "the device is not there"},
        {ERROR_DEVICE_NOT_CONNECTED, "the device is not there"},
        {ERROR_NOT_READY, "the device is not there"},
        {ERROR_DEVICE_REMOVED, "the device is not there"},
        {ERROR_NO_SUCH_DEVICE, "the device is not there"},
        {ERROR_INVALID_HANDLE, "the device is not there"},
        {ERROR_OPERATION_ABORTED, "the call was called off"},
        {ERROR_OUTOFMEMORY, "out of memory"},
#else
        {ENOENT, "there is no serial port named " NAME},
        {ENXIO, "there is no serial port named " NAME},
        {ENODEV, "there is no serial port named " NAME},
        {ENOTDIR, "there is no serial port named " NAME},
        {EBUSY, NAME " is in use by another program"},
        {EIO, NAME " could not be opened (input/output error)"},
        {EMFILE, NAME " could not be opened (too many files are open)"},
        {ENFILE, NAME " could not be opened (too many files are open)"},
        {ENOMEM, NAME " could not be opened (out of memory)"},
        {EINVAL, NAME " could not be opened (the device does not take that)"},
        {EHOSTDOWN, NAME " could not be opened (the device could not be reached)"},
        {EHOSTUNREACH, NAME " could not be opened (the device could not be reached)"},
        {ENETDOWN, NAME " could not be opened (the device could not be reached)"},
        {ENETUNREACH, NAME " could not be opened (the device could not be reached)"},
        {ETIMEDOUT, NAME " could not be opened (the device did not answer)"},
        {ECONNREFUSED, NAME " could not be opened (the device refused the connection)"},
        {9999, NAME " could not be opened (system error 9999)"},
    };
    static const struct {
        int error;
        const char *says;
    } k_words[] = {
        /* what an opening has whole sentences for */
        {ENOENT, "there is no such device"},
        {EACCES, "permission denied"},
        {EPERM, "permission denied"},
        {EBUSY, "the device is busy"},
        {ENOTTY, "the device does not do that"},
#endif
    };
    double before;
    int port, i;

    /* what lay in the port from before is nobody's, and what comes from
     * then on is this program's */
    plug_in();
    far_sends("left over", 9);
#if !defined(_WIN32)
    i = handed_down();
#endif
    before = srxi_monotonic_us();
    port = srx_open(NAME, 9600);
    CHECK(port > 0);
#if !defined(_WIN32)
    CHECK(handed_down() == i);
#endif
    CHECK(IS(d.dtr && d.rts));
    CHECK(srx_signals(port) == (DTR | RTS));
#if !defined(_WIN32)
    CHECK(IS(d.ours));
#endif
    CHECK(is_quiet(port));
    CHECK(srx_available(port) == 0);
    SOON(IS(d.looks > 0));
    CHECK(IS(d.looks <= most_since(before, 25000.0)));
    CHECK(is_calm());
    far_sends("news", 4);
    SOON(srx_available(port) == 4);
    CHECK(reads(port, "news"));
    CHECK(is_calm());
    srx_close(port);
    CHECK(d.opens == 1 && d.closes == 1 && !d.ours && d.misuse == 0);

    for (i = 0; i < (int)(sizeof k_refusals / sizeof k_refusals[0]); i++) {
        plug_in();
        d.open_error = k_refusals[i].error;
        CHECK(srx_open(NAME, 9600) == 0);
        CHECK(says(k_refusals[i].says));
    }
#if !defined(_WIN32)
    for (i = 0; i < 2; i++) {
        plug_in();
        d.open_error = i ? EPERM : EACCES;
        CHECK(srx_open(NAME, 9600) == 0);
        CHECK(strncmp(srx_last_error(), "this user may not open " NAME, 23 + sizeof NAME - 1) == 0);
    }
    plug_in();
    g_lock_error = EWOULDBLOCK;
    CHECK(srx_open(NAME, 9600) == 0);
    CHECK(says(NAME " is in use by another program"));
    CHECK(d.opens == 1 && d.closes == 1 && d.flushes == 0);
    plug_in();
    g_lock_error = ENOLCK; /* a system that has no lock for it does not say who else has the port */
    port = srx_open(NAME, 9600);
    CHECK(port > 0);
    srx_close(port);
    CHECK(d.opens == 1 && d.closes == 1 && d.misuse == 0);
    plug_in();
    g_no_pipe = 1;
    CHECK(srx_open(NAME, 9600) == 0);
    CHECK(says("the system gave no pipe to wake the port's thread with"));
    CHECK(d.opens == 1 && d.closes == 1);
#endif
#if defined(_WIN32)
    for (i = 1; i <= 4; i++) {
        plug_in();
        d.events_left = i;
        CHECK(srx_open(NAME, 9600) == 0);
        CHECK(says("the system gave no events to run the port with"));
        CHECK(d.opens == 1 && d.closes == 1 && d.misuse == 0);
    }
#endif
    /* it opens, and is no serial port: it is left as it was */
    plug_in();
    d.not_serial = 1;
    CHECK(srx_open(NAME, 9600) == 0);
    CHECK(says(NAME " is not a serial port"));
    CHECK(d.opens == 1 && d.closes == 1 && d.flushes == 0 && !d.dtr && d.misuse == 0);
    /* a device that takes no settings is given back, and so is one that
     * there is no thread for */
    plug_in();
#if defined(_WIN32)
    d.settings_error = ERROR_GEN_FAILURE;
#else
    d.settings_error = ENXIO;
#endif
    CHECK(srx_open(NAME, 9600) == 0);
    CHECK(says("the port refused those settings (the device is not there)"));
    CHECK(d.opens == 1 && d.closes == 1);
    for (i = 0; i < (int)(sizeof k_words / sizeof k_words[0]); i++) {
        char words[120];
        plug_in();
        d.settings_error = k_words[i].error;
        CHECK(srx_open(NAME, 9600) == 0);
        snprintf(words, sizeof words, "the port refused those settings (%s)", k_words[i].says);
        CHECK(says(words));
    }
    /* one that will not say what it has is given back too (on Windows it is
     * asked twice, and one that never says is no serial port); one that took
     * its settings and will not say so is taken at its word */
    plug_in();
#if defined(_WIN32)
    d.telling_error = ERROR_IO_DEVICE;
    d.tells = 1;
    CHECK(srx_open(NAME, 9600) == 0);
    CHECK(says("the system would not give the port's settings (input/output error)"));
    CHECK(d.opens == 1 && d.closes == 1 && d.misuse == 0);
#else
    d.telling_error = EIO;
    CHECK(srx_open(NAME, 9600) == 0);
    CHECK(says("the system would not give the port's settings (input/output error)"));
    CHECK(d.opens == 1 && d.closes == 1);
    plug_in();
    d.telling_error = EIO;
    d.tells = 1;
    port = srx_open(NAME, 9600);
    CHECK(port > 0);
    srx_close(port);
    CHECK(d.opens == 1 && d.closes == 1 && d.misuse == 0);
#endif
    plug_in();
    d.no_thread = 1;
    CHECK(srx_open(NAME, 9600) == 0);
    CHECK(says("the system would not start a thread for the port"));
    CHECK(d.opens == 1 && d.closes == 1 && d.misuse == 0);
    plug_in();
    d.no_memory = 1;
    CHECK(srx_open(NAME, 9600) == 0);
    CHECK(says("out of memory"));
    CHECK(d.opens == 0 && d.closes == 0);
    CHECK(srx_open_count() == 0);

    /* what it was opened with is what it goes back to: a speed that it is
     * refused leaves it at the one it had */
    plug_in();
    port = srx_open(NAME, 31250);
    CHECK(port > 0);
#if defined(_WIN32)
    CHECK(g_dcb.BaudRate == 31250);
    d.settings_error = ERROR_INVALID_PARAMETER;
#else
    CHECK(d.own_speed == 31250);
    d.own_speed = 0;
    d.settings_error = EINVAL;
#endif
    CHECK(!srx_set_baud(port, 9000000));
    CHECK(says("the port cannot do 9000000 baud"));
#if !defined(_WIN32)
    CHECK(d.own_speed == 31250);
#endif
    CHECK(srx_setting(port, 0) == 31250);
    srx_close(port);
    CHECK(d.misuse == 0);
}

#if defined(__linux__)
/* A board that was plugged in a moment ago is root's, until the system has
 * given it to the group of those who may use it. */
static void test_new_node(void)
{
    static const struct {
        int wall[2];   /* what the clock on the wall shows, in seconds and thousandths, */
        int runs;      /* and whether it goes on */
        int node[2];   /* when the node was made (0: there is none) */
        int error;     /* what this user is told, */
        int until;     /* and for how many ms */
        int then;      /* and what after that (0: the port is open) */
        int from, to;  /* so many ms go by, from and to, until the stack knows */
    } k_nodes[] = {
        {{1000, 900}, 1, {1000, 600}, EACCES, 150, 0, 150, 900}, /* made 0.3 seconds ago, in the same second */
        {{1001, 100}, 1, {1000, 800}, EPERM, 150, 0, 150, 900},  /* and in the one before */
        {{1000, 900}, 1, {1000, 600}, EPERM, 100, ENOENT, 100, 900}, /* and pulled out again */
        {{1000, 900}, 1, {1000, 600}, EACCES, 9999, 0, 650, 1700},   /* until it is a second old, and no longer */
        {{1000, 900}, 0, {1000, 600}, EACCES, 9999, 0, 950, 2000},   /* nor longer than a second, whatever the clocks say */
        {{1001, 900}, 1, {1000, 600}, EACCES, 9999, 0, 0, 400}, /* made 1.3 seconds ago: that is the last word */
        {{1002, 100}, 1, {1000, 800}, EPERM, 9999, 0, 0, 400},
        {{1000, 900}, 1, {1001, 200}, EACCES, 9999, 0, 0, 400}, /* not made yet: a clock was put back */
        {{1000, 900}, 1, {0, 0}, EACCES, 9999, 0, 0, 400},
        {{1000, 900}, 1, {1000, 600}, EBUSY, 9999, 0, 0, 400}, /* some other reason, which will not go by itself */
    };
    int i, n;
    for (i = 0; i < (int)(sizeof k_nodes / sizeof k_nodes[0]); i++) {
        int in_time = 0;
        for (n = 0; n < 3 && !in_time; n++) { /* one of three: the machine may have other things to do */
            double took;
            int port, opens;
            plug_in();
            g_wall.tv_sec = k_nodes[i].wall[0];
            g_wall.tv_nsec = k_nodes[i].wall[1] * 1000000L;
            g_node.tv_sec = k_nodes[i].node[0];
            g_node.tv_nsec = k_nodes[i].node[1] * 1000000L;
            took = srxi_monotonic_us();
            if (k_nodes[i].runs) g_wall_from = took;
            d.given_at = took + k_nodes[i].until * 1000.0;
            d.given_error = k_nodes[i].error;
            d.open_error = k_nodes[i].then;
            port = srx_open(NAME, 9600);
            took = (srxi_monotonic_us() - took) / 1000.0;
            opens = k_nodes[i].until < 9999 && k_nodes[i].then == 0;
            in_time = took >= k_nodes[i].from && took < k_nodes[i].to && (port > 0) == opens;
            if (port > 0) srx_close(port);
            else if (k_nodes[i].then == ENOENT) in_time = in_time && says("there is no serial port named " NAME);
            else if (k_nodes[i].error == EBUSY) in_time = in_time && says(NAME " is in use by another program");
            else in_time = in_time && strncmp(srx_last_error(), "this user may not open " NAME, 23 + sizeof NAME - 1) == 0;
            /* asked again a hundred times a second, not in circles */
            if (k_nodes[i].from == 0) CHECK(d.refusals == 1);
            else in_time = in_time && d.refusals > 1;
            CHECK(d.refusals <= took / 10.0 + 2);
            CHECK(d.misuse == 0);
            if (!in_time) printf("NOTE row %d: %.0f ms, %s\n", i, took, port > 0 ? "opened" : srx_last_error());
        }
        CHECK(in_time);
    }
}
#endif

static void test_lines(void)
{
    int port, i;
    plug_in();
    port = srx_open(NAME, 9600);
    for (i = 0; i < 4; i++) {
        lines_become(1 << i);
        CHECK(next_is(port, EVT_CTS + i, 1));
        CHECK(srx_signals(port) == ((1 << i) | DTR | RTS));
        lines_become(0);
        CHECK(next_is(port, EVT_CTS + i, 0));
        CHECK(srx_signals(port) == (DTR | RTS));
    }
    /* asked for before the port's thread has looked: told at once, and once */
    lines_become(SRX_SIGNAL_DSR);
    CHECK(srx_signals(port) == (SRX_SIGNAL_DSR | DTR | RTS));
    CHECK(next_is(port, EVT_CTS + 1, 1));
    CHECK(is_quiet(port));

    CHECK(srx_set_signal(port, 1, 0) && IS(!d.dtr && d.rts));
    CHECK(srx_set_signal(port, 2, 0) && IS(!d.dtr && !d.rts));
    CHECK(srx_set_signal(port, 1, 1) && IS(d.dtr && !d.rts));
    CHECK(srx_set_signal(port, 2, 1) && IS(d.dtr && d.rts));
    d.no_lines = 1;
    CHECK(!srx_set_signal(port, 1, 0));
    CHECK(says("the port would not set DTR (the device does not do that)"));
    CHECK(!srx_set_signal(port, 2, 0));
    CHECK(says("the port would not set RTS (the device does not do that)"));
    CHECK(srx_signals(port) == (SRX_SIGNAL_DSR | DTR | RTS));
    /* one that says no more how they are is taken to have them as they were */
    lines_become(-1);
    CHECK(is_quiet(port));
    CHECK(srx_signals(port) == (SRX_SIGNAL_DSR | DTR | RTS));
    CHECK(srx_status(port, 0) == 1.0);
    lines_become(0);
    CHECK(next_is(port, EVT_CTS + 1, 0));
    srx_close(port);

    /* a device with no lines at all is a port all the same */
    plug_in();
    d.lines = -1;
    d.no_lines = 1;
    port = srx_open(NAME, 9600);
    CHECK(port > 0);
    CHECK(is_quiet(port));
    CHECK(srx_signals(port) == (DTR | RTS));
    CHECK(srx_status(port, 0) == 1.0);
    srx_close(port);
    CHECK(d.misuse == 0);
}

/* So many breaks have been sent, and none is on. */
static int were_sent(int breaks) { return IS(d.breaks == breaks && !d.breaking); }

/* The break is on that is the so many-th. */
static int is_on(int breaks) { return IS(d.breaks == breaks && d.breaking); }

static void test_breaks(void)
{
    double before, all;
    int port, i, in_time, n = 0;
    plug_in();
    port = srx_open(NAME, 9600);
    CHECK(srx_set_signal(port, 3, 1));
    CHECK(srx_signals(port) == (DTR | RTS | BREAK));
    n++;
    SOON(is_on(n));
    sleep_ms(FOUR_LOOKS);
    CHECK(is_on(n) && srx_signals(port) == (DTR | RTS | BREAK));
    CHECK(is_calm());
    CHECK(srx_set_signal(port, 3, 0));
    CHECK(srx_signals(port) == (DTR | RTS));
    SOON(were_sent(n));
    CHECK(is_calm());

    for (i = 1; i <= 90; i = i == 1 ? 10 : i + 40) {
        before = srxi_monotonic_us();
        CHECK(srx_send_break(port, i));
        CHECK(srx_signals(port) == (DTR | RTS | BREAK) || srxi_monotonic_us() - before > i * 1000.0);
        n++;
        SOON(were_sent(n));
        CHECK(srxi_monotonic_us() - before >= i * 1000.0);
        CHECK(srx_signals(port) == (DTR | RTS));
    }
    CHECK(is_calm());
    /* nor is one much longer than it was meant to be: a short one does not
     * wait for the thread's next look (most of twenty, for the machine may
     * have other things to do), and a long one ends in its time (one of
     * three, for the same reason) */
    guard();
    d.rounds = 0;
    unguard();
    all = srxi_monotonic_us();
    for (i = in_time = 0; i < 20; i++) {
        before = from_now();
        CHECK(srx_send_break(port, 2));
        n++;
        SOON(were_sent(n));
        in_time += net(before) < 12000.0;
        sleep_ms(i);
    }
    CHECK(in_time >= 10);
    /* the thread sleeps until a break is over, and does not go round and
     * round for the last of its time */
    CHECK(IS(d.rounds <= 20 * 8 + most_since(all, 25000.0)));
    for (i = 0; i < 3; i++) {
        before = from_now();
        CHECK(srx_send_break(port, 200));
        n++;
        SOON(were_sent(n));
        if (net(before) < 380000.0) break;
    }
    CHECK(i < 3);
    /* one that is asked for while the port's thread is at something else
     * begins when that is done */
    meet_in(IN_LINES);
    meeting();
    CHECK(srx_send_break(port, 20));
    sleep_ms(60);
    CHECK(were_sent(n) && srx_signals(port) == (DTR | RTS | BREAK));
    part();
    n++;
    SOON(were_sent(n));
    /* and one whose end went by meanwhile ends then (that is, if the thread
     * is met before the end: so it is one of 60 milliseconds, or if the
     * machine is late one of 120, and so on) */
    for (i = in_time = 0; i < 5 && !in_time; i++) {
        CHECK(srx_send_break(port, 60 << i));
        n++;
        SOON(IS(d.breaks == n));
        meet_in(IN_LINES);
        meeting();
        in_time = is_on(n);
        sleep_ms((60 << i) + 20);
        part();
        SOON(were_sent(n));
    }
    CHECK(in_time);
    /* while one lasts the port is looked after as ever */
    before = srxi_monotonic_us();
    CHECK(srx_send_break(port, 3000));
    n++;
    SOON(IS(d.breaks == n));
    CHECK(is_calm());
    lines_become(SRX_SIGNAL_CTS);
    CHECK(next_is(port, EVT_CTS, 1));
    far_sends("meanwhile", 9);
    SOON(srx_available(port) == 9);
    CHECK(is_on(n) || srxi_monotonic_us() - before >= 3000000.0);
    CHECK(srx_set_signal(port, 3, 0));
    lines_become(0);
    CHECK(next_is(port, EVT_CTS, 0));
    SOON(were_sent(n));

    /* one ended by hand is over, and one without a time that follows it is
     * not ended by the first one's clock */
    CHECK(srx_send_break(port, 60));
    n++;
    SOON(IS(d.breaks == n));
    CHECK(srx_set_signal(port, 3, 0));
    SOON(were_sent(n));
    CHECK(srx_send_break(port, 60));
    n++;
    SOON(IS(d.breaks == n)); /* the port's thread has seen that one's end, and waits for it */
    CHECK(srx_set_signal(port, 3, 1));
    sleep_ms(60 + FOUR_LOOKS);
    if (!is_on(n)) n++; /* (it was over before this one was asked for) */
    CHECK(is_on(n) && srx_signals(port) == (DTR | RTS | BREAK));
    CHECK(srx_set_signal(port, 3, 0));
    SOON(were_sent(n));

    /* a device that has none says so there and then (it is asked when no
     * break is on, so the thread is done with the last one first) */
    CHECK(is_calm());
    d.no_break = 1;
    CHECK(!srx_send_break(port, 60));
    CHECK(says("the port would not send a break (the device does not do that)"));
    CHECK(!srx_set_signal(port, 3, 1));
    CHECK(says("the port would not send a break (the device does not do that)"));
    CHECK(srx_set_signal(port, 3, 0)); /* (none is on) */
    CHECK(srx_signals(port) == (DTR | RTS));
    CHECK(is_calm() && were_sent(n));
    /* and one that says so only when it is to begin one has none either */
    guard();
    d.no_break = 0;
    d.break_fails = 1;
    unguard();
    CHECK(srx_send_break(port, 10000) && put(port, "x"));
    SOON(IS(d.sent_count == 2 * n + 1));
    CHECK(srx_signals(port) == (DTR | RTS) && were_sent(n));
    CHECK(is_calm());
    srx_close(port);
    CHECK(d.misuse == 0);

    /* a second one, asked for in the moment in which the first comes to its
     * end, is one more, and as long as it was meant to be */
    plug_in();
    port = srx_open(NAME, 9600);
    meet_in(IN_BREAK_END);
    CHECK(srx_send_break(port, 30));
    meeting();
    CHECK(srx_send_break(port, 200));
    before = srxi_monotonic_us();
    part();
    SOON(IS(d.breaks == 2));
    CHECK(srx_signals(port) == (DTR | RTS | BREAK) || srxi_monotonic_us() - before >= 200000.0);
    SOON(were_sent(2));
    CHECK(srxi_monotonic_us() - before >= 200000.0);
    CHECK(srx_signals(port) == (DTR | RTS));
    CHECK(was_sent("[][]"));
    srx_close(port);

    /* the stack ends one, or wants another, or closes the port, while the
     * thread is still beginning it */
    for (i = 0; i < 3; i++) {
        plug_in();
        port = srx_open(NAME, 9600);
        meet_in(IN_BREAK);
        CHECK(srx_send_break(port, 10000));
        meeting();
        CHECK(put(port, "x"));
        if (i < 2) CHECK(srx_set_signal(port, 3, 0) && srx_signals(port) == (DTR | RTS));
        if (i == 1) CHECK(srx_send_break(port, 1) && srx_signals(port) == (DTR | RTS | BREAK));
        part();
        if (i < 2) SOON(was_sent(i ? "[]x[]" : "[]x"));
        srx_close(port);
        CHECK(!d.breaking);
        CHECK(d.misuse == 0);
    }
}

/* A break takes its turn between the bytes, whatever the driver does with
 * those: with `pends`, a write ends when its bytes are sent. */
static void test_breaks_in_turn(int pends)
{
    char want[400] = "";
    double before, took;
    int port, i, in_time;

    /* written and asked for all at once, and it goes in its order */
    plug_in();
    d.pends = pends;
    port = srx_open(NAME, 115200);
    for (i = 0; i < 25; i++) {
        CHECK(put(port, "xyz") && srx_send_break(port, 1));
        strcat(want, "xyz[]");
    }
    CHECK(put(port, "!"));
    strcat(want, "!");
    CHECK(srx_signals(port) == (DTR | RTS | BREAK));
    SOON(IS(d.sent_count == (int)strlen(want)));
    CHECK(was_sent(want));
    CHECK(next_is(port, EVT_SENT, 0));
    sleep_ms(FOUR_LOOKS);
    while (srx_event_next(port)) CHECK(srx_event_kind(port) == EVT_SENT); /* (if this thread was the slower one for a while) */
    CHECK(srx_status(port, 2) == 76.0);
    srx_close(port);
    CHECK(d.misuse == 0);

    /* the wire: at 300 baud a byte takes a thirtieth of a second. The driver
     * has let ten of them go at once, and they are still on their way out of
     * the chip; and after the break the wire rests for the time of one */
    plug_in();
    d.pends = pends;
    port = srx_open(NAME, 300);
    before = srxi_monotonic_us();
    CHECK(put(port, "0123456789") && srx_send_break(port, 30) && put(port, "x"));
    SOON(IS(d.breaks == 1));
    CHECK(srxi_monotonic_us() - before >= 333333.0);
    SOON(was_sent("0123456789[]x"));
    CHECK(srxi_monotonic_us() - before >= 333333.0 + 30000.0 + 33333.0);
    /* in no more than the time it takes (one of three times: the machine may
     * have other things to do) */
    for (i = in_time = 0; i < 3 && !in_time; i++) {
        guard();
        d.sent_count = 0;
        unguard();
        sleep_ms(40);
        before = from_now();
        CHECK(put(port, "0123") && srx_send_break(port, 30) && put(port, "x"));
        SOON(was_sent("0123[]x"));
        in_time = net(before) < 133333.0 + 30000.0 + 33333.0 + 50000.0;
    }
    CHECK(in_time);
    srx_close(port);
    CHECK(d.misuse == 0);

    /* a device that takes nothing: the stack is not held up, the break waits,
     * the port is looked after meanwhile, and all goes when it can */
    plug_in();
    d.pends = pends;
    d.keeps = 1;
    port = srx_open(NAME, 9600);
    CHECK(put(port, "one"));
    SOON(device_holds());
    before = srxi_monotonic_us();
    CHECK(srx_send_break(port, 5) && put(port, "two") && srx_set_signal(port, 3, 1) && put(port, "three"));
    took = srxi_monotonic_us() - before;
    CHECK(took < 500000.0);
    sleep_ms(150);
    CHECK(is_calm());
    CHECK(were_sent(0) && srx_signals(port) == (DTR | RTS | BREAK));
    CHECK(srx_write_pending(port) == 11 && srx_event_count(port) == 0);
    far_sends("meanwhile", 9);
    SOON(srx_available(port) == 9);
    device_sends(HOLD);
    SOON(IS(d.breaks == 1 && !d.breaking) && device_holds());
    CHECK(was_sent("one[]"));
    CHECK(srx_write_pending(port) == 8);
    device_sends(HOLD);
    SOON(is_on(2));
    sleep_ms(FOUR_LOOKS);
    CHECK(is_on(2) && was_sent("one[]two[") && !device_holds());
    CHECK(srx_set_signal(port, 3, 0));
    SOON(device_holds());
    device_sends(HOLD);
    CHECK(next_is(port, EVT_SENT, 0));
    CHECK(was_sent("one[]two[]three"));
    /* output that is thrown away takes the breaks with it that wait, and one
     * that is asked for then goes at once */
    CHECK(put(port, "never") && srx_send_break(port, 5) && put(port, "never"));
    SOON(device_holds());
    CHECK(srx_discard(port, 2) && srx_signals(port) == (DTR | RTS));
    CHECK(srx_send_break(port, 5));
    SOON(were_sent(3));
    CHECK(was_sent("one[]two[]three[]"));
    CHECK(is_quiet(port) && !device_holds());
    /* a write that took its time was sent in that time: the break is right
     * behind it (one of three times) */
    guard();
    d.sent_count = 0;
    unguard();
    CHECK(srx_set_baud(port, 300));
    for (i = in_time = 0; i < 3 && !in_time; i++) {
        CHECK(put(port, "0123456789") && srx_send_break(port, 5));
        SOON(device_holds());
        sleep_ms(400);
        before = from_now();
        device_sends(HOLD);
        SOON(were_sent(4 + i));
        in_time = net(before) < 60000.0;
    }
    CHECK(in_time);
    srx_close(port);
    CHECK(d.misuse == 0);

    /* CLOSED with breaks that wait: they go in their turn, */
    plug_in();
    d.pends = pends;
    port = srx_open(NAME, 9600);
    CHECK(put(port, "one") && srx_send_break(port, 20) && put(port, "two") && srx_send_break(port, 20));
    srx_close(port);
    CHECK(was_sent("one[]two[]"));
    CHECK(d.closes == 1 && d.misuse == 0);
    /* but not for longer than a second in all, and none is left on: neither
     * a long one nor one that the stack was to end, whatever waits behind it */
    for (i = 0; i < 4; i++) {
        plug_in();
        d.pends = pends;
        port = srx_open(NAME, 9600);
        CHECK(i & 1 ? srx_set_signal(port, 3, 1) : srx_send_break(port, 5000));
        CHECK(put(port, "x"));
        if (i & 2) SOON(is_on(1));
        before = srxi_monotonic_us();
        srx_close(port);
        took = srxi_monotonic_us() - before;
        if (i & 1) CHECK(was_sent(i == 1 && d.breaks == 0 ? "x" : "[]x") && took < 1500000.0);
        else CHECK(was_sent("[]") && took > 900000.0 && took < 4000000.0);
        CHECK(!d.breaking && d.closes == 1 && d.misuse == 0);
    }
    /* a device that fails while one is on is not left with it, if it still
     * hears that */
    plug_in();
    d.pends = pends;
    port = srx_open(NAME, 9600);
    CHECK(srx_send_break(port, 5000));
    SOON(is_on(1));
#if defined(_WIN32)
    pull_out(GONE_LINES, ERROR_OPERATION_ABORTED);
#else
    pull_out(GONE_LINES, EIO);
#endif
    CHECK(next_is(port, EVT_LOST, 0));
    CHECK(srx_signals(port) == (DTR | RTS));
    SOON(were_sent(1));
    srx_close(port);
    CHECK(d.misuse == 0);
}

/* A driver that begins a break when its chip is empty, and flow control keeps
 * it from ever being so: the stack goes on, and a close does not wait for it
 * either. */
static void test_break_held_up(void)
{
    int port, flow;
    double before, took;
    clock_t work = 0;
    for (flow = SRX_FLOW_HARDWARE; flow <= SRX_FLOW_SOFTWARE; flow++) {
        plug_in();
        d.break_waits = 1;
        port = srx_open(NAME, 9600);
        CHECK(srx_set_flow(port, flow));
        CHECK(srx_send_break(port, 5) && put(port, "x"));
        sleep_ms(FOUR_LOOKS);
        before = srxi_monotonic_us();
        CHECK((srx_signals(port) & BREAK) && srx_write_pending(port) == 1 && srx_available(port) == 0);
        CHECK(srx_set_signal(port, 1, 0) && srx_set_signal(port, 1, 1));
        CHECK(srxi_monotonic_us() - before < 500000.0);
        CHECK(were_sent(0));
#if defined(_WIN32)
        /* (nothing is known there of a driver that would do so for ever) */
        guard();
        d.break_waits = 0;
        unguard();
        SOON(was_sent("[]x"));
        srx_close(port);
#else
        before = srxi_monotonic_us();
        work = clock();
        srx_close(port);
        work = clock() - work;
        took = srxi_monotonic_us() - before;
        CHECK(took > 900000.0 && took < 4000000.0);
        CHECK((double)work / CLOCKS_PER_SEC < 0.5); /* (it waits, and does not ask all the time) */
        CHECK(!d.breaking && d.closes == 1);
        /* and one that waits only for a while is waited for */
        plug_in();
        d.break_waits = 1;
        port = srx_open(NAME, 9600);
        CHECK(srx_set_flow(port, flow));
        CHECK(srx_send_break(port, 5) && put(port, "x"));
        sleep_ms(FOUR_LOOKS);
        guard();
        d.break_waits = 0;
        unguard();
        srx_close(port);
        CHECK(was_sent("[]x"));
#endif
        (void)took;
        (void)work;
        CHECK(d.misuse == 0);
    }
}

/* Bytes that came broken, by the system's own count of them. macOS has none. */
static void test_errors(void)
{
#if !defined(__APPLE__)
    int port;
    #if defined(_WIN32)
    int i;
    #endif
    plug_in();
    #if defined(_WIN32)
    g_errors = CE_FRAME | CE_BREAK;
    port = srx_open(NAME, 9600);
    CHECK(is_quiet(port)); /* that was before the port was this program's */
        #define WRONG(what) \
            guard(); \
            g_errors = (what); \
            happen(EV_ERR); \
            unguard()
    WRONG(CE_FRAME);
    CHECK(next_is(port, EVT_FRAMING, 1));
    WRONG(CE_RXPARITY);
    CHECK(next_is(port, EVT_PARITY, 1));
    WRONG(CE_OVERRUN);
    CHECK(next_is(port, EVT_OVERRUN, 1));
    WRONG(CE_RXOVER);
    CHECK(next_is(port, EVT_OVERRUN, 1));
    WRONG(CE_OVERRUN | CE_RXOVER);
    CHECK(next_is(port, EVT_OVERRUN, 2));
    WRONG(CE_BREAK);
    CHECK(next_is(port, EVT_BREAK, 1));
    WRONG(CE_FRAME | CE_RXPARITY);
    CHECK(next_is(port, EVT_FRAMING, 1) && next_is(port, EVT_PARITY, 1));
    CHECK(srx_status(port, 3) == 2.0 && srx_status(port, 4) == 2.0 && srx_status(port, 5) == 4.0 && srx_status(port, 6) == 1.0);
    /* told to the stack's own thread, which only asked how much is still to
     * be sent: it is not lost with that */
    for (i = 0; i < 5; i++) {
        guard();
        g_errors = CE_BREAK;
        unguard();
        CHECK(srx_write_pending(port) == 0);
        CHECK(IS(g_errors == 0));
        CHECK(next_is(port, EVT_BREAK, 1));
    }
    #else
    g_counts.frame = 1000;
    g_counts.brk = 7;
    port = srx_open(NAME, 9600);
    CHECK(is_quiet(port)); /* that was before the port was this program's */
        #define WRONG(what, times) \
            guard(); \
            g_counts.what += (times); \
            unguard()
    WRONG(frame, 2);
    CHECK(next_is(port, EVT_FRAMING, 2));
    WRONG(parity, 1);
    CHECK(next_is(port, EVT_PARITY, 1));
    WRONG(overrun, 1);
    CHECK(next_is(port, EVT_OVERRUN, 1));
    WRONG(buf_overrun, 3);
    CHECK(next_is(port, EVT_OVERRUN, 3));
    guard();
    g_counts.overrun += 2;
    g_counts.buf_overrun += 5;
    unguard();
    CHECK(next_is(port, EVT_OVERRUN, 7));
    WRONG(brk, 1);
    CHECK(next_is(port, EVT_BREAK, 1));
    CHECK(srx_status(port, 3) == 2.0 && srx_status(port, 4) == 1.0 && srx_status(port, 5) == 11.0 && srx_status(port, 6) == 1.0);
    /* a driver that begins to count again from nothing has no news, and is
     * followed from there */
    guard();
    memset(&g_counts, 0, sizeof g_counts);
    unguard();
    CHECK(is_quiet(port));
    WRONG(frame, 1);
    CHECK(next_is(port, EVT_FRAMING, 1));
    /* and one that does not count, or no longer, says nothing */
    guard();
    d.no_counts = 1;
    g_counts.frame += 9;
    unguard();
    #endif
    CHECK(is_quiet(port));
    srx_close(port);
    CHECK(d.misuse == 0);
#endif
}

static void test_input(void)
{
    static char lots[100000];
    char many[201];
    int port, i, at_once, for_that = 0, whole = 1;
    for (i = 0; i < 200; i++) many[i] = (char)('!' + i % 90);
    many[200] = 0;

    /* no room: it stays with the device, that is told once, and it comes
     * whole when there is */
    plug_in();
    port = srx_open(NAME, 9600);
    CHECK(srx_set_buffers(port, 64, 1024));
    far_sends(many, 200);
    SOON(srx_available(port) == 64);
    CHECK(next_is(port, EVT_FULL, 0));
    CHECK(is_quiet(port));
    CHECK(srx_available(port) == 64);
    CHECK(is_calm());
    for (i = 0; i < 3; i++) {
        CHECK(srx_read(port, 0) == 64 && memcmp(srx_bytes(), many + 64 * i, 64) == 0);
        SOON(srx_available(port) == (i == 2 ? 8 : 64));
    }
    CHECK(reads(port, many + 192));
    while (srx_event_next(port)) {
    }
    /* as much as there is room for is not too much, to the last byte */
    far_sends(many, 63);
    SOON(srx_available(port) == 63);
    far_sends(many + 63, 1);
    SOON(srx_available(port) == 64);
    CHECK(is_quiet(port));
    far_sends("x", 1); /* and one more is */
    CHECK(next_is(port, EVT_FULL, 0));
    CHECK(srx_read(port, 0) == 64);
    SOON(srx_available(port) == 1);
    CHECK(reads(port, "x"));
    CHECK(is_quiet(port));
    /* and neither is what comes while the port's thread is looking, which is
     * here when it has looked, and not a look later (most of ten times, for
     * the machine may have other things to do); and the same if it looked
     * because something else had happened */
    for (i = at_once = 0; i < 20; i++) {
        double before;
        meet_in(IN_LINES);
        if (i % 2) lines_become(d.lines ^ SRX_SIGNAL_CTS);
        meeting();
        far_sends("in between", 10);
        before = from_now();
        part();
        SOON(srx_available(port) == 10);
        if (net(before) < 12000.0) {
            at_once++;
            for_that += i % 2;
        }
        CHECK(reads(port, "in between"));
    }
    CHECK(for_that >= 5 && at_once - for_that >= 5);
    while (srx_event_next(port)) {
    }
    CHECK(is_quiet(port));

    /* room made for more of it is used at once too: most of twenty times */
    for (i = at_once = 0; i < 20; i++) {
        double before;
        far_sends(many, 128);
        SOON(srx_available(port) == 64);
        sleep_ms(1);
        CHECK(srx_read(port, 0) == 64);
        before = from_now();
        SOON(srx_available(port) == 64);
        at_once += net(before) < 12000.0;
        CHECK(srx_read(port, 0) == 64);
    }
    CHECK(at_once >= 10);
    while (srx_event_next(port)) {
    }

    /* more in one piece than the library takes at a time; and that is taken
     * at one look, or a fast port would fall behind (one of five times: the
     * machine may have other things to do) */
    CHECK(srx_set_buffers(port, 131072, 1024));
    for (i = 0; i < (int)sizeof lots; i++) lots[i] = (char)(i * 7 + i / 251);
    for (i = at_once = 0; i < 5 && at_once == 0; i++) {
        double before = from_now();
        far_sends(lots, (int)sizeof lots);
        SOON(srx_available(port) == (int)sizeof lots);
        at_once += net(before) < 100000.0;
        CHECK(srx_read(port, 0) == (int)sizeof lots && memcmp(srx_bytes(), lots, sizeof lots) == 0);
    }
    CHECK(at_once == 1);

    /* the room gets smaller while the bytes are on their way into it: none
     * of them is lost, or comes twice */
    CHECK(srx_set_buffers(port, 1024, 1024));
    meet_in(IN_READ);
    far_sends(many, 200);
    meeting();
    CHECK(srx_set_buffers(port, 64, 1024) || srx_available(port) == 200);
    part();
    for (i = 0; i < 200 && whole;) {
        int count = srx_read(port, 0), waited;
        for (waited = 0; count == 0 && waited < 5000; waited++) {
            sleep_ms(1);
            count = srx_read(port, 0);
        }
        whole = count > 0 && i + count <= 200 && memcmp(srx_bytes(), many + i, (size_t)count) == 0;
        i += count;
    }
    CHECK(whole);
    CHECK(is_quiet(port) || srx_event_kind(port) == EVT_FULL);
    CHECK(srx_available(port) == 0);

    /* thrown away while they are on their way: they do not turn up after it,
     * and what comes next does */
    CHECK(srx_set_buffers(port, 1024, 1024));
    meet_in(IN_READ);
    far_sends("old", 3);
    meeting();
    CHECK(srx_discard(port, 1));
    part();
    sleep_ms(FOUR_LOOKS);
    CHECK(srx_available(port) == 0);
    far_sends("new", 3);
    SOON(srx_available(port) == 3);
    CHECK(reads(port, "new"));

    /* what the system still had for want of room is thrown away as well: by
     * itself, and with the output */
    CHECK(srx_set_buffers(port, 64, 1024));
    for (i = 1; i <= 3; i += 2) {
        far_sends(many, 200);
        SOON(srx_available(port) == 64);
        CHECK(next_is(port, EVT_FULL, 0));
        CHECK(srx_discard(port, i));
        CHECK(srx_available(port) == 0);
        CHECK(is_quiet(port));
        CHECK(srx_available(port) == 0);
        far_sends("new", 3);
        SOON(srx_available(port) == 3);
        CHECK(reads(port, "new"));
    }
    srx_close(port);
    CHECK(d.misuse == 0);
}

/* `pends`: on Windows, a driver that ends a write when its bytes are sent
 * (its own serial.sys); otherwise one that ends it when it has taken them,
 * as USB adapters' may, and that is Linux's and the Mac's way too. */
static void test_output(int pends)
{
    int port, i, at_once;
    for (i = 0; i < (int)sizeof g_lots; i++) g_lots[i] = (unsigned char)(i * 7 + i / 251);
    plug_in();
    d.pends = pends;
    port = srx_open(NAME, 9600);
    CHECK(put(port, "at once"));
    SOON(was_sent("at once"));
    CHECK(next_is(port, EVT_SENT, 0));
    CHECK(srx_status(port, 2) == 7.0);
    CHECK(is_quiet(port));
    CHECK(is_calm());

    /* and that is what it does: it goes when it is written, not when the
     * port's thread looks next (most of twenty times, as above) */
    for (i = at_once = 0; i < 20; i++) {
        double before;
        guard();
        d.sent_count = 0;
        unguard();
        before = from_now();
        CHECK(put(port, "now"));
        SOON(was_sent("now"));
        at_once += net(before) < 12000.0;
        CHECK(next_is(port, EVT_SENT, 0));
    }
    CHECK(at_once >= 10);
    CHECK(srx_status(port, 2) == 67.0);
    guard();
    d.sent_count = 0;
    unguard();
    CHECK(put(port, "1")); /* and one byte is as good as many */
    SOON(was_sent("1"));
    CHECK(next_is(port, EVT_SENT, 0));

    /* however closely it is watched, what is left is never told too low */
    guard();
    d.keeps = 1;
    unguard();
    for (i = 0; i < 20; i++) {
        double before = srxi_monotonic_us();
        int least = 7;
        guard();
        d.sent_count = 0;
        unguard();
        CHECK(put(port, "at once"));
        while (srxi_monotonic_us() - before < 3000.0) {
            int left = srx_write_pending(port);
            if (left < least) least = left;
        }
        CHECK(least == 7);
        SOON(device_holds());
        device_sends(HOLD);
        CHECK(next_is(port, EVT_SENT, 0));
        CHECK(was_sent("at once"));
    }
    CHECK(srx_status(port, 2) == 208.0);

    /* one byte goes once, whatever its driver does with it */
    guard();
    d.sent_count = 0;
    unguard();
    CHECK(put(port, "1"));
    SOON(device_holds());
    CHECK(srx_write_pending(port) == 1);
    device_sends(HOLD);
    CHECK(next_is(port, EVT_SENT, 0));
    CHECK(is_quiet(port));
    CHECK(!device_holds() && was_sent("1"));
    guard();
    d.sent_count = 0;
    unguard();

    /* "sent" is when nothing is left of it, here or in the system; and
     * until then what is left is known to the byte */
    CHECK(put(port, "0123456789"));
    for (i = 0; i < FOUR_LOOKS; i++) {
        if (srx_write_pending(port) != 10) break;
        sleep_ms(1);
    }
    CHECK(i == FOUR_LOOKS);
    CHECK(device_holds());
    CHECK(srx_event_count(port) == 0);
    CHECK(is_calm());
    device_sends(9);
    CHECK(is_quiet(port));
    CHECK(srx_write_pending(port) > 0);
    device_sends(1);
    CHECK(next_is(port, EVT_SENT, 0));
    CHECK(srx_write_pending(port) == 0);
    CHECK(was_sent("0123456789"));

    /* a driver with little room gets it as it goes, and is not pressed */
    guard();
    d.room = 4;
    unguard();
    CHECK(put(port, "abcdefghijkl"));
    CHECK(is_calm());
#if !defined(_WIN32)
    /* nor when the system says that it is ready for more, and takes none:
     * that is found out once a look */
    guard();
    d.eager = 1;
    unguard();
    CHECK(goes_round(12500.0));
    guard();
    d.eager = 0;
    unguard();
#endif
    for (i = 0; i < 5000 && srx_event_count(port) == 0; i++) {
        device_sends(1);
        sleep_ms(1);
    }
    CHECK(next_is(port, EVT_SENT, 0));
    CHECK(was_sent("0123456789abcdefghijkl"));
    CHECK(srx_status(port, 2) == 231.0);

    /* thrown away: what the system had of it too, there and then, and only
     * what had gone out by then counts as sent */
    guard();
    d.room = HOLD;
    d.sent_count = 0;
    unguard();
    CHECK(put(port, "never to be sent"));
    SOON(device_holds());
    device_sends(5);
    sleep_ms(FOUR_LOOKS);
    CHECK(srx_discard(port, 2));
    CHECK(srx_write_pending(port) == 0);
    CHECK(!device_holds());
    CHECK(is_quiet(port));
    CHECK(was_sent("never"));
    SOON(srx_status(port, 2) == 236.0);
    guard();
    d.sent_count = 0;
    unguard();

    /* thrown away in the moment in which the port's thread is handing it
     * over: it does not go out after all */
    meet_in(IN_WRITE);
    CHECK(put(port, "nor this"));
    meeting();
    CHECK(srx_discard(port, 2));
    part();
    CHECK(is_calm()); /* and has gone round since */
    CHECK(!device_holds());
    CHECK(srx_write_pending(port) == 0);
    CHECK(put(port, "but this"));
    SOON(device_holds());
    device_sends(HOLD);
    CHECK(next_is(port, EVT_SENT, 0));
    CHECK(was_sent("but this"));
    CHECK(srx_status(port, 2) == 244.0);

    /* what came in is thrown away, and what is on its way out is not */
    guard();
    d.sent_count = 0;
    unguard();
    CHECK(put(port, "this stays"));
    SOON(device_holds());
    far_sends("this goes", 9);
    SOON(srx_available(port) == 9);
    CHECK(srx_discard(port, 1));
    CHECK(srx_available(port) == 0);
    CHECK(srx_write_pending(port) == 10);
    device_sends(HOLD);
    CHECK(next_is(port, EVT_SENT, 0));
    CHECK(was_sent("this stays"));

#if defined(_WIN32)
    /* a lot goes a chunk at a time, each as soon as the driver has room for
     * it and not when the port's thread looks next (most of fourteen), also
     * where a write that ends is all that the driver tells */
    guard();
    d.sent_count = 0;
    d.room = SRX_OUT_CHUNK;
    d.no_empty = pends;
    unguard();
    CHECK(srx_write(port, g_lots, 15 * SRX_OUT_CHUNK));
    for (i = at_once = 0; i < 15; i++) {
        double before;
        SOON(device_holds());
        before = from_now();
        device_sends(HOLD);
        if (i == 14) break;
        SOON(device_holds());
        at_once += net(before) < 12000.0;
    }
    CHECK(at_once >= 7);
    CHECK(next_is(port, EVT_SENT, 0));
    CHECK(IS(d.sent_count == 15 * SRX_OUT_CHUNK && memcmp(d.sent, g_lots, 15 * SRX_OUT_CHUNK) == 0));
#endif

    /* a device that takes nothing, and a stack that throws away what waits
     * for it and has something newer to say, for longer than a driver may
     * fail: nothing has failed, and the newest goes when it can */
    guard();
    d.room = HOLD;
    d.sent_count = 0;
    unguard();
    CHECK(put(port, "0"));
    for (i = 1; i < 14; i++) {
        SOON(device_holds());
        sleep_ms(90);
        CHECK(srx_discard(port, 2));
        CHECK(put(port, i % 2 ? "1" : "0"));
    }
    SOON(device_holds());
    CHECK(is_quiet(port));
    device_sends(HOLD);
    CHECK(next_is(port, EVT_SENT, 0));
    CHECK(was_sent("1"));

    /* a driver that takes all that it is given has a lot of it at once, and
     * not a chunk at each look (one of five times, as with the input) */
    guard();
    d.keeps = 0;
    unguard();
    for (i = at_once = 0; i < 5 && at_once == 0; i++) {
        double before;
        guard();
        d.sent_count = 0;
        unguard();
        before = from_now();
        CHECK(srx_write(port, g_lots, (int)sizeof g_lots));
        SOON(IS(d.sent_count == (int)sizeof g_lots));
        at_once += net(before) < 150000.0;
        CHECK(IS(memcmp(d.sent, g_lots, sizeof g_lots) == 0));
        CHECK(next_is(port, EVT_SENT, 0));
    }
    CHECK(at_once == 1);
    srx_close(port);
    CHECK(d.misuse == 0);
}

#if defined(__linux__)
/* The driver of a USB adapter (FTDI, CP210x, CH340, PL2303) cannot throw away
 * what Linux has given it. So it is given no more at a time than goes out in
 * half a second, or than a whole Modbus frame has, which goes in one piece at
 * any speed. That much still goes out after a stack has thrown its output
 * away, and for that much the system waits when the port is closed. A driver
 * that says that it takes more is not asked over and over either. */
static void test_given_ahead(void)
{
    static const struct {
        int baud, most;
    } speeds[] = {{50, 256}, {4800, 256}, {5140, 257}, {9600, 480}, {57600, 2880}, {80000, 4000}, {9600, 480}, {115200, 5760}};
    const size_t count = sizeof speeds / sizeof speeds[0];
    size_t i;
    double began;
    int port, sent, tries;

    for (i = 0; i < count; i++) {
        int most = speeds[i].most;
        plug_in();
        d.keeps = d.no_flush = 1;
        d.eager = i >= count - 2;
        port = srx_open(NAME, 9600);
        CHECK(port > 0);
        CHECK(srx_set_baud(port, speeds[i].baud) == 1);
        CHECK(srx_write(port, g_lots, (int)sizeof g_lots) == 1);
        SOON(IS(d.kept_count == most));
        CHECK(goes_round(d.eager ? 12500.0 : 25000.0));
        CHECK(IS(d.kept_count == most));
        CHECK(srx_write_pending(port) == (int)sizeof g_lots);
        /* as it goes out, as much is given after it */
        sent = d.eager ? 100 : most - 255;
        device_sends(sent - 1);
        if (!d.eager) sleep_ms(FOUR_LOOKS);
        if (!d.eager) CHECK(IS(d.kept_count == most - sent + 1));
        device_sends(1);
        SOON(IS(d.kept_count == most));
        device_sends(HOLD);
        SOON(IS(d.kept_count == most));
        CHECK(srx_write_pending(port) == (int)sizeof g_lots - sent - most);
        /* thrown away, */
        CHECK(srx_discard(port, 2) == 1);
        CHECK(srx_write_pending(port) == most);
        device_sends(HOLD);
        sleep_ms(FOUR_LOOKS);
        CHECK(IS(d.kept_count == 0 && d.sent_count == sent + 2 * most));
        CHECK(IS(memcmp(d.sent, g_lots, (size_t)d.sent_count) == 0));
        CHECK(srx_status(port, 2) == sent + 2.0 * most);
        /* or closed */
        CHECK(srx_write(port, g_lots, (int)sizeof g_lots) == 1);
        srx_close(port);
        CHECK(IS(d.kept_count == most));
        CHECK(d.misuse == 0);
    }

    /* A board that is a USB device itself has sent what it was given a moment
     * later. It is given the next bytes then, and not at the thread's next
     * look, a fortieth of a second on: twelve times in less than six of
     * those (in one of ten tries: a computer can be busy), whether it has
     * room for all that it may have or for one byte. */
    for (sent = 480; sent > 0; sent -= 479) {
        plug_in();
        d.keeps = 1;
        d.room = sent;
        port = srx_open(NAME, 9600);
        CHECK(srx_write(port, g_lots, (int)sizeof g_lots) == 1);
        for (tries = 0; tries < 10; tries++) {
            began = from_now();
            for (i = 0; i < 12; i++) {
                SOON(IS(d.kept_count == sent));
                device_sends(HOLD);
            }
            if (net(began) < 6 * 25000.0) break;
        }
        CHECK(tries < 10);
        CHECK(IS(memcmp(d.sent, g_lots, (size_t)d.sent_count) == 0));
        CHECK(srx_discard(port, 2) == 1);
        srx_close(port);
        CHECK(d.misuse == 0);
    }
}
#endif

/* The stack asks for the lines while the port's thread has an older answer
 * in its hands: the older one is not told after the newer. */
static void test_older_answer(void)
{
    int port;
    plug_in();
    port = srx_open(NAME, 9600);
    meet_in(IN_LINES);
    meeting();
    lines_become(SRX_SIGNAL_CTS);
    CHECK(srx_signals(port) == (SRX_SIGNAL_CTS | DTR | RTS));
    part();
    CHECK(next_is(port, EVT_CTS, 1));
    CHECK(is_quiet(port));
    srx_close(port);
    CHECK(d.misuse == 0);
}

/* The device goes, in the way named; `says` is why. What had come before it
 * did is still there to read. */
static void one_goes(int how, int error, const char *why)
{
    char refusal[200];
    int port;
    double before;
    plug_in();
    d.pends = 1;
    d.keeps = how != GONE_WRITE; /* it has something on its way out as it goes */
    port = srx_open(NAME, 9600);
    if (how != GONE_WRITE) {
        CHECK(put(port, "and"));
        SOON(device_holds());
    }
    far_sends("last words", 10);
    if (how != GONE_QUIET) SOON(srx_available(port) == 10);
    pull_out(how, error);
    if (how == GONE_READ) far_sends("x", 1);
    if (how == GONE_WRITE) CHECK(put(port, "hello?"));
    CHECK(next_is(port, EVT_LOST, 0));
    CHECK(srx_status(port, 0) == 0.0);
    if (strcmp(srx_lost_reason(port), why) != 0) printf("NOTE it says [%s]\n", srx_lost_reason(port));
    CHECK(strcmp(srx_lost_reason(port), why) == 0);
    CHECK(is_quiet(port));
    CHECK(reads(port, "last words"));
    snprintf(refusal, sizeof refusal, "the port is gone (%s); close it", why);
    CHECK(!put(port, "x") && says(refusal));
    CHECK(!srx_set_signal(port, 1, 0) && says(refusal));
    CHECK((srx_signals(port) & SRX_SIGNALS_IN) == 0);
    /* nothing is left to be sent to it, so closing it takes no time */
    before = srxi_monotonic_us();
    srx_close(port);
    CHECK(srxi_monotonic_us() - before < 900000.0);
    CHECK(d.opens == 1 && d.closes == 1 && d.misuse == 0);
}

/* It goes while a stack has not read what came: the port says that it went,
 * and what the stack has room for is there. */
static void goes_when_full(int how, int error)
{
    char many[200];
    int port;
    memset(many, 'm', sizeof many);
    plug_in();
    port = srx_open(NAME, 9600);
    CHECK(srx_set_buffers(port, 64, 1024));
    far_sends(many, 200);
    SOON(srx_available(port) == 64);
    CHECK(next_is(port, EVT_FULL, 0));
    pull_out(how, error);
    CHECK(next_is(port, EVT_LOST, 0));
    CHECK(strncmp(srx_lost_reason(port), "the device was disconnected", 27) == 0);
    CHECK(srx_read(port, 0) == 64 && memcmp(srx_bytes(), many, 64) == 0);
    srx_close(port);
    CHECK(d.misuse == 0);
}

static void test_going(void)
{
#if defined(_WIN32)
    goes_when_full(GONE_ALL, ERROR_DEVICE_NOT_CONNECTED);
#else
    static char lots[40000];
    int port, i;
    goes_when_full(GONE_LINES, ENXIO);
    #if defined(__linux__)
    goes_when_full(GONE_QUIET, 0); /* (a Mac's select does not tell) */
    #endif
    /* its last words are many, and it is gone before the first is read */
    for (i = 0; i < (int)sizeof lots; i++) lots[i] = (char)(i * 7 + i / 251);
    plug_in();
    port = srx_open(NAME, 9600);
    CHECK(srx_set_buffers(port, 65536, 1024));
    meet_in(IN_LINES);
    meeting();
    far_sends(lots, (int)sizeof lots);
    pull_out(GONE_QUIET, 0);
    part();
    CHECK(next_is(port, EVT_LOST, 0));
    CHECK(srx_read(port, 0) == (int)sizeof lots && memcmp(srx_bytes(), lots, sizeof lots) == 0);
    srx_close(port);
    CHECK(d.misuse == 0);
#endif
#if defined(_WIN32)
    one_goes(GONE_ALL, ERROR_DEVICE_NOT_CONNECTED, "the device was disconnected (the device is not there)");
    one_goes(GONE_ALL, ERROR_BAD_COMMAND, "the device was disconnected (the device is not there)");
    one_goes(GONE_ALL, ERROR_ACCESS_DENIED, "the device was disconnected (access was denied)");
    one_goes(GONE_ALL, ERROR_OPERATION_ABORTED, "the device was disconnected (the call was called off)");
    one_goes(GONE_LINES, ERROR_GEN_FAILURE, "the device was disconnected (the device is not there)");
    one_goes(GONE_WRITE, ERROR_SEM_TIMEOUT, "the device stopped taking bytes (the device did not answer)");
    one_goes(GONE_WRITE, ERROR_OPERATION_ABORTED, "the device stopped taking bytes (the call was called off)");
    one_goes(GONE_READ, ERROR_IO_DEVICE, "the device stopped answering (input/output error)");
#else
    one_goes(GONE_QUIET, 0, "the device was disconnected");
    one_goes(GONE_READ, EIO, "the device stopped answering (input/output error)");
    one_goes(GONE_READ, ENXIO, "the device stopped answering (the device is not there)");
    one_goes(GONE_WRITE, EIO, "the device stopped taking bytes (input/output error)");
    one_goes(GONE_WRITE, ENODEV, "the device stopped taking bytes (the device is not there)");
    one_goes(GONE_LINES, EIO, "the device was disconnected");
    one_goes(GONE_LINES, ENXIO, "the device was disconnected");
    one_goes(GONE_LINES, ENODEV, "the device was disconnected");
    one_goes(GONE_LINES, EBADF, "the device was disconnected");
#endif
}

#if !defined(_WIN32)
static volatile sig_atomic_t g_signal_seen;
static void on_signal(int number)
{
    (void)number;
    g_signal_seen = 1;
}

/* What only these systems have. */

/* 0 is a descriptor like any other: a program that was started with no input
 * has it to give away, to the port or to the pipe that wakes its thread. */
static void test_nought(void)
{
    int kept = fcntl(0, F_DUPFD, 3), i, port;
    for (i = 0; i < 2; i++) {
        plug_in();
        close(0);
        d.number_from = 3 * i;
        port = srx_open(NAME, 9600);
        CHECK(port > 0);
        CHECK((g_fd == 0) == !i && fcntl(0, F_GETFD) != -1);
        far_sends("nought", 6);
        SOON(srx_available(port) == 6);
        CHECK(put(port, "nil"));
        SOON(was_sent("nil"));
        srx_close(port);
        CHECK(fcntl(0, F_GETFD) == -1);
        CHECK(d.opens == 1 && d.closes == 1 && d.misuse == 0);
    }
    if (kept >= 0) {
        dup2(kept, 0);
        close(kept);
    }
}

/* And it may be a high one, in a program that has a great many files open.
 * poll does not mind. select has no room for it, and macOS has only that. */
static void test_high(void)
{
    struct rlimit kept, limit;
    int i, port;
    CHECK(getrlimit(RLIMIT_NOFILE, &kept) == 0);
    limit = kept;
    if (limit.rlim_cur < HIGHEST) limit.rlim_cur = HIGHEST;
    CHECK(setrlimit(RLIMIT_NOFILE, &limit) == 0);
    for (i = 0; i < 2; i++) {
        plug_in();
        d.number_from = i ? 0 : FD_SETSIZE;
        g_pipe_from = i ? FD_SETSIZE : 0;
        port = srx_open(NAME, 9600);
    #if defined(__APPLE__)
        CHECK(port == 0);
        CHECK(says("too many files are open in this program to wait on a serial port"));
    #else
        CHECK(port > 0);
        CHECK((g_fd >= FD_SETSIZE) == !i);
        far_sends("high", 4);
        SOON(srx_available(port) == 4);
        CHECK(put(port, "up"));
        SOON(was_sent("up"));
        srx_close(port);
    #endif
        CHECK(d.opens == 1 && d.closes == 1 && d.misuse == 0);
    }
    setrlimit(RLIMIT_NOFILE, &kept);
}

static void test_posix(void)
{
    sigset_t one, now;
    double before;
    int port, i;

    /* a signal is the program's own: the port's thread takes none, and the
     * thread that opened the port has its mask back */
    sigemptyset(&one);
    sigaddset(&one, SIGUSR1);
    signal(SIGUSR1, on_signal);
    pthread_sigmask(SIG_BLOCK, &one, NULL);
    plug_in();
    port = srx_open(NAME, 9600);
    pthread_sigmask(SIG_BLOCK, NULL, &now);
    CHECK(sigismember(&now, SIGUSR1) == 1 && sigismember(&now, SIGUSR2) == 0);
    kill(getpid(), SIGUSR1);
    sleep_ms(FOUR_LOOKS);
    CHECK(!g_signal_seen);
    pthread_sigmask(SIG_UNBLOCK, &one, NULL);
    SOON(g_signal_seen);

    /* a wait that a signal ended is begun again; one that fails for another
     * reason does not make the thread run in circles, and the port works on
     * when that is over */
    guard();
    g_wait_error = EINTR;
    unguard();
    sleep_ms(5);
    guard();
    g_wait_error = ENOMEM;
    unguard();
    CHECK(goes_round(5000.0));
    guard();
    g_wait_error = 0;
    unguard();
    far_sends("still here", 10);
    SOON(srx_available(port) == 10);
    CHECK(srx_status(port, 0) == 1.0);

    /* however busy the port is, a device is asked for its lines forty times
     * a second and not at every byte: a USB adapter may have to be asked
     * over the wire */
    before = srxi_monotonic_us();
    guard();
    d.looks = 0;
    unguard();
    for (i = 0; i < FOUR_LOOKS; i++) {
        far_sends("x", 1);
        sleep_ms(1);
    }
    CHECK(IS(d.looks <= most_since(before, 25000.0)));

    /* the room for input goes in the moment in which some arrives: it stays
     * with the device, which is not taken for one that has come to its end */
    CHECK(srx_discard(port, 1) == 1);
    far_sends("0123456789", 10);
    far_sends("0123456789", 10);
    far_sends("0123456789012345678901234567890123456789abcd", 44);
    SOON(srx_available(port) == 64);
    meet_in(IN_COMING);
    far_sends("more", 4);
    meeting();
    CHECK(srx_set_buffers(port, 64, 1024));
    part();
    CHECK(next_is(port, EVT_FULL, 0));
    CHECK(srx_status(port, 0) == 1.0 && srx_available(port) == 64);
    CHECK(srx_set_buffers(port, 1024, 1024));
    SOON(srx_available(port) == 68);

    /* output waits for a device that is full, and is not pressed on it
     * whenever something comes in */
    CHECK(srx_discard(port, 1) == 1);
    guard();
    d.keeps = d.room = 1;
    unguard();
    CHECK(put(port, "12"));
    SOON(device_holds());
    guard();
    d.pressed = 0;
    unguard();
    for (i = 0; i < 20; i++) {
        far_sends("x", 1);
        SOON(srx_available(port) == i + 1);
    }
    CHECK(IS(d.pressed == 0) && srx_write_pending(port) == 2);
    guard();
    d.keeps = 0;
    unguard();
    device_sends(1);
    SOON(was_sent("12"));
    CHECK(next_is(port, EVT_SENT, 0));

    /* output that the stack throws away in the moment in which the device is
     * ready for it: there is nothing to give it then, and nothing wrong with
     * it either */
    CHECK(srx_discard(port, 1) == 1);
    guard();
    d.sent_count = 0;
    unguard();
    meet_in(IN_WAIT);
    CHECK(put(port, "never"));
    meeting();
    CHECK(srx_discard(port, 2) == 1);
    part();
    CHECK(is_quiet(port) && srx_status(port, 0) == 1.0);
    CHECK(put(port, "this"));
    SOON(was_sent("this"));
    CHECK(next_is(port, EVT_SENT, 0));
    #if defined(__APPLE__)
    /* select has one word of its own for a device that is no more */
    guard();
    g_wait_error = EBADF;
    unguard();
    CHECK(next_is(port, EVT_LOST, 0));
    CHECK(strcmp(srx_lost_reason(port), "the device was disconnected") == 0);
    #endif
    srx_close(port);

    /* a device says that it has something, and a read gives nothing at all:
     * that is its end, whether or not the system has another word for it */
    plug_in();
    port = srx_open(NAME, 9600);
    guard();
    d.ends = 1;
    unguard();
    far_sends("x", 1);
    CHECK(next_is(port, EVT_LOST, 0));
    CHECK(strcmp(srx_lost_reason(port), "the device was disconnected") == 0);
    srx_close(port);

    /* and one that gives its last words a byte at a time, and is gone by
     * then, is heard to the last of them */
    plug_in();
    d.sips = 1;
    port = srx_open(NAME, 9600);
    meet_in(IN_LINES);
    meeting();
    far_sends("last words", 10);
    pull_out(GONE_QUIET, 0);
    part();
    CHECK(next_is(port, EVT_LOST, 0));
    CHECK(reads(port, "last words"));
    srx_close(port);
    plug_in(); /* (its far end is closed: what is left open is counted at last) */

    #if defined(__linux__)
    {
        /* a Bluetooth port that was closed is not opened again within the
         * second its connection takes to end, unless it had ended already */
        plug_in();
        port = srx_open(RADIO, 9600);
        CHECK(port > 0);
        srx_close(port);
        before = srxi_monotonic_us();
        port = srx_open(RADIO, 9600);
        CHECK(port > 0);
        CHECK(srxi_monotonic_us() - before > 900000.0 && srxi_monotonic_us() - before < 4000000.0);
        pull_out(GONE_LINES, EIO);
        CHECK(next_is(port, EVT_LOST, 0));
        srx_close(port);
        plug_in();
        before = srxi_monotonic_us();
        port = srx_open(RADIO, 9600);
        CHECK(port > 0);
        CHECK(srxi_monotonic_us() - before < 500000.0);
        srx_close(port);
        before = srxi_monotonic_us();
        port = srx_open(NAME, 9600); /* any other port has no such trouble */
        CHECK(port > 0);
        CHECK(srxi_monotonic_us() - before < 500000.0);
        srx_close(port);
    }
    #endif
    CHECK(d.misuse == 0);
}
#endif

static void test_closing(int pends)
{
    int port, i, flow, at_once = 0;
    double before;

    /* written and closed at once: it goes, all of it */
    plug_in();
    d.pends = pends;
    port = srx_open(NAME, 9600);
    for (i = 0; i < 200; i++) CHECK(put(port, "0123456789012345678901234567890123456789012345678"));
    srx_close(port);
    CHECK(d.sent_count == 200 * 49);
    CHECK(d.flushes == 1 && !device_holds()); /* the one at its opening: nothing was left to throw away */

    /* a device that takes nothing more is waited for a second, and what its
     * driver holds is thrown away, or the closing would wait for that: be it
     * one byte, or all that it has room for with more to come */
    for (i = 0; i < 2; i++) {
        plug_in();
        d.pends = pends;
        d.keeps = 1;
        d.room = i ? 4 : 1;
        port = srx_open(NAME, 9600);
        CHECK(put(port, i ? "goodbye" : "!"));
        SOON(device_holds());
        before = srxi_monotonic_us();
        srx_close(port);
        before = srxi_monotonic_us() - before;
        CHECK(before > 900000.0 && before < 4000000.0);
        CHECK(d.asked + d.counted < 2000); /* and not in circles, as fast as it can be asked */
        CHECK(d.closes == 1 && !device_holds() && d.sent_count == 0);
        CHECK(d.flushes == (pends ? 1 : 2)); /* a write on its way is called off instead */
        CHECK(d.misuse == 0);
    }

    /* one that sends it bit by bit is waited for until the last of it has
     * left the system as well, and no longer (one of five times: the
     * machine may have other things to do) */
    for (i = 0; i < 5 && at_once == 0; i++) {
        plug_in();
        d.pends = pends;
        d.keeps = d.leaks = 1;
        port = srx_open(NAME, 9600);
        CHECK(put(port, "goodbye"));
        before = from_now();
        srx_close(port);
        at_once += net(before) < 800000.0;
        CHECK(was_sent("goodbye"));
        CHECK(d.closes == 1 && d.flushes == 1 && d.misuse == 0);
    }
    CHECK(at_once == 1);

    /* with nothing to say it is not waited for at all, not even until its
     * thread's next look (most of twenty), whatever its flow control */
    for (flow = SRX_FLOW_NONE; flow <= SRX_FLOW_SOFTWARE; flow++) {
        for (i = at_once = 0; i < 20; i++) {
            plug_in();
            d.pends = pends;
            port = srx_open(NAME, 9600);
            CHECK(srx_set_flow(port, flow));
            sleep_ms(i);
            before = from_now();
            srx_close(port);
            at_once += net(before) < 12000.0;
            CHECK(d.closes == 1 && d.misuse == 0);
        }
        CHECK(at_once >= 10);
    }
}

#if defined(_WIN32)
/* A driver that fails what moves bytes, and answers every look: `late` when
 * it takes the call first. */
static void test_failing(int late)
{
    double before;
    int port, i;

    /* a few failures pass, and nobody is told of them: everything goes */
    plug_in();
    d.gone_error = ERROR_SEM_TIMEOUT;
    d.fails_late = late;
    port = srx_open(NAME, 9600);
    d.fails = 5;
    CHECK(put(port, "after all"));
    SOON(was_sent("after all"));
    CHECK(next_is(port, EVT_SENT, 0));
    d.fails = 5;
    far_sends("in the end", 10);
    SOON(srx_available(port) == 10);
    CHECK(reads(port, "in the end"));
    CHECK(is_quiet(port));
    CHECK(srx_status(port, 0) == 1.0);

    /* a second of nothing else is the end, and until then the driver is
     * asked at each look and not in circles (a port whose output was thrown
     * away at some time is no other: that write was no failure) */
    CHECK(srx_discard(port, 2));
    guard();
    d.gone = GONE_WRITE;
    unguard();
    before = srxi_monotonic_us();
    CHECK(put(port, "into nothing"));
    CHECK(is_calm());
    CHECK(srx_write_pending(port) == 12);
    CHECK(next_is(port, EVT_LOST, 0));
    before = srxi_monotonic_us() - before;
    CHECK(before > 900000.0 && before < 4000000.0);
    CHECK(strcmp(srx_lost_reason(port), "the device stopped taking bytes (the device did not answer)") == 0);
    srx_close(port);
    CHECK(d.closes == 1 && d.misuse == 0);

    /* and the same of what comes in */
    plug_in();
    d.gone_error = ERROR_IO_DEVICE;
    d.fails_late = late;
    port = srx_open(NAME, 9600);
    guard();
    d.gone = GONE_READ;
    unguard();
    before = srxi_monotonic_us();
    far_sends("unread", 6);
    CHECK(is_calm());
    CHECK(next_is(port, EVT_LOST, 0));
    before = srxi_monotonic_us() - before;
    CHECK(before > 900000.0 && before < 4000000.0);
    CHECK(strcmp(srx_lost_reason(port), "the device stopped answering (input/output error)") == 0);
    CHECK(srx_available(port) == 0);
    srx_close(port);
    CHECK(d.closes == 1 && d.misuse == 0);

    /* two failures with a second between them are two that passed, if all
     * went well meanwhile. (There is always more to send here, or the first
     * would be forgotten for that.) */
    plug_in();
    d.gone_error = ERROR_SEM_TIMEOUT;
    d.fails_late = d.pends = late;
    d.keeps = 1;
    d.room = SRX_OUT_CHUNK;
    port = srx_open(NAME, 9600);
    d.fails = 1;
    CHECK(srx_write(port, g_lots, 5 * SRX_OUT_CHUNK));
    SOON(device_holds());
    sleep_ms(1100);
    guard();
    d.fails = 1;
    unguard();
    for (i = 0; i < 5000 && srx_event_count(port) == 0; i++) {
        device_sends(HOLD);
        sleep_ms(1);
    }
    CHECK(d.fails == 0);
    CHECK(next_is(port, EVT_SENT, 0));
    CHECK(IS(d.sent_count == 5 * SRX_OUT_CHUNK && memcmp(d.sent, g_lots, 5 * SRX_OUT_CHUNK) == 0));
    CHECK(srx_status(port, 0) == 1.0);
    srx_close(port);
    CHECK(d.closes == 1 && d.misuse == 0);

    /* and one that fails time and again, but takes a byte in between, works,
     * if slowly */
    plug_in();
    d.gone_error = ERROR_SEM_TIMEOUT;
    d.pends = late;
    d.keeps = 1;
    d.room = 1;
    port = srx_open(NAME, 9600);
    CHECK(put(port, "a byte at a time"));
    for (i = 0; i < 16; i++) {
        SOON(device_holds());
        guard();
        d.fails = !late;
        unguard();
        if (late) fails_after_one();
        else device_sends(1);
        sleep_ms(80);
    }
    CHECK(next_is(port, EVT_SENT, 0));
    CHECK(was_sent("a byte at a time"));
    CHECK(srx_status(port, 0) == 1.0);
    srx_close(port);
    CHECK(d.closes == 1 && d.misuse == 0);
    if (late) return;

    /* the failures of an hour ago are not counted with one of now: a second
     * goes by in which nothing is to be sent, or to be read, */
    plug_in();
    d.gone_error = ERROR_SEM_TIMEOUT;
    port = srx_open(NAME, 9600);
    d.fails = 1000;
    CHECK(put(port, "never mind"));
    far_sends("never mind", 10);
    sleep_ms(FOUR_LOOKS);
    CHECK(srx_discard(port, 3));
    guard();
    d.fails = 0;
    unguard();
    sleep_ms(1100);
    /* or in which a write takes its time */
    guard();
    d.sent_count = 0;
    d.pends = d.keeps = 1;
    d.fails = 2;
    unguard();
    far_sends("old", 3);
    CHECK(put(port, "slow"));
    SOON(device_holds());
    sleep_ms(1100);
    CHECK(is_quiet(port));
    CHECK(reads(port, "old"));
    CHECK(srx_write_pending(port) == 4);
    device_sends(HOLD);
    CHECK(next_is(port, EVT_SENT, 0));
    CHECK(was_sent("slow"));
    CHECK(srx_status(port, 0) == 1.0);

    /* and closing such a port takes no longer than any that sends nothing */
    guard();
    d.gone = GONE_WRITE;
    unguard();
    CHECK(put(port, "goodbye"));
    before = srxi_monotonic_us();
    srx_close(port);
    CHECK(srxi_monotonic_us() - before < 4000000.0);
    CHECK(d.closes == 1 && d.misuse == 0);
}

/* What only Windows has. */
static void test_windows(void)
{
    double began;
    int port, before;

    /* a driver whose reads end a moment later than they were asked for */
    plug_in();
    d.reads_pend = 1;
    port = srx_open(NAME, 9600);
    far_sends("a moment later", 14);
    SOON(srx_available(port) == 14);
    CHECK(reads(port, "a moment later"));
    srx_close(port);
    CHECK(d.misuse == 0);

    /* one that says at once that something happened, and that it was
     * nothing: it is not asked again in circles, and the port works */
    plug_in();
    d.tells_nothing = 1;
    port = srx_open(NAME, 9600);
    CHECK(is_calm());
    far_sends("all the same", 12);
    SOON(srx_available(port) == 12);
    CHECK(reads(port, "all the same"));
    srx_close(port);
    CHECK(d.misuse == 0);

    /* a wait that fails does not make the thread run in circles, and the
     * port works on when that is over */
    plug_in();
    port = srx_open(NAME, 9600);
    guard();
    g_wait_fails = 1;
    unguard();
    CHECK(goes_round(5000.0));
    guard();
    g_wait_fails = 0;
    unguard();
    far_sends("still here", 10);
    SOON(srx_available(port) == 10);
    CHECK(srx_status(port, 0) == 1.0);
    srx_close(port);
    CHECK(d.misuse == 0);

    /* one that keeps a read is asked for that read back, and for nothing
     * else. What it had by then is not lost, and the port works on */
    plug_in();
    d.keeps_reads = 1;
    port = srx_open(NAME, 9600);
    far_sends("asked for", 9);
    SOON(srx_available(port) == 9);
    CHECK(reads(port, "asked for"));
    guard();
    d.keeps_reads = 0;
    unguard();
    lines_become(SRX_SIGNAL_CTS);
    CHECK(next_is(port, EVT_CTS, 1));
    CHECK(put(port, "still here"));
    SOON(was_sent("still here"));
    CHECK(next_is(port, EVT_SENT, 0));
    far_sends("and here", 8);
    SOON(srx_available(port) == 8);
    CHECK(srx_status(port, 0) == 1.0);
    srx_close(port);
    CHECK(d.misuse == 0);

    /* one that does not give it back: the port is given up, and what the
     * driver may still write to is not given back either (dev_free) */
    plug_in();
    d.keeps_reads = d.never_ends = 1;
    port = srx_open(NAME, 9600);
    far_sends("never", 5);
    CHECK(next_is(port, EVT_LOST, 0));
    CHECK(strcmp(srx_lost_reason(port), "the device stopped answering") == 0);
    CHECK(srx_available(port) == 0);
    before = held_open();
    srx_close(port);
    CHECK(d.closes == 1 && d.misuse == 0);
    CHECK(IS(g_read != NULL));
    read_ends(0); /* and now it does write there */
    CHECK(held_open() == before - 2); /* the device and the thread; not the port's own block and its four events */
    g_left += 5;

    /* the same of a write, which only the closing waits for */
    plug_in();
    d.pends = d.keeps = d.never_ends = 1;
    port = srx_open(NAME, 9600);
    CHECK(put(port, "stuck"));
    SOON(device_holds());
    srx_close(port);
    CHECK(device_holds());
    CHECK(d.closes == 1 && d.misuse == 0);
    device_sends(HOLD); /* and now it does write there */
    g_left += 5;

    /* one that keeps a write whose bytes were thrown away is asked for it
     * back: the next bytes go, and closing the port does not wait for the old
     * ones. (Wine's kept one, and the port sent nothing any more.) */
    plug_in();
    d.pends = d.keeps = d.no_abort = 1;
    port = srx_open(NAME, 9600);
    CHECK(put(port, "old"));
    SOON(device_holds());
    CHECK(srx_discard(port, 2) == 1);
    CHECK(put(port, "new"));
    SOON(IS(g_write != NULL && memcmp(g_writing, "new", 3) == 0));
    CHECK(srx_write_pending(port) == 3);
    device_sends(HOLD);
    SOON(was_sent("new"));
    CHECK(next_is(port, EVT_SENT, 0));
    CHECK(srx_status(port, 2) == 3.0);
    CHECK(put(port, "old"));
    SOON(device_holds());
    CHECK(srx_discard(port, 2) == 1);
    began = from_now();
    srx_close(port);
    CHECK(net(began) < 500000.0);
    CHECK(was_sent("new"));
    CHECK(d.closes == 1 && d.misuse == 0);

    /* one that does not give it back when the stack throws it away, and does
     * not count it either: a break that is asked for then comes behind it */
    plug_in();
    d.pends = d.keeps = d.never_ends = d.counts_none = 1;
    port = srx_open(NAME, 9600);
    CHECK(put(port, "old"));
    SOON(device_holds());
    CHECK(srx_discard(port, 2) == 1 && srx_send_break(port, 5));
    sleep_ms(FOUR_LOOKS);
    CHECK(were_sent(0) && srx_signals(port) == (DTR | RTS | BREAK));
    device_sends(HOLD);
    SOON(was_sent("old[]"));
    srx_close(port);
    CHECK(d.misuse == 0);

    /* the same when it was pulled out with a write on its way */
    plug_in();
    d.pends = d.keeps = d.never_ends = 1;
    port = srx_open(NAME, 9600);
    CHECK(put(port, "stuck"));
    SOON(device_holds());
    guard();
    d.gone_error = ERROR_DEVICE_NOT_CONNECTED;
    d.gone = GONE_LINES;
    unguard();
    CHECK(next_is(port, EVT_LOST, 0));
    CHECK(strcmp(srx_lost_reason(port), "the device was disconnected (the device is not there)") == 0);
    srx_close(port);
    CHECK(device_holds());
    CHECK(d.closes == 1 && d.misuse == 0);
    device_sends(HOLD);
    g_left += 5;

    /* and of the wait for an event */
    plug_in();
    d.never_tells = 1;
    port = srx_open(NAME, 9600);
    SOON(IS(g_wait != NULL));
    srx_close(port);
    CHECK(d.closes == 1 && d.misuse == 0);
    CHECK(IS(g_wait != NULL));
    guard();
    end_call(g_wait, 0, 4);
    g_wait = NULL;
    unguard();
    g_left += 5;
    CHECK(srx_open_count() == 0);
}
#endif

int main(void)
{
    int open_before;
    /* what was printed survives a crash (not _IOLBF: Microsoft's runtime has
     * no line buffering, and ends a program that asks for it with size 0) */
    setvbuf(stdout, NULL, _IONBF, 0);
#if defined(_WIN32)
    InitializeCriticalSection(&g_guard);
    g_test_thread = GetCurrentThreadId();
#else
    g_test_thread = pthread_self();
#endif
    plug_in();
    srx_close(srx_open(NAME, 9600)); /* the first use of a thing may open something for good */
    open_before = held_open();
    test_names();
    test_opening();
#if defined(__linux__)
    test_new_node();
#endif
    test_lines();
    test_breaks();
    test_breaks_in_turn(0);
    test_break_held_up();
    test_errors();
    test_input();
    test_output(0);
#if defined(__linux__)
    test_given_ahead();
#endif
    test_older_answer();
    test_going();
    test_closing(0);
#if defined(_WIN32)
    test_breaks_in_turn(1);
    test_output(1);
    test_closing(1);
    test_failing(0);
    test_failing(1);
    test_windows();
#else
    test_nought();
    test_high();
    test_posix();
#endif
    CHECK(held_open() == open_before + g_left); /* nothing is left open by a port that was closed, or lost, or refused */
    if (g_failures) {
        printf("serialxt device test: %d of %d checks FAILED\n", g_failures, g_checks);
        return 1;
    }
    printf("serialxt device test: OK - %d checks\n", g_checks);
    return 0;
}
