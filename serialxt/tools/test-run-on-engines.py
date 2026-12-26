#!/usr/bin/env python3
"""test-run-on-engines.py - prove that tests/run-on-engines.py FAILS.

That runner starts an OXT-Beyond release's engines on machines nobody watches.
One that took an engine which printed nothing, stopped half way or crashed at
its end for a pass would say OK over anything. Here the engines are small
programs that say what each case has them say: for every way in which an
engine can go wrong the runner must end with a failure that names it, and must
have done the other runs all the same. The case in which all is well must
pass, with every engine started as the test files say they are started.

Needs python3 and a POSIX shell, no engine and no compiler.
"""

import json
import os
import subprocess
import sys
import tempfile

MEMBER = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
RUNNER = os.path.join(MEMBER, "tests", "run-on-engines.py")

# What every engine here is: it writes down how it was started, then says and
# does what the plan has for this run.
ENGINE = r'''
import json, os, sys, time
here = os.path.dirname(os.path.abspath(__file__))
name, arguments = os.path.basename(sys.argv[1]), sys.argv[2:]
settings = {k: v for k, v in os.environ.items() if k[:3] in ("SX_", "SB_") or k == "DISPLAY"}
script = os.path.basename(arguments[1] if arguments[0] == "-ui" else arguments[0])
if name == "lc-compile":
    run = "compile"
elif script == "demo-drive.livecodescript":
    run = "demo " + ("broken" if "SB_MODE" in settings else "with" if "SB_LCM" in settings else "without")
else:
    run = name + " " + script
with open(os.path.join(here, "calls"), "a") as f:
    f.write(json.dumps([run, name, arguments, settings, os.getpid()]) + "\n")
with open(os.path.join(here, "plan")) as f:
    says, status, waits = json.load(f)[run]
if run == "compile" and status == 0:
    open(arguments[arguments.index("--output") + 1], "w").close()
if "SX_OUT" in settings:
    with open(settings["SX_OUT"], "w", newline="") as f:
        f.write(says)
else:
    sys.stdout.write(says)
    sys.stdout.flush()
time.sleep(waits)
sys.exit(status)
'''
NAMES = ("lc-compile", "server-community", "LiveCode-Community", "standalone-community")

SELF = "server-community engine-selftest.lc"
IDE = "LiveCode-Community selftest-in-a-stack.livecodescript"
APP = "standalone-community selftest-in-a-stack.livecodescript"
GUIDE = "LiveCode-Community guide-example.livecodescript"
# An app's engine by itself, for 32-bit Windows and Linux (--app)
LONE = "Standalone selftest-in-a-stack.livecodescript"
LONE_GUIDE = "Standalone guide-example.livecodescript"
WELL = {
    "compile": ("", 0, 0),
    SELF: ("INFO engine\nPASS one\nPASS two\nSUMMARY 2 0\n", 0, 0),
    # how Windows ends a line, how a Mac does, and what neither may break
    IDE: ("INFO engine\r\nPASS one\r\nPASS two\r\nSUMMARY 2 0\r\n", 0, 0),
    APP: ("INFO engine\rPASS one\rPASS two\rSUMMARY 2 0\r\n", 0, 0),
    "demo with": ("PASS it opens\nDRIVE 1 0\n", 0, 0),
    "demo without": ("PASS it opens\nDRIVE 1 0\n", 0, 0),
    "demo broken": ("PASS it says so\nDRIVE 1 0\n", 0, 0),
    GUIDE: ("PASS a caf\u00e9 is read\n\nGUIDE 1 0\n", 0, 0),
}
WELL[LONE], WELL[LONE_GUIDE] = WELL[IDE], WELL[GUIDE]
DEMO = ["demo with", "demo without", "demo broken"]
RUNS = [SELF, IDE, APP] + DEMO + [GUIDE]
LONE_RUNS = [LONE] + DEMO + [LONE_GUIDE]

# What goes wrong in one run, and what the runner must say about it
CASES = [
    ("a check failed", {SELF: ("FAIL two - it was three\nSUMMARY 1 1\n", 1, 0)},
     ["the server engine: 1 of 2 checks failed", "\nFAIL - two - it was three\n"]),
    ("a check failed and the engine ended with 0 all the same", {GUIDE: ("FAIL two\nGUIDE 1 1\n", 0, 0)},
     ["the guide's worked example, on the IDE's engine: 1 of 2 checks failed"]),
    ("an engine that says nothing", {APP: ("", 0, 0)}, ["the engine of an app: it wrote nothing (status 0)"]),
    ("an engine that stops half way", {"demo with": ("PASS it opens\n", 0, 0)},
     ["the demo, on the IDE's engine: it ended (status 0) before its count: its last words were \"PASS it opens\""]),
    ("something said after the count", {"demo without": ("DRIVE 1 0\nFAIL late\n", 0, 0)},
     ["without serialxt, on the IDE's engine: it ended (status 0) before its count"]),
    ("another test's count", {GUIDE: ("SUMMARY 1 0\n", 0, 0)},
     ["the guide's worked example, on the IDE's engine: it ended (status 0) before its count"]),
    ("no check at all", {"demo broken": ("DRIVE 0 0\n", 0, 0)},
     ["native library missing, on the IDE's engine: it made no check"]),
    ("a crash after the last check", {IDE: (WELL[IDE][0], 3, 0)},
     ["the self-test, on the IDE's engine: every check passed, and then it ended with status 3"]),
    ("fewer checks out of a stack", {APP: ("SUMMARY 1 0\n", 0, 0)},
     ["the engine of an app: 1 checks, and 2 on the server engine"]),
    ("an engine that never ends", {"demo with": ("PASS it opens\nDRIVE 1 0\n", 0, 600)},
     ["the demo, on the IDE's engine: it did not end in 3 seconds"]),
]


