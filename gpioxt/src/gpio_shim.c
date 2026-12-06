/*
 * gpio_shim.c
 * ----------------------------------------------------------------------------
 * The C shim of gpioxt: the pins of a Raspberry Pi (or any Linux board with
 * a GPIO character device), its I2C buses and its SPI buses, behind a flat C
 * ABI that the xTalk Builder (LCB) foreign function interface can call. A
 * stack lights an LED, reads a button, dims a lamp, turns a servo and talks
 * to a sensor chip.
 *
 * The hardware work is joan2937/lg (src/third_party/lg, public domain): the
 * kernel's GPIO line requests, software-timed PWM and servo pulses, and the
 * I2C and SPI device files. What this file adds is the suite's conventions,
 * and a SIMULATOR:
 *
 *   - A HANDLE is a positive int, generation-tagged, 0 = invalid: a chip of
 *     GPIO lines, an I2C device or an SPI device. A stale or never-opened
 *     handle is a harmless no-op: getters return 0, -1 or empty, actions
 *     return 0.
 *   - NO SCRIPT FROM ANOTHER THREAD (suite rule 1). lg reports a pin's level
 *     changes on a thread of its own. The callback here only appends to a
 *     queue under a lock; the stack reads the queue (gpx_event_next) from
 *     its own timer.
 *   - TEXT IS UTF-8. Text out is a pointer to a buffer this file owns (read
 *     as a Pointer by the binding, never as ZStringNative: the engine FREES
 *     a returned C string), valid until the next call on this library. One
 *     getter per statement.
 *   - NOTHING THROWS: this is C. A refusal returns 0 (or -1 where 0 is an
 *     answer) and gpx_last_error() says why.
 *
 * THE SIMULATOR. gpx_chip_open_sim, gpx_i2c_open_sim and gpx_spi_open_sim
 * open a chip, an I2C device and an SPI device that exist only in memory,
 * on every platform. Every call a stack makes on them runs the same
 * argument checks and the same event queue as on hardware; the test (or the
 * person at a desk with no Pi) plays the part of the outside world:
 * gpx_sim_drive sets the voltage on a pin, gpx_sim_advance moves the
 * simulator's clock (debounce and watchdog run on it, so tests are exact),
 * gpx_sim_value reads what the stack is putting out. It is how this library
 * is tested on machines with no pins, and how a stack is written on a
 * laptop before it meets the board.
 *
 * HARDWARE is Linux only (GPX_HAVE_LG, set by CMakeLists.txt): on Windows,
 * macOS and Android the three hardware opens are refused with a sentence
 * and the simulator is the whole library.
 *
 * Build: compiled into ONE shared library named "gpioxt" (gpioxt.so /
 * gpioxt.dll / gpioxt.dylib). See CMakeLists.txt.
 * ----------------------------------------------------------------------------
 */

#if defined(_WIN32)
    #define GPX_API __declspec(dllexport)
#else
    #define GPX_API __attribute__((visibility("default")))
#endif

#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#if defined(GPX_HAVE_LG)
    #include <pthread.h>
    #include <time.h>
    #include "lgpio.h"
    /* lg's own internal headers, for free_watched_line below only */
    #include "lgGpio.h"
    #include "lgHdl.h"
    /* The one lock: the event queues (written on lg's alert thread) and the
     * handle table those callbacks look their chip up in. */
    static pthread_mutex_t g_lock = PTHREAD_MUTEX_INITIALIZER;
    #define GPX_LOCK() pthread_mutex_lock(&g_lock)
    #define GPX_UNLOCK() pthread_mutex_unlock(&g_lock)
#else
    /* No hardware, no second thread, nothing to lock. */
    #define GPX_LOCK() ((void)0)
    #define GPX_UNLOCK() ((void)0)
#endif

/* Bump when the exported ABI changes; src/gpioxt.lcb's checkABI() names the
 * same number and refuses a library that answers another. */
#define GPX_ABI_VERSION 1

/* The version of joan2937/lg vendored in src/third_party/lg. */
#define GPX_LG_VERSION "0.2.2"

/* Handles open at one time (chips, I2C devices and SPI devices together). */
#define GPX_MAX_HANDLES 64

/* Lines of one chip. lg's own limit is the kernel's; 256 covers every board
 * (a Pi's main chip has 54 to 58). */
#define GPX_MAX_LINES 256

/* Level changes a chip keeps for the stack to read. Past this the oldest
 * are dropped and counted. */
#define GPX_MAX_EVENTS 10000

/* Bytes in one I2C or SPI transfer. */
#define GPX_MAX_BYTES 65536

/* Bytes in one I2C block transfer to a register (the SMBus limit). */
#define GPX_MAX_BLOCK 32

#define GPX_KIND_CHIP 1
#define GPX_KIND_I2C 2
#define GPX_KIND_SPI 3

#define GPX_MODE_FREE 0
#define GPX_MODE_INPUT 1
#define GPX_MODE_OUTPUT 2
#define GPX_MODE_ALERT 3

#define GPX_TX_NONE 0
#define GPX_TX_PWM 1
#define GPX_TX_SERVO 2
#define GPX_TX_PULSE 3

typedef struct {
    int gpio;
    int level;       /* 0 low, 1 high, 2 watchdog: nothing changed for the time set */
    double seconds;  /* hardware: seconds since 1970; simulator: its own clock */
} gpx_event;

typedef struct {
    unsigned char mode;
    unsigned char pull;     /* 0 none, 1 up, 2 down */
    unsigned char edge;     /* 1 rising, 2 falling, 3 both */
    unsigned char out;      /* the level an output drives */
    signed char driven;     /* simulator: what the outside world puts on the pin; -1 = nothing */
    unsigned char seen;     /* simulator: the level last reported or read as settled */
    unsigned char pending;  /* simulator: a change waiting out its debounce */
    unsigned char tx;       /* GPX_TX_ */
    int debounce_us;
    int watchdog_us;
    double pending_since;   /* simulator clock, microseconds */
    double last_report;     /* simulator clock, microseconds */
    double pwm_frequency;
    double pwm_duty;
    int servo_width;
    int pulse_on;
    int pulse_off;
    int pulse_cycles;
    double tx_elapsed;      /* simulator: how long a counted pulse train has run, microseconds */
} gpx_line;

typedef struct {
    int kind;   /* 0 = free slot */
    int gen;
    int sim;
    int lg;     /* lg's own handle, hardware only */
    /* a chip */
    int lines;
    gpx_line *line;
    gpx_event *events;
    int event_head;
    int event_count;
    double dropped;
    gpx_event current;
    int has_current;
    double clock_us;  /* simulator */
    /* a simulated I2C device: 256 registers and the register pointer a raw
     * read or write moves along */
    unsigned char *registers;
    int pointer;
    int address;
} gpx_slot;

static gpx_slot g_slot[GPX_MAX_HANDLES];
static int g_generation = 0;

static char g_error[256] = "";
static char g_text[256] = "";
static unsigned char *g_bytes = NULL;
static int g_bytes_length = 0;

