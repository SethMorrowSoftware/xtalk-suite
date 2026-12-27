# Building serialxt

A C compiler and CMake 3.22. Nothing is fetched and nothing is vendored: the library is
this member's own C11 over the system's serial interface.

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DSERIALXT_BUILD_TESTS=ON
cmake --build build -j
(cd build && ctest --output-on-failure)
```

The result is ONE library under its bare name: `build/serialxt.so` (Linux),
`serialxt.dylib` (macOS) or `serialxt.dll` (Windows). It exports the `srx_*` functions and
nothing else.

## What is built where

| System | Sources beside `src/serial_shim.c` | Links |
|---|---|---|
| Linux | `serial_posix.c`, `serial_linux_termios2.c` (any speed, through `BOTHER`) | pthreads |
| macOS | `serial_posix.c` (any speed through `IOSSIOSPEED`; the list of ports from IOKit) | IOKit, CoreFoundation |
| Windows | `serial_win.c` (overlapped I/O; the list of ports from SetupAPI) | setupapi, advapi32 |
| anything else | none: `SRX_NO_BACKEND`, the simulated ports alone | |

The Windows library carries its C runtime, so a PC without the Visual C++ Redistributable
loads it. On macOS the suite builds a universal library for 10.15 and later.

The simulated ports are all in `src/serial_shim.c`, so that one file is a whole library:

```sh
gcc -std=c11 -shared -fPIC -DSRX_NO_BACKEND=1 src/serial_shim.c -o /tmp/serialxt.so
```

## Sanitizers

```sh
cmake -S . -B build-address -DSERIALXT_BUILD_TESTS=ON -DSERIALXT_SANITIZE=address
cmake --build build-address -j && (cd build-address && ctest --output-on-failure)

