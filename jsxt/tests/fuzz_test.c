/*
 * fuzz_test.c - random scripts and random calls against the jsxt shim.
 *
 * Not a search for bugs in QuickJS (its own project fuzzes it): a search for
 * bugs in what this member adds around it. Each round opens contexts and
 * makes random calls on them, in any order, with scripts glued from
 * fragments (valid, damaged, endless, throwing, timer- and promise-making),
 * random bytes as source, JSON and arguments, wrong lengths, dead handles,
 * and contexts closed with work still in them. The time and memory limits
 * are set low, so the endless fragments end. Under ASan/UBSan (CI) the run
 * must end with no bad read, no overflow and no leak; anywhere, it must end.
 *
 *   jsxt_fuzz            three fixed seeds (what ctest runs)
 *   jsxt_fuzz SEED       one seed, for a longer run or to repeat a failure
 */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

extern int jsx_abi_version(void);
extern const char *jsx_library_version(void);
extern const char *jsx_last_error(void);
extern int jsx_text_length(const char *text);
extern int jsx_context_create(void);
extern void jsx_context_close(int handle);
extern int jsx_context_is_valid(int handle);
extern int jsx_context_open_count(void);
extern int jsx_set_time_limit(int handle, int milliseconds);
extern int jsx_time_limit(int handle);
extern int jsx_set_memory_limit(int handle, double bytes);
extern int jsx_set_stack_limit(int handle, int bytes);
extern double jsx_memory_used(int handle);
extern void jsx_collect_garbage(int handle);
extern int jsx_eval_code(int handle, const char *code, int length, const char *name, int flags);
extern int jsx_get_global(int handle, const char *path);
extern int jsx_call_function(int handle, const char *path, const char *arguments, int length);
extern int jsx_result_type(int handle);
extern int jsx_result_failed(int handle);
extern const char *jsx_result_text(int handle);
extern int jsx_result_text_length(int handle);
extern const char *jsx_result_json(int handle);
extern int jsx_result_json_length(int handle);
extern const uint8_t *jsx_result_bytes(int handle);
extern int jsx_result_bytes_length(int handle);
extern const char *jsx_error_stack(int handle);
extern int jsx_set_global_text(int handle, const char *name, const char *text, int length);
extern int jsx_set_global_number(int handle, const char *name, double number);
extern int jsx_set_global_boolean(int handle, const char *name, int flag);
extern int jsx_set_global_json(int handle, const char *name, const char *json, int length);
extern int jsx_set_global_bytes(int handle, const char *name, const uint8_t *bytes, int length);
extern int jsx_module_add(int handle, const char *name, const char *source, int length);
extern int jsx_module_count(int handle);
extern int jsx_pump_timers(int handle);
extern int jsx_timer_count(int handle);
extern int jsx_timer_delay(int handle);
extern int jsx_promise_pending(int handle);
extern int jsx_event_count(int handle);
extern int jsx_event_next(int handle);
extern int jsx_event_kind(int handle);
extern const char *jsx_event_name(int handle);
extern const char *jsx_event_text(int handle);
extern int jsx_event_text_length(int handle);
extern double jsx_event_dropped(int handle);

static uint32_t s_rng;

static uint32_t rnd(void)
{
    s_rng ^= s_rng << 13;
    s_rng ^= s_rng >> 17;
    s_rng ^= s_rng << 5;
    return s_rng;
}

static int pick(int n)
{
    return (int)(rnd() % (uint32_t)n);
}

static const char *k_fragments[] = {
    "1 + 1;", "var a = [1, 2, 3];", "a = a.concat(a);", "({x: 1, y: [true, null]});", "'text' + 7;",
    "throw new Error('boom');", "null.nothing;", "undefinedName();", "let x = ;", "}{", "function f(n) { return n > 0 ? f(n - 1) : 0 } f(50);",
    "function r() { return r() } r();", "while (true) {}", "for (;;) { a = [a] }",
    "var big = 'x'.repeat(100000); big = big + big;", "new Uint8Array(1000);", "new Uint8Array(16).subarray(4, 9);",
    "new DataView(new ArrayBuffer(8), 2, 3);", "new ArrayBuffer(0);", "Promise.resolve(1);", "Promise.reject(new Error('r'));",
    "new Promise(() => {});", "new Promise(ok => setTimeout(ok, 1, 'v'));", "new Promise((ok, no) => setTimeout(no, 1, 'n'));",
    "setTimeout(() => { throw 1 }, 0);", "setTimeout(() => { while (true) {} }, 0);", "var iv = setInterval(() => {}, 1);",
    "clearInterval(iv);", "setInterval(function me() { clearInterval(this) }, 1);", "setTimeout(function again() { setTimeout(again, 0) }, 0);",
    "console.log('line', {a: 1}, [2], undefined);", "console.error(new Error('e'));", "xtalk.post('name', {v: 1});",
    "xtalk.post('n', 'x'.repeat(5000));", "xtalk.post();", "xtalk.post(1, 2);", "import('m0');", "import('missing');",
    "({toJSON() { throw 1 }});", "({toString() { throw 1 }});", "({toJSON() { while (true) {} }});", "Symbol('s');", "10n ** 40n;",
    "var o = {}; o.o = o; o;", "new Proxy({}, {get() { throw new Error('trap') }});", "new Proxy([], {get() { return 1 }});",
    "(async () => { await null; throw new Error('late') })();", "(async () => { for (;;) await null })();",
    "Object.defineProperty(globalThis, 'g', {get() { throw 1 }, configurable: true});", "globalThis.JSON = null;",
    "globalThis.console = null;", "Object.prototype.toJSON = function () { return 1 };", "delete globalThis.xtalk;",
    "new Error('value');", "(function () { return this })();", "'\\0\\ud800';", "String.fromCharCode(0xD83D);",
    "var w = new WeakRef({}); w.deref();", "new FinalizationRegistry(() => {}).register({}, 1);",
    "Array.from({length: 5000}, (_, i) => setTimeout(() => {}, 100000 + i));", "queueMicrotask(() => { throw new Error('micro') });",
    "structuredClone;", "try { null.x } catch (e) { e.stack }", "eval('1 +');", "new Function('return 1')();",
};

