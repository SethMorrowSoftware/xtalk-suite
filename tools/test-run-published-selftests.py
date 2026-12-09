#!/usr/bin/env python3
"""test-run-published-selftests.py - the fixture of
tools/run-published-selftests.py: a blind runner still prints "ok".

It builds a suite of made-up members, a package for each, and an "engine"
that prints what the member's test file tells it to, then holds the runner
to its rule: green needs an exit of 0 AND a SUMMARY with a pass and no
failure, and a missing package or a package without the platform's library
is a failure, not a skip. It needs no engine and no compiler.
"""

import importlib.util
import os
import stat
import subprocess
import sys
import tempfile
import zipfile

HERE = os.path.dirname(os.path.abspath(__file__))
TOOL = os.path.join(HERE, "run-published-selftests.py")

# The stand-in engine: its "script" file is lines of text to print, and a
# line "EXIT n" sets the exit status. It also says what it was given.
ENGINE = """#!/usr/bin/env python3
import os, sys
status = 0
print("ARGS " + " ".join(os.path.basename(a) for a in sys.argv[2:]))
print("LIB " + str(any(os.path.isfile(sys.argv[3] + e) for e in (".so", ".dll", ".dylib"))))
for line in open(sys.argv[1]):
    line = line.rstrip("\\n")
    if line.startswith("EXIT "):
        status = int(line[5:])
    else:
        print(line)
sys.exit(status)
"""

# member: (what its test prints, platforms its package holds, has a package,
#          the word the runner must say)
CASES = {
    "goodxt": ("INFO fine\nPASS a\nSUMMARY 3 0", ["x86_64-linux"], True, "ok"),
    "failxt": ("FAIL a - why\nSUMMARY 2 1\nEXIT 1", ["x86_64-linux"], True, "FAILED"),
    # a failure counted but an exit of 0
    "liarxt": ("FAIL a - why\nSUMMARY 2 1", ["x86_64-linux"], True, "FAILED"),
    # a clean summary but a crash on the way out
    "crashxt": ("SUMMARY 2 0\nEXIT 139", ["x86_64-linux"], True, "FAILED"),
    "mutext": ("PASS a", ["x86_64-linux"], True, "FAILED"),
    "emptyxt": ("SUMMARY 0 0", ["x86_64-linux"], True, "FAILED"),
    # an earlier SUMMARY must not hide the last one
    "twicext": ("SUMMARY 5 0\nSUMMARY 5 2", ["x86_64-linux"], True, "FAILED"),
    "otherxt": ("SUMMARY 3 0", ["x86_64-win32"], True, "FAILED"),
    "nopkgxt": ("SUMMARY 3 0", ["x86_64-linux"], False, "FAILED"),
}


def build(root):
    suite, lce = os.path.join(root, "suite"), os.path.join(root, "lce")
    os.makedirs(lce)
    for name, (text, platforms, packaged, _) in CASES.items():
        os.makedirs(os.path.join(suite, name, "tests"))
        with open(os.path.join(suite, name, "tests", "engine-selftest.lc"), "w") as f:
            f.write(text + "\n")
        if not packaged:
            continue
        with zipfile.ZipFile(os.path.join(lce, name + "-0.1.0.lce"), "w") as z:
            z.writestr("module.lcm", "m")
            for p in platforms:
                ext = ".dll" if p.endswith("win32") else ".so"
                z.writestr("code/%s/%s%s" % (p, name, ext), "l")
        # a helpers package beside it must never be taken for the library's
        with zipfile.ZipFile(os.path.join(lce, name + "-helpers-0.1.0.lce"), "w") as z:
            z.writestr("manifest.xml", "x")
    engine = os.path.join(root, "engine")
    with open(engine, "w") as f:
        f.write(ENGINE)
    os.chmod(engine, os.stat(engine).st_mode | stat.S_IXUSR)
    return suite, lce, engine


