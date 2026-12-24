/*
 * smoke_test.c - the runtime test of the jsxt shim.
 *
 * Links against the jsxt library (or, for the web, the archive) and drives
 * QuickJS through the same C entry points the LCB binding calls. It proves
 * what a compile cannot: that values cross both ways whole (text with a NUL
 * in it, numbers, JSON, bytes), that a script's error is a value and never a
 * crash, that the time, memory and stack limits stop what they say they
 * stop, that modules, timers, promises and events behave as documented, and
 * that a stale handle is harmless. Run under ASan/UBSan in CI
 * (native-jsxt.yml).
 *
 * EVERY export of src/js_shim.c is called here: tools/check-shim-coverage.py
 * refuses an export this file never calls.
 *
 * Enable with -DJSXT_BUILD_TESTS=ON, then run `ctest` (or the binary).
 */
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* The shim's exports, declared as the engine's FFI sees them: plain C. */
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

static int s_checks = 0;
static int s_failed = 0;

#define CHECK(cond, ...)                                                      \
    do {                                                                      \
        s_checks++;                                                           \
        if (!(cond)) {                                                        \
            s_failed++;                                                       \
            printf("FAIL %s:%d: ", __FILE__, __LINE__);                       \
            printf(__VA_ARGS__);                                              \
            printf(" [last error: %s]\n", jsx_last_error());                  \
        }                                                                     \
    } while (0)

enum { T_UNDEFINED, T_NULL, T_BOOLEAN, T_NUMBER, T_STRING, T_OBJECT, T_ARRAY, T_FUNCTION,
       T_BYTES, T_ERROR, T_BIGINT, T_SYMBOL, T_PROMISE };
enum { E_NONE, E_LOG, E_INFO, E_WARN, E_ERROR, E_DEBUG, E_POST, E_REJECTION };

static int run(int h, const char *code)
{
    return jsx_eval_code(h, code, (int)strlen(code), "test.js", 0);
}

static int run_module(int h, const char *code)
{
    return jsx_eval_code(h, code, (int)strlen(code), "main.mjs", 1);
}

/* The result's text is exactly `want`. */
static int text_is(int h, const char *want)
{
    int n = jsx_result_text_length(h);
    return n == (int)strlen(want) && memcmp(jsx_result_text(h), want, (size_t)n) == 0;
}

static int json_is(int h, const char *want)
{
    int n = jsx_result_json_length(h);
    return n == (int)strlen(want) && memcmp(jsx_result_json(h), want, (size_t)n) == 0;
}

static int error_has(const char *part)
{
    return strstr(jsx_last_error(), part) != NULL;
}

/* Busy-wait: the timers' clock is real. */
static void sleep_ms(int h, int ms)
{
    int guard = 0;
    (void)ms;
    while (jsx_timer_delay(h) > 0 && guard++ < 2000000000) { }
}

static void test_library(void)
{
    CHECK(jsx_abi_version() == 1, "ABI is %d", jsx_abi_version());
    CHECK(strncmp(jsx_library_version(), "jsxt ABI 1; QuickJS-ng 0.", 25) == 0, "version text '%s'", jsx_library_version());
    CHECK(jsx_text_length(jsx_library_version()) == (int)strlen(jsx_library_version()), "text length");
    CHECK(jsx_text_length(NULL) == 0, "the length of no text is 0");
    CHECK(jsx_context_open_count() == 0, "nothing open at the start");
}

