# Building jsxt

## Dependencies

CMake 3.22+, a C11 compiler, and network access on the first configure: QuickJS-ng is fetched
from its repository at the commit `CMakeLists.txt` pins (`JSXT_QUICKJS_COMMIT`, the v0.18.0
tag). To build with no network, clone QuickJS-ng yourself, check that commit out and pass
`-DFETCHCONTENT_SOURCE_DIR_QUICKJS=<path>`. Nothing else is needed on any platform.

QuickJS-ng's own CMake is not used. The engine is four C files (`quickjs.c`, `libregexp.c`,
`libunicode.c`, `dtoa.c`), compiled here as an object library with the definitions its own
build gives them. `quickjs-libc.c` (files, processes, the `std` and `os` modules) is left out
on purpose: a script in jsxt can reach nothing outside its context. On Windows the compiler
is MSVC with `/experimental:c11atomics` (Visual Studio 2022 17.5 or later), as QuickJS-ng's
own build uses.

## Build and test

```sh
cmake -S . -B build -DJSXT_BUILD_TESTS=ON -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
(cd build && ctest --output-on-failure)
```

That makes `build/jsxt.so` (`.dylib`, `.dll`) and runs two tests:

- `smoke` (`tests/smoke_test.c`) calls every export of the shim and checks the results:
  values both ways, errors, the time, memory and stack limits, modules, timers, promises,
  events and dead handles.
- `fuzz` (`tests/fuzz_test.c`) makes random calls with scripts glued from fragments (valid,
  damaged, endless, throwing), random bytes and wrong lengths. `jsxt_fuzz <seed>` runs one
  seed.

Under the sanitizers (a shim change is done when this is green):

```sh
cmake -S . -B build-asan -DJSXT_BUILD_TESTS=ON -DJSXT_SANITIZE=address
cmake --build build-asan -j && (cd build-asan && ctest --output-on-failure)
```

The sanitizers cover QuickJS too, not only the shim, and the leak check at exit is part of
the test: a context closed with timers, events or a pending promise in it must free them.

## 32-bit x86

`-DCMAKE_C_FLAGS=-m32` (with gcc's multilib installed) builds the 32-bit library.

## The web (wasm32-emscripten)

```sh
emcmake cmake -S . -B build-web -DJSXT_BUILD_TESTS=ON
cmake --build build-web -j && (cd build-web && ctest --output-on-failure)
```

A browser loads no library, so the web build is a static archive, `jsxt.a`, for OXT-Beyond's
web engine to link in: the shim, QuickJS, and a generated table of the symbols the binding
names (`jsxt_web_exports`). The two tests run against that archive under node. No web engine
has linked it yet.

## The engine self-test

`tests/engine-selftest.lc` runs on OXT-Beyond's headless server engine over a built library:

```sh
lc-compile -Werror --modulepath <engine>/modules/lci --modulepath out --output out/jsxt.lcm src/jsxt.lcb
server-community tests/engine-selftest.lc out/jsxt.lcm build/jsxt
```

The second argument is the library's path without its extension. It prints PASS and FAIL
lines and a `SUMMARY passed failed` line, and exits non-zero on any failure.

## The gates

```sh
bash tools/run-gates.sh
```

`tools/run-gates.sh` is the member's whole compiler-free list. After changing a doc block,
run `python3 tools/build-api-reference.py`.

## Release libraries

The desktop and Android libraries come from the suite's `release-binaries.yml` dispatch, never
from a developer's machine. The web archive is the exception every member shares: it is built
by hand with the Emscripten version OXT-Beyond's web engine is built with (6.0.12), placed in
`src/code/wasm32-emscripten/` by the build, and committed with its `MANIFEST.sha256` line.

On macOS, `-DCMAKE_OSX_ARCHITECTURES="arm64;x86_64"` builds both architectures in one pass
(QuickJS has no per-architecture source files) and the tests run the Intel half with
`arch -x86_64 build/jsxt_smoke`.
