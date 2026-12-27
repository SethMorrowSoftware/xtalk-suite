#!/usr/bin/env python3
"""test-run-packages-in-ide.py - the fixture of tools/run-packages-in-ide.py:
a blind runner still prints "ok".

It makes packages of its own for three rows of the suite's real table, and a
stand-in for OXT-Beyond's driver that writes the log an IDE would, or the log
of one that went wrong. Then it holds the runner to its rule: green needs
every fact of every package, each told by a PASS line in its own phase, AND a
driver that ended all three starts well. A package nobody spoke of is a
failure. It also reads tools/ide-packages.livecodescript, which is the other
half: each fact the runner asks for must be one its phase tells. It needs no
IDE and no engine.
"""

import contextlib
import importlib.util
import io
import json
import os
import re
import shutil
import sys
import tempfile
import zipfile

HERE = os.path.dirname(os.path.abspath(__file__))

spec = importlib.util.spec_from_file_location("runner", os.path.join(HERE, "run-packages-in-ide.py"))
runner = importlib.util.module_from_spec(spec)
spec.loader.exec_module(runner)

# Three packages of the real table (their ids and probes are the suite's). In
# alphabetical order the helpers come before the library they need.
LIBRARY = ("a-torrent-0.1.0.lce", "org.openxtalk.library.torrent", "TorrentXT")
HELPERS = ("a-helpers-0.1.0.lce", "torrentHelpers", "TorrentXT helpers")
OTHER = ("mqttxt-0.1.1.lce", "mqttxt", "mqttxt")
THREE = (HELPERS, LIBRARY, OTHER)
# one whose probe names the system it runs on
SYSTEM = ("serialxt-0.1.0.lce", "org.openxtalk.library.serialxt", "Serial ports for OpenXTalk")

# two entries and the library's own; a word led by "Name:" in a description
# is indented, as Beyond's docs parser writes it
DOCS = "Library: x\n\nName: one\n\nDescription:\n  Name: is no entry here\n\nName: two\n"

# OXT-Beyond's driver, as far as the runner sees it: it is given the script,
# a folder to write tour.txt in and the table's name in the environment, and
# prints its pictures as text. PLAN says what goes wrong.
TOUR = r'''
import json, os, sys
argv = sys.argv
out, script = argv[argv.index("--out") + 1], argv[argv.index("--script") + 1]
phase = os.environ["XT_PHASE"]
plan = json.load(open(os.environ["PLAN"]))
rows = [x.rstrip("\n").split("\t") for x in open(os.environ["XT_TABLE"], encoding="utf-8")]
with open(plan["calls"], "a") as f:
    f.write(json.dumps({"phase": phase, "argv": argv[1:], "rows": rows, "packages": os.environ["XT_PACKAGES"],
                        "script": os.path.basename(script)}) + "\n")
os.makedirs(out)
print("IMAGE light/a.png 1/1 AAAA")
print("the driver's own words in " + phase)
if phase not in plan.get("no_log", []):
    with open(os.path.join(out, "tour.txt"), "w", encoding="utf-8") as f:
        f.write("STARTED\nINFO phase %s\n" % phase)
        for fact in {"install": ["installed", "dictionary"], "again": ["again", "uninstalled", "anew"],
                     "gone": ["gone", "anew", "uninstalled"]}[phase]:
            for row in rows:
                line = "PASS %s %s it did" % (fact, row[0])
                for (p, a, n, what) in plan.get("say", []):
                    if (p, a, n) == (phase, fact, row[0]):
                        line = what
                if line:
                    f.write(line + "\n")
        f.write("DONE\n")
sys.exit(plan.get("status", {}).get(phase, 0))
'''

failures = []


def expect(what, true, seen=""):
    print("%s %s" % ("ok  " if true else "FAIL", what))
    if not true:
        failures.append(what)
        if seen:
            print("     " + str(seen).replace("\n", "\n     "))


def package(folder, entry, docs=DOCS):
    name, ident, title = entry
    with zipfile.ZipFile(os.path.join(folder, name), "w") as z:
        z.writestr("manifest.xml", "<package><name>%s</name><title>%s</title></package>" % (ident, title))
        if docs is not None:
            z.writestr("api.lcdoc", docs)