static void test_values(void)
{
    int h = jsx_context_create();
    CHECK(h > 0 && jsx_context_is_valid(h) == 1, "a context opens");
    CHECK(jsx_context_open_count() == 1, "one open");

    CHECK(run(h, "1 + 2") == 1 && jsx_result_type(h) == T_NUMBER && text_is(h, "3") && json_is(h, "3"), "1 + 2 is 3");
    CHECK(run(h, "0.1 + 0.2") == 1 && text_is(h, "0.30000000000000004"), "a fraction in JavaScript's spelling: %s", jsx_result_text(h));
    CHECK(run(h, "'a' + 'b'") == 1 && jsx_result_type(h) == T_STRING && text_is(h, "ab") && json_is(h, "\"ab\""), "a string");
    CHECK(run(h, "true") == 1 && jsx_result_type(h) == T_BOOLEAN && text_is(h, "true"), "true");
    CHECK(run(h, "undefined") == 1 && jsx_result_type(h) == T_UNDEFINED && text_is(h, "") && json_is(h, ""), "undefined is empty");
    CHECK(run(h, "null") == 1 && jsx_result_type(h) == T_NULL && text_is(h, "") && json_is(h, "null"), "null");
    CHECK(run(h, "({a: 1, b: [true, null, 'x']})") == 1 && jsx_result_type(h) == T_OBJECT
          && text_is(h, "{\"a\":1,\"b\":[true,null,\"x\"]}"), "an object reads as JSON: %s", jsx_result_text(h));
    CHECK(run(h, "[1, 2, 3].map(x => x * 2)") == 1 && jsx_result_type(h) == T_ARRAY && text_is(h, "[2,4,6]"), "an array");
    CHECK(run(h, "(function add(a, b) { return a + b })") == 1 && jsx_result_type(h) == T_FUNCTION
          && strstr(jsx_result_text(h), "return a + b") != NULL && json_is(h, ""), "a function reads as its source");
    CHECK(run(h, "10n ** 30n") == 1 && jsx_result_type(h) == T_BIGINT
          && text_is(h, "1000000000000000000000000000000"), "a BigInt: %s", jsx_result_text(h));
    CHECK(run(h, "Symbol('tag')") == 1 && jsx_result_type(h) == T_SYMBOL && text_is(h, "tag"), "a symbol reads as its description");
    CHECK(run(h, "new Error('made, not thrown')") == 1 && jsx_result_type(h) == T_ERROR && jsx_result_failed(h) == 0
          && text_is(h, "Error: made, not thrown"), "an error that was returned is a value");
    CHECK(run(h, "throw new Error('thrown')") == 0 && jsx_result_type(h) == T_ERROR && jsx_result_failed(h) == 1
          && run(h, "1") == 1 && jsx_result_failed(h) == 0, "one that was thrown is a failure, until the next call");
    CHECK(run(h, "var o = {}; o.self = o; o") == 1 && jsx_result_type(h) == T_OBJECT
          && text_is(h, "[object Object]") && json_is(h, ""), "an object JSON cannot hold: %s", jsx_result_text(h));
    CHECK(run(h, "new Date(0).toISOString()") == 1 && text_is(h, "1970-01-01T00:00:00.000Z"), "Date");
    CHECK(run(h, "'x'.padStart(3, '-') + /(\\d+)/.exec('ab12c')[1] + [3,1,2].toSorted().join('')") == 1
          && text_is(h, "--x12123"), "the language is whole: %s", jsx_result_text(h));

    /* Text with a NUL in it, and beyond ASCII, both ways. */
    CHECK(run(h, "'a\\0b'") == 1 && jsx_result_text_length(h) == 3 && memcmp(jsx_result_text(h), "a\0b", 3) == 0, "a NUL inside a string comes out");
    CHECK(jsx_set_global_text(h, "t", "x\0y\xC3\xA9", 5) == 1 && run(h, "t.length + ':' + t.charCodeAt(1) + ':' + t.charCodeAt(3)") == 1
          && text_is(h, "4:0:233"), "a NUL and UTF-8 go in: %s", jsx_result_text(h));
    CHECK(run(h, "'\\u00e9\\u20ac\\ud83d\\ude00'") == 1 && jsx_result_text_length(h) == 9
          && memcmp(jsx_result_text(h), "\xC3\xA9\xE2\x82\xAC\xF0\x9F\x98\x80", 9) == 0, "UTF-8 comes out, an astral character included");
    {
        const char code[] = "'caf\xC3\xA9'.length";
        CHECK(jsx_eval_code(h, code, (int)strlen(code), "", 2) == 1 && text_is(h, "4"), "UTF-8 source, strict, a default name");
    }

    /* Globals. */
    CHECK(jsx_set_global_number(h, "n", 2.5) == 1 && jsx_set_global_boolean(h, "flag", 1) == 1
          && jsx_set_global_json(h, "data", "{\"list\":[1,2,3],\"name\":\"x\"}", 27) == 1
          && run(h, "n * 2 + (flag ? 1 : 0) + data.list.length") == 1 && text_is(h, "9"), "globals set from outside: %s", jsx_result_text(h));
    CHECK(jsx_set_global_text(h, "empty", NULL, 0) == 1 && run(h, "empty === ''") == 1 && text_is(h, "true"), "an empty text");
    CHECK(jsx_set_global_json(h, "bad", "{nope", 5) == 0 && error_has("SyntaxError"), "bad JSON is refused: %s", jsx_last_error());
    CHECK(jsx_get_global(h, "data.list") == 1 && jsx_result_type(h) == T_ARRAY && text_is(h, "[1,2,3]"), "a dotted path is read");
    CHECK(jsx_get_global(h, "nothingHere") == 1 && jsx_result_type(h) == T_UNDEFINED, "a missing global is undefined");
    CHECK(jsx_get_global(h, "nothingHere.deeper") == 0 && jsx_result_type(h) == T_ERROR && error_has("TypeError"), "a path through nothing is an error");
    CHECK(jsx_get_global(h, "a..b") == 0 && error_has("SyntaxError"), "an empty step in a path");
    CHECK(jsx_get_global(h, "") == 0 && error_has("empty"), "an empty name");

    /* Bytes both ways. */
    {
        uint8_t in[5] = { 0, 255, 7, 0, 128 };
        CHECK(jsx_set_global_bytes(h, "bytes", in, 5) == 1 && run(h, "bytes instanceof Uint8Array && bytes.length === 5 && bytes[1] === 255 && bytes[4] === 128") == 1
              && text_is(h, "true"), "bytes go in as a Uint8Array");
        CHECK(run(h, "bytes.map(b => b ^ 255)") == 1 && jsx_result_type(h) == T_BYTES && jsx_result_bytes_length(h) == 5
              && memcmp(jsx_result_bytes(h), "\xFF\x00\xF8\xFF\x7F", 5) == 0 && text_is(h, ""), "a Uint8Array comes out as bytes");
        CHECK(run(h, "new Uint8Array([1,2,3,4,5,6]).subarray(2, 5)") == 1 && jsx_result_bytes_length(h) == 3
              && memcmp(jsx_result_bytes(h), "\x03\x04\x05", 3) == 0, "a view gives its own window");
        CHECK(run(h, "new Uint16Array([258]).buffer") == 1 && jsx_result_type(h) == T_BYTES && jsx_result_bytes_length(h) == 2, "an ArrayBuffer");
        CHECK(run(h, "new DataView(new Uint8Array([9,8,7,6]).buffer, 1, 2)") == 1 && jsx_result_type(h) == T_BYTES
              && jsx_result_bytes_length(h) == 2 && memcmp(jsx_result_bytes(h), "\x08\x07", 2) == 0, "a DataView");
        /* A DataView whose window is a script's to answer. Its own `buffer`
         * getter made an ArrayBuffer on the spot, freed before it was read
         * (ASan: heap-use-after-free, 2026-12-23), and its `byteLength` was
         * believed. The view's real window is what comes out. */
        CHECK(run(h, "var liar = new DataView(new Uint8Array([9,8,7,6]).buffer, 1, 2);"
                     "Object.defineProperty(liar, 'buffer', { get() { return new ArrayBuffer(100000) } });"
                     "Object.defineProperty(liar, 'byteOffset', { get() { return 50000 } });"
                     "Object.defineProperty(liar, 'byteLength', { get() { return 100000 } }); liar") == 1
              && jsx_result_type(h) == T_BYTES && jsx_result_bytes_length(h) == 2
              && memcmp(jsx_result_bytes(h), "\x08\x07", 2) == 0, "a DataView with getters of its own gives its real window");
        CHECK(run(h, "var ran = 0; for (const k of ['buffer', 'byteOffset', 'byteLength'])"
                     "  Object.defineProperty(DataView.prototype, k, { get() { ran++; return k === 'buffer' ? new ArrayBuffer(100000) : 100000 } });"
                     "new DataView(new Uint8Array([5,4,3]).buffer, 1)") == 1
              && jsx_result_bytes_length(h) == 2 && memcmp(jsx_result_bytes(h), "\x04\x03", 2) == 0
              && run(h, "ran") == 1 && text_is(h, "0"), "replacing DataView.prototype's getters changes nothing here, and runs no script");
        CHECK(run(h, "new Uint8Array(0)") == 1 && jsx_result_type(h) == T_BYTES && jsx_result_bytes_length(h) == 0
              && jsx_result_bytes(h) != NULL, "no bytes is a length of 0 and still a pointer");
        CHECK(jsx_set_global_bytes(h, "none", NULL, 0) == 1 && run(h, "none.length") == 1 && text_is(h, "0"), "empty data in");
        CHECK(run(h, "'text'") == 1 && jsx_result_bytes_length(h) == 0, "a string has no bytes");
    }

    /* Calling a function. */
    CHECK(run(h, "function join(a, b) { return a + '-' + b } var lib = { twice(x) { return [x, x] }, me() { return this === lib } }") == 1, "functions defined");
    CHECK(jsx_call_function(h, "join", "[\"a\", 2]", 8) == 1 && text_is(h, "a-2"), "a call with arguments: %s", jsx_result_text(h));
    CHECK(jsx_call_function(h, "lib.twice", "[{\"k\":1}]", 9) == 1 && text_is(h, "[{\"k\":1},{\"k\":1}]"), "a method by path");
    CHECK(jsx_call_function(h, "lib.me", NULL, 0) == 1 && text_is(h, "true"), "a method is called on its object, with no arguments");
    CHECK(jsx_call_function(h, "Math.max", "[3, 9, 4]", 9) == 1 && text_is(h, "9"), "a built-in");
    CHECK(jsx_call_function(h, "data", "[]", 2) == 0 && error_has("not a function"), "not a function: %s", jsx_last_error());
    CHECK(jsx_call_function(h, "join", "{\"a\":1}", 7) == 0 && error_has("JSON array"), "arguments that are not an array");
    CHECK(jsx_call_function(h, "join", "[1,", 3) == 0 && error_has("SyntaxError"), "arguments that are not JSON");
    CHECK(jsx_call_function(h, "", "[]", 2) == 0, "no name");

    /* Refusals of the call itself. */
    CHECK(jsx_eval_code(h, NULL, 5, "x", 0) == 0 && error_has("no bytes"), "a length with no pointer");
    CHECK(jsx_eval_code(h, "1", -1, "x", 0) == 0, "a negative length");
    CHECK(jsx_eval_code(h, "1", 1, "x", 9) == 0 && error_has("flags"), "unknown flags");
    CHECK(jsx_eval_code(h, "", 0, NULL, 0) == 1 && jsx_result_type(h) == T_UNDEFINED, "an empty script is undefined");

    CHECK(jsx_memory_used(h) > 1000.0, "memory in use is reported: %.0f", jsx_memory_used(h));
    jsx_collect_garbage(h);
    jsx_context_close(h);
    CHECK(jsx_context_is_valid(h) == 0 && jsx_context_open_count() == 0, "closed");
}

