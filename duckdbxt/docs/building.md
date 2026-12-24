# Building duckdbxt

## Dependencies

CMake 3.22+, a C++17 compiler (and a C compiler for the smoke test), Python 3 (DuckDB's build
runs it), and network access on the first configure: DuckDB is fetched from its repository at
the commit `CMakeLists.txt` pins. To build with no network, clone it yourself, check the
pinned commit out and pass `-DFETCHCONTENT_SOURCE_DIR_DUCKDB=<path>`. Nothing else is needed:
everything DuckDB uses is inside its own tree. Configuring corrects three faults in that source
(`src/duckdb_edits.cmake`), in a checkout given by hand too.

DuckDB is large. Its first build takes some minutes on a fast machine, longer on a slow one,
and a few GB of disk. It is built by its own CMake, through ExternalProject, into its own
folder of the build tree, always optimised; `CMakeLists.txt` says why.

## Build and test

```sh
cmake -S . -B build -DDUCKDBXT_BUILD_TESTS=ON -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
(cd build && ctest --output-on-failure)
```

That makes `build/duckdbxt.so` (`.dylib`, `.dll`) and runs `smoke` (`tests/smoke_test.c`),
which calls every export of the shim: databases in memory and on disk; CSV, Parquet and JSON
files written with `COPY` and read back; results read value by value and as text, lists and
structs included; prepared statements with every kind of binding; a query stepped to its
end, one interrupted, one cancelled and one left running when its database closes; rows in
from text, with a refused row rolling the rest back; and stale, zero and wrong-kind handles
refused by every export. It writes its files in the directory it is run from, under names
beginning `smoke`, and removes them.

On Linux and Android it runs `cgroup` too (`tests/cgroup_test.c`): a database opened where the
system refuses the process its own memory and processor limits, which Android does to apps and
which could end the app before `src/duckdb_edits.cmake`.

Under the sanitizers (a shim change is done when this is green):

```sh
cmake -S . -B build-asan -DDUCKDBXT_BUILD_TESTS=ON -DDUCKDBXT_SANITIZE=address -DCMAKE_BUILD_TYPE=Debug
cmake --build build-asan -j && (cd build-asan && ctest --output-on-failure)
```

The sanitizer flags reach the shim and the test, not DuckDB (an instrumented DuckDB is too
slow to test with); LeakSanitizer still sees every allocation DuckDB makes, so a result, a
statement or a running query the shim forgets to free is reported.

### One DuckDB build for several shim builds

Building DuckDB once per build tree is slow. Build it once, then point the other trees at it:

```sh
cmake -S . -B build -DDUCKDBXT_BUILD_TESTS=ON -DCMAKE_BUILD_TYPE=Release && cmake --build build -j
cmake -S . -B build-asan -DDUCKDBXT_BUILD_TESTS=ON -DDUCKDBXT_SANITIZE=address \
      -DCMAKE_BUILD_TYPE=Debug -DDUCKDBXT_DUCKDB_BUILD=$PWD/build/duckdb-build
```

The folder must be a build of the pinned commit made with this file's options; nothing checks
that it is.

## What is compiled in

DuckDB's core functions and Parquet (in every DuckDB build) and JSON
(`src/duckdbxt_extensions.cmake`). Loading or installing any other extension is compiled out
(`DISABLE_EXTENSION_LOAD`): `INSTALL` would download code and `LOAD` would run a file from
disk. The Excel extension is not built (it needs vcpkg packages); Excel files go in through
xlsxt.

The library exports `ddx_*` and nothing else: `src/duckdbxt.map` for GNU ld, the same pattern
as an exported-symbols list for Apple's linker, `__declspec(dllexport)` on Windows. On Linux
libstdc++ and libgcc are linked in statically, on Windows the static C runtime, on Android
`c++_static`, so the library needs nothing beside it.

## Size

About 53 MB on x86_64 Linux as built, 44 MB stripped. A universal mac library holds two
architectures. Every committed file must stay under GitHub's 100 MB limit; check the sizes
first after a pin bump.

## Platforms

The six desktop platforms and four Android ABIs of the suite: `x86_64-linux`, `x86-linux`,
`arm64-linux`, `x86_64-win32`, `x86-win32`, `universal-mac` (macOS 10.15 and up, arm64 from
11.0) and `arm64-android`, `armv7-android`, `x86_64-android`, `x86-android` (API 21; through
the suite's `tools/build-android.sh duckdbxt <abi>-android`). DuckDB's own CMake is handed
the toolchain, the Android ABI and platform, the mac architectures and the compilers.

### The web

Not built: configuring with Emscripten stops with a message. DuckDB does compile to
WebAssembly (duckdb-wasm), but OXT-Beyond's web engine links a member's archive into its own
module, which would put tens of megabytes of DuckDB into every web stack, and DuckDB wants
threads a browser page may not have. A web build would need DuckDB built single-threaded with
Emscripten, a size the web engine accepts, and a decision that it is worth it.

## The engine self-test

`tests/engine-selftest.lc` runs on OXT-Beyond's headless server engine over a built library:

```sh
lc-compile -Werror --modulepath <engine>/modules/lci --modulepath out --output out/duckdbxt.lcm src/duckdbxt.lcb
server-community tests/engine-selftest.lc out/duckdbxt.lcm build/duckdbxt <a folder it may write in>
```

The second argument is the library's path without its extension. It prints PASS and FAIL
lines and a `SUMMARY passed failed` line, and exits non-zero on any failure. Part of it is
generated: a sweep that calls every public handler once (`tools/check-lcb-signatures.py
--write`).

## The gates

```sh
bash tools/run-gates.sh
```

`tools/run-gates.sh` is the member's whole compiler-free list. After changing the shim's
exports, run `python3 tools/check-smoke-coverage.py --write` (the smoke test's declaration
block) and `python3 tools/check-lcb-signatures.py --write` (the engine sweep); after changing
a doc block, `python3 tools/build-api-reference.py`. A pin bump starts in a fresh build folder,
because the fetched source is edited there; `src/duckdb_edits.cmake` stops the configure when a
text it corrects has moved, and DuckDB 2.0 needs none of it. After bumping the pin, change the commit
and version in `CMakeLists.txt`, `THIRD-PARTY-LICENSES.md`, the smoke test, the engine
self-test and the binding's example together: `tools/check-pins.py` names whichever was
missed, and with `--source <checkout>` it also reads the fetched tree (its commit, and every
`third_party` folder against the licence file).

## Release libraries

The libraries under `src/code/` come from the suite's `release-binaries.yml` dispatch, never
from a developer's machine.
