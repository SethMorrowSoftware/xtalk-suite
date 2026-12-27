# CLAUDE.md

Guidance for Claude Code in the duckdbxt member of the xtalk-suite monorepo (`duckdbxt/`).
Where anything disagrees, the code and this file win.

## What this is

**duckdbxt** is DuckDB, the in-process SQL database, for OXT. DuckDB (MIT, built from source
at the COMMIT its v1.5.6 tag names, by its own CMake through ExternalProject, static, with
core functions, Parquet and JSON compiled in) -> the C++ shim `src/duckdb_shim.cpp` (exports
`ddx_*`, **ABI 1**: `DDX_ABI_VERSION` there equals the literal in `checkABI()` of the
binding) -> ONE library `duckdbxt.{so,dll,dylib}` (bare token) -> the LCB binding
`src/duckdbxt.lcb` (`org.openxtalk.library.duckdbxt`, public `duck*`). xlsxt and pdfxt are
its ancestors; their CLAUDE.md files hold the reasons behind the shared shape.

## The rules

1. **Never call script from a foreign thread.** DuckDB runs worker threads of its own for
   every query; they never call out of the library, and the shim registers no callback. A
   long query is driven from a SCRIPT timer (`ddx_query_start`, `ddx_query_step`), never by a
   thread that reports back.