static void test_errors(void)
{
    int h = jsx_context_create();
    CHECK(run(h, "throw new TypeError('wrong kind')") == 0 && jsx_result_type(h) == T_ERROR
          && text_is(h, "TypeError: wrong kind") && strcmp(jsx_last_error(), "TypeError: wrong kind") == 0, "a throw is an error value: %s", jsx_last_error());
    CHECK(run(h, "function deep() { null.x } deep()") == 0 && error_has("TypeError")
          && strstr(jsx_error_stack(h), "deep") != NULL && strstr(jsx_error_stack(h), "test.js") != NULL, "the stack names the function and the script: %s", jsx_error_stack(h));
    CHECK(run(h, "let x = ;") == 0 && error_has("SyntaxError"), "a syntax error: %s", jsx_last_error());
    CHECK(run(h, "throw 'just text'") == 0 && text_is(h, "just text") && jsx_error_stack(h)[0] == '\0', "a thrown string");
    CHECK(run(h, "throw {toString() { throw 1 }}") == 0 && jsx_result_type(h) == T_ERROR, "an error whose text cannot be made");
    CHECK(run(h, "1") == 1 && jsx_last_error()[0] == '\0' && jsx_error_stack(h)[0] == '\0', "a good call clears the error");
    CHECK(run(h, "typeof require + typeof process + typeof std + typeof os + typeof fetch") == 1
          && text_is(h, "undefinedundefinedundefinedundefinedundefined"), "nothing reaches outside: %s", jsx_result_text(h));

    /* The stack limit: endless recursion is an error, and the context lives. */
    CHECK(run(h, "function r() { return r() + 1 } r()") == 0 && (error_has("stack") || error_has("Stack")), "recursion ends as an error: %s", jsx_last_error());
    CHECK(run(h, "2 + 2") == 1 && text_is(h, "4"), "the context still works after it");
    CHECK(jsx_set_stack_limit(h, 1000) == 0 && jsx_set_stack_limit(h, 1 << 30) == 0, "a stack limit out of range is refused");
#if defined(__EMSCRIPTEN__)
    /* The web's range is 16 KB to 32 KB (src/js_shim.c says why). */
    #define STACK_SMALL (16 * 1024)
    #define STACK_LARGE (32 * 1024)
    #define STACK_GROWTH 1.5
    CHECK(jsx_set_stack_limit(h, 64 * 1024) == 0 && error_has("16384 to 32768"), "the web refuses a deeper stack: %s", jsx_last_error());
#elif defined(_WIN32)
    /* Windows' range ends at 512 KB (src/js_shim.c says why). */
    #define STACK_SMALL (64 * 1024)
    #define STACK_LARGE (512 * 1024)
    #define STACK_GROWTH 4.0
    /* MSVC gives QuickJS's interpreter a frame of some 4.5 KB a call (14
     * calls deep in 64 KB, measured by this test's first Windows run) */
    #define STACK_DEPTH_MIN 8
    CHECK(jsx_set_stack_limit(h, 1024 * 1024) == 0 && error_has("524288"), "Windows refuses a stack as deep as its own: %s", jsx_last_error());
#else
    #define STACK_SMALL (64 * 1024)
    #define STACK_LARGE (1024 * 1024)
    #define STACK_GROWTH 4.0
#endif
#if !defined(STACK_DEPTH_MIN)
    #define STACK_DEPTH_MIN 20
#endif
    CHECK(jsx_set_stack_limit(h, STACK_SMALL) == 1 && run(h, "var depth = 0; function d() { depth++; d() } try { d() } catch (e) {} depth") == 1, "a smaller stack limit");
    {
        double small = atof(jsx_result_text(h));
        CHECK(small > STACK_DEPTH_MIN, "it still allows some depth: %.0f", small);
        CHECK(jsx_set_stack_limit(h, STACK_LARGE) == 1 && run(h, "depth = 0; try { d() } catch (e) {} depth") == 1
              && atof(jsx_result_text(h)) > small * STACK_GROWTH, "a larger one goes deeper: %s against %.0f", jsx_result_text(h), small);
        printf("NOTE stack: %.0f calls deep in %d bytes, %s in %d\n", small, STACK_SMALL, jsx_result_text(h), STACK_LARGE);
    }
    /* Depth that never touches a script's own functions: the parser and the
     * JSON writer recurse too, and must end as errors, not as a crash. */
    CHECK(run(h, "var s = '('.repeat(100000) + ')'.repeat(100000); try { eval(s); 'parsed' } catch (e) { e.name }") == 1
          && !text_is(h, "parsed"), "deeply nested source: %s", jsx_result_text(h));
    CHECK(run(h, "var a = []; for (var i = 0; i < 100000; i++) a = [a]; try { JSON.stringify(a); 'written' } catch (e) { e.name }") == 1
          && !text_is(h, "written"), "a deeply nested value as JSON: %s", jsx_result_text(h));
    CHECK(run(h, "a") == 1 && jsx_result_type(h) == T_ARRAY && jsx_result_json_length(h) == 0, "and read as a result: no JSON, no crash");
    CHECK(run(h, "a = null; 1") == 1, "dropped");

    /* The time limit. */
    CHECK(jsx_time_limit(h) == 10000, "the default time limit is %d", jsx_time_limit(h));
    CHECK(jsx_set_time_limit(h, -1) == 0, "a negative time limit is refused");
    CHECK(jsx_set_time_limit(h, 50) == 1 && jsx_time_limit(h) == 50, "a time limit is set");
    CHECK(run(h, "while (true) {}") == 0 && jsx_result_type(h) == T_ERROR && error_has("time limit of 50 ms"), "an endless loop is stopped: %s", jsx_last_error());
    CHECK(run(h, "try { while (true) {} } catch (e) { 'caught' } finally { }") == 0 && error_has("time limit"), "the script cannot catch it");
    CHECK(run(h, "'alive'") == 1 && text_is(h, "alive"), "the context still works after a stop");
    CHECK(run(h, "({toJSON() { while (true) {} }})") == 1 && jsx_result_type(h) == T_OBJECT && text_is(h, "[object Object]"),
          "an endless toJSON is stopped when the text is read: %s", jsx_result_text(h));
    CHECK(run(h, "7") == 1 && text_is(h, "7"), "and the context still works");
    CHECK(jsx_set_time_limit(h, 0) == 1 && run(h, "var s = 0; for (var i = 0; i < 300000; i++) s += i; s") == 1, "no limit: a long loop finishes");

    /* The memory limit. */
    CHECK(jsx_set_memory_limit(h, -1.0) == 0, "a negative memory limit is refused");
    CHECK(jsx_set_memory_limit(h, 8.0 * 1024 * 1024) == 1 && jsx_set_time_limit(h, 20000) == 1, "a memory limit is set");
    CHECK(run(h, "var hoard = []; while (true) hoard.push(new Array(1000).fill('x'.repeat(100) + hoard.length))") == 0
          && jsx_result_type(h) == T_ERROR, "allocation without end is an error: %s", jsx_last_error());
    CHECK(run(h, "hoard = null; 1") == 1, "the context still works after running out");
    /* Run out on SMALL blocks, so that almost nothing is left under the
     * limit: the next call must still compile and run, to let go (on 32-bit
     * Android the test above once left too little for "hoard = null"). */
    CHECK(run(h, "var head = null; while (true) head = {next: head}") == 0 && jsx_result_type(h) == T_ERROR,
          "small blocks without end are an error: %s", jsx_last_error());
    CHECK(run(h, "typeof head") == 1 && text_is(h, "object"), "a call after it still runs: %s", jsx_last_error());
    CHECK(run(h, "head = null; 1") == 1 && text_is(h, "1"), "and lets go: %s", jsx_last_error());
    jsx_collect_garbage(h);
    CHECK(jsx_memory_used(h) < 4.0 * 1024 * 1024, "the memory came back: %.0f", jsx_memory_used(h));
    /* The allowance is one, not one for each failure: a script that fills
     * it too is held there, and a larger limit is the way out. */
    CHECK(run(h, "var more = null; while (true) more = {next: more}") == 0, "it runs out again");
    CHECK(run(h, "while (true) more = {next: more}") == 0, "and fills the allowance");
    CHECK(run(h, "while (true) more = {next: more}") == 0, "and gets no second one");
    CHECK(jsx_memory_used(h) <= 9.0 * 1024 * 1024 + 4096, "never past the limit and one allowance: %.0f", jsx_memory_used(h));
    CHECK(jsx_set_memory_limit(h, 16.0 * 1024 * 1024) == 1 && run(h, "more = null; 1") == 1 && text_is(h, "1"),
          "a larger limit frees it: %s", jsx_last_error());
    CHECK(jsx_set_memory_limit(h, 8.0 * 1024 * 1024) == 1, "the limit again");
    jsx_collect_garbage(h);
    CHECK(jsx_memory_used(h) < 4.0 * 1024 * 1024, "the memory came back: %.0f", jsx_memory_used(h));
    jsx_collect_garbage(h);
    CHECK(jsx_set_memory_limit(h, 0.0) == 1 && run(h, "new Array(200000).fill(0).length") == 1 && text_is(h, "200000"), "no limit again");
    jsx_context_close(h);
}

