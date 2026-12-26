#!/usr/bin/env python3
"""test-run-published-selftests.py - the fixture of
tools/run-published-selftests.py: a blind runner still prints "ok".

It builds a suite of made-up members, a package for each, and an "engine"
that prints what the member's test file tells it to, then holds the runner
to its rule: green needs an exit of 0 AND a SUMMARY with a pass and no
failure, and a missing package or a package without the platform's library
is a failure, not a skip. The one member that WAITS is the one that has
no package and commits no library in its tree at all (a web archive is not
one); it is neither green nor a failure, and a run of nothing but such
members is refused. It also runs the lines of published-selftests.yml that
unpack the engine, on a machine with an unzip and on one without. It needs
no engine and no compiler.
"""

import importlib.util
import os
import re
import shutil
import stat
import subprocess
import sys
import tempfile
import zipfile

HERE = os.path.dirname(os.path.abspath(__file__))
TOOL = os.path.join(HERE, "run-published-selftests.py")
WORKFLOW = os.path.join(os.path.dirname(HERE), ".github", "workflows", "published-selftests.yml")

# The stand-in engine: its "script" file is lines of text to print, and a
# line "EXIT n" sets the exit status. It also says what it was given.
ENGINE = """#!/usr/bin/env python3
import os, sys
status = 0
print("ARGS " + " ".join(os.path.basename(a) for a in sys.argv[2:]))
print("LIB " + str(any(os.path.isfile(sys.argv[3] + e) for e in (".so", ".dll", ".dylib"))))
for line in open(sys.argv[1], newline="").read().split("\\n"):
    if line.startswith("EXIT "):
        status = int(line[5:])
    elif line:
        sys.stdout.write(line if line.endswith("\\r") else line + "\\n")
sys.exit(status)
"""

# member: (what its test prints, platforms its package holds, has a package,
#          the word the runner must say)
# A member's TREE holds a library too (src/code/x86_64-linux/<name>.so)
# unless TREE below says what it holds instead.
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
    # the macOS engine's line ends (CR), and Windows' (CR LF)
    "macxt": ("INFO fine\rPASS a\rSUMMARY 3 0\r", ["x86_64-linux"], True, "ok"),
    "macfailxt": ("FAIL a - why\rSUMMARY 2 1\rEXIT 1", ["x86_64-linux"], True, "FAILED"),
    "winxt": ("PASS a\r\nSUMMARY 3 0\r", ["x86_64-linux"], True, "ok"),
    # it commits a library, so its missing package is a failure
    "nopkgxt": ("SUMMARY 3 0", ["x86_64-linux"], False, "FAILED"),
    # no package and no library in its tree: a member before its first
    # release dispatch
    "waitxt": ("SUMMARY 3 0", ["x86_64-linux"], False, "WAITS"),
    # a web archive is no library a package carries
    "webonlyxt": ("SUMMARY 3 0", ["x86_64-linux"], False, "WAITS"),
    # a library for another platform only: it ships, so the package is owed
    "winonlyxt": ("SUMMARY 3 0", ["x86_64-linux"], False, "FAILED"),
    # the package decides when there is one, whatever the tree holds
    "earlyxt": ("PASS a\nSUMMARY 3 0", ["x86_64-linux"], True, "ok"),
}

# What a member's tree holds under src/code/, where it is not the one
# x86_64-linux library: (platform folder, file extension) pairs.
TREE = {
    "waitxt": [],
    "webonlyxt": [("wasm32-emscripten", ".a")],
    "winonlyxt": [("x86-win32", ".dll")],
    "earlyxt": [],
}
GREEN = sorted(n for n, c in CASES.items() if c[3] == "ok")
WAITING = sorted(n for n, c in CASES.items() if c[3] == "WAITS")


def build(root):
    suite, lce = os.path.join(root, "suite"), os.path.join(root, "lce")
    os.makedirs(lce)
    for name, (text, platforms, packaged, _) in CASES.items():
        os.makedirs(os.path.join(suite, name, "tests"))
        with open(os.path.join(suite, name, "tests", "engine-selftest.lc"), "w", newline="") as f:
            f.write(text + "\n")
        for folder, ext in TREE.get(name, [("x86_64-linux", ".so")]):
            os.makedirs(os.path.join(suite, name, "src", "code", folder))
            with open(os.path.join(suite, name, "src", "code", folder, name + ext), "w") as f:
                f.write("l")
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


