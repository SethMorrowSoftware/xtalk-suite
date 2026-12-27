# CLAUDE.md - serialxt

Rules and gotchas for changing this member. The suite root's `CLAUDE.md` holds what is true
across members; inside serialxt this file wins.

## What this is

Serial ports (an Arduino on USB, a USB-to-serial adapter, a Bluetooth serial device, a
built-in COM port) and simulated ports that need no hardware. Nothing is vendored: the
library is this member's own C11, in three layers.

- `src/serial_shim.c` - the flat C ABI (`srx_*`, `SRX_ABI_VERSION`), the handle table, the
  buffers a stack reads and writes, the event queue, every argument check, and the
  simulated ports. Portable; with `SRX_NO_BACKEND` it is a whole library by itself.
- A **backend**, one per system, that opens the device, runs ONE thread per open port and
  lists the machine's ports: `src/serial_posix.c` (Linux and macOS; a speed with no `B`
  constant goes through `src/serial_linux_termios2.c` on Linux and `IOSSIOSPEED` on
  macOS) and `src/serial_win.c` (overlapped I/O). What the two halves say to each other is
  `src/serial_internal.h`; its functions are `srxi_*`, never exported.
- `src/serialxt.lcb` - the public `serial*` handlers. Its foreign block is one line per
  export.

## Rules

1. **New handlers only.** The engine has serial ports of its own (`open driver`,
   `read from driver`, `the serialControlString`). This member adds functions named
   `serial*` and nothing else: no command, no override, no library handler that shares a
   name with the language. A stack that uses `open driver` must behave the same with
   serialxt installed.
2. **The port's thread only moves bytes and queues.** It waits on the device WITHOUT the
   one lock (`srxi_lock`), reports through the `srxi_report_*` calls with it, and never
   calls out, formats into the shared text buffer or touches the last-error text. The shim
   calls a backend with the lock held, except `srxi_native_open` and `srxi_native_close`
   (which start and join the thread) and the two listing calls. **What the thread decides
   and what it then does to the device is ONE hold of the lock** wherever the device cannot
   make it wait: the room and the read and the bytes in their place, the chunk and its
   write. Between two holds the stack may have thrown the bytes away or asked for the lines
   itself, and it was so once: output that was thrown away went out, old input turned up
   after it. Where a call can wait (`WriteFile`, a USB adapter asked for its lines, a break:
   Linux begins none until all that it has is sent) the thread makes it without the lock and
   looks again afterwards at what may have changed (`generation`, `looks`, `break_stage`).
   Where one should not wait and a bad driver might (`ReadFile`), the wait has an end
   (`finish_read`), for the stack waits with it. And a Windows driver that fails every read
   or every write, and says at every look that the port is fine, is given a second of that
   (`fails`): then the port is lost, with the driver's own reason, or the thread would ask it
   for ever and the stack never hear of it.
3. **Nothing blocks the stack.** A read returns what has arrived; a write is queued whole
   or refused whole; a break is queued among the bytes, for asking a driver for one can take
   as long as the output before it; `srx_close` waits at most a second for what was written,
   and on Linux half a second more for what the driver of a USB adapter has, which is why
   that is never given more (`system_space`); `srx_open` on Linux waits for what is left of
   the second a Bluetooth port needs after this program closed it (`rest_radio`, and why),
   and at most a second for a port that has just come to be given to its user (`open_node`).
   A new call that could wait on a device is a bug, however short the wait looks on a desk.
4. **Every argument check is the shim's, before the backend.** A simulated port and a real
   one refuse the same call with the same sentence. A check added in one backend only is a
   stack that works on Linux and fails on Windows.
5. **Whoever asks Windows hands on what it was told.** `ClearCommError` tells AND forgets
   the errors, and it is also the only way to ask how much is still to be sent. So the
   stack's thread, which asks that, leaves the errors it was told in `errors`, and the
   port's thread reports them with its own; a caller that drops them swallows an event.
   The port's thread starts its writes BEFORE it asks: a driver may take a chunk at once and
   hold it for a while, and "sent" is when the driver says that nothing is left.
6. **A pseudo terminal is not a UART.** It has no lines, no speed and no error counts. The
   smoke test's pty section checks what the kernel answers for consistency, not for a
   value; a claim about lines, parity, breaks or speeds on real hardware is not proven by
   it. The simulated ports prove the shim's side of those, not the device's; the virtual
   machine (rule 15) proves the Linux drivers' side.