/* ------------------------------------------------------------------------- */
/* errors, handles                                                            */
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

static int handle_of(int index) { return ((g_slot[index].gen & 0x3fffff) << 8) | (index + 1); }

/* The slot of a handle of one kind (0 = any kind), or NULL. Says why not. */
static gpx_slot *slot_of(int handle, int kind)
{
    int index = (handle & 0xff) - 1;
    gpx_slot *s;
    if (handle <= 0 || index < 0 || index >= GPX_MAX_HANDLES) {
        fail("not a gpioxt handle");
        return NULL;
    }
    s = &g_slot[index];
    if (s->kind == 0 || handle_of(index) != handle) {
        fail("that handle has been closed");
        return NULL;
    }
    if (kind != 0 && s->kind != kind) {
        fail(kind == GPX_KIND_CHIP ? "that handle is not a GPIO chip"
             : kind == GPX_KIND_I2C ? "that handle is not an I2C device" : "that handle is not an SPI device");
        return NULL;
    }
    return s;
}

/* A free slot, stamped with a new generation, or NULL. Caller holds no lock. */
static gpx_slot *new_slot(int kind)
{
    int i;
    for (i = 0; i < GPX_MAX_HANDLES; i++) {
        if (g_slot[i].kind == 0) {
            gpx_slot *s = &g_slot[i];
            memset(s, 0, sizeof *s);
            g_generation++;
            if ((g_generation & 0x3fffff) == 0) g_generation = 1;
            s->gen = g_generation;
            s->kind = kind;
            s->lg = -1;
            return s;
        }
    }
    fail("too many handles are open (%d at most)", GPX_MAX_HANDLES);
    return NULL;
}

static void free_slot(gpx_slot *s)
{
    free(s->line);
    free(s->events);
    free(s->registers);
    s->line = NULL;
    s->events = NULL;
    s->registers = NULL;
    s->kind = 0;
}

static gpx_line *line_of(gpx_slot *s, int gpio)
{
    if (gpio < 0 || gpio >= s->lines) {
        fail("GPIO %d is not a line of this chip (it has 0 to %d)", gpio, s->lines - 1);
        return NULL;
    }
    return &s->line[gpio];
}

static int set_text(const char *text)
{
    snprintf(g_text, sizeof g_text, "%s", text ? text : "");
    return 1;
}

/* Room for a transfer's bytes, or 0. */
static int want_bytes(int count)
{
    unsigned char *grown = (unsigned char *)realloc(g_bytes, count > 0 ? (size_t)count : 1);
    if (grown == NULL) return fail("out of memory");
    g_bytes = grown;
    g_bytes_length = 0;
    return 1;
}

#if defined(GPX_HAVE_LG)
static int lg_fail(const char *what, int status)
{
    return fail("%s: %s", what, lguErrorText(status));
}
#endif

#if !defined(GPX_HAVE_LG)
static int no_hardware(void)
{
    return fail("GPIO, I2C and SPI hardware is reached only on Linux; use the simulator on this platform");
}
#endif

/* ------------------------------------------------------------------------- */
/* the event queue                                                            */
/* ------------------------------------------------------------------------- */

/* Caller holds the lock (hardware) or is the only thread (simulator). */
static void push_event(gpx_slot *s, int gpio, int level, double seconds)
{
    gpx_event *e;
    if (s->events == NULL) return;
    if (s->event_count == GPX_MAX_EVENTS) {
        s->event_head = (s->event_head + 1) % GPX_MAX_EVENTS;
        s->event_count--;
        s->dropped += 1;
    }
    e = &s->events[(s->event_head + s->event_count) % GPX_MAX_EVENTS];
    e->gpio = gpio;
    e->level = level;
    e->seconds = seconds;
    s->event_count++;
}

#if defined(GPX_HAVE_LG)
/* lg's alert thread. userdata is the chip's gpioxt handle, looked up again
 * under the lock: a chip closed a moment ago is simply not found. */
/* The kernel stamps an edge on its monotonic clock (time since boot), and
 * lg's own debounce and watchdog count on that clock too, so the lines are
 * left on it and the stamp is moved to seconds since 1970 here, by ONE
 * offset read once: the time between two events stays exact. (The first
 * run on real lines, the kernel's gpio-sim on 2026-12-06, read times of a
 * few hundred seconds.) Called with the lock held. */
static double wall_offset(void)
{
    static int known = 0;
    static double offset = 0.0;
    if (!known) {
        struct timespec wall, mono;
        if (clock_gettime(CLOCK_REALTIME, &wall) == 0 && clock_gettime(CLOCK_MONOTONIC, &mono) == 0)
            offset = ((double)wall.tv_sec - (double)mono.tv_sec) + ((double)wall.tv_nsec - (double)mono.tv_nsec) / 1e9;
        known = 1;
    }
    return offset;
}

static void alerts_callback(int count, lgGpioAlert_p alerts, void *userdata)
{
    int handle = (int)(intptr_t)userdata;
    int index = (handle & 0xff) - 1;
    int i;
    GPX_LOCK();
    if (index >= 0 && index < GPX_MAX_HANDLES && g_slot[index].kind == GPX_KIND_CHIP &&
        handle_of(index) == handle) {
        for (i = 0; i < count; i++) {
            if (alerts[i].report.flags != 0) continue;
            push_event(&g_slot[index], alerts[i].report.gpio, alerts[i].report.level,
                       (double)alerts[i].report.timestamp / 1e9 + wall_offset());
        }
    }
    GPX_UNLOCK();
}
#endif

/* ------------------------------------------------------------------------- */
/* the simulator's pins                                                       */
/* ------------------------------------------------------------------------- */

/* The level on a simulated pin, as an input would read it. */
static int sim_level(const gpx_line *l)
{
    if (l->mode == GPX_MODE_OUTPUT) return l->out;
    if (l->driven >= 0) return l->driven;
    return l->pull == 1 ? 1 : 0;
}

static void sim_report(gpx_slot *s, int gpio, gpx_line *l, int level)
{
    l->seen = (unsigned char)level;
    l->pending = 0;
    if (l->mode != GPX_MODE_ALERT) return;
    if ((level == 1 && (l->edge & 1)) || (level == 0 && (l->edge & 2))) {
        push_event(s, gpio, level, s->clock_us / 1e6);
        l->last_report = s->clock_us;
    }
}

/* A simulated pin's level may have changed: report it now, or start its
 * debounce. */
static void sim_changed(gpx_slot *s, int gpio)
{
    gpx_line *l = &s->line[gpio];
    int level = sim_level(l);
    if (level == l->seen) {
        l->pending = 0; /* it bounced back before it settled */
        return;
    }
    if (l->debounce_us <= 0 || l->mode != GPX_MODE_ALERT) {
        sim_report(s, gpio, l, level);
    } else if (!l->pending) {
        l->pending = 1;
        l->pending_since = s->clock_us;
    }
}

