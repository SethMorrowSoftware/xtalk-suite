/*
 * serial_shim.c
 * ----------------------------------------------------------------------------
 * The C shim of serialxt: serial ports (an Arduino or other board on USB, a
 * USB-to-serial adapter, a Bluetooth serial device, a built-in COM port)
 * behind a flat C ABI that the xTalk Builder (LCB) foreign function
 * interface can call. A stack lists the ports, opens one, and reads and
 * writes without ever waiting.
 *
 * The engine has serial ports of its own (`open driver`, `read from driver`,
 * the serialControlString). This is a second, separate way in and changes
 * nothing about the first. What it adds: the ports listed with their names
 * on every platform, a read that never blocks the stack, bytes kept while
 * the stack is busy, any speed, the signal lines, breaks, errors and an
 * unplugged device reported, and simulated ports.
 *
 * This file is the portable half. The device itself is a BACKEND's
 * (serial_posix.c on Linux and macOS, serial_win.c on Windows; what they
 * and this file say to each other is serial_internal.h). The conventions:
 *
 *   - A HANDLE is a positive int, generation-tagged, 0 = invalid: one open
 *     port. A stale or never-opened handle is a harmless no-op: getters
 *     return 0, -1 or empty, actions return 0.
 *   - NO SCRIPT FROM ANOTHER THREAD (suite rule 1). Every open device has a
 *     thread, in its backend, that moves bytes between the device and the
 *     buffers here under the one lock, so that nothing is lost while the
 *     stack is busy. It never calls out. The stack reads the buffers and the
 *     event queue (srx_event_next) from a timer of its own.
 *   - NOTHING BLOCKS. A read returns what has arrived. A write is queued
 *     whole or refused whole, and the port's thread sends it.
 *   - TEXT IS UTF-8. Text out is a pointer to a buffer this file owns (read
 *     as a Pointer by the binding, never as ZStringNative: the engine FREES
 *     a returned C string), valid until the next call on this library. One
 *     getter per statement. Bytes out are the same, in a second buffer.
 *   - NOTHING THROWS: this is C. A refusal returns 0 (or -1 where 0 is an
 *     answer) and srx_last_error() says why.
 *
 * THE SIMULATED PORTS. A name that begins "sim:" opens a port that exists
 * only in memory, on every platform, through the same calls, the same
 * buffers, the same event queue and the same refusals:
 *
 *     sim:loopback          a loopback plug: what is written comes back
 *     sim:board             a small board that sends a reading every second
 *                           and answers a few commands, at 9600 baud
 *     sim:link-a, -b        the two ends of a cable between two ports
 *
 * (a name may go on with ":" and a word, to have more than one of a kind).
 * Bytes cross them at the speed the port is set to, so a line arrives in
 * pieces as it does from a device. Their clock follows the real one until
 * srx_sim_step is called, and after that moves only when told, which is
 * what makes the tests exact. They need no thread: a simulated port is
 * brought up to the present at the start of every call on it.
 *
 * Build: with one backend into ONE shared library named "serialxt"
 * (serialxt.so / serialxt.dll / serialxt.dylib). See CMakeLists.txt. With
 * SRX_NO_BACKEND defined this file alone is a whole library whose only
 * ports are the simulated ones.
 * ----------------------------------------------------------------------------
 */

#if defined(_WIN32)
    #define SRX_API __declspec(dllexport)
#else
    #define SRX_API __attribute__((visibility("default")))
    /* clock_gettime, for a compile of this file alone (CMake defines more) */
    #if !defined(_POSIX_C_SOURCE) && !defined(_GNU_SOURCE) && !defined(__APPLE__)
        #define _POSIX_C_SOURCE 200809L
    #endif
#endif

#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "serial_internal.h"

#if defined(_WIN32)
    #ifndef WIN32_LEAN_AND_MEAN
        #define WIN32_LEAN_AND_MEAN
    #endif
    #include <windows.h>
    static SRWLOCK g_lock = SRWLOCK_INIT;
    void srxi_lock(void) { AcquireSRWLockExclusive(&g_lock); }
    void srxi_unlock(void) { ReleaseSRWLockExclusive(&g_lock); }
#else
    #include <pthread.h>
    #include <time.h>
    static pthread_mutex_t g_lock = PTHREAD_MUTEX_INITIALIZER;
    void srxi_lock(void) { pthread_mutex_lock(&g_lock); }
    void srxi_unlock(void) { pthread_mutex_unlock(&g_lock); }
#endif

/* Bump when the exported ABI changes; src/serialxt.lcb's checkABI() names
 * the same number and refuses a library that answers another. */
#define SRX_ABI_VERSION 1

/* Ports open at one time. */
#define SRX_MAX_HANDLES 64

/* Events a port keeps for the stack to read. Past this the oldest are
 * dropped and counted. */
#define SRX_MAX_EVENTS 4096

/* What a port holds of what has arrived and not been read, and of what has
 * been written and not been sent, unless srx_set_buffers says otherwise. */
#define SRX_DEFAULT_BUFFER (1024 * 1024)
#define SRX_MIN_BUFFER 64
#define SRX_MAX_BUFFER (64 * 1024 * 1024)

#define SRX_MIN_BAUD 50
#define SRX_MAX_BAUD 20000000

/* Bytes in what ends a line. */
#define SRX_MAX_ENDING 16

/* A timed break, at most; and how many breaks one port can have in its line
 * (see "breaks" below). */
#define SRX_MAX_BREAK_MS 10000
#define SRX_MAX_BREAKS 64

/* What an adapter's chip can still have to send when the system has nothing
 * left: 640 bytes in a CP2102, and in most others fewer. */
#define SRX_MOST_UNSEEN 640

/* One srx_sim_step, at most (an hour), and the most a simulated port that
 * was left alone catches up on (ten minutes: past that, time is skipped). */
#define SRX_MAX_STEP_MS 3600000.0
#define SRX_MAX_CATCH_UP_US 600e6

/* How long the first bytes of a character wait for the rest of it before
 * srx_read_text hands them over as they are. The next byte is right behind
 * on the wire (a fifth of a second behind at 50 baud, the slowest), but a
 * USB adapter passes bytes on in batches and a stack may ask every few
 * milliseconds, so how often it asked says nothing. */
#define SRX_SPLIT_WAIT_US 250000.0

#define SRX_NAME_MAX 256

#define SRX_KIND_FREE 0
#define SRX_KIND_OPENING 1 /* a slot taken while its device is being opened */
#define SRX_KIND_REAL 2
#define SRX_KIND_LOOP 3
#define SRX_KIND_BOARD 4
#define SRX_KIND_LINK 5

#define SRX_EVENT_CTS 1
#define SRX_EVENT_DSR 2
#define SRX_EVENT_DCD 3
#define SRX_EVENT_RING 4
#define SRX_EVENT_BREAK 5
#define SRX_EVENT_FRAMING 6
#define SRX_EVENT_PARITY 7
#define SRX_EVENT_OVERRUN 8
#define SRX_EVENT_FULL 9
#define SRX_EVENT_SENT 10
#define SRX_EVENT_LOST 11

typedef struct {
    unsigned char *data;
    size_t cap;   /* allocated */
    size_t start; /* where the first byte is */
    size_t len;   /* bytes held */
    size_t limit; /* the most it may hold */
} srx_buf;

typedef struct {
    int kind;       /* SRX_EVENT_ */
    int value;      /* a signal: 1 on, 0 off; an error: how many */
    double seconds; /* seconds since 1970; a stepped simulated port: its own clock */
} srx_event;

/* A break that was asked for and has not ended. */
typedef struct {
    size_t ahead;     /* bytes in tx that go before it, and after the break before it */
    int milliseconds; /* how long it lasts; 0 = until the stack ends it */
} srx_break;

/* How far the first of a port's breaks has come. */
#define SRX_BREAK_NONE 0     /* none is on: if there is one, it waits for its turn */
#define SRX_BREAK_STARTING 1 /* the port's thread is turning it on */
#define SRX_BREAK_ON 2
#define SRX_BREAK_STOPPING 3 /* one is over, and out of the line: the port's thread is to turn it off */

/* The simulated board's own serial settings, as a sketch's Serial.begin(9600). */
static const srx_settings g_board_settings = {9600, 8, SRX_PARITY_NONE, 1, SRX_FLOW_NONE};

#define SRX_BOARD_BOOT_US 1000000.0
#define SRX_BOARD_LINE 80
/* An Arduino's Serial keeps 64 bytes that wait to be sent, and a sketch
 * that prints more stands still until they have gone. A reading, its CR and
 * LF with it, is 40 bytes at most: ten digits of count, two numbers and the
 * lamp. So a reading that is due waits while the board has more to send
 * than leaves room for one. */
#define SRX_BOARD_WAITING 64
#define SRX_BOARD_READING 40

/* What a simulated port is plugged into: itself, a board, or a cable with
 * another port at its far end. */
typedef struct srx_sim {
    int used;
    int kind;            /* SRX_KIND_LOOP, SRX_KIND_BOARD or SRX_KIND_LINK */
    char id[48];         /* what followed the kind in the name; empty for none */
    srx_port *end[2];    /* a cable has two; the others use end[0] */
    int stepped;         /* its clock moves only when told */
    double clock_us;     /* its time; 0 when it was made */
    double target_us;    /* while it is being advanced: where to; otherwise clock_us */
    double real_us;      /* the real clock when clock_us was last brought up to it */
    /* the board */
    int booted;
    double boot_at;      /* when it finishes starting up; -1 = not starting */
    double reading_at;   /* when the next reading goes out; -1 = none due */
    int rate_ms;
    int led;
    double readings;
    char in[SRX_BOARD_LINE + 1];
    int in_len;
    unsigned char out[2048]; /* what the board has printed and not yet sent, a ring */
    int out_head;
    int out_len;
    double out_busy_until; /* when the byte now on the wire ends; 0 = idle */
} srx_sim;

struct srx_port {
    int kind; /* SRX_KIND_; 0 = free slot */
    int gen;
    char name[SRX_NAME_MAX];
    srx_settings set;
    int lost; /* the device is gone */
    char lost_why[200];
    srx_buf rx; /* arrived, not yet read by the stack */
    srx_buf tx; /* written by the stack, not yet taken by the device */
    unsigned tx_gen;
    /* lines of text in rx */
    unsigned char ending[SRX_MAX_ENDING];
    size_t ending_len;
    size_t scan;  /* how far into rx (from its first byte) lines have been counted */
    size_t lines; /* whole lines within that */
    double rx_at; /* when the newest byte came, on the port's clock (port_us) */
    /* events */
    srx_event *events;
    int event_head;
    int event_count;
    double dropped;
    srx_event current;
    int has_current;
    /* signals */
    int in_signals;  /* SRX_SIGNALS_IN bits, as last reported */
    int lines_known; /* they have been reported: a device without lines never does */
    int out_signals; /* DTR and RTS as this end set them */
    /* breaks, on the port's clock (port_us) */
    srx_break breaks[SRX_MAX_BREAKS]; /* the line of them; the first is the one that is on */
    int break_count;
    int break_stage;    /* SRX_BREAK_ */
    double break_until; /* when the one that is on ends; 0 = when the stack ends it */
    double rest_until;  /* nothing is sent before this, after one */
    /* counters */
    double n_read;
    double n_written;
    double n_framing;
    double n_parity;
    double n_overrun;
    double n_break;
    int full_reported; /* a "full" event has been queued and nothing read since */
    int sent_owed;     /* something was written since the last "sent" event */
    /* a real port */
    srx_native *native;
    double wire_until;  /* when all that the device was given has gone, at the port's speed */
    double empty_since; /* since when the system has nothing left of it; 0 = it has */
    int unseen;         /* how many bytes of it the adapter's chip may still have then */
    /* a simulated port */
    srx_sim *sim;
    int sim_end;
    int sim_ring;
    double tx_busy_until; /* when the byte now on the wire ends; 0 = idle */
    unsigned garble;
    int pend_framing; /* errors counted while advancing, not yet events */
    int pend_parity;
    int pend_overrun;
    int pend_break;
};

static srx_port g_port[SRX_MAX_HANDLES];
static int g_generation = 0;

#define SRX_MAX_SIMS SRX_MAX_HANDLES
static srx_sim g_sim[SRX_MAX_SIMS];

/* Only the stack's thread touches these. */
static char g_error[512] = "";
static char g_none[1] = "";
static char *g_text = NULL;
static size_t g_text_cap = 0;
static int g_text_size = 0;
static unsigned char *g_bytes = NULL;
static size_t g_bytes_cap = 0;
static int g_bytes_length = 0;

/* The last listing, and the stamp of the set of ports it saw. Known: the set
 * held still while it was listed, so the two belong together. */
static srx_listed_port *g_list = NULL;
static int g_list_count = 0;
static int g_list_known = 0;
static unsigned g_list_stamp = 0;

