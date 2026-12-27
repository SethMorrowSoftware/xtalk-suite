# mssqlxt

**Microsoft SQL Server and Azure SQL - over FreeTDS - for OpenXTalk / the xTalk family.**

mssqlxt lets a stack read and write a SQL Server database: run a query and put the answer
straight into a field, call a stored procedure, insert and update rows with values bound
safely, read every result set of a batch, and run a long report without freezing the stack.
It speaks SQL Server's own protocol (TDS) through [FreeTDS](https://www.freetds.org/)'s
DB-Library, so there is no ODBC driver to install and no DSN to set up. It sits behind the
family's flat C shim and a thin LCB layer:

```
FreeTDS 1.5.9 DB-Library (LGPL; pinned to its commit, built from source)
   = freetds.{so,dll,dylib}, a library of its own, loaded at run time from beside the shim
   |- C shim     src/mssql_shim.c  ->  mssqlxt.{so,dll,dylib}   (ABI: msx_*, v1; MIT)
        |- LCB binding  src/mssqlxt.lcb     (org.openxtalk.library.mssqlxt; public mssql*)
```

**Two files, on purpose.** FreeTDS is under the GNU LGPL and this suite is MIT. The shim
contains no FreeTDS code and links none: it finds FreeTDS's functions by name in
`freetds.<ext>`, the file beside it, which anyone may replace with their own build. Ship the
two together.

## What it can do

