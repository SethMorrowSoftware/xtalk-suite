/*
 * js_shim.c
 * ----------------------------------------------------------------------------
 * The C shim of jsxt: QuickJS-ng (a small, complete JavaScript engine) behind
 * a flat C ABI that the xTalk Builder (LCB) foreign function interface can
 * call, so OpenXTalk and LiveCode-compatible engines can run JavaScript, and
 * libraries written in it, inside a stack: no browser, no network, the same
 * on every platform. webpxt/src/webp_shim.c is this file's ancestor in the
 * suite and its conventions are kept:
 *
 *   - A CONTEXT IS A HANDLE: a positive int, generation-tagged, 0 = invalid.
 *     Each context is its own JavaScript world (its own runtime, globals and
 *     memory); two contexts share nothing. A stale or never-created handle is
 *     a harmless no-op: getters return 0 or empty, actions return 0.
 *   - A RESULT IS HELD HERE AND READ OUT. An evaluation or a call leaves its
 *     value in the context's result slot; the binding reads its type, its
 *     text, its JSON or its bytes, each copied into an engine value at once.
 *     The next evaluation replaces it.
 *   - TEXT IS UTF-8 WITH A LENGTH, both ways, so a NUL inside a string
 *     survives. Text out is a pointer to a buffer this file owns (read as a
 *     Pointer by the binding, never as ZStringNative: the engine FREES a
 *     returned C string).
 *   - NOTHING THROWS, and no JavaScript error leaves as anything but a
 *     value: a script that throws leaves a result of type "error", returns 0
 *     and jsx_last_error() holds its message.
 *
 * Safety. JavaScript handed to this file may be anything: wrong, endless or
 * hostile. What holds it:
 *   - It can reach NOTHING outside its context. This is the engine alone:
 *     quickjs-libc (files, processes, the os and std modules) is not
 *     compiled in, so there is no file, socket, process or environment call
 *     for a script to find. What crosses is what the stack hands over and
 *     what it reads back.
 *   - A TIME LIMIT for each call into it (JSX_DEFAULT_TIME_LIMIT_MS, changed
 *     with jsx_set_time_limit): `while (true) {}` ends as an error, not as a
 *     frozen engine. The interrupt cannot be caught by the script.
 *   - A MEMORY LIMIT for each context (JSX_DEFAULT_MEMORY_LIMIT) and a STACK
 *     LIMIT (JSX_DEFAULT_STACK_LIMIT, small enough for the 1 MB main thread
 *     stack of a Windows program, and smaller still on the web), so runaway allocation or recursion is a
 *     JavaScript error too.
 *   - Caps on what a script can queue here: events (JSX_MAX_EVENTS,
 *     JSX_MAX_EVENT_BYTES) and timers (JSX_MAX_TIMERS).
 *
 * Threads. Everything runs on the caller's thread, inside the call. Timers
 * (setTimeout, setInterval) do not run by themselves: jsx_pump_timers runs the ones
 * that are due, when the stack calls it. Nothing here can reach script from
 * another thread, because there is no other thread (suite rule 1).
 *
 * Build: compiled with QuickJS-ng's four source files into ONE shared
 * library named "jsxt" (jsxt.so / jsxt.dll / jsxt.dylib), or for the web
 * into a static archive. See CMakeLists.txt.
 * ----------------------------------------------------------------------------
 */

#include "quickjs.h"

#include <limits.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#if defined(_WIN32)
    #define WIN32_LEAN_AND_MEAN
    #include <windows.h>
    #define JSX_API __declspec(dllexport)
#else
    #include <time.h>
    #define JSX_API __attribute__((visibility("default")))
#endif

/* Bump when the exported ABI changes; src/jsxt.lcb's checkABI() names the
 * same number and refuses a library that answers another. */
#define JSX_ABI_VERSION 1

/* Contexts open at one time. */
#define JSX_MAX_HANDLES 64

/* What a new context starts with; each is changed per context. */
#define JSX_DEFAULT_TIME_LIMIT_MS 10000
#define JSX_DEFAULT_MEMORY_LIMIT (256.0 * 1024.0 * 1024.0)

/* The stack limit: how much C stack a script's recursion may use, measured
 * by QuickJS from where each call entered. The default is small enough for
 * the 1 MB main thread stack of a Windows program; a script may ask for
 * JSX_MIN_STACK_LIMIT to JSX_MAX_STACK_LIMIT (at most what an 8 MB thread
 * stack gives with room to spare).
 *
 * On the web the numbers are another kind. WebAssembly keeps its call
 * frames on the BROWSER's stack, which QuickJS cannot measure: it measures
 * the small data stack beside it, and the browser's runs out first. A deep
 * JSON.stringify overflowed node's default stack (about 1 MB) with a limit
 * of 81920 here and held at 65536; with a 700 KB stack it held at 32768.
 * That overflow is a RangeError in the BROWSER, which unwinds the whole web
 * engine, so the limit is fixed at the size that held with half the stack
 * to spare, and cannot be raised. It is about 95 nested calls. */
#if defined(__EMSCRIPTEN__)
    #define JSX_DEFAULT_STACK_LIMIT (32 * 1024)
    #define JSX_MIN_STACK_LIMIT (16 * 1024)
    #define JSX_MAX_STACK_LIMIT (32 * 1024)
#else
    #define JSX_DEFAULT_STACK_LIMIT (256 * 1024)
    #define JSX_MIN_STACK_LIMIT (32 * 1024)
    /* A Windows program's main thread has 1 MB of stack, all of it: a limit
     * of 1 MB there let recursion run off its end (the smoke test, on its
     * first Windows run, 2026-12-06). Half is the most that leaves room for
     * the program's own frames under the script's. */
    #if defined(_WIN32)
        #define JSX_MAX_STACK_LIMIT (512 * 1024)
    #else
        #define JSX_MAX_STACK_LIMIT (4 * 1024 * 1024)
    #endif
#endif

/* What a script may leave queued here. */
#define JSX_MAX_EVENTS 100000
#define JSX_MAX_EVENT_BYTES (64 * 1024 * 1024)
#define JSX_MAX_TIMERS 10000
#define JSX_MAX_MODULES 4096

/* The longest name (a global, a function path, a module, an event). */
#define JSX_MAX_NAME 1024

/* Result types, as jsx_result_type returns them. The binding has the same
 * list as words. */
enum {
    JSX_TYPE_UNDEFINED = 0,
    JSX_TYPE_NULL = 1,
    JSX_TYPE_BOOLEAN = 2,
    JSX_TYPE_NUMBER = 3,
    JSX_TYPE_STRING = 4,
    JSX_TYPE_OBJECT = 5,
    JSX_TYPE_ARRAY = 6,
    JSX_TYPE_FUNCTION = 7,
    JSX_TYPE_BYTES = 8,
    JSX_TYPE_ERROR = 9,
    JSX_TYPE_BIGINT = 10,
    JSX_TYPE_SYMBOL = 11,
    JSX_TYPE_PROMISE = 12
};

/* Event kinds, as jsx_event_kind returns them. */
enum {
    JSX_EVENT_NONE = 0,
    JSX_EVENT_LOG = 1,
    JSX_EVENT_INFO = 2,
    JSX_EVENT_WARN = 3,
    JSX_EVENT_ERROR = 4,
    JSX_EVENT_DEBUG = 5,
    JSX_EVENT_POST = 6,
    JSX_EVENT_REJECTION = 7
};

/* ------------------------------------------------------------------ */
/* The last error                                                       */
/* ------------------------------------------------------------------ */
static char s_error[1024] = "";
static char s_text[160] = "";

static void set_error(const char *format, ...)
{
    va_list args;
    va_start(args, format);
    vsnprintf(s_error, sizeof s_error, format, args);
    va_end(args);
}

static void clear_error(void)
{
    s_error[0] = '\0';
}

/* The error is a script's own text: copied, never used as a format. */
static void set_error_text(const char *text, size_t length)
{
    if (length >= sizeof s_error) length = sizeof s_error - 1;
    memcpy(s_error, text, length);
    s_error[length] = '\0';
}

/* ------------------------------------------------------------------ */
/* A clock that only goes forward, in milliseconds                      */
/* ------------------------------------------------------------------ */
static double now_ms(void)
{
#if defined(_WIN32)
    static LARGE_INTEGER frequency;
    LARGE_INTEGER counter;
    if (frequency.QuadPart == 0) QueryPerformanceFrequency(&frequency);
    QueryPerformanceCounter(&counter);
    return (double)counter.QuadPart * 1000.0 / (double)frequency.QuadPart;
#else
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (double)ts.tv_sec * 1000.0 + (double)ts.tv_nsec / 1000000.0;
#endif
}

/* ------------------------------------------------------------------ */
/* A context                                                            */
/* ------------------------------------------------------------------ */
typedef struct jsx_event {
    struct jsx_event *next;
    int kind;
    char *name;             /* NUL-terminated, "" for a console line    */
    char *text;             /* length bytes and a NUL                   */
    int length;
} jsx_event;

