#!/usr/bin/env python3
"""run-on-engines.py - this member's engine tests on the engines of one
OXT-Beyond release, on whatever platform it is run on.

    python3 tests/run-on-engines.py ENGINES LIBRARY [options]

      ENGINES   the folder that the -binaries archive of an OXT-Beyond release
                unpacks to: lc-compile and the three engines are in it
      LIBRARY   the built native library, with or without its .so, .dll or
                .dylib

      --with COMMAND      what each program of ENGINES is started with:
                          "arch -x86_64" for the Intel half on an Apple Mac,
                          "wine" for the Windows ones on Linux
      --app ENGINE        every test on this one engine, an app's, and on
                          none of ENGINES, which then only has to have the
                          compiler: for a LIBRARY of 32 bits
      --timeout SECONDS   for each run (default 300)

WHY. An OXT-Beyond release has three engines, and they are three programs: the
server's, the IDE's own, and the one that apps are built with. serialxt's users
have the last two, on Windows and on Macs more than on Linux, and the native
lane's `engine` job has a Linux machine. A script can be right there and wrong
elsewhere: how a path is written, how a line ends, how wide a word is drawn.
For 32-bit Windows and 32-bit Linux OXT-Beyond has the apps' engine and no
other: it is in the runtime that the IDE fetches to build such an app
(-runtime-windows-x86-32, -runtime-linux-x86-32), and --app takes it.

WHAT RUNS. The binding is compiled by the lc-compile of ENGINES with -Werror.
Then come tests/engine-selftest.lc on the server engine, the same test out of
a stack (tests/selftest-in-a-stack.livecodescript) on the other two, and on
the IDE's engine the demo as tests/demo-drive.livecodescript drives it (with
serialxt, without it, and with its native library missing) and the guide's
worked example (tests/guide-example.livecodescript). None of it needs a
display, and NONE OF IT OPENS A PORT OF THE MACHINE: every port is simulated.

WHAT GREEN MEANS. Every run ended by itself with an exit status of 0, and the
last thing it wrote is its count, with at least one check and no failure. The
self-test made as many checks out of a stack as on the server engine, where
there is one to compare with. An engine that says nothing, stops half way or
never ends is a failure, and the runs after it still run: one look at the log
tells everything that is wrong.

tools/test-run-on-engines.py holds this file to that paragraph, with small
programs in the engines' place. Not a gate itself: it needs the engines. The
native lane runs it on Windows, on a Mac (both halves) and on ARM Linux, and
with the 32-bit libraries for Windows and Linux on the apps' engines of those.
"""

import argparse
import os
import re
import shlex
import shutil
import signal
import subprocess
import sys
import tempfile
import time

TESTS = os.path.dirname(os.path.abspath(__file__))
MEMBER = os.path.dirname(TESTS)

# Where each program can be in ENGINES: on Linux, on Windows and on a Mac.
PROGRAMS = {
    "lc-compile": ("lc-compile", "lc-compile.exe"),
    "server": ("server-community", "server-community.exe"),
    "IDE": ("LiveCode-Community", "LiveCode-Community.exe",
            "LiveCode-Community.app/Contents/MacOS/LiveCode-Community"),
    "app": ("standalone-community", "standalone-community.exe",
            "Standalone-Community.app/Contents/MacOS/Standalone-Community"),
}
WHOSE = {"server": "the server engine", "IDE": "the IDE's engine", "app": "the engine of an app"}


def find_programs(folder):
    """The path of each program, and the names of those that are not there."""
    found, missing = {}, []
    for name, places in PROGRAMS.items():
        paths = [os.path.join(folder, *place.split("/")) for place in places]
        paths = [path for path in paths if os.path.isfile(path)]
        if paths:
            found[name] = paths[0]
        else:
            missing.append(name)
    return found, missing


