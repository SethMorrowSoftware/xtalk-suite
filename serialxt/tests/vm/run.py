#!/usr/bin/env python3
"""run.py - serialxt's tests on a Linux of their own, with serial devices.

The tests that ctest runs open no device: a machine that builds a library has
none, and a machine that has one is somebody's. This makes a small virtual
machine that has several, runs in it what needs them, and turns it off:

  drivers    tests/vm/drivers_test.c: USB boards that are the test (an Arduino
             Uno), an FTDI adapter, a 16550 UART, over the kernel's own
             cdc_acm, ftdi_sio and 8250 drivers
  bluetooth  tests/vm/bluetooth_test.c: a radio and an HC-05 that are the
             test, over the kernel's own Bluetooth
  boards     tests/smoke_test.c over two USB boards that are each other's far
             end
  adapter    tests/smoke_test.c over the FTDI adapter and the UART, joined
             here
  uart       tests/smoke_test.c with the UART alone, which it opens, sets and
             closes and writes nothing to
  echo       tests/smoke_test.c with the UART alone again, joined to itself
             inside the chip, so that it hears what it sends
  send       tests/smoke_test.c with the UART alone, which it writes to while
             nobody has opened the adapter at its far end: these three are
             what the member's native lane does to the one port a Windows
             machine of GitHub's has
  unplug     tests/smoke_test.c with the FTDI adapter open while it is pulled
             out
  engine     tests/vm/engine-ports.lc: the public handlers on OXT-Beyond's
             engine, over the two boards and the adapter; only when --engine
             and --module name one and the compiled binding

The kernel is Ubuntu's, as it ships: nothing of it is built or changed. The
devices are emulated, so what this shows is how serialxt gets on with the
drivers, not with any one device; the member's README says what no test has
done yet.

  python3 tests/vm/run.py <build folder> [--work <folder>] [--limit <seconds>]
                          [--engine <server-community> --module <serialxt.lcm>]

The build folder is a CMake one made with -DSERIALXT_BUILD_TESTS=ON. The work
folder (a "vm" folder in the build folder unless it is given) keeps the
kernel's packages, about 160 MB, so a second run does not fetch them again,
and the last run's whole output, vm.log.

It needs an Ubuntu (or a Debian with these packages by the same names) on
x86-64, qemu-system-x86, busybox-static and zstd, apt's lists up to date, and
no root: the machine is the root it needs.

It ends with 0 and a last line that begins "serialxt in a virtual machine: OK"
when every test ended well, said what it had to say (NEEDED, below) and left
the kernel with nothing to complain of.
"""
import argparse
import gzip
import os
import pathlib
import re
import select
import shutil
import socket
import subprocess
import sys
import tempfile
import time

HERE = pathlib.Path(__file__).resolve().parent

# The drivers under test, the machine's own USB controller (xhci-pci), and what
# the made-up devices need: a USB controller whose devices are programs
# (vhci-hcd), a radio that is one (hci_vhci), and a USB device controller
# (usbip-vudc) with a serial gadget on it. usb_f_acm is named because g_serial
# asks for it by a program this machine does not have.
MODULES = ("xhci-pci", "ftdi_sio", "cdc-acm", "vhci-hcd", "rfcomm", "hci_vhci", "usb_f_acm", "usbip-vudc",
           "g_serial")

# The USB controller the FTDI adapter is plugged into: a USB 3 one, and not the
# USB 1 one that "-usb" stands for. A real adapter has a latency timer: when
# the last bytes of a transfer happen to fill whole packets of 62, it says a
# few milliseconds later that there are no more, and the computer's request
# ends. QEMU's has none. Behind a USB 1 controller, which asks it for one
# packet at a time, those bytes then stay in the request until another byte
# comes, and now and then a long transfer looked a few hundred bytes short
# (seen 2026-12-26, in builds slow enough for whole packets to be waiting:
# 310 bytes sent, none delivered; one more sent, and all 311 were there). A
# USB 3 controller asks for the whole request at once and gets what there is.
CONTROLLER = ("-device", "qemu-xhci")

PROGRAMS = ("serialxt_drivers", "serialxt_bluetooth", "serialxt_smoke")

TESTS = ("drivers", "bluetooth", "boards", "adapter", "uart", "echo", "send", "unplug")

# What a test must have SAID. The smoke test notes what a pair of ports does
# not carry and passes, because most pairs are poor. These two boards carry a
# break and DTR, so here a note that they do not is a failure. (RTS they do
# not: a USB board of this class has no way to tell the computer of a CTS.)
NEEDED = {
    "boards": (
        "a 30 millisecond break was sent, and heard at the other end",
        "DTR at one end moved DSR at the other",
    ),
    "uart": ("NOTE port: opened /dev/ttyS1,",),
    "echo": (
        "NOTE echo: DTR at one end moved DSR at the other",
        "NOTE echo: RTS at one end moved CTS at the other",
    ),
    "send": ("NOTE send: 65536 bytes went",),
    "unplug": ("NOTE unplug: the port said: the device was disconnected",),
}

