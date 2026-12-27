# duckdbxt

**SQL over big CSV, Parquet and JSON files - DuckDB - for OpenXTalk / the xTalk family.**

duckdbxt puts [DuckDB](https://github.com/duckdb/duckdb), the in-process analytical database
(MIT), inside a stack: no server to install, no driver, no other program on the machine. A
stack opens a database (an empty path makes one in memory, which is all it needs to query
files) and runs SQL over a CSV file of millions of rows, a folder of Parquet files or a JSON
export, joins them, summarises them, and keeps tables in a `.duckdb` file of its own. It sits
behind the family's flat C shim and a thin LCB layer:

```
DuckDB 1.5.6 (pinned to its commit; built from source with its own CMake, static;
              Parquet and JSON compiled in)
   |- C++ shim   src/duckdb_shim.cpp  ->  duckdbxt.{so,dll,dylib}   (ABI: ddx_*, v1)
        |- LCB binding  src/duckdbxt.lcb     (org.openxtalk.library.duckdbxt; public duck*)
```

## What it can do

- **Query files with SQL.** `SELECT ... FROM 'orders.csv'`, `read_parquet('sales/*.parquet')`,
  `read_json('export.json')`: DuckDB reads them where they are, guesses a CSV file's columns
  and types, and only reads the parts of a Parquet file a query needs.
- **Keep a database.** Tables, views, indexes and transactions in one `.duckdb` file; write a
  query's result out as CSV, Parquet or JSON with `COPY`.
- **Results three ways.** A whole result as one tab-delimited text (`duckQueryText`), ready for
  a field; a kept result read value by value, with each column's name and type
  (`duckQuery`, `duckResultValue`, `duckResultNumber`); or a part of one at a time
  (`duckResultText`). Lists and structs come back as DuckDB writes them (`[1, 2, 3]`).
- **Prepared statements.** Put a value a user typed into SQL with `duckPrepare` and the bind
  calls (text, number, true/false, NULL, binary data), never by joining text;
  `duckQuoteText` and `duckQuoteName` for the times a statement cannot take a parameter.
- **Long queries that do not freeze the stack.** `duckQueryStart` and `duckQueryStep`, called
  from a timer, with `duckProgress` for a progress bar and `duckQueryCancel` to stop one. A
  database runs one query at a time: while one is stepped, other SQL on it is refused.
- **Rows in, in one call.** `duckInsertText` adds a tab-delimited table to a table, every row
  or none (inside your own transaction when one is open); with xlsxt's `xlReadGrid` that makes an Excel sheet SQL rows.
- **The family's rules.** No callback reaches script (rule 1): DuckDB's own worker threads
  never call the shim back, and a long query is stepped from a script timer. Every export
  is wrapped in a try/catch firewall (rule 2); a whole result crosses as one text (rule 3);
  every database, result, statement and running query is a generation-tagged integer handle
  of its own kind, and a stale one is a harmless no-op (rule 4).

What it does not do: load DuckDB extensions (this build refuses `INSTALL` and `LOAD`, from
disk and from the network; Parquet and JSON are built in), read Excel files by itself (read
them with xlsxt and hand the grid to `duckInsertText`), read files over HTTP or from S3, or
run in a browser (there is no web build yet). SQL can read and write any file the stack can:
treat SQL a stack did not write as you would a script.

## Quick taste

```livecodescript
local sDB

on openStack
   put duckOpen(empty, empty) into sDB          -- in memory: enough to query files
end openStack

on showRegions pFolder
   local tSQL
   put "SELECT region, count(*) AS orders, round(sum(amount), 2) AS total" && \
         "FROM" && duckQuoteText(pFolder & "/orders.csv") && \
         "GROUP BY region ORDER BY total DESC" into tSQL
   put duckQueryText(sDB, tSQL, 1) into field "report"     -- 1: a heading line
   if field "report" is empty and duckLastError() is not empty then answer duckLastError()
end showRegions

on findCustomer pName
   local tStmt, tResult
   put duckPrepare(sDB, "SELECT id, name, city FROM customers WHERE name ILIKE $1") into tStmt
   get duckBindText(tStmt, 1, "%" & pName & "%")
   put duckStmtQuery(tStmt) into tResult
   put duckResultText(tResult, 1, 0, 1) into field "found"  -- every row, with a heading
   duckResultFree tResult
   duckStmtFree tStmt
end findCustomer

on closeStack
   get duckCloseAll()
end closeStack
```

[docs/getting-started.md](docs/getting-started.md) carries on from there.

## Status

Joined the suite on 2026-11-30. What has run, and where:

- **Natively**, on x86_64 Linux: the smoke test (`tests/smoke_test.c`) calls every export of
  the shim: databases in memory and on disk, CSV, Parquet and JSON files written and read
  back, results of every kind read value by value and as text, prepared statements with every
  kind of binding, a query stepped to its end, one cancelled and one left running when its
  database closed, stale and wrong-kind handles refused. It passes 125/0, and clean under
  ASan/UBSan with no leaks.
- **On an engine**, the same day: `tests/engine-selftest.lc` ran on OXT-Beyond's headless
  Linux server engine (9.7.1-OXT, x86_64) over a locally built library and passed 61/0. It
  loaded the module, passed the ABI check, queried CSV, Parquet and JSON files, read results
  through every reader, bound and ran statements, stepped a query from the script, added rows
  from text, crossed the typed boundary with empty and wrong values, and called every public
  handler once.
- **Release libraries (2026-12-01):** release run 46690429266 built and committed the six
  desktop and four Android libraries under `src/code/`. The same day the committed
  `x86_64-linux` library passed `tests/engine-selftest.lc` 61/0 on the same server engine.
- **As people install it**: the package from the suite's extensions site
  (`v2026.12.26.7`) passed `tests/engine-selftest.lc` on OXT-Beyond 0.2.8's server
  engines for Windows, Linux (x86_64 and ARM) and macOS (Apple silicon, and as an Intel
  program), 2026-12-26: 68 checks on each, none failed (the suite's run 52027642081). On
  2026-12-27 OXT-Beyond 0.2.10's IDE on Windows, macOS and Linux (x86_64 and ARM)
  installed it, and it loaded, answered one call and was there again after a restart (run
  52034978284). The suite repeats both after every release.
- **Not yet:** no engine of 32 bits or on Android has loaded it, and no IDE has
  made more than that one call: there, it is verified statically; needs an OXT
  pass.

## Building and testing

```sh
cmake -S . -B build -DDUCKDBXT_BUILD_TESTS=ON -DCMAKE_BUILD_TYPE=Release && cmake --build build -j && (cd build && ctest)
cmake -S . -B build-asan -DDUCKDBXT_BUILD_TESTS=ON -DDUCKDBXT_SANITIZE=address -DCMAKE_BUILD_TYPE=Debug && cmake --build build-asan -j && (cd build-asan && ctest)
bash tools/run-gates.sh
```

A C++17 compiler, CMake 3.22 and Python 3 are all it needs; DuckDB is fetched at configure
time and built once (it is large: allow some minutes and a few GB of disk).
[docs/building.md](docs/building.md) has the details, including how to reuse one DuckDB build
for several builds of the shim.

## Documentation

- [docs/getting-started.md](docs/getting-started.md) - opening a database, querying files,
  the three ways to read a result, prepared statements, long queries, rows in, the limits.
- [docs/api-reference.md](docs/api-reference.md) - every `duck*` handler, generated from the
  binding's doc blocks.
- [docs/building.md](docs/building.md) - builds, sanitizers, the tests, the gates.
- [CLAUDE.md](CLAUDE.md) - rules and gotchas for anyone changing this member.

## License

MIT (see [LICENSE](LICENSE)). DuckDB is MIT, and the libraries it carries inside it are each
under their own licence; [THIRD-PARTY-LICENSES.md](THIRD-PARTY-LICENSES.md) carries every
notice in full.

<!-- ==== SUITE RELATIONSHIP BEGIN (generated by tools/sync-member-readmes.py in the xTalk suite from tools/member-registry.py and the carried-copy registries; do not edit inside the markers) ==== -->

## Relationship to the xTalk suite

duckdbxt is developed in the **xTalk suite** monorepo at https://github.com/SethMorrowSoftware/xtalk-suite, as its
`duckdbxt/` member, and PUBLISHED from there into this repository,
https://github.com/SethMorrowSoftware/duckdbxt: once a change lands on the suite's `main` and
the suite's gates pass, the suite's `tools/publish-members.py` replays it
here as a commit carrying a `Suite-Commit:` trailer that names the suite
commit it came from. The suite is the source of truth; this repository is
its published copy, one commit for each change to `duckdbxt/` that landed on
the suite's `main`.

**Contributing.** Please open issues and pull requests at the suite. A pull
request opened here is not lost - the suite brings it home with
`python3 tools/publish-members.py port duckdbxt --ref pull/<n>/head`, keeping its
author - but a commit made here directly holds up the next publish until
it has been ported, because publishing never overwrites work it did not
write. The suite's `docs/MEMBER-REPO-SPLIT.md` is the whole workflow.

**Suite-level paths cited from here.** This member's `CLAUDE.md` and
`docs/` cite files that live at the suite root, not in this tree:
`docs/OXT-ENGINE-NOTES.md` (engine behaviour, the authoritative list),
`docs/OXT-PASS-RUNBOOK.md`, `tools/build-all.sh`,
`tests/suite-selftest.livecodescript` and the suite-level `docs/`
index. Read them at `https://github.com/SethMorrowSoftware/xtalk-suite/blob/main/<path>`. A path of the
form `../<member>/...` names a sibling member of the suite; each has its
own repository, listed in `tools/member-registry.py` there.

**Sibling members this member's gates need beside it.** None: `bash
tools/run-gates.sh` (this member's own gate list, the one CI runs)
needs nothing but this checkout and Python 3.

**Carried copies inside this member, and where their masters are.**
Every runnable stack here is one paste-and-run file, so it carries what
it needs verbatim between marker lines. The masters, and the drift gates
that hold every copy byte-identical to them, live in the suite and do
not travel with this member; refresh a copy from the suite (the marker
lines name the master) rather than editing inside the markers.

- `tools/check-livecodescript.py`: byte-identical copies of the family's unified tooling, held identical across members by the suite's `tools/check-checker-drift.py` and fixture-tested there by `tools/test-checker.py`.

**What this repository cannot check on its own.** The suite-wide gates -
cross-library name disjointness (`tools/check-cross-library-names.py`),
the carried-copy drift gates above, embed freshness, the cross-member
handler-call and typed-boundary checks (`tools/check-handler-calls.py`,
`tools/check-lcb-call-types.py`), the timer-pin closure, and the suite
paste's coverage ratchet (`tools/check-suite-coverage.py`) - run only in
the suite. `tools/run-gates.sh` here is this member's own list, and the
suite's `tools/build-all.sh` runs that same script, so the two cannot
disagree about what this member's gates are.

<!-- ==== SUITE RELATIONSHIP END ==== -->