typedef struct {
    int id;
    double due;             /* now_ms() at which it runs                */
    double interval;        /* < 0: once                                */
    JSValue function;
    int argc;
    JSValue *argv;
} jsx_timer;

typedef struct {
    char *name;
    char *source;           /* length bytes and a NUL                   */
    size_t length;
} jsx_module;

typedef struct {
    JSValue promise;
    JSValue reason;
} jsx_rejection;

typedef struct {
    int used;
    int generation;
    JSRuntime *runtime;
    JSContext *context;

    /* the result slot */
    JSValue result;         /* the value held, JS_UNDEFINED when none   */
    JSValue pending;        /* a promise not yet settled, or UNDEFINED  */
    int type;
    int failed;             /* the slot holds what a script THREW       */
    char *text;             /* made when first asked for                */
    int text_length;
    int text_ready;
    char *json;
    int json_length;
    int json_ready;
    char *stack;            /* an error's stack, "" when none           */

    /* limits */
    int time_limit;         /* ms for one call, 0 = none                */
    double deadline;        /* now_ms() at which the call is stopped    */
    int timed_out;
    int stack_limit;
    int depth;              /* calls into JavaScript now running        */
    size_t memory_limit;    /* the limit asked for; 0 for none          */
    int starved;            /* ran out of memory, and not yet back under */
    int allowance;          /* this call runs with the allowance below  */

    /* timers */
    jsx_timer *timers;
    int timer_count;
    int timer_room;
    int next_timer_id;
    int running_timer;      /* the id of the timer whose function runs  */
    int running_cleared;    /* that function cleared its own timer      */

    /* events */
    jsx_event *first;
    jsx_event *last;
    int event_count;
    size_t event_bytes;
    double dropped;
    jsx_event *current;     /* what jsx_event_next handed over          */

    /* modules */
    jsx_module *modules;
    int module_count;
    int module_room;

    /* promises rejected with nobody listening */
    jsx_rejection *rejections;
    int rejection_count;
    int rejection_room;

    /* DataView.prototype's own getters for buffer, byteOffset and
     * byteLength, taken before any script ran (see result_bytes_find) */
    JSValue view_getters[3];
} jsx_context;

static jsx_context s_contexts[JSX_MAX_HANDLES];
static int s_last_generation = 0;

/* A handle is (generation << 8) | (slot + 1), as webpxt's are: the slot in
 * the low byte, a generation above it that is new for every create, so an
 * old handle stays dead after its slot is used again. */
static int handle_of(int slot, int generation)
{
    return (generation << 8) | (slot + 1);
}

static jsx_context *context_of(int handle)
{
    int slot;
    if (handle <= 0) return NULL;
    slot = (handle & 0xFF) - 1;
    if (slot < 0 || slot >= JSX_MAX_HANDLES) return NULL;
    if (!s_contexts[slot].used || s_contexts[slot].generation != (handle >> 8)) return NULL;
    return &s_contexts[slot];
}

static jsx_context *context_or_error(int handle)
{
    jsx_context *c = context_of(handle);
    if (c == NULL) set_error("not an open JavaScript context (it was closed, or never created)");
    return c;
}

/* A copy of length bytes with a NUL after them, or NULL. */
static char *copy_bytes(const char *bytes, size_t length)
{
    char *copy = (char *)malloc(length + 1);
    if (copy == NULL) return NULL;
    if (length > 0) memcpy(copy, bytes, length);
    copy[length] = '\0';
    return copy;
}

/* A name from the binding: a C string of 1..JSX_MAX_NAME bytes. */
static int name_ok(const char *name, const char *what)
{
    size_t length;
    if (name == NULL || name[0] == '\0') {
        set_error("%s is empty", what);
        return 0;
    }
    length = strlen(name);
    if (length > JSX_MAX_NAME) {
        set_error("%s is longer than %d bytes", what, JSX_MAX_NAME);
        return 0;
    }
    return 1;
}

/* A buffer from the binding: a length that is not negative, and a pointer
 * when the length is not 0. */
static int buffer_ok(const void *bytes, int length, const char *what)
{
    if (length < 0 || (length > 0 && bytes == NULL)) {
        set_error("%s has no bytes to read", what);
        return 0;
    }
    return 1;
}

/* ------------------------------------------------------------------ */
/* Entering and leaving JavaScript                                      */
/* ------------------------------------------------------------------ */

/* Called by QuickJS every so often while a script runs. */
static int interrupt_handler(JSContext *context, void *opaque)
{
    jsx_context *c = (jsx_context *)opaque;
    (void)context;
    if (c->time_limit <= 0) return 0;
    if (now_ms() < c->deadline) return 0;
    c->timed_out = 1;
    return 1;
}

/* Before any call that can run a script: where the C stack is now (each
 * call from the engine arrives at a different depth), and when to stop. */
static size_t allowance_of(const jsx_context *c)
{
    size_t extra = c->memory_limit / 8;
    return extra < 256 * 1024 ? 256 * 1024 : extra;
}

static void enter(jsx_context *c)
{
    if (c->depth++ > 0) return;
    JS_UpdateStackTop(c->runtime);
    c->timed_out = 0;
    c->deadline = now_ms() + (double)c->time_limit;
    /* A context that ran out of memory holds its limit's worth still, and
     * even "hoard = null" must be compiled before it can free any of it:
     * with a few bytes left that failed too (seen on 32-bit Android,
     * 2026-12-06, where the last block refused was a small one). So from
     * an out-of-memory error until the context is back under its limit
     * with room to spare (leave() looks), each call runs with ONE allowance
     * above the limit, an eighth of it and at least 256 KB: a context
     * never holds more than its limit and that. */
    if (c->starved && c->memory_limit != 0 && c->memory_limit <= SIZE_MAX - allowance_of(c)) {
        JS_SetMemoryLimit(c->runtime, c->memory_limit + allowance_of(c));
        c->allowance = 1;
    }
}

static void leave(jsx_context *c)
{
    if (--c->depth > 0) return;
    if (c->allowance) {
        JS_SetMemoryLimit(c->runtime, c->memory_limit);
        c->allowance = 0;
    }
    if (c->starved) {
        /* Walking the heap to measure it is slow, and paid only here, by a
         * context that has run out. */
        JSMemoryUsage usage;
        JS_ComputeMemoryUsage(c->runtime, &usage);
        if (c->memory_limit == 0 || usage.malloc_size < 0
            || (size_t)usage.malloc_size + allowance_of(c) <= c->memory_limit) c->starved = 0;
    }
}

/* ------------------------------------------------------------------ */
/* Values as text                                                       */
/* ------------------------------------------------------------------ */

/* Drop whatever exception is pending (a conversion that failed is an empty
 * text here, not an error of the call that asked). */
static void drop_exception(jsx_context *c)
{
    JSValue e = JS_GetException(c->context);
    if (JS_IsUncatchableError(e)) JS_ResetUncatchableError(c->context);
    JS_FreeValue(c->context, e);
}

/* The plain string form of a value (String(value)), as a new buffer with a
 * NUL after it. NULL when it cannot be made. */
static char *string_of(jsx_context *c, JSValueConst value, int *length)
{
    size_t n = 0;
    const char *s;
    char *copy;
    JSValue description;
    *length = 0;
    if (JS_IsSymbol(value)) {
        /* String(symbol) is allowed; ToString(symbol) throws. */
        description = JS_GetPropertyStr(c->context, value, "description");
        if (JS_IsException(description)) {
            drop_exception(c);
            return copy_bytes("", 0);
        }
        if (JS_IsUndefined(description)) return copy_bytes("", 0);
        copy = string_of(c, description, length);
        JS_FreeValue(c->context, description);
        return copy;
    }
    s = JS_ToCStringLen(c->context, &n, value);
    if (s == NULL) {
        drop_exception(c);
        return NULL;
    }
    if (n > (size_t)INT_MAX) n = (size_t)INT_MAX;
    copy = copy_bytes(s, n);
    JS_FreeCString(c->context, s);
    if (copy != NULL) *length = (int)n;
    return copy;
}

/* JSON.stringify(value) as a new buffer. NULL when the value has no JSON
 * (undefined, a function, a symbol) or cannot be written (a cycle, a
 * BigInt, a toJSON that throws). */
static char *json_of(jsx_context *c, JSValueConst value, int *length)
{
    JSValue json;
    char *copy;
    *length = 0;
    json = JS_JSONStringify(c->context, value, JS_UNDEFINED, JS_UNDEFINED);
    if (JS_IsException(json)) {
        drop_exception(c);
        return NULL;
    }
    if (!JS_IsString(json)) {
        JS_FreeValue(c->context, json);
        return NULL;
    }
    copy = string_of(c, json, length);
    JS_FreeValue(c->context, json);
    return copy;
}

static int is_bytes(JSValueConst value)
{
    return JS_IsArrayBuffer(value) || JS_GetTypedArrayType(value) >= 0 || JS_IsDataView(value);
}