/* How often the ports are listed again when they will not hold still. */
#define LISTING_TRIES 5

/* The set of ports the stack was last given the names of, which is what
 * srx_ports_changed compares with. Not always the one above: asking about
 * one port may have listed them again without telling the stack so. */
static int g_told = 0;
static unsigned g_told_stamp = 0;

/* ------------------------------------------------------------------------- */
/* clocks                                                                     */
/* ------------------------------------------------------------------------- */

double srxi_monotonic_us(void)
{
#if defined(_WIN32)
    static LARGE_INTEGER frequency;
    LARGE_INTEGER now;
    if (frequency.QuadPart == 0) QueryPerformanceFrequency(&frequency);
    QueryPerformanceCounter(&now);
    return (double)now.QuadPart * 1e6 / (double)frequency.QuadPart;
#else
    struct timespec now;
    if (clock_gettime(CLOCK_MONOTONIC, &now) != 0) return 0.0;
    return (double)now.tv_sec * 1e6 + (double)now.tv_nsec / 1e3;
#endif
}

int srxi_only_speed(const srx_settings *want, const srx_settings *before)
{
    static const srx_settings plain = {0, 8, SRX_PARITY_NONE, 1, SRX_FLOW_NONE};
    const srx_settings *was = before != NULL ? before : &plain;
    return want->baud != was->baud && want->data_bits == was->data_bits && want->parity == was->parity &&
           want->stop_bits == was->stop_bits && want->flow == was->flow;
}

void srxi_copy_text(char *into, size_t size, const char *text)
{
    size_t n = strlen(text);
    if (n >= size) {
        n = size - 1;
        /* back to where the character that does not fit begins */
        while (n > 0 && ((unsigned char)text[n] & 0xC0) == 0x80) n--;
    }
    memcpy(into, text, n);
    into[n] = 0;
}

/* Seconds since 1970. */
static double wall_seconds(void)
{
#if defined(_WIN32)
    FILETIME ft;
    ULARGE_INTEGER t;
    GetSystemTimeAsFileTime(&ft);
    t.LowPart = ft.dwLowDateTime;
    t.HighPart = ft.dwHighDateTime;
    return ((double)t.QuadPart - 116444736000000000.0) / 1e7;
#else
    struct timespec now;
    if (clock_gettime(CLOCK_REALTIME, &now) != 0) return 0.0;
    return (double)now.tv_sec + (double)now.tv_nsec / 1e9;
#endif
}

/* ------------------------------------------------------------------------- */
/* errors, text and bytes out                                                 */
/* ------------------------------------------------------------------------- */

static int fail(const char *format, ...)
{
    va_list args;
    va_start(args, format);
    vsnprintf(g_error, sizeof g_error, format, args);
    va_end(args);
    return 0;
}

static void clear_error(void) { g_error[0] = 0; }

/* Room for `size` bytes of text and a terminator, or 0. */
static int want_text(size_t size)
{
    if (size + 1 > g_text_cap) {
        size_t cap = size + 1 < 256 ? 256 : size + 1;
        char *grown = (char *)realloc(g_text, cap);
        if (grown == NULL) {
            g_text_size = 0;
            if (g_text != NULL) g_text[0] = 0;
            return fail("out of memory");
        }
        g_text = grown;
        g_text_cap = cap;
    }
    g_text[0] = 0;
    g_text_size = 0;
    return 1;
}

static const char *set_text(const char *text)
{
    size_t n = text ? strlen(text) : 0;
    if (!want_text(n)) return g_none;
    if (n > 0) memcpy(g_text, text, n);
    g_text[n] = 0;
    g_text_size = (int)n;
    return g_text;
}

static const char *no_text(void)
{
    g_text_size = 0;
    if (g_text != NULL) g_text[0] = 0;
    return g_none;
}

/* Room for `count` bytes out, or 0. */
static int want_bytes(size_t count)
{
    g_bytes_length = 0;
    if (count > g_bytes_cap || g_bytes == NULL) {
        size_t cap = count < 256 ? 256 : count;
        unsigned char *grown = (unsigned char *)realloc(g_bytes, cap);
        if (grown == NULL) return fail("out of memory");
        g_bytes = grown;
        g_bytes_cap = cap;
    }
    return 1;
}

static char lower_of(char c) { return (c >= 'A' && c <= 'Z') ? (char)(c + 32) : c; }

static int same_text_nocase(const char *a, const char *b)
{
    while (*a && *b) {
        if (lower_of(*a) != lower_of(*b)) return 0;
        a++;
        b++;
    }
    return *a == 0 && *b == 0;
}

static int begins_nocase(const char *text, const char *prefix)
{
    while (*prefix) {
        if (lower_of(*text) != lower_of(*prefix)) return 0;
        text++;
        prefix++;
    }
    return 1;
}

static int contains_nocase(const char *text, const char *part)
{
    size_t n = strlen(part);
    if (n == 0) return 1;
    for (; *text; text++) {
        size_t i = 0;
        while (i < n && text[i] && lower_of(text[i]) == lower_of(part[i])) i++;
        if (i == n) return 1;
    }
    return 0;
}

/* How long the UTF-8 character that starts at s is, if it is whole and
 * valid within n bytes (1 to 4); 0 if it is not valid; -1 if it is the
 * beginning of one that the n bytes cut short. */
static int utf8_length(const unsigned char *s, size_t n)
{
    unsigned char c = s[0];
    unsigned long point, least;
    int need, i;
    if (c < 0x80) return 1;
    if (c >= 0xC2 && c <= 0xDF) {
        need = 1;
        point = c & 0x1Fu;
        least = 0x80;
    } else if (c >= 0xE0 && c <= 0xEF) {
        need = 2;
        point = c & 0x0Fu;
        least = 0x800;
    } else if (c >= 0xF0 && c <= 0xF4) {
        need = 3;
        point = c & 0x07u;
        least = 0x10000;
    } else {
        return 0;
    }
    for (i = 1; i <= need; i++) {
        if ((size_t)i >= n) return -1;
        if ((s[i] & 0xC0) != 0x80) return 0;
        point = (point << 6) | (s[i] & 0x3Fu);
    }
    if (point < least || point > 0x10FFFF || (point >= 0xD800 && point <= 0xDFFF)) return 0;
    return need + 1;
}

/* Bytes from a device as text the engine will take: what is valid UTF-8
 * stays as it is, and any other byte becomes the character of that number
 * (as ISO 8859-1 reads it), so nothing is dropped and nothing is refused.
 * The result goes to the text buffer; 0 if there was no memory. */
static int text_from_bytes(const unsigned char *bytes, size_t count)
{
    size_t i = 0, o = 0;
    if (!want_text(count * 2)) return 0;
    while (i < count) {
        int k = utf8_length(bytes + i, count - i);
        if (k >= 1) {
            memcpy(g_text + o, bytes + i, (size_t)k);
            o += (size_t)k;
            i += (size_t)k;
        } else {
            unsigned char c = bytes[i++];
            g_text[o++] = (char)(0xC0 | (c >> 6));
            g_text[o++] = (char)(0x80 | (c & 0x3F));
        }
    }
    g_text[o] = 0;
    g_text_size = (int)o;
    return 1;
}

/* ------------------------------------------------------------------------- */
/* buffers                                                                    */
/* ------------------------------------------------------------------------- */

/* Room for `extra` more bytes at the end, or 0 (the limit, or no memory). */
static int buf_reserve(srx_buf *b, size_t extra)
{
    size_t cap;
    unsigned char *grown;
    if (extra > b->limit || b->len > b->limit - extra) return 0;
    if (b->data != NULL && b->start + b->len + extra <= b->cap) return 1;
    if (b->data != NULL && b->len + extra <= b->cap) {
        memmove(b->data, b->data + b->start, b->len);
        b->start = 0;
        return 1;
    }
    cap = b->cap < 4096 ? 4096 : b->cap * 2;
    while (cap < b->len + extra) cap *= 2;
    if (cap > b->limit) cap = b->limit;
    grown = (unsigned char *)malloc(cap);
    if (grown == NULL) return 0;
    if (b->len > 0) memcpy(grown, b->data + b->start, b->len);
    free(b->data);
    b->data = grown;
    b->cap = cap;
    b->start = 0;
    return 1;
}

static int buf_append(srx_buf *b, const unsigned char *bytes, size_t count)
{
    if (count == 0) return 1;
    if (!buf_reserve(b, count)) return 0;
    memcpy(b->data + b->start + b->len, bytes, count);
    b->len += count;
    return 1;
}

static void buf_consume(srx_buf *b, size_t count)
{
    if (count >= b->len) {
        b->start = 0;
        b->len = 0;
    } else {
        b->start += count;
        b->len -= count;
    }
}

static void buf_free(srx_buf *b)
{
    free(b->data);
    b->data = NULL;
    b->cap = b->start = b->len = 0;
}

/* ------------------------------------------------------------------------- */
/* handles                                                                    */
/* ------------------------------------------------------------------------- */

static int handle_of(int index) { return ((g_port[index].gen & 0x3fffff) << 8) | (index + 1); }

static int index_of(const srx_port *p) { return (int)(p - g_port); }

/* The open port of a handle, or NULL. Says why not. Lock held. */
static srx_port *slot_of(int handle)
{
    int index = (handle & 0xff) - 1;
    srx_port *p;
    if (handle <= 0 || index < 0 || index >= SRX_MAX_HANDLES) {
        fail("not a serialxt handle");
        return NULL;
    }
    p = &g_port[index];
    if (p->kind <= SRX_KIND_OPENING || handle_of(index) != handle) {
        fail("that port has been closed");
        return NULL;
    }
    return p;
}

/* A free slot, stamped with a new generation, or NULL. Lock held. */
static srx_port *new_slot(void)
{
    int i;
    for (i = 0; i < SRX_MAX_HANDLES; i++) {
        if (g_port[i].kind == SRX_KIND_FREE) {
            srx_port *p = &g_port[i];
            memset(p, 0, sizeof *p);
            g_generation++;
            if ((g_generation & 0x3fffff) == 0) g_generation = 1;
            p->gen = g_generation;
            p->kind = SRX_KIND_OPENING;
            return p;
        }
    }
    fail("too many ports are open (%d at most)", SRX_MAX_HANDLES);
    return NULL;
}

static void free_slot(srx_port *p)
{
    buf_free(&p->rx);
    buf_free(&p->tx);
    free(p->events);
    p->events = NULL;
    p->native = NULL;
    p->sim = NULL;
    p->kind = SRX_KIND_FREE;
}

/* ------------------------------------------------------------------------- */
/* the event queue (lock held)                                                */
/* ------------------------------------------------------------------------- */

static double event_seconds(const srx_port *p)
{
    const srx_sim *s = p->sim;
    if (s != NULL) {
        if (s->stepped) return s->clock_us / 1e6;
        /* a simulated port catching up: what happened on the way happened then */
        return wall_seconds() - (s->target_us - s->clock_us) / 1e6;
    }
    return wall_seconds();
}

static void push_event(srx_port *p, int kind, int value)
{
    srx_event *e;
    if (p->events == NULL) return;
    if (p->event_count == SRX_MAX_EVENTS) {
        p->event_head = (p->event_head + 1) % SRX_MAX_EVENTS;
        p->event_count--;
        p->dropped += 1;
    }
    e = &p->events[(p->event_head + p->event_count) % SRX_MAX_EVENTS];
    e->kind = kind;
    e->value = value;
    e->seconds = event_seconds(p);
    p->event_count++;
}

/* The port's clock, in microseconds: its own, if it is simulated. */
static double port_us(const srx_port *p) { return p->sim != NULL ? p->sim->clock_us : srxi_monotonic_us(); }

/* The time that one byte takes on the wire. */
static double frame_us(const srx_settings *s)
{
    int bits = 1 + s->data_bits + (s->parity != SRX_PARITY_NONE ? 1 : 0) + s->stop_bits;
    return (double)bits * 1e6 / (double)s->baud;
}

/* ------------------------------------------------------------------------- */
/* breaks (lock held)                                                         */
/* ------------------------------------------------------------------------- */

/* A BREAK TAKES ITS TURN. It begins when all that was written before it has
 * gone, and what is written after it goes when it has ended and the wire has
 * been at rest for the time of one byte (which lets the other end find where
 * the next byte begins, and is what an SDI-12 sensor asks for). So a stack
 * can write a frame, a break and the next frame in one go, as DMX lights
 * want them. One that is to go at once goes after srx_discard. Flow control
 * holds bytes back, and with them a break that comes after some; a break is
 * no byte, and with nothing before it none holds it back.
 *
 * A port's breaks stand in a line, each with the number of bytes that go
 * before it. What srxi_tx_waiting and srxi_tx_peek tell of is what may go
 * NOW, so that neither a port's thread nor the simulator has to know why it
 * is not more. At a real device the thread turns a break on and off, when
 * srxi_break_now says so: on Linux turning one on can take as long as the
 * output before it, which the stack is not to wait for. */

