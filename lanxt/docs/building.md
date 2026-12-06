# Building lanxt

## Dependencies

CMake 3.22+ and a C11 compiler. Nothing is fetched: mjansson/mdns is one header, vendored at
`src/third_party/mdns/mdns.h` (version 1.4.3, unchanged). On Windows the library links
`ws2_32` and `iphlpapi`, which are part of the system.

## Build and test

```sh
cmake -S . -B build -DLANXT_BUILD_TESTS=ON -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
(cd build && ctest --output-on-failure)
```

That makes `build/lanxt.so` (`.dylib`, `.dll`) and runs two tests:

- `smoke` (`tests/smoke_test.c`) calls every export of the shim. Almost all of it runs on
  loopback contexts, which need no network and behave the same everywhere: a service
  announced and found, a late joiner, a change, a goodbye, a record whose time runs out,
  packets built by hand, damaged packets, dead handles. Its last section opens a network
  context and tries real multicast, and prints what it saw as `NOTE network:` lines. A
  machine with no network or no multicast is not a failure unless `LANXT_REQUIRE_NETWORK=1`
  is set.
- `fuzz` (`tests/fuzz_test.c`) makes random calls with good and bad arguments and throws
  random and damaged DNS packets at the contexts. `lanxt_fuzz <seed>` runs one seed.

Under the sanitizers (a shim change is done when this is green):

```sh
cmake -S . -B build-asan -DLANXT_BUILD_TESTS=ON -DLANXT_SANITIZE=address
cmake --build build-asan -j && (cd build-asan && ctest --output-on-failure)
```

The sanitizers cover mdns.h too, since it is compiled into the shim, and the leak check at
exit is part of the test.

## 32-bit x86

`-DCMAKE_C_FLAGS=-m32` (with gcc's multilib installed) builds the 32-bit library.

## The engine self-test

`tests/engine-selftest.lc` runs on OXT-Beyond's headless server engine over a built library:

```sh
lc-compile -Werror --modulepath <engine>/modules/lci --modulepath out --output out/lanxt.lcm src/lanxt.lcb
server-community tests/engine-selftest.lc out/lanxt.lcm build/lanxt
```

The second argument is the library's path without its extension. It prints PASS and FAIL
lines, `INFO network:` lines for what the real network did, and a `SUMMARY passed failed`
line, and exits non-zero on any failure.

## The gates

```sh
bash tools/run-gates.sh
```

`tools/run-gates.sh` is the member's whole compiler-free list. After changing a doc block,
run `python3 tools/build-api-reference.py`.

## Release libraries

The libraries come from the suite's `release-binaries.yml` dispatch, never from a developer's
machine. On macOS, `-DCMAKE_OSX_ARCHITECTURES="arm64;x86_64"` builds both architectures in
one pass and the tests run the Intel half with `arch -x86_64 build/lanxt_smoke`.

There is no Android library and no web archive (the README says why).