static void sim_claim(gpx_slot *s, int gpio, int mode, int pull, int edge, int level)
{
    gpx_line *l = &s->line[gpio];
    l->mode = (unsigned char)mode;
    l->pull = (unsigned char)pull;
    l->edge = (unsigned char)edge;
    l->out = (unsigned char)(level ? 1 : 0);
    l->tx = GPX_TX_NONE;
    l->pending = 0;
    l->seen = (unsigned char)sim_level(l);
    l->last_report = s->clock_us;
}

/* ------------------------------------------------------------------------- */
/* the library                                                                */
/* ------------------------------------------------------------------------- */

GPX_API int gpx_abi_version(void) { return GPX_ABI_VERSION; }

GPX_API const char *gpx_library_version(void)
{
#if defined(GPX_HAVE_LG)
    snprintf(g_text, sizeof g_text, "gpioxt ABI %d; lg %s", GPX_ABI_VERSION, GPX_LG_VERSION);
#else
    snprintf(g_text, sizeof g_text, "gpioxt ABI %d; simulator only", GPX_ABI_VERSION);
#endif
    return g_text;
}

GPX_API const char *gpx_last_error(void) { return g_error; }

GPX_API int gpx_text_length(const char *text) { return text ? (int)strlen(text) : 0; }

/* 1 where this build can reach real pins (Linux), 0 where it is the
 * simulator alone. */
GPX_API int gpx_has_hardware(void)
{
#if defined(GPX_HAVE_LG)
    return 1;
#else
    return 0;
#endif
}

/* ------------------------------------------------------------------------- */
/* handles                                                                    */
/* ------------------------------------------------------------------------- */

static int finish_chip(gpx_slot *s, int lines)
{
    s->lines = lines;
    s->line = (gpx_line *)calloc((size_t)lines, sizeof(gpx_line));
    s->events = (gpx_event *)calloc(GPX_MAX_EVENTS, sizeof(gpx_event));
    if (s->line == NULL || s->events == NULL) return fail("out of memory");
    for (lines = 0; lines < s->lines; lines++) s->line[lines].driven = -1;
    return 1;
}

/* Opens /dev/gpiochip<device>. A Pi's header pins are chip 0 (chip 4 on a
 * Pi 5 with an older kernel). */
GPX_API int gpx_chip_open(int device)
{
#if defined(GPX_HAVE_LG)
    gpx_slot *s;
    lgChipInfo_t info;
    int lg, handle;
    clear_error();
    if (device < 0 || device > 255) return fail("the chip number must be 0 to 255");
    lg = lgGpiochipOpen(device);
    if (lg < 0) return fail("cannot open /dev/gpiochip%d: %s", device, lguErrorText(lg));
    memset(&info, 0, sizeof info);
    if (lgGpioGetChipInfo(lg, &info) < 0 || info.lines == 0 || info.lines > GPX_MAX_LINES) {
        lgGpiochipClose(lg);
        return fail("cannot read /dev/gpiochip%d (or it has more than %d lines)", device, GPX_MAX_LINES);
    }
    /* the name other programs see as the holder of a line this claims */
    lgGpioSetUser(lg, "gpioxt");
    GPX_LOCK();
    s = new_slot(GPX_KIND_CHIP);
    if (s != NULL && !finish_chip(s, (int)info.lines)) {
        free_slot(s);
        s = NULL;
    }
    if (s != NULL) s->lg = lg;
    handle = s ? handle_of((int)(s - g_slot)) : 0;
    GPX_UNLOCK();
    if (handle == 0) lgGpiochipClose(lg);
    return handle;
#else
    (void)device;
    clear_error();
    return no_hardware();
#endif
}

/* Opens a simulated chip of `lines` pins (1 to 256). */
GPX_API int gpx_chip_open_sim(int lines)
{
    gpx_slot *s;
    int handle;
    clear_error();
    if (lines < 1 || lines > GPX_MAX_LINES) return fail("a simulated chip has 1 to %d lines", GPX_MAX_LINES);
    GPX_LOCK();
    s = new_slot(GPX_KIND_CHIP);
    if (s != NULL) {
        s->sim = 1;
        if (!finish_chip(s, lines)) {
            free_slot(s);
            s = NULL;
        }
    }
    handle = s ? handle_of((int)(s - g_slot)) : 0;
    GPX_UNLOCK();
    return handle;
}

/* Closes a chip, an I2C device or an SPI device. A chip's lines are freed:
 * outputs stop being driven. */
GPX_API void gpx_close(int handle)
{
    gpx_slot *s;
    int lg = -1, kind = 0;
    clear_error();
    GPX_LOCK();
    s = slot_of(handle, 0);
    if (s != NULL) {
        lg = s->sim ? -1 : s->lg;
        kind = s->kind;
        free_slot(s);
    }
    GPX_UNLOCK();
    /* lg is closed outside the lock: closing a chip joins nothing, but its
     * alert thread may be inside alerts_callback waiting for the lock. */
#if defined(GPX_HAVE_LG)
    if (lg >= 0) {
        if (kind == GPX_KIND_CHIP) lgGpiochipClose(lg);
        else if (kind == GPX_KIND_I2C) lgI2cClose(lg);
        else if (kind == GPX_KIND_SPI) lgSpiClose(lg);
    }
#else
    (void)lg;
    (void)kind;
#endif
}

GPX_API int gpx_is_valid(int handle)
{
    int ok = slot_of(handle, 0) != NULL;
    clear_error();
    return ok;
}

GPX_API int gpx_open_count(void)
{
    int i, n = 0;
    for (i = 0; i < GPX_MAX_HANDLES; i++) n += g_slot[i].kind != 0;
    return n;
}

/* 1 a chip, 2 an I2C device, 3 an SPI device, 0 not a handle. */
GPX_API int gpx_kind(int handle)
{
    gpx_slot *s = slot_of(handle, 0);
    clear_error();
    return s ? s->kind : 0;
}

GPX_API int gpx_is_sim(int handle)
{
    gpx_slot *s = slot_of(handle, 0);
    clear_error();
    return s ? s->sim : 0;
}

/* ------------------------------------------------------------------------- */
/* a chip and its lines                                                       */
/* ------------------------------------------------------------------------- */

GPX_API int gpx_chip_lines(int handle)
{
    gpx_slot *s;
    clear_error();
    s = slot_of(handle, GPX_KIND_CHIP);
    return s ? s->lines : 0;
}

/* which: 0 the chip's Linux name ("gpiochip0"), 1 its label ("pinctrl-bcm2711"). */
GPX_API const char *gpx_chip_text(int handle, int which)
{
    gpx_slot *s;
    clear_error();
    g_text[0] = 0;
    s = slot_of(handle, GPX_KIND_CHIP);
    if (s == NULL) return g_text;
    if (s->sim) {
        set_text(which == 0 ? "gpiochip-sim" : "gpioxt simulator");
        return g_text;
    }
#if defined(GPX_HAVE_LG)
    {
        lgChipInfo_t info;
        memset(&info, 0, sizeof info);
        if (lgGpioGetChipInfo(s->lg, &info) == 0) {
            info.name[sizeof info.name - 1] = 0;
            info.label[sizeof info.label - 1] = 0;
            set_text(which == 0 ? info.name : info.label);
        }
    }
#endif
    return g_text;
}