static int resting(const srx_port *p) { return p->rest_until > port_us(p); }

/* Whether it is a break's turn. */
static int break_is_next(const srx_port *p)
{
    return p->break_stage == SRX_BREAK_NONE && p->break_count > 0 && p->breaks[0].ahead == 0 && !resting(p);
}

/* The bytes in tx whose turn it is. */
static size_t tx_free(const srx_port *p)
{
    if (p->break_stage != SRX_BREAK_NONE || resting(p)) return 0;
    return p->break_count > 0 ? p->breaks[0].ahead : p->tx.len;
}

/* The first `count` bytes in tx have gone. */
static void tx_took(srx_port *p, size_t count)
{
    buf_consume(&p->tx, count);
    if (p->break_count > 0) p->breaks[0].ahead -= count < p->breaks[0].ahead ? count : p->breaks[0].ahead;
}

static int break_is_on(const srx_port *p) { return p->break_stage == SRX_BREAK_STARTING || p->break_stage == SRX_BREAK_ON; }

static void break_ends_in(srx_port *p, int milliseconds)
{
    p->break_until = milliseconds > 0 ? port_us(p) + milliseconds * 1000.0 : 0.0;
}

/* The first of the line is on. */
static void break_begun(srx_port *p)
{
    p->break_stage = SRX_BREAK_ON;
    break_ends_in(p, p->breaks[0].milliseconds);
}

static void drop_first_break(srx_port *p)
{
    p->break_count--;
    memmove(&p->breaks[0], &p->breaks[1], sizeof p->breaks[0] * (size_t)p->break_count);
}

/* The one that is on is over. (Nobody has to turn off a simulated one.) */
static void break_over(srx_port *p)
{
    drop_first_break(p);
    p->break_stage = SRX_BREAK_STOPPING;
    if (p->sim != NULL) srxi_report_break_ended(p);
}

/* Those that wait for their turn are taken back. */
static void drop_waiting_breaks(srx_port *p) { p->break_count = break_is_on(p) ? 1 : 0; }

/* The port is being closed, and nobody is left to end a break that has no end
 * of its own: one that is on is over, and one that waits does not begin. */
static void drop_endless_breaks(srx_port *p)
{
    size_t ahead = 0;
    int i, kept;
    if (break_is_on(p) && p->breaks[0].milliseconds == 0) break_over(p);
    for (i = kept = 0; i < p->break_count; i++) {
        ahead += p->breaks[i].ahead;
        if (p->breaks[i].milliseconds == 0) continue;
        p->breaks[kept].milliseconds = p->breaks[i].milliseconds;
        p->breaks[kept++].ahead = ahead;
        ahead = 0;
    }
    p->break_count = kept;
}

/* One more, at the end of the line. 0 (and says why) if there is no room in
 * it. Two with nothing written between them would be one on the wire, so the
 * second takes the first one's place: the break ends when IT does. */
static int add_break(srx_port *p, int milliseconds)
{
    size_t before = 0;
    int i;
    for (i = 0; i < p->break_count; i++) before += p->breaks[i].ahead;
    if (p->break_count > 0 && before == p->tx.len) {
        p->breaks[p->break_count - 1].milliseconds = milliseconds;
        if (p->break_count == 1 && p->break_stage == SRX_BREAK_ON) break_ends_in(p, milliseconds);
        return 1;
    }
    if (p->break_count == SRX_MAX_BREAKS)
        return fail("too many breaks are waiting for their turn (%d at most)", SRX_MAX_BREAKS);
    p->breaks[p->break_count].ahead = p->tx.len - before;
    p->breaks[p->break_count].milliseconds = milliseconds;
    p->break_count++;
    return 1;
}

/* Whether the other end of a real port holds off what the chip has: by the
 * line for that, if the device has lines to read. */
static int held_off(const srx_port *p)
{
    return p->set.flow == SRX_FLOW_HARDWARE && p->lines_known && !(p->in_signals & SRX_SIGNAL_CTS);
}

/* When the wire is free of all that a real device was given. The system has
 * nothing left, but the chip may have the last of it, and few drivers tell.
 * At the port's speed it has gone in the time that so many bytes take, from
 * now on; and by `wire_until` if nothing held it up on the way, which only
 * flow control does. */
static double wire_free_at(const srx_port *p)
{
    double latest = p->empty_since + p->unseen * frame_us(&p->set);
    return p->set.flow == SRX_FLOW_NONE && p->wire_until < latest ? p->wire_until : latest;
}

/* ------------------------------------------------------------------------- */
/* what a backend's thread calls (lock held)                                  */
/* ------------------------------------------------------------------------- */

size_t srxi_rx_space(srx_port *port) { return port->rx.len >= port->rx.limit ? 0 : port->rx.limit - port->rx.len; }

size_t srxi_rx_deliver(srx_port *port, const unsigned char *bytes, size_t count)
{
    size_t space = srxi_rx_space(port);
    if (count > space) count = space;
    if (count == 0) return 0;
    if (!buf_append(&port->rx, bytes, count)) {
        /* no memory for them: they are lost, and counted as an overrun */
        port->n_overrun += (double)count;
        push_event(port, SRX_EVENT_OVERRUN, count > 0x7fffffff ? 0x7fffffff : (int)count);
        return count;
    }
    port->n_read += (double)count;
    port->rx_at = port_us(port);
    return count;
}

size_t srxi_tx_waiting(srx_port *port) { return tx_free(port); }

size_t srxi_tx_peek(srx_port *port, unsigned char *into, size_t max, unsigned *generation)
{
    size_t count = tx_free(port);
    if (count > max) count = max;
    if (count > 0) memcpy(into, port->tx.data + port->tx.start, count);
    *generation = port->tx_gen;
    return count;
}

void srxi_tx_done(srx_port *port, size_t count, unsigned generation, double given_at)
{
    if (generation == port->tx_gen) {
        if (count > port->tx.len) count = port->tx.len;
        tx_took(port, count);
    }
    port->n_written += (double)count;
    if (given_at > port->wire_until) port->wire_until = given_at;
    port->wire_until += (double)count * frame_us(&port->set);
    port->empty_since = 0.0;
    port->unseen = count < (size_t)(SRX_MOST_UNSEEN - port->unseen) ? port->unseen + (int)count : SRX_MOST_UNSEEN;
}

int srxi_out_left(srx_port *port) { return port->tx.len > 0 || port->break_count > 0 || port->break_stage != SRX_BREAK_NONE; }

int srxi_break_now(srx_port *port, size_t held)
{
    double now = srxi_monotonic_us();
    if (port->break_stage == SRX_BREAK_ON && port->break_until > 0 && now >= port->break_until) break_over(port);
    if (port->break_stage == SRX_BREAK_STOPPING) return -1;
    if (held > 0) {
        port->empty_since = 0.0;
        return 0;
    }
    /* (the chip does not send either while the other end holds it off) */
    if (port->empty_since == 0.0 || held_off(port)) port->empty_since = now;
    if (now < wire_free_at(port)) return 0;
    port->unseen = 0;
    if (!break_is_next(port)) return 0;
    port->break_stage = SRX_BREAK_STARTING;
    return 1;
}

double srxi_break_wait(srx_port *port, double longest)
{
    double now = srxi_monotonic_us(), wait = longest;
    if (port->break_stage == SRX_BREAK_STOPPING) wait = 0.0;
    else if (port->break_stage == SRX_BREAK_ON && port->break_until > 0) wait = port->break_until - now;
    else if (resting(port) && srxi_out_left(port)) wait = port->rest_until - now;
    else if (break_is_next(port)) {
        /* it waits for the wire. While the system still has something, it is
         * asked again when that should have gone, and then more often; if it
         * has it for much longer than that, something holds it up, and the
         * thread's ordinary looks will do. */
        if (port->empty_since > 0) wait = wire_free_at(port) - now;
        else if (now < port->wire_until) wait = port->wire_until - now;
        else if (now < port->wire_until + 100000.0) wait = 3000.0;
    }
    return wait < 0.0 ? 0.0 : wait < longest ? wait : longest;
}

void srxi_report_signals(srx_port *port, int in_signals)
{
    int changed;
    in_signals &= SRX_SIGNALS_IN;
    changed = in_signals ^ port->in_signals;
    port->in_signals = in_signals;
    port->lines_known = 1;
    if (changed & SRX_SIGNAL_CTS) push_event(port, SRX_EVENT_CTS, (in_signals & SRX_SIGNAL_CTS) != 0);
    if (changed & SRX_SIGNAL_DSR) push_event(port, SRX_EVENT_DSR, (in_signals & SRX_SIGNAL_DSR) != 0);
    if (changed & SRX_SIGNAL_DCD) push_event(port, SRX_EVENT_DCD, (in_signals & SRX_SIGNAL_DCD) != 0);
    if (changed & SRX_SIGNAL_RING) push_event(port, SRX_EVENT_RING, (in_signals & SRX_SIGNAL_RING) != 0);
}

void srxi_report_errors(srx_port *port, int framing, int parity, int overrun, int breaks)
{
    if (framing > 0) {
        port->n_framing += framing;
        push_event(port, SRX_EVENT_FRAMING, framing);
    }
    if (parity > 0) {
        port->n_parity += parity;
        push_event(port, SRX_EVENT_PARITY, parity);
    }
    if (overrun > 0) {
        port->n_overrun += overrun;
        push_event(port, SRX_EVENT_OVERRUN, overrun);
    }
    if (breaks > 0) {
        port->n_break += breaks;
        push_event(port, SRX_EVENT_BREAK, breaks);
    }
}

void srxi_report_full(srx_port *port)
{
    if (port->full_reported) return;
    port->full_reported = 1;
    push_event(port, SRX_EVENT_FULL, 0);
}

void srxi_report_sent(srx_port *port)
{
    if (!port->sent_owed || port->tx.len > 0) return;
    port->sent_owed = 0;
    push_event(port, SRX_EVENT_SENT, 0);
}

void srxi_report_break_began(srx_port *port, int ok)
{
    if (ok) {
        /* (if the stack has ended it meanwhile, that is still to be done) */
        if (port->break_stage == SRX_BREAK_STARTING) break_begun(port);
        return;
    }
    if (port->break_stage == SRX_BREAK_STARTING) drop_first_break(port);
    port->break_stage = SRX_BREAK_NONE;
}

void srxi_report_break_ended(srx_port *port)
{
    port->break_stage = SRX_BREAK_NONE;
    port->rest_until = port_us(port) + frame_us(&port->set);
}

void srxi_report_lost(srx_port *port, const char *why)
{
    if (port->lost) return;
    port->lost = 1;
    snprintf(port->lost_why, sizeof port->lost_why, "%s", why && why[0] ? why : "the device went away");
    port->in_signals = 0;
    port->break_count = 0;
    port->break_stage = SRX_BREAK_NONE;
    push_event(port, SRX_EVENT_LOST, 0);
}

/* ------------------------------------------------------------------------- */
/* a build with no backend: the simulated ports are the whole library         */
/* ------------------------------------------------------------------------- */

#if defined(SRX_NO_BACKEND)
static void no_backend(char *why, size_t why_size)
{
    snprintf(why, why_size, "this copy of serialxt reaches no real serial ports; open a simulated one (sim:loopback, "
                            "sim:board, sim:link-a, sim:link-b)");
}
const char *srxi_native_name(void) { return "simulated ports only"; }
int srxi_native_canonical(const char *name, char *canonical, size_t size, char *why, size_t why_size)
{
    (void)why;
    (void)why_size;
    snprintf(canonical, size, "%s", name);
    return 1;
}
srx_native *srxi_native_open(const char *canonical, const srx_settings *settings, srx_port *port, char *why,
                            size_t why_size)
{
    (void)canonical;
    (void)settings;
    (void)port;
    no_backend(why, why_size);
    return NULL;
}
void srxi_native_close(srx_native *native) { (void)native; }
int srxi_native_configure(srx_native *native, const srx_settings *settings, char *why, size_t why_size)
{
    (void)native;
    (void)settings;
    no_backend(why, why_size);
    return 0;
}
void srxi_native_wake(srx_native *native) { (void)native; }
int srxi_native_set_signal(srx_native *native, int signal, int on, char *why, size_t why_size)
{
    (void)native;
    (void)signal;
    (void)on;
    no_backend(why, why_size);
    return 0;
}
int srxi_native_has_breaks(srx_native *native, char *why, size_t why_size)
{
    (void)native;
    no_backend(why, why_size);
    return 0;
}
int srxi_native_signals(srx_native *native)
{
    (void)native;
    return -1;
}
void srxi_native_discard(srx_native *native, int input, int output)
{
    (void)native;
    (void)input;
    (void)output;
}
size_t srxi_native_out_waiting(srx_native *native)
{
    (void)native;
    return 0;
}
int srxi_native_list(srx_listed_port **list, char *why, size_t why_size)
{
    (void)why;
    (void)why_size;
    *list = NULL;
    return 0;
}
unsigned srxi_native_list_stamp(void) { return 0; }
#endif

