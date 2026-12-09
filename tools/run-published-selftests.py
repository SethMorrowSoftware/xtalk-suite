#!/usr/bin/env python3
"""run-published-selftests.py - every member's engine self-test over the
PUBLISHED .lce packages, on whatever desktop platform this runs on.

    run-published-selftests.py ENGINE LCE_DIR [--only a,b] [--platform ID]
                               [--wrap "arch -x86_64"] [--logs DIR]

      ENGINE   a server engine of an OXT-Beyond release
               (server-community, or livecode-community-server[.exe] from
               a -server archive)
      LCE_DIR  a folder of .lce packages, as a release of this repository
               holds them

WHY THIS FILE EXISTS. Each native lane runs its member's
tests/engine-selftest.lc on the Linux x86-64 engine over the library that
lane has just built. Nothing ran a self-test on Windows, macOS or Linux
arm64, and nothing ran one over the files a user installs: module.lcm as
the packager compiled it and the committed library of that platform, with
whatever sits beside it (pdfxt's PDFium, mssqlxt's FreeTDS, the Visual C++
runtime). The 2026-12-09 audit found the gap; this runs the same tests there.

For each member with a tests/engine-selftest.lc it unpacks that member's
package, and runs
    ENGINE tests/engine-selftest.lc module.lcm code/<platform>/<member> ...
from the member's folder, with the further arguments its lane gives it
(EXTRA below). curlxt's self-test needs local servers, so its own driver,
curlxt/tools/run-engine-selftest.py, is started the same way.

WHAT GREEN MEANS, per member: an exit status of 0 AND a last line
"SUMMARY passed failed" with at least one pass and no failure. An engine
that printed nothing, a package that is missing and a package without this
platform's library are failures, never skips: a member that has a
self-test and ships to the desktop ships to all four 64-bit desktop ids.
What a self-test itself could not reach (no camera, no GPU, no speech
model) it says in its INFO lines, which are printed here.

Fixture: tools/test-run-published-selftests.py.
"""

import argparse
import glob
import os
import platform
import re
import shlex
import subprocess
import sys
import tempfile
import time
import zipfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))

# Arguments after MODULE and LIBRARY, as each member's native lane passes
# them. {m} is the member's folder, {tmp} a scratch folder of the run.
# (aixt's speech model and sample are whisper.cpp's sources' and are not in
# this tree: its self-test says "no speech model given" and skips those.)
EXTRA = {
    "aixt": ["{m}/tests/fixtures/tiny.gguf"],
    "box3dxt": ["{m}/tests/models/teapot.obj"],
    "duckdbxt": ["{tmp}"],
    "mssqlxt": ["{tmp}"],
    "ocrxt": ["{tmp}", "{m}/tests"],
    "pdfxt": ["{m}/tests/fixtures"],
}

# Members whose self-test is started by a driver of their own, which takes
# ENGINE MODULE LIBRARY (the library with its extension).
DRIVERS = {
    "curlxt": "tools/run-engine-selftest.py",
}

LIB_EXT = {"win32": ".dll", "mac": ".dylib", "linux": ".so"}


def host_platform():
    system, machine = platform.system(), platform.machine().lower()
    if system == "Windows":
        return "x86_64-win32"
    if system == "Darwin":
        return "universal-mac"
    if machine in ("aarch64", "arm64"):
        return "arm64-linux"
    return "x86_64-linux"


def verdict(status, text):
    """(ok, summary) for one engine run. ok needs BOTH halves."""
    found = re.findall(r"^SUMMARY (\d+) (\d+)\s*$", text, re.M)
    if not found:
        return False, None
    passed, failed = int(found[-1][0]), int(found[-1][1])
    return status == 0 and passed > 0 and failed == 0, (passed, failed)


def run_on_pty(cmd, cwd, timeout):
    """(output bytes, exit status or "timeout") with the engine's output on
    a pseudo-terminal. macOS only (see where it is called)."""
    import pty
    import select
    master, slave = pty.openpty()
    proc = subprocess.Popen(cmd, cwd=cwd, stdin=subprocess.DEVNULL,
                            stdout=slave, stderr=slave)
    os.close(slave)
    out, end, timed_out = b"", time.time() + timeout, False
    while True:
        left = end - time.time()
        if left <= 0:
            proc.kill()
            timed_out = True
            break
        ready = select.select([master], [], [], min(left, 0.5))[0]
        if ready:
            try:
                chunk = os.read(master, 65536)
            except OSError:
                break
            if not chunk:
                break
            out += chunk
        elif proc.poll() is not None:
            break
    proc.wait()
    os.close(master)
    # A terminal's line ends are CR LF, and macOS's writes "^D" and two
    # backspaces when the engine closes it: neither is the engine's output.
    out = out.replace(b"^D\x08\x08", b"").replace(b"\r\n", b"\n")
    out = out.replace(b"\r", b"\n").replace(b"\x04", b"").replace(b"\x08", b"")
    return out, "timeout" if timed_out else proc.returncode


def package_of(lce_dir, member):
    pattern = re.compile(re.escape(member) + r"-\d[0-9.]*\.lce$")
    return sorted(p for p in glob.glob(os.path.join(lce_dir, "*.lce"))
                  if pattern.match(os.path.basename(p)))