static void test_modules(void)
{
    int h = jsx_context_create();
    const char *math = "export const tau = 6.28; export function double(x) { return x * 2 } export default 'the default'";
    const char *shapes = "import { tau } from 'math'; export function circumference(r) { return tau * r }";
    CHECK(jsx_module_add(h, "math", math, (int)strlen(math)) == 1 && jsx_module_add(h, "shapes", shapes, (int)strlen(shapes)) == 1
          && jsx_module_count(h) == 2, "two modules registered");
    CHECK(jsx_module_add(h, "math", "export {}", 9) == 0 && error_has("already added"), "a name twice is refused");
    CHECK(jsx_module_add(h, "", "x", 1) == 0 && jsx_module_add(h, "m", NULL, 3) == 0, "a module with no name, or no source");
    CHECK(run_module(h, "import word, { double } from 'math'; import { circumference } from 'shapes'; globalThis.answer = word + ':' + double(21) + ':' + circumference(2)") == 1
          && jsx_result_type(h) == T_UNDEFINED, "a module that imports two others runs: %s", jsx_last_error());
    CHECK(jsx_get_global(h, "answer") == 1 && text_is(h, "the default:42:12.56"), "what it left: %s", jsx_result_text(h));
    CHECK(run_module(h, "import { nothing } from 'absent'") == 0 && error_has("no module named 'absent'"), "a module that is not there: %s", jsx_last_error());
    CHECK(run_module(h, "import { missing } from 'math'") == 0 && error_has("SyntaxError"), "an export that is not there: %s", jsx_last_error());
    CHECK(run_module(h, "await Promise.resolve(); globalThis.late = 'after await'") == 1 && jsx_get_global(h, "late") == 1 && text_is(h, "after await"), "top-level await in a module");
    CHECK(run_module(h, "throw new RangeError('from a module')") == 0 && error_has("RangeError: from a module"), "a module that throws: %s", jsx_last_error());
    CHECK(run(h, "import('math').then(m => m.double(4))") == 1 && text_is(h, "8"), "a dynamic import from a plain script: %s %s", jsx_result_text(h), jsx_last_error());
    {
        const char *broken = "export const = ;";
        CHECK(jsx_module_add(h, "broken", broken, (int)strlen(broken)) == 1 && run_module(h, "import 'broken'") == 0 && error_has("SyntaxError"),
              "a module that does not parse fails where it is imported");
    }
    jsx_context_close(h);
}