static int type_of(jsx_context *c, JSValueConst value)
{
    if (JS_IsUndefined(value) || JS_IsUninitialized(value)) return JSX_TYPE_UNDEFINED;
    if (JS_IsNull(value)) return JSX_TYPE_NULL;
    if (JS_IsBool(value)) return JSX_TYPE_BOOLEAN;
    if (JS_IsNumber(value)) return JSX_TYPE_NUMBER;
    if (JS_IsString(value)) return JSX_TYPE_STRING;
    if (JS_IsBigInt(value)) return JSX_TYPE_BIGINT;
    if (JS_IsSymbol(value)) return JSX_TYPE_SYMBOL;
    if (JS_IsFunction(c->context, value)) return JSX_TYPE_FUNCTION;
    if (is_bytes(value)) return JSX_TYPE_BYTES;
    if (JS_IsArray(value)) return JSX_TYPE_ARRAY;
    if (JS_IsPromise(value)) return JSX_TYPE_PROMISE;
    if (JS_IsError(value)) return JSX_TYPE_ERROR;
    return JSX_TYPE_OBJECT;
}

/* The text a stack reads for a value: a string as it is, a number, true or
 * false in JavaScript's own spelling, an object or array as JSON, nothing
 * for undefined, null and bytes. */
static char *text_of(jsx_context *c, JSValueConst value, int *length)
{
    char *text;
    int type = type_of(c, value);
    *length = 0;
    switch (type) {
    case JSX_TYPE_UNDEFINED:
    case JSX_TYPE_NULL:
    case JSX_TYPE_BYTES:
        return copy_bytes("", 0);
    case JSX_TYPE_OBJECT:
    case JSX_TYPE_ARRAY:
        text = json_of(c, value, length);
        if (text != NULL) return text;
        break;
    default:
        break;
    }
    text = string_of(c, value, length);
    if (text == NULL) text = copy_bytes("", 0);
    return text;
}

/* ------------------------------------------------------------------ */
/* Events: console lines and posts, queued for the stack                */
/* ------------------------------------------------------------------ */
static void event_free(jsx_event *event)
{
    if (event == NULL) return;
    free(event->name);
    free(event->text);
    free(event);
}

/* Queue an event; `text` is taken (freed here on refusal). 1, or 0 when the
 * queue is full or memory is short. */
static int event_push(jsx_context *c, int kind, const char *name, char *text, int length)
{
    jsx_event *event;
    size_t cost = (size_t)length + strlen(name) + sizeof(jsx_event);
    if (text == NULL) return 0;
    if (c->event_count >= JSX_MAX_EVENTS || c->event_bytes + cost > JSX_MAX_EVENT_BYTES) {
        free(text);
        return 0;
    }
    event = (jsx_event *)calloc(1, sizeof *event);
    if (event != NULL) event->name = copy_bytes(name, strlen(name));
    if (event == NULL || event->name == NULL) {
        free(event);
        free(text);
        return 0;
    }
    event->kind = kind;
    event->text = text;
    event->length = length;
    if (c->last != NULL) c->last->next = event; else c->first = event;
    c->last = event;
    c->event_count++;
    c->event_bytes += cost;
    return 1;
}

/* console.log and its kin: the arguments as text, a space between them. */
static JSValue console_line(JSContext *context, JSValueConst self, int argc, JSValueConst *argv, int magic)
{
    jsx_context *c = (jsx_context *)JS_GetContextOpaque(context);
    char *line = copy_bytes("", 0);
    size_t used = 0;
    int i;
    (void)self;
    for (i = 0; i < argc && line != NULL; i++) {
        int length = 0;
        char *part = text_of(c, argv[i], &length);
        char *grown;
        if (part == NULL) continue;
        if (used + (size_t)length + 2 > (size_t)INT_MAX) {
            free(part);
            break;
        }
        grown = (char *)realloc(line, used + (size_t)length + 2);
        if (grown == NULL) {
            free(part);
            free(line);
            line = NULL;
            break;
        }
        line = grown;
        if (i > 0) line[used++] = ' ';
        memcpy(line + used, part, (size_t)length);
        used += (size_t)length;
        line[used] = '\0';
        free(part);
    }
    if (line == NULL || !event_push(c, magic, "", line, (int)used)) c->dropped += 1.0;
    return JS_UNDEFINED;
}

/* xtalk.post(name, value): a message for the stack to collect. */
static JSValue xtalk_post(JSContext *context, JSValueConst self, int argc, JSValueConst *argv)
{
    jsx_context *c = (jsx_context *)JS_GetContextOpaque(context);
    char *name;
    char *text;
    int name_length = 0, length = 0;
    (void)self;
    if (argc < 1 || !JS_IsString(argv[0]))
        return JS_ThrowTypeError(context, "xtalk.post needs a name: xtalk.post(name, value)");
    name = string_of(c, argv[0], &name_length);
    if (name == NULL) return JS_ThrowInternalError(context, "out of memory");
    if (name_length == 0 || name_length > JSX_MAX_NAME || strlen(name) != (size_t)name_length) {
        free(name);
        return JS_ThrowRangeError(context, "xtalk.post: the name must be 1 to %d bytes with no NUL", JSX_MAX_NAME);
    }
    text = argc > 1 ? text_of(c, argv[1], &length) : copy_bytes("", 0);
    if (!event_push(c, JSX_EVENT_POST, name, text, length)) {
        free(name);
        return JS_ThrowRangeError(context, "xtalk.post: the queue is full (the stack is not collecting its messages)");
    }
    free(name);
    return JS_UNDEFINED;
}

/* ------------------------------------------------------------------ */
/* Timers: setTimeout, setInterval and their clears                     */
/* ------------------------------------------------------------------ */
static void timer_release(jsx_context *c, jsx_timer *timer)
{
    int i;
    JS_FreeValue(c->context, timer->function);
    for (i = 0; i < timer->argc; i++) JS_FreeValue(c->context, timer->argv[i]);
    free(timer->argv);
}

static int timer_find(jsx_context *c, int id)
{
    int i;
    for (i = 0; i < c->timer_count; i++)
        if (c->timers[i].id == id) return i;
    return -1;
}

static void timer_remove(jsx_context *c, int index)
{
    timer_release(c, &c->timers[index]);
    if (index < c->timer_count - 1)
        memmove(&c->timers[index], &c->timers[index + 1],
                (size_t)(c->timer_count - 1 - index) * sizeof(jsx_timer));
    c->timer_count--;
}

/* magic 0: setTimeout; 1: setInterval. */
static JSValue timer_set(JSContext *context, JSValueConst self, int argc, JSValueConst *argv, int magic)
{
    jsx_context *c = (jsx_context *)JS_GetContextOpaque(context);
    jsx_timer *timer;
    double delay = 0.0;
    int i, extra;
    (void)self;
    if (argc < 1 || !JS_IsFunction(context, argv[0]))
        return JS_ThrowTypeError(context, "%s needs a function", magic ? "setInterval" : "setTimeout");
    if (argc > 1 && JS_ToFloat64(context, &delay, argv[1]) < 0) return JS_EXCEPTION;
    if (!(delay >= 0.0)) delay = 0.0;               /* negative and NaN */
    if (delay > 2147483647.0) delay = 2147483647.0;
    if (magic && delay < 1.0) delay = 1.0;          /* an interval of 0 would never let a pump end */
    if (c->timer_count >= JSX_MAX_TIMERS)
        return JS_ThrowRangeError(context, "too many timers (%d are waiting)", JSX_MAX_TIMERS);
    if (c->timer_count == c->timer_room) {
        int room = c->timer_room ? c->timer_room * 2 : 16;
        jsx_timer *grown = (jsx_timer *)realloc(c->timers, (size_t)room * sizeof(jsx_timer));
        if (grown == NULL) return JS_ThrowInternalError(context, "out of memory");
        c->timers = grown;
        c->timer_room = room;
    }
    timer = &c->timers[c->timer_count];
    extra = argc > 2 ? argc - 2 : 0;
    timer->argv = NULL;
    if (extra > 0) {
        timer->argv = (JSValue *)malloc((size_t)extra * sizeof(JSValue));
        if (timer->argv == NULL) return JS_ThrowInternalError(context, "out of memory");
        for (i = 0; i < extra; i++) timer->argv[i] = JS_DupValue(context, argv[2 + i]);
    }
    timer->argc = extra;
    if (c->next_timer_id >= INT_MAX - 1) c->next_timer_id = 0;
    timer->id = ++c->next_timer_id;
    timer->due = now_ms() + delay;
    timer->interval = magic ? delay : -1.0;
    timer->function = JS_DupValue(context, argv[0]);
    c->timer_count++;
    return JS_NewInt32(context, timer->id);
}

static JSValue timer_clear(JSContext *context, JSValueConst self, int argc, JSValueConst *argv)
{
    jsx_context *c = (jsx_context *)JS_GetContextOpaque(context);
    int32_t id = 0;
    int index;
    (void)self;
    if (argc < 1 || !JS_IsNumber(argv[0])) return JS_UNDEFINED;
    if (JS_ToInt32(context, &id, argv[0]) < 0) return JS_EXCEPTION;
    index = timer_find(c, (int)id);
    if (index >= 0) timer_remove(c, index);
    /* An interval is out of the table while its own function runs. */
    else if (c->running_timer != 0 && c->running_timer == (int)id) c->running_cleared = 1;
    return JS_UNDEFINED;
}