static const char *k_names[] = {
    "a", "f", "big", "g", "JSON.stringify", "Math.max", "console.log", "xtalk.post", "o.o.o", "missing", "missing.deeper",
    "", "a..b", ".", "iv", "Promise.resolve", "Object.prototype.toJSON", "r", "String", "globalThis", "x.y.z.w",
};

static const char *k_modules[] = {
    "export const one = 1;", "import { one } from 'm0'; export const two = one + 1;", "export default function () { throw new Error('in module') }",
    "export {", "import 'm1'; import 'm2'; globalThis.loaded = true;", "await new Promise(() => {});", "import './m0';", "while (true) {}",
};

#define COUNT(a) ((int)(sizeof(a) / sizeof((a)[0])))

static char s_buffer[4096];

/* A script glued from 1..6 fragments, sometimes damaged. */
static int make_script(void)
{
    int n = 0, parts = 1 + pick(6), i;
    s_buffer[0] = '\0';
    for (i = 0; i < parts; i++) {
        const char *f = k_fragments[pick(COUNT(k_fragments))];
        size_t length = strlen(f);
        if ((size_t)n + length + 2 >= sizeof s_buffer) break;
        memcpy(s_buffer + n, f, length);
        n += (int)length;
        s_buffer[n++] = ' ';
    }
    if (pick(8) == 0 && n > 0) n = pick(n + 1);                         /* cut short       */
    if (pick(8) == 0 && n > 0) s_buffer[pick(n)] = (char)(rnd() & 0xFF); /* one wrong byte  */
    if (pick(16) == 0 && n > 2) s_buffer[pick(n)] = '\0';               /* a NUL inside    */
    s_buffer[n] = '\0';
    return n;
}

static int make_bytes(void)
{
    int n = pick(200), i;
    for (i = 0; i < n; i++) s_buffer[i] = (char)(rnd() & 0xFF);
    s_buffer[n] = '\0';
    return n;
}

static const char *any_name(void)
{
    return k_names[pick(COUNT(k_names))];
}

/* Read everything the result slot offers, touching every byte. */
static unsigned read_result(int h)
{
    unsigned sum = (unsigned)jsx_result_type(h);
    int n, i;
    const char *text = jsx_result_text(h);
    const uint8_t *bytes;
    n = jsx_result_text_length(h);
    for (i = 0; i < n; i++) sum += (unsigned char)text[i];
    text = jsx_result_json(h);
    n = jsx_result_json_length(h);
    for (i = 0; i < n; i++) sum += (unsigned char)text[i];
    bytes = jsx_result_bytes(h);
    n = jsx_result_bytes_length(h);
    for (i = 0; i < n; i++) sum += bytes[i];
    sum += (unsigned)strlen(jsx_error_stack(h)) + (unsigned)strlen(jsx_last_error()) + (unsigned)jsx_promise_pending(h) + (unsigned)jsx_result_failed(h);
    return sum;
}

static unsigned read_events(int h, int most)
{
    unsigned sum = 0;
    while (most-- > 0 && jsx_event_next(h) == 1) {
        const char *text = jsx_event_text(h);
        int n = jsx_event_text_length(h), i;
        for (i = 0; i < n; i++) sum += (unsigned char)text[i];
        sum += (unsigned)jsx_event_kind(h) + (unsigned)strlen(jsx_event_name(h));
    }
    return sum + (unsigned)jsx_event_count(h) + (unsigned)jsx_event_dropped(h);
}

