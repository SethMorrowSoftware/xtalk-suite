# serialxt

**Serial ports for OpenXTalk / the xTalk family.**

serialxt lets xTalk script talk to an Arduino or another board on USB, a USB-to-serial
adapter, a Bluetooth serial device or a built-in COM port: it lists the ports with what is
plugged into each, reads whole lines or raw bytes without ever blocking, writes in the
background, sets and watches the signal lines, and says when a device is pulled out. It
comes with **simulated ports** (a loopback plug, a cable, and a small board that behaves
like an Arduino sketch) that run on every platform, so a stack can be written, tried and
tested with nothing plugged in.

It wraps no library. The shim talks to each system's own serial interface directly:

```
termios (Linux, macOS)   the Win32 communications API (Windows)   the simulated ports
   |- C shim   src/serial_shim.c + one backend  ->  serialxt.{so,dll,dylib}   (ABI: srx_*, v1)
        |- LCB binding  src/serialxt.lcb    (org.openxtalk.library.serialxt; public serial*)
```

## What it can do

- **Find the port.** `serialPorts()` lists them; `serialPortInfo` says what each is (its
  description, maker, product, serial number, USB numbers, where it is plugged in);
  `serialFindPorts("Arduino")` or `serialFindPorts("2341:0043")` finds one by what it is,
  not by a COM number that changes; `serialPortsChanged()` says when something was plugged
  in or pulled out.
- **Read without waiting.** Every call returns at once with what has arrived.
  `serialReadLine` hands over one whole line at a time, however the bytes were chunked on
  the way; `serialRead` gives bytes as binary data, every value intact; `serialReadText`
  reads UTF-8 and waits for the rest of a character that has only half arrived.
- **Write in the background.** `serialWrite` and `serialWriteText` queue and return;
  `serialWritePending` and a "sent" event say when it has all gone.