cmake -S . -B build-thread -DSERIALXT_BUILD_TESTS=ON -DSERIALXT_SANITIZE=thread
cmake --build build-thread -j && (cd build-thread && ctest --output-on-failure)
```

`address` is ASan and UBSan; `thread` is TSan, which matters here because every open port
has a thread of its own that shares the port's buffers with the stack. Both must end with
no report. gcc or clang; Visual C++ has `address` as well (ASan alone), whose DLL is beside
`cl.exe`: put that folder on the `PATH` before the tests run.

## The tests

| Test | Needs | What it proves |
|---|---|---|
| `tests/smoke_test.c` | a compiler | Every export. On the simulated ports, whose clock it steps: bytes whole and in order at the speed set, text at every edge of UTF-8, lines, six thousand reads in no order beside a plain array of what was written, flow control, the signal lines, every event with its time, an unplugged device, every refusal, stale handles. Then the system's own serial code where there is something to run it on (below). |
| `tests/fuzz_test.c` | a compiler | Random calls with random arguments, 40 seeds: no crash, no out-of-bounds read, no leak. `serialxt_fuzz 17` runs seed 17 again. |
| `tests/backend_test.c` | a compiler | The shim over a made-up system, on every platform: a list with an Arduino on it, in the order a person would give it, a port found by each thing known of it, boards that come and go under one name and while the ports are being listed, a listing that fails, and a device that gives every answer a device can. |
| `tests/settings_test.c` | a compiler | What a driver is asked for, and what a port is left with when it refuses: each system's own code for it, over a driver of the test's own that keeps that system's rules. Every speed by the name the system has for it, every shape of a byte, nothing left of a terminal's manners; the port goes on as it was, and a refused speed is named. |
| `tests/device_test.c` | a compiler | The rest of the system's own code, the port's thread with it, over a device of the test's own: every reason a port is not opened, each line and each kind of error by itself, a driver that sends at once, that holds what it is given or takes a little at a time, that cannot throw away what it has, or that says it is ready for more and takes none, breaks among bytes with a chip that takes its time over both, each way a device goes or stops answering, every error in words, and what takes luck to meet with a real one, every time: a stack that throws bytes away, ends a break or asks for the lines while the port's thread is at the same. |
| `tests/sysfs_test.c` | a compiler, Linux | How the Linux listing reads the kernel, over a `/sys/class/tty` the test lays out itself: an Uno, adapters behind a hub and with two ports, UARTs that are there and are not, Bluetooth ports connected and not, and a board that is named before it is finished. |
| `tests/winlist_test.c` | a compiler, Windows (or MinGW and Wine) | How the Windows listing reads the registry and the setup database, over ones that the test makes up: an Uno, and unplugged adapters that had its COM number; a Leonardo; a clone behind a hub that has a name and a number of its own; FTDI adapters with one port and with two; the two ports of a Bluetooth device; a modem, a printer's port, a virtual pair; and that ports come and go. |
| `tests/maclist_test.c` | a compiler, macOS | How the Mac listing reads the I/O Registry, over one that the test makes up: an Uno, a clone behind a hub that has a maker and a number of its own, Bluetooth devices on a Mac whose radio is on USB, a port of the machine itself; and that one of them comes and goes. |
| `tests/vm/run.py` | an x86-64 Ubuntu or Debian, QEMU | A Linux kernel's own serial drivers, in a virtual machine of the test's own with devices that are emulated: two Arduino Unos, an FTDI adapter, a 16550, a Bluetooth HC-05 (below). |
| `tests/engine-selftest.lc` | an engine | The binding, on a real engine: every public handler, the words a script passes, events as arrays, bytes and text across the boundary; and, given the names of two ports that are joined, those two through the public handlers. |
| `tests/selftest-in-a-stack.livecodescript` | a desktop engine | That same file on an engine with no server one beside it, such as LiveCode Community 9's (below). |
| `tests/demo-drive.livecodescript` | an engine | The demo: builds it, plays every scene, presses every button; in three modes, and in a fourth clicks and types on a display. |
| `tests/demo-drive-mutants.py` | an engine, `xvfb-run` | That the drive can fail: breaks a copy of the demo one way at a time. |
| `tests/guide-example.livecodescript` | an engine | The worked example of `getting-started.md`, taken out of the page and run against the simulated board. |
| `tests/run-on-engines.py` | the `-binaries` archive of an OXT-Beyond release | The four above, in one command, on that release's three engines for this system: the server's, the IDE's and an app's (below). |
| `tests/board-sketch/run.sh` | an engine, an AVR compiler, simavr | The Arduino sketch, built for an Uno and run on an emulated one, answers as the simulated board does. |
| `tests/board-sketch/mutants.py` | the same | That the sketch test can fail. |

The C tests are `ctest`'s. The rest are run by the suite's native lane, and by hand as
below.

### The system's serial code without a serial device

The smoke test opens no port of the machine's unless told to (it lists them and leaves
them alone). What it does open:

- **A pseudo terminal** (Linux, macOS), which it makes itself: a real tty to the kernel
  and to `serial_posix.c`, with no lines, no speed and no error counts.
  `SERIALXT_TEST_NO_PTY=1` skips it.
- **A pair of ports that are each other's far end**, when the environment names them.
  Two pseudo terminals joined by socat do:

  ```sh
  socat -d -d pty,raw,echo=0,link=/tmp/vcom0 pty,raw,echo=0,link=/tmp/vcom1 &
  SERIALXT_TEST_PORT=/tmp/vcom0 SERIALXT_TEST_PEER=/tmp/vcom1 build/serialxt_smoke
  ```

  A null-modem cable between two real ports, or a com0com pair on Windows, is named the
  same way, and then the lines and the speeds are real.
- **One port alone**: `SERIALXT_TEST_PORT=<name>` opens it, sets it, listens to it and
  closes it, twice, and writes nothing to it. With `SERIALXT_TEST_UNPLUG=1` beside it, the
  test opens the port and waits for you to pull it out.
- **One port that hears itself**, which then does what a pair does. Join the TX and RX pins
  of a USB adapter with one wire, leave everything else off them, and say so:

  ```sh
  SERIALXT_TEST_PORT=/dev/ttyUSB0 SERIALXT_TEST_ECHO=wire build/serialxt_smoke
  ```

  64 KiB go out and come back whole, single bytes are timed, and so are the speeds from 1200
  to 921600 baud that the adapter takes. `SERIALXT_TEST_ECHO=chip` needs no wire: the test
  asks the driver to join the two inside the UART, which a 16550 can do (most USB adapters
  cannot), and nothing leaves the port. Its RTS is then its CTS as well, so hardware flow
  control is tried too. Without an adapter, `socat -b 4096
  pty,raw,echo=0,link=/tmp/vcom0 PIPE` makes such a port (with bigger blocks than that,
  socat can wait for ever for room in a pipe that only it empties).
- **One port that nobody answers at**: `SERIALXT_TEST_SEND=1` beside `SERIALXT_TEST_PORT`
  says that it may be written to, and the half that sends is tried: bytes that hardware flow
  control holds back, thrown away or left there by a port that closes, 64 KiB counted out,
  thrown away on their way, and a break in its turn.

### A Linux kernel's own drivers, without a device

A pseudo terminal has no driver behind it, so what serialxt gets on with there says little
about a board on USB. `tests/vm/run.py` starts a small virtual machine with a stock Ubuntu
kernel, plugs devices into it that are programs, runs the tests in it and turns it off, in
about a minute:

```sh
sudo apt-get install qemu-system-x86 busybox-static zstd
python3 tests/vm/run.py build                       # any build made with the tests, sanitized ones too
python3 tests/vm/run.py build --engine <engine>/server-community --module serialxt.lcm
```

| In the machine | What it holds |
|---|---|
| `tests/vm/drivers_test.c` | USB boards that are the test itself, over USB/IP, behind the kernel's `cdc_acm`: an Uno listed with its maker and numbers, what opening it tells the board, every setting, breaks and bytes in the order they were asked for, its lines, a break and damaged bytes as events, a board that takes no more bytes, one that takes them as fast as USB brings them, one that is pulled out, and a menu of ports that follows a board coming and going while the machine is kept busy. An FTDI adapter that is the test too, and sends at the speed the port has, behind the kernel's `ftdi_sio`: breaks among bytes, how much still goes out after a stack has thrown it away or closed the port, and a far end that holds it off. QEMU's FTDI adapter and 16550 (`8250`): the speeds each takes and refuses, a break heard. |
| `tests/vm/bluetooth_test.c` | A radio and an HC-05 that are the test itself, behind the kernel's Bluetooth: a device that is switched off, bytes both ways, its lines, closed and opened again at once, out of range. |
| `tests/smoke_test.c` | Its two-port part over two such boards, and over the FTDI adapter joined to the 16550; its one-port part on the 16550, that port joined to itself inside the chip, and only written to; its unplugging part on the adapter. |
| `tests/vm/engine-ports.lc` | With `--engine`: the public handlers on OXT-Beyond's engine, over the boards and the adapter. |

It needs no root and touches nothing of the machine it runs on: the kernel comes from
Ubuntu's packages (about 160 MB, kept in the build folder), unpacked and not installed. The
devices answer as real ones do, and they are not real ones: what this shows is how serialxt
gets on with the drivers. (Where one falls short of a real device it is said where it
matters: QEMU's FTDI adapter has no latency timer, which is why the machine has the USB
controller it has; see `CONTROLLER` in `run.py`.)

### The Windows code without Windows

MinGW-w64 builds it and Wine runs it, with Wine's COM1 and COM2 mapped onto the socat
pair above:

```sh
cat > /tmp/mingw64.cmake <<'EOF'
set(CMAKE_SYSTEM_NAME Windows)
set(CMAKE_SYSTEM_PROCESSOR x86_64)
set(CMAKE_C_COMPILER x86_64-w64-mingw32-gcc)
set(CMAKE_FIND_ROOT_PATH /usr/x86_64-w64-mingw32)
set(CMAKE_FIND_ROOT_PATH_MODE_PROGRAM NEVER)
set(CMAKE_FIND_ROOT_PATH_MODE_LIBRARY ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_INCLUDE ONLY)
EOF
cmake -S . -B build-win -G Ninja -DCMAKE_TOOLCHAIN_FILE=/tmp/mingw64.cmake -DSERIALXT_BUILD_TESTS=ON
cmake --build build-win

