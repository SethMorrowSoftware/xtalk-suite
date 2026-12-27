# CLAUDE.md

Guidance for Claude Code in the mssqlxt member of the xtalk-suite monorepo (`mssqlxt/`).
Where anything disagrees, the code and this file win.

## What this is

**mssqlxt** is Microsoft SQL Server and Azure SQL for OXT. FreeTDS's DB-Library (LGPL 2.0 or
later, built from source at the COMMIT its v1.5.9 tag names, by its own CMake through
ExternalProject, with OpenSSL) = `freetds.{so,dll,dylib}`, a library OF ITS OWN -> the C shim
`src/mssql_shim.c` (exports `msx_*`, **ABI 1**: `MSX_ABI_VERSION` there equals the literal in
`checkABI()` of the binding), which loads `freetds` from its own folder at run time ->
`mssqlxt.{so,dll,dylib}` (bare token, MIT) -> the LCB binding `src/mssqlxt.lcb`
(`org.openxtalk.library.mssqlxt`, public `mssql*`). pdfxt (the companion pattern) and duckdbxt
(the SQL surface) are its ancestors; their CLAUDE.md files hold the reasons behind the shared
shape.

## The rules

1. **FreeTDS is never linked into the shim.** The owner's rule (2026-11-30): the LGPL library
   ships as its own file, which a user may replace. The shim includes FreeTDS's public
   headers and nothing else of it, and resolves every DB-Library function by name from the
   file beside it (`MSX_SYMBOLS`); a missing one refuses the load with its name. Never add a
   static FreeTDS, never call a `tds_*` internal, and never copy FreeTDS code into this
   member. `freetds.<ext>` is opened by FULL PATH only (pdfxt's lesson: a bare name can find
   another build).
2. **Never call script from a foreign thread.** The shim starts no thread; FreeTDS's error and
   message handlers run inside the DB-Library call that raised them, on the caller's thread,
   and only record text. The error handler returns `INT_CANCEL`, never `INT_EXIT` (which
   would call `exit()` in the host), bar the FIRST query timeout (SYBETIME) of a call, which
   gets `INT_TIMEOUT` so FreeTDS cancels the query and keeps the connection (`INT_CANCEL`
   there closed the socket; the 2026-12-01 audit). query_timeout is each connection's own
   (`dbsetopt(DBSETTIME)`; `dbsettime` is process-wide and is never called), and is measured
   by the clock in the interrupt check (`chk_interrupt`), because FreeTDS's own count gives
   back every poll a signal interrupts and an engine's timers interrupt them all. A long query is stepped from a SCRIPT timer
   (`msx_query_start`, `msx_query_step`, `msx_query_finish`), with `select()` on the
   connection's socket, because FreeTDS does not implement `dbpoll`.
3. **Nothing crosses the boundary but values.** The shim and FreeTDS are C: there is no
   exception to firewall. Every export validates its handle and arguments before it calls
   FreeTDS, and a refusal is 0, -1 or empty plus `msx_last_error`. A text result is a `const
   char *` into the one buffer the shim owns, measured by `msx_text_length`, declared
   `Pointer` in the binding and copied by `textOf()`; NEVER a `ZString` return. Text goes IN
   as `ZStringUTF8`.
4. **Generation-tagged integer handles, with a KIND** (connection, result, statement,
   running query): `kind << 28 | generation << 16 | slot + 1`. Closing a connection frees
   every result, statement and running query of it.
5. **Values go in as values.** A prepared statement runs as `EXEC sp_executesql N'...',
   N'@p1 type, ...', @p1 = <literal>, ...`: each bound value is written as a literal of its
   type (`N'..'` with quotes doubled, a number printed with a `.`, `0x` hex), never spliced
   into the caller's SQL. A text binds as `nvarchar(max)`, a number as `float`, a boolean as
   `bit`, bytes as `varbinary(max)`.
6. **Encrypted by default.** `encrypt=require` unless the caller asks otherwise. Certificates
   are checked only under `strict` (FreeTDS's TDS 8 path, OpenSSL's default trust store);
   the docs say so plainly. Do not make `off` the default, and do not claim a check that is
   not made.
7. **Names are mechanical.** `msx_result_row_count` is bound as `_msx_result_row_count` and
   wrapped by `mssqlResultRowCount`; nothing is renamed by hand
   (`tools/check-lcb-signatures.py`, fixture `tools/test-lcb-signatures.py`).
   `msx_text_length` is the one export with no public handler.
8. **Rows, columns, result sets and parameters are 1-based** on every public surface. A row
   count crosses as a double.
9. **Done means:** a shim change is green in `mssqlxt_smoke` under
   `-DMSSQLXT_SANITIZE=address -DCMAKE_BUILD_TYPE=Debug`, AGAINST A SERVER
   (`MSSQLXT_TEST_SERVER`, docs/building.md); a binding change passes `lc-compile -Werror`
   and `tests/engine-selftest.lc` on the server engine against a server; all pass
   `bash tools/run-gates.sh`. An ABI change bumps `MSX_ABI_VERSION` and the literal in
   `checkABI()` together. Native-library changes refresh the committed binaries (both files)
   through the suite's `release-binaries.yml`; `native-mssqlxt.yml` never commits.

## Generated text: edit the source, then regenerate