/* ------------------------------------------------------------------ */
/* Modules: sources the stack registered, found by name                 */
/* ------------------------------------------------------------------ */
static JSModuleDef *module_loader(JSContext *context, const char *name, void *opaque)
{
    jsx_context *c = (jsx_context *)opaque;
    JSValue compiled;
    JSModuleDef *module;
    int i;
    for (i = 0; i < c->module_count; i++) {
        if (strcmp(c->modules[i].name, name) != 0) continue;
        compiled = JS_Eval(context, c->modules[i].source, c->modules[i].length, name,
                           JS_EVAL_TYPE_MODULE | JS_EVAL_FLAG_COMPILE_ONLY);
        if (JS_IsException(compiled)) return NULL;
        module = (JSModuleDef *)JS_VALUE_GET_PTR(compiled);
        JS_FreeValue(context, compiled);
        return module;
    }
    JS_ThrowReferenceError(context, "there is no module named '%s': add its source with jsModuleAdd first", name);
    return NULL;
}

/* ------------------------------------------------------------------ */
/* Promises rejected with nobody listening                              */
/* ------------------------------------------------------------------ */
static void rejection_tracker(JSContext *context, JSValueConst promise, JSValueConst reason,
                              bool handled, void *opaque)
{
    jsx_context *c = (jsx_context *)opaque;
    int i;
    if (handled) {
        for (i = 0; i < c->rejection_count; i++) {
            if (JS_VALUE_GET_PTR(c->rejections[i].promise) != JS_VALUE_GET_PTR(promise)) continue;
            JS_FreeValue(context, c->rejections[i].promise);
            JS_FreeValue(context, c->rejections[i].reason);
            c->rejections[i] = c->rejections[--c->rejection_count];
            return;
        }
        return;
    }
    if (c->rejection_count == c->rejection_room) {
        int room = c->rejection_room ? c->rejection_room * 2 : 8;
        jsx_rejection *grown;
        if (room > 1024) return;                    /* enough said */
        grown = (jsx_rejection *)realloc(c->rejections, (size_t)room * sizeof(jsx_rejection));
        if (grown == NULL) return;
        c->rejections = grown;
        c->rejection_room = room;
    }
    c->rejections[c->rejection_count].promise = JS_DupValue(context, promise);
    c->rejections[c->rejection_count].reason = JS_DupValue(context, reason);
    c->rejection_count++;
}

/* After the jobs have run: every promise still rejected and unheard becomes
 * an event, bar the one the caller is about to be told of (`reported`). */
static void rejections_flush(jsx_context *c, JSValueConst reported)
{
    int i;
    for (i = 0; i < c->rejection_count; i++) {
        jsx_rejection *r = &c->rejections[i];
        if (!JS_IsObject(reported) || JS_VALUE_GET_PTR(r->promise) != JS_VALUE_GET_PTR(reported)) {
            int length = 0;
            char *text = string_of(c, r->reason, &length);
            if (text == NULL) text = copy_bytes("", 0);
            if (!event_push(c, JSX_EVENT_REJECTION, "", text, length)) c->dropped += 1.0;
        }
        JS_FreeValue(c->context, r->promise);
        JS_FreeValue(c->context, r->reason);
    }
    c->rejection_count = 0;
}

/* ------------------------------------------------------------------ */
/* The result slot                                                      */
/* ------------------------------------------------------------------ */
static void result_clear(jsx_context *c)
{
    JS_FreeValue(c->context, c->result);
    JS_FreeValue(c->context, c->pending);
    c->result = JS_UNDEFINED;
    c->pending = JS_UNDEFINED;
    c->type = JSX_TYPE_UNDEFINED;
    c->failed = 0;
    free(c->text);
    free(c->json);
    free(c->stack);
    c->text = NULL;
    c->json = NULL;
    c->stack = NULL;
    c->text_length = 0;
    c->json_length = 0;
    c->text_ready = 0;
    c->json_ready = 0;
}

/* The slot takes `value` (owned) as an ordinary result. */
static void result_value(jsx_context *c, JSValue value)
{
    result_clear(c);
    c->result = value;
    c->type = type_of(c, value);
}

/* The slot takes `error` (owned) as what a script threw; the last error
 * becomes its message. Always answers 0, the call's own answer. */
static int result_error(jsx_context *c, JSValue error)
{
    JSValue stack;
    char *message;
    int length = 0;
    result_clear(c);
    if (JS_IsUncatchableError(error)) JS_ResetUncatchableError(c->context);
    c->type = JSX_TYPE_ERROR;
    c->failed = 1;
    if (c->timed_out) {
        /* The interrupt's own error says only "interrupted". */
        JS_FreeValue(c->context, error);
        c->timed_out = 0;
        set_error("the script was stopped: it ran past the time limit of %d ms (jsSetTimeLimit changes it)",
                  c->time_limit);
        c->text = copy_bytes(s_error, strlen(s_error));
        c->text_length = c->text != NULL ? (int)strlen(s_error) : 0;
        c->text_ready = 1;
        return 0;
    }
    c->result = error;
    /* The text now, while the deadline still stands: an error's toString
     * is a script's to write. */
    message = string_of(c, error, &length);
    if (message == NULL) {
        message = copy_bytes("an error with no text", 21);
        length = message != NULL ? 21 : 0;
    }
    c->text = message;
    c->text_length = length;
    c->text_ready = 1;
    if (message != NULL) set_error_text(message, (size_t)length); else set_error("out of memory");
    /* Out of memory: QuickJS throws an InternalError saying so, or null
     * when it could not make even that (enter() reads this). */
    if (message == NULL || JS_IsNull(error) || strstr(message, "out of memory") != NULL) c->starved = 1;
    if (JS_IsObject(error)) {
        stack = JS_GetPropertyStr(c->context, error, "stack");
        if (JS_IsException(stack)) {
            drop_exception(c);
        } else {
            if (JS_IsString(stack)) c->stack = string_of(c, stack, &length);
            JS_FreeValue(c->context, stack);
        }
    }
    return 0;
}

/* Run every job that is ready (promise reactions, module evaluation). */
static void run_jobs(jsx_context *c)
{
    JSContext *which = NULL;
    for (;;) {
        int ran = JS_ExecutePendingJob(c->runtime, &which);
        if (ran > 0) continue;
        if (ran < 0) {
            /* A job that threw: nothing is listening for it. */
            JSValue e = JS_GetException(c->context);
            int length = 0;
            char *text;
            int stopped = JS_IsUncatchableError(e);
            if (stopped) JS_ResetUncatchableError(c->context);
            text = string_of(c, e, &length);
            if (text == NULL) text = copy_bytes("", 0);
            if (!event_push(c, JSX_EVENT_REJECTION, "", text, length)) c->dropped += 1.0;
            JS_FreeValue(c->context, e);
            if (stopped) break;                     /* the time limit: leave the rest queued */
            continue;
        }
        break;
    }
}

/* Settle the slot from `value` (owned), which a script returned: a promise
 * that is done gives its value or its error, one still waiting is kept for
 * jsx_pump_timers to look at again. 1 for a value, 0 for an error. */
static int result_settle(jsx_context *c, JSValue value)
{
    JSPromiseStateEnum state;
    JSValue inner;
    if (!JS_IsPromise(value)) {
        rejections_flush(c, JS_UNDEFINED);
        result_value(c, value);
        return 1;
    }
    state = JS_PromiseState(c->context, value);
    if (state == JS_PROMISE_PENDING) {
        rejections_flush(c, JS_UNDEFINED);
        result_clear(c);
        c->pending = value;
        c->type = JSX_TYPE_PROMISE;
        return 1;
    }
    inner = JS_PromiseResult(c->context, value);
    if (state == JS_PROMISE_REJECTED) {
        /* The caller hears of it now: not an "unhandled rejection" too. */
        rejections_flush(c, value);
        JS_FreeValue(c->context, value);
        return result_error(c, inner);
    }
    rejections_flush(c, JS_UNDEFINED);
    JS_FreeValue(c->context, value);
    result_value(c, inner);
    return 1;
}

/* What every call that ran a script does with what came back. */
static int finish(jsx_context *c, JSValue value)
{
    int ok;
    if (JS_IsException(value)) {
        JSValue error = JS_GetException(c->context);
        ok = result_error(c, error);
        run_jobs(c);
        rejections_flush(c, JS_UNDEFINED);
        return ok;
    }
    run_jobs(c);
    return result_settle(c, value);
}

/* ------------------------------------------------------------------ */
/* The library                                                          */
/* ------------------------------------------------------------------ */
JSX_API int jsx_abi_version(void)
{
    return JSX_ABI_VERSION;
}

JSX_API const char *jsx_library_version(void)
{
    snprintf(s_text, sizeof s_text, "jsxt ABI %d; QuickJS-ng %s", JSX_ABI_VERSION, JS_GetVersion());
    return s_text;
}