/* which: 0 the line's name on the board ("GPIO17"), 1 who holds it now. */
GPX_API const char *gpx_line_text(int handle, int gpio, int which)
{
    gpx_slot *s;
    gpx_line *l;
    clear_error();
    g_text[0] = 0;
    s = slot_of(handle, GPX_KIND_CHIP);
    if (s == NULL || (l = line_of(s, gpio)) == NULL) return g_text;
    if (s->sim) {
        if (which == 0) snprintf(g_text, sizeof g_text, "SIM%d", gpio);
        else set_text(l->mode == GPX_MODE_FREE ? "" : "gpioxt");
        return g_text;
    }
#if defined(GPX_HAVE_LG)
    {
        lgLineInfo_t info;
        memset(&info, 0, sizeof info);
        if (lgGpioGetLineInfo(s->lg, gpio, &info) == 0) {
            info.name[sizeof info.name - 1] = 0;
            info.user[sizeof info.user - 1] = 0;
            set_text(which == 0 ? info.name : info.user);
        }
    }
#endif
    return g_text;
}

/* What this handle has claimed the line as: 0 nothing, 1 input, 2 output,
 * 3 watched input; -1 not a line. */
GPX_API int gpx_line_mode(int handle, int gpio)
{
    gpx_slot *s;
    gpx_line *l;
    clear_error();
    s = slot_of(handle, GPX_KIND_CHIP);
    if (s == NULL || (l = line_of(s, gpio)) == NULL) return -1;
    return l->mode;
}

static int pull_ok(int pull)
{
    if (pull < 0 || pull > 2) return fail("the pull must be 0 (none), 1 (up) or 2 (down)");
    return 1;
}

#if defined(GPX_HAVE_LG)
static int lg_pull(int pull) { return pull == 1 ? LG_SET_PULL_UP : pull == 2 ? LG_SET_PULL_DOWN : 0; }
#endif

#if defined(GPX_HAVE_LG)
/* lg (v0.2.2) frees a watched line without freeing the two small blocks
 * lgGpioClaimAlert allocated for it (its xSetAsFree returns early for an
 * alert line), and its chip close skips a line already marked free, so each
 * watch and release would leak twelve bytes for the life of the program
 * (found by LeakSanitizer on the kernel's gpio-sim, 2026-12-06). The vendored
 * source is not edited: this frees them through lg's own handle lock, and
 * only while the line is unclaimed, when nothing in lg reads them. */
static void free_watched_line(int lg, int gpio)
{
    lgChipObj_p chip = NULL;
    if (lgHdlGetLockedObj(lg, LG_HDL_TYPE_GPIO, (void **)&chip) != LG_OKAY) return;
    if (chip != NULL && gpio >= 0 && (uint32_t)gpio < chip->lines
        && chip->LineInf[gpio].mode == 0 /* lg's LG_CHIP_MODE_UNKNOWN, private to lgGpio.c */) {
        free(chip->LineInf[gpio].offsets_p);
        free(chip->LineInf[gpio].values_p);
        chip->LineInf[gpio].offsets_p = NULL;
        chip->LineInf[gpio].values_p = NULL;
    }
    lgHdlUnlock(lg);
}

/* A watched line claimed again, as anything, is first given back here: lg
 * would free it itself on the way in, and leak the same two blocks. */
static void drop_watch(gpx_slot *s, gpx_line *l, int gpio)
{
    if (l->mode != GPX_MODE_ALERT) return;
    lgGpioSetAlertsFunc(s->lg, gpio, NULL, NULL);
    if (lgGpioFree(s->lg, gpio) >= 0) free_watched_line(s->lg, gpio);
    l->mode = GPX_MODE_FREE; /* true whatever the claim that follows answers */
}
#endif

/* Claims a line as an input. */
GPX_API int gpx_claim_input(int handle, int gpio, int pull)
{
    gpx_slot *s;
    gpx_line *l;
    clear_error();
    s = slot_of(handle, GPX_KIND_CHIP);
    if (s == NULL || (l = line_of(s, gpio)) == NULL || !pull_ok(pull)) return 0;
    if (s->sim) {
        sim_claim(s, gpio, GPX_MODE_INPUT, pull, 0, 0);
        return 1;
    }
#if defined(GPX_HAVE_LG)
    {
        int status;
        drop_watch(s, l, gpio);
        status = lgGpioClaimInput(s->lg, lg_pull(pull), gpio);
        if (status < 0) return lg_fail("cannot claim the line as an input", status);
        l->mode = GPX_MODE_INPUT;
        l->pull = (unsigned char)pull;
        return 1;
    }
#else
    return 0;
#endif
}

/* Claims a line as an output, driving `level` from the start. */
GPX_API int gpx_claim_output(int handle, int gpio, int level)
{
    gpx_slot *s;
    gpx_line *l;
    clear_error();
    s = slot_of(handle, GPX_KIND_CHIP);
    if (s == NULL || (l = line_of(s, gpio)) == NULL) return 0;
    if (s->sim) {
        sim_claim(s, gpio, GPX_MODE_OUTPUT, 0, 0, level);
        return 1;
    }
#if defined(GPX_HAVE_LG)
    {
        int status;
        drop_watch(s, l, gpio);
        status = lgGpioClaimOutput(s->lg, 0, gpio, level ? 1 : 0);
        if (status < 0) return lg_fail("cannot claim the line as an output", status);
        l->mode = GPX_MODE_OUTPUT;
        l->out = (unsigned char)(level ? 1 : 0);
        l->tx = GPX_TX_NONE;
        return 1;
    }
#else
    return 0;
#endif
}

/* Claims a line as an input whose changes are queued as events. edge: 1
 * rising, 2 falling, 3 both. */
GPX_API int gpx_claim_alert(int handle, int gpio, int edge, int pull)
{
    gpx_slot *s;
    gpx_line *l;
    clear_error();
    s = slot_of(handle, GPX_KIND_CHIP);
    if (s == NULL || (l = line_of(s, gpio)) == NULL || !pull_ok(pull)) return 0;
    if (edge < 1 || edge > 3) return fail("the edge must be 1 (rising), 2 (falling) or 3 (both)");
    if (s->sim) {
        sim_claim(s, gpio, GPX_MODE_ALERT, pull, edge, 0);
        return 1;
    }
#if defined(GPX_HAVE_LG)
    {
        int status;
        drop_watch(s, l, gpio);
        status = lgGpioClaimAlert(s->lg, lg_pull(pull), edge, gpio, -1);
        if (status < 0) return lg_fail("cannot watch the line", status);
        status = lgGpioSetAlertsFunc(s->lg, gpio, alerts_callback, (void *)(intptr_t)handle);
        if (status < 0) {
            lgGpioFree(s->lg, gpio);
            return lg_fail("cannot watch the line", status);
        }
        l->mode = GPX_MODE_ALERT;
        l->pull = (unsigned char)pull;
        l->edge = (unsigned char)edge;
        return 1;
    }
#else
    return 0;
#endif
}