class Runner:
    def __init__(self, programs, library, start, timeout, folder):
        self.programs, self.start, self.timeout, self.folder = programs, start, timeout, folder
        # Wine's drive Z: is the whole file system of the machine it runs on.
        self.drive = "Z:" if start and os.path.basename(start[0]).startswith("wine") else ""
        self.library = self.path(library)
        self.module = self.path(os.path.join(folder, "serialxt.lcm"))
        self.rows, self.failures = [], []

    def path(self, path):
        """PATH as an engine writes one: whole, and with /, on Windows too."""
        return self.drive + os.path.abspath(path).replace("\\", "/")

    def call(self, program, arguments, settings, output):
        """Runs one program with its output in the file OUTPUT. Returns its
        exit status, or None when it had to be stopped."""
        # Nothing that the caller has set for these tests by hand comes in
        env = {name: value for name, value in os.environ.items() if not re.match(r"(?:SX|SB)_", name)}
        if not self.start:
            # -ui needs no display: without one a run cannot need one unseen
            for name in ("DISPLAY", "WAYLAND_DISPLAY"):
                env.pop(name, None)
        env.update(settings)
        with open(output, "wb") as out:
            process = subprocess.Popen(self.start + [self.programs[program]] + arguments, env=env,
                                       cwd=self.folder, stdin=subprocess.DEVNULL, stdout=out,
                                       stderr=subprocess.STDOUT, start_new_session=os.name != "nt")
            try:
                return process.wait(timeout=self.timeout)
            except subprocess.TimeoutExpired:
                if os.name == "nt":
                    process.kill()
                else:
                    os.killpg(process.pid, signal.SIGKILL)
                process.wait()
                return None

    def compile(self):
        output = os.path.join(self.folder, "compile.txt")
        lci = self.path(os.path.join(os.path.dirname(self.programs["lc-compile"]), "modules", "lci"))
        code = self.call("lc-compile", ["-Werror", "--modulepath", lci, "--modulepath", self.path(self.folder),
                                        "--output", self.module,
                                        self.path(os.path.join(MEMBER, "src", "serialxt.lcb"))], {}, output)
        said = lines_of(output)
        for line in said:
            print(line)
        if code != 0 or not os.path.isfile(os.path.join(self.folder, "serialxt.lcm")):
            self.failures.append("the binding does not compile: lc-compile ended with %s" % code)
            return False
        return True

    def run(self, what, program, word, script, arguments=(), settings=(), written=False):
        """One test on one engine. WORD starts its last line. Returns the
        number of checks that passed, or 0 when the run is a failure."""
        number = len(self.rows) + 1
        output = os.path.join(self.folder, "run-%d.txt" % number)
        settings = dict(settings)
        said_in = output
        if written:
            # a Windows program made for a screen may have nowhere to print
            # to, so the test writes a file of its own
            said_in = os.path.join(self.folder, "run-%d-written.txt" % number)
            settings["SX_OUT"] = self.path(said_in)
        begun = time.monotonic()
        code = self.call(program, ([] if program == "server" else ["-ui"])
                         + [self.path(os.path.join(TESTS, script))] + list(arguments), settings, output)
        took = time.monotonic() - begun
        said = lines_of(said_in)
        if written:
            said = lines_of(output) + said
        group(what)
        for line in said:
            print(line)
        group(None)
        last = re.match(r"%s (\d+) (\d+)$" % word, said[-1]) if said else None
        passed = int(last.group(1)) if last else 0
        problem = None
        if code is None:
            problem = "it did not end in %d seconds" % self.timeout
        elif last is None:
            problem = ("it ended (status %s) before its count: its last words were \"%s\"" % (code, said[-1])
                       if said else "it wrote nothing (status %s)" % code)
        elif int(last.group(2)) > 0:
            problem = "%s of %d checks failed" % (last.group(2), passed + int(last.group(2)))
        elif passed == 0:
            problem = "it made no check"
        elif code != 0:
            problem = "every check passed, and then it ended with status %s" % code
        self.row(what, passed, took, problem)
        if problem:
            self.failures += [line[5:] for line in said if line.startswith("FAIL ")]
            return 0
        return passed

    def row(self, what, passed, took, problem):
        self.rows.append((what, passed, took, problem))
        if problem:
            self.failures.append("%s: %s" % (what, problem))


def lines_of(path):
    """What a file says, in lines, whichever way its platform ends one: CR LF
    on Windows, a CR alone on a Mac."""
    if not os.path.isfile(path):
        return []
    with open(path, "rb") as f:
        text = f.read().decode("utf-8", "replace")
    return [line.rstrip() for line in re.split(r"[\r\n]+", text) if line.strip()]


