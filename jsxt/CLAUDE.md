# CLAUDE.md

Guidance for Claude Code in the jsxt member of the xtalk-suite monorepo (`jsxt/`). Where
anything disagrees, the code and this file win.

## What this is

**jsxt** binds QuickJS-ng (a small, complete JavaScript engine, MIT, C) for OXT: QuickJS-ng
(four source files, FetchContent, pinned to the COMMIT of its v0.18.0 tag in
`CMakeLists.txt`) -> the C shim `src/js_shim.c` (exports `jsx_*`, **ABI 1**:
`JSX_ABI_VERSION` there equals the literal in `checkABI()` of the binding) -> ONE library
`jsxt.{so,dll,dylib}` (bare token), or `jsxt.a` for the web -> the LCB binding `src/jsxt.lcb`
(`org.openxtalk.library.jsxt`, public `js*`). webpxt is its template.

## The rules

1. **Never call script from a foreign thread.** There is no other thread: QuickJS runs inside
   the call, timers run only inside `jsx_pump_timers`, and `JS_SetCanBlock(false)` keeps
   `Atomics.wait` from parking the engine's thread. JavaScript never calls xTalk: a script
   posts an event and the stack polls for it.
2. **Nothing crosses the boundary but values.** The shim is C: there is no exception to
   firewall. A JavaScript exception is caught at every entry (`finish`), becomes the result
   slot's error and `jsx_last_error()`, and the call returns 0. Every buffer crosses with its
   length, checked by `buffer_ok` before a byte is read.
3. **Results are held in the shim and copied out.** A call leaves its `JSValue` in the
   context's result slot; text and JSON are made when first asked for and cached. Text
   returns are `Pointer` plus a length, copied by `textOfLength()`. NEVER `ZStringNative`: the
   engine frees a returned C string.
4. **Generation-tagged integer handles** for a context, validated before use; a stale or 0
   handle is a harmless no-op.
5. **A script is untrusted.** `quickjs-libc.c` is NOT compiled in, so a context has no file,
   socket, process or environment access; do not add any without asking first. The limits
   are in the shim, by name: `JSX_DEFAULT_TIME_LIMIT_MS`, `JSX_DEFAULT_MEMORY_LIMIT`,
   `JSX_DEFAULT_STACK_LIMIT`, `JSX_MAX_EVENTS`, `JSX_MAX_EVENT_BYTES`, `JSX_MAX_TIMERS`. Every
   path that runs script (a `toString`, a `toJSON`, a getter are script too) goes through
   `enter()`/`leave()`, which set the stack top and the deadline.
6. **Done means:** a shim change is green in `smoke` AND `fuzz` under
   `-DJSXT_SANITIZE=address` (the leak check included); a binding change passes
   `lc-compile -Werror` and `tests/engine-selftest.lc` on the server engine; both pass
   `bash tools/run-gates.sh`. An ABI change bumps `JSX_ABI_VERSION` and the two literals in
   `checkABI()` together (`tools/check-shim-coverage.py` compares the three). Native-library
   changes refresh the committed binaries through the suite's `release-binaries.yml`;
   `native-jsxt.yml` never commits.

## Generated text: edit the source, then regenerate

| What | Written by |
|---|---|
| `docs/api-reference.md` | `tools/build-api-reference.py` |

A new export is: the shim function, its `extern` line and a CALL in `tests/smoke_test.c` (and
its `extern` line in `tests/fuzz_test.c`), a bind and a public handler with a doc block in the
binding, and a line in the engine self-test's `sweepEveryHandler`.
`tools/check-shim-coverage.py` refuses any of those missing.

## Gotchas

1. **An all-lowercase LCB name warns, and the Extension Builder runs `-Werror`**: a private
   foreign handler is `_pump_timers`, never `_pump` (so the export is `jsx_pump_timers`), and
   a private handler is `evaluateCode`, never `evaluate`.
2. **`the empty array` and `the empty list` are refused by the static gate**: write `{}`
   and `[]`.
3. **An empty Data has no pointer.** `pointerOf()` gives the shim a valid pointer with a
   length of 0; the shim never reads through a pointer whose length is 0.
4. **QuickJS needs a NUL after its source**, so every source and JSON buffer is copied
   (`copy_bytes`) before `JS_Eval` or `JS_ParseJSON` sees it. The length still rules: a NUL
   inside is part of the text.
5. **Close collects garbage BEFORE it frees the context.** QuickJS-ng 0.18.0's
   `JS_FreeRuntime` frees a context's modules before the functions that still hold one, so a
   module stopped at a top-level await that never settles, reached by `import()`, was a
   use-after-free at close. `context_destroy` runs `JS_RunGC` while the context is alive.
   Found by `tests/fuzz_test.c` (seed 2), kept as a case in `tests/smoke_test.c`. When
   bumping QuickJS, keep the case even if upstream fixes it.
6. **The interrupt handler's stop is uncatchable and says only "interrupted"**: `timed_out`
   records that it was ours, and `result_error` writes the message a person can act on.
7. **The stack top moves.** Each call from the engine arrives at a different C stack depth,
   so `enter()` calls `JS_UpdateStackTop` before anything runs; without it the stack limit is
   measured from wherever the context was created.
8. **A timer is out of the table while its function runs** (it may clear itself or set
   others, which moves the table); `running_timer`/`running_cleared` is how an interval that
   clears itself stays cleared.
9. **`jsx_timer_delay` rounds UP**: rounded down, a stack that waited the answer found the
   timer not yet due and spun.
10. **A pump runs at most the timers that were waiting when it began**, so `setTimeout(f, 0)`
    inside `f` runs once a pump and a pump always ends.

11. **On the web the stack limit is fixed at 32 KB.** WebAssembly's call frames are on the
    browser's stack, which QuickJS cannot measure; it runs out first, as a RangeError in the
    browser that unwinds the whole web engine. The numbers behind the limit are in the
    comment at `JSX_DEFAULT_STACK_LIMIT`; `tests/smoke_test.c` runs the deep cases (nested
    source, a nested value through `JSON.stringify`) on every platform.
12. **A script owns every property the shim could read.** A `DataView` with a `buffer`
    getter of its own, or a replaced `DataView.prototype.byteLength`, once handed
    `jsx_result_bytes` a buffer already freed. The shim reads a view's window by calling
    DataView.prototype's own getters, taken (`context_view_getters`) before any script ran;
    a new read of a result goes through a C API call or a kept native function, never
    `JS_GetPropertyStr`.

## Status

Verified natively (smoke and fuzz, ASan/UBSan with the leak check, x86_64 Linux) and on the
headless Linux server engine (`tests/engine-selftest.lc`, 2026-12-06, a locally built
library, 92 checks, none failed), and, as the published package, on the server engines for
Linux (x86_64 and ARM), Windows and macOS (2026-12-26, the suite's run 52009337041, 92 on each).
OXT-Beyond 0.2.10's IDE on Windows, macOS and Linux (x86_64 and ARM) installed the package and
had one answer from it on 2026-12-27 (run 52034978284). More than that in an IDE, and an engine
on Android or the web: verified statically; needs an OXT pass. Open work is in the suite's
`docs/WORK-PLAN.md`.