def main():
    problems, done = [], 0

    def expect(true, what):
        nonlocal done
        done += 1
        if not true:
            problems.append(what)

    with tempfile.TemporaryDirectory(prefix="serialxt-runner-") as folder:
        engines = os.path.join(folder, "engines")
        os.mkdir(engines)
        with open(os.path.join(folder, "engine.py"), "w") as f:
            f.write(ENGINE)
        lone = os.path.join(folder, "Standalone")
        for path in [os.path.join(engines, name) for name in NAMES] + [lone]:
            with open(path, "w") as f:
                f.write('#!/bin/sh\nexec "%s" "%s" "$0" "$@"\n' % (sys.executable, os.path.join(folder, "engine.py")))
            os.chmod(path, 0o755)
        library = os.path.join(folder, "serialxt.so")
        open(library, "w").close()
        calls_file, summary = os.path.join(folder, "calls"), os.path.join(folder, "summary")

        def runner(changes, *options, **settings):
            """Runs the runner. Returns its status, its words and the calls."""
            with open(os.path.join(folder, "plan"), "w") as f:
                json.dump(dict(WELL, **changes), f)
            open(calls_file, "w").close()
            env = {k: v for k, v in os.environ.items() if not k.startswith("GITHUB_")}
            env.update(settings)
            result = subprocess.run([sys.executable, RUNNER, engines, library] + list(options), env=env,
                                    stdout=subprocess.PIPE, stderr=subprocess.STDOUT, timeout=120)
            with open(calls_file) as f:
                calls = [json.loads(line) for line in f]
            return result.returncode, result.stdout.decode("utf-8"), calls

        # All is well: seven runs, each started as its file says
        status, words, calls = runner({}, DISPLAY=":0", SB_MODE="screen", SX_PORT="/dev/ttyUSB0",
                                      SX_PEER="/dev/ttyUSB1", GITHUB_ACTIONS="true", GITHUB_STEP_SUMMARY=summary)
        expect(status == 0 and words.rstrip().endswith("run-on-engines: OK, 7 runs"), "all well, and not OK:\n" + words)
        expect([call[0] for call in calls] == ["compile"] + RUNS, "all well: the runs were %s" % [c[0] for c in calls])
        started = {call[0]: call for call in calls}
        tests, module = os.path.join(MEMBER, "tests"), None
        if len(started) == 8:
            arguments = started["compile"][2]
            module = arguments[arguments.index("--output") + 1]
            expect("-Werror" in arguments and arguments[-1] == os.path.join(MEMBER, "src", "serialxt.lcb"),
                   "the binding is compiled with %s" % arguments)
            expect(not os.path.exists(os.path.dirname(module)), "it leaves %s behind" % os.path.dirname(module))
            expect(started[SELF][2] == [os.path.join(tests, "engine-selftest.lc"), module, library[:-3]],
                   "the server engine is given %s" % started[SELF][2])
            for run in RUNS[1:]:
                expect(started[run][2][0] == "-ui" and os.path.dirname(started[run][2][1]) == tests and len(started[run][2]) == 2,
                       "%s is started with %s" % (run, started[run][2]))
            for run in (IDE, APP):
                got = started[run][3]
                expect(got.pop("SX_OUT", "") != "" and got == {"SX_MODULE": module, "SX_LIBRARY": library[:-3]},
                       "%s has the settings %s" % (run, got))
            demo = {"SB_DEMO": os.path.join(MEMBER, "examples", "serial-bench.livecodescript")}
            expect(started["demo without"][3] == demo, "the demo without serialxt has %s" % started["demo without"][3])
            expect(started["demo with"][3] == dict(demo, SB_LCM=module, SB_LIBRARY=library[:-3]),
                   "the demo has %s" % started["demo with"][3])
            got = started["demo broken"][3]
            expect(got.get("SB_MODE") == "broken" and got.get("SB_LCM") == module
                   and not os.path.exists(os.path.dirname(got.get("SB_LIBRARY", library))),
                   "the demo with no library has %s" % got)
            expect(started[GUIDE][3] == {"SB_GUIDE": os.path.join(MEMBER, "docs", "getting-started.md"),
                                         "SB_LCM": module, "SB_LIBRARY": library[:-3]},
                   "the guide's example has %s" % started[GUIDE][3])
        with open(summary, encoding="utf-8") as f:
            text = f.read()
        expect(text.count("checks passed") == 7 and "- the self-test, on the server engine: 2 checks passed" in text,
               "GitHub's summary says: " + text)
        expect(words.count("::group::") == 7 and words.count("::endgroup::") == 7, "GitHub's folds are not seven")

        # Everything that can go wrong in a run: a failure, by its name, and
        # the other runs done all the same
        for name, changes, wanted in CASES:
            status, words, calls = runner(changes, "--timeout", "3" if "never ends" in name else "60")
            expect(status == 1 and words.rstrip().endswith("run-on-engines: FAIL"), "%s: it says\n%s" % (name, words))
            for piece in wanted:
                expect(piece in words, "%s: \"%s\" is not in\n%s" % (name, piece, words))
            expect([call[0] for call in calls] == ["compile"] + RUNS, "%s: the runs were %s" % (name, [c[0] for c in calls]))
            if "never ends" in name:
                pid = {call[0]: call for call in calls}["demo with"][4]
                try:
                    os.kill(pid, 0)
                    expect(False, "%s: it still runs" % name)
                except ProcessLookupError:
                    expect(True, "")

        # A binding that does not compile is run by nobody
        status, words, calls = runner({"compile": ("serialxt.lcb:12: warning: unused\n", 1, 0)})
        expect(status == 1 and "does not compile" in words and "warning: unused" in words and len(calls) == 1,
               "a binding that does not compile: %d calls and\n%s" % (len(calls), words))

        # `--with`: the command, then the engine
        with open(os.path.join(folder, "half"), "w") as f:
            f.write('#!/bin/sh\necho "half $1" >> "%s"\nshift\nexec "$@"\n' % os.path.join(folder, "halves"))
        os.chmod(os.path.join(folder, "half"), 0o755)
        status, words, calls = runner({}, "--with", os.path.join(folder, "half") + " -x86_64")
        with open(os.path.join(folder, "halves")) as f:
            halves = f.read().splitlines()
        expect(status == 0 and halves == ["half -x86_64"] * 8, "--with: status %d and %s" % (status, halves))

        # `--app`: everything on that one engine, and nothing on the others,
        # which need not be there
        for name in NAMES[1:]:
            os.rename(os.path.join(engines, name), os.path.join(folder, name))
        status, words, calls = runner({}, "--app", lone)
        expect(status == 0 and words.rstrip().endswith("run-on-engines: OK, 5 runs"), "--app: it says\n" + words)
        expect([call[0] for call in calls] == ["compile"] + LONE_RUNS, "--app: the runs were %s" % [c[0] for c in calls])
        expect({call[1] for call in calls[1:]} == {"Standalone"} and all(call[2][0] == "-ui" for call in calls[1:]),
               "--app: the engines were %s" % [call[1:3] for call in calls])
        expect("the guide's worked example, on the engine of an app: 1 checks passed" in words
               and "IDE's" not in words and "server" not in words, "--app: it names\n" + words)
        status, words, calls = runner({"demo broken": ("", 0, 0), LONE: ("FAIL two\nSUMMARY 1 1\n", 1, 0)}, "--app", lone)
        expect(status == 1 and "native library missing, on the engine of an app: it wrote nothing (status 0)" in words
               and "the self-test, on the engine of an app: 1 of 2 checks failed" in words
               and [call[0] for call in calls] == ["compile"] + LONE_RUNS, "--app, and two runs that fail: it says\n" + words)
        os.rename(lone, lone + ".gone")
        status, words, calls = runner({}, "--app", lone)
        expect(status == 1 and "there is no engine " + lone in words and calls == [], "--app and no engine: it says\n" + words)
        os.rename(lone + ".gone", lone)
        os.rename(os.path.join(engines, "lc-compile"), os.path.join(folder, "lc-compile"))
        status, words, calls = runner({}, "--app", lone)
        expect(status == 1 and "has no lc-compile\n" in words and calls == [], "--app and no compiler: it says\n" + words)
        for name in NAMES:
            os.rename(os.path.join(folder, name), os.path.join(engines, name))

        # What is not there is named, and nothing is started
        os.rename(library, library + ".gone")
        status, words, calls = runner({})
        expect(status == 1 and "there is no library" in words and calls == [], "no library: it says\n" + words)
        os.rename(library + ".gone", library)
        os.remove(os.path.join(engines, "standalone-community"))
        status, words, calls = runner({})
        expect(status == 1 and "has no app" in words and calls == [], "no app engine: it says\n" + words)

    for problem in problems:
        print("test-run-on-engines: FAIL - " + problem)
    if problems:
        return 1
    print("test-run-on-engines: OK - %d checks over %d ways to fail" % (done, len(CASES) + 6))
    return 0


if __name__ == "__main__":
    sys.exit(main())