JSX_API const char *jsx_last_error(void)
{
    return s_error;
}

/* The length of one of this file's own C strings, for the binding's copy. */
JSX_API int jsx_text_length(const char *text)
{
    size_t n;
    if (text == NULL) return 0;
    n = strlen(text);
    return n > (size_t)INT_MAX ? INT_MAX : (int)n;
}

/* ------------------------------------------------------------------ */
/* Contexts                                                             */
/* ------------------------------------------------------------------ */
static void context_destroy(jsx_context *c)
{
    int i;
    jsx_event *event;
    if (c->context != NULL) {
        result_clear(c);
        while (c->timer_count > 0) timer_remove(c, c->timer_count - 1);
        for (i = 0; i < c->rejection_count; i++) {
            JS_FreeValue(c->context, c->rejections[i].promise);
            JS_FreeValue(c->context, c->rejections[i].reason);
        }
        c->rejection_count = 0;
        for (i = 0; i < 3; i++) {
            JS_FreeValue(c->context, c->view_getters[i]);
            c->view_getters[i] = JS_UNDEFINED;
        }
        /* Collect what is unreachable WHILE the context is alive. Left to
         * JS_FreeRuntime's own collection, QuickJS-ng 0.18.0 frees a
         * context's modules before the functions that still hold one: a
         * module stopped at a top-level await that never settles, reached
         * by import(), was a use-after-free at close (found by
         * tests/fuzz_test.c, kept as a case in tests/smoke_test.c). */
        JS_RunGC(c->runtime);
        JS_FreeContext(c->context);
    }
    if (c->runtime != NULL) JS_FreeRuntime(c->runtime);
    free(c->timers);
    free(c->rejections);
    for (i = 0; i < c->module_count; i++) {
        free(c->modules[i].name);
        free(c->modules[i].source);
    }
    free(c->modules);
    for (event = c->first; event != NULL;) {
        jsx_event *next = event->next;
        event_free(event);
        event = next;
    }
    event_free(c->current);
    c->runtime = NULL;
    c->context = NULL;
    c->timers = NULL;
    c->rejections = NULL;
    c->modules = NULL;
    c->first = NULL;
    c->last = NULL;
    c->current = NULL;
    c->used = 0;
}

/* DataView.prototype's getters for buffer, byteOffset and byteLength, kept
 * for result_bytes_find. Taken here, before any script has run, so they are
 * the engine's own. 1, or 0. */
static int context_view_getters(jsx_context *c)
{
    static const char *const k_names[3] = { "buffer", "byteOffset", "byteLength" };
    JSContext *x = c->context;
    JSValue global = JS_GetGlobalObject(x);
    JSValue view = JS_GetPropertyStr(x, global, "DataView");
    JSValue prototype = JS_IsException(view) ? JS_EXCEPTION : JS_GetPropertyStr(x, view, "prototype");
    int i, ok = !JS_IsException(prototype);
    for (i = 0; i < 3 && ok; i++) {
        JSPropertyDescriptor found;
        JSAtom atom = JS_NewAtom(x, k_names[i]);
        if (atom == JS_ATOM_NULL || JS_GetOwnProperty(x, &found, prototype, atom) <= 0) {
            ok = 0;
        } else {
            if (JS_IsFunction(x, found.getter)) c->view_getters[i] = JS_DupValue(x, found.getter); else ok = 0;
            JS_FreeValue(x, found.value);
            JS_FreeValue(x, found.getter);
            JS_FreeValue(x, found.setter);
        }
        if (atom != JS_ATOM_NULL) JS_FreeAtom(x, atom);
    }
    JS_FreeValue(x, prototype);
    JS_FreeValue(x, view);
    JS_FreeValue(x, global);
    if (!ok) drop_exception(c);
    return ok;
}

/* The globals a context starts with beyond the language's own: console,
 * the timers, and xtalk.post. 1, or 0. */
static int context_globals(jsx_context *c)
{
    static const struct { const char *name; int kind; } k_console[] = {
        { "log", JSX_EVENT_LOG }, { "info", JSX_EVENT_INFO }, { "warn", JSX_EVENT_WARN },
        { "error", JSX_EVENT_ERROR }, { "debug", JSX_EVENT_DEBUG }, { "trace", JSX_EVENT_DEBUG },
    };
    JSContext *x = c->context;
    JSValue global = JS_GetGlobalObject(x);
    JSValue console = JS_NewObject(x);
    JSValue xtalk = JS_NewObject(x);
    int ok = 1;
    size_t i;
    for (i = 0; i < sizeof k_console / sizeof k_console[0]; i++)
        if (JS_SetPropertyStr(x, console, k_console[i].name,
                              JS_NewCFunctionMagic(x, console_line, k_console[i].name, 1,
                                                   JS_CFUNC_generic_magic, k_console[i].kind)) < 0) ok = 0;
    if (JS_SetPropertyStr(x, xtalk, "post", JS_NewCFunction(x, xtalk_post, "post", 2)) < 0) ok = 0;
    if (JS_SetPropertyStr(x, global, "console", console) < 0) ok = 0;
    if (JS_SetPropertyStr(x, global, "xtalk", xtalk) < 0) ok = 0;
    if (JS_SetPropertyStr(x, global, "setTimeout",
                          JS_NewCFunctionMagic(x, timer_set, "setTimeout", 2, JS_CFUNC_generic_magic, 0)) < 0) ok = 0;
    if (JS_SetPropertyStr(x, global, "setInterval",
                          JS_NewCFunctionMagic(x, timer_set, "setInterval", 2, JS_CFUNC_generic_magic, 1)) < 0) ok = 0;
    if (JS_SetPropertyStr(x, global, "clearTimeout", JS_NewCFunction(x, timer_clear, "clearTimeout", 1)) < 0) ok = 0;
    if (JS_SetPropertyStr(x, global, "clearInterval", JS_NewCFunction(x, timer_clear, "clearInterval", 1)) < 0) ok = 0;
    JS_FreeValue(x, global);
    if (!ok) drop_exception(c);
    return ok;
}

/* A new JavaScript context: its own world, with the default limits.
 * Returns a handle, or 0. */
JSX_API int jsx_context_create(void)
{
    jsx_context *c = NULL;
    int slot;
    clear_error();
    for (slot = 0; slot < JSX_MAX_HANDLES; slot++)
        if (!s_contexts[slot].used) {
            c = &s_contexts[slot];
            break;
        }
    if (c == NULL) {
        set_error("too many JavaScript contexts are open (%d); close one with jsContextClose", JSX_MAX_HANDLES);
        return 0;
    }
    memset(c, 0, sizeof *c);
    c->result = JS_UNDEFINED;
    c->pending = JS_UNDEFINED;
    c->view_getters[0] = c->view_getters[1] = c->view_getters[2] = JS_UNDEFINED;
    c->runtime = JS_NewRuntime();
    if (c->runtime != NULL) c->context = JS_NewContext(c->runtime);
    if (c->context == NULL) {
        context_destroy(c);
        set_error("out of memory for a JavaScript context");
        return 0;
    }
    c->time_limit = JSX_DEFAULT_TIME_LIMIT_MS;
    c->stack_limit = JSX_DEFAULT_STACK_LIMIT;
    c->memory_limit = (size_t)JSX_DEFAULT_MEMORY_LIMIT;
    JS_SetMemoryLimit(c->runtime, c->memory_limit);
    JS_SetMaxStackSize(c->runtime, (size_t)c->stack_limit);
    JS_SetContextOpaque(c->context, c);
    JS_SetInterruptHandler(c->runtime, interrupt_handler, c);
    JS_SetModuleLoaderFunc(c->runtime, NULL, module_loader, c);
    JS_SetHostPromiseRejectionTracker(c->runtime, rejection_tracker, c);
    /* Atomics.wait would park the engine's only thread. */
    JS_SetCanBlock(c->runtime, false);
    if (!context_view_getters(c) || !context_globals(c)) {
        context_destroy(c);
        set_error("out of memory for a JavaScript context");
        return 0;
    }
    /* Never 0, never past 2^23 - 1 (the handle stays a positive int). */
    s_last_generation = s_last_generation >= 0x7FFFFF ? 1 : s_last_generation + 1;
    c->generation = s_last_generation;
    c->used = 1;
    return handle_of(slot, c->generation);
}

/* Close a context and free everything in it. A stale or 0 handle does
 * nothing. Not while the context is running a script (it never is, from a
 * stack: the script would have to call back into the stack to get here). */
JSX_API void jsx_context_close(int handle)
{
    jsx_context *c = context_of(handle);
    if (c == NULL || c->depth > 0) return;
    context_destroy(c);
}

JSX_API int jsx_context_is_valid(int handle)
{
    return context_of(handle) != NULL ? 1 : 0;
}

JSX_API int jsx_context_open_count(void)
{
    int slot, count = 0;
    for (slot = 0; slot < JSX_MAX_HANDLES; slot++)
        if (s_contexts[slot].used) count++;
    return count;
}