def run_member(args, member, work):
    """One row: (member, word, detail, lines to show under it)."""
    mdir = os.path.join(args.suite, member)
    packages = package_of(args.lce_dir, member)
    if len(packages) != 1:
        return member, "FAILED", "expected one package, found %d" % len(packages), []
    out = os.path.join(work, member)
    with zipfile.ZipFile(packages[0]) as z:
        z.extractall(out)
    code = os.path.join(out, "code", args.platform)
    ext = LIB_EXT[args.platform.split("-")[-1]]
    if not os.path.isfile(os.path.join(code, member + ext)):
        return member, "FAILED", "no code/%s/%s%s in %s" % (
            args.platform, member, ext, os.path.basename(packages[0])), []
    module = os.path.join(out, "module.lcm")
    tmp = os.path.join(work, member + "-files")
    os.makedirs(tmp, exist_ok=True)
    if member in DRIVERS:
        if args.wrap:
            return member, "FAILED", "its driver cannot run under --wrap", []
        cmd = [sys.executable, os.path.join(mdir, DRIVERS[member]),
               args.engine, module, os.path.join(code, member + ext)]
        if args.pty:
            cmd.append("--pty")
    else:
        extra = [x.format(m=mdir, tmp=tmp) for x in EXTRA.get(member, [])]
        cmd = shlex.split(args.wrap) + [
            args.engine, "tests/engine-selftest.lc", module,
            os.path.join(code, member)] + extra
    # The engine takes paths with forward slashes on every platform: given
    # Windows' own it refuses the library ("No valid native path
    # representation"), as every member did on this tool's first Windows run.
    cmd = cmd[:1] + [c.replace(os.sep, "/") if os.path.isabs(c) else c
                     for c in cmd[1:]]
    began = time.time()
    # On macOS the engine's output goes to a pseudo-terminal, not a pipe.
    # Its server engine there writes through a buffered stdio stream that
    # `quit` does not flush, so into a pipe or a file the last lines never
    # arrive (2026-12-09: every PASS line, an exit of 0 and no SUMMARY, on
    # both slices). A terminal makes the stream line-buffered, so each line
    # is written as it is put. The engine's own fix is OXT-Beyond's.
    note = ""
    try:
        if args.pty:
            raw, status = run_on_pty(cmd, mdir, args.timeout)
        else:
            done = subprocess.run(cmd, cwd=mdir, stdin=subprocess.DEVNULL,
                                  stdout=subprocess.PIPE,
                                  stderr=subprocess.STDOUT, timeout=args.timeout)
            raw, status = done.stdout, done.returncode
    except subprocess.TimeoutExpired as e:
        raw, status = e.stdout or b"", "timeout"
    except OSError as e:
        raw, note, status = b"", "could not start: %s\n" % e, "not started"
    if status == "timeout":
        note = "\nTIMEOUT after %d s\n" % args.timeout
    text = raw.decode("utf-8", "replace") + note
    if args.logs:
        with open(os.path.join(args.logs, member + ".log"), "w",
                  encoding="utf-8") as f:
            f.write(text)
    ok, summary = verdict(status, text)
    lines = text.splitlines()
    show = [l for l in lines if l.startswith("INFO ")]
    if not ok:
        show += [l for l in lines if l.startswith("FAIL ")][:12]
        if summary is None:
            show += ["(no SUMMARY line; the last lines were)"] + lines[-12:]
            show += ["(its last bytes: %r)" % text[-60:]]
    detail = "exit %s, %s, %.0f s" % (
        status, "no summary" if summary is None else
        "%d passed, %d failed" % summary, time.time() - began)
    return member, "ok" if ok else "FAILED", detail, show


def main(argv):
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("engine")
    ap.add_argument("lce_dir")
    ap.add_argument("--suite", default=ROOT, help="the suite checkout")
    ap.add_argument("--only", default="", help="members, comma-separated")
    ap.add_argument("--platform", default=host_platform())
    ap.add_argument("--wrap", default="",
                    help='a command put before the engine ("arch -x86_64")')
    ap.add_argument("--logs", default="")
    ap.add_argument("--pty", action="store_true",
                    default=platform.system() == "Darwin",
                    help="give the engine a pseudo-terminal to write to "
                         "(the default on macOS, whose engine needs it)")
    ap.add_argument("--timeout", type=int, default=900)
    args = ap.parse_args(argv[1:])
    args.engine = os.path.abspath(args.engine)
    args.lce_dir = os.path.abspath(args.lce_dir)
    args.suite = os.path.abspath(args.suite)
    if args.logs:
        args.logs = os.path.abspath(args.logs)
        os.makedirs(args.logs, exist_ok=True)
    members = sorted(os.path.basename(os.path.dirname(os.path.dirname(p)))
                     for p in glob.glob(os.path.join(
                         args.suite, "*", "tests", "engine-selftest.lc")))
    if args.only:
        wanted = args.only.split(",")
        unknown = [m for m in wanted if m not in members]
        if unknown:
            print("no tests/engine-selftest.lc for: " + ", ".join(unknown))
            return 2
        members = wanted
    if not members:
        print("no member with a tests/engine-selftest.lc under " + args.suite)
        return 2
    work = tempfile.mkdtemp(prefix="published-selftests-")
    failed = 0
    print("platform %s%s" % (args.platform,
                             " (under %s)" % args.wrap if args.wrap else ""))
    for member in members:
        name, word, detail, show = run_member(args, member, work)
        if word != "ok":
            failed += 1
        print("%-12s %-7s %s" % (name, word, detail))
        for line in show:
            print("             " + line[:300])
        sys.stdout.flush()
    print("RESULT %d of %d members green on %s" % (
        len(members) - failed, len(members), args.platform))
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