def unpack(root, name, tools):
    """The workflow's own unpacking lines, with nothing on PATH but `tools`
    ({name: a script or the path of a real program}): (exit status, what it
    said, the text of the file that was in the archive or None)."""
    blocks = re.findall(r"^( *)# >>> unpack\n(.*?)^ *# <<< unpack\n",
                        open(WORKFLOW, encoding="utf-8").read(), re.S | re.M)
    if len(blocks) != 1:
        return -1, "%d '# >>> unpack' blocks, not 1" % len(blocks), None
    indent, body = blocks[0]
    script = "".join(line[len(indent):] for line in body.splitlines(True))
    temp = os.path.join(root, name)
    path = os.path.join(temp, "path")
    os.makedirs(path)
    os.makedirs(os.path.join(temp, "oxt"))
    with zipfile.ZipFile(os.path.join(temp, "server.zip"), "w") as z:
        z.writestr("Externals/inside.txt", "from the archive")
    for tool, what in tools.items():
        place = os.path.join(path, tool)
        if os.path.isabs(what):
            os.symlink(what, place)
        else:
            with open(place, "w") as f:
                f.write(what)
            os.chmod(place, 0o755)
    done = subprocess.run([shutil.which("bash"), "--noprofile", "--norc", "-e", "-o", "pipefail", "-c", script],
                          env={"PATH": path, "RUNNER_TEMP": temp}, stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
    inside = os.path.join(temp, "oxt", "Externals", "inside.txt")
    return (done.returncode, done.stdout.decode(),
            open(inside).read() if os.path.isfile(inside) else None)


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
        code, said, inside = unpack(root, "without", {"python": sys.executable})
        expect("the workflow unpacks the engine where there is no unzip",
               code == 0 and inside == "from the archive", "exit %d: %s" % (code, said))
        code, said, inside = unpack(root, "with", {
            "python": "#!/bin/sh\necho python was asked\nexit 9\n",
            "unzip": "#!/bin/sh\necho UNZIP \"$@\"\n"})
        expect("...and with unzip where there is one",
               code == 0 and "UNZIP -q " in said and "python was asked" not in said, "exit %d: %s" % (code, said))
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
        expect("the count is of green members among those tested, the waiting counted apart",
               "RESULT %d of %d members green on x86_64-linux; %d waiting for a first library"
               % (len(GREEN), len(CASES) - len(WAITING), len(WAITING)) in out, out)
        expect("the fixture has a green, a failed and a waiting member",
               len(GREEN) >= 3 and len(WAITING) >= 2
               and len(CASES) - len(GREEN) - len(WAITING) >= 3)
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
        expect("...and names no waiting member when none waits",
               "RESULT 1 of 1 members green on x86_64-linux\n" in good.stdout.decode(),
               good.stdout.decode())
        beside = subprocess.run(
            [sys.executable, TOOL, engine, lce, "--suite", suite,
             "--platform", "x86_64-linux", "--only", "goodxt,waitxt"],
            stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
        expect("a waiting member beside a green one does not fail the run",
               beside.returncode == 0
               and "RESULT 1 of 1 members green on x86_64-linux; 1 waiting" in beside.stdout.decode(),
               beside.stdout.decode())
        nothing = subprocess.run(
            [sys.executable, TOOL, engine, lce, "--suite", suite,
             "--platform", "x86_64-linux", "--only", "waitxt,webonlyxt"],
            stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
        expect("a run in which every member waits tested nothing, and is refused",
               nothing.returncode == 2 and "no member was tested" in nothing.stdout.decode(),
               nothing.stdout.decode())
        wrapped = subprocess.run(
            [sys.executable, TOOL, engine, lce, "--suite", suite,
             "--platform", "x86_64-linux", "--only", "goodxt",
             "--wrap", "env FIXTURE=1"],
            stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
        expect("--wrap goes before the engine", wrapped.returncode == 0,
               wrapped.stdout.decode())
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