# What a test asks for that is done from outside: the words it prints, and the
# command to the machine's monitor.
REQUESTS = (
    ("@host break", "chardev-send-break uart"),
    ("take it away now", "device_del adapter"),
)

# The kernel's own words for "somebody has done something they should not".
COMPLAINT = re.compile(r"cut here|BUG:|Oops|general protection fault|blocked for more than|UBSAN:")


def stop(why):
    sys.exit(f"serialxt in a virtual machine: FAILED - {why}")


def command(*words, cwd=None):
    """What a program prints, in English, whatever this machine speaks."""
    done = subprocess.run(words, cwd=cwd, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True,
                          env={**os.environ, "LC_ALL": "C"})
    if done.returncode != 0:
        stop(f"{' '.join(map(str, words))} ended with {done.returncode}:\n{done.stdout}")
    return done.stdout


# ---------------------------------------------------------------------------
# the kernel
# ---------------------------------------------------------------------------
def fetch_kernel(work):
    """Ubuntu's kernel for virtual machines and its modules, unpacked; not
    installed, so the machine this runs on keeps its own."""
    found = re.search(r"Depends: linux-image-(\S+)", command("apt-cache", "depends", "linux-image-virtual"))
    if found is None:
        stop("apt knows no linux-image-virtual (are its lists up to date?)")
    release = found.group(1)
    packages, unpacked = work / "packages", work / f"kernel-{release}"
    if not (unpacked / "whole").exists():
        packages.mkdir(parents=True, exist_ok=True)
        shutil.rmtree(unpacked, ignore_errors=True)
        for name in (f"linux-image-{release}", f"linux-modules-{release}", f"linux-modules-extra-{release}"):
            if not list(packages.glob(f"{name}_*.deb")):
                command("apt-get", "download", name, cwd=packages)
            command("dpkg-deb", "-x", next(packages.glob(f"{name}_*.deb")), unpacked)
        (unpacked / "whole").touch()  # so a run that was cut short is not taken for one that was not
    return release, unpacked


def module_name(name):
    return name.split(".ko")[0].replace("-", "_")


def modules_in_order(folder, wanted):
    """[(file name, bytes)]: the wanted modules and what they depend on, each
    after its own. The kernel's file for this (modules.dep) is made when a
    package is installed, so the modules themselves are asked."""
    files = {module_name(path.name): path for path in folder.rglob("*.ko*")}
    order = {}

    def add(name):
        if name in order:
            return
        if name not in files:
            stop(f"the kernel's packages have no module {name}")
        path = files[name]
        data = path.read_bytes()
        if path.suffix == ".zst":
            data = subprocess.run(["zstd", "-dcq", path], stdout=subprocess.PIPE, check=True).stdout
        depends = re.search(rb"\0depends=([^\0]*)\0", data)
        for other in (depends.group(1).decode().split(",") if depends else []):
            if other:
                add(module_name(other))
        order[name] = (f"{name}.ko", data)

    for name in wanted:
        add(module_name(name))
    return list(order.values())


# ---------------------------------------------------------------------------
# the machine's file system
# ---------------------------------------------------------------------------
def libraries_of(program):
    """The shared libraries a program loads, by the paths it finds them at:
    the machine gets each at the same one."""
    return {pathlib.Path(path) for path in re.findall(r"(/\S+) \(0x", command("ldd", program))}


def archive(files):
    """{path: (mode, bytes)} as the archive the kernel unpacks when it starts
    (cpio, "newc"), with the folders the files are in."""
    folders = {str(parent) for path in files for parent in pathlib.PurePosixPath(path).parents} - {"."}
    folders |= {"dev", "proc", "sys"}
    entries = [(path, 0o040755, b"") for path in sorted(folders)]
    entries += [(path, 0o100000 | mode, data) for path, (mode, data) in files.items()]
    entries.append(("TRAILER!!!", 0, b""))
    out = bytearray()
    for number, (path, mode, data) in enumerate(entries, 1):
        name = path.encode() + b"\0"
        fields = (number, mode, 0, 0, 1, 0, len(data), 0, 0, 0, 0, len(name), 0)
        out += b"070701" + b"".join(b"%08X" % field for field in fields) + name
        out += bytes(-len(out) % 4)
        out += data
        out += bytes(-len(out) % 4)
    return gzip.compress(bytes(out), compresslevel=1)


