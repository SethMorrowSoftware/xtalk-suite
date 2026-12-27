#!/usr/bin/env python3
"""run-packages-in-ide.py - every .lce package of a release in a running IDE,
as a person has it: installed, answering, in the Dictionary, there again
after a restart, uninstalled, gone, and installed anew.

    run-packages-in-ide.py TOUR IDE LCE_DIR --out DIR
                           [--platform ID] [--only a,b] [--timeout SECONDS]

      TOUR     tools/ci/ui_tour.py of a checkout of OXT-Beyond, which starts
               its IDE on Windows, Linux and macOS with a script to run in it
      IDE      an IDE of an OXT-Beyond release, unpacked
      LCE_DIR  a folder of .lce packages, as a release of this repository
               holds them

WHY THIS FILE EXISTS (2026-12-27). lce-packages.yml loads every package on
the server engine, with the Extension Manager's own checks, and
run-published-selftests.py runs the self-tests there. Neither is an IDE:
nobody installs a package that way. Until this date one package here and one
there had been installed by hand, and none of most of them (work plan 1.2
#29). This starts the IDE itself three times over one user's folders, with
tools/ide-packages.livecodescript in it, which does what the Extension
Manager does:

    install   revIDEExtensionInstall, the package's probe, its entries in
              the Dictionary
    again     the IDE started again: every package there by itself and
              answering, then uninstalled, installed anew and uninstalled
    gone      the IDE started once more: none is there; then installed anew
              and uninstalled

WHAT GREEN MEANS. Every package of LCE_DIR owes all the FACTS below, each a
PASS line of its own in its phase: a package the script never came to is a
failure, not a silence. The driver must have ended each phase well too (every
step done, no script error in any of the IDE's windows, no dialog). The
probes and what they must give are the ones lce-packages.yml uses
(tools/build-lce-packages.py PACKAGES), with a row's own word for Windows or
macOS where it has one; a package that has none there is refused. The
Dictionary must hold exactly the entries the package's own api.lcdoc does.

The packages go into the extensions folder of whoever runs this, and out of
it again. To keep a computer's own out of it on Linux, give HOME another
folder. An IDE that has some of these built in (a full OXT-Beyond) reads "it
was there before it was installed": use a "core" download, which has none.

Fixture: tools/test-run-packages-in-ide.py.
"""

import argparse
import glob
import importlib.util
import os
import re
import subprocess
import sys
import xml.etree.ElementTree as ET
import zipfile

HERE = os.path.dirname(os.path.abspath(__file__))
SCRIPT = os.path.join(HERE, "ide-packages.livecodescript")

# (phase, the fact every package owes in it)
FACTS = (
    ("install", "installed"),
    ("install", "dictionary"),
    ("again", "again"),
    ("again", "uninstalled"),
    ("again", "anew"),
    ("gone", "gone"),
    ("gone", "anew"),
    ("gone", "uninstalled"),
)
PHASES = ("install", "again", "gone")

# The lines OXT-Beyond's docs format opens an entry with: one Name: for each
# handler, one Library: for the library itself
ENTRY = re.compile(r"^(?:Name|Library):", re.M)


def load_probes():
    """{package id: its row} of tools/build-lce-packages.py, in load order."""
    spec = importlib.util.spec_from_file_location("lce_builder", os.path.join(HERE, "build-lce-packages.py"))
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module.rows_by_id()


def system_of(platform):
    """linux, windows or macos, of the driver's --platform or Python's name
    for this machine's."""
    for start, system in (("win", "windows"), ("mac", "macos"), ("darwin", "macos")):
        if platform.startswith(start):
            return system
    return "linux"


def read_package(path):
    """(id, title, how many Dictionary entries it documents) of a package."""
    with zipfile.ZipFile(path) as z:
        manifest = ET.fromstring(z.read("manifest.xml"))
        docs = z.read("api.lcdoc").decode("utf-8")
    return (manifest.findtext("name") or "").strip(), (manifest.findtext("title") or "").strip(), \
        len(ENTRY.findall(docs))


def table(folder, probes, only=(), system="linux"):
    """([(file, id, title, entries, probe, expect)] in the order to install
    them, [what is wrong])."""
    found, problems = {}, []
    for path in sorted(glob.glob(os.path.join(folder, "*.lce"))):
        name = os.path.basename(path)
        try:
            ident, title, entries = read_package(path)
        except (KeyError, ET.ParseError, UnicodeDecodeError, zipfile.BadZipFile) as err:
            problems.append("%s cannot be read: %s" % (name, err))
            continue
        if only and re.sub(r"-[0-9][^-]*\.lce$", "", name) not in only:
            continue
        if ident not in probes:
            problems.append("%s (%s) has no probe in tools/build-lce-packages.py" % (name, ident))
        elif ident in found:
            problems.append("%s and %s are both %s" % (found[ident][0], name, ident))
        elif not title or not entries:
            problems.append("%s has %s" % (name, "no title" if not title else "no entry in its api.lcdoc"))
        else:
            found[ident] = (name, ident, title, str(entries), probes[ident]["probe"],
                            probes[ident].get("expect_" + system, probes[ident]["expect"]))
    rows = [found[ident] for ident in probes if ident in found]
    for row in rows:
        if any("\t" in field or "\n" in field for field in row):
            problems.append("%s: a tab or a new line in %r" % (row[0], row))
    if not rows:
        problems.append("no package to try in %s" % folder)
    return rows, problems