- **Connect** to SQL Server 2012 and later and to Azure SQL Database, with a SQL Server login,
  encrypted by default (`mssqlConnect`; `encrypt=require`, or `strict` for TDS 8 with the
  server's certificate checked).
- **Results three ways.** A whole result as one tab-delimited text (`mssqlQueryText`), ready
  for a field; a kept result read value by value, with each column's name and declared type
  (`mssqlQuery`, `mssqlResultValue`, `mssqlResultNumber`), across every result set of a batch
  (`mssqlResultSelect`); or a part of one at a time (`mssqlResultText`). Text is UTF-8 both
  ways, nvarchar outside the Basic Multilingual Plane included; dates and times are ISO text;
  binary data is `0x` hex.
- **Prepared statements.** `mssqlPrepare` with `@p1`, `@p2`... and the bind calls (text,
  number, true/false, NULL, binary data) run through `sp_executesql`, so a value a user typed
  is never read as SQL. `mssqlQuoteText` and `mssqlQuoteName` for SQL written by hand.
- **Long queries that do not freeze the stack.** `mssqlQueryStart` sends the batch;
  `mssqlQueryStep`, called from a timer, waits a few milliseconds at a time for the answer;
  `mssqlQueryCancel` stops one.
- **The server's messages.** `PRINT` output and other notices are kept for `mssqlMessages`;
  an error is refused with the server's own words in `mssqlLastError`.
- **The family's rules.** No callback reaches script (rule 1): FreeTDS's error and message
  handlers only record text, and a long query is stepped from a script timer. The shim is C
  and nothing crosses the boundary but values (rule 2); a whole result crosses as one text
  (rule 3); every connection, result, statement and running query is a generation-tagged
  integer handle of its own kind, and a stale one is a harmless no-op (rule 4).

What it does not do: Windows (integrated) logins, Kerberos or Azure Active Directory logins
(use a SQL Server login); check the server's TLS certificate unless `encrypt=strict` asks
(the default encrypts as `TrustServerCertificate=yes` does in Microsoft's drivers); bulk copy; or run in a browser
(a web page cannot open a TCP connection to SQL Server).

## Quick taste

```livecodescript
local sConn

on openStack
   put mssqlConnect("sql.example.com", "reports", field "password", "Sales", "login_timeout=10") into sConn
   if sConn is 0 then answer mssqlLastError()
end openStack

on showTopCustomers
   put mssqlQueryText(sConn, "SELECT TOP 20 name, city, total FROM dbo.customer_totals ORDER BY total DESC", 1) into field "report"
end showTopCustomers

on findOrders pCustomer
   local tStmt, tResult
   put mssqlPrepare(sConn, "SELECT id, placed, amount FROM dbo.orders WHERE customer = @p1 ORDER BY placed DESC") into tStmt
   get mssqlBindText(tStmt, 1, pCustomer)
   put mssqlStmtQuery(tStmt) into tResult
   put mssqlResultText(tResult, 1, 0, 1) into field "orders"   -- every row, with a heading
   mssqlResultFree tResult
   mssqlStmtFree tStmt
end findOrders

on closeStack
   get mssqlCloseAll()
end closeStack
```

[docs/getting-started.md](docs/getting-started.md) carries on from there.

## Status

Joined the suite on 2026-11-30. What has run, and where:

- **Natively**, on x86_64 Linux against SQL Server 2022 (the Linux container image): the smoke
  test (`tests/smoke_test.c`) calls every export of the shim, offline and against the server:
  a refused login in the server's words, encrypted connections, results of every SQL Server
  type read as text and as numbers, several result sets and PRINT messages, server errors,
  prepared statements with every kind of binding and an injection attempt bound as text, a
  stepped and a cancelled query, a 100,000-character value, stale and wrong-kind handles. It
  passes 134/0, clean under ASan/UBSan with no leaks.
- **On an engine**, the same day: `tests/engine-selftest.lc` ran on OXT-Beyond's headless
  Linux server engine (9.7.1-OXT, x86_64) over locally built libraries, against the same
  server, and passed 51/0: the module loaded, the shim found FreeTDS beside itself, and every
  public handler was called.
- **Release libraries (2026-12-01):** release run 46690429266 built and committed both files,
  `mssqlxt` and `freetds`, for the six desktop platforms and the four Android ABIs under
  `src/code/`. The same day the committed `x86_64-linux` pair passed the offline half of
  `tests/engine-selftest.lc` (15/0, no server given) on the same server engine.
- **As people install it**: the package from the suite's extensions site
  (`v2026.12.26.7`) passed `tests/engine-selftest.lc` on OXT-Beyond 0.2.8's server
  engines for Windows, Linux (x86_64 and ARM) and macOS (Apple silicon, and as an Intel
  program), 2026-12-26: 15 checks on each, none failed, which is the half that needs no
  server (the suite's run 52027642081). On 2026-12-27 OXT-Beyond 0.2.10's IDE on Windows,
  macOS and Linux (x86_64 and ARM) installed it, and it loaded, answered one call and was
  there again after a restart (run 52034978284). The suite repeats both after every
  release.
- **Not yet:** no engine but 64-bit Linux's has reached a server, none of 32 bits or on
  Android has loaded it, no IDE has made more than that one call, and no Azure SQL
  database has been tried: there, it is verified statically; needs an OXT pass.

## Building and testing

```sh
cmake -S . -B build -DMSSQLXT_BUILD_TESTS=ON -DCMAKE_BUILD_TYPE=Release && cmake --build build -j && (cd build && ctest)
cmake -S . -B build-asan -DMSSQLXT_BUILD_TESTS=ON -DMSSQLXT_SANITIZE=address -DCMAKE_BUILD_TYPE=Debug && cmake --build build-asan -j && (cd build-asan && ctest)
bash tools/run-gates.sh
```

A C compiler, CMake 3.22, OpenSSL's headers and libraries, and Python 3. With
`MSSQLXT_TEST_SERVER` set (for example `127.0.0.1,1433`, with `MSSQLXT_TEST_USER` and
`MSSQLXT_TEST_PASSWORD`) the tests also run against that server;
[docs/building.md](docs/building.md) shows how to start one in a container.

## Documentation

- [docs/getting-started.md](docs/getting-started.md) - connecting, the settings, reading
  results, prepared statements, long queries, messages and errors, the limits.
- [docs/api-reference.md](docs/api-reference.md) - every `mssql*` handler, generated from the
  binding's doc blocks.
- [docs/building.md](docs/building.md) - builds, the FreeTDS library, a test server, the gates.
- [CLAUDE.md](CLAUDE.md) - rules and gotchas for anyone changing this member.

## License

mssqlxt's own code is MIT (see [LICENSE](LICENSE)). FreeTDS, in its own library beside it, is
under the GNU LGPL 2.0 or later, and links OpenSSL (Apache 2.0) on most platforms;
[THIRD-PARTY-LICENSES.md](THIRD-PARTY-LICENSES.md) carries both notices, the LGPL in full, and
where the source of the FreeTDS library is.

<!-- ==== SUITE RELATIONSHIP BEGIN (generated by tools/sync-member-readmes.py in the xTalk suite from tools/member-registry.py and the carried-copy registries; do not edit inside the markers) ==== -->

## Relationship to the xTalk suite

mssqlxt is developed in the **xTalk suite** monorepo at https://github.com/SethMorrowSoftware/xtalk-suite, as its
`mssqlxt/` member, and PUBLISHED from there into this repository,
https://github.com/SethMorrowSoftware/mssqlxt: once a change lands on the suite's `main` and
the suite's gates pass, the suite's `tools/publish-members.py` replays it
here as a commit carrying a `Suite-Commit:` trailer that names the suite
commit it came from. The suite is the source of truth; this repository is
its published copy, one commit for each change to `mssqlxt/` that landed on
the suite's `main`.

**Contributing.** Please open issues and pull requests at the suite. A pull
request opened here is not lost - the suite brings it home with
`python3 tools/publish-members.py port mssqlxt --ref pull/<n>/head`, keeping its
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