| What | Written by |
|---|---|
| the declaration block of `tests/smoke_test.c` | `tools/check-smoke-coverage.py --write` |
| `sweepEveryHandler` in `tests/engine-selftest.lc` | `tools/check-lcb-signatures.py --write` |
| `docs/api-reference.md` | `tools/build-api-reference.py` |
| `src/freetds/generated/*.h` | FreeTDS's own Perl scripts and gperf, from the pinned commit (`tools/check-pins.py --source` compares) |

## As built

- **FreeTDS's build is edited, not its code**: `src/freetds/prepare.cmake` (ExternalProject's
  PATCH_COMMAND) changes four places of its `CMakeLists.txt` (and, on Windows, adds win-iconv to
  `src/replacements/CMakeLists.txt`) and copies in five generated
  headers; each edit names its exact text and fails the build if that text moved. No
  Kerberos (FreeTDS links `gssapi_krb5` on every Unix otherwise), a REAL iconv on every
  platform (glibc's on Linux, the system's libiconv on macOS, win-iconv compiled in on Windows,
  GNU libiconv built static by this CMake on Android): FreeTDS's own fallback reads every code
  page but 1252 as Latin-1, and varchar in a Cyrillic, CJK or CP850 collation came back as
  mojibake (the 2026-12-01 audit; the smoke test checks the companion carries no fallback and
  reads six code pages from the server), OpenSSL required, and a static OpenSSL's feature checks get the dynamic loader and threads.
  Only the `sybdb` target is built. On GNU ld `--exclude-libs,ALL` keeps the static OpenSSL
  and FreeTDS's internals out of `freetds.so`'s exports.
- **Every connection** logs in at TDS 7.4 with the UTF-8 client charset and UTF-16 for
  nvarchar, then sets `TEXTSIZE` to 64 MB and SQL Server's ANSI options
  (`ANSI_NULLS`, `ANSI_WARNINGS`, `ANSI_PADDING`, `CONCAT_NULL_YIELDS_NULL`,
  `QUOTED_IDENTIFIER`, `ARITHABORT`, `ANSI_NULL_DFLT_ON`), as SQL Server Management Studio
  has them. A `SET ANSI_DEFAULTS OFF` in that batch once turned them all off again, and a
  temp table's columns came out NOT NULL (the smoke test found it).
- **`tdsdbopen(login, server, 1)`**: the 1 asks for Microsoft's DB-Library rules, under which
  `dbanydatecrack` gives a 1-based month. The date text code relies on it.
- **NULL is a NULL pointer from `dbdata`**, always; an empty string or a zero-length max value
  has a pointer and length 0 (`_dbcoldata` in FreeTDS returns a static empty buffer for it).
- **A column's type is the server's declaration** (`dbtablecolinfo` with a `DBCOL2`, lower
  cased), because `dbcoltype` maps nvarchar to char and varbinary to binary; `type_name`
  is the fallback.
- **The server's words win**: once the message handler records a server error (severity
  over 10), a DB-Library error after it (a failed login's SYBEFCON) does not replace it.
  Messages 5701, 5703 (context changes) and 3621 ("The statement has been terminated") are
  dropped as noise; severity 10 and under goes to `msx_messages`.
- **Only `msx_*` is exported**: `src/mssqlxt.map` for GNU ld, the same pattern for ld64,
  `LC_API` on Windows.

## Gotchas

1. **`SELEC 1` is not a syntax error to SQL Server**: a batch that starts with an unknown
   word runs it as a stored procedure ("Could not find stored procedure 'SELEC'"). A test of
   a syntax error writes `SELECT FROM WHERE`.
2. **`nchar(0x10437)` gives NULL** unless the database's collation is supplementary-character
   aware; test text outside the BMP with a literal `N'...'`.
3. **An all-lowercase LCB handler or variable name warns**, and the Extension Builder runs
   `-Werror`: the helper is `asInt`.
4. **An empty `Data` has no byte pointer.** `mssqlBindBlob` refuses an empty value before the
   foreign call; bind `0x` in SQL instead.
5. **`-DFETCHCONTENT_SOURCE_DIR_FREETDS` edits that checkout in place**: give it a copy.

## Status

Verified natively on x86_64 Linux against SQL Server 2022 in a container (the smoke test
134/0, clean under ASan/UBSan with no leaks) and on the headless Linux server engine
(`tests/engine-selftest.lc` 51/0 on OXT-Beyond's 9.7.1-OXT against the same server,
2026-11-30, locally built libraries). The 2026-12-01 audit's fixes (a real iconv, the
per-connection query_timeout kept across a timeout and fired inside an engine, the C-locale
number reading) took the smoke test to 161/0 (clean under ASan/UBSan) and the engine
self-test to 54/0 against SQL Server 2022 on 2026-12-02, locally built; their release
libraries follow in the next dispatch. Release run 46690429266 (2026-12-01) committed both files for the
six desktop platforms and the four Android ABIs, and the committed `x86_64-linux` pair passed the
engine self-test's offline half 15/0 that day. The published package (`v2026.12.26.7`) passed the
engine self-test on OXT-Beyond 0.2.8's server engines for Windows, Linux (x86_64 and ARM) and macOS
on 2026-12-26 (the suite's run 52027642081: 15 checks on each, the same half), and OXT-Beyond
0.2.10's IDE on Windows, macOS and Linux (x86_64 and ARM) installed it and had one answer from it
the next day (run 52034978284). A server reached from any of those but Linux on x86_64, engines of
32 bits, Android, Azure SQL, and more than that in an IDE: verified statically; needs an OXT pass.
Open work is in the suite's `docs/WORK-PLAN.md`.