/* Gives a line back: an output stops being driven. */
GPX_API int gpx_release(int handle, int gpio)
{
    gpx_slot *s;
    gpx_line *l;
    clear_error();
    s = slot_of(handle, GPX_KIND_CHIP);
    if (s == NULL || (l = line_of(s, gpio)) == NULL) return 0;
    if (l->mode == GPX_MODE_FREE) return fail("GPIO %d is not claimed", gpio);
#if defined(GPX_HAVE_LG)
    if (!s->sim) {
        int status;
        int watched = (l->mode == GPX_MODE_ALERT);
        if (watched) lgGpioSetAlertsFunc(s->lg, gpio, NULL, NULL);
        status = lgGpioFree(s->lg, gpio);
        if (status < 0) return lg_fail("cannot release the line", status);
        if (watched) free_watched_line(s->lg, gpio);
    }
#endif
    l->mode = GPX_MODE_FREE;
    l->tx = GPX_TX_NONE;
    l->debounce_us = 0;
    l->watchdog_us = 0;
    l->pending = 0;
    return 1;
}

/* The level of a line: 0 or 1, or -1 (not a line, not claimed, or the
 * read failed). An output reads back what it drives. */
GPX_API int gpx_read(int handle, int gpio)
{
    gpx_slot *s;
    gpx_line *l;
    clear_error();
    s = slot_of(handle, GPX_KIND_CHIP);
    if (s == NULL || (l = line_of(s, gpio)) == NULL) return -1;
    if (l->mode == GPX_MODE_FREE) {
        fail("GPIO %d is not claimed: set it as an input or an output first", gpio);
        return -1;
    }
    if (s->sim) return sim_level(l);
#if defined(GPX_HAVE_LG)
    {
        int status = lgGpioRead(s->lg, gpio);
        if (status < 0) {
            lg_fail("cannot read the line", status);
            return -1;
        }
        return status ? 1 : 0;
    }
#else
    return -1;
#endif
}

/* Drives an output high or low. Stops any PWM, servo or pulse train on it. */
GPX_API int gpx_write(int handle, int gpio, int level)
{
    gpx_slot *s;
    gpx_line *l;
    clear_error();
    s = slot_of(handle, GPX_KIND_CHIP);
    if (s == NULL || (l = line_of(s, gpio)) == NULL) return 0;
    if (l->mode != GPX_MODE_OUTPUT) return fail("GPIO %d is not an output: set it as one first", gpio);
#if defined(GPX_HAVE_LG)
    if (!s->sim) {
        int status;
        if (l->tx != GPX_TX_NONE) lgTxPulse(s->lg, gpio, 0, 0, 0, 0);
        status = lgGpioWrite(s->lg, gpio, level ? 1 : 0);
        if (status < 0) return lg_fail("cannot write the line", status);
    }
#endif
    l->out = (unsigned char)(level ? 1 : 0);
    l->tx = GPX_TX_NONE;
    return 1;
}

/* A watched line must hold a new level this long before it is an event.
 * 0 turns it off. At most 5 seconds. */
GPX_API int gpx_set_debounce(int handle, int gpio, int microseconds)
{
    gpx_slot *s;
    gpx_line *l;
    clear_error();
    s = slot_of(handle, GPX_KIND_CHIP);
    if (s == NULL || (l = line_of(s, gpio)) == NULL) return 0;
    if (l->mode != GPX_MODE_ALERT) return fail("GPIO %d is not watched: watch it first", gpio);
    if (microseconds < 0 || microseconds > 5000000) return fail("the debounce time must be 0 to 5000000 microseconds");
#if defined(GPX_HAVE_LG)
    if (!s->sim) {
        int status = lgGpioSetDebounce(s->lg, gpio, microseconds);
        if (status < 0) return lg_fail("cannot set the debounce time", status);
    }
#endif
    l->debounce_us = microseconds;
    return 1;
}

/* A watched line that has had no event for this long gets one of level 2.
 * 0 turns it off. At most 5 minutes. */
GPX_API int gpx_set_watchdog(int handle, int gpio, int microseconds)
{
    gpx_slot *s;
    gpx_line *l;
    clear_error();
    s = slot_of(handle, GPX_KIND_CHIP);
    if (s == NULL || (l = line_of(s, gpio)) == NULL) return 0;
    if (l->mode != GPX_MODE_ALERT) return fail("GPIO %d is not watched: watch it first", gpio);
    if (microseconds < 0 || microseconds > 300000000) return fail("the watchdog time must be 0 to 300000000 microseconds");
#if defined(GPX_HAVE_LG)
    if (!s->sim) {
        int status = lgGpioSetWatchdog(s->lg, gpio, microseconds);
        if (status < 0) return lg_fail("cannot set the watchdog time", status);
    }
#endif
    l->watchdog_us = microseconds;
    l->last_report = s->clock_us;
    return 1;
}

/* ------------------------------------------------------------------------- */
/* PWM, servo pulses, pulse trains (software-timed, by lg's thread)           */
/* ------------------------------------------------------------------------- */

static gpx_line *output_of(int handle, int gpio, gpx_slot **slot)
{
    gpx_slot *s;
    gpx_line *l;
    clear_error();
    s = slot_of(handle, GPX_KIND_CHIP);
    if (s == NULL || (l = line_of(s, gpio)) == NULL) return NULL;
    if (l->mode != GPX_MODE_OUTPUT) {
        fail("GPIO %d is not an output: set it as one first", gpio);
        return NULL;
    }
    *slot = s;
    return l;
}

/* PWM at `frequency` hertz (0.1 to 10000), high for `duty` percent (0 to
 * 100) of each cycle, until stopped. */
GPX_API int gpx_pwm(int handle, int gpio, double frequency, double duty)
{
    gpx_slot *s = NULL;
    gpx_line *l = output_of(handle, gpio, &s);
    if (l == NULL) return 0;
    if (!(frequency >= 0.1 && frequency <= 10000.0)) return fail("the PWM frequency must be 0.1 to 10000 hertz");
    if (!(duty >= 0.0 && duty <= 100.0)) return fail("the PWM duty cycle must be 0 to 100 percent");
#if defined(GPX_HAVE_LG)
    if (!s->sim) {
        int status = lgTxPwm(s->lg, gpio, (float)frequency, (float)duty, 0, 0);
        if (status < 0) return lg_fail("cannot start PWM", status);
    }
#endif
    l->tx = GPX_TX_PWM;
    l->pwm_frequency = frequency;
    l->pwm_duty = duty;
    return 1;
}

/* Servo pulses 50 times a second, each `width` microseconds long (500 to
 * 2500; 1500 is the middle), until stopped. */