def run(entries=THREE, plan=None, extra=(), docs=DOCS):
    """(exit status, what the runner printed, the calls the driver got)."""
    root = tempfile.mkdtemp(prefix="packages-in-ide-")
    try:
        lce = os.path.join(root, "lce")
        os.makedirs(lce)
        for entry in entries:
            package(lce, entry, docs)
        tour, plan_file = os.path.join(root, "ui_tour.py"), os.path.join(root, "plan.json")
        plan = dict(plan or {}, calls=os.path.join(root, "calls"))
        with open(tour, "w") as f:
            f.write(TOUR)
        with open(plan_file, "w") as f:
            json.dump(plan, f)
        os.environ["PLAN"] = plan_file
        said = io.StringIO()
        with contextlib.redirect_stdout(said):
            status = runner.main([tour, os.path.join(root, "ide"), lce, "--out", os.path.join(root, "out")] + list(extra))
        calls = []
        if os.path.isfile(plan["calls"]):
            calls = [json.loads(x) for x in open(plan["calls"])]
        return status, said.getvalue(), calls
    finally:
        shutil.rmtree(root)


def line_of(text, name):
    found = [x for x in text.splitlines() if name in x and x.startswith(("ok ", "FAILED "))]
    return found[0] if len(found) == 1 else ""


