#!/usr/bin/env python3
"""run-engine-selftest.py - docxt's engine lane, as one command.

    python3 tools/run-engine-selftest.py --oxt-bin <folder of OXT-Beyond's binaries>
        [--engine <path>] [--out <folder>] [--min-passed N] [--libreoffice]

It runs tests/engine-selftest.livecodescript on OXT-Beyond's standalone
engine with -ui (no window and no display needed), with DOCXT_OUT naming an
empty folder, and holds it to an exit of 0 and a last line
"SUMMARY <passed> 0" with at least --min-passed checks: an engine that
printed nothing, or a run that collapsed to a few checks, is a failure, not
a pass. Then, over the documents that run wrote:

  1. tools/verify-output.py reads them with Python's zipfile and XML parser,
     which share no code with the library;
  2. tools/test-verify-output.py breaks a copy of each one way and requires
     the verifier to refuse it, so a verifier that cannot fail fails here;
  3. with --libreoffice, LibreOffice (soffice, a second reader of .docx that
     shares nothing with either) converts each to text, and the lines must
     be the ones verify-output expects. The lane installs it on Linux.

Engine facts this relies on (the family's, from artnetxt's runner): -ui
needs no display, so DISPLAY is removed; on Windows the engine is a
GUI-subsystem program whose stdout is read from a file it inherits, never a
pipe; a compile error in the startup stack makes the engine wait forever
rather than exit, so the run has a timeout; paths the engine reads are
forward-slash on every platform.
"""

import argparse
import importlib.util
import os
import re
import shutil
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
IS_WIN = sys.platform.startswith("win")
EXE = ".exe" if IS_WIN else ""


def find_engine(bin_dir):
    """The standalone engine beside lc-compile: what an app ships. The IDE
    engine (LiveCode-Community) is the fallback, for a folder that has
    only that one."""
    cands = []
    for d in (bin_dir, os.path.dirname(bin_dir)):
        cands += [os.path.join(d, "standalone-community" + EXE),
                  os.path.join(d, "Standalone-Community.app", "Contents", "MacOS", "Standalone-Community"),
                  os.path.join(d, "LiveCode-Community" + EXE)]
    for c in cands:
        if os.path.isfile(c):
            return c
    sys.exit("run-engine-selftest: no engine in %s (looked for %s)" % (bin_dir, ", ".join(cands)))


def posix(path):
    return os.path.abspath(path).replace("\\", "/")


def run_selftest(engine, out_dir, timeout):
    env = dict(os.environ)
    for var in ("DISPLAY", "WAYLAND_DISPLAY"):
        env.pop(var, None)
    env["DOCXT_OUT"] = posix(out_dir)
    env.pop("DOCXT_LIB", None)
    script = posix(os.path.join(HERE, "tests", "engine-selftest.livecodescript"))
    kw = {"creationflags": subprocess.CREATE_NEW_PROCESS_GROUP} if IS_WIN else {"start_new_session": True}
    with tempfile.TemporaryFile() as out, tempfile.TemporaryFile() as err:
        p = subprocess.Popen([engine, "-ui", script], stdout=out, stderr=err,
                             stdin=subprocess.DEVNULL, env=env, cwd=HERE, **kw)
        try:
            status = p.wait(timeout=timeout)
        except subprocess.TimeoutExpired:
            status = None
            if IS_WIN:
                subprocess.run(["taskkill", "/F", "/T", "/PID", str(p.pid)], capture_output=True)
            else:
                import signal
                try:
                    os.killpg(p.pid, signal.SIGKILL)
                except OSError:
                    pass
            p.wait()
        out.seek(0)
        err.seek(0)
        return (status, out.read().decode("utf-8", "replace").replace("\r\n", "\n"),
                err.read().decode("utf-8", "replace"))


def load(name):
    spec = importlib.util.spec_from_file_location(name.replace("-", "_"),
                                                  os.path.join(HERE, "tools", name + ".py"))
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    return mod


def run_tool(name, folder):
    """A sibling tool's main() over folder, its output printed as it is."""
    mod = load(name)
    saved = sys.argv
    sys.argv = [name + ".py", folder]
    try:
        return mod.main()
    finally:
        sys.argv = saved


