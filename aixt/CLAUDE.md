# CLAUDE.md

Guidance for Claude Code in the aixt member of the xtalk-suite monorepo (`aixt/`). Where
anything disagrees, the code and this file win.

## What this is

**aixt** binds llama.cpp (language models) and whisper.cpp (speech recognition), both MIT, for
OXT: llama.cpp and its ggml (static, FetchContent, pinned to the COMMIT of tag b12868 in
`CMakeLists.txt`), whisper.cpp's one source file compiled against THAT ggml (pinned to the
commit of v1.9.6; its own CMake is never run, so the library holds one ggml), and miniaudio's
decoders (the copy llama.cpp vendors) -> the C++ shim `src/aix_shim.cpp` (exports `aix_*`,
**ABI 1**: `AIX_ABI_VERSION` there equals the literal in `checkABI()` of the binding) -> ONE
library `aixt.{so,dll,dylib}` (bare token) -> the LCB binding `src/aixt.lcb`
(`org.openxtalk.library.aixt`, public `ai*`). barcodext is its template.

## The rules

1. **Never call script from a foreign thread.** Writing an answer and transcribing run on a
   `std::thread` per job; the worker writes only into its job, under the job's mutex, and
   script TAKES what it wrote (`aix_job_take`) from a timer. No callback reaches script. A
   job's thread is joined when the job is freed, and freeing a model or a speech model cancels
   and joins its job first.
2. **The exception firewall.** Every export body is `AIX_GUARD(errval, ...)`: a refusal, a
   `bad_alloc`, any `std::exception` and anything else become a refused call with a reason.
   A worker's body has its own catch, so nothing escapes a thread either.
3. **What the firewall cannot catch is checked before it is reached.** llama.cpp and ggml end
   the process on a failed `GGML_ASSERT`. Where a caller's input or a damaged file can reach
   one, the shim checks first: the GGUF magic, the vocabulary read with ggml's own GGUF reader
   for a token named twice (`check_vocabulary`, found by the fuzz test), the context and thread
   counts, a grammar parsed on the caller's thread before the job starts, a prompt longer than
   the context. A new path into llama.cpp gets the same question: what does it assert on?
4. **Text returns are a Pointer copied by `textOf()`** with the length `aix_text_length`
   reports, NEVER `ZStringNative` (the engine frees a returned C string). Text and paths in are
   `ZStringUTF8`; paths are opened with `ggml_fopen` (and `_wfopen` in `src/aix_audio.c`), which
   read UTF-8 on Windows. Every text that leaves a job is valid UTF-8 with no zero byte: a token
   that ends inside a letter is held back until the letter is whole, a stray byte becomes
   U+FFFD, and a model's `<0x00>` is dropped (the fuzz test found it).
5. **Generation-tagged integer handles** for models, speech models and jobs, validated before
   use; a stale handle is a refused call.
6. **One job per model.** `busy` is set on the caller's thread by `aix_generate` (and
   `aix_transcribe`) and cleared by the worker under the model's mutex as it finishes; a second
   job, and an embedding, are refused while it is set. The context is not shared between two
   threads, ever.
7. **Done means:** a shim change is green in `smoke` AND `fuzz` under `-DAIXT_SANITIZE=address`
   (and a fuzz sweep of many seeds when the change touches jobs or loading); a binding change
   passes `lc-compile -Werror` and `tests/engine-selftest.lc` on the server engine; both pass
   `bash tools/run-gates.sh`. An ABI change bumps `AIX_ABI_VERSION` and the two literals in
   `checkABI()` together (`tools/check-shim-coverage.py` compares the three). Native-library
   changes refresh the committed binaries through the suite's `release-binaries.yml`;
   `native-aixt.yml` never commits.

## Generated text: edit the source, then regenerate

| What | Written by |
|---|---|
| `docs/api-reference.md` | `tools/build-api-reference.py` |
| `tests/fixtures/tiny.gguf` | `tools/build-test-model.py` (its `--check` is a gate) |

A new export is: the shim function, its line in `tests/aix_exports.h` and a CALL in
`tests/smoke_test.c`, a bind and a public handler with a doc block in the binding, and a line
in the engine self-test's `sweepEveryHandler`. `tools/check-shim-coverage.py` refuses any of
those missing.

## As built

