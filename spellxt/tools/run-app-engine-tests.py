#!/usr/bin/env python3
"""run-app-engine-tests.py - tests/engine-selftest.lc and tests/engine-demo.lc on
an APP's engine, the one a standalone is built with, instead of the server's.

    run-app-engine-tests.py ENGINE MODULE LIBRARY [options]

      ENGINE    standalone-community from the -binaries archive of an
                OXT-Beyond release, or the file "Standalone" below
                Runtime/<platform> in the folder of LiveCode Community 9 or
                OpenXTalk (on Windows with revsecurity.dll beside it)
      MODULE    spellxt.lcm, compiled from src/spellxt.lcb by lc-compile
      LIBRARY   the built native library (.../spellxt.so), with its extension
                or without

      --dictionaries DIR   a folder holding en/index.aff, en/index.dic and
                           en/license (tools/fetch-dictionary.py --into DIR
                           en): the real English dictionary is asked in the
                           self-test, and the demo is driven whole
      --window             start the engine as an app with its user
                           interface; without it the engine gets -ui
      --only selftest|demo
      --timeout SECONDS    for each run (default 300)

WHY. The two tests are written for the server engine, which reads a .lc file,
prints and needs no window. No IDE installs one; each has the engine that apps
run on, LiveCode Community's too, whose users are offered spellxt as well. It
is the same engine core and the same LCB virtual machine with a user interface
around it, so this is also the nearest a test comes to an IDE without one.

HOW. Nothing is tested here that the two files do not test. Each is written
again as a script-only stack, in a folder of this run's own: its handlers as
they are, its main part as the stack's `startup` handler, its arguments as
environment variables, and what it prints into a file, because an app's engine
has nowhere to print to where it has a window, and on Windows nowhere at all.
tools/test-member-gates.py holds what is written to the two files, and this
runner to the next paragraph, with a small program in the engine's place.

WHAT GREEN MEANS. The last line is SUMMARY passed failed with no failure, and
at least as many checks as the floors below: an engine that stopped half way,
or wrote nothing, is no pass. An engine that cannot compile the script says
nothing and never ends, so each run has a time limit, and only the process
this file started is stopped.

Not a gate of tools/run-gates.sh: it needs an engine. The native lane runs it.
"""

import argparse
import os
import re
import signal
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
MEMBER = os.path.dirname(HERE)
SELFTEST = os.path.join(MEMBER, "tests", "engine-selftest.lc")
DEMO_TEST = os.path.join(MEMBER, "tests", "engine-demo.lc")
DEMO = os.path.join(MEMBER, "examples", "spellxt-demo.livecodescript")

# The checks each run made on 2026-12-26, without the real English
# dictionary and with it. Raise them with the counts, never lower them to
# pass.
FLOORS = {"selftest": (212, 227), "demo": (9, 159), "without": (8, 8)}


class Refused(Exception):
    """The test file is not what the rewriting expects."""