def group(title):
    """GitHub folds what is between the two; elsewhere it is a heading."""
    if os.environ.get("GITHUB_ACTIONS"):
        print("::endgroup::" if title is None else "::group::" + title)
    elif title is not None:
        print("== %s ==" % title)


def main(argv):
    parser = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    parser.add_argument("engines")
    parser.add_argument("library")
    parser.add_argument("--with", dest="start", default="", metavar="COMMAND")
    parser.add_argument("--app", metavar="ENGINE")
    parser.add_argument("--timeout", type=int, default=300)
    args = parser.parse_args(argv)
    # what an engine says may hold a letter the runner's console has not
    if hasattr(sys.stdout, "reconfigure"):
        sys.stdout.reconfigure(encoding="utf-8", errors="replace", line_buffering=True)

    programs, missing = find_programs(os.path.abspath(args.engines))
    if args.app:
        programs = {name: path for name, path in programs.items() if name == "lc-compile"}
        missing = [name for name in missing if name == "lc-compile"]
        if not os.path.isfile(args.app):
            print("run-on-engines: FAIL - there is no engine %s" % args.app)
            return 1
        programs["app"] = os.path.abspath(args.app)
    library = re.sub(r"\.(?:so|dll|dylib)$", "", args.library)
    if missing:
        print("run-on-engines: FAIL - %s has no %s" % (args.engines, " and no ".join(missing)))
        return 1
    if not any(os.path.isfile(library + end) for end in (".so", ".dll", ".dylib")):
        print("run-on-engines: FAIL - there is no library %s" % args.library)
        return 1

    # The folder's whole name: what Windows hands out has a RUNNER~1 in it
    folder = os.path.realpath(tempfile.mkdtemp(prefix="serialxt-"))
    try:
        do = Runner(programs, library, shlex.split(args.start), args.timeout, folder)
        if do.compile():
            files = {"SX_MODULE": do.module, "SX_LIBRARY": do.library}
            demo = {"SB_DEMO": do.path(os.path.join(MEMBER, "examples", "serial-bench.livecodescript"))}
            with_it = {"SB_LCM": do.module, "SB_LIBRARY": do.library}
            broken = {"SB_MODE": "broken", "SB_LCM": do.module, "SB_LIBRARY": do.path(os.path.join(folder, "nowhere", "serialxt"))}
            guide = {"SB_GUIDE": do.path(os.path.join(MEMBER, "docs", "getting-started.md"))}

            most = 0
            if "server" in programs:
                most = do.run("the self-test, on %s" % WHOSE["server"], "server", "SUMMARY", "engine-selftest.lc",
                              arguments=[do.module, do.library])
            for engine in [name for name in ("IDE", "app") if name in programs]:
                what = "the self-test, on %s" % WHOSE[engine]
                made = do.run(what, engine, "SUMMARY", "selftest-in-a-stack.livecodescript", settings=files, written=True)
                if made and most and made != most:
                    do.failures.append("%s: %d checks, and %d on %s" % (what, made, most, WHOSE["server"]))
            engine = "IDE" if "IDE" in programs else "app"
            for what, settings in (("the demo", with_it), ("the demo without serialxt", {}),
                                   ("the demo with serialxt's native library missing", broken)):
                do.run("%s, on %s" % (what, WHOSE[engine]), engine, "DRIVE", "demo-drive.livecodescript",
                       settings=dict(demo, **settings))
            do.run("the guide's worked example, on %s" % WHOSE[engine], engine, "GUIDE", "guide-example.livecodescript",
                   settings=dict(guide, **with_it))
    finally:
        # Windows keeps a file that something still holds: litter, no failure
        shutil.rmtree(folder, ignore_errors=True)

    table = ["%s: %s, %.0f s" % (what, problem or "%d checks passed" % passed, took)
             for what, passed, took, problem in do.rows]
    print("")
    for line in table + ["FAIL - " + line for line in do.failures]:
        print(line)
    print("run-on-engines: %s" % ("FAIL" if do.failures else "OK, %d runs" % len(do.rows)))
    if os.environ.get("GITHUB_STEP_SUMMARY"):
        with open(os.environ["GITHUB_STEP_SUMMARY"], "a", encoding="utf-8") as f:
            f.write("On the engines%s:\n\n%s\n\n" % (" (%s)" % args.start if args.start else "",
                                                     "\n".join("- " + line for line in table or do.failures)))
    return 1 if do.failures else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