2. **The exception firewall.** DuckDB and the shim are C++. Every export's body runs inside
   `guard()` or `guard_void()` (try/catch, `set_error`, the export's refusal value); nothing
   may throw across `extern "C"`. A new export uses one of the two, and the smoke test calls
   it with a refused argument.
3. **A table crosses as one text.** `ddx_query_text` and `ddx_result_text` carry tabs and
   returns; a text result is a `const char *` into the ONE buffer the shim owns, measured by
   `ddx_text_length`, which the binding declares `Pointer` and copies with `textOf()`. NEVER
   a `ZString` return: the engine frees a returned C string (box3dxt's first engine run died
   of it). Text goes IN as `ZStringUTF8`. A text over 256 MB (`DDX_MAX_TEXT`) is refused with
   a message naming the paging call. The signature gate refuses anything else.
4. **Generation-tagged integer handles, with a KIND.** A handle is
   `kind << 28 | generation << 16 | slot + 1`, the kinds database, result, statement and
   running query, so a result handed where a statement is expected is refused. Closing a
   database frees every result, statement and running query of it; a running query is
   interrupted and run out before it is destroyed (ASan found the leak when it was not).
5. **SQL is the caller's, but extensions are not.** A stack's SQL may read and write any file
   the stack can; that is the product, documented as such. Loading code is not:
   `DISABLE_EXTENSION_LOAD` compiles `INSTALL` and `LOAD` out, so no SQL can download or run
   an extension. Do not turn it back on, and do not add an extension that fetches anything
   (httpfs) without asking first.
6. **Results are read through DuckDB's own C++ types**, from the `MaterializedQueryResult`
   the C API keeps inside a `duckdb_result` (`capi_internal.hpp`), a chunk at a time with one
   chunk cached, and printed with `Value::ToString`. The C API's deprecated value readers
   copied the whole result a second time and gave no text for a LIST, STRUCT or MAP. Those
   headers are DuckDB internals: a pin bump that moves them must fail to compile, never
   misread.
7. **Names are mechanical.** `ddx_result_row_count` is bound as `_ddx_result_row_count` and
   wrapped by `duckResultRowCount`; nothing is renamed by hand
   (`tools/check-lcb-signatures.py`, fixture `tools/test-lcb-signatures.py`).
   `ddx_text_length` is the one export with no public handler (`INTERNAL`).
8. **Rows, columns and parameters are 1-based** on every public surface, the shim's
   included; DuckDB's are 0-based and the shim converts at the call. A row count crosses as
   a double: it can pass 2^31.
9. **Done means:** a shim change is green in `duckdbxt_smoke` under
   `-DDUCKDBXT_SANITIZE=address -DCMAKE_BUILD_TYPE=Debug`; a binding change passes
   `lc-compile -Werror` and `tests/engine-selftest.lc` on the server engine (its header has
   the command); all pass `bash tools/run-gates.sh`. An ABI change bumps `DDX_ABI_VERSION`
   and the literals in `checkABI()` together. Native-library changes refresh the committed
   binaries through the suite's `release-binaries.yml`; `native-duckdbxt.yml` never commits.

## Generated text: edit the source, then regenerate

| What | Written by |
|---|---|
| the declaration block of `tests/smoke_test.c` | `tools/check-smoke-coverage.py --write` |
| `sweepEveryHandler` in `tests/engine-selftest.lc` | `tools/check-lcb-signatures.py --write` |
| `docs/api-reference.md` | `tools/build-api-reference.py` |

## As built

- **DuckDB's own CMake runs, in a build of its own.** It is about a thousand C++ files and
  two dozen bundled libraries, and it expects to be the top-level project, so
  `CMakeLists.txt` fetches it with FetchContent (never `add_subdirectory`), builds it with
  ExternalProject, and links its static libraries (`duckdb_static`, the three extensions and
  the generated extension loader) inside `--start-group`/`--end-group` on GNU ld. It is
  ALWAYS built Release: a debug DuckDB is too slow to test with, and the sanitizer build
  sanitizes the shim and its test, not DuckDB.
- **`DUCKDBXT_DUCKDB_BUILD=<folder>`** reuses a finished DuckDB build for another build of the
  shim (the Release and ASan builds share one). It must have been made with this file's
  options; nothing checks that it was.
- **DuckDB's source is edited before it is built** (`src/duckdb_edits.cmake`, at configure). As
  released, 1.5.6 could end an Android app as it opened a database: an unchecked `stat()` of the
  cgroup's `memory.max`, a throw when that file could not be read, and a destructor that then
  threw. No `guard()` can catch a throw from a destructor, so it had to be corrected there.
  `tests/cgroup_test.c` answers the library's `stat()` and `open()` itself to hold it. DuckDB 2.0
  needs none of the edits: a bump to it deletes them.
- **No amalgamation.** DuckDB's single-file amalgamation has neither Parquet nor JSON, and
  the 2.0 releases publish none. That is why 1.5.6 and its own CMake.
- **No Excel extension.** duckdb-excel needs expat, minizip-ng and zlib through vcpkg. Excel
  goes in through xlsxt's `xlReadGrid` and `duckInsertText` instead.
- **Every database is opened with the progress bar enabled and its printing off**, so
  `duckdb_query_progress` answers for `duckProgress`. A caller's `name=value` options are set
  after those, at most 64 of them.
- **`ddx_query_step` returns early when DuckDB has no task for this thread**
  (`NO_TASKS_AVAILABLE`): its workers are busy. A caller that loops must wait between steps;
  the smoke test's `nap()` and the binding's timer example do.
- **`ddx_insert_text` uses an appender inside its own `BEGIN`/`COMMIT`**, rolled back on the
  first refused row, unless the caller already has a transaction open. It ASKS the connection
  (`duckdb::Connection::IsAutoCommit`); it never probes with `BEGIN`, which aborted the
  caller's transaction (the 2026-12-01 audit). After a refusal it clears the appender before
  destroying it, because the destroy flushes the good rows it holds.
- **One query a connection.** While a `ddx_query_start` run is held, every export that runs SQL
  on its database refuses (`busy()`): any statement on the connection silently closed the
  pending query (the 2026-12-01 audit). Reads, binds, progress and interrupt are not refused.
- **Only `ddx_*` is exported**: `src/duckdbxt.map` for GNU ld with `--gc-sections`, the same
  pattern for ld64 with `-dead_strip`, `__declspec(dllexport)` on Windows. libstdc++ and
  libgcc are linked statically on Linux, the static CRT on Windows, `c++_static` on Android.
- **The library is large**: about 44 MB stripped on x86_64 Linux. A universal mac library
  carries two of that; keep every committed file under GitHub's 100 MB limit, and look at
  the size first after a pin bump.

## Gotchas

1. **An all-lowercase LCB handler or variable name warns** (it could collide with a future
   keyword), and the Extension Builder runs `-Werror`: the helper is `asInt`.
2. **A number parameter given empty is an engine error at the call**, before duckdbxt sees it
   (the boundary is typed, engine note 6.4). Pass 0 for "no flags".
3. **An empty `Data` has no byte pointer.** `duckBindBlob` refuses an empty value and returns
   false before the foreign call; bind an empty blob in SQL (`''::BLOB`) instead. The
   signature gate accepts `return 0` or `return false` for that guard.
4. **`range(n) a` binds a STRUCT, not a column.** In test SQL write `range(n) t(a)`.
5. **`CREATE TABLE ... AS` reports 0 rows changed** through DuckDB's C API; tests that count
   rows changed use `INSERT`.
6. **A query left running when its database closes** used to leak its pending result; the
   smoke test keeps that case, under ASan.

## Status

Verified natively on x86_64 Linux (the smoke test 125/0, clean under ASan/UBSan with no
leaks) and on the headless Linux server engine (`tests/engine-selftest.lc` 61/0 on
OXT-Beyond's 9.7.1-OXT, 2026-11-30, a locally built library). Release run 46690429266
(2026-12-01) committed the six desktop and four Android libraries, and the committed
`x86_64-linux` one passed the engine self-test 61/0 that day. The published package
(`v2026.12.26.7`) passed the engine self-test on OXT-Beyond 0.2.8's server engines for Windows,
Linux (x86_64 and ARM) and macOS on 2026-12-26 (the suite's run 52027642081: 68 checks on each), and
OXT-Beyond 0.2.10's IDE on Windows, macOS and Linux (x86_64 and ARM) installed it and had one answer
from it the next day (run 52034978284). On engines of 32 bits, on Android, and for more than that in
an IDE, it is verified statically; needs an OXT pass. Open work is in the suite's
`docs/WORK-PLAN.md`.