GPX_API int gpx_servo(int handle, int gpio, int width)
{
    gpx_slot *s = NULL;
    gpx_line *l = output_of(handle, gpio, &s);
    if (l == NULL) return 0;
    if (width < 500 || width > 2500) return fail("the servo pulse width must be 500 to 2500 microseconds");
#if defined(GPX_HAVE_LG)
    if (!s->sim) {
        int status = lgTxServo(s->lg, gpio, width, 50, 0, 0);
        if (status < 0) return lg_fail("cannot start servo pulses", status);
    }
#endif
    l->tx = GPX_TX_SERVO;
    l->servo_width = width;
    return 1;
}

/* Pulses: high for `on` microseconds, low for `off`, `cycles` times (0 =
 * until stopped). */
GPX_API int gpx_pulse(int handle, int gpio, int on, int off, int cycles)
{
    gpx_slot *s = NULL;
    gpx_line *l = output_of(handle, gpio, &s);
    if (l == NULL) return 0;
    if (on < 1 || off < 1 || on > 60000000 || off > 60000000)
        return fail("the pulse's on and off times must each be 1 to 60000000 microseconds");
    if (cycles < 0 || cycles > 1000000) return fail("the number of pulses must be 0 (until stopped) to 1000000");
#if defined(GPX_HAVE_LG)
    if (!s->sim) {
        int status = lgTxPulse(s->lg, gpio, on, off, 0, cycles);
        if (status < 0) return lg_fail("cannot start pulses", status);
    }
#endif
    l->tx = GPX_TX_PULSE;
    l->pulse_on = on;
    l->pulse_off = off;
    l->pulse_cycles = cycles;
    l->tx_elapsed = 0.0;
    return 1;
}

/* Stops PWM, servo pulses or a pulse train. The line stays an output. */
GPX_API int gpx_tx_stop(int handle, int gpio)
{
    gpx_slot *s = NULL;
    gpx_line *l = output_of(handle, gpio, &s);
    if (l == NULL) return 0;
#if defined(GPX_HAVE_LG)
    if (!s->sim && l->tx != GPX_TX_NONE) {
        int status = lgTxPulse(s->lg, gpio, 0, 0, 0, 0);
        if (status < 0) return lg_fail("cannot stop the output", status);
    }
#endif
    l->tx = GPX_TX_NONE;
    return 1;
}

/* 1 while PWM, servo pulses or a pulse train is running on the line. The
 * simulator's pulse train of a counted number of pulses ends when its
 * clock has passed their length. */
GPX_API int gpx_tx_busy(int handle, int gpio)
{
    gpx_slot *s;
    gpx_line *l;
    clear_error();
    s = slot_of(handle, GPX_KIND_CHIP);
    if (s == NULL || (l = line_of(s, gpio)) == NULL) return 0;
    if (l->mode != GPX_MODE_OUTPUT || l->tx == GPX_TX_NONE) return 0;
#if defined(GPX_HAVE_LG)
    if (!s->sim) {
        int busy = lgTxBusy(s->lg, gpio, LG_TX_PWM);
        if (busy <= 0) l->tx = GPX_TX_NONE;
        return busy > 0;
    }
#endif
    return 1;
}

/* ------------------------------------------------------------------------- */
/* events                                                                     */
/* ------------------------------------------------------------------------- */

GPX_API int gpx_event_count(int handle)
{
    gpx_slot *s;
    int n;
    clear_error();
    s = slot_of(handle, GPX_KIND_CHIP);
    if (s == NULL) return 0;
    GPX_LOCK();
    n = s->event_count;
    GPX_UNLOCK();
    return n;
}

/* Takes the oldest event off the queue and makes it the current one. 1 if
 * there was one. */
GPX_API int gpx_event_next(int handle)
{
    gpx_slot *s;
    int got = 0;
    clear_error();
    s = slot_of(handle, GPX_KIND_CHIP);
    if (s == NULL) return 0;
    GPX_LOCK();
    if (s->event_count > 0) {
        s->current = s->events[s->event_head];
        s->event_head = (s->event_head + 1) % GPX_MAX_EVENTS;
        s->event_count--;
        s->has_current = 1;
        got = 1;
    } else {
        s->has_current = 0;
    }
    GPX_UNLOCK();
    return got;
}

GPX_API int gpx_event_gpio(int handle)
{
    gpx_slot *s = slot_of(handle, GPX_KIND_CHIP);
    clear_error();
    return (s && s->has_current) ? s->current.gpio : -1;
}

/* 0 the line went low, 1 it went high, 2 the watchdog: nothing happened. */
GPX_API int gpx_event_level(int handle)
{
    gpx_slot *s = slot_of(handle, GPX_KIND_CHIP);
    clear_error();
    return (s && s->has_current) ? s->current.level : -1;
}

/* When: seconds since 1970 on hardware, the simulator's clock on a
 * simulated chip. */
GPX_API double gpx_event_time(int handle)
{
    gpx_slot *s = slot_of(handle, GPX_KIND_CHIP);
    clear_error();
    return (s && s->has_current) ? s->current.seconds : 0.0;
}

GPX_API double gpx_events_dropped(int handle)
{
    gpx_slot *s;
    double n;
    clear_error();
    s = slot_of(handle, GPX_KIND_CHIP);
    if (s == NULL) return 0.0;
    GPX_LOCK();
    n = s->dropped;
    GPX_UNLOCK();
    return n;
}

/* ------------------------------------------------------------------------- */
/* the simulator's outside world                                              */
/* ------------------------------------------------------------------------- */

static gpx_slot *sim_chip(int handle)
{
    gpx_slot *s;
    clear_error();
    s = slot_of(handle, GPX_KIND_CHIP);
    if (s != NULL && !s->sim) {
        fail("that chip is hardware, not the simulator");
        return NULL;
    }
    return s;
}

/* Puts a voltage on a simulated pin from outside: 1 high, 0 low, -1
 * nothing (the pin goes where its pull takes it). */
GPX_API int gpx_sim_drive(int handle, int gpio, int level)
{
    gpx_slot *s = sim_chip(handle);
    gpx_line *l;
    if (s == NULL || (l = line_of(s, gpio)) == NULL) return 0;
    if (level < -1 || level > 1) return fail("drive a pin with 1 (high), 0 (low) or -1 (nothing)");
    l->driven = (signed char)level;
    if (l->mode == GPX_MODE_INPUT || l->mode == GPX_MODE_ALERT) sim_changed(s, gpio);
    return 1;
}

/* Moves the simulator's clock on. Debounced changes that have now settled
 * become events, and so do watchdogs that have now run out. */