static void test_promises_and_timers(void)
{
    int h = jsx_context_create();
    CHECK(run(h, "Promise.resolve(41).then(v => v + 1)") == 1 && jsx_result_type(h) == T_NUMBER && text_is(h, "42")
          && jsx_promise_pending(h) == 0, "a promise that settles at once gives its value");
    CHECK(run(h, "Promise.reject(new Error('no'))") == 0 && jsx_result_type(h) == T_ERROR && error_has("Error: no")
          && jsx_event_count(h) == 0, "a rejection is the call's error, and not an event too");
    CHECK(run(h, "(async () => { await null; return [1, 2] })()") == 1 && text_is(h, "[1,2]"), "an async function");

    /* A promise that waits for a timer. */
    CHECK(jsx_timer_count(h) == 0 && jsx_timer_delay(h) == -1, "no timers yet");
    CHECK(run(h, "new Promise(done => setTimeout(() => done('later'), 30))") == 1 && jsx_result_type(h) == T_PROMISE
          && jsx_promise_pending(h) == 1 && text_is(h, "") && json_is(h, ""), "a promise still waiting");
    CHECK(jsx_timer_count(h) == 1 && jsx_timer_delay(h) > 0 && jsx_timer_delay(h) <= 30, "one timer, due in %d ms", jsx_timer_delay(h));
    CHECK(jsx_pump_timers(h) == 1 && jsx_promise_pending(h) == 1, "a pump before it is due runs nothing");
    sleep_ms(h, 30);
    CHECK(jsx_pump_timers(h) == 0 && jsx_promise_pending(h) == 0 && jsx_result_type(h) == T_STRING && text_is(h, "later"),
          "the pump after it is due settles the promise: type %d '%s'", jsx_result_type(h), jsx_result_text(h));
    CHECK(run(h, "new Promise((ok, no) => setTimeout(() => no(new Error('timed')), 1))") == 1 && jsx_promise_pending(h) == 1, "one that will reject");
    sleep_ms(h, 1);
    CHECK(jsx_pump_timers(h) == 0 && jsx_result_type(h) == T_ERROR && text_is(h, "Error: timed") && jsx_event_count(h) == 0, "the pump reports the rejection");

    /* Order, arguments, clearing, intervals. */
    CHECK(run(h, "var log = []; setTimeout((a, b) => log.push(a + b), 2, 'x', 'y'); setTimeout(() => log.push('first'), 0);"
                 "var gone = setTimeout(() => log.push('never'), 0); clearTimeout(gone); clearTimeout(12345); clearTimeout('junk'); log.length") == 1
          && text_is(h, "0") && jsx_timer_count(h) == 2, "timers wait for the pump");
    sleep_ms(h, 2);
    while (jsx_pump_timers(h) > 0) sleep_ms(h, 1);
    CHECK(jsx_get_global(h, "log") == 1 && text_is(h, "[\"first\",\"xy\"]"), "they ran in order of time, with their arguments: %s", jsx_result_text(h));
    CHECK(run(h, "var ticks = 0; var id = setInterval(() => { if (++ticks === 3) clearInterval(id) }, 1); id > 0") == 1 && text_is(h, "true"), "an interval");
    {
        int guard = 0;
        while (jsx_timer_count(h) > 0 && guard++ < 1000) {
            sleep_ms(h, 1);
            jsx_pump_timers(h);
        }
        CHECK(jsx_get_global(h, "ticks") == 1 && text_is(h, "3") && jsx_timer_count(h) == 0, "it ran three times and cleared itself: %s", jsx_result_text(h));
    }
    CHECK(run(h, "var spins = 0; function spin() { spins++; setTimeout(spin, 0) } spin(); 1") == 1 && jsx_pump_timers(h) == 1 && jsx_pump_timers(h) == 1
          && jsx_get_global(h, "spins") == 1 && text_is(h, "3"), "a timer that sets itself runs once a pump: %s", jsx_result_text(h));
    CHECK(run(h, "setTimeout('code', 1)") == 0 && error_has("needs a function"), "a timer needs a function");
    CHECK(run(h, "for (let i = 0; i < 20000; i++) setTimeout(() => {}, 100000)") == 0 && error_has("too many timers"), "the timer cap: %s", jsx_last_error());
    CHECK(run(h, "typeof queueMicrotask + typeof performance.now()") == 1 && text_is(h, "functionnumber"), "the engine's own helpers: %s", jsx_result_text(h));

    /* A timer that throws, and one that never ends. */
    jsx_context_close(h);
    h = jsx_context_create();
    CHECK(run(h, "setTimeout(() => { throw new Error('in a timer') }, 0); 1") == 1 && jsx_pump_timers(h) == 0 && jsx_event_count(h) == 1
          && jsx_event_next(h) == 1 && jsx_event_kind(h) == E_REJECTION && strcmp(jsx_event_text(h), "Error: in a timer") == 0, "a timer's error is an event");
    CHECK(jsx_set_time_limit(h, 30) == 1 && run(h, "setTimeout(() => { while (true) {} }, 0); 1") == 1 && jsx_pump_timers(h) == 0
          && jsx_event_next(h) == 1 && strstr(jsx_event_text(h), "time limit of 30 ms") != NULL, "an endless timer is stopped: %s", jsx_event_text(h));
    CHECK(run(h, "'fine'") == 1 && text_is(h, "fine"), "and the context still works");
    jsx_context_close(h);
}

