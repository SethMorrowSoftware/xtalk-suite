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

ONE STATE IS NEITHER (2026-12-26): WAITS. A native member commits no
library on the day it joins; its first release dispatch lands them, and
until then tools/build-lce-packages.py makes no package for it (its row
there waits). Such a member has a self-test and nothing published to run
it over, and before this date it read as FAILED "expected one package,
found 0" on every platform, so the day a member joined turned this
workflow red on main for a reason that was no fault. A member with no
package AND no library committed anywhere under its src/code/ (a web
archive is not one: no package carries it) is named with the word WAITS
and counted apart. The day it commits one library a missing package is
the failure it always was, and a run in which every member waits has
tested nothing and is refused.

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


def package_of(lce_dir, member):
    pattern = re.compile(re.escape(member) + r"-\d[0-9.]*\.lce$")
    return sorted(p for p in glob.glob(os.path.join(lce_dir, "*.lce"))
                  if pattern.match(os.path.basename(p)))


def commits_a_library(mdir, member):
    """Whether the member's tree holds a library a package would carry:
    src/code/<platform>/<member>.so, .dll or .dylib, on any platform."""
    return any(glob.glob(os.path.join(mdir, "src", "code", "*", member + ext))
               for ext in sorted(set(LIB_EXT.values())))


def run_member(args, member, work):
    """One row: (member, word, detail, lines to show under it)."""
    mdir = os.path.join(args.suite, member)
    packages = package_of(args.lce_dir, member)
    if not packages and not commits_a_library(mdir, member):
        return member, "WAITS", ("no library is committed under its src/code/ "
                                 "yet, so there is no package to test"), []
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
    try:
        done = subprocess.run(cmd, cwd=mdir, stdout=subprocess.PIPE,
                              stderr=subprocess.STDOUT, timeout=args.timeout)
        text, status = done.stdout.decode("utf-8", "replace"), done.returncode
        # The macOS engine ends a line with CR, as LiveCode's server always
        # has there: read as LF-only text, a run's SUMMARY was the tail of
        # one long line and no member was green (2026-12-09).
        text = text.replace("\r\n", "\n").replace("\r", "\n")
    except subprocess.TimeoutExpired as e:
        text = (e.stdout or b"").decode("utf-8", "replace")
        text += "\nTIMEOUT after %d s\n" % args.timeout
        status = "timeout"
    except OSError as e:
        text, status = "could not start: %s\n" % e, "not started"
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
            show += ["(no SUMMARY line; the last lines were)"] + lines[-5:]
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
    failed = waiting = 0
    print("platform %s%s" % (args.platform,
                             " (under %s)" % args.wrap if args.wrap else ""))
    for member in members:
        name, word, detail, show = run_member(args, member, work)
        if word == "WAITS":
            waiting += 1
        elif word != "ok":
            failed += 1
        print("%-12s %-7s %s" % (name, word, detail))
        for line in show:
            print("             " + line[:300])
        sys.stdout.flush()
    tested = len(members) - waiting
    print("RESULT %d of %d members green on %s%s" % (
        tested - failed, tested, args.platform,
        "; %d waiting for a first library" % waiting if waiting else ""))
    if not tested:
        print("no member was tested: every one of them waits")
        return 2
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