def engine_files(engine, module, build):
    """What the engine needs: its libraries, the two of GLib's it looks for by
    name when a script waits, and the C library's character sets."""
    needed = libraries_of(engine)
    system = next(path.parent for path in needed if path.name.startswith("libc.so"))
    for name in ("libglib-2.0.so.0", "libgobject-2.0.so.0"):
        if not (system / name).exists():
            stop(f"there is no {name} here (the package libglib2.0-0t64)")
        needed |= {system / name} | libraries_of(system / name)
    sets = [path for path in (system.resolve() / "gconv").iterdir() if path.is_file()]
    return {
        **{str(path).lstrip("/"): (0o755, path.read_bytes()) for path in [*needed, *sets]},
        "engine/server-community": (0o755, engine.read_bytes()),
        "engine/serialxt.lcm": (0o644, module.read_bytes()),
        "engine/serialxt.so": (0o755, (build / "serialxt.so").read_bytes()),
        "tests/engine-ports.lc": (0o644, (HERE / "engine-ports.lc").read_bytes()),
    }


def file_system(build, modules, engine, module):
    files = {"init": (0o755, (HERE / "init.sh").read_bytes())}
    busybox = shutil.which("busybox")
    if busybox is None or b"ld-linux" in pathlib.Path(busybox).read_bytes()[:4096]:
        stop("there is no busybox that needs no library (the package busybox-static)")
    files["bin/busybox"] = (0o755, pathlib.Path(busybox).read_bytes())
    for name in PROGRAMS:
        program = build / name
        if not program.exists():
            stop(f"{program} is not there: build with -DSERIALXT_BUILD_TESTS=ON")
        files[f"tests/{name}"] = (0o755, program.read_bytes())
        for library in libraries_of(program):
            files[str(library).lstrip("/")] = (0o755, library.read_bytes())
    if engine is not None:
        files.update(engine_files(engine, module, build))
    for name, data in modules:
        files[f"modules/{name}"] = (0o644, data)
    files["modules/order"] = (0o644, "".join(f"{name}\n" for name, _ in modules).encode())
    return archive(files)


# ---------------------------------------------------------------------------
# the machine
# ---------------------------------------------------------------------------
class Cable:
    """Joins the FTDI adapter's far end to the UART's. It holds whatever one
    side has not taken yet, however much: a cable that made a port wait would
    make the machine wait, and the other port with it."""

    def __init__(self, folder):
        self.listeners = []
        for name in ("adapter", "uart"):
            listener = socket.socket(socket.AF_UNIX)
            listener.bind(str(folder / name))
            listener.listen(1)
            listener.settimeout(30)
            self.listeners.append(listener)

    def connect(self):
        self.ends = [listener.accept()[0] for listener in self.listeners]
        for end in self.ends:
            end.setblocking(False)
        self.waiting = [bytearray(), bytearray()]  # for each end, what it is still to get

    def readers(self):
        return [end for end in self.ends if end is not None]

    def writers(self):
        return [end for end, waiting in zip(self.ends, self.waiting) if end is not None and waiting]

    def serve(self, readable, writable):
        for i, end in enumerate(self.ends):
            if end is None:
                continue
            try:
                if end in readable:
                    data = end.recv(65536)
                    if not data:
                        self.ends[i] = None  # the adapter was pulled out
                        continue
                    self.waiting[1 - i] += data
                if end in writable:
                    sent = end.send(self.waiting[i][:65536])
                    del self.waiting[i][:sent]
            except BlockingIOError:
                pass
            except OSError:
                self.ends[i] = None


def tell_monitor(path, words):
    """Gives QEMU one command. Its prompt is waited for before and after: a
    line that is sent to it and hung up on is sometimes never read."""
    with socket.socket(socket.AF_UNIX) as monitor:
        monitor.settimeout(30)
        monitor.connect(str(path))
        for line in (words.encode() + b"\n", b""):
            heard = b""
            while not heard.endswith(b"(qemu) "):
                data = monitor.recv(4096)
                if not data:
                    stop(f"QEMU's monitor hung up on: {words}")
                heard += data
            monitor.sendall(line)