static void test_events(void)
{
    int h = jsx_context_create();
    CHECK(jsx_event_count(h) == 0 && jsx_event_next(h) == 0 && jsx_event_kind(h) == E_NONE, "no events yet");
    CHECK(run(h, "console.log('one', 2, {three: 3}, [4], null, undefined); console.info('i'); console.warn('w'); console.error('e'); console.debug('d'); console.log()") == 1
          && jsx_event_count(h) == 6, "six console lines queued: %d", jsx_event_count(h));
    CHECK(jsx_event_next(h) == 1 && jsx_event_kind(h) == E_LOG && strcmp(jsx_event_text(h), "one 2 {\"three\":3} [4]  ") == 0
          && jsx_event_text_length(h) == 23 && jsx_event_name(h)[0] == '\0', "console.log joins its arguments: '%s'", jsx_event_text(h));
    CHECK(jsx_event_next(h) == 1 && jsx_event_kind(h) == E_INFO && jsx_event_next(h) == 1 && jsx_event_kind(h) == E_WARN
          && jsx_event_next(h) == 1 && jsx_event_kind(h) == E_ERROR && jsx_event_next(h) == 1 && jsx_event_kind(h) == E_DEBUG
          && strcmp(jsx_event_text(h), "d") == 0, "each kind in order");
    CHECK(jsx_event_next(h) == 1 && jsx_event_text_length(h) == 0 && jsx_event_next(h) == 0 && jsx_event_kind(h) == E_NONE
          && jsx_event_text(h)[0] == '\0', "an empty line, then no more");

    CHECK(run(h, "xtalk.post('saved', {id: 7}); xtalk.post('note', 'plain\\0text'); xtalk.post('bare')") == 1 && jsx_event_count(h) == 3, "three posts");
    CHECK(jsx_event_next(h) == 1 && jsx_event_kind(h) == E_POST && strcmp(jsx_event_name(h), "saved") == 0
          && strcmp(jsx_event_text(h), "{\"id\":7}") == 0, "a post carries its name and its value as JSON");
    CHECK(jsx_event_next(h) == 1 && strcmp(jsx_event_name(h), "note") == 0 && jsx_event_text_length(h) == 10
          && memcmp(jsx_event_text(h), "plain\0text", 10) == 0, "a posted string is itself, a NUL included");
    CHECK(jsx_event_next(h) == 1 && strcmp(jsx_event_name(h), "bare") == 0 && jsx_event_text_length(h) == 0, "a post with no value");
    CHECK(run(h, "xtalk.post()") == 0 && error_has("needs a name"), "a post needs a name");
    CHECK(run(h, "xtalk.post('')") == 0 && error_has("RangeError"), "and not an empty one");

    /* A rejection nobody hears is an event; one that is caught is not. */
    CHECK(run(h, "Promise.reject(new Error('unheard')); 1") == 1 && jsx_event_count(h) == 1 && jsx_event_next(h) == 1
          && jsx_event_kind(h) == E_REJECTION && strcmp(jsx_event_text(h), "Error: unheard") == 0, "an unheard rejection");
    CHECK(run(h, "Promise.reject(new Error('heard')).catch(() => {}); 1") == 1 && jsx_event_count(h) == 0, "a caught one is silent");

    /* The queue's cap: posts are refused, console lines are counted. */
    CHECK(jsx_event_dropped(h) == 0.0, "nothing dropped yet");
    CHECK(run(h, "var sent = 0; try { for (;;) { xtalk.post('fill', 'x'); sent++ } } catch (e) { e.name + ':' + sent }") == 1
          && text_is(h, "RangeError:100000") && jsx_event_count(h) == 100000, "the queue fills at its cap: %s", jsx_result_text(h));
    CHECK(run(h, "console.log('lost'); console.log('lost too')") == 1 && jsx_event_dropped(h) == 2.0, "console lines past the cap are counted");
    {
        int taken = 0;
        while (jsx_event_next(h) == 1) taken++;
        CHECK(taken == 100000 && jsx_event_count(h) == 0, "all of them are read back");
    }
    CHECK(run(h, "xtalk.post('big', 'y'.repeat(40 * 1024 * 1024)); try { xtalk.post('big', 'y'.repeat(40 * 1024 * 1024)); 'fit' } catch (e) { e.name }") == 1
          && text_is(h, "RangeError"), "the queue is capped by bytes too: %s", jsx_result_text(h));
    jsx_context_close(h);
}