/* ------------------------------------------------------------------------- */
/* lines of text in what has arrived (lock held)                              */
/* ------------------------------------------------------------------------- */

static const unsigned char *find_bytes(const unsigned char *in, size_t n, const unsigned char *what, size_t m)
{
    const unsigned char *at = in;
    if (m == 0 || n < m) return NULL;
    while ((size_t)(in + n - at) >= m) {
        at = (const unsigned char *)memchr(at, what[0], (size_t)(in + n - at) - (m - 1));
        if (at == NULL) return NULL;
        if (m == 1 || memcmp(at + 1, what + 1, m - 1) == 0) return at;
        at++;
    }
    return NULL;
}

/* Counts the whole lines that have arrived since the last count. */
static void scan_lines(srx_port *p)
{
    const unsigned char *d;
    size_t n = p->rx.len, m = p->ending_len, i = p->scan;
    if (p->rx.data == NULL) return; /* (to a null pointer C lets nothing be added, not even 0) */
    d = p->rx.data + p->rx.start;
    while (i + m <= n) {
        const unsigned char *hit = find_bytes(d + i, n - i, p->ending, m);
        if (hit == NULL) {
            /* an ending may still begin in the last m - 1 bytes */
            if (n - i > m - 1) i = n - (m - 1);
            break;
        }
        p->lines++;
        i = (size_t)(hit - d) + m;
    }
    p->scan = i;
}

/* The stack took bytes by number, threw input away or changed what ends a
 * line: the count starts again. */
static void rescan_lines(srx_port *p)
{
    p->scan = 0;
    p->lines = 0;
}

/* ------------------------------------------------------------------------- */
/* the simulated ports (lock held)                                            */
/* ------------------------------------------------------------------------- */

static int rx_full(const srx_port *p) { return p->rx.len >= p->rx.limit; }

/* A simulated port's RTS: its own to set, unless hardware flow control runs
 * it, and then it is on while there is room. */
static int sim_rts(const srx_port *p)
{
    if (p->set.flow == SRX_FLOW_HARDWARE) return !rx_full(p);
    return (p->out_signals & SRX_SIGNAL_RTS) != 0;
}

/* The port at the far end of a cable, if one is open there and plugged in. */
static srx_port *sim_peer(const srx_port *p)
{
    srx_port *q;
    if (p->sim == NULL || p->sim->kind != SRX_KIND_LINK) return NULL;
    q = p->sim->end[1 - p->sim_end];
    return (q != NULL && !q->lost) ? q : NULL;
}

static int sim_in_signals(const srx_port *p)
{
    int m = p->sim_ring ? SRX_SIGNAL_RING : 0;
    if (p->lost) return 0;
    if (p->sim->kind == SRX_KIND_LOOP) {
        /* a loopback plug joins RTS to CTS, and DTR to DSR and DCD */
        if (sim_rts(p)) m |= SRX_SIGNAL_CTS;
        if (p->out_signals & SRX_SIGNAL_DTR) m |= SRX_SIGNAL_DSR | SRX_SIGNAL_DCD;
    } else if (p->sim->kind == SRX_KIND_BOARD) {
        m |= SRX_SIGNAL_CTS | SRX_SIGNAL_DSR | SRX_SIGNAL_DCD;
    } else {
        const srx_port *q = sim_peer(p);
        if (q != NULL) {
            if (sim_rts(q)) m |= SRX_SIGNAL_CTS;
            if (q->out_signals & SRX_SIGNAL_DTR) m |= SRX_SIGNAL_DSR | SRX_SIGNAL_DCD;
        }
    }
    return m;
}

static void sim_signals_changed(srx_sim *s)
{
    int e;
    for (e = 0; e < 2; e++) {
        srx_port *p = s->end[e];
        if (p != NULL && !p->lost) srxi_report_signals(p, sim_in_signals(p));
    }
}

/* Whether flow control is holding a simulated port's output back, and the
 * port whose full buffer is the reason (to tell it so). */
static int sim_blocked(const srx_port *p, srx_port **full)
{
    srx_port *q;
    *full = NULL;
    if (p->set.flow == SRX_FLOW_NONE || p->sim->kind == SRX_KIND_BOARD) return 0;
    if (p->sim->kind == SRX_KIND_LOOP) {
        if (!rx_full(p)) return 0;
        *full = p->sim->end[p->sim_end];
        return 1;
    }
    q = sim_peer(p);
    if (p->set.flow == SRX_FLOW_HARDWARE) {
        /* nothing at the far end holds CTS on, so nothing is sent */
        if (q == NULL) return 1;
        if (sim_rts(q)) return 0;
        if (q->set.flow == SRX_FLOW_HARDWARE) *full = q;
        return 1;
    }
    if (q != NULL && q->set.flow == SRX_FLOW_SOFTWARE && rx_full(q)) {
        *full = q;
        return 1;
    }
    return 0;
}

/* A break begins on a simulated port: the other end hears it. */
static void sim_break_begins(srx_port *p)
{
    srx_port *q = NULL;
    if (p->sim->kind == SRX_KIND_LOOP) q = p;
    else if (p->sim->kind == SRX_KIND_LINK) q = sim_peer(p);
    if (q != NULL && !q->lost) q->pend_break++;
    break_begun(p);
}

/* What a simulated port does whose wire is free: it begins the break whose
 * turn it is, or the next byte, if it has one and may. */
static void sim_next(srx_port *p)
{
    srx_port *full;
    if (p->lost || p->tx_busy_until > 0) return;
    if (break_is_next(p)) {
        sim_break_begins(p);
    } else if (tx_free(p) > 0) {
        if (!sim_blocked(p, &full)) p->tx_busy_until = p->sim->clock_us + frame_us(&p->set);
        else if (full != NULL) srxi_report_full(full);
    }
}

static void sim_kick(srx_sim *s)
{
    int e;
    for (e = 0; e < 2; e++) {
        if (s->end[e] != NULL) sim_next(s->end[e]);
    }
}

/* What a port set one way makes of a byte sent by a port set another way.
 * Returns 0 if the byte arrives as it was sent. */
static int sim_mismatch(const srx_settings *from, const srx_settings *to)
{
    if (from->baud != to->baud || from->data_bits != to->data_bits) return 2; /* rubbish */
    if (from->parity != to->parity) return 1;                                /* the byte, and a parity error */
    return 0;
}

static unsigned char sim_garbled(unsigned *state, unsigned char byte)
{
    *state = *state * 1103515245u + 12345u + byte;
    return (unsigned char)(*state >> 16);
}

/* One byte reaches a simulated port from the wire. */
static void sim_receive(srx_port *q, unsigned char byte, const srx_settings *from)
{
    int wrong;
    if (q == NULL || q->lost) return;
    if (from->data_bits < 8) byte &= (unsigned char)((1u << from->data_bits) - 1u);
    wrong = sim_mismatch(from, &q->set);
    if (wrong == 2) {
        byte = sim_garbled(&q->garble, byte);
        q->pend_framing++;
    } else if (wrong == 1) {
        q->pend_parity++;
    }
    if (srxi_rx_space(q) == 0) {
        /* no room and nothing held the sender off: the byte is lost */
        q->pend_overrun++;
        srxi_report_full(q);
        return;
    }
    srxi_rx_deliver(q, &byte, 1);
}

static void board_start_sending(srx_sim *s)
{
    if (s->out_busy_until == 0 && s->out_len > 0) s->out_busy_until = s->clock_us + frame_us(&g_board_settings);
}

/* The board prints a line (as Serial.println does: CR and LF after it). A
 * line there is no room for is dropped whole; that takes a flood of
 * commands, whose answers do not wait as the readings do (a real board's
 * would, and it would lose the commands instead). */
static void board_print(srx_sim *s, const char *text)
{
    size_t n = strlen(text), i;
    if ((size_t)s->out_len + n + 2 > sizeof s->out) return;
    for (i = 0; i < n + 2; i++) {
        unsigned char c = i < n ? (unsigned char)text[i] : (i == n ? '\r' : '\n');
        s->out[(s->out_head + s->out_len) % (int)sizeof s->out] = c;
        s->out_len++;
    }
    board_start_sending(s);
}

static void board_reset(srx_sim *s)
{
    s->booted = 0;
    s->boot_at = s->clock_us + SRX_BOARD_BOOT_US;
    s->reading_at = -1;
    s->rate_ms = 1000;
    s->led = 0;
    s->readings = 0;
    s->in_len = 0;
    s->out_head = 0;
    s->out_len = 0;
    s->out_busy_until = 0;
}

/* A value that rises and falls evenly between 0 and 1, once a `period`. */
static double board_wave(double seconds, double period)
{
    double phase = seconds / period;
    phase -= (double)(long long)phase;
    return phase < 0.5 ? phase * 2.0 : 2.0 - phase * 2.0;
}

static void board_reading(srx_sim *s)
{
    char line[SRX_BOARD_LINE + 1];
    double seconds = s->clock_us / 1e6;
    int tenths = 180 + (int)(80.0 * board_wave(seconds, 60.0) + 0.5);
    int light = 200 + (int)(600.0 * board_wave(seconds, 17.0) + 0.5);
    s->readings += 1;
    snprintf(line, sizeof line, "n=%.0f temp=%d.%d light=%d led=%d", s->readings, tenths / 10, tenths % 10, light,
             s->led);
    board_print(s, line);
}

static void board_command(srx_sim *s)
{
    char reply[SRX_BOARD_LINE + 40];
    const char *c = s->in;
    if (same_text_nocase(c, "PING")) {
        board_print(s, "PONG");
    } else if (same_text_nocase(c, "ID")) {
        board_print(s, "ID serialxt simulated board 1");
    } else if (same_text_nocase(c, "LED ON")) {
        s->led = 1;
        board_print(s, "OK LED ON");
    } else if (same_text_nocase(c, "LED OFF")) {
        s->led = 0;
        board_print(s, "OK LED OFF");
    } else if (same_text_nocase(c, "LED?")) {
        board_print(s, s->led ? "LED ON" : "LED OFF");
    } else if (begins_nocase(c, "RATE ")) {
        const char *digits = c + 5;
        int rate = 0, ok = digits[0] != 0;
        for (; *digits; digits++) {
            if (*digits < '0' || *digits > '9' || rate > 100000) {
                ok = 0;
                break;
            }
            rate = rate * 10 + (*digits - '0');
        }
        if (!ok || (rate != 0 && (rate < 10 || rate > 60000))) {
            board_print(s, "ERR RATE takes 0, or 10 to 60000 milliseconds");
        } else {
            s->rate_ms = rate;
            s->reading_at = rate > 0 ? s->clock_us + rate * 1000.0 : -1;
            snprintf(reply, sizeof reply, "OK RATE %d", rate);
            board_print(s, reply);
        }
    } else if (begins_nocase(c, "ECHO ")) {
        board_print(s, c + 5);
    } else if (same_text_nocase(c, "HELP")) {
        board_print(s, "COMMANDS PING, ID, LED ON, LED OFF, LED?, RATE ms, ECHO text, HELP");
    } else {
        snprintf(reply, sizeof reply, "ERR unknown command: %s", c);
        board_print(s, reply);
    }
}

/* One byte reaches the board from the port. */
static void board_receive(srx_sim *s, unsigned char byte, const srx_settings *from)
{
    if (!s->booted) return;
    if (sim_mismatch(from, &g_board_settings) == 2) {
        /* Sent at another speed or width, a byte is a framing error at the
         * board's end as well. The board makes nothing of it and drops the
         * line it was part of, so that the next line sent at its own speed
         * is heard whole and not with rubbish before it. */
        s->in_len = 0;
        return;
    }
    if (byte == '\r' || byte == '\n') {
        if (s->in_len > 0) {
            s->in[s->in_len] = 0;
            board_command(s);
            s->in_len = 0;
        }
        return;
    }
    if (byte < 0x20 || byte > 0x7e) return;
    if (s->in_len >= SRX_BOARD_LINE) {
        s->in_len = 0;
        board_print(s, "ERR line too long");
        return;
    }
    s->in[s->in_len++] = (char)byte;
}

static void sim_flush_errors(srx_sim *s)
{
    int e;
    for (e = 0; e < 2; e++) {
        srx_port *p = s->end[e];
        if (p == NULL) continue;
        srxi_report_errors(p, p->pend_framing, p->pend_parity, p->pend_overrun, p->pend_break);
        p->pend_framing = p->pend_parity = p->pend_overrun = p->pend_break = 0;
    }
}