def app_script(source, name):
    """The .lc file SOURCE as a script-only stack called NAME."""
    lines = source.replace("\r\n", "\n").split("\n")
    while lines and not lines[-1].strip():
        lines.pop()
    if not lines or lines[0].strip() != "<?lc" or lines[-1].strip() != "?>":
        raise Refused("does not start with <?lc and end with ?>")
    lines = lines[1:-1]

    # The main part is what follows the last handler. A handler starts and
    # ends at the left edge, and so do the main part's own `end try` lines,
    # which end no handler.
    names, last = set(), None
    for number, line in enumerate(lines):
        starts = re.match(r"(?:private\s+)?(?:on|command|function)\s+(\w+)", line)
        if starts:
            names.add(starts.group(1))
        ends = re.match(r"end\s+(\w+)\s*$", line)
        if ends and ends.group(1) in names:
            last = number
    if last is None:
        raise Refused("has no handler")
    handlers, main = lines[:last + 1], lines[last + 1:]
    if not any(line.strip() and not line.startswith("--") for line in main):
        raise Refused("has no main part after its last handler")

    # An app has a stack of its own open, and the server engine its home
    # stack. A script-only stack given to an app's engine is neither, and
    # without another one an engine before OXT-Beyond 0.2.8 ends when the
    # defaultStack is deleted (the suite's engine note 5.20).
    lines = (handlers + ["on startup", '   create invisible stack "spellxt app engine"']
             + main + ["end startup"])

    # What it prints goes to a file, line by line, so that what an engine
    # said before it ended is there to read.
    out, inside = [], False
    for number, line in enumerate(lines):
        code = strip_literals(line)
        if not inside and re.match(r"\s*put\b", code):
            # A `put` that goes on in the next line may name there where it
            # puts to.
            whole, at = code, number
            while whole.rstrip().endswith("\\") and at + 1 < len(lines):
                at += 1
                whole = whole.rstrip()[:-1] + strip_literals(lines[at])
            if not re.search(r"\b(?:into|after|before)\b", whole):
                line = re.sub(r"^(\s*)put\b", r"\1spxPrint", line)
        elif re.search(r"\b(?:then|else)\s+put\b(?!.*\b(?:into|after|before)\b)", code):
            # What such a line says would be lost, a failed check included.
            raise Refused("prints after a then or an else (%s): give the put a line of its own" % line.strip())
        inside = code.rstrip().endswith("\\")
        line = re.sub(r"\$([0-9])", r"$SPELLXT_ARG_\1", line)
        line = line.replace("$#", "$SPELLXT_ARGS")
        out.append(line)

    text = "\n".join(out)
    printed = len(re.findall(r"(?m)^\s*spxPrint\b", text))
    # Its checks print PASS, FAIL and one annotation; its main part prints
    # INFO and SUMMARY.
    if printed < 5 or not re.search(r'(?m)^\s*spxPrint "SUMMARY ', text):
        raise Refused("prints in a way that was not recognised (%d lines turned)" % printed)
    return ("script \"%s\"\n" % name
            + "command spxPrint pText\n"
            + "   open file $SPELLXT_OUT for binary append\n"
            + "   write textEncode(pText, \"UTF-8\") to file $SPELLXT_OUT\n"
            + "   close file $SPELLXT_OUT\n"
            + "end spxPrint\n\n" + text + "\n")


def strip_literals(line):
    """LINE with its strings emptied and its comment gone."""
    out, at, quoted = [], 0, False
    while at < len(line):
        if line[at] == '"':
            quoted = not quoted
            out.append('"')
        elif not quoted and line.startswith("--", at):
            break
        elif not quoted:
            out.append(line[at])
        at += 1
    return "".join(out)


def engine_path(path):
    """The way an engine writes PATH: with forward slashes, on Windows too."""
    return os.path.abspath(path).replace("\\", "/")


def print_log(folder, what):
    """Prints the end of what the engine itself said."""
    with open(os.path.join(folder, what + ".log"), encoding="utf-8", errors="replace") as f:
        print(f.read()[-2000:])