def main():
    status, said, calls = run()
    expect("three good packages are green", status == 0 and "3 of 3 packages" in said and "FAILED" not in said, said)
    expect("the IDE is started three times, in order", [c["phase"] for c in calls] == ["install", "again", "gone"], calls)
    expect("with the script beside the runner", all(c["script"] == "ide-packages.livecodescript" for c in calls))
    rows = calls[0]["rows"] if calls else []
    expect("a library goes in before its helpers, whatever their names",
           [r[0] for r in rows] == [LIBRARY[0], HELPERS[0], OTHER[0]], rows)
    expect("a row is the file, id, title, entries, probe and what it must give",
           rows and rows[1] == [HELPERS[0], HELPERS[1], HELPERS[2], "3", "btFormatBytes(2048)", r"^2(\.0+)? KiB$"], rows)
    expect("a good run shows no line of the driver's", "the driver's own words" not in said, said)

    # one fact at a time, not told and told as a failure
    for phase, fact in runner.FACTS:
        status, said, _ = run(plan={"say": [[phase, fact, LIBRARY[0], ""]]})
        expect("%s, %s: a package the log does not name fails" % (phase, fact),
               status == 1 and line_of(said, LIBRARY[0]).startswith("FAILED")
               and "%s (%s): the log says nothing of it" % (fact, phase) in said and "2 of 3 packages" in said, said)
        status, said, _ = run(plan={"say": [[phase, fact, LIBRARY[0], "FAIL %s %s no such thing" % (fact, LIBRARY[0])]]})
        expect("%s, %s: a FAIL line fails it, and says why" % (phase, fact),
               status == 1 and "%s (%s): no such thing" % (fact, phase) in line_of(said, LIBRARY[0])
               and "2 of 3 packages" in said, said)

    status, said, _ = run(plan={"say": [["install", "installed", LIBRARY[0],
                                         "FAIL installed {0} first\nPASS installed {0} then".format(LIBRARY[0])]]})
    expect("a fact told twice, once as a failure, is one", status == 1 and "first" in line_of(said, LIBRARY[0]), said)
    status, said, _ = run(plan={"say": [["again", "again", LIBRARY[0], "PASS installed %s it did" % LIBRARY[0]]]})
    expect("a fact of one phase told in another does not count", status == 1 and "2 of 3 packages" in said, said)
    status, said, _ = run(plan={"say": [["install", "installed", LIBRARY[0], "PASS installed %s.old it did" % LIBRARY[0]]]})
    expect("nor does one told of a longer name", status == 1 and "2 of 3 packages" in said, said)

    for phase in runner.PHASES:
        status, said, _ = run(plan={"status": {phase: 1}})
        expect("%s: a driver that did not end well fails the run, though every fact was told" % phase,
               status == 1 and "did not end well: " + phase in said and "FAILED" in said.splitlines()[-1], said)
        expect("%s: and its words are shown, without the pictures" % phase,
               "the driver's own words in " + phase in said and "IMAGE" not in said, said)
    status, said, _ = run(plan={"no_log": ["again"]})
    expect("a start that left no log fails every package", status == 1 and "0 of 3 packages" in said, said)

    status, said, _ = run(plan={"say": [[phase, "uninstalled", LIBRARY[0],
                                         "PASS uninstalled %s but its folder is still there: C:/x" % LIBRARY[0]]
                                        for phase in ("again", "gone")]})
    expect("a folder that outlives its uninstall is named, once", status == 0
           and "still there when they had been uninstalled" in said and said.count(LIBRARY[0]) == 2, said)

    # what a probe must give is the row's own word for the system it is asked on
    row = runner.load_probes()[SYSTEM[1]]
    for platform, wants in (("linux-x86_64", row["expect"]), ("linux-arm64", row["expect"]),
                            ("windows-x86_64", row["expect_windows"]), ("macos-arm64", row["expect_macos"])):
        status, said, calls = run((SYSTEM, OTHER), extra=("--platform", platform))
        rows = {r[0]: r for r in calls[0]["rows"]} if calls else {}
        expect("%s: a library that names its system is asked for that one, and the others for theirs" % platform,
               status == 0 and rows[SYSTEM[0]][5] == wants and rows[OTHER[0]][5] == runner.load_probes()[OTHER[1]]["expect"],
               rows)
        expect("%s: the driver is told of it" % platform,
               all(c["argv"][-2:] == ["--platform", platform] for c in calls), calls)
    expect("this machine's own name does where none is given",
           [runner.system_of(x) for x in ("linux", "win32", "darwin")] == ["linux", "windows", "macos"])

    # refused before any IDE is started
    stranger = ("stranger-1.0.0.lce", "org.example.stranger", "A stranger")
    for what, entries, extra, docs, words in (
            ("a package with no probe", THREE + (stranger,), (), DOCS, "stranger-1.0.0.lce (org.example.stranger) has no probe"),
            ("two packages of one id", THREE + (("mqttxt-0.1.2.lce",) + OTHER[1:],), (), DOCS, "are both mqttxt"),
            ("a package without documentation", (OTHER,), (), None, "cannot be read"),
            ("a package that documents nothing", (OTHER,), (), "nothing\n", "no entry in its api.lcdoc"),
            ("a package without a title", (OTHER[:2] + ("",),), (), DOCS, "has no title"),
            ("an empty folder", (), (), DOCS, "no package to try"),
            ("--only with a name that is not there", THREE, ("--only", "serialxt"), DOCS, "no package to try")):
        status, said, calls = run(entries, extra=extra, docs=docs)
        expect("%s is refused, and no IDE is started" % what, status == 1 and words in said and not calls, said)
    status, said, calls = run(extra=("--only", "mqttxt"))
    expect("--only takes the package it names", status == 0 and "1 of 1 packages" in said
           and [r[0] for r in calls[0]["rows"]] == [OTHER[0]], said)

    # the other half: the script tells, in each phase, the facts asked of it
    text = open(runner.SCRIPT, encoding="utf-8").read()
    tasks = dict(re.findall(r'case "(\w+)"\n\s+put "([\w,]+)" into tTasks', text))
    expect("the script knows the runner's phases and no other", sorted(tasks) == sorted(runner.PHASES), tasks)
    installs = re.findall(r"(?ms)^command ipInstallAll pFact$.*?^end ipInstallAll$", text)
    expect("what installs them tells the fact it is given, and can say no",
           len(installs) == 1 and '"PASS" && pFact' in installs[0] and '"FAIL" && pFact' in installs[0])
    for phase, fact in runner.FACTS:
        bodies = "".join(re.findall(r"(?ms)^on ip_%s$.*?^end ip_%s$" % (t, t), text)[0]
                         for t in tasks.get(phase, "").split(",") if "on ip_%s\n" % t in text)
        expect('the script tells "%s" in %s, and can say no' % (fact, phase),
               'ipInstallAll "%s"' % fact in bodies or
               ('"PASS %s"' % fact in bodies and '"FAIL %s"' % fact in bodies))

    # the real table has what the script needs, for every row
    probes = runner.load_probes()
    expect("every row of the suite's table has a probe and what it must give",
           len(probes) > 1 and all(r["probe"] and r["expect"] for r in probes.values()))

    if failures:
        print("\ntest-run-packages-in-ide: %d FAILED" % len(failures))
        return 1
    print("\ntest-run-packages-in-ide: OK")
    return 0


if __name__ == "__main__":
    sys.exit(main())