/* Moves a simulated port's world on to `target`, one happening at a time:
 * a byte leaving a port, a byte leaving the board, the board starting up or
 * taking a reading, a timed break ending, and the rest after it. */
static void sim_advance(srx_sim *s, double target)
{
    if (target < s->clock_us) target = s->clock_us;
    s->target_us = target;
    for (;;) {
        double when = target;
        int who = -1, e;
        for (e = 0; e < 2; e++) {
            const srx_port *p = s->end[e];
            if (p == NULL) continue;
            if (p->tx_busy_until > 0 && p->tx_busy_until <= when) {
                when = p->tx_busy_until;
                who = e;
            }
            if (p->break_stage == SRX_BREAK_ON && p->break_until > 0 && p->break_until <= when) {
                when = p->break_until;
                who = 2 + e;
            }
            if (resting(p) && p->rest_until <= when) {
                when = p->rest_until;
                who = 7 + e;
            }
        }
        if (s->kind == SRX_KIND_BOARD) {
            if (s->out_busy_until > 0 && s->out_busy_until <= when) {
                when = s->out_busy_until;
                who = 4;
            }
            if (s->boot_at >= 0 && s->boot_at <= when) {
                when = s->boot_at;
                who = 5;
            }
            /* due, and there is room for it: at a RATE faster than 9600
             * baud carries, one reading goes out behind the other and none
             * is left out, as from a real board (whose sketch counts the
             * next wait from when this one was due, as here below) */
            if (s->reading_at >= 0 && s->reading_at <= when && s->out_len + SRX_BOARD_READING <= SRX_BOARD_WAITING) {
                when = s->reading_at;
                who = 6;
            }
        }
        if (who < 0) break;
        if (when > s->clock_us) s->clock_us = when;
        if (who < 2) {
            srx_port *p = s->end[who];
            p->tx_busy_until = 0;
            if (p->tx.len > 0 && !p->lost) {
                unsigned char byte = p->tx.data[p->tx.start];
                tx_took(p, 1);
                p->n_written += 1;
                if (s->kind == SRX_KIND_LOOP) sim_receive(p, byte, &p->set);
                else if (s->kind == SRX_KIND_BOARD) board_receive(s, byte, &p->set);
                else sim_receive(sim_peer(p), byte, &p->set);
                srxi_report_sent(p); /* (it is only news when nothing is left) */
                sim_next(p);
            }
        } else if (who < 4) {
            break_over(s->end[who - 2]);
        } else if (who > 6) {
            sim_next(s->end[who - 7]);
        } else if (who == 4) {
            unsigned char byte = s->out[s->out_head];
            s->out_head = (s->out_head + 1) % (int)sizeof s->out;
            s->out_len--;
            s->out_busy_until = 0;
            sim_receive(s->end[0], byte, &g_board_settings);
            board_start_sending(s);
        } else if (who == 5) {
            s->boot_at = -1;
            s->booted = 1;
            s->in_len = 0;
            board_print(s, "READY serialxt simulated board");
            s->reading_at = s->rate_ms > 0 ? s->clock_us + s->rate_ms * 1000.0 : -1;
        } else {
            board_reading(s);
            s->reading_at = s->rate_ms > 0 ? s->reading_at + s->rate_ms * 1000.0 : -1;
        }
        /* a line that changed (a full buffer drops RTS) changed now, not at
         * the end of the step */
        sim_signals_changed(s);
    }
    s->clock_us = target;
    /* errors are told once for the whole step, as a device's are told once
     * for each look at it: a wrong speed would otherwise be an event a byte */
    sim_flush_errors(s);
    sim_signals_changed(s);
}

/* Brings a simulated port whose clock follows the real one up to now. */
static void sim_catch_up(srx_sim *s)
{
    double now, elapsed;
    if (s->stepped) return;
    now = srxi_monotonic_us();
    elapsed = now - s->real_us;
    s->real_us = now;
    if (elapsed <= 0) return;
    if (elapsed > SRX_MAX_CATCH_UP_US) elapsed = SRX_MAX_CATCH_UP_US;
    sim_advance(s, s->clock_us + elapsed);
}

/* Something the stack did may have changed what can be sent or what the
 * lines read: settle it at the simulated port's present time. */
static void sim_settle(srx_sim *s)
{
    sim_kick(s);
    sim_flush_errors(s);
    sim_signals_changed(s);
}

/* A simulated port is being closed: what it would send in the next second, its
 * breaks in their turn, goes out at once. Only a cable has another end, where
 * that is heard: the loopback plug and the board go with their port. */
static void sim_goodbye(srx_port *p)
{
    double left = 1e6 + 1e-3; /* rounding must not cost the last byte of the second */
    double byte_us = frame_us(&p->set);
    srx_port *full;
    if (p->sim->kind != SRX_KIND_LINK) return;
    while (left > 0) {
        if (p->break_stage == SRX_BREAK_ON) {
            left -= p->break_until - p->sim->clock_us + byte_us;
            break_over(p);
        } else if (p->break_count > 0 && p->breaks[0].ahead == 0) {
            sim_break_begins(p);
        } else {
            unsigned char byte;
            if (p->tx.len == 0 || left < byte_us || sim_blocked(p, &full)) break;
            left -= byte_us;
            byte = p->tx.data[p->tx.start];
            tx_took(p, 1);
            sim_receive(sim_peer(p), byte, &p->set);
        }
    }
}

/* The parts of a simulated port's name, "sim:" kind [":" id]. The canonical
 * name is the lower-case spelling. 0 (and says why) if it is not one. */
static int sim_parse(const char *name, char *canonical, size_t size, int *kind, int *end, char *id, size_t id_size)
{
    char lower[SRX_NAME_MAX];
    const char *rest, *tail;
    size_t i, n = strlen(name);
    if (n >= sizeof lower) return fail("that port name is too long");
    for (i = 0; i <= n; i++) lower[i] = lower_of(name[i]);
    rest = lower + 4;
    *end = 0;
    if (strncmp(rest, "loopback", 8) == 0) {
        *kind = SRX_KIND_LOOP;
        tail = rest + 8;
    } else if (strncmp(rest, "board", 5) == 0) {
        *kind = SRX_KIND_BOARD;
        tail = rest + 5;
    } else if (strncmp(rest, "link-a", 6) == 0 || strncmp(rest, "link-b", 6) == 0) {
        *kind = SRX_KIND_LINK;
        *end = rest[5] == 'b';
        tail = rest + 6;
    } else {
        tail = NULL;
    }
    if (tail != NULL && tail[0] == ':' && tail[1] != 0 && strlen(tail + 1) < id_size) {
        const char *c;
        for (c = tail + 1; *c; c++) {
            if (!((*c >= 'a' && *c <= 'z') || (*c >= '0' && *c <= '9') || *c == '-' || *c == '_' || *c == '.')) {
                tail = NULL;
                break;
            }
        }
        if (tail != NULL) snprintf(id, id_size, "%s", tail + 1);
    } else if (tail != NULL && tail[0] == 0) {
        id[0] = 0;
    } else {
        tail = NULL;
    }
    if (tail == NULL) {
        return fail("there is no simulated port named %s (they are sim:loopback, sim:board, sim:link-a and "
                    "sim:link-b, each with or without a colon and a word of letters and digits after it)",
                    name);
    }
    snprintf(canonical, size, "%s", lower);
    return 1;
}

/* Plugs a newly opened port into its simulated world, making that world if
 * this is the first port in it. 0 (and says why) if there is no room. */
static int sim_attach(srx_port *p, int kind, int end, const char *id)
{
    srx_sim *s = NULL;
    int i;
    if (kind == SRX_KIND_LINK) {
        for (i = 0; i < SRX_MAX_SIMS; i++) {
            if (g_sim[i].used && g_sim[i].kind == SRX_KIND_LINK && strcmp(g_sim[i].id, id) == 0) s = &g_sim[i];
        }
    }
    if (s == NULL) {
        for (i = 0; i < SRX_MAX_SIMS && s == NULL; i++) {
            if (!g_sim[i].used) s = &g_sim[i];
        }
        if (s == NULL) return fail("too many simulated ports are open");
        memset(s, 0, sizeof *s);
        s->used = 1;
        s->kind = kind;
        snprintf(s->id, sizeof s->id, "%s", id);
        s->real_us = srxi_monotonic_us();
        s->boot_at = -1;
        s->reading_at = -1;
        if (kind == SRX_KIND_BOARD) board_reset(s);
    } else {
        /* the far end has been open a while: bring it to now before joining */
        sim_catch_up(s);
    }
    s->end[end] = p;
    p->sim = s;
    p->sim_end = end;
    p->kind = kind;
    p->in_signals = 0;
    sim_settle(s);
    return 1;
}

static void sim_detach(srx_port *p)
{
    srx_sim *s = p->sim;
    if (s == NULL) return;
    s->end[p->sim_end] = NULL;
    p->sim = NULL;
    if (s->end[0] == NULL && s->end[1] == NULL) {
        s->used = 0;
        return;
    }
    sim_settle(s);
}

/* ------------------------------------------------------------------------- */
/* the library                                                                */
/* ------------------------------------------------------------------------- */

SRX_API int srx_abi_version(void) { return SRX_ABI_VERSION; }

SRX_API const char *srx_library_version(void)
{
    char text[128];
    snprintf(text, sizeof text, "serialxt ABI %d; %s", SRX_ABI_VERSION, srxi_native_name());
    return set_text(text);
}

SRX_API const char *srx_last_error(void) { return g_error; }

SRX_API int srx_text_length(const char *text) { return text ? (int)strlen(text) : 0; }

/* The text of the last call that returned text by srx_text (a line, what
 * was read as text), which may hold a NUL: its bytes and how many. */
SRX_API const char *srx_text(void) { return g_text ? g_text : g_none; }

SRX_API int srx_text_size(void) { return g_text ? g_text_size : 0; }

/* The bytes of the last srx_read or srx_read_line, and how many. */
SRX_API const unsigned char *srx_bytes(void) { return g_bytes ? g_bytes : (const unsigned char *)g_none; }

SRX_API int srx_bytes_length(void) { return g_bytes_length; }

/* ------------------------------------------------------------------------- */
/* the ports the machine has                                                  */
/* ------------------------------------------------------------------------- */

/* COM3 before COM10, ttyUSB2 before ttyUSB10: runs of digits compare as
 * numbers. */
static int natural_compare(const char *a, const char *b)
{
    while (*a && *b) {
        if (*a >= '0' && *a <= '9' && *b >= '0' && *b <= '9') {
            unsigned long long x = 0, y = 0;
            while (*a >= '0' && *a <= '9') x = x * 10 + (unsigned long long)(*a++ - '0');
            while (*b >= '0' && *b <= '9') y = y * 10 + (unsigned long long)(*b++ - '0');
            if (x != y) return x < y ? -1 : 1;
        } else {
            char ca = lower_of(*a), cb = lower_of(*b);
            if (ca != cb) return ca < cb ? -1 : 1;
            a++;
            b++;
        }
    }
    if (*a) return 1;
    if (*b) return -1;
    return 0;
}

static int compare_ports(const void *a, const void *b)
{
    return natural_compare(((const srx_listed_port *)a)->name, ((const srx_listed_port *)b)->name);
}

/* Asks the system again. The count, or -1 (and says why).
 * The stamp that is kept has to be the stamp of the list that is kept. A port
 * that comes or goes while the system is being asked can be in one and not in
 * the other, and then a later change can bring the machine to the stamp the
 * stack was told with, and hide from it that its list is wrong. So the stamp
 * is taken on both sides, and the ports are listed again until the two agree.
 * If they will not, the list is the best there is and is not taken for known. */
static int refresh_list(void)
{
    srx_listed_port *list = NULL;
    char why[256] = "";
    unsigned before, after = srxi_native_list_stamp();
    int count, tries = 0;
    do {
        free(list);
        list = NULL;
        before = after;
        count = srxi_native_list(&list, why, sizeof why);
        if (count < 0) {
            fail("%s", why[0] ? why : "the system could not list its serial ports");
            return -1;
        }
        after = srxi_native_list_stamp();
    } while (after != before && ++tries < LISTING_TRIES);
    if (count > 1) qsort(list, (size_t)count, sizeof *list, compare_ports);
    free(g_list);
    g_list = list;
    g_list_count = count;
    g_list_known = after == before;
    g_list_stamp = after;
    return count;
}

static const srx_listed_port *listed(const char *canonical)
{
    int i;
    for (i = 0; i < g_list_count; i++) {
        if (strcmp(g_list[i].name, canonical) == 0) return &g_list[i];
    }
    return NULL;
}