7. **One getter per statement.** Text out shares one buffer and bytes out share another; a
   second call replaces what the first returned. The binding copies at once (`textOf`,
   `lastBytes`). Text out is read as a `Pointer`, never as a `ZString`: the engine frees a
   returned C string (the suite's engine note 6.18).
8. **A simulated port's clock follows the real one until `srx_sim_step` is called**, and
   after that moves only when stepped. Tests step; nothing in a test may depend on the
   real clock of a simulated port. The simulated ports need no thread: one is brought up
   to the present at the start of every call on it.
9. **The simulated board is a contract, in four places.** What `sim:board` says and does
   is written in `serialSimulatedPorts`' doc block and the guide's tables, tested to the
   byte by `tests/smoke_test.c` and `tests/engine-selftest.lc`, REPEATED in script by the
   demo's recording (`sbGhost*` in `examples/serial-bench.livecodescript`), which the
   demo's drive holds to the real one, and REPEATED in C++ by the Arduino sketch
   (`examples/serialxt-board/serialxt-board.ino`), which `tests/board-sketch` holds to it
   on an emulated Uno. Change the board and all four move together. The two may differ
   in the word "simulated" of the greeting and the ID, and nowhere else.
10. **An all-lower-case private name warns** under `lc-compile -Werror`, so every foreign
    handler has an underscore inside its name (`_port_open`, not `_open`).
11. **Tests open no port they did not make.** The engine self-test, the fuzz test, the
    guide's example and the demo's drive open simulated ports only; the sketch test opens
    the pseudo terminal of its own emulated board; the smoke test opens a named port only
    when `SERIALXT_TEST_PORT` names it, and the engine self-test when it is given a PORT
    and a PEER. The machine's own ports are listed and left alone:
    a test has no business with whatever is plugged into the machine it runs on. (On a CI
    runner or a container, `/dev/ttyS0` is often the machine's console.) The lane names one
    port that nobody made, COM2 of a GitHub Windows machine, which has nobody at its far end
    and is thrown away afterwards: opened, set, written to and closed. The guide's
    example looks for an Arduino before it settles for the simulated board, so its test
    takes that search out; a new example that opens what it finds needs the same.
12. **A worked example in the docs is run.** `tests/guide-example.livecodescript` takes the
    stack script of the guide's Arduino section and its `checkEvents` out of the page and
    runs them. An edit to either block is an edit to tested code; a second worked stack
    in the guide earns the same.
13. **What a port IS is asked of the system now, never remembered.** `look_up` in the shim
    trusts the last listing only while the set of ports has the stamp it had then, so a
    board that was pulled out is not described from memory. `srx_ports_changed` compares
    with what the STACK was last told, which is another stamp: looking one port up must
    not hide a change from a stack that watches for one. A backend's stamp covers more
    than the names where the system offers it (Linux and macOS: the system's own number for
    the port), since one board can take another's name between two looks. And the stamp
    stands for the very ports the listing names, or a stack that lists only when it is told
    to keeps a wrong menu for good: a port the listing leaves out because the system has not
    finished it (Linux names a tty before it makes its node) is not in the stamp either, and
    `refresh_list` takes the stamp on both sides of a listing and lists again if they differ.
14. **What no test machine has is made up, and what takes luck happens every time.**
    `tests/device_test.c` compiles a backend with every call that reaches a driver answered
    by the test, and the shim on top of it as it is. Its device does each thing one can do (a
    line changes, a byte is damaged, a driver keeps what it is given, or a read, the plug is
    pulled), and the port's thread is stopped at the four places where it and the stack can
    be at the device together (`meet_in`). A fault of timing is made to happen there, and
    fails, before it is fixed. A listing goes the same way: `tests/backend_test.c` compiles
    the shim over a made-up system; `tests/sysfs_test.c` compiles the Linux listing over a
    `/sys/class/tty` laid out by the test; `tests/winlist_test.c` gives the Windows one a
    registry and a setup database, and `tests/maclist_test.c` the Mac one a registry, of
    their own.
    A new kind of port, or a new way to tell one, goes into those first, from the kernel's
    source, Microsoft's or Apple's documentation or a real device, and the test must fail
    without the change. No serial number, address or name of anybody's own device goes into
    one. What a device does not say stays empty: the nearest thing above it that does say is
    often the hub it is plugged into, with a name and a number of its own. What stands above
    a port is asked only where the port is a part of it: a function of a board that has
    several, a port of an FTDI chip (`is_part` on Windows; on Linux and the Mac, up to the
    USB device and no further).
15. **A Linux driver is asked, not assumed.** `tests/vm/run.py` runs the tests in a virtual
    machine over a stock kernel's `cdc_acm`, `ftdi_sio`, `8250` and `rfcomm`, with devices
    that are programs. What a driver does with a speed it lacks, a break, a pulled plug or a
    close is found out there, and what is found becomes a check there. On its first day it
    found that what went wrong in the first 25 milliseconds of an open port was counted as
    old, and that a Bluetooth port opened again right after closing was lost. A failure seen
    there once has a cause to be found before anything runs again: of three such, one was the
    emulator's (`CONTROLLER` in run.py), one was the test's own (the program that plays two
    boards had ended, which `init.sh` now says), and one was a port the library could miss
    (rule 13), and slowing the machine down on purpose (`busy` in `tests/vm/drivers_test.c`)
    made that one fail every time. Its boards and
    its radio are plugged into the kernel that runs them, so `serialxt_drivers` and
    `serialxt_bluetooth` are for that machine and never for the one you work on.

16. **A refusal leaves the port as it was, and no system sees to that.** Linux takes what a
    driver can do of a request and says yes; Windows makes several requests of one and does
    not say that the first are taken back when a later one is refused; macOS refuses its own
    answer once a port has a speed of its own. Each backend's `apply_settings` therefore puts
    back what was there, and `tests/settings_test.c` holds it to that over a driver that
    refuses, with the rules of the system it is built on. A new setting goes through both.

## The demo

`examples/serial-bench.livecodescript` wears OXT-Beyond's dark look, not the suite's UI
kit (it is in the suite's `tools/check-ui-kit-drift.py` EXEMPT list), and is held by
`tests/demo-drive.livecodescript` on the desktop engine in four modes: with serialxt,
without it, with the binding loaded and its native library missing, and (`SB_MODE=screen`)
on a display, where the engine's own pointer and keys work the window. In the first three a
click is a message, which reaches its control whatever lies over it and moves no focus: that
is how typing that died after a click in the port list (engine note 5.26) got past them.
`tests/demo-drive-mutants.py` breaks a copy of the demo one way at a time and wants the
drive to fail at the check each entry names: a check added to the drive for something the
window must do earns a mutant, and an edit to the demo that moves a line a mutant breaks
brings that entry up to date. The demo opens a real port only on a person's click; the
drive clicks rows of simulated ports only, which it finds by name. How many pictures the
demo's clock draws is counted against waits the drive makes beside it, never against a
number of seconds: a Mac with nobody at it ends every timer up to a tenth of a second late
(engine note 5.27). How long the drawing takes is a check of its own.

`screen` needs the WINDOWED engine (not `-ui`), and so does the drive when `SB_SHOTS` names
a folder for pictures: copy the drive to `Toolset/home.rev` beside the engine, and from the
engine's folder run `xvfb-run -a -s "-screen 0 1280x800x24" ./LiveCode-Community` with the
drive's environment.

## Done means

- `bash tools/run-gates.sh` passes (the static gate, shim coverage, the generated API
  reference and its fixture, the fixture of `tests/run-on-engines.py`, the manifest).
- `ctest` passes in builds with `-DSERIALXT_SANITIZE=address` and `-DSERIALXT_SANITIZE=thread`
  (the smoke, random-input, made-up-system, settings and made-up-device tests, and the
  system's own listing's).
  A change to a backend also passes the smoke test over a pair of ports
  (`SERIALXT_TEST_PORT`, `SERIALXT_TEST_PEER`; docs/building.md has the recipe), a change
  to `src/serial_posix.c` passes `tests/vm/run.py`, and a change to `src/serial_win.c`
  passes the smoke test built with MinGW under Wine as well, the tests that make their
  system up there too (the device test above all: the pair under Wine is Wine's serial
  layer), and the engine self-test on the Windows server engine there, over the same two
  ports.
- `tests/engine-selftest.lc` prints `SUMMARY n 0` on a real engine, and writes it on a
  desktop one through `tests/selftest-in-a-stack.livecodescript`, the demo's drive ends
  `DRIVE n 0` in each of its four modes, and the guide's example ends `GUIDE n 0`. All of
  it bar the drive's fourth mode is one command, `tests/run-on-engines.py`, which the
  native lane runs on OXT-Beyond's engines for Windows, macOS (both halves) and ARM Linux
  as well, and over the 32-bit libraries on the engine of a 32-bit app: a script or a demo
  that is right on 64-bit Linux only fails there.
- A change to the simulated board or to the sketch passes `tests/board-sketch/run.sh`.
- A shim export change bumps `SRX_ABI_VERSION` in the shim and in `checkABI()` (number and
  sentence), and the suite's release dispatch rebuilds the committed libraries.
- `python3 tools/build-api-reference.py` after any doc-block change.

## Honesty

No real serial device has been opened by this member: no Arduino, no USB adapter, no
built-in port, on any system. Say so wherever status is stated, until a dated record of a
run with a device exists; then say exactly what that run exercised (which device, which
system, which calls) and no more. A pseudo terminal, a pair of them, Wine over them, and
emulated devices behind a real kernel's drivers are real runs of this code and are recorded
as what they are.

## Not here

- The engine's `open driver` family: untouched (rule 1).
- Android: an app has no serial device file. USB serial there goes through Java's USB host
  API after a permission dialog, which is another member's worth of design.
- The web: a build over the browser's Web Serial is not written.
- Protocols: Firmata, Modbus, NMEA, AT commands. This member moves bytes and lines; a
  protocol is a script library over it.
- RS-485 direction control beyond setting RTS by hand, 9-bit bytes, and a port's driver
  settings (latency timers, FIFO sizes).
