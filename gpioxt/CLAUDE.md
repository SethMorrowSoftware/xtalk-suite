# CLAUDE.md - gpioxt

Rules and gotchas for changing this member. The suite root's `CLAUDE.md` holds what is true
across members; inside gpioxt this file wins.

## What this is

GPIO pins, I2C and SPI for a Raspberry Pi or other Linux board, plus a simulator of all
three that is the whole library on Windows and macOS. Three layers:

- `src/third_party/lg/` - joan2937/lg 0.2.2 (tag `v0.2.2`, commit
  b959a17d723360e85648316757b02dbea9902feb), the thirteen sources of its Makefile's
  `OBJ_LGPIO` and their headers, UNCHANGED. Public domain (`UNLICENCE`). Never edit them:
  fix around them in the shim, or bump the whole vendored copy.
- `src/gpio_shim.c` - the flat C ABI (`gpx_*`, `GPX_ABI_VERSION`), the handle table, the
  event queue, every argument check, and the simulator.
- `src/gpioxt.lcb` - the public `gpio*` handlers. Its foreign block is one line per export.

## Rules

1. **Both backends take the same path to the refusal.** Every argument check is in the shim
   BEFORE the `if (s->sim)` fork, so the simulator refuses what hardware refuses with the
   same sentence. A check added inside one branch only is a stack that works on the desk and
   fails on the board (or the reverse). The line bookkeeping (`mode`, `tx`, debounce,
   watchdog) is the shim's for both.
2. **The alert callback only queues.** `alerts_callback` runs on lg's thread. It takes the
   lock, looks its chip up again by handle (so a chip closed a moment ago is not found),
   appends, and returns. It must never call out, format text into the shared buffers or
   touch `g_error`. `gpx_close` frees the slot under the lock and closes lg's handle AFTER
   releasing it.
3. **Stricter than lg, on purpose.** lg auto-claims a pin on first read or write. The shim
   refuses instead ("not claimed", "not an output"): a typo in a pin number should be a
   sentence, not a second pin quietly driven.
4. **Linux only means `GPX_HAVE_LG`.** CMake defines it when `CMAKE_SYSTEM_NAME` is Linux
   (not Android). Everything else in the shim is portable C11 with no thread and no lock.
   Do not add a platform header outside that guard.
5. **`src/gpio_v2_compat.h` is a binary contract, restated.** The release libraries are
   built in a manylinux_2_28 container whose kernel headers predate the GPIO v2 interface
   lg uses. The compat header supplies it there and ONLY there (it defines nothing when the
   system header has v2). `tests/uapi_compat_test.c` compares every size, offset, flag and
   ioctl number with the kernel's own on a machine that has both. Change one, run the other.
6. **One getter per statement.** Text out shares one buffer and bytes out share another; a
   second call replaces what the first returned. The binding copies at once (`textOf`,
   `lastBytes`). `gpx_spi_transfer` copies its input first because the caller may pass the
   last read's buffer straight back.
7. **The simulator's clock moves only when told** (`gpx_sim_advance`). That is what makes
   debounce and watchdog tests exact. Do not wire it to a real clock.
8. **An all-lower-case private name warns** under `lc-compile -Werror`, so every foreign
   handler has an underscore inside its name (`_line_read`, not `_read`).

## Done means

- `bash tools/run-gates.sh` passes (the static gate, shim coverage, the generated API
  reference, the manifest).
- `ctest` passes in a build with `-DGPIOXT_SANITIZE=address`, and the simulator-only build
  (compile `src/gpio_shim.c` alone, without `GPX_HAVE_LG`) passes the same two tests.
- `tests/engine-selftest.lc` prints `SUMMARY n 0` on a real engine.
- A shim export change bumps `GPX_ABI_VERSION` in the shim and in `checkABI()` (number and
  sentence), and the suite's release dispatch rebuilds the committed libraries.
- `python3 tools/build-api-reference.py` after any doc-block change.

## Honesty

No real pin has been driven by this member. Say so wherever status is stated, until a dated
record of a run on a board exists; then say exactly what that run exercised and no more.
The kernel `gpio-sim` and `i2c-stub` sections of the smoke test are real kernel lines and
real ioctls, and are not a board: they prove lg's calls reach the kernel and come back, not
that a pin changes voltage.

## Not here

- Serial ports: the engine's own `open driver` and `open file` reach `/dev/ttyAMA0`.
  lg's serial code is compiled (it is part of `OBJ_LGPIO`) and unbound.
- Hardware PWM, the Pi's clock pins, 1-Wire: lg does not do them.
- Group reads and writes, lg's wave transmit, notification pipes, the rgpiod daemon.