/* What is known NOW of one port of the machine, or NULL (and says why).
 * The last listing answers while the set of ports is still the one it saw,
 * so asking about each port of a list costs one listing and not one for
 * each. Once a port has come or gone, or for a name that is not in it, the
 * system is asked again: a port that was pulled out is not described from
 * memory. */
static const srx_listed_port *look_up(const char *canonical)
{
    const srx_listed_port *info = NULL;
    if (g_list_known && srxi_native_list_stamp() == g_list_stamp) info = listed(canonical);
    if (info == NULL) {
        if (refresh_list() < 0) return NULL;
        info = listed(canonical);
    }
    if (info == NULL) fail("there is no serial port named %s", canonical);
    return info;
}

/* A new listing, for the stack to have the names of. One that is not known to
 * be right is told all the same, and srx_ports_changed goes on saying that
 * there is another to be had. */
static int list_for_stack(void)
{
    int count = refresh_list();
    if (count >= 0) {
        g_told = g_list_known;
        g_told_stamp = g_list_stamp;
    }
    return count;
}

/* The names of the machine's serial ports now, one to a line. */
SRX_API const char *srx_ports_text(void)
{
    size_t size = 0, at = 0;
    int i;
    clear_error();
    if (list_for_stack() < 0) return no_text();
    for (i = 0; i < g_list_count; i++) size += strlen(g_list[i].name) + 1;
    if (!want_text(size)) return g_none;
    for (i = 0; i < g_list_count; i++) {
        size_t n = strlen(g_list[i].name);
        if (i > 0) g_text[at++] = '\n';
        memcpy(g_text + at, g_list[i].name, n);
        at += n;
    }
    g_text[at] = 0;
    g_text_size = (int)at;
    return g_text;
}

/* The names of the ports that have `part` somewhere in what is known of
 * them (any case), one to a line. "2341:0043" finds a vendor and product. */
SRX_API const char *srx_ports_find(const char *part)
{
    size_t at = 0, size = 0;
    int i, found = 0;
    clear_error();
    if (part == NULL) part = "";
    if (list_for_stack() < 0) return no_text();
    for (i = 0; i < g_list_count; i++) size += strlen(g_list[i].name) + 1;
    if (!want_text(size)) return g_none;
    for (i = 0; i < g_list_count; i++) {
        const srx_listed_port *info = &g_list[i];
        char ids[24];
        size_t n;
        snprintf(ids, sizeof ids, "%s:%s", info->vendor_id, info->product_id);
        if (!(contains_nocase(info->name, part) || contains_nocase(info->description, part) ||
              contains_nocase(info->manufacturer, part) || contains_nocase(info->product, part) ||
              contains_nocase(info->serial_number, part) || contains_nocase(info->transport, part) ||
              contains_nocase(info->location, part) || (info->vendor_id[0] && contains_nocase(ids, part))))
            continue;
        n = strlen(info->name);
        if (found++ > 0) g_text[at++] = '\n';
        memcpy(g_text + at, info->name, n);
        at += n;
    }
    g_text[at] = 0;
    g_text_size = (int)at;
    return g_text;
}

/* 1 if the set of ports is not the one the stack last had the names of (a
 * device was plugged in or pulled out). Cheap: meant to be asked from a
 * timer. */
SRX_API int srx_ports_changed(void)
{
    clear_error();
    if (!g_told) return 1;
    return srxi_native_list_stamp() != g_told_stamp;
}

/* The simulated ports a stack can offer beside the real ones. */
SRX_API const char *srx_sim_ports_text(void)
{
    clear_error();
    return set_text("sim:loopback\nsim:board\nsim:link-a\nsim:link-b");
}

/* The name a port is known by, from what was typed, in `canonical`; 1 for a
 * real port, 2 for a simulated one, 0 (and says why) for neither. */
static int canonical_name(const char *name, char *canonical, size_t size, int *kind, int *end, char *id,
                          size_t id_size)
{
    char trimmed[SRX_NAME_MAX];
    char why[256] = "";
    size_t n;
    if (name == NULL) return fail("no port was named");
    while (*name == ' ' || *name == '\t') name++;
    n = strlen(name);
    while (n > 0 && (name[n - 1] == ' ' || name[n - 1] == '\t' || name[n - 1] == '\r' || name[n - 1] == '\n')) n--;
    if (n == 0) return fail("no port was named");
    if (n >= sizeof trimmed) return fail("that port name is too long");
    memcpy(trimmed, name, n);
    trimmed[n] = 0;
    if (begins_nocase(trimmed, "sim:")) return sim_parse(trimmed, canonical, size, kind, end, id, id_size) ? 2 : 0;
    if (!srxi_native_canonical(trimmed, canonical, size, why, sizeof why))
        return fail("%s", why[0] ? why : "that is not the name of a serial port");
    return 1;
}

static const char *sim_info(int kind, int end, const char *canonical, int which)
{
    switch (which) {
    case 0:
        return canonical;
    case 1:
        if (kind == SRX_KIND_LOOP) return "Simulated loopback plug (what is sent comes back)";
        if (kind == SRX_KIND_BOARD) return "Simulated board (a reading every second, and a few commands, at 9600 baud)";
        return end ? "Simulated cable, end B" : "Simulated cable, end A";
    case 2:
        return "serialxt";
    case 3:
        return kind == SRX_KIND_LOOP ? "Loopback plug" : (kind == SRX_KIND_BOARD ? "Simulated board" : "Cable");
    case 7:
        return "simulated";
    default:
        return "";
    }
}

/* 1 if the name is a port of the machine now, or a simulated port. */
SRX_API int srx_port_known(const char *name)
{
    char canonical[SRX_NAME_MAX], id[48];
    int kind = 0, end = 0, sort;
    clear_error();
    sort = canonical_name(name, canonical, sizeof canonical, &kind, &end, id, sizeof id);
    if (sort == 0) return 0;
    if (sort == 2) return 1;
    return look_up(canonical) != NULL;
}

/* One thing known about a port: 0 its name, 1 a description, 2 the
 * manufacturer, 3 the product, 4 the serial number, 5 the USB vendor id and
 * 6 product id (four hex digits), 7 the transport (usb, bluetooth, native,
 * virtual, simulated), 8 where it is plugged in. Empty if not known. */
SRX_API const char *srx_port_info(const char *name, int which)
{
    char canonical[SRX_NAME_MAX], id[48];
    const srx_listed_port *info;
    int kind = 0, end = 0, sort;
    clear_error();
    sort = canonical_name(name, canonical, sizeof canonical, &kind, &end, id, sizeof id);
    if (sort == 0) return no_text();
    if (sort == 2) return set_text(sim_info(kind, end, canonical, which));
    info = look_up(canonical);
    if (info == NULL) return no_text();
    switch (which) {
    case 0:
        return set_text(info->name);
    case 1:
        return set_text(info->description);
    case 2:
        return set_text(info->manufacturer);
    case 3:
        return set_text(info->product);
    case 4:
        return set_text(info->serial_number);
    case 5:
        return set_text(info->vendor_id);
    case 6:
        return set_text(info->product_id);
    case 7:
        return set_text(info->transport);
    case 8:
        return set_text(info->location);
    default:
        return no_text();
    }
}

/* ------------------------------------------------------------------------- */
/* opening and closing                                                        */
/* ------------------------------------------------------------------------- */

/* The open port of a handle, with the lock HELD (NULL, with the lock not
 * held, if there is none: the error says why). */
static srx_port *enter_as_it_is(int handle)
{
    srx_port *p;
    clear_error();
    srxi_lock();
    p = slot_of(handle);
    if (p == NULL) srxi_unlock();
    return p;
}

/* The same, with a simulated port brought up to the present first: every
 * call but srx_sim_step comes in this way. */
static srx_port *enter(int handle)
{
    srx_port *p = enter_as_it_is(handle);
    if (p != NULL && p->sim != NULL) sim_catch_up(p->sim);
    return p;
}

static int gone(const srx_port *p) { return fail("the port is gone (%s); close it", p->lost_why); }

/* Opens a port at a speed, with 8 data bits, no parity, 1 stop bit and no
 * flow control, DTR and RTS on. A handle, or 0. */
SRX_API int srx_open(const char *name, int baud)
{
    char canonical[SRX_NAME_MAX], id[48], why[400] = "";
    srx_native *native;
    srx_port *p;
    int kind = 0, end = 0, sort, i, handle;
    clear_error();
    sort = canonical_name(name, canonical, sizeof canonical, &kind, &end, id, sizeof id);
    if (sort == 0) return 0;
    if (baud < SRX_MIN_BAUD || baud > SRX_MAX_BAUD)
        return fail("the speed must be %d to %d baud", SRX_MIN_BAUD, SRX_MAX_BAUD);
    srxi_lock();
    for (i = 0; i < SRX_MAX_HANDLES; i++) {
        if (g_port[i].kind != SRX_KIND_FREE && strcmp(g_port[i].name, canonical) == 0) {
            handle = handle_of(i);
            srxi_unlock();
            return fail("%s is already open here (it is port %d); close that first", canonical, handle);
        }
    }
    p = new_slot();
    if (p == NULL) {
        srxi_unlock();
        return 0;
    }
    snprintf(p->name, sizeof p->name, "%s", canonical);
    p->set.baud = baud;
    p->set.data_bits = 8;
    p->set.parity = SRX_PARITY_NONE;
    p->set.stop_bits = 1;
    p->set.flow = SRX_FLOW_NONE;
    p->rx.limit = SRX_DEFAULT_BUFFER;
    p->tx.limit = SRX_DEFAULT_BUFFER;
    p->ending[0] = '\n';
    p->ending_len = 1;
    p->out_signals = SRX_SIGNAL_DTR | SRX_SIGNAL_RTS;
    p->events = (srx_event *)malloc(sizeof(srx_event) * SRX_MAX_EVENTS);
    if (p->events == NULL) {
        free_slot(p);
        srxi_unlock();
        return fail("out of memory");
    }
    if (sort == 2) {
        if (!sim_attach(p, kind, end, id)) {
            free_slot(p);
            srxi_unlock();
            return 0;
        }
        handle = handle_of(index_of(p));
        srxi_unlock();
        return handle;
    }
    /* The device is opened without the lock: it can take a while, and it
     * starts the port's thread, which will want the lock. The slot is held
     * as "opening" meanwhile, which no handle reaches. */
    {
        srx_settings settings = p->set;
        srxi_unlock();
        native = srxi_native_open(canonical, &settings, p, why, sizeof why);
        srxi_lock();
    }
    if (native == NULL) {
        free_slot(p);
        srxi_unlock();
        return fail("%s", why[0] ? why : "the port could not be opened");
    }
    p->native = native;
    p->kind = SRX_KIND_REAL;
    handle = handle_of(index_of(p));
    srxi_unlock();
    return handle;
}

/* Closes one slot. Lock NOT held: a real port's thread is joined here, and
 * goes on sending what was written for up to a second first. A simulated
 * port does the same without the wait (sim_goodbye). */
static void close_port(srx_port *p)
{
    srx_native *native;
    srxi_lock();
    native = p->native;
    p->native = NULL;
    p->kind = SRX_KIND_OPENING; /* no handle reaches it from here on */
    if (p->sim != NULL && !p->lost) sim_catch_up(p->sim);
    drop_endless_breaks(p);
    if (p->sim != NULL && !p->lost) sim_goodbye(p);
    srxi_unlock();
    if (native != NULL) srxi_native_close(native);
    srxi_lock();
    sim_detach(p);
    free_slot(p);
    srxi_unlock();
}

/* Closes a port. Closing one twice, or one never opened, does nothing. */
SRX_API void srx_close(int handle)
{
    srx_port *p;
    clear_error();
    srxi_lock();
    p = slot_of(handle);
    srxi_unlock();
    if (p == NULL) {
        clear_error();
        return;
    }
    close_port(p);
}

/* Closes every port this library has open. How many there were. */
SRX_API int srx_close_all(void)
{
    int i, count = 0;
    clear_error();
    for (i = 0; i < SRX_MAX_HANDLES; i++) {
        int open;
        srxi_lock();
        open = g_port[i].kind > SRX_KIND_OPENING;
        srxi_unlock();
        if (open) {
            close_port(&g_port[i]);
            count++;
        }
    }
    return count;
}

SRX_API int srx_is_valid(int handle)
{
    int valid;
    srxi_lock();
    valid = slot_of(handle) != NULL;
    srxi_unlock();
    clear_error();
    return valid;
}

SRX_API int srx_open_count(void)
{
    int i, count = 0;
    srxi_lock();
    for (i = 0; i < SRX_MAX_HANDLES; i++) {
        if (g_port[i].kind > SRX_KIND_OPENING) count++;
    }
    srxi_unlock();
    return count;
}