export WINEPREFIX=/tmp/wineprefix WINEDEBUG=-all WINEDLLOVERRIDES="mscoree,mshtml="
wineboot -i
wine reg add 'HKLM\Software\Wine\Ports' /v COM1 /t REG_SZ /d /tmp/vcom0 /f
wine reg add 'HKLM\Software\Wine\Ports' /v COM2 /t REG_SZ /d /tmp/vcom1 /f
wineserver -k                    # the names are read when Wine next starts
(cd build-win && SERIALXT_TEST_PORT=COM1 SERIALXT_TEST_PEER=COM2 wine ./serialxt_smoke.exe)
(cd build-win && for t in fuzz backend settings device winlist; do wine ./serialxt_$t.exe || break; done)
```

Wine wants a runtime directory (`XDG_RUNTIME_DIR`, such as `/run/user/<uid>`). **Name the
two COM ports in Wine's registry**, as above, and look at `$WINEPREFIX/dosdevices`
afterwards: left alone, Wine gives COM1 to the machine's first serial port, which on a
cloud machine or a container is often the console, and it writes its own links over any
made by hand.

This runs `serial_win.c` for real (overlapped reads and writes, the port's thread, the
events), over Wine's serial layer and not over Windows' drivers. The one meeting with those
is in the suite's native lane, which opens, sets, writes to and closes the spare port (COM2)
that GitHub's Windows machines have. Nobody is at its far end, so nothing has been received
through them.

OXT-Beyond's Windows engine runs there too: `oxt-beyond-server.exe`, or
`livecode-community-server.exe`, of a release's `-win-x86_64-server.zip`. Wine has this
machine's files on its drive Z, and the binding is the one `lc-compile` makes on any system
(below):

```sh
wine <engine>/oxt-beyond-server.exe "Z:$PWD/tests/engine-selftest.lc" \
   "Z:$PWD/serialxt.lcm" "Z:$PWD/build-win/serialxt" COM1 COM2     # must end "SUMMARY n 0"