- **Any speed and shape.** 50 to 20,000,000 baud (250000 for DMX, 31250 for MIDI, 74880
  for an ESP8266's boot messages), 5 to 8 data bits, every parity, 1 or 2 stop bits,
  hardware or software flow control.
- **The signal lines.** Set DTR and RTS (DTR off and on restarts most Arduino boards), send
  a break, read CTS, DSR, DCD and RING, and get each change as an event.
- **Events and counts.** Line changes, framing and parity errors, overruns, a full buffer,
  "sent", and "lost" when the device is gone, each with its time, read from a queue on the
  stack's own timer. `serialStatus` keeps the counts.
- **Simulated ports**, the same calls and the same refusals with no device:
  `sim:loopback` sends back what it is sent, `sim:link-a` and `sim:link-b` are two ends of a
  cable, and `sim:board` is a small board that says READY, sends readings and answers
  commands. `serialSimStep` moves a simulated port's clock, so a test gets the same bytes
  at the same moments every run, and `serialSimInject` unplugs it or damages a byte.
- **The family's rules.** Each open port has one thread that only moves bytes and queues
  events; the stack reads the queue from its own timer, so nothing calls script from
  another thread (rule 1). The shim is C and nothing throws (rule 2). A port is a
  generation-tagged integer handle, and a stale one is a harmless no-op (rule 4).

## Install

Download the `serialxt` package, an `.lce` file, from the
[extensions site](https://sethmorrowsoftware.github.io/xtalk-suite/#serialxt), open **Tools >
Extension Manager**, click **+** and choose it. The native library is inside it, one per
platform. [docs/getting-started.md](docs/getting-started.md) goes on from there.

## Quick taste

Find an Arduino, open it, and show every line it sends:

```livecodescript
local sPort = 0

on openStack
   local tName
   put line 1 of serialFindPorts("Arduino") into tName
   if tName is empty then put "sim:board" into tName   -- nothing plugged in: a simulated one
   put serialOpen(tName, 9600) into sPort
   if sPort is 0 then
      answer serialLastError()
      exit openStack
   end if
   send "readPort" to me in 100 milliseconds
end openStack

on readPort
   repeat while serialLineCount(sPort) > 0
      put serialReadLine(sPort) & return after field "monitor"
   end repeat
   if serialIsOpen(sPort) then send "readPort" to me in 100 milliseconds
end readPort

on closeStack
   serialClose sPort
end closeStack
```

To send a command: `get serialWriteText(sPort, "LED ON" & return)`.
[docs/getting-started.md](docs/getting-started.md) carries on from there.

## The demo

`examples/serial-bench.livecodescript`, **Serial Bench**, is a serial monitor and a plotter
in one window. It opens on the simulated board and plays five scenes (readings drawn as
they arrive, commands and their answers, the signal lines, the wrong speed, the board
unplugged and opened again), then hands the port over: buttons that ask the board, a line
that sends what you type, and a list of the simulated ports and this computer's own. A real
port is opened only when you click it, and is sent only what you type or click. Without
serialxt installed the window still opens, says so, and plays the scenes as a recording.

Open it from the suite's `start-here.livecodescript`, or paste the file into a new stack's
stack script, apply, then close the stack and open it again.

## The sketch

`examples/serialxt-board/serialxt-board.ino` is an Arduino sketch (Uno, Nano, Mega) that
makes a real board speak the language of the simulated one: READY, a reading every second,
and the same answers to PING, LED ON, LED OFF, LED?, RATE, ID, ECHO and HELP. A stack
written against `sim:board` then talks to the board with only the port's name changed, and
Serial Bench draws the board's readings when its port is clicked. Nothing needs wiring.

## The engine's own serial ports

The engine has always had serial ports of its own: `open driver`, `read from driver`,
`write to driver` and `the serialControlString`. serialxt changes none of that. It adds no
command and overrides no word of the language; every handler it has is a new function
named `serial...`, so a stack that uses `open driver` works exactly as before, with
serialxt installed or not.

What it adds to them: the list of ports with what each one is, reading that never blocks,
whole lines, events (a line changed, a byte was damaged, the device is gone), the signal
lines, any speed, and ports that need no hardware. Open one port with one of the two at a
time: serialxt asks the system for a port for itself alone, and two readers of one port
each get some of its bytes.

## Platforms

**Windows** (x86, x86_64), **macOS** (universal: arm64 and x86_64, 10.15 or later) and
**Linux** (x86, x86_64, arm64, which includes a Raspberry Pi's own serial pins and
anything on its USB).

- On Linux a user must be allowed to open the device: in the `dialout` group on Debian,
  Ubuntu and Raspberry Pi OS, `uucp` on Arch. The system gives a board to that group a
  moment after it was plugged in; `serialOpen` waits for that, up to a second.
- macOS does not count framing errors, parity errors, breaks or overruns, so those four
  events are not reported there, and it takes neither "mark" nor "space" parity. Windows
  says that one happened and not how many bytes it hit, so there each report counts one.
- **Not Android.** An app has no serial device file to open there: USB serial goes through
  Android's USB host API in Java, behind a permission dialog, which is another design.
- **Not the web.** A build over the browser's Web Serial (Chromium only) is not written.
  On any system with no backend the library is the simulated ports alone.

## Status

Joined the suite on 2026-12-26. What has run, and where:

- **Natively**, on x86_64 Linux: the smoke test calls every export of the shim. On the
  simulated ports, with their clocks stepped, it holds bytes to the microsecond they
  arrive at, text to its characters, lines to their endings, breaks to their turn among
  what is written before, during and after them, flow control, a full buffer,
  every event in order, a device unplugged, every refusal and stale handles. Then it runs
  the system's own serial code over a pseudo terminal (open, lock, raw mode, the port's
  thread, both directions under load, a hang-up, a port that its user is given only a
  moment after it came), and over a pair of linked pseudo
  terminals opened by name as two ports: 2922 checks with the pair, clean under ASan and
  UBSan with no leak, and under TSan, gcc's and clang's. A second test (`tests/fuzz_test.c`)
  makes random calls with random arguments under the same sanitizers. Four more give the
  code a machine that is made up: boards that come and go, also while they are being
  listed, and a device that gives every answer one can, also to a break
  (`tests/backend_test.c`, about 690 checks), a driver that refuses part of what it is asked
  and leaves the port as it was (`tests/settings_test.c`, 668 checks), a device that does each
  thing one can do under the system's own code, slow drivers and pulled plugs among them, and
  at which the stack and the port's thread are together in one moment every time
  (`tests/device_test.c`, 1711 checks), and the Linux listing over
  a `/sys/class/tty` laid out by the test, with an Uno, USB adapters and Bluetooth ports on
  it (`tests/sysfs_test.c`, 144 checks).
- **The Windows code**, the same day, built with MinGW-w64 and run under Wine 9.0, whose
  COM ports were mapped to the same pair of pseudo terminals: the same smoke test, 2749
  checks, the fuzz test, the settings test over a driver with Windows' rules (484 checks),
  the made-up device answering Windows' calls (2347 checks), and the list of ports over a
  registry and a setup database that the test makes up, with an Uno, a Leonardo, a clone
  behind a hub, FTDI adapters, a Bluetooth pair, a modem and a printer's port in them
  (`tests/winlist_test.c`, 544 checks). That is the Win32 code path running; it is not a
  Windows driver. OXT-Beyond's
  Windows engines ran there over the same library: the binding on the server engine
  (0.2.8's and 0.2.10's), COM1 and COM2 opened by name through the public handlers among it
  (`tests/engine-selftest.lc`, 205 checks), and the demo on 0.2.10's desktop engine,
  clicked and typed into (`tests/demo-drive.livecodescript`, all four runs).
- **On Windows itself** (Windows 11, build 26300, x86_64), the same day, as Visual Studio
  2022 builds it for x64 and for Win32: the smoke test without a pair of ports (1116
  checks in each build) and the fuzz test, and the list of a machine paired with a
  Bluetooth device, whose two ports it told apart: the one that reaches the device by the
  device's name and address, the other as the incoming one. The four tests over made-up
  things passed in both builds as well (the made-up device among them), and all six under
  Microsoft's AddressSanitizer on x64, with nothing reported. No port was opened there.
- **On every platform the library ships for**, the same day, in the first run of the suite's
  native lane on GitHub's machines: Windows Server 2025 (Visual Studio 2026, x64 and Win32,
  1113 checks each), macOS 15 on Apple silicon and, the same file, its x86_64 half under
  Rosetta (1278 checks each), and Linux on x86_64, x86 and ARM (1278 checks and more). On
  macOS and Linux that includes the system's own serial code over a pseudo terminal: opened,
  locked, set, used both ways under load, and hung up. The lane has built and run the code
  there on every change since, and runs the made-up device too, on the Mac and on Windows
  also with their own compilers' address checker.