/* The open ports, one to a line: the handle, a comma, the name. */
SRX_API const char *srx_open_text(void)
{
    char *text;
    const char *kept;
    size_t at = 0, size = (size_t)SRX_MAX_HANDLES * (SRX_NAME_MAX + 16);
    int i;
    clear_error();
    text = (char *)malloc(size);
    if (text == NULL) {
        fail("out of memory");
        return no_text();
    }
    text[0] = 0;
    srxi_lock();
    for (i = 0; i < SRX_MAX_HANDLES; i++) {
        if (g_port[i].kind > SRX_KIND_OPENING)
            at += (size_t)snprintf(text + at, size - at, "%s%d,%s", at > 0 ? "\n" : "", handle_of(i), g_port[i].name);
    }
    srxi_unlock();
    kept = set_text(text);
    free(text);
    return kept;
}

/* The name a port was opened under. */
SRX_API const char *srx_name(int handle)
{
    char name[SRX_NAME_MAX];
    srx_port *p = enter(handle);
    if (p == NULL) return no_text();
    snprintf(name, sizeof name, "%s", p->name);
    srxi_unlock();
    return set_text(name);
}

/* ------------------------------------------------------------------------- */
/* settings                                                                   */
/* ------------------------------------------------------------------------- */

/* Applies new settings to an open port: the device's refusal leaves the old
 * ones in place. Lock held. */
static int apply_settings(srx_port *p, const srx_settings *settings)
{
    char why[400] = "";
    if (p->lost) return gone(p);
    if (p->native != NULL && !srxi_native_configure(p->native, settings, why, sizeof why))
        return fail("%s", why[0] ? why : "the port refused those settings");
    p->set = *settings;
    if (p->sim != NULL) sim_settle(p->sim);
    return 1;
}

SRX_API int srx_set_baud(int handle, int baud)
{
    srx_settings settings;
    srx_port *p = enter(handle);
    int ok;
    if (p == NULL) return 0;
    if (baud < SRX_MIN_BAUD || baud > SRX_MAX_BAUD) {
        srxi_unlock();
        return fail("the speed must be %d to %d baud", SRX_MIN_BAUD, SRX_MAX_BAUD);
    }
    settings = p->set;
    settings.baud = baud;
    ok = apply_settings(p, &settings);
    srxi_unlock();
    return ok;
}

/* Data bits (5 to 8), parity (SRX_PARITY_) and stop bits (1 or 2). */
SRX_API int srx_set_format(int handle, int data_bits, int parity, int stop_bits)
{
    srx_settings settings;
    srx_port *p = enter(handle);
    int ok;
    if (p == NULL) return 0;
    if (data_bits < 5 || data_bits > 8) {
        srxi_unlock();
        return fail("data bits must be 5, 6, 7 or 8");
    }
    if (parity < SRX_PARITY_NONE || parity > SRX_PARITY_SPACE) {
        srxi_unlock();
        return fail("parity must be none, even, odd, mark or space");
    }
    if (stop_bits != 1 && stop_bits != 2) {
        srxi_unlock();
        return fail("stop bits must be 1 or 2");
    }
    settings = p->set;
    settings.data_bits = data_bits;
    settings.parity = parity;
    settings.stop_bits = stop_bits;
    ok = apply_settings(p, &settings);
    srxi_unlock();
    return ok;
}

/* Flow control (SRX_FLOW_). Hardware flow control takes RTS over, and
 * turning it off gives RTS back, on. */
SRX_API int srx_set_flow(int handle, int flow)
{
    char why[400] = "";
    srx_settings settings;
    srx_port *p = enter(handle);
    int ok, was;
    if (p == NULL) return 0;
    if (flow < SRX_FLOW_NONE || flow > SRX_FLOW_SOFTWARE) {
        srxi_unlock();
        return fail("flow control must be none, hardware or software");
    }
    settings = p->set;
    settings.flow = flow;
    was = p->set.flow;
    ok = apply_settings(p, &settings);
    if (ok && was != flow && (was == SRX_FLOW_HARDWARE || flow == SRX_FLOW_HARDWARE)) {
        /* RTS changes hands: the driver's while hardware flow control is
         * on, this end's again (and on) when it goes. Leaving it, the
         * driver may have had RTS off, holding the other end back. */
        p->out_signals |= SRX_SIGNAL_RTS;
        if (p->native != NULL && flow != SRX_FLOW_HARDWARE)
            srxi_native_set_signal(p->native, SRX_SIGNAL_RTS, 1, why, sizeof why);
    }
    if (ok && p->sim != NULL) sim_settle(p->sim);
    srxi_unlock();
    return ok;
}

/* One setting: 0 the speed, 1 data bits, 2 parity, 3 stop bits, 4 flow
 * control, 5 whether the port is simulated, 6 how many bytes it keeps of
 * what arrives, 7 and of what is written. -1 for a handle that is not open. */
SRX_API int srx_setting(int handle, int which)
{
    srx_port *p = enter(handle);
    int value;
    if (p == NULL) return -1;
    switch (which) {
    case 0:
        value = p->set.baud;
        break;
    case 1:
        value = p->set.data_bits;
        break;
    case 2:
        value = p->set.parity;
        break;
    case 3:
        value = p->set.stop_bits;
        break;
    case 4:
        value = p->set.flow;
        break;
    case 5:
        value = p->sim != NULL;
        break;
    case 6:
        value = (int)p->rx.limit;
        break;
    case 7:
        value = (int)p->tx.limit;
        break;
    default:
        value = -1;
        fail("no such setting");
        break;
    }
    srxi_unlock();
    return value;
}

/* How many bytes the port keeps of what has arrived and not been read, and
 * of what has been written and not been sent. */
SRX_API int srx_set_buffers(int handle, int receive_bytes, int send_bytes)
{
    srx_port *p = enter(handle);
    if (p == NULL) return 0;
    if (receive_bytes < SRX_MIN_BUFFER || receive_bytes > SRX_MAX_BUFFER || send_bytes < SRX_MIN_BUFFER ||
        send_bytes > SRX_MAX_BUFFER) {
        srxi_unlock();
        return fail("a buffer holds %d to %d bytes", SRX_MIN_BUFFER, SRX_MAX_BUFFER);
    }
    if ((size_t)receive_bytes < p->rx.len) {
        size_t waiting = p->rx.len;
        srxi_unlock();
        return fail("%lu bytes are waiting to be read, more than that would hold; read them first",
                    (unsigned long)waiting);
    }
    if ((size_t)send_bytes < p->tx.len) {
        size_t waiting = p->tx.len;
        srxi_unlock();
        return fail("%lu bytes are waiting to be sent, more than that would hold", (unsigned long)waiting);
    }
    p->rx.limit = (size_t)receive_bytes;
    p->tx.limit = (size_t)send_bytes;
    if (srxi_rx_space(p) > 0) p->full_reported = 0;
    if (p->native != NULL) srxi_native_wake(p->native);
    if (p->sim != NULL) sim_settle(p->sim);
    srxi_unlock();
    return 1;
}

/* ------------------------------------------------------------------------- */
/* reading                                                                    */
/* ------------------------------------------------------------------------- */

/* The stack took bytes out of what had arrived: there is room again. Lock
 * held. */
static void made_room(srx_port *p)
{
    if (srxi_rx_space(p) > 0) p->full_reported = 0;
    if (p->native != NULL) srxi_native_wake(p->native);
    if (p->sim != NULL) sim_settle(p->sim);
}

/* Bytes that have arrived and wait to be read. */
SRX_API int srx_available(int handle)
{
    srx_port *p = enter(handle);
    int count;
    if (p == NULL) return 0;
    count = (int)p->rx.len;
    srxi_unlock();
    return count;
}

/* Takes up to `max` of the bytes that have arrived (all of them if max is
 * 0 or less) into the bytes buffer. How many. */
SRX_API int srx_read(int handle, int max)
{
    srx_port *p = enter(handle);
    size_t count;
    if (p == NULL) {
        g_bytes_length = 0;
        return 0;
    }
    count = p->rx.len;
    if (max > 0 && (size_t)max < count) count = (size_t)max;
    if (!want_bytes(count)) {
        srxi_unlock();
        return 0;
    }
    if (count > 0) {
        memcpy(g_bytes, p->rx.data + p->rx.start, count);
        buf_consume(&p->rx, count);
        rescan_lines(p);
        made_room(p);
    }
    g_bytes_length = (int)count;
    srxi_unlock();
    return (int)count;
}

/* Takes everything that has arrived, as text, into the text buffer. The
 * first bytes of a character whose last bytes have not come yet are left
 * for a later call, until they have waited SRX_SPLIT_WAIT_US with nothing
 * after them: then they are taken as they are. How many bytes were taken. */
SRX_API int srx_read_text(int handle)
{
    srx_port *p = enter(handle);
    const unsigned char *d;
    size_t count, hold = 0, j;
    if (p == NULL) {
        no_text();
        return 0;
    }
    count = p->rx.len;
    d = p->rx.data != NULL ? p->rx.data + p->rx.start : (const unsigned char *)g_none;
    if (count > 0 && !p->lost && port_us(p) - p->rx_at < SRX_SPLIT_WAIT_US) {
        for (j = count; j > 0 && count - j < 3; j--) {
            unsigned char c = d[j - 1];
            if (c < 0x80) break;
            if (c >= 0xC0) {
                if (utf8_length(d + j - 1, count - (j - 1)) == -1) hold = count - (j - 1);
                break;
            }
        }
    }
    count -= hold;
    if (!text_from_bytes(d, count)) {
        srxi_unlock();
        return 0;
    }
    if (count > 0) {
        buf_consume(&p->rx, count);
        rescan_lines(p);
        made_room(p);
    }
    srxi_unlock();
    return (int)count;
}

/* What ends a line: 1 to 16 bytes. It starts as a line feed. When it is a
 * line feed alone, a carriage return just before it is dropped from the
 * line too, so lines that end CR LF and lines that end LF both read clean. */
SRX_API int srx_set_line_ending(int handle, const unsigned char *bytes, int count)
{
    srx_port *p = enter(handle);
    if (p == NULL) return 0;
    if (bytes == NULL || count < 1 || count > SRX_MAX_ENDING) {
        srxi_unlock();
        return fail("what ends a line must be 1 to %d bytes", SRX_MAX_ENDING);
    }
    memcpy(p->ending, bytes, (size_t)count);
    p->ending_len = (size_t)count;
    rescan_lines(p);
    srxi_unlock();
    return 1;
}

/* Whole lines that have arrived and wait to be read. */
SRX_API int srx_line_count(int handle)
{
    srx_port *p = enter(handle);
    size_t lines;
    if (p == NULL) return 0;
    scan_lines(p);
    lines = p->lines;
    srxi_unlock();
    return lines > 0x7fffffff ? 0x7fffffff : (int)lines;
}

/* Takes the first whole line that has arrived, without what ends it: as
 * text into the text buffer, or (as_bytes) byte for byte into the bytes
 * buffer. 1 if there was one, 0 if no whole line has arrived yet. */
SRX_API int srx_read_line(int handle, int as_bytes)
{
    srx_port *p = enter(handle);
    const unsigned char *d, *hit;
    size_t length, taken;
    int ok;
    if (as_bytes) g_bytes_length = 0;
    else no_text();
    if (p == NULL) return 0;
    scan_lines(p);
    if (p->lines == 0) {
        srxi_unlock();
        return 0;
    }
    d = p->rx.data + p->rx.start;
    hit = find_bytes(d, p->rx.len, p->ending, p->ending_len);
    if (hit == NULL) {
        /* cannot happen while the count is right; start the count again */
        rescan_lines(p);
        srxi_unlock();
        return 0;
    }
    length = (size_t)(hit - d);
    taken = length + p->ending_len;
    if (p->ending_len == 1 && p->ending[0] == '\n' && length > 0 && d[length - 1] == '\r') length--;
    if (as_bytes) {
        ok = want_bytes(length);
        if (ok) {
            if (length > 0) memcpy(g_bytes, d, length);
            g_bytes_length = (int)length;
        }
    } else {
        ok = text_from_bytes(d, length);
    }
    if (!ok) {
        srxi_unlock();
        return 0;
    }
    buf_consume(&p->rx, taken);
    p->lines--;
    p->scan = p->scan >= taken ? p->scan - taken : 0;
    made_room(p);
    srxi_unlock();
    return 1;
}

/* Throws away what has arrived and not been read (1), what has been written
 * and not been sent (2), or both (3). */