- **CPU only, and one library a platform.** No Metal, CUDA or Vulkan: each is a second library
  or a driver the engine's process would depend on. `GGML_NATIVE` is OFF, so the x86 library
  runs on SSE4.2 (any 64-bit x86 since 2008) and gives up AVX2, about half the speed where it
  exists; ggml picks CPU variants only by loading separate libraries, which one library
  cannot. The Mac's arm64 slice assumes armv8.2-a with dot product and fp16 (every Apple
  processor); Linux arm64 stays at armv8-a.
- **64-bit only.** No `x86-linux` or `x86-win32` row: a model of useful size does not fit a
  32-bit address space, and ggml's 32-bit x86 paths are not tested upstream. No Android yet
  (`NO_ANDROID` in the suite's `tools/test-build-android.py` says why) and no web build.
- **macOS builds one slice at a time and lipos.** ggml chooses its SIMD code by one
  architecture, so a two-architecture configure is refused with a FATAL_ERROR.
- **whisper.cpp's ANEForge encoder is stubbed** (`src/aix_whisper_extras.cpp`): on Apple arm64
  it would dlopen a library named by an environment variable.
- **llama.cpp reports why only to its log.** The shim keeps the last error line it logged
  (`on_log`, ERROR and above, nothing printed) and appends it to a refusal.
- **A context is rounded up by llama.cpp** to a whole number of its blocks (256): a model
  loaded with 64 reports 256.
- **Some chat templates fold the system message into the first user message** (gemma), so a
  system message alone writes nothing: that is refused, not answered with "".
- **Linux links libstdc++ statically** and `src/aixt.map` exports `aix_*` only. Not under the
  sanitizer.

## Gotchas

1. **An all-lowercase LCB name warns, and the Extension Builder runs `-Werror`**: the foreign
   handlers are `_aix_generate`, never `_generate`.
2. **Script cannot index a function's result** (`aiModelInfo(tModel)["name"]` does not
   compile): put it into a variable first, in tests and in doc examples alike.
3. **An LCB char range past the end is a runtime error**, not an empty text: `textAfter()`
   guards the info parser (an info line with an empty value killed the first engine run).
4. **`aix_last_error` is cleared by every call**, so read it right after the call it explains
   (the first engine self-test read it after `aiJobState` and found it empty). The binding's
   own refusals (a conversation of the wrong shape, a job that failed inside `aiAnswer`) are
   kept in `sBindingError`, cleared by `checkABI()`.
5. **The fuzz test's random draws are sequenced one per statement**: two in one argument list
   are evaluated in the compiler's order, and the same seed then drew other calls on GCC than
   on a test build. Its temporary files are named by the process, so two runs at once never
   rewrite a file the other has mapped (that ended a sweep with SIGBUS inside ggml).
6. **The test speech model has placeholder weights**: on a real recording it writes nonsense
   until its limit, half a minute of one core. The fuzz test and the engine self-test cancel
   that job; the smoke test runs one to its end.
7. **printf and strtod follow LC_NUMERIC**, and an engine built on GTK may leave the user's
   locale in place. Every decimal crosses the ABI with a ".": options and vectors are read
   by `read_number`, embeddings, times and messages written by `write_number` (the smoke
   test runs them under de_DE where that locale is installed; the sanitizer lane installs
   it and sets `AIXT_REQUIRE_COMMA_LOCALE`). Never `strtod`, `%f` or `%g` on text that
   crosses.

## Status

Joined the suite on 2026-11-30. Verified natively (smoke and fuzz, ASan/UBSan, x86_64 Linux;
the fuzz test over 150 seeds) and on the headless Linux server engine
(`tests/engine-selftest.lc`, 70 checks, a locally built library). What a real model writes,
hears and finds alike is the smoke test's REAL section, which the native lane runs over pinned
downloads: first green on 2026-12-01 (run 46569035259, 199 checks, x86_64 Linux). Its four
libraries were committed on 2026-12-01 (release run 46571526482, commit 4370097), and the
engine self-test passed over the committed `x86_64-linux` one that day (70 checks, none
failed). The published package (`v2026.12.26.7`) passed the engine self-test on OXT-Beyond
0.2.8's server engines for Windows, Linux (x86_64 and ARM) and macOS on 2026-12-26 (the
suite's run 52027642081: 60 checks on each, no speech model there), and OXT-Beyond 0.2.10's
IDE on Windows, macOS and Linux (x86_64 and ARM) installed it and had one answer from it the
next day (run 52034978284). More than that in an IDE, and a real model through an engine:
verified statically; needs an OXT pass. Open work is in the suite's `docs/WORK-PLAN.md`.