GPX_API int gpx_sim_advance(int handle, double microseconds)
{
    gpx_slot *s = sim_chip(handle);
    int gpio;
    if (s == NULL) return 0;
    if (!(microseconds >= 0.0 && microseconds <= 3600e6)) return fail("advance the clock by 0 to 3600000000 microseconds");
    s->clock_us += microseconds;
    for (gpio = 0; gpio < s->lines; gpio++) {
        gpx_line *l = &s->line[gpio];
        if (l->mode == GPX_MODE_OUTPUT && l->tx == GPX_TX_PULSE && l->pulse_cycles > 0) {
            /* a counted pulse train ends by itself */
            double length = ((double)l->pulse_on + (double)l->pulse_off) * (double)l->pulse_cycles;
            l->tx_elapsed += microseconds;
            if (l->tx_elapsed >= length) l->tx = GPX_TX_NONE;
        }
        if (l->mode != GPX_MODE_ALERT) continue;
        if (l->pending && s->clock_us - l->pending_since >= (double)l->debounce_us) {
            double now = s->clock_us;
            /* the event's time is when the level had held long enough */
            s->clock_us = l->pending_since + (double)l->debounce_us;
            sim_report(s, gpio, l, sim_level(l));
            s->clock_us = now;
        }
        if (l->watchdog_us > 0) {
            int guard = 0;
            while (s->clock_us - l->last_report >= (double)l->watchdog_us && guard++ < 1000) {
                l->last_report += (double)l->watchdog_us;
                push_event(s, gpio, 2, l->last_report / 1e6);
            }
        }
    }
    return 1;
}

/* What a simulated pin is doing. which: 0 its level now (-1 if not
 * claimed), 1 what is running on it (0 a steady level, 1 PWM, 2 servo,
 * 3 pulses), 2 PWM hertz, 3 PWM percent, 4 servo microseconds, 5 pulse on,
 * 6 pulse off, 7 pulse count, 8 the clock in microseconds. */
GPX_API double gpx_sim_value(int handle, int gpio, int which)
{
    gpx_slot *s = sim_chip(handle);
    gpx_line *l;
    if (s == NULL) return -1.0;
    if (which == 8) return s->clock_us;
    if ((l = line_of(s, gpio)) == NULL) return -1.0;
    switch (which) {
    case 0: return l->mode == GPX_MODE_FREE ? -1.0 : (double)sim_level(l);
    case 1: return (double)l->tx;
    case 2: return l->tx == GPX_TX_PWM ? l->pwm_frequency : 0.0;
    case 3: return l->tx == GPX_TX_PWM ? l->pwm_duty : 0.0;
    case 4: return l->tx == GPX_TX_SERVO ? (double)l->servo_width : 0.0;
    case 5: return l->tx == GPX_TX_PULSE ? (double)l->pulse_on : 0.0;
    case 6: return l->tx == GPX_TX_PULSE ? (double)l->pulse_off : 0.0;
    case 7: return l->tx == GPX_TX_PULSE ? (double)l->pulse_cycles : 0.0;
    default: break;
    }
    fail("no such simulator value");
    return -1.0;
}

/* ------------------------------------------------------------------------- */
/* transfers: the bytes of the last read                                      */
/* ------------------------------------------------------------------------- */

GPX_API const unsigned char *gpx_bytes(void) { return g_bytes ? g_bytes : (const unsigned char *)g_error; }

GPX_API int gpx_bytes_length(void) { return g_bytes_length; }

/* ------------------------------------------------------------------------- */
/* I2C                                                                        */
/* ------------------------------------------------------------------------- */

static int address_ok(int address)
{
    if (address < 0 || address > 0x7f) return fail("an I2C address is 0 to 127");
    return 1;
}

/* Opens the device at `address` on /dev/i2c-<bus>. */
GPX_API int gpx_i2c_open(int bus, int address)
{
    clear_error();
    if (bus < 0 || bus > 255) return fail("the I2C bus number must be 0 to 255");
    if (!address_ok(address)) return 0;
#if defined(GPX_HAVE_LG)
    {
        gpx_slot *s;
        int handle, lg = lgI2cOpen(bus, address, 0);
        if (lg < 0) return fail("cannot open I2C bus %d: %s", bus, lguErrorText(lg));
        GPX_LOCK();
        s = new_slot(GPX_KIND_I2C);
        if (s != NULL) {
            s->lg = lg;
            s->address = address;
        }
        handle = s ? handle_of((int)(s - g_slot)) : 0;
        GPX_UNLOCK();
        if (handle == 0) lgI2cClose(lg);
        return handle;
    }
#else
    return no_hardware();
#endif
}

/* Opens a simulated I2C device: 256 registers, all 0, that keep what is
 * written to them, as a small memory chip does. */
GPX_API int gpx_i2c_open_sim(int address)
{
    gpx_slot *s;
    int handle;
    clear_error();
    if (!address_ok(address)) return 0;
    GPX_LOCK();
    s = new_slot(GPX_KIND_I2C);
    if (s != NULL) {
        s->sim = 1;
        s->address = address;
        s->registers = (unsigned char *)calloc(256, 1);
        if (s->registers == NULL) {
            free_slot(s);
            s = NULL;
            fail("out of memory");
        }
    }
    handle = s ? handle_of((int)(s - g_slot)) : 0;
    GPX_UNLOCK();
    return handle;
}

static gpx_slot *i2c_of(int handle, int reg)
{
    gpx_slot *s;
    clear_error();
    s = slot_of(handle, GPX_KIND_I2C);
    if (s == NULL) return NULL;
    if (reg < 0 || reg > 255) {
        fail("an I2C register is 0 to 255");
        return NULL;
    }
    return s;
}

/* One byte of a register: 0 to 255, or -1. */
GPX_API int gpx_i2c_read_byte(int handle, int reg)
{
    gpx_slot *s = i2c_of(handle, reg);
    if (s == NULL) return -1;
    if (s->sim) return s->registers[reg];
#if defined(GPX_HAVE_LG)
    {
        int status = lgI2cReadByteData(s->lg, reg);
        if (status < 0) {
            lg_fail("cannot read the I2C register", status);
            return -1;
        }
        return status & 0xff;
    }
#else
    return -1;
#endif
}

GPX_API int gpx_i2c_write_byte(int handle, int reg, int value)
{
    gpx_slot *s = i2c_of(handle, reg);
    if (s == NULL) return 0;
    if (value < 0 || value > 255) return fail("a byte is 0 to 255");
    if (s->sim) {
        s->registers[reg] = (unsigned char)value;
        return 1;
    }
#if defined(GPX_HAVE_LG)
    {
        int status = lgI2cWriteByteData(s->lg, reg, value);
        if (status < 0) return lg_fail("cannot write the I2C register", status);
        return 1;
    }
#else
    return 0;
#endif
}

/* Two bytes of a register, low byte first (the SMBus order): 0 to 65535,
 * or -1. */
GPX_API int gpx_i2c_read_word(int handle, int reg)
{
    gpx_slot *s = i2c_of(handle, reg);
    if (s == NULL) return -1;
    if (s->sim) return s->registers[reg] | (s->registers[(reg + 1) & 0xff] << 8);
#if defined(GPX_HAVE_LG)
    {
        int status = lgI2cReadWordData(s->lg, reg);
        if (status < 0) {
            lg_fail("cannot read the I2C register", status);
            return -1;
        }
        return status & 0xffff;
    }
#else
    return -1;
#endif
}