def libreoffice(out_dir, soffice):
    """LibreOffice's text of each document, line for line against what
    verify-output.py expects of its body. Returns the problems."""
    verify = load("verify-output")
    problems = []
    with tempfile.TemporaryDirectory() as tmp:
        # A profile of its own, so a LibreOffice the runner already started
        # (or a locked default profile) cannot swallow the conversion.
        profile = "file:///" + posix(os.path.join(tmp, "profile")).lstrip("/")
        docs = sorted(f for f in os.listdir(out_dir) if f.endswith(".docx"))
        cmd = [soffice, "-env:UserInstallation=" + profile, "--headless",
               "--convert-to", "txt:Text (encoded):UTF8", "--outdir", os.path.join(tmp, "txt")]
        cmd += [os.path.join(out_dir, f) for f in docs]
        r = subprocess.run(cmd, capture_output=True, text=True, timeout=600)
        for f in docs:
            path = os.path.join(tmp, "txt", f[:-5] + ".txt")
            if not os.path.exists(path):
                problems.append("%s: LibreOffice did not convert it (%s)" % (f, (r.stdout + r.stderr).strip()[-300:]))
                continue
            text = open(path, encoding="utf-8").read().lstrip("﻿").replace("\r\n", "\n")
            lines = text.split("\n")
            if lines and lines[-1] == "":
                lines.pop()
            want = verify.EXPECT.get(f)
            if want is not None:
                expect = []
                for w in want:
                    expect += [None] if w is None else w.split("\n")
                if len(lines) != len(expect) or any(e is not None and e != h for h, e in zip(lines, expect)):
                    problems.append("%s: LibreOffice reads %r, expected %r" % (f, lines, expect))
            elif f == "letters-merged.docx":
                dear = [x for x in lines if x.startswith("Dear ")]
                if dear != ["Dear Grace,", "Dear Hedy,", "Dear Rosalind,"]:
                    problems.append("%s: LibreOffice reads the letters %r" % (f, dear))
            elif f == "letters-100.docx":
                dear = [x for x in lines if x.startswith("Dear ")]
                if len(dear) != 100:
                    problems.append("%s: LibreOffice reads %d letters, not 100" % (f, len(dear)))
            elif f == "invoice-unchanged.docx":
                if "Invoice {{number}}" not in lines:
                    problems.append("%s: LibreOffice does not read the template's own tags: %r" % (f, lines[:3]))
            print("LibreOffice read %s: %d lines" % (f, len(lines)))
    return problems


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--oxt-bin", help="the folder of OXT-Beyond's binaries (lc-compile's folder)")
    ap.add_argument("--engine", help="the engine itself, instead of finding it in --oxt-bin")
    ap.add_argument("--out", help="where the documents go (default: a temporary folder)")
    ap.add_argument("--min-passed", type=int, default=50)
    ap.add_argument("--timeout", type=int, default=300)
    ap.add_argument("--libreoffice", action="store_true",
                    help="also read every document with LibreOffice (soffice on PATH)")
    args = ap.parse_args()
    if not args.engine and not args.oxt_bin:
        ap.error("name --oxt-bin or --engine")
    engine = args.engine or find_engine(os.path.abspath(args.oxt_bin))
    out_dir = args.out or tempfile.mkdtemp(prefix="docxt-out-")
    os.makedirs(out_dir, exist_ok=True)
    if os.listdir(out_dir):
        sys.exit("run-engine-selftest: %s is not empty; the checks need only this run's documents" % out_dir)
    print("engine: %s" % engine)
    print("documents: %s" % out_dir)

    status, out, err = run_selftest(engine, out_dir, args.timeout)
    print(out.rstrip())
    if err.strip():
        print("stderr:\n" + err.rstrip())
    failed = []
    summary = re.findall(r"^SUMMARY (\d+) (\d+)$", out, re.M)
    if status is None:
        failed.append("the engine did not finish in %d s (a compile error in a startup stack "
                      "waits forever)" % args.timeout)
    elif status != 0:
        failed.append("the engine exited %s" % status)
    if not summary or out.rstrip().split("\n")[-1] != "SUMMARY %s %s" % summary[-1]:
        failed.append("no SUMMARY line at the end")
    else:
        passed, fails = int(summary[-1][0]), int(summary[-1][1])
        if fails:
            failed.append("%d check(s) failed" % fails)
        if passed < args.min_passed:
            failed.append("only %d checks ran, under the floor of %d" % (passed, args.min_passed))
    if failed:
        print("run-engine-selftest: FAILED - " + "; ".join(failed))
        return 1

    if run_tool("verify-output", out_dir) != 0:
        print("run-engine-selftest: FAILED - verify-output refused the documents")
        return 1
    if run_tool("test-verify-output", out_dir) != 0:
        print("run-engine-selftest: FAILED - verify-output did not refuse every break")
        return 1
    if args.libreoffice:
        soffice = shutil.which("soffice") or shutil.which("libreoffice")
        if not soffice:
            print("run-engine-selftest: FAILED - --libreoffice, and no soffice on PATH")
            return 1
        problems = libreoffice(out_dir, soffice)
        for p in problems:
            print("FAIL " + p)
        if problems:
            print("run-engine-selftest: FAILED - LibreOffice read %d document(s) differently" % len(problems))
            return 1
    print("run-engine-selftest: OK (%s checks in the engine; the files verified%s)"
          % (summary[-1][0], ", and read by LibreOffice" if args.libreoffice else ""))
    return 0


if __name__ == "__main__":
    sys.exit(main())