- **Over Windows' own serial driver**, the same day, in the next run of that lane: those
  Windows machines have one port, COM2, an emulated 16550 with nothing known at its far end.
  Both builds listed it, opened it twice, set it to 9600, 57600 and 115200 baud and to 7E2,
  were refused 31250 and 250000, and closed it (1182 checks each). Nothing was written to it
  then. On 2026-12-27 both wrote to it, and the 64-bit one again under Microsoft's
  AddressSanitizer (2668 checks each, run 52060693152): 10,000 bytes that hardware flow control held back were
  thrown away, a port with bytes still held closed after its second and opened again, 64 KiB
  went and were counted, and a break took its turn. **Nothing has been received through
  Windows' own driver**: nobody is at that port's far end, and its emulated chip did not keep
  a request to send its own bytes back.
- **Behind a Linux kernel's own drivers, with devices that are emulated**, the same day:
  `tests/vm/run.py` started a virtual machine (QEMU 8.2) with Ubuntu's 6.8.0-163 kernel as
  it ships and ran the tests in it. USB boards that are the test itself, behind the
  kernel's `cdc_acm`: an Arduino Uno listed, opened, set, used and pulled out, its lines, a
  break and damaged bytes heard, a break held apart from the bytes around it, a board that
  stops taking bytes, and one that takes them as fast as USB brings them. An FTDI adapter
  that is the test too, behind `ftdi_sio`, and sends at the speed it is set to: what that
  driver cannot take back once a stack has thrown it away or closed the port was held to
  the last half second. QEMU's own FTDI adapter behind the same driver, and its 16550 behind
  `8250` (356 checks with the boards). A Bluetooth HC-05 behind `rfcomm`, switched off,
  connected and out of range (64 checks). Then the smoke test over two such boards joined
  (2757 checks), over QEMU's adapter joined to the 16550 (2748), over the 16550 alone (2684)
  and with the adapter pulled out (2648), and the public handlers on the engine below, over
  the boards and the adapter
  (`tests/vm/engine-ports.lc`, 34 checks). The C tests ran again there under ASan and UBSan
  and under TSan. The drivers are the real ones. The devices are programs that answer as
  the devices do. One of those runs found a menu of ports that missed a board: the kernel
  names a port before it has finished it, and a list made in between was taken for the last
  word. That is mended, for the Mac as well, and the machine is now kept busy on purpose
  while boards come and go.
