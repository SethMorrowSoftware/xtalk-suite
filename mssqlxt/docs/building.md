# Building mssqlxt

## What is built

`CMakeLists.txt` builds two libraries into the build folder, side by side, as they ship:

- `freetds.<ext>`: FreeTDS's DB-Library (`sybdb`), from the commit `CMakeLists.txt` pins,
  fetched with FetchContent and built by FreeTDS's own CMake through ExternalProject, always
  Release, linked against OpenSSL. Before it builds, `src/freetds/prepare.cmake` edits
  FreeTDS's `CMakeLists.txt` (no Kerberos, a real iconv, OpenSSL required) and copies in the five
  headers FreeTDS would otherwise generate with Perl and gperf, so no platform needs either.
- `mssqlxt.<ext>`: the shim, compiled against FreeTDS's public headers only. It links nothing
  of FreeTDS; it loads `freetds.<ext>` from its own folder at run time.

```sh
cmake -S . -B build -DMSSQLXT_BUILD_TESTS=ON -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
(cd build && ctest --output-on-failure)
```

Needs a C compiler, CMake 3.22, git (to fetch FreeTDS) and OpenSSL's headers and libraries
(`libssl-dev` on Debian and Ubuntu). Point CMake at a particular OpenSSL with
`-DOPENSSL_ROOT_DIR=...`; it is handed down to FreeTDS's build. On Windows FreeTDS has no
Schannel, so OpenSSL is needed there too (the release builds take vcpkg's, static).

`-DFETCHCONTENT_SOURCE_DIR_FREETDS=<checkout>` builds from a local FreeTDS checkout; it must
be a clean one at the pinned commit, because `prepare.cmake` edits it in place and refuses
text it has already edited. `-DMSSQLXT_FREETDS_BUILD=<folder>` reuses a finished FreeTDS
build (another build folder's `freetds-build`) for another build of the shim.

## Sanitizers

```sh
cmake -S . -B build-asan -DMSSQLXT_BUILD_TESTS=ON -DMSSQLXT_SANITIZE=address -DCMAKE_BUILD_TYPE=Debug
cmake --build build-asan -j && (cd build-asan && ctest --output-on-failure)
```

ASan and UBSan instrument the shim and the test, not FreeTDS.

## A SQL Server to test against

The tests run offline, and against a server when one is named. SQL Server 2022 for Linux runs
in a container:

```sh
docker run -d --name mssql -e ACCEPT_EULA=Y -e 'MSSQL_SA_PASSWORD=<a strong password>' \
    -p 1433:1433 mcr.microsoft.com/mssql/server:2022-latest
export MSSQLXT_TEST_SERVER=127.0.0.1,1433 MSSQLXT_TEST_USER=sa MSSQLXT_TEST_PASSWORD='<that password>'
(cd build && ctest --output-on-failure)
```

The server takes some seconds to start; the smoke test's first connection waits up to 20.
`MSSQLXT_REQUIRE_SERVER=1` turns a missing `MSSQLXT_TEST_SERVER` into a failure, so a lane
that starts a server cannot pass by not reaching it. The tests use only temporary tables.

## The engine self-test

`tests/engine-selftest.lc` runs the binding on OXT-Beyond's headless server engine (its header
has the command): compile `src/mssqlxt.lcb` with that release's `lc-compile -Werror`, and run
it with the folder that holds both libraries. The same server variables apply.

## The gates

```sh
bash tools/run-gates.sh
```

Compiler-free. `tools/check-pins.py --source <the fetched FreeTDS>` is the native lane's: it
checks the checkout is the pinned commit and makes the five generated headers again (perl
and gperf) to compare with `src/freetds/generated/`.

## Bumping FreeTDS

Change `MSSQLXT_FREETDS_COMMIT` and its version comment and the table line in
`CMakeLists.txt`, and the version in `THIRD-PARTY-LICENSES.md`, the two tests and the
binding's doc block (`tools/check-pins.py` names each one it finds stale). Regenerate
`src/freetds/generated/` from the new checkout (as `check-pins.py` does, then make each
file's stamp line neutral), re-read every edit in `src/freetds/prepare.cmake` (each fails the
build if its text moved), and run the tests against a server.

## No web build

A browser page cannot open a TCP connection to SQL Server, so there is nothing for FreeTDS to
talk over; `CMakeLists.txt` refuses Emscripten. A web stack reaches SQL Server through a
server of its own (an HTTP API in front of the database).