```

The three engines of the `-win-x86_64-binaries.zip` take the same test, the demo and the
guide's example in one command (below):

```sh
xvfb-run -a python3 tests/run-on-engines.py <engine> build-win/serialxt.dll --with wine
```

A font that Wine does not have draws as nothing: name stand-ins for Segoe UI, Tahoma and
Consolas under `HKCU\Software\Wine\Fonts\Replacements` before looking at a picture of the
window.

### On an engine

The `-binaries` archive of an OXT-Beyond release, for Linux, Windows or a Mac, holds its
`lc-compile` and its three engines: the server's (`server-community`), the IDE's own
(`LiveCode-Community`) and the one that apps are built with (`standalone-community`). One
command compiles the binding and runs everything below on them, bar what needs a display:

```sh
python3 tests/run-on-engines.py <engine> build/serialxt.so     # must end "run-on-engines: OK, 7 runs"
```

`--with "arch -x86_64"` runs the Intel half on an Apple Mac. The native lane does this on
Windows, on a Mac (both halves) and on ARM Linux. On Linux the engines want FreeType,
fontconfig, GLib and Pango even with no display (`libfreetype6`, `libfontconfig1`,
`libglib2.0-0t64` and `libpangocairo-1.0-0` on Ubuntu 24.04): with no Pango the demo's drive
stops at `the fontNames`.

A 32-bit library goes with the one engine that OXT-Beyond has for it, on Windows and on
Linux: what it builds 32-bit apps with. A release since 0.2.10 has it as
`-runtime-windows-x86-32.zip` and `-runtime-linux-x86-32.zip`, in the file `Standalone`
(name it `.exe` on Windows). The compiler is the 64-bit one, since what it makes is the
same for both:

```sh
python3 tests/run-on-engines.py <engine> build32/serialxt.so --app <engine32>/Standalone     # "OK, 5 runs"
```

By hand, and one at a time:

```sh
<engine>/lc-compile -Werror --modulepath <engine>/modules/lci --output serialxt.lcm src/serialxt.lcb

# the binding: must end "SUMMARY n 0" (two ports that are joined may follow)
<engine>/server-community tests/engine-selftest.lc serialxt.lcm build/serialxt

# the same on a desktop engine, LiveCode Community 9's and OpenXTalk Lite's
# too: the last line of the file must be "SUMMARY n 0"
SX_MODULE=$PWD/serialxt.lcm SX_LIBRARY=$PWD/build/serialxt SX_OUT=$PWD/build/selftest.txt \
   <engine>/LiveCode-Community -ui tests/selftest-in-a-stack.livecodescript