/* The longest one call into the context may run, in ms; 0 for no limit. */
JSX_API int jsx_set_time_limit(int handle, int milliseconds)
{
    jsx_context *c;
    clear_error();
    c = context_or_error(handle);
    if (c == NULL) return 0;
    if (milliseconds < 0) {
        set_error("a time limit cannot be negative (0 means no limit)");
        return 0;
    }
    c->time_limit = milliseconds;
    return 1;
}

JSX_API int jsx_time_limit(int handle)
{
    jsx_context *c = context_of(handle);
    return c != NULL ? c->time_limit : 0;
}

/* The most memory the context may hold, in bytes; 0 for no limit. A double,
 * because the binding has no 64-bit integer. */
JSX_API int jsx_set_memory_limit(int handle, double bytes)
{
    jsx_context *c;
    clear_error();
    c = context_or_error(handle);
    if (c == NULL) return 0;
    if (!(bytes >= 0.0) || bytes > 9007199254740992.0) {
        set_error("a memory limit must be 0 (no limit) or a number of bytes");
        return 0;
    }
    if (bytes > (double)(SIZE_MAX / 2)) bytes = 0.0;    /* more than this program can address */
    /* QuickJS reads 0 as "no limit". */
    c->memory_limit = (size_t)bytes;
    if (!c->allowance) JS_SetMemoryLimit(c->runtime, c->memory_limit);
    return 1;
}

/* How deep a script may recurse, as bytes of stack. */
JSX_API int jsx_set_stack_limit(int handle, int bytes)
{
    jsx_context *c;
    clear_error();
    c = context_or_error(handle);
    if (c == NULL) return 0;
    if (bytes < JSX_MIN_STACK_LIMIT || bytes > JSX_MAX_STACK_LIMIT) {
        set_error("a stack limit must be %d to %d bytes", JSX_MIN_STACK_LIMIT, JSX_MAX_STACK_LIMIT);
        return 0;
    }
    c->stack_limit = bytes;
    JS_SetMaxStackSize(c->runtime, (size_t)bytes);
    return 1;
}

/* Bytes the context holds now. */
JSX_API double jsx_memory_used(int handle)
{
    jsx_context *c = context_of(handle);
    JSMemoryUsage usage;
    if (c == NULL) return 0.0;
    JS_ComputeMemoryUsage(c->runtime, &usage);
    return (double)usage.malloc_size;
}

JSX_API void jsx_collect_garbage(int handle)
{
    jsx_context *c = context_of(handle);
    if (c != NULL && c->depth == 0) JS_RunGC(c->runtime);
}

/* ------------------------------------------------------------------ */
/* Running a script                                                     */
/* ------------------------------------------------------------------ */

/* Evaluate `length` bytes of UTF-8 source. `name` is what an error's stack
 * calls it. flags: 1 the source is a module (it may import and export),
 * 2 strict mode. Returns 1 with the value in the result slot, or 0 with the
 * error there and in jsx_last_error(). */
JSX_API int jsx_eval_code(int handle, const char *code, int length, const char *name, int flags)
{
    jsx_context *c;
    char *source;
    JSValue value;
    int eval_flags, ok;
    clear_error();
    c = context_or_error(handle);
    if (c == NULL) return 0;
    if (!buffer_ok(code, length, "the script")) return 0;
    if (flags < 0 || flags > 3) {
        set_error("unknown evaluation flags (%d)", flags);
        return 0;
    }
    if (name == NULL || name[0] == '\0') name = "<script>";
    if (strlen(name) > JSX_MAX_NAME) {
        set_error("the script's name is longer than %d bytes", JSX_MAX_NAME);
        return 0;
    }
    /* QuickJS needs a NUL after the source. */
    source = copy_bytes(code, (size_t)length);
    if (source == NULL) {
        set_error("out of memory for the script");
        return 0;
    }
    eval_flags = (flags & 1) ? JS_EVAL_TYPE_MODULE : JS_EVAL_TYPE_GLOBAL;
    if (flags & 2) eval_flags |= JS_EVAL_FLAG_STRICT;
    enter(c);
    value = JS_Eval(c->context, source, (size_t)length, name, eval_flags);
    free(source);
    ok = finish(c, value);
    leave(c);
    return ok;
}

/* The value at a dotted path from the global object ("JSON.parse"), with
 * the object it was read from in *self (both owned by the caller). An
 * exception value when a step fails; the error is then pending. */
static JSValue path_get(jsx_context *c, const char *path, JSValue *self)
{
    JSValue object = JS_GetGlobalObject(c->context);
    JSValue value = JS_DupValue(c->context, object);
    const char *at = path;
    char part[JSX_MAX_NAME + 1];
    *self = JS_UNDEFINED;
    for (;;) {
        const char *dot = strchr(at, '.');
        size_t n = dot != NULL ? (size_t)(dot - at) : strlen(at);
        JSValue next;
        if (n == 0) {
            JS_FreeValue(c->context, object);
            JS_FreeValue(c->context, value);
            return JS_ThrowSyntaxError(c->context, "'%s' is not a name or a dotted path of names", path);
        }
        memcpy(part, at, n);
        part[n] = '\0';
        if (JS_IsUndefined(value) || JS_IsNull(value)) {
            JS_FreeValue(c->context, object);
            JS_FreeValue(c->context, value);
            return JS_ThrowTypeError(c->context, "cannot read '%s' of '%s': there is nothing before it", part, path);
        }
        next = JS_GetPropertyStr(c->context, value, part);
        JS_FreeValue(c->context, object);
        object = value;
        value = next;
        if (JS_IsException(value)) {
            JS_FreeValue(c->context, object);
            return value;
        }
        if (dot == NULL) break;
        at = dot + 1;
    }
    *self = object;
    return value;
}

/* Read a global, or a dotted path from one, into the result slot. */
JSX_API int jsx_get_global(int handle, const char *path)
{
    jsx_context *c;
    JSValue self, value;
    int ok;
    clear_error();
    c = context_or_error(handle);
    if (c == NULL) return 0;
    if (!name_ok(path, "the name")) return 0;
    enter(c);
    value = path_get(c, path, &self);
    JS_FreeValue(c->context, self);
    if (JS_IsException(value)) {
        ok = finish(c, value);
    } else {
        /* A promise read from a global is the promise itself, not what it
         * settles to: reading must not wait. */
        run_jobs(c);
        rejections_flush(c, JS_UNDEFINED);
        result_value(c, value);
        ok = 1;
    }
    leave(c);
    return ok;
}

/* Call the function at a dotted path with the arguments in a JSON array
 * ("[1, \"two\"]"; empty for none). The result as jsx_eval_code leaves it. */
JSX_API int jsx_call_function(int handle, const char *path, const char *arguments, int length)
{
    jsx_context *c;
    JSValue self, function, list, value;
    JSValue *argv = NULL;
    char *json;
    int64_t count = 0;
    int i, argc = 0, ok;
    clear_error();
    c = context_or_error(handle);
    if (c == NULL) return 0;
    if (!name_ok(path, "the function's name")) return 0;
    if (!buffer_ok(arguments, length, "the arguments")) return 0;
    enter(c);
    list = JS_UNDEFINED;
    if (length > 0) {
        json = copy_bytes(arguments, (size_t)length);
        if (json == NULL) {
            leave(c);
            set_error("out of memory for the arguments");
            return 0;
        }
        list = JS_ParseJSON(c->context, json, (size_t)length, "<arguments>");
        free(json);
        if (JS_IsException(list)) {
            ok = finish(c, list);
            leave(c);
            return ok;
        }
        if (!JS_IsArray(list) || JS_GetLength(c->context, list, &count) < 0 || count > 65535) {
            JS_FreeValue(c->context, list);
            ok = finish(c, JS_ThrowTypeError(c->context,
                        "the arguments must be a JSON array of at most 65535 values, such as [1, \"two\"]"));
            leave(c);
            return ok;
        }
        argc = (int)count;
    }
    function = path_get(c, path, &self);
    if (!JS_IsException(function) && !JS_IsFunction(c->context, function)) {
        JS_FreeValue(c->context, function);
        JS_FreeValue(c->context, self);
        self = JS_UNDEFINED;
        function = JS_ThrowTypeError(c->context, "'%s' is not a function", path);
    }
    if (JS_IsException(function)) {
        JS_FreeValue(c->context, list);
        ok = finish(c, function);
        leave(c);
        return ok;
    }
    if (argc > 0) {
        argv = (JSValue *)malloc((size_t)argc * sizeof(JSValue));
        if (argv == NULL) {
            JS_FreeValue(c->context, list);
            JS_FreeValue(c->context, function);
            JS_FreeValue(c->context, self);
            ok = finish(c, JS_ThrowInternalError(c->context, "out of memory"));
            leave(c);
            return ok;
        }
        for (i = 0; i < argc; i++) argv[i] = JS_GetPropertyUint32(c->context, list, (uint32_t)i);
    }
    value = JS_Call(c->context, function, self, argc, argv);
    for (i = 0; i < argc; i++) JS_FreeValue(c->context, argv[i]);
    free(argv);
    JS_FreeValue(c->context, list);
    JS_FreeValue(c->context, function);
    JS_FreeValue(c->context, self);
    ok = finish(c, value);
    leave(c);
    return ok;
}