def run_machine(kernel, first_files, limit, log_path):
    """Starts the machine, waits for its end and returns its lines."""
    lines, rest, began = [], b"", time.monotonic()
    with tempfile.TemporaryDirectory(prefix="srx-vm-") as name, open(log_path, "wb") as log:
        folder = pathlib.Path(name)
        (folder / "files.gz").write_bytes(first_files)
        cable = Cable(folder)
        machine = subprocess.Popen(
            ["qemu-system-x86_64", "-accel", "tcg", "-M", "pc", "-m", "1024", "-smp", "2",
             "-display", "none", "-vga", "none", "-nic", "none", "-no-reboot",
             "-kernel", kernel, "-initrd", folder / "files.gz",
             "-append", "console=ttyS0 quiet panic=-1 rdinit=/init",
             "-serial", "stdio", "-monitor", f"unix:{folder}/monitor,server=on,wait=off",
             *CONTROLLER, "-chardev", f"socket,id=adapter-far,path={folder}/adapter",
             "-device", "usb-serial,chardev=adapter-far,id=adapter,always-plugged=on",
             "-chardev", f"socket,id=uart,path={folder}/uart", "-device", "isa-serial,chardev=uart"],
            stdin=subprocess.DEVNULL, stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
        output = machine.stdout.fileno()
        try:
            try:
                cable.connect()
            except socket.timeout:
                machine.kill()
                stop("the machine did not start: " + machine.stdout.read().decode(errors="replace"))
            while True:
                left = limit - (time.monotonic() - began)
                if left <= 0:
                    lines.append(f"== stopped: the machine was still at it after {limit} seconds")
                    break
                readable, writable, _ = select.select([output] + cable.readers(), cable.writers(), [], min(left, 5))
                cable.serve(readable, writable)
                if output not in readable:
                    continue
                data = machine.stdout.read1(65536)
                if not data:
                    break  # it is off, and this was the last of its output
                log.write(data)
                log.flush()
                *whole, rest = (rest + data).split(b"\n")
                for line in (part.decode(errors="replace").rstrip("\r") for part in whole):
                    lines.append(line)
                    if not line.startswith("kernel: "):
                        print(line, flush=True)
                    for words, order in REQUESTS:
                        if words in line:
                            tell_monitor(folder / "monitor", order)
        finally:
            machine.kill()
            machine.wait()
    return lines


def judge(lines, tests):
    """(what went wrong, what each test counted)"""
    wrong, counted, said = [], [], {}
    current = None
    for line in lines:
        begins = re.fullmatch(r"== (\w+)", line)
        ends = re.fullmatch(r"== (\w+) ended (\d+)", line)
        if ends:
            said[ends.group(1)]["ended"] = int(ends.group(2))
            current = None
        elif begins and begins.group(1) in tests:
            current = begins.group(1)
            said[current] = {"lines": [], "ended": None}
        elif line.startswith(("== stopped", "== the kernel did not take")):
            wrong.append(line[3:])
        elif current:
            said[current]["lines"].append(line)
        if line.startswith("kernel: ") and COMPLAINT.search(line):
            wrong.append(f"the kernel complained: {line[8:]}")
    for test in tests:
        if test not in said:
            wrong.append(f"{test} did not run")
            continue
        text = "\n".join(said[test]["lines"])
        passed = re.search(r": OK - (\d+) checks$", text)
        if said[test]["ended"] is None:
            wrong.append(f"{test} did not end")
        elif said[test]["ended"] != 0 or passed is None:
            wrong.append(f"{test} ended with {said[test]['ended']}: {text.splitlines()[-1] if text else 'no words'}")
        else:
            counted.append(f"{test} {passed.group(1)}")
        wrong += [f"{test} did not say: {words}" for words in NEEDED.get(test, ()) if words not in text]
    if "== off" not in lines:
        wrong.append("the machine stopped before it was turned off")
    return wrong, counted


def main():
    parser = argparse.ArgumentParser(description="serialxt's tests on a Linux of their own, with serial devices")
    parser.add_argument("build", type=pathlib.Path, help="a CMake build folder with the tests in it")
    parser.add_argument("--work", type=pathlib.Path, help="where the kernel and the log are kept (<build>/vm)")
    parser.add_argument("--limit", type=int, default=600, help="seconds the machine may take (600)")
    parser.add_argument("--engine", type=pathlib.Path, help="OXT-Beyond's server-community, to run the binding on")
    parser.add_argument("--module", type=pathlib.Path, help="serialxt.lcm, compiled from src/serialxt.lcb, for --engine")
    given = parser.parse_args()
    if (given.engine is None) != (given.module is None):
        parser.error("--engine and --module go together")
    build = given.build.resolve()
    work = (given.work or build / "vm").resolve()
    work.mkdir(parents=True, exist_ok=True)
    for program in ("qemu-system-x86_64", "zstd", "apt-get", "dpkg-deb"):
        if shutil.which(program) is None:
            stop(f"there is no {program} here")

    release, unpacked = fetch_kernel(work)
    first_files = file_system(build, modules_in_order(unpacked, MODULES), given.engine, given.module)
    began = time.monotonic()
    lines = run_machine(unpacked / "boot" / f"vmlinuz-{release}", first_files, given.limit, work / "vm.log")
    wrong, counted = judge(lines, TESTS + (("engine",) if given.engine else ()))
    if wrong:
        stop("; ".join(wrong) + f" (all of it is in {work / 'vm.log'})")
    print(f"serialxt in a virtual machine: OK - {', '.join(counted)} checks, on Linux {release}, "
          f"in {time.monotonic() - began:.0f} seconds")


if __name__ == "__main__":
    main()