static void test_handles(void)
{
    int a = jsx_context_create();
    int b = jsx_context_create();
    int i, all[64], opened = 0;
    CHECK(a > 0 && b > 0 && a != b, "two contexts");
    CHECK(run(a, "var mine = 'a'") == 1 && run(b, "typeof mine") == 1 && text_is(b, "undefined"), "contexts share nothing");
    CHECK(run(a, "mine") == 1 && text_is(a, "a") && text_is(b, "undefined"), "each keeps its own result");
    jsx_context_close(a);
    jsx_context_close(a);
    CHECK(jsx_context_is_valid(a) == 0 && jsx_context_is_valid(b) == 1 && jsx_context_open_count() == 1, "one closed, twice, harmlessly");

    /* Every export with a dead handle, a 0 and a wild one. */
    {
        int dead[4] = { a, 0, -5, 0x7FFFFFFF };
        for (i = 0; i < 4; i++) {
            int h = dead[i];
            CHECK(jsx_eval_code(h, "1", 1, "x", 0) == 0 && error_has("not an open JavaScript context"), "eval on a dead handle");
            CHECK(jsx_call_function(h, "f", "[]", 2) == 0 && jsx_get_global(h, "x") == 0, "call and get on a dead handle");
            CHECK(jsx_set_global_text(h, "x", "y", 1) == 0 && jsx_set_global_number(h, "x", 1) == 0 && jsx_set_global_boolean(h, "x", 1) == 0
                  && jsx_set_global_json(h, "x", "1", 1) == 0 && jsx_set_global_bytes(h, "x", (const uint8_t *)"y", 1) == 0, "sets on a dead handle");
            CHECK(jsx_result_type(h) == T_UNDEFINED && jsx_result_text(h)[0] == '\0' && jsx_result_text_length(h) == 0
                  && jsx_result_json(h)[0] == '\0' && jsx_result_json_length(h) == 0 && jsx_result_bytes(h) != NULL
                  && jsx_result_bytes_length(h) == 0 && jsx_error_stack(h)[0] == '\0' && jsx_result_failed(h) == 0, "getters on a dead handle");
            CHECK(jsx_set_time_limit(h, 5) == 0 && jsx_time_limit(h) == 0 && jsx_set_memory_limit(h, 5) == 0 && jsx_set_stack_limit(h, 65536) == 0
                  && jsx_memory_used(h) == 0.0, "limits on a dead handle");
            CHECK(jsx_module_add(h, "m", "1", 1) == 0 && jsx_module_count(h) == 0, "modules on a dead handle");
            CHECK(jsx_pump_timers(h) == -1 && jsx_timer_count(h) == 0 && jsx_timer_delay(h) == -1 && jsx_promise_pending(h) == 0, "the pump on a dead handle");
            CHECK(jsx_event_count(h) == 0 && jsx_event_next(h) == 0 && jsx_event_kind(h) == E_NONE && jsx_event_name(h)[0] == '\0'
                  && jsx_event_text(h)[0] == '\0' && jsx_event_text_length(h) == 0 && jsx_event_dropped(h) == 0.0, "events on a dead handle");
            jsx_collect_garbage(h);
            jsx_context_close(h);
        }
    }

    /* A slot used again gives a new handle; the old one stays dead. */
    {
        int again = jsx_context_create();
        CHECK(again > 0 && again != a && jsx_context_is_valid(a) == 0 && (again & 0xFF) == (a & 0xFF), "a reused slot is a new handle");
        jsx_context_close(again);
    }
    jsx_context_close(b);

    /* The cap on open contexts. */
    for (i = 0; i < 64; i++) {
        all[i] = jsx_context_create();
        if (all[i] > 0) opened++;
    }
    CHECK(opened == 64 && jsx_context_open_count() == 64, "64 contexts open at once");
    CHECK(jsx_context_create() == 0 && error_has("too many"), "the 65th is refused: %s", jsx_last_error());
    for (i = 0; i < 64; i++) jsx_context_close(all[i]);
    CHECK(jsx_context_open_count() == 0, "all closed");

    /* A context closed with things still in it: timers, a waiting promise,
     * events, a result, modules. The sanitizer's leak check is the judge. */
    {
        int h = jsx_context_create();
        CHECK(jsx_module_add(h, "m", "export default 1", 16) == 1
              && run(h, "setInterval(() => {}, 5, {held: 1}); console.log('unread'); xtalk.post('unread', 1); Promise.reject(1); new Promise(() => {})") == 1
              && jsx_promise_pending(h) == 1, "a context left full");
        jsx_event_next(h);
        jsx_context_close(h);
        CHECK(jsx_context_open_count() == 0, "and closed");
        /* A module stopped for ever at a top-level await, reached by
         * import(): closing it was a use-after-free inside QuickJS until
         * the shim collected garbage before it freed the context. */
        h = jsx_context_create();
        CHECK(jsx_module_add(h, "stuck", "await new Promise(() => {});", 28) == 1 && run(h, "import('stuck')") == 1
              && jsx_promise_pending(h) == 1, "an import that never finishes");
        jsx_context_close(h);
        CHECK(jsx_context_open_count() == 0, "is closed cleanly");
    }
}

int main(void)
{
    test_library();
    test_values();
    test_errors();
    test_modules();
    test_promises_and_timers();
    test_events();
    test_handles();
    printf("jsxt smoke: %d checks, %d failed (%s)\n", s_checks, s_failed, jsx_library_version());
    return s_failed == 0 ? 0 : 1;
}