- **On an engine**: `tests/engine-selftest.lc` ran on OXT-Beyond's headless Linux server
  engine (9.7.1-OXT, x86_64) over a locally built library: 184 checks, none failed. It
  loaded the module, passed the ABI check, called every public handler, carried every
  byte value, a NUL inside a line and characters outside ASCII both ways, and saw a break
  take its turn.
- **On OXT-Beyond's engines for Windows, macOS and ARM Linux**, the same day, on GitHub's
  machines (Windows Server 2025 x64; macOS 15 on Apple silicon, and once more as the Intel
  programs under Rosetta; Ubuntu 24.04 on 64-bit ARM, a Raspberry Pi's kind of processor):
  release 0.2.7-rc.6's `lc-compile` made the module there, and the self-test passed on all
  three of that release's engines, the server's, the IDE's own and the one that apps are
  built with. On the IDE's the demo played with serialxt, without it and with its library
  missing, and the guide's example ran, with no display (`tests/run-on-engines.py`). The
  native lane does this on every change.
- **On engines of 32 bits**, the same day: the two that OXT-Beyond 0.2.10 builds 32-bit
  Linux apps and 32-bit Windows apps with (the second under Wine), over libraries built
  here: the self-test, 184 checks on each, and over two joined ports 203 and 205. And on
  the Windows 11 machine above, over a library that Visual Studio built there, the one of
  the OXT-Beyond installed on it and LiveCode Community 9.6.3's: 185 checks on each, no
  port opened. On all four of them the demo in its three states and the guide's example.
  The native lane does it on the first two on every change.
- **On LiveCode Community 9's engine**, the same day: 9.6.3's own for 64-bit Windows (build
  15543, as an older OpenXTalk Lite carries it) and OpenXTalk Lite 9.7.1's, over libraries
  built with Visual Studio and with MinGW-w64, on the Windows 11 machine above (no port
  opened) and under Wine. The self-test, which `tests/selftest-in-a-stack.livecodescript`
  carries to an engine that has no server one beside it: 185 checks on Windows on each;
  under Wine 186, and 205 on 9.6.3 with COM1 and COM2. The guide's example. The demo with
  serialxt, without it and with its library missing, and once in a window under Wine,
  clicked and typed into. The self-test's first run stopped at a call that was right: those
  engines give a refused value's error to the next extension call too (the suite's engine
  note 6.26), and the test and the guide now say so. One of the ten runs of the demo on
  9.6.3 measured five paragraphs taller than their box; why is not known, and neither the
  nine runs after it nor 2400 more measurements of the same paragraphs on each engine
  showed it again.