GPX_API int gpx_i2c_write_word(int handle, int reg, int value)
{
    gpx_slot *s = i2c_of(handle, reg);
    if (s == NULL) return 0;
    if (value < 0 || value > 65535) return fail("a word is 0 to 65535");
    if (s->sim) {
        s->registers[reg] = (unsigned char)(value & 0xff);
        s->registers[(reg + 1) & 0xff] = (unsigned char)(value >> 8);
        return 1;
    }
#if defined(GPX_HAVE_LG)
    {
        int status = lgI2cWriteWordData(s->lg, reg, value);
        if (status < 0) return lg_fail("cannot write the I2C register", status);
        return 1;
    }
#else
    return 0;
#endif
}

/* Reads `count` bytes into the library's buffer (gpx_bytes). reg 0 to 255:
 * from that register on, 32 bytes at most. reg -1: straight from the
 * device, with no register sent first. Returns the number read, or -1. */
GPX_API int gpx_i2c_read(int handle, int reg, int count)
{
    gpx_slot *s;
    g_bytes_length = 0;
    s = i2c_of(handle, reg < 0 ? 0 : reg);
    if (s == NULL) return -1;
    if (reg < -1) {
        fail("an I2C register is 0 to 255, or -1 for none");
        return -1;
    }
    if (count < 1 || count > (reg < 0 ? GPX_MAX_BYTES : GPX_MAX_BLOCK)) {
        fail("read 1 to %d bytes", reg < 0 ? GPX_MAX_BYTES : GPX_MAX_BLOCK);
        return -1;
    }
    if (!want_bytes(count)) return -1;
    if (s->sim) {
        int i, from = reg < 0 ? s->pointer : reg;
        for (i = 0; i < count; i++) g_bytes[i] = s->registers[(from + i) & 0xff];
        if (reg < 0) s->pointer = (from + count) & 0xff;
        g_bytes_length = count;
        return count;
    }
#if defined(GPX_HAVE_LG)
    {
        int status = reg < 0 ? lgI2cReadDevice(s->lg, (char *)g_bytes, count)
                             : lgI2cReadI2CBlockData(s->lg, reg, (char *)g_bytes, count);
        if (status < 0) {
            lg_fail("cannot read from the I2C device", status);
            return -1;
        }
        g_bytes_length = status > count ? count : status;
        return g_bytes_length;
    }
#else
    return -1;
#endif
}

/* Writes `count` bytes. reg 0 to 255: to that register on, 32 at most.
 * reg -1: straight to the device (the simulator takes the first byte as
 * the register to go on from, as memory chips do). */
GPX_API int gpx_i2c_write(int handle, int reg, const unsigned char *bytes, int count)
{
    gpx_slot *s = i2c_of(handle, reg < 0 ? 0 : reg);
    if (s == NULL) return 0;
    if (reg < -1) return fail("an I2C register is 0 to 255, or -1 for none");
    if (count < 1 || count > (reg < 0 ? GPX_MAX_BYTES : GPX_MAX_BLOCK))
        return fail("write 1 to %d bytes", reg < 0 ? GPX_MAX_BYTES : GPX_MAX_BLOCK);
    if (bytes == NULL) return fail("no bytes to write");
    if (s->sim) {
        int i, from = reg;
        if (reg < 0) {
            from = bytes[0];
            bytes++;
            count--;
        }
        for (i = 0; i < count; i++) s->registers[(from + i) & 0xff] = bytes[i];
        if (reg < 0) s->pointer = (from + count) & 0xff;
        return 1;
    }
#if defined(GPX_HAVE_LG)
    {
        int status = reg < 0 ? lgI2cWriteDevice(s->lg, (const char *)bytes, count)
                             : lgI2cWriteI2CBlockData(s->lg, reg, (const char *)bytes, count);
        if (status < 0) return lg_fail("cannot write to the I2C device", status);
        return 1;
    }
#else
    return 0;
#endif
}

/* ------------------------------------------------------------------------- */
/* SPI                                                                        */
/* ------------------------------------------------------------------------- */

/* Opens /dev/spidev<device>.<channel> at `baud` bits a second in SPI mode
 * 0 to 3. */
GPX_API int gpx_spi_open(int device, int channel, int baud, int mode)
{
    clear_error();
    if (device < 0 || device > 255 || channel < 0 || channel > 255)
        return fail("the SPI device and channel numbers must be 0 to 255");
    if (baud < 1 || baud > 125000000) return fail("the SPI speed must be 1 to 125000000 bits a second");
    if (mode < 0 || mode > 3) return fail("the SPI mode must be 0 to 3");
#if defined(GPX_HAVE_LG)
    {
        gpx_slot *s;
        int handle, lg = lgSpiOpen(device, channel, baud, mode);
        if (lg < 0) return fail("cannot open SPI device %d.%d: %s", device, channel, lguErrorText(lg));
        GPX_LOCK();
        s = new_slot(GPX_KIND_SPI);
        if (s != NULL) s->lg = lg;
        handle = s ? handle_of((int)(s - g_slot)) : 0;
        GPX_UNLOCK();
        if (handle == 0) lgSpiClose(lg);
        return handle;
    }
#else
    return no_hardware();
#endif
}

/* Opens a simulated SPI device whose output pin is wired to its input: a
 * transfer reads back the bytes it sent. */
GPX_API int gpx_spi_open_sim(void)
{
    gpx_slot *s;
    int handle;
    clear_error();
    GPX_LOCK();
    s = new_slot(GPX_KIND_SPI);
    if (s != NULL) s->sim = 1;
    handle = s ? handle_of((int)(s - g_slot)) : 0;
    GPX_UNLOCK();
    return handle;
}

/* Sends `count` bytes and reads `count` bytes at the same time, into the
 * library's buffer (gpx_bytes). Returns the number read, or -1. */
GPX_API int gpx_spi_transfer(int handle, const unsigned char *bytes, int count)
{
    gpx_slot *s;
    clear_error();
    g_bytes_length = 0;
    s = slot_of(handle, GPX_KIND_SPI);
    if (s == NULL) return -1;
    if (count < 1 || count > GPX_MAX_BYTES) {
        fail("transfer 1 to %d bytes", GPX_MAX_BYTES);
        return -1;
    }
    if (bytes == NULL) {
        fail("no bytes to send");
        return -1;
    }
    /* the caller's bytes may BE the buffer of the last read: copy first */
    {
        unsigned char *copy = (unsigned char *)malloc((size_t)count);
        int status = -1;
        if (copy == NULL) {
            fail("out of memory");
            return -1;
        }
        memcpy(copy, bytes, (size_t)count);
        if (want_bytes(count)) {
            if (s->sim) {
                memcpy(g_bytes, copy, (size_t)count);
                status = count;
            } else {
#if defined(GPX_HAVE_LG)
                status = lgSpiXfer(s->lg, (const char *)copy, (char *)g_bytes, count);
                if (status < 0) {
                    lg_fail("the SPI transfer failed", status);
                    status = -1;
                } else if (status > count) {
                    status = count;
                }
#endif
            }
        }
        free(copy);
        if (status > 0) g_bytes_length = status;
        return status;
    }
}