/* ------------------------------------------------------------------ */
/* Reading the result slot                                              */
/* ------------------------------------------------------------------ */
JSX_API int jsx_result_type(int handle)
{
    jsx_context *c = context_of(handle);
    return c != NULL ? c->type : JSX_TYPE_UNDEFINED;
}

/* 1 when the slot holds what a script threw (or a refusal such as the time
 * limit), 0 when it holds a value: an Error a script RETURNED is a value of
 * type error, and this is what tells the two apart. */
JSX_API int jsx_result_failed(int handle)
{
    jsx_context *c = context_of(handle);
    return c != NULL ? c->failed : 0;
}

static void result_text_make(jsx_context *c)
{
    if (c->text_ready) return;
    c->text_ready = 1;
    c->text_length = 0;
    free(c->text);
    enter(c);
    c->text = text_of(c, c->result, &c->text_length);
    leave(c);
}

/* The result as text (see text_of). Valid until the context's next call. */
JSX_API const char *jsx_result_text(int handle)
{
    jsx_context *c = context_of(handle);
    if (c == NULL) return "";
    result_text_make(c);
    return c->text != NULL ? c->text : "";
}

JSX_API int jsx_result_text_length(int handle)
{
    jsx_context *c = context_of(handle);
    if (c == NULL) return 0;
    result_text_make(c);
    return c->text != NULL ? c->text_length : 0;
}

static void result_json_make(jsx_context *c)
{
    if (c->json_ready) return;
    c->json_ready = 1;
    c->json_length = 0;
    free(c->json);
    c->json = NULL;
    if (c->type == JSX_TYPE_PROMISE) return;
    enter(c);
    c->json = json_of(c, c->result, &c->json_length);
    leave(c);
}

/* The result as JSON text; empty when it has none (undefined, a function,
 * a value JSON cannot hold). */
JSX_API const char *jsx_result_json(int handle)
{
    jsx_context *c = context_of(handle);
    if (c == NULL) return "";
    result_json_make(c);
    return c->json != NULL ? c->json : "";
}

JSX_API int jsx_result_json_length(int handle)
{
    jsx_context *c = context_of(handle);
    if (c == NULL) return 0;
    result_json_make(c);
    return c->json != NULL ? c->json_length : 0;
}

/* The bytes of a result that is an ArrayBuffer, a typed array or a
 * DataView, and how many. A pointer into the context's own memory: copied
 * by the binding at once, valid until the context's next call. */
static uint8_t *result_bytes_find(jsx_context *c, size_t *length)
{
    uint8_t *bytes;
    JSValue buffer;
    size_t offset = 0, size = 0, each = 0, whole = 0;
    *length = 0;
    if (c->type != JSX_TYPE_BYTES) return NULL;
    if (JS_IsArrayBuffer(c->result)) {
        bytes = JS_GetArrayBuffer(c->context, &size, c->result);
        if (bytes == NULL) {
            drop_exception(c);
            return NULL;
        }
        *length = size;
        return bytes;
    }
    /* A typed array or a DataView: its window on its buffer. */
    if (JS_GetTypedArrayType(c->result) >= 0) {
        buffer = JS_GetTypedArrayBuffer(c->context, c->result, &offset, &size, &each);
    } else {
        /* A DataView. QuickJS has no C call for its window, and READING its
         * properties is a script's to answer: a view with its own `buffer`
         * getter handed back an ArrayBuffer made on the spot, freed before
         * the binding copied from it (a read of freed memory), and one
         * whose `byteLength` lied was read past its end. So the window is
         * asked of DataView.prototype's OWN getters, taken when the context
         * was made: they are native code, they read the view's internal
         * slots, and no script can stand in for them. */
        JSValue v;
        double number = 0.0;
        buffer = JS_Call(c->context, c->view_getters[0], c->result, 0, NULL);
        v = JS_Call(c->context, c->view_getters[1], c->result, 0, NULL);
        if (!JS_IsException(v) && JS_ToFloat64(c->context, &number, v) == 0 && number >= 0.0) offset = (size_t)number;
        JS_FreeValue(c->context, v);
        v = JS_Call(c->context, c->view_getters[2], c->result, 0, NULL);
        if (!JS_IsException(v) && JS_ToFloat64(c->context, &number, v) == 0 && number >= 0.0) size = (size_t)number;
        JS_FreeValue(c->context, v);
        if (JS_HasException(c->context)) {
            drop_exception(c);
            JS_FreeValue(c->context, buffer);
            return NULL;
        }
    }
    if (JS_IsException(buffer)) {
        drop_exception(c);
        return NULL;
    }
    bytes = JS_GetArrayBuffer(c->context, &whole, buffer);
    /* The view keeps its buffer alive, so the pointer outlives this. */
    JS_FreeValue(c->context, buffer);
    if (bytes == NULL) {
        drop_exception(c);
        return NULL;
    }
    if (offset > whole || size > whole - offset) return NULL;
    *length = size;
    return bytes + offset;
}

JSX_API const uint8_t *jsx_result_bytes(int handle)
{
    jsx_context *c = context_of(handle);
    size_t length = 0;
    const uint8_t *bytes;
    if (c == NULL) return (const uint8_t *)"";
    bytes = result_bytes_find(c, &length);
    return bytes != NULL && length > 0 ? bytes : (const uint8_t *)"";
}

JSX_API int jsx_result_bytes_length(int handle)
{
    jsx_context *c = context_of(handle);
    size_t length = 0;
    if (c == NULL) return 0;
    if (result_bytes_find(c, &length) == NULL) return 0;
    return length > (size_t)INT_MAX ? INT_MAX : (int)length;
}

/* The stack of the error in the result slot (where it was thrown), or "". */
JSX_API const char *jsx_error_stack(int handle)
{
    jsx_context *c = context_of(handle);
    if (c == NULL || c->stack == NULL) return "";
    return c->stack;
}

/* ------------------------------------------------------------------ */
/* Setting globals                                                      */
/* ------------------------------------------------------------------ */

/* globalThis[name] = value (owned). 1, or 0 with the error set. */
static int global_set(jsx_context *c, const char *name, JSValue value)
{
    JSValue global;
    int status;
    if (JS_IsException(value)) {
        JSValue e = JS_GetException(c->context);
        int length = 0;
        char *text;
        if (JS_IsUncatchableError(e)) JS_ResetUncatchableError(c->context);
        text = string_of(c, e, &length);
        if (text != NULL) set_error_text(text, (size_t)length); else set_error("the value could not be made");
        free(text);
        JS_FreeValue(c->context, e);
        return 0;
    }
    global = JS_GetGlobalObject(c->context);
    status = JS_SetPropertyStr(c->context, global, name, value);
    JS_FreeValue(c->context, global);
    if (status < 0) {
        drop_exception(c);
        set_error("the global '%s' could not be set", name);
        return 0;
    }
    return 1;
}

JSX_API int jsx_set_global_text(int handle, const char *name, const char *text, int length)
{
    jsx_context *c;
    int ok;
    clear_error();
    c = context_or_error(handle);
    if (c == NULL) return 0;
    if (!name_ok(name, "the name") || !buffer_ok(text, length, "the text")) return 0;
    enter(c);
    ok = global_set(c, name, JS_NewStringLen(c->context, length > 0 ? text : "", (size_t)length));
    leave(c);
    return ok;
}

JSX_API int jsx_set_global_number(int handle, const char *name, double number)
{
    jsx_context *c;
    int ok;
    clear_error();
    c = context_or_error(handle);
    if (c == NULL) return 0;
    if (!name_ok(name, "the name")) return 0;
    enter(c);
    ok = global_set(c, name, JS_NewFloat64(c->context, number));
    leave(c);
    return ok;
}

JSX_API int jsx_set_global_boolean(int handle, const char *name, int flag)
{
    jsx_context *c;
    int ok;
    clear_error();
    c = context_or_error(handle);
    if (c == NULL) return 0;
    if (!name_ok(name, "the name")) return 0;
    enter(c);
    ok = global_set(c, name, JS_NewBool(c->context, flag != 0));
    leave(c);
    return ok;
}

/* The global becomes what the JSON text says: an object, an array, a
 * string, a number, true, false or null. */
JSX_API int jsx_set_global_json(int handle, const char *name, const char *json, int length)
{
    jsx_context *c;
    char *copy;
    int ok;
    clear_error();
    c = context_or_error(handle);
    if (c == NULL) return 0;
    if (!name_ok(name, "the name") || !buffer_ok(json, length, "the JSON")) return 0;
    copy = copy_bytes(json, (size_t)length);
    if (copy == NULL) {
        set_error("out of memory for the JSON");
        return 0;
    }
    enter(c);
    ok = global_set(c, name, JS_ParseJSON(c->context, copy, (size_t)length, "<json>"));
    leave(c);
    free(copy);
    return ok;
}