- **On HyperXTalk's engine**, on 2026-12-27: the one its 64-bit Windows apps are made with (it
  says version 0.9.14; from its repository as of 2026-11-30), under Wine, over the files of the
  published package below. The self-test (186 checks), the guide's example, and the demo with
  serialxt, without it and with its library missing, and once in a window, clicked and typed
  into: nothing failed. A refused value's error comes back at the next extension call there too.
- **The demo**: `tests/demo-drive.livecodescript` drove Serial Bench on OXT-Beyond's Linux
  desktop engine: headless, every scene and every button, with serialxt, without it, and
  with its native library missing; and on a virtual display, clicked and typed into with
  the engine's own pointer and keys. `tests/demo-drive-mutants.py` then broke the demo one
  way at a time, and the drive failed each time at the check that mutant names.
- **In an IDE**, the same day: OXT-Beyond 0.2.10's on Linux (x86_64, a virtual display),
  worked by a script with the system's mouse and keyboard. A package built here over a
  local library was installed and loaded, its handlers answered, the Extension Manager
  opened over it, and it was uninstalled again. The demo was pasted into a new stack,
  saved, closed and opened, and opened from the suite's `start-here` as well: its scenes,
  its buttons, typed lines, the port list, Unplug and Pause, and its port closed with its
  window. That run found typing dead after a click in the port list (the suite's engine
  note 5.26); the demo now puts the caret back. The package from the extensions page went
  through all of it again there, and in the same release's IDE for Windows, under Wine:
  53 checks in each (2026-12-26 and 27). It worked with OpenXTalk Lite 1.15's IDE scripts
  as well, on OXT-Beyond's Windows engine under Wine and not on Lite's own: 52 checks, and
  only Lite's Extension Manager window, which listed serialxt, threw an error of its own.
- **The sketch**: `tests/board-sketch/run.sh` compiled it for an Uno (avr-gcc 7.3, the
  Arduino AVR core 1.8.6), ran it on simavr 1.6's emulated ATmega328P with its serial port
  joined to a pseudo terminal, and opened that through serialxt on the server engine beside
  `sim:board`: the two gave the same answer to every command and readings of the same
  shape, 64 checks. `tests/board-sketch/mutants.py` then broke the sketch 15 ways, and the
  test failed each time at the check that mutant names. That is the sketch's own machine
  code running on an emulated processor; no board has run it.
- **The guide**: the worked example of `docs/getting-started.md` is taken out of the page
  and run against the simulated board by `tests/guide-example.livecodescript` (21 checks on
  the desktop engine), and the same stack script, by hand, found, read and switched the
  sketch on the emulated Uno.
- **The libraries in `src/code/`** are the suite's release run 52007595788's, of the same
  day (the six desktop platforms), bar the two for Windows, which run 52060691310 built anew
  on 2026-12-27 for 0.1.1, and these very files ran on those days. The one for 64-bit
  Linux: on the three engines of OXT-Beyond 0.2.7-rc.6, under the smoke test and the
  self-test over two joined pseudo terminals (2922 and 203 checks), in the virtual machine
  above (every test in it, with the same counts), and beside the sketch on the emulated
  Uno. The one for 32-bit Linux: on OXT-Beyond 0.2.10's engine for such apps. The two for
  Windows, under Wine: on that release's engines, and the 64-bit one on LiveCode Community
  9.6.3's, OpenXTalk Lite 9.7.1's and HyperXTalk's as well, and under the smoke test over
  COM1 and COM2 (2752 checks). The two of 0.1.0 before them had also run on the Windows 11
  machine, on the engines of the IDEs installed there: LiveCode Community 9.6.3's and
  OXT-Beyond's of 64 and of 32 bits, and OpenXTalk Lite 9.7.1's (185 checks each, no port
  opened). The self-test passed on every one of these engines, and the demo in
  its three states and the guide's example on each IDE's and on those of 32 bits. A package
  of them was installed, used and uninstalled in the Linux IDE above. The ones for macOS and
  for ARM Linux passed their C tests where they were built, and met their first engines in
  the published package, below.
