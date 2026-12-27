# gpioxt

**The pins of a Raspberry Pi, for OpenXTalk / the xTalk family.**

gpioxt lets xTalk script switch lights, read buttons, dim lamps, turn servos and talk to
sensor chips over I2C and SPI, on a Raspberry Pi or any Linux board with a GPIO character
device. It comes with a **simulator** that runs on every platform, so a stack can be written
and tried on a laptop and then carried to the board. It wraps
[joan2937/lg](https://github.com/joan2937/lg) (public domain) behind the family's flat C shim
and a thin LCB layer:

```
joan2937/lg 0.2.2 (its library half, vendored)      the kernel's GPIO, I2C and SPI
   |- C shim   src/gpio_shim.c  ->  gpioxt.{so,dll,dylib}     (ABI: gpx_*, v1)
        |- LCB binding  src/gpioxt.lcb    (org.openxtalk.library.gpioxt; public gpio*)
```

## What it can do

- **Outputs**: make a pin an output and set it high or low.
- **Inputs**: read a pin, with the board's pull-up or pull-down resistor.
- **Events**: watch a pin, and every change (rising, falling or both) waits in a queue with
  the time it happened, however brief. Debounce for buttons; a watchdog that reports silence.
- **PWM, servos, pulse trains**: software-timed, for dimming, motor speed and hobby servos.
- **I2C**: bytes, words and blocks to and from a device's registers, or straight to it.
- **SPI**: transfers of up to 65536 bytes.
- **A simulator** of all three (a chip of pins, an I2C device of 256 registers, an SPI
  loopback) with the same calls and the same refusals, on Windows, macOS and Linux. The
  stack plays the outside world: `gpioSimDrive` presses the button, `gpioSimOutput` says what
  the lamp would be doing, `gpioSimAdvance` moves the clock.
- **The family's rules.** lg reports a pin's changes on a thread of its own; the shim only
  queues them, and the stack reads the queue from its own timer, so nothing calls script
  from another thread (rule 1). The shim is C and nothing throws (rule 2). A chip or a
  device is a generation-tagged integer handle, and a stale one is a harmless no-op (rule 4).

## Quick taste

A button on GPIO 27 (wired to ground) lights an LED on GPIO 17:

```livecodescript
local sChip

on openStack
   put gpioOpen(0) into sChip
   if sChip is 0 then put gpioOpenSimulator(28) into sChip -- no board here: simulate one
   get gpioSetOutput(sChip, 17, false)
   get gpioWatch(sChip, 27, "both", "up")
   get gpioSetDebounce(sChip, 27, 5000)
   send "checkPins" to me in 50 milliseconds
end openStack

on checkPins
   local tEvent
   repeat
      put gpioNextEvent(sChip) into tEvent
      if tEvent["kind"] is empty then exit repeat
      if tEvent["gpio"] is 27 then get gpioWrite(sChip, 17, tEvent["kind"] is "low")
   end repeat
   send "checkPins" to me in 50 milliseconds
end checkPins

on closeStack
   gpioClose sChip
end closeStack
```

[docs/getting-started.md](docs/getting-started.md) carries on from there.

## Platforms

Real pins: **Linux** (64-bit ARM for a Raspberry Pi 3, 4, 5 or Zero 2 running a 64-bit
system; 64-bit and 32-bit x86 for PC-shaped boards), on a kernel of 5.10 or later. The
simulator alone: **Windows and macOS**, where `gpioHasHardware()` is false. Not Android (an
app has no GPIO device to open) and not the web.

Pins are numbered as the board's chip numbers them. On a Raspberry Pi those are the "GPIO"
numbers of its pinout, not positions on the header.

## Status

Joined the suite on 2026-12-06. What has run, and where:

- **Natively**, on x86_64 Linux: the smoke test calls every export of the shim on the
  simulator (pins and pulls, events in order with their times, debounce, watchdog, a flood
  of 10100 changes, PWM, servo, pulses, I2C registers and raw transfers, SPI, 64 handles,
  every refusal, dead handles), 438 checks, clean under ASan/UBSan with no leak, in both
  builds: with lg compiled in, and the simulator-only build Windows and macOS get. A second
  test (`tests/fuzz_test.c`) makes random calls with random arguments. A third
  (`tests/uapi_compat_test.c`) holds the kernel-interface header this member carries for old
  build machines to the kernel's own, size by size.
- **On an engine**, the same day: `tests/engine-selftest.lc` ran on OXT-Beyond's headless
  Linux server engine (9.7.1-OXT, x86_64) over a locally built library: 90 checks, none
  failed. It loaded the module, passed the ABI check, drove the simulator through every
  kind of call, read events and pin states as arrays, carried every byte value both ways
  through I2C and SPI, and called every public handler once.
- **As people install it**, on 2026-12-26: the package from the suite's extensions site
  (`v2026.12.26.6`) passed the same self-test on OXT-Beyond 0.2.8's server engines for Linux
  (x86_64 and ARM), Windows and macOS (Apple silicon, and as an Intel program): 90 checks on
  each, on the simulator, none failed (the suite's `published-selftests.yml`, run 52009337041).
  On 2026-12-27 OXT-Beyond 0.2.10's IDE on Windows, macOS and Linux (x86_64 and ARM) installed
  the next release's (`v2026.12.26.7`), and it loaded, answered one call and was there again
  after a restart (run 52034978284). The suite repeats both after every release. The libraries
  in it are the ones in `src/code/`, from a release build of 2026-12-06.
- **Not yet: no real pin.** No Raspberry Pi and no other board has run this. The path from
  the shim through lg to the kernel is compiled and its refusals are tested (a chip, a bus
  or a device that is not there), and the native test drives real kernel lines when a CI
  machine can load the kernel's own `gpio-sim` and `i2c-stub` test devices, but no LED has
  lit. An IDE has made the one call above and no more. Beyond the records above it is verified
  statically; needs an OXT pass on a Raspberry Pi.

## Building and testing

```sh
cmake -S . -B build -DGPIOXT_BUILD_TESTS=ON -DCMAKE_BUILD_TYPE=Release && cmake --build build -j && (cd build && ctest)
cmake -S . -B build-asan -DGPIOXT_BUILD_TESTS=ON -DGPIOXT_SANITIZE=address && cmake --build build-asan -j && (cd build-asan && ctest)
bash tools/run-gates.sh
```

A C compiler and CMake 3.22 are all it needs; nothing is fetched.
[docs/building.md](docs/building.md) has the details.

## Documentation

- [docs/getting-started.md](docs/getting-started.md) - wiring, outputs, inputs, events, PWM,
  servos, I2C, SPI, the simulator, what goes wrong on a real board.
- [docs/api-reference.md](docs/api-reference.md) - every `gpio*` handler, generated from the
  binding's doc blocks.
- [docs/building.md](docs/building.md) - builds, sanitizers, the tests, the gates.
- [CLAUDE.md](CLAUDE.md) - rules and gotchas for anyone changing this member.

## License

MIT (see [LICENSE](LICENSE)). joan2937/lg is public domain (the Unlicense); its text is in
the same file.

<!-- ==== SUITE RELATIONSHIP BEGIN (generated by tools/sync-member-readmes.py in the xTalk suite from tools/member-registry.py and the carried-copy registries; do not edit inside the markers) ==== -->

## Relationship to the xTalk suite

gpioxt is developed in the **xTalk suite** monorepo at https://github.com/SethMorrowSoftware/xtalk-suite, as its
`gpioxt/` member, and PUBLISHED from there into this repository,
https://github.com/SethMorrowSoftware/gpioxt: once a change lands on the suite's `main` and
the suite's gates pass, the suite's `tools/publish-members.py` replays it
here as a commit carrying a `Suite-Commit:` trailer that names the suite
commit it came from. The suite is the source of truth; this repository is
its published copy, one commit for each change to `gpioxt/` that landed on
the suite's `main`.

**Contributing.** Please open issues and pull requests at the suite. A pull
request opened here is not lost - the suite brings it home with
`python3 tools/publish-members.py port gpioxt --ref pull/<n>/head`, keeping its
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

- `tools/check-livecodescript.py`, `tools/check-shim-coverage.py`, `tools/test-shim-coverage.py`: byte-identical copies of the family's unified tooling, held identical across members by the suite's `tools/check-checker-drift.py` and fixture-tested there by `tools/test-checker.py`.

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
