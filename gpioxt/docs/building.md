# Building gpioxt

A C compiler and CMake 3.22. Nothing is fetched: joan2937/lg is vendored under
`src/third_party/lg`.

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DGPIOXT_BUILD_TESTS=ON
cmake --build build -j
(cd build && ctest --output-on-failure)
```

The result is ONE library under its bare name: `build/gpioxt.so` (Linux), `gpioxt.dylib`
(macOS) or `gpioxt.dll` (Windows).

## Two kinds of build

- **Linux**: lg is compiled in (`GPX_HAVE_LG`) and the library reaches real pins, and has
  the simulator too. It links pthreads.
- **Windows and macOS**: the simulator alone. `src/gpio_shim.c` is the only source.

To build the second kind on Linux (it is what the tests are run against as well):

```sh
gcc -std=c11 -shared -fPIC src/gpio_shim.c -o /tmp/gpioxt.so
```

## Old kernel headers

lg uses the GPIO "v2" interface of Linux 5.10. `src/gpio_v2_compat.h` is force-included into
lg's sources and supplies that interface when the build machine's `<linux/gpio.h>` is older
(the suite's release container is). On a newer machine it defines nothing. The `uapi` test
is built where the system header has v2 and compares the two.

## Sanitizers

```sh
cmake -S . -B build-asan -DGPIOXT_BUILD_TESTS=ON -DGPIOXT_SANITIZE=address
cmake --build build-asan -j && (cd build-asan && ctest --output-on-failure)
```

ASan and UBSan, gcc or clang. Both tests must end with no report and no leak.

## The tests

| Test | What it proves |
|---|---|
| `tests/smoke_test.c` | Every export, on the simulator: answers, events, timings, bytes, refusals, handles. Then hardware where the environment names some. |
| `tests/fuzz_test.c` | Random calls with random arguments, 60 seeds: no crash, no out-of-bounds read, no leak. `gpioxt_fuzz 17` runs seed 17 again. |
| `tests/uapi_compat_test.c` | The compat header against the kernel's own. |
| `tests/engine-selftest.lc` | The binding, on a real engine: `server-community tests/engine-selftest.lc gpioxt.lcm build/gpioxt` must print `SUMMARY n 0`. |

### Real kernel lines without a board

Linux has test devices that behave like hardware. With them loaded, the smoke test's last
section drives real lines through lg and the kernel:

```sh
sudo modprobe gpio-sim     # then make a chip of 8 lines through configfs (see the kernel's gpio-sim docs)
sudo modprobe i2c-stub chip_addr=0x1d
GPIOXT_TEST_CHIP=<n> GPIOXT_TEST_SIM_DIR=/sys/devices/platform/gpio-sim.0/gpiochip<n> \
GPIOXT_TEST_I2C=<bus>:0x1d  build/gpioxt_smoke
```

The suite's native lane does this where the runner's kernel has the modules, and says so
when it has not.

## The gates

```sh
bash tools/run-gates.sh
```

Compiler-free: the script gate, shim coverage (every export called by the smoke test and
bound once; every public handler in the engine sweep; one ABI number), the generated API
reference, and the manifest of committed libraries.

## Compiling the binding

```sh
lc-compile --modulepath <engine>/modules/lci --output gpioxt.lcm src/gpioxt.lcb
```