SRX_API int srx_discard(int handle, int which)
{
    srx_port *p = enter(handle);
    size_t had = 0, has;
    if (p == NULL) return 0;
    if (which < 1 || which > 3) {
        srxi_unlock();
        return fail("discard input, output or both");
    }
    if (which & 2) {
        if (p->native != NULL && !p->lost) had = srxi_native_out_waiting(p->native);
        buf_consume(&p->tx, p->tx.len);
        p->tx_gen++;
        p->tx_busy_until = 0;
        p->wire_until = 0;
        p->unseen = 0;
        p->sent_owed = 0;
        drop_waiting_breaks(p);
    }
    if (which & 1) {
        buf_consume(&p->rx, p->rx.len);
        rescan_lines(p);
    }
    if (p->native != NULL && !p->lost) srxi_native_discard(p->native, which & 1, which & 2);
    if (had > 0) {
        /* what the system had was counted as sent when it took it. What it has
         * now thrown away of it was not sent after all; what it still has it
         * cannot take back, and sends. */
        has = srxi_native_out_waiting(p->native);
        if (has < had) p->n_written -= (double)(had - has);
        if (p->n_written < 0) p->n_written = 0;
    }
    if (which & 1) made_room(p);
    else if (p->sim != NULL) sim_settle(p->sim);
    srxi_unlock();
    return 1;
}

/* ------------------------------------------------------------------------- */
/* writing                                                                    */
/* ------------------------------------------------------------------------- */

/* Queues bytes to be sent: all of them, or (0) none. It does not wait for
 * them to go. */
SRX_API int srx_write(int handle, const unsigned char *bytes, int count)
{
    srx_port *p = enter(handle);
    if (p == NULL) return 0;
    if (count < 0 || (count > 0 && bytes == NULL)) {
        srxi_unlock();
        return fail("nothing to write");
    }
    if (p->lost) {
        gone(p);
        srxi_unlock();
        return 0;
    }
    if (count == 0) {
        srxi_unlock();
        return 1;
    }
    if ((size_t)count > p->tx.limit) {
        size_t limit = p->tx.limit;
        srxi_unlock();
        return fail("that is more than the port's write queue holds (%lu bytes); send it in pieces",
                    (unsigned long)limit);
    }
    if (p->tx.len + (size_t)count > p->tx.limit) {
        size_t waiting = p->tx.len;
        srxi_unlock();
        return fail("the write queue is full: %lu bytes are still waiting to be sent", (unsigned long)waiting);
    }
    if (!buf_append(&p->tx, bytes, (size_t)count)) {
        srxi_unlock();
        return fail("out of memory");
    }
    p->sent_owed = 1;
    if (p->native != NULL) srxi_native_wake(p->native);
    if (p->sim != NULL) sim_settle(p->sim);
    srxi_unlock();
    return 1;
}

/* Bytes written and not yet sent: the port's queue, and what the system
 * says it still holds. */
SRX_API int srx_write_pending(int handle)
{
    srx_port *p = enter(handle);
    size_t count;
    if (p == NULL) return 0;
    count = p->tx.len;
    if (p->native != NULL && !p->lost) count += srxi_native_out_waiting(p->native);
    srxi_unlock();
    return count > 0x7fffffff ? 0x7fffffff : (int)count;
}

/* ------------------------------------------------------------------------- */
/* the signal lines                                                           */
/* ------------------------------------------------------------------------- */

/* A break is asked for: `milliseconds` long, or (0) until the stack ends it. */
static int ask_break(srx_port *p, int milliseconds)
{
    char why[400] = "";
    /* a device that sends none says so now, and not when its turn comes */
    if (p->native != NULL && p->break_count == 0 && p->break_stage == SRX_BREAK_NONE &&
        !srxi_native_has_breaks(p->native, why, sizeof why))
        return fail("%s", why[0] ? why : "the port refused that");
    if (!add_break(p, milliseconds)) return 0;
    if (p->native != NULL) srxi_native_wake(p->native);
    if (p->sim != NULL) sim_settle(p->sim);
    return 1;
}

/* No break is to be on, and none to come. */
static void end_breaks(srx_port *p)
{
    drop_waiting_breaks(p);
    if (break_is_on(p)) break_over(p);
    if (p->native != NULL) srxi_native_wake(p->native);
    if (p->sim != NULL) sim_settle(p->sim);
}

/* DTR (1), RTS (2) or a break (3), on or off. */
SRX_API int srx_set_signal(int handle, int which, int on)
{
    char why[400] = "";
    srx_port *p = enter(handle);
    int bit, was, ok = 1;
    if (p == NULL) return 0;
    if (which < 1 || which > 3) {
        srxi_unlock();
        return fail("no such signal");
    }
    if (p->lost) {
        gone(p);
        srxi_unlock();
        return 0;
    }
    if (which == 3) {
        if (on) ok = ask_break(p, 0);
        else end_breaks(p);
        srxi_unlock();
        return ok;
    }
    if (which == 2 && p->set.flow == SRX_FLOW_HARDWARE) {
        srxi_unlock();
        return fail("RTS is run by hardware flow control while that is on");
    }
    bit = which == 1 ? SRX_SIGNAL_DTR : SRX_SIGNAL_RTS;
    on = on != 0;
    was = (p->out_signals & bit) != 0;
    if (p->native != NULL && !srxi_native_set_signal(p->native, bit, on, why, sizeof why)) {
        srxi_unlock();
        return fail("%s", why[0] ? why : "the port refused that");
    }
    if (on) p->out_signals |= bit;
    else p->out_signals &= ~bit;
    if (p->sim != NULL) {
        /* DTR coming on is what restarts a board, as it does an Arduino */
        if (which == 1 && on && !was && p->sim->kind == SRX_KIND_BOARD) board_reset(p->sim);
        sim_settle(p->sim);
    }
    srxi_unlock();
    return 1;
}

/* Sends a break for a time (1 to 10000 milliseconds) without waiting for
 * it to begin or to end. */
SRX_API int srx_send_break(int handle, int milliseconds)
{
    srx_port *p = enter(handle);
    int ok;
    if (p == NULL) return 0;
    if (milliseconds < 1 || milliseconds > SRX_MAX_BREAK_MS) {
        srxi_unlock();
        return fail("a break lasts 1 to %d milliseconds", SRX_MAX_BREAK_MS);
    }
    if (p->lost) {
        gone(p);
        srxi_unlock();
        return 0;
    }
    ok = ask_break(p, milliseconds);
    srxi_unlock();
    return ok;
}

/* The lines now, as SRX_SIGNAL_ bits: CTS 1, DSR 2, DCD 4 and RING 8 come
 * in; DTR 16, RTS 32 and BREAK 64 are what this end has set, a break from the
 * moment it was asked for until it has ended. -1 for a handle that is not
 * open. */
SRX_API int srx_signals(int handle)
{
    srx_port *p = enter(handle);
    int mask;
    if (p == NULL) return -1;
    if (p->native != NULL && !p->lost) {
        int in_signals = srxi_native_signals(p->native);
        if (in_signals >= 0) srxi_report_signals(p, in_signals);
    }
    mask = p->in_signals | p->out_signals | (p->break_count > 0 ? SRX_SIGNAL_BREAK : 0);
    if (p->sim != NULL && p->set.flow == SRX_FLOW_HARDWARE) {
        mask &= ~SRX_SIGNAL_RTS;
        if (sim_rts(p)) mask |= SRX_SIGNAL_RTS;
    }
    srxi_unlock();
    return mask;
}

/* ------------------------------------------------------------------------- */
/* events and status                                                          */
/* ------------------------------------------------------------------------- */

SRX_API int srx_event_count(int handle)
{
    srx_port *p = enter(handle);
    int count;
    if (p == NULL) return 0;
    count = p->event_count;
    srxi_unlock();
    return count;
}

/* Takes the oldest event off the queue and makes it the one the three
 * getters below describe. 1 if there was one. */
SRX_API int srx_event_next(int handle)
{
    srx_port *p = enter(handle);
    if (p == NULL) return 0;
    if (p->event_count == 0) {
        p->has_current = 0;
        srxi_unlock();
        return 0;
    }
    p->current = p->events[p->event_head];
    p->event_head = (p->event_head + 1) % SRX_MAX_EVENTS;
    p->event_count--;
    p->has_current = 1;
    srxi_unlock();
    return 1;
}

SRX_API int srx_event_kind(int handle)
{
    srx_port *p = enter(handle);
    int kind;
    if (p == NULL) return 0;
    kind = p->has_current ? p->current.kind : 0;
    srxi_unlock();
    return kind;
}

SRX_API int srx_event_value(int handle)
{
    srx_port *p = enter(handle);
    int value;
    if (p == NULL) return 0;
    value = p->has_current ? p->current.value : 0;
    srxi_unlock();
    return value;
}

SRX_API double srx_event_time(int handle)
{
    srx_port *p = enter(handle);
    double seconds;
    if (p == NULL) return 0.0;
    seconds = p->has_current ? p->current.seconds : 0.0;
    srxi_unlock();
    return seconds;
}

/* Events lost because more than SRX_MAX_EVENTS waited unread. */
SRX_API double srx_events_dropped(int handle)
{
    srx_port *p = enter(handle);
    double dropped;
    if (p == NULL) return 0.0;
    dropped = p->dropped;
    srxi_unlock();
    return dropped;
}

/* One count: 0 whether the device is still there (1 or 0), 1 bytes arrived
 * since the port was opened, 2 bytes sent, 3 framing errors, 4 parity
 * errors, 5 bytes lost to an overrun, 6 breaks received, 7 whether the port
 * has stopped taking bytes in because its buffer is full (1 or 0). -1 for a
 * handle that is not open. */
SRX_API double srx_status(int handle, int which)
{
    srx_port *p = enter(handle);
    double value;
    if (p == NULL) return -1.0;
    switch (which) {
    case 0:
        value = p->lost ? 0.0 : 1.0;
        break;
    case 1:
        value = p->n_read;
        break;
    case 2:
        value = p->n_written;
        break;
    case 3:
        value = p->n_framing;
        break;
    case 4:
        value = p->n_parity;
        break;
    case 5:
        value = p->n_overrun;
        break;
    case 6:
        value = p->n_break;
        break;
    case 7:
        value = rx_full(p) ? 1.0 : 0.0;
        break;
    default:
        value = -1.0;
        fail("no such count");
        break;
    }
    srxi_unlock();
    return value;
}

/* Why the device is gone, in the system's words; empty while it is there. */
SRX_API const char *srx_lost_reason(int handle)
{
    char why[sizeof g_port[0].lost_why];
    srx_port *p = enter(handle);
    if (p == NULL) return no_text();
    snprintf(why, sizeof why, "%s", p->lost ? p->lost_why : "");
    srxi_unlock();
    return set_text(why);
}

/* ------------------------------------------------------------------------- */
/* the simulated ports' outside world                                         */
/* ------------------------------------------------------------------------- */

/* Moves a simulated port's clock on by `milliseconds`. The first call
 * stops that clock following the real one: from then on it moves only
 * here, which makes a test exact. (It does not first run the clock up to
 * the present: a port stepped straight after it is opened starts at 0.) A
 * cable's two ends share one clock. */
SRX_API int srx_sim_step(int handle, double milliseconds)
{
    srx_port *p = enter_as_it_is(handle);
    srx_sim *s;
    if (p == NULL) return 0;
    s = p->sim;
    if (s == NULL) {
        srxi_unlock();
        return fail("that is a real port: only a simulated one can be stepped");
    }
    if (!(milliseconds >= 0.0) || milliseconds > SRX_MAX_STEP_MS) {
        srxi_unlock();
        return fail("a step is 0 to %.0f milliseconds", SRX_MAX_STEP_MS);
    }
    s->stepped = 1;
    sim_kick(s);
    sim_advance(s, s->clock_us + milliseconds * 1000.0);
    sim_kick(s);
    srxi_unlock();
    return 1;
}

/* Makes something happen to a simulated port, as the outside world would:
 * 1 a framing error, 2 a parity error, 3 a lost byte (an overrun), 4 a
 * break received, 5 the RING line (value 1 on, 0 off), 6 the device pulled
 * out. */
SRX_API int srx_sim_inject(int handle, int what, int value)
{
    srx_port *p = enter(handle);
    srx_sim *s;
    if (p == NULL) return 0;
    s = p->sim;
    if (s == NULL) {
        srxi_unlock();
        return fail("that is a real port: only a simulated one takes this");
    }
    if (what < 1 || what > 6) {
        srxi_unlock();
        return fail("no such thing to simulate");
    }
    if (p->lost) {
        gone(p);
        srxi_unlock();
        return 0;
    }
    switch (what) {
    case 1:
        srxi_report_errors(p, 1, 0, 0, 0);
        break;
    case 2:
        srxi_report_errors(p, 0, 1, 0, 0);
        break;
    case 3:
        srxi_report_errors(p, 0, 0, 1, 0);
        break;
    case 4:
        srxi_report_errors(p, 0, 0, 0, 1);
        break;
    case 5:
        p->sim_ring = value != 0;
        break;
    default:
        p->tx_busy_until = 0;
        srxi_report_lost(p, "the simulated device was unplugged");
        break;
    }
    sim_settle(s);
    srxi_unlock();
    return 1;
}