# the demo, in its four modes: each must end "DRIVE n 0"
export SB_DEMO=$PWD/examples/serial-bench.livecodescript
SB_LCM=$PWD/serialxt.lcm SB_LIBRARY=$PWD/build/serialxt <engine>/LiveCode-Community -ui tests/demo-drive.livecodescript
<engine>/LiveCode-Community -ui tests/demo-drive.livecodescript                 # without serialxt
SB_LCM=$PWD/serialxt.lcm SB_LIBRARY=/nowhere/serialxt SB_MODE=broken <engine>/LiveCode-Community -ui tests/demo-drive.livecodescript
# the fourth on a display, a virtual one here: the windowed engine opens the
# Toolset/home.rev beside it, so give it a folder of its own
mkdir -p build/screen/Toolset
cp <engine>/LiveCode-Community build/screen/
cp tests/demo-drive.livecodescript build/screen/Toolset/home.rev
SB_MODE=screen SB_LCM=$PWD/serialxt.lcm SB_LIBRARY=$PWD/build/serialxt \
   xvfb-run -a -s "-screen 0 1280x800x24" build/screen/LiveCode-Community

# that the drive can fail
OXT_ENGINE=<engine>/LiveCode-Community SB_LCM=$PWD/serialxt.lcm SB_LIBRARY=$PWD/build/serialxt \
   python3 tests/demo-drive-mutants.py

# the guide's worked example: must end "GUIDE n 0"
SB_GUIDE=$PWD/docs/getting-started.md SB_LCM=$PWD/serialxt.lcm SB_LIBRARY=$PWD/build/serialxt \
   <engine>/LiveCode-Community -ui tests/guide-example.livecodescript
```

The library is named WITHOUT its extension (`build/serialxt` for `build/serialxt.so`).
`-ui` runs the desktop engine with no display. The demo's words are measured in the font
the engine picks and again in DejaVu Sans, the widest one a Linux desktop commonly has, so
install that one too (`fonts-dejavu-core` on Debian and Ubuntu); the drive says when it is
not there. The windowed engine also opens GTK 2 (`libgtk2.0-0t64` on Ubuntu 24.04), and
takes pictures of the demo when `SB_SHOTS` names a folder.

An engine of another IDE of the family is the file called `Standalone` in the `Runtime`
folder of its installation, under the system and the processor (`Windows/x86-64` in
LiveCode Community 9 and OpenXTalk Lite). Copy it somewhere: it runs from any folder and
takes `-ui` and these stacks as the one above does.

### The Arduino sketch

`examples/serialxt-board/serialxt-board.ino` promises to speak as the simulated board
does. `tests/board-sketch/run.sh` holds it to that with no board:

```sh
sudo apt-get install gcc-avr avr-libc arduino-core-avr libsimavr-dev libelf-dev
bash tests/board-sketch/run.sh <engine>/server-community serialxt.lcm build/serialxt

OXT_SERVER=<engine>/server-community SB_LCM=$PWD/serialxt.lcm SB_LIBRARY=$PWD/build/serialxt \
   python3 tests/board-sketch/mutants.py
```

It compiles the sketch as the Arduino IDE does for an Uno, with every warning on;
`avr-uno-pty.c` runs the result on simavr's ATmega328P and joins its serial port to a
pseudo terminal; `sketch-test.lc` opens that through serialxt beside `sim:board`, says the
same things to both and wants the same answers. The compiler, the Arduino core and simavr
are tools of this test only: nothing of theirs is in the library or in the package.

It is an emulated processor behind a pseudo terminal. It is not a board on a wire.

## The gates

```sh
bash tools/run-gates.sh
```

Compiler-free: the script gate, shim coverage (every export called by the smoke test and
bound once; every public handler in the engine sweep; one ABI number), the generated API
reference and its fixture, that `tests/run-on-engines.py` cannot take a broken engine for a
good one, and the manifest of committed libraries.

## A library into the tree

```sh
python3 tools/package-extension.py --build-dir build
```

copies a freshly built library to `src/code/<arch>-<platform>/` under its bare name,
stripped. The platform ids are `x86_64-linux`, `x86-linux`, `arm64-linux`, `x86_64-win32`,
`x86-win32` and `universal-mac`. The libraries the suite ships are built on every platform
and committed by its release workflow, and the installable package (`.lce`) is made from
that tree by the suite's `tools/build-lce-packages.py`.