static unsigned run_seed(uint32_t seed)
{
    int handles[6] = { 0, 0, 0, 0, 0, 0 };
    unsigned sum = 0;
    int step, i;
    s_rng = seed ? seed : 1;
    for (step = 0; step < 1500; step++) {
        int slot = pick(6);
        int h = handles[slot];
        int n;
        /* Sometimes a handle that is dead, 0 or wild. */
        if (pick(25) == 0) h = (int)rnd();
        switch (pick(22)) {
        case 0:
            if (handles[slot] == 0 || pick(4) == 0) {
                jsx_context_close(handles[slot]);
                handles[slot] = jsx_context_create();
                jsx_set_time_limit(handles[slot], 5 + pick(20));
                jsx_set_memory_limit(handles[slot], (double)(4 + pick(28)) * 1024.0 * 1024.0);
                for (i = 0; i < 3; i++) {
                    char name[8];
                    const char *m = k_modules[pick(COUNT(k_modules))];
                    snprintf(name, sizeof name, "m%d", i);
                    jsx_module_add(handles[slot], name, m, (int)strlen(m));
                }
            }
            break;
        case 1:
            jsx_context_close(h);
            if (h == handles[slot]) handles[slot] = 0;
            break;
        case 2: case 3: case 4: case 5: case 6:
            n = make_script();
            sum += (unsigned)jsx_eval_code(h, s_buffer, n, pick(4) ? "fuzz.js" : NULL, pick(4));
            sum += read_result(h);
            break;
        case 7:
            n = make_bytes();
            sum += (unsigned)jsx_eval_code(h, s_buffer, n, "bytes.js", pick(5));
            sum += read_result(h);
            break;
        case 8:
            n = pick(3) ? snprintf(s_buffer, sizeof s_buffer, "[%d, \"two\", {\"k\": [null]}]", pick(100)) : make_bytes();
            sum += (unsigned)jsx_call_function(h, any_name(), s_buffer, pick(6) ? n : 0);
            sum += read_result(h);
            break;
        case 9:
            sum += (unsigned)jsx_get_global(h, any_name());
            sum += read_result(h);
            break;
        case 10:
            n = make_bytes();
            sum += (unsigned)jsx_set_global_text(h, any_name(), s_buffer, n);
            break;
        case 11:
            n = pick(2) ? snprintf(s_buffer, sizeof s_buffer, "{\"a\": [1, 2, {\"b\": \"c\"}], \"n\": %d}", pick(1000)) : make_bytes();
            sum += (unsigned)jsx_set_global_json(h, any_name(), s_buffer, n);
            break;
        case 12:
            n = make_bytes();
            sum += (unsigned)jsx_set_global_bytes(h, any_name(), (const uint8_t *)s_buffer, n);
            sum += (unsigned)jsx_set_global_number(h, any_name(), (double)rnd() / 7.0);
            sum += (unsigned)jsx_set_global_boolean(h, any_name(), pick(2));
            break;
        case 13: case 14: case 15:
            sum += (unsigned)jsx_pump_timers(h) + (unsigned)jsx_timer_count(h) + (unsigned)jsx_timer_delay(h);
            sum += read_result(h);
            break;
        case 16:
            sum += read_events(h, pick(50));
            break;
        case 17:
            n = make_script();
            sum += (unsigned)jsx_module_add(h, any_name(), s_buffer, n) + (unsigned)jsx_module_count(h);
            break;
        case 18:
            sum += (unsigned)jsx_set_time_limit(h, pick(30) - 2) + (unsigned)jsx_time_limit(h);
            sum += (unsigned)jsx_set_stack_limit(h, 16 * 1024 << pick(8));
            sum += (unsigned)jsx_set_memory_limit(h, (double)(pick(40) - 2) * 1024.0 * 1024.0);
            /* Never left without a time limit: the endless fragments must end. */
            if (jsx_time_limit(h) == 0) jsx_set_time_limit(h, 10);
            break;
        case 19:
            jsx_collect_garbage(h);
            sum += (unsigned)(jsx_memory_used(h) > 0.0);
            break;
        case 20:
            /* Wrong lengths: nothing may be read through them. */
            sum += (unsigned)jsx_eval_code(h, NULL, pick(3), "x", 0) + (unsigned)jsx_eval_code(h, "1", -1 - pick(5), "x", 0);
            sum += (unsigned)jsx_set_global_text(h, "t", NULL, pick(3)) + (unsigned)jsx_set_global_bytes(h, "b", NULL, -pick(3));
            sum += (unsigned)jsx_call_function(h, "f", NULL, pick(3)) + (unsigned)jsx_module_add(h, "z", NULL, pick(3));
            break;
        default:
            sum += (unsigned)jsx_context_is_valid(h) + (unsigned)jsx_context_open_count();
            sum += (unsigned)jsx_text_length(jsx_library_version()) + (unsigned)jsx_abi_version();
            break;
        }
    }
    /* Close what is left, work and all. */
    for (i = 0; i < 6; i++) jsx_context_close(handles[i]);
    if (jsx_context_open_count() != 0) {
        printf("FAIL seed %u left %d contexts open\n", (unsigned)seed, jsx_context_open_count());
        exit(1);
    }
    return sum;
}

int main(int argc, char **argv)
{
    unsigned sum = 0;
    if (argc > 1) {
        sum = run_seed((uint32_t)strtoul(argv[1], NULL, 10));
        printf("jsxt fuzz: seed %s ended (checksum %u)\n", argv[1], sum);
        return 0;
    }
    sum += run_seed(1);
    sum += run_seed(2);
    sum += run_seed(3);
    printf("jsxt fuzz: 3 seeds ended (checksum %u)\n", sum);
    return 0;
}