/* The global becomes a Uint8Array holding a copy of the bytes. */
JSX_API int jsx_set_global_bytes(int handle, const char *name, const uint8_t *bytes, int length)
{
    jsx_context *c;
    int ok;
    clear_error();
    c = context_or_error(handle);
    if (c == NULL) return 0;
    if (!name_ok(name, "the name") || !buffer_ok(bytes, length, "the data")) return 0;
    enter(c);
    ok = global_set(c, name, JS_NewUint8ArrayCopy(c->context, length > 0 ? bytes : (const uint8_t *)"", (size_t)length));
    leave(c);
    return ok;
}

/* ------------------------------------------------------------------ */
/* Modules                                                              */
/* ------------------------------------------------------------------ */

/* Register a module's source under a name, for `import ... from "name"` in
 * a script evaluated as a module (or import("name") anywhere). Nothing is
 * compiled until something imports it. */
JSX_API int jsx_module_add(int handle, const char *name, const char *source, int length)
{
    jsx_context *c;
    jsx_module *module;
    int i;
    clear_error();
    c = context_or_error(handle);
    if (c == NULL) return 0;
    if (!name_ok(name, "the module's name") || !buffer_ok(source, length, "the module's source")) return 0;
    for (i = 0; i < c->module_count; i++)
        if (strcmp(c->modules[i].name, name) == 0) {
            set_error("a module named '%s' was already added to this context (a module is read once; use a new context to replace it)", name);
            return 0;
        }
    if (c->module_count >= JSX_MAX_MODULES) {
        set_error("too many modules (%d)", JSX_MAX_MODULES);
        return 0;
    }
    if (c->module_count == c->module_room) {
        int room = c->module_room ? c->module_room * 2 : 8;
        jsx_module *grown = (jsx_module *)realloc(c->modules, (size_t)room * sizeof(jsx_module));
        if (grown == NULL) {
            set_error("out of memory for the module");
            return 0;
        }
        c->modules = grown;
        c->module_room = room;
    }
    module = &c->modules[c->module_count];
    module->name = copy_bytes(name, strlen(name));
    module->source = copy_bytes(source, (size_t)length);
    module->length = (size_t)length;
    if (module->name == NULL || module->source == NULL) {
        free(module->name);
        free(module->source);
        set_error("out of memory for the module");
        return 0;
    }
    c->module_count++;
    return 1;
}

JSX_API int jsx_module_count(int handle)
{
    jsx_context *c = context_of(handle);
    return c != NULL ? c->module_count : 0;
}

/* ------------------------------------------------------------------ */
/* The pump: timers that are due, and a promise still waiting           */
/* ------------------------------------------------------------------ */

/* Run every timer that is due now, then every job that is ready. If the
 * result slot holds a promise that was waiting and is now settled, the slot
 * takes its value or its error. Returns how many timers are still waiting
 * (so 0, with no promise pending, means there is nothing left to pump
 * for), or -1 for a handle that is not open. */
JSX_API int jsx_pump_timers(int handle)
{
    jsx_context *c = context_of(handle);
    double now;
    int budget;
    if (c == NULL) return -1;
    if (c->depth > 0) return c->timer_count;
    enter(c);
    now = now_ms();
    /* At most as many runs as timers waiting when the pump began: a timer
     * that sets a timer of 0 ms runs on the NEXT pump, so a pump ends. */
    budget = c->timer_count;
    while (budget-- > 0 && !c->timed_out) {
        int i, best = -1;
        jsx_timer timer;
        JSValue value;
        for (i = 0; i < c->timer_count; i++)
            if (c->timers[i].due <= now && (best < 0 || c->timers[i].due < c->timers[best].due)) best = i;
        if (best < 0) break;
        /* Out of the table before it runs: it may clear itself, or set
         * others (which moves the table). */
        timer = c->timers[best];
        if (best < c->timer_count - 1)
            memmove(&c->timers[best], &c->timers[best + 1],
                    (size_t)(c->timer_count - 1 - best) * sizeof(jsx_timer));
        c->timer_count--;
        c->running_timer = timer.id;
        c->running_cleared = 0;
        value = JS_Call(c->context, timer.function, JS_UNDEFINED, timer.argc, timer.argv);
        c->running_timer = 0;
        if (JS_IsException(value)) {
            /* Nobody called this function: its error is an event. */
            JSValue e = JS_GetException(c->context);
            int length = 0;
            char *text;
            if (JS_IsUncatchableError(e)) JS_ResetUncatchableError(c->context);
            if (c->timed_out) {
                char line[160];
                snprintf(line, sizeof line, "a timer was stopped: it ran past the time limit of %d ms", c->time_limit);
                text = copy_bytes(line, strlen(line));
                length = (int)strlen(line);
            } else {
                text = string_of(c, e, &length);
                if (text == NULL) text = copy_bytes("", 0);
            }
            if (!event_push(c, JSX_EVENT_REJECTION, "", text, length)) c->dropped += 1.0;
            JS_FreeValue(c->context, e);
        }
        JS_FreeValue(c->context, value);
        /* An interval goes back in, unless its own run cleared it. */
        if (timer.interval >= 0.0 && !c->timed_out && c->timer_count < JSX_MAX_TIMERS
            && !c->running_cleared) {
            if (c->timer_count == c->timer_room) {
                int room = c->timer_room ? c->timer_room * 2 : 16;
                jsx_timer *grown = (jsx_timer *)realloc(c->timers, (size_t)room * sizeof(jsx_timer));
                if (grown != NULL) {
                    c->timers = grown;
                    c->timer_room = room;
                }
            }
            if (c->timer_count < c->timer_room) {
                timer.due = now_ms() + timer.interval;
                c->timers[c->timer_count++] = timer;
                run_jobs(c);
                continue;
            }
        }
        timer_release(c, &timer);
        run_jobs(c);
    }
    run_jobs(c);
    if (c->type == JSX_TYPE_PROMISE && JS_IsPromise(c->pending)
        && JS_PromiseState(c->context, c->pending) != JS_PROMISE_PENDING) {
        JSValue promise = c->pending;
        c->pending = JS_UNDEFINED;
        result_settle(c, promise);
    } else {
        rejections_flush(c, JS_UNDEFINED);
    }
    c->timed_out = 0;
    leave(c);
    return c->timer_count;
}

JSX_API int jsx_timer_count(int handle)
{
    jsx_context *c = context_of(handle);
    return c != NULL ? c->timer_count : 0;
}

/* Milliseconds until the next timer is due (0 when one is due now), or -1
 * when none is waiting: how long a stack can wait before its next pump. */
JSX_API int jsx_timer_delay(int handle)
{
    jsx_context *c = context_of(handle);
    double now, soonest = -1.0;
    int i;
    if (c == NULL || c->timer_count == 0) return -1;
    now = now_ms();
    for (i = 0; i < c->timer_count; i++)
        if (soonest < 0.0 || c->timers[i].due < soonest) soonest = c->timers[i].due;
    if (soonest <= now) return 0;
    if (soonest - now >= 2147483647.0) return INT_MAX;
    /* Rounded UP: a stack that waits this long finds the timer due. */
    i = (int)(soonest - now);
    return (double)i < soonest - now ? i + 1 : i;
}

/* 1 while the result slot holds a promise that has not settled. */
JSX_API int jsx_promise_pending(int handle)
{
    jsx_context *c = context_of(handle);
    return c != NULL && c->type == JSX_TYPE_PROMISE ? 1 : 0;
}

/* ------------------------------------------------------------------ */
/* Events                                                               */
/* ------------------------------------------------------------------ */
JSX_API int jsx_event_count(int handle)
{
    jsx_context *c = context_of(handle);
    return c != NULL ? c->event_count : 0;
}

/* Take the oldest event: 1 with it in the event slot (read by the four
 * getters below), 0 when there is none. */
JSX_API int jsx_event_next(int handle)
{
    jsx_context *c = context_of(handle);
    jsx_event *event;
    if (c == NULL) return 0;
    event_free(c->current);
    c->current = NULL;
    event = c->first;
    if (event == NULL) return 0;
    c->first = event->next;
    if (c->first == NULL) c->last = NULL;
    c->event_count--;
    c->event_bytes -= (size_t)event->length + strlen(event->name) + sizeof(jsx_event);
    event->next = NULL;
    c->current = event;
    return 1;
}

JSX_API int jsx_event_kind(int handle)
{
    jsx_context *c = context_of(handle);
    return c != NULL && c->current != NULL ? c->current->kind : JSX_EVENT_NONE;
}

JSX_API const char *jsx_event_name(int handle)
{
    jsx_context *c = context_of(handle);
    return c != NULL && c->current != NULL ? c->current->name : "";
}

JSX_API const char *jsx_event_text(int handle)
{
    jsx_context *c = context_of(handle);
    return c != NULL && c->current != NULL ? c->current->text : "";
}

JSX_API int jsx_event_text_length(int handle)
{
    jsx_context *c = context_of(handle);
    return c != NULL && c->current != NULL ? c->current->length : 0;
}

/* Console lines and rejections lost because the queue was full. */
JSX_API double jsx_event_dropped(int handle)
{
    jsx_context *c = context_of(handle);
    return c != NULL ? c->dropped : 0.0;
}
