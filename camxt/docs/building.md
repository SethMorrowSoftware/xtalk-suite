# Building camxt

A C++17 compiler and CMake 3.22. openpnp-capture is vendored under
`src/third_party/openpnp-capture`. On Linux the build also fetches libjpeg-turbo from
GitHub at a pinned commit (git and a network are needed for the first configure) and
builds it statically, without assembly, so it needs no NASM.

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DCAMXT_BUILD_TESTS=ON
cmake --build build -j
(cd build && ctest --output-on-failure)
```

The result is ONE library under its bare name: `build/camxt.so` (Linux), `camxt.dylib`
(macOS) or `camxt.dll` (Windows). On Linux it needs nothing but the C library at run time:
the C++ runtime and libjpeg-turbo are inside it.

## What each system compiles

| System | Camera code | Links |
|---|---|---|
| Linux | `linux/` (Video4Linux2), MJPEG through libjpeg-turbo | pthreads |
| Windows | `win/` (DirectShow) | strmiids, ole32, oleaut32, uuid |
| macOS | `mac/` (AVFoundation, Objective-C++) and `src/cam_mac.mm` | AVFoundation, Foundation, CoreMedia, CoreVideo, Accelerate, IOKit |

`-DCAMXT_SIMULATOR_ONLY=ON` leaves all of that out: the library is then the simulated
camera alone, `src/cam_shim.cpp` its only source. The tests pass on both kinds.

`-DFETCHCONTENT_SOURCE_DIR_LIBJPEG=<checkout>` builds from a local copy of libjpeg-turbo
instead of fetching.

## Sanitizers

```sh
cmake -S . -B build-asan -DCAMXT_BUILD_TESTS=ON -DCAMXT_SANITIZE=address
cmake --build build-asan -j && (cd build-asan && ctest --output-on-failure)
```

ASan and UBSan, gcc or clang. Both tests must end with no report and no leak.

## The tests

| Test | What it proves |
|---|---|
| `tests/smoke_test.c` | Every export, on the simulated camera: frames on its clock, every pixel in each layout, mirror, flip, shrink, settings, fed pictures, refusals, handles. Then every real camera the machine has. |
| `tests/fuzz_test.c` | Random calls with random arguments, 60 seeds: no crash, no out-of-bounds read, no leak. `camxt_fuzz 17` runs seed 17 again. |
| `tests/engine-selftest.lc` | The binding, on a real engine: `server-community tests/engine-selftest.lc camxt.lcm build/camxt` must print `SUMMARY n 0`. |

A machine with no camera passes: the real-camera section says it did not run. With
`CAMXT_TEST_REQUIRE_CAMERA=1` in the environment, no camera (or no frame from the first
one) is a failure.

### A real capture device without a camera

Linux has a test driver, `vivid`, that is a Video4Linux2 capture device to a program:

```sh
sudo bash tests/kernel-cam.sh build/camxt_smoke
```

loads it, runs the smoke test requiring a camera, and unloads it. Where the kernel has
no such module the script says so and runs the test without. The suite's native lane
does this on its Linux runner.

## The gates

```sh
bash tools/run-gates.sh
```

Compiler-free: the script gate, shim coverage (every export called by the smoke test and
bound once; every public handler in the engine sweep; one ABI number), the generated API
reference, and the manifest of committed libraries.

## Compiling the binding

```sh
lc-compile --modulepath <engine>/modules/lci --output camxt.lcm src/camxt.lcb
```