def read_facts(path):
    """{(fact, file): (True for PASS, detail)} of a phase's log. A fact told
    twice is a failure if either said so."""
    facts = {}
    if not os.path.isfile(path):
        return facts
    with open(path, encoding="utf-8", errors="replace") as f:
        for line in f:
            word = line.rstrip("\r\n").split(" ", 3)
            if word[0] not in ("PASS", "FAIL") or len(word) < 3:
                continue
            key, good = (word[1], word[2]), word[0] == "PASS"
            if key in facts and not facts[key][0]:
                continue
            facts[key] = (good, word[3] if len(word) > 3 else "")
    return facts


def run_phase(args, phase, table_file):
    """The driver's exit status for one start of the IDE. What it prints goes
    to a file (it prints every picture as text): on a failure its lines are
    shown without the pictures."""
    out = os.path.join(args.out, phase)
    env = dict(os.environ, XT_PHASE=phase, XT_TABLE=table_file.replace("\\", "/"),
               XT_PACKAGES=os.path.abspath(args.packages).replace("\\", "/"))
    command = [sys.executable, args.tour, "--install", args.ide, "--out", out, "--script", SCRIPT,
               "--timeout", str(args.timeout)]
    if args.platform:
        command += ["--platform", args.platform]
    log = os.path.join(args.out, phase + ".log")
    with open(log, "wb") as f:
        status = subprocess.call(command, env=env, stdout=f, stderr=subprocess.STDOUT)
    if status != 0:
        print("--- the IDE's driver ended with %d (%s)" % (status, phase))
        with open(log, encoding="utf-8", errors="replace") as f:
            for line in f:
                if not line.startswith("IMAGE "):
                    print("    " + line.rstrip("\r\n")[:400])
        print("---")
    return status


def main(argv=None):
    for stream in (sys.stdout, sys.stderr):
        # Windows' console on a runner writes cp1252; a title may not fit
        if hasattr(stream, "reconfigure"):
            stream.reconfigure(errors="backslashreplace")
    ap = argparse.ArgumentParser(description="Every .lce package of a release in a running IDE.")
    ap.add_argument("tour", help="tools/ci/ui_tour.py of an OXT-Beyond checkout")
    ap.add_argument("ide", help="an unpacked IDE of an OXT-Beyond release")
    ap.add_argument("packages", help="a folder of .lce packages")
    ap.add_argument("--out", required=True, help="a folder for the logs and pictures")
    ap.add_argument("--platform", default="", help="the driver's --platform (default: this machine's)")
    ap.add_argument("--only", default="", help="comma-separated packages, by file name without the version")
    ap.add_argument("--timeout", type=int, default=600, help="seconds for each start of the IDE (default: %(default)s)")
    args = ap.parse_args(argv)
    only = [x.strip() for x in args.only.split(",") if x.strip()]

    rows, problems = table(args.packages, load_probes(), only, system_of(args.platform or sys.platform))
    if problems:
        for x in problems:
            print("run-packages-in-ide: " + x)
        return 1
    args.out = os.path.abspath(args.out)
    os.makedirs(args.out, exist_ok=True)
    table_file = os.path.join(args.out, "packages.tsv")
    with open(table_file, "w", encoding="utf-8", newline="\n") as f:
        f.write("".join("\t".join(row) + "\n" for row in rows))

    seen, ended = {}, {}
    for phase in PHASES:
        ended[phase] = run_phase(args, phase, table_file)
        for (fact, name), told in read_facts(os.path.join(args.out, phase, "tour.txt")).items():
            seen[(phase, fact, name)] = told

    good = 0
    for row in rows:
        why = []
        for phase, fact in FACTS:
            passed, detail = seen.get((phase, fact, row[0]), (False, "the log says nothing of it"))
            if not passed:
                why.append("%s (%s): %s" % (fact, phase, detail))
        if why:
            print("FAILED  %-34s %s" % (row[0], "; ".join(why)))
        else:
            good += 1
            print("ok      %-34s %s, %s" % (row[0], seen[("install", "installed", row[0])][1],
                                            seen[("install", "dictionary", row[0])][1]))
    kept = {n for (p, fact, n), told in seen.items() if fact == "uninstalled" and told[0] and "still there" in told[1]}
    if kept:
        print("\nTheir folders were still there when they had been uninstalled (Windows keeps the file of a library "
              "the engine has loaded): %s" % ", ".join(sorted(kept)))
    broken = [phase for phase in PHASES if ended[phase] != 0]
    if broken:
        print("\nThe IDE's driver did not end well: %s" % ", ".join(broken))
    print("\nrun-packages-in-ide: %d of %d packages installed, answered, were in the Dictionary, were there again "
          "after a restart, were uninstalled, and installed anew%s"
          % (good, len(rows), "" if good == len(rows) and not broken else ": FAILED"))
    return 0 if good == len(rows) and not broken else 1


if __name__ == "__main__":
    sys.exit(main())