- **As people install it**: the package from the suite's extensions site (`v2026.12.26.7`),
  0.1.0 with its libraries, passed the self-test on OXT-Beyond 0.2.8's server engines for
  Windows, Linux (x86_64 and ARM) and macOS (Apple silicon, and as an Intel program),
  2026-12-26: 183 checks and one more for each port the machine has, none failed (the suite's
  run 52027642081). On 2026-12-27 OXT-Beyond 0.2.10's IDE on Windows, macOS and Linux (x86_64
  and ARM) installed it, and it loaded, answered one call and was there again after a restart
  (run 52034978284). The suite repeats both after every release.
- **Not yet: no real serial device.** No Arduino, no USB adapter and no Bluetooth device
  has been opened by this member on any system. On Linux the speeds, the lines, breaks,
  error counts and a pulled plug have met the kernel's drivers with emulated devices
  behind them. On Windows its own driver has been asked for speeds and shapes, and given
  bytes and a break, over the one port above; bytes that arrive and lines that change have
  met Wine's serial layer alone; and its listing has met that port and a Bluetooth device's two, and USB boards only in tables a test
  makes up. On macOS nothing has met more than a pseudo terminal, and the Mac listing no
  port at all, since GitHub's Macs have none: it is read over a registry the test makes up
  (`tests/maclist_test.c`: an Uno that comes and goes, a clone behind a hub, Bluetooth
  devices). What no driver has met is tested on the simulated ports and compiled, not
  observed. An IDE on a real Windows or on a Mac has made one call to it and no more, and
  LiveCode Community's, OpenXTalk Lite's and HyperXTalk's own IDEs have not run with it.
  Beyond the records above it is verified statically; needs an OXT pass with a real device
  on each platform.

## Building and testing

```sh
cmake -S . -B build -DSERIALXT_BUILD_TESTS=ON -DCMAKE_BUILD_TYPE=Release && cmake --build build -j && (cd build && ctest)
cmake -S . -B build-asan -DSERIALXT_BUILD_TESTS=ON -DSERIALXT_SANITIZE=address && cmake --build build-asan -j && (cd build-asan && ctest)
bash tools/run-gates.sh
```

A C compiler and CMake 3.22 are all it needs; nothing is fetched and nothing is vendored.
[docs/building.md](docs/building.md) has the details, the tests that need a pair of ports,
the virtual machine, and how the Windows code is run without Windows.

## Documentation

- [docs/getting-started.md](docs/getting-started.md) - finding a port, opening it, lines,
  bytes, commands, events, an Arduino from start to finish (with the sketch), the simulated
  ports, what goes wrong with real devices.
- [docs/api-reference.md](docs/api-reference.md) - every `serial*` handler, generated from
  the binding's doc blocks.
- [docs/building.md](docs/building.md) - builds, sanitizers, every test and what it needs,
  the gates.
- [CLAUDE.md](CLAUDE.md) - rules and gotchas for anyone changing this member.

## License

MIT (see [LICENSE](LICENSE)). No third-party code is bundled.

<!-- ==== SUITE RELATIONSHIP BEGIN (generated by tools/sync-member-readmes.py in the xTalk suite from tools/member-registry.py and the carried-copy registries; do not edit inside the markers) ==== -->

## Relationship to the xTalk suite

serialxt is developed in the **xTalk suite** monorepo at https://github.com/SethMorrowSoftware/xtalk-suite, as its
`serialxt/` member, and PUBLISHED from there into this repository,
https://github.com/SethMorrowSoftware/serialxt: once a change lands on the suite's `main` and
the suite's gates pass, the suite's `tools/publish-members.py` replays it
here as a commit carrying a `Suite-Commit:` trailer that names the suite
commit it came from. The suite is the source of truth; this repository is
its published copy, one commit for each change to `serialxt/` that landed on
the suite's `main`.

**Contributing.** Please open issues and pull requests at the suite. A pull
request opened here is not lost - the suite brings it home with
`python3 tools/publish-members.py port serialxt --ref pull/<n>/head`, keeping its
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