def run(args, what, source, arguments, floor, folder):
    """Runs one test file. Returns the number of its problems."""
    with open(source, encoding="ascii") as f:
        text = app_script(f.read(), "spellxt " + what)
    script = os.path.join(folder, what + ".livecodescript")
    with open(script, "w", encoding="ascii", newline="\n") as f:
        f.write(text)
    out = os.path.join(folder, what + ".txt")
    open(out, "w").close()
    env = dict(os.environ)
    env["SPELLXT_OUT"] = engine_path(out)
    env["SPELLXT_ARGS"] = str(len(arguments))
    for number in range(10):
        env.pop("SPELLXT_ARG_%d" % number, None)
    for number, value in enumerate(arguments):
        env["SPELLXT_ARG_%d" % number] = value
    if args.dictionaries:
        env["SPELLXT_TEST_DICTIONARIES"] = engine_path(args.dictionaries)
        env["SPELLXT_REQUIRE_DICTIONARIES"] = "1"
    if not args.window:
        # -ui needs no display, and without one a run on a desktop cannot
        # open a window either.
        for name in ("DISPLAY", "WAYLAND_DISPLAY"):
            env.pop(name, None)
    command = [args.engine] + ([] if args.window else ["-ui"]) + [engine_path(script)]
    with open(os.path.join(folder, what + ".log"), "wb") as log:
        process = subprocess.Popen(command, env=env, cwd=folder, stdout=log, stderr=subprocess.STDOUT,
                                   start_new_session=(os.name != "nt"))
        try:
            code = process.wait(timeout=args.timeout)
        except subprocess.TimeoutExpired:
            if os.name == "nt":
                process.kill()
            else:
                os.killpg(process.pid, signal.SIGKILL)
            process.wait()
            code = None
    with open(out, encoding="utf-8", errors="replace") as f:
        printed = f.read()
    print("== %s ==" % what)
    for line in printed.splitlines():
        if not line.startswith("PASS ") or args.verbose:
            print(line)
    if code is None:
        print("run-app-engine-tests: FAIL - %s: the engine did not end in %d s%s"
              % (what, args.timeout, "" if printed else ", and wrote nothing: it could not compile the script, or not start"))
        return 1
    summary = re.findall(r"(?m)^SUMMARY (\d+) (\d+)\s*$", printed)
    if not summary:
        print_log(folder, what)
        print("run-app-engine-tests: FAIL - %s: no SUMMARY line (the engine ended with %s)" % (what, code))
        return 1
    passed, failed = (int(number) for number in summary[-1])
    if failed:
        print("run-app-engine-tests: FAIL - %s: %d of %d checks failed" % (what, failed, passed + failed))
        return failed
    if passed < floor:
        print("run-app-engine-tests: FAIL - %s: only %d checks ran (the floor is %d)" % (what, passed, floor))
        return 1
    if code != 0:
        # A test's last line is `quit` with the number of its failures, which
        # is 0 here: this is an engine that crashed as it closed.
        print_log(folder, what)
        print("run-app-engine-tests: FAIL - %s: every check passed, and then the engine ended with %s, not 0" % (what, code))
        return 1
    return 0


def main(argv):
    parser = argparse.ArgumentParser(description=__doc__.split("\n\n")[0],
                                     formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("engine")
    parser.add_argument("module")
    parser.add_argument("library")
    parser.add_argument("--dictionaries", default="")
    parser.add_argument("--window", action="store_true")
    parser.add_argument("--only", choices=("selftest", "demo"))
    parser.add_argument("--timeout", type=int, default=300)
    parser.add_argument("--verbose", action="store_true", help="print the checks that passed as well")
    args = parser.parse_args(argv)
    args.engine = os.path.abspath(args.engine)
    library = os.path.splitext(args.library)[0] if re.search(r"\.(so|dll|dylib)$", args.library) else args.library
    for what, path in (("engine", args.engine), ("module", args.module), ("demo", DEMO)):
        if not os.path.isfile(path):
            print("run-app-engine-tests: FAIL - no %s at %s" % (what, path))
            return 1
    if not any(os.path.isfile(library + end) for end in (".so", ".dll", ".dylib")):
        print("run-app-engine-tests: FAIL - no library at %s" % args.library)
        return 1
    real = 1 if args.dictionaries else 0
    module, library, demo = (engine_path(path) for path in (args.module, library, DEMO))
    with_dictionaries = [engine_path(args.dictionaries)] if args.dictionaries else []
    jobs = [("selftest", SELFTEST, [module, library], FLOORS["selftest"][real]),
            ("demo", DEMO_TEST, [demo, module, library] + with_dictionaries, FLOORS["demo"][real]),
            ("without", DEMO_TEST, [demo], FLOORS["without"][real])]
    problems = 0
    with tempfile.TemporaryDirectory(prefix="spellxt-app-engine-") as folder:
        for what, source, arguments, floor in jobs:
            if args.only and (args.only == "selftest") != (what == "selftest"):
                continue
            try:
                problems += run(args, what, source, arguments, floor, folder)
            except Refused as why:
                print("run-app-engine-tests: FAIL - %s %s" % (os.path.relpath(source, MEMBER), why))
                problems += 1
    if problems:
        return 1
    print("run-app-engine-tests: OK")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