def main():
    failures = []

    def expect(what, ok, detail=""):
        print("%s %s" % ("ok  " if ok else "FAIL", what))
        if not ok:
            failures.append(what + (": " + detail if detail else ""))

    spec = importlib.util.spec_from_file_location("rps", TOOL)
    rps = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(rps)
    expect("verdict: a pass", rps.verdict(0, "SUMMARY 4 0\n") == (True, (4, 0)))
    expect("verdict: text after SUMMARY on its line is no summary",
           rps.verdict(0, "SUMMARY 4 0 of 9\n") == (False, None))
    expect("every member with a driver has it in the tree",
           all(os.path.isfile(os.path.join(rps.ROOT, m, d))
               for m, d in rps.DRIVERS.items()))
    expect("every member with extra arguments has a self-test in the tree",
           all(os.path.isfile(os.path.join(rps.ROOT, m, "tests", "engine-selftest.lc"))
               for m in rps.EXTRA))
    for member, extra in rps.EXTRA.items():
        for x in extra:
            if "{m}" in x:
                path = x.format(m=os.path.join(rps.ROOT, member), tmp="")
                expect("%s: %s exists" % (member, x), os.path.exists(path))

    with tempfile.TemporaryDirectory() as root:
        suite, lce, engine = build(root)
        run = subprocess.run(
            [sys.executable, TOOL, engine, lce, "--suite", suite,
             "--platform", "x86_64-linux", "--logs", os.path.join(root, "logs")],
            stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
        out = run.stdout.decode()
        words = {l.split()[0]: l.split()[1] for l in out.splitlines()
                 if l and not l.startswith((" ", "platform", "RESULT"))}
        for name, (_, _, _, want) in CASES.items():
            expect("%s reads as %s" % (name, want), words.get(name) == want, out)
        expect("the run fails when any member does", run.returncode == 1)
        expect("the count is of green members",
               "RESULT 1 of %d members green" % len(CASES) in out, out)
        expect("an INFO line is shown", "INFO fine" in out)
        expect("a FAIL line is shown", "FAIL a - why" in out)
        log = open(os.path.join(root, "logs", "goodxt.log")).read()
        expect("the engine is given the module and the library without its extension",
               "ARGS module.lcm goodxt" in log and "LIB True" in log, log)
        good = subprocess.run(
            [sys.executable, TOOL, engine, lce, "--suite", suite,
             "--platform", "x86_64-linux", "--only", "goodxt"],
            stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
        expect("a green run exits 0", good.returncode == 0, good.stdout.decode())
        wrapped = subprocess.run(
            [sys.executable, TOOL, engine, lce, "--suite", suite,
             "--platform", "x86_64-linux", "--only", "goodxt",
             "--wrap", "env FIXTURE=1"],
            stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
        expect("--wrap goes before the engine", wrapped.returncode == 0,
               wrapped.stdout.decode())
        # --pty (the default on macOS, whose engine needs it): the same
        # verdicts through a pseudo-terminal, and its line ends are undone
        ptyrun = subprocess.run(
            [sys.executable, TOOL, engine, lce, "--suite", suite, "--pty",
             "--platform", "x86_64-linux", "--logs", os.path.join(root, "ptylogs")],
            stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
        ptyout = ptyrun.stdout.decode()
        ptywords = {l.split()[0]: l.split()[1] for l in ptyout.splitlines()
                    if l and not l.startswith((" ", "platform", "RESULT"))}
        expect("--pty gives every member the same verdict", ptywords == words, ptyout)
        ptylog = open(os.path.join(root, "ptylogs", "goodxt.log"), newline="").read()
        expect("--pty: the whole output arrives, with plain line ends",
               ptylog.endswith("SUMMARY 3 0\n") and "\r" not in ptylog, repr(ptylog))
        unknown = subprocess.run(
            [sys.executable, TOOL, engine, lce, "--suite", suite, "--only", "nonext"],
            stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
        expect("--only refuses a member with no self-test", unknown.returncode == 2)

    if failures:
        print("\ntest-run-published-selftests: %d FAILED" % len(failures))
        for f in failures:
            print("  " + f[:600])
        return 1
    print("\ntest-run-published-selftests: OK")
    return 0


if __name__ == "__main__":
    sys.exit(main())
