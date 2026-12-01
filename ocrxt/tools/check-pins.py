#!/usr/bin/env python3
"""check-pins.py - the pinned libraries and language data, said the same way
everywhere.

ocrxt builds zlib, libpng, libjpeg-turbo, Leptonica and Tesseract from
source at pinned commits (CMakeLists.txt), and Google's cpu_features too on
Android, and names the commits of
Tesseract's two language-data repositories in the shim (ocx_language_url).
Their versions are then WRITTEN in more places, and a hand-copied number goes
stale silently (the suite root's lesson):

  * CMakeLists.txt itself: each commit's version comment and the line of
    the comment's table;
  * THIRD-PARTY-LICENSES.md (which a package ships as the notice of what is
    inside it): every library's name, version and commit, and no commit that
    is not a pin;
  * the version text the engine self-test expects from the built library,
    and the example in ocrLibraryVersion's doc block (Tesseract and
    Leptonica report their own versions, so a pin bump that forgets them
    fails there);
  * the two language-data commits, in the shim, the smoke test and the
    engine self-test.

    python3 tools/check-pins.py
        the gate, compiler-free.

    python3 tools/check-pins.py --source <folder>
        also, over the FETCHED sources of a configured build (the native
        lane runs this over build/_deps): each checkout, found as
        <folder>/<name>-src or <folder>/<name>, is at its pinned commit
        (cpu_features only where the build fetched it: Android's).

Exit status: 0 held, 1 a difference, 2 an input could not be read.
"""
import os
import re
import subprocess
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
FILES = (("CMakeLists.txt",), ("THIRD-PARTY-LICENSES.md",), ("src", "ocr_shim.cpp"),
         ("tests", "smoke_test.c"), ("tests", "engine-selftest.lc"), ("src", "ocrxt.lcb"))

# (CMake variable stem, the FetchContent name, the name the table and the
# notice use)
LIBRARIES = (("ZLIB", "zlib", "zlib"), ("LIBPNG", "libpng", "libpng"),
             ("LIBJPEG", "libjpeg", "libjpeg-turbo"), ("LEPTONICA", "leptonica", "Leptonica"),
             ("TESSERACT", "tesseract", "Tesseract"), ("CPU_FEATURES", "cpu_features", "cpu_features"))
# Fetched only for an Android build (Tesseract requires it there): --source
# checks its checkout when the build has one, and says it was absent.
ANDROID_ONLY = ("cpu_features",)
DATA = ("tessdata_fast", "tessdata_best")


def read_pins(cmake_text):
    """({name: (version, commit)}, problems) from CMakeLists.txt."""
    pins, problems = {}, []
    for stem, _, name in LIBRARIES:
        c = re.search(r'set\(OCRXT_%s_COMMIT\s+"([0-9a-f]{40})"\)\s+#\s*v?([0-9][0-9.]*)' % stem, cmake_text)
        t = re.search(r"^#   %s\s+([0-9][0-9.]*)\s" % re.escape(name), cmake_text, re.M)
        if not c or not t:
            problems.append("CMakeLists.txt: cannot find %s's pin (OCRXT_%s_COMMIT with its version "
                            "comment, and its line in the comment's table)" % (name, stem))
            continue
        if c.group(2) != t.group(1):
            problems.append("CMakeLists.txt names %s %s (commit comment) and %s (table)"
                            % (name, c.group(2), t.group(1)))
        if "GIT_TAG        ${OCRXT_%s_COMMIT}" % stem not in cmake_text:
            problems.append("CMakeLists.txt: no FetchContent fetches ${OCRXT_%s_COMMIT}" % stem)
        pins[name] = (c.group(2), c.group(1))
    return pins, problems


def read_data(shim_text):
    """({repository: commit}, problems) from the shim's ocx_language_url."""
    found = dict(re.findall(r'"(tessdata_fast|tessdata_best)/([0-9a-f]{40})"', shim_text))
    problems = ["src/ocr_shim.cpp: ocx_language_url does not pin %s to a commit" % d
                for d in DATA if d not in found]
    return found, problems


def check(cmake_text, licenses_text, shim_text, smoke_text, selftest_text, lcb_text):
    """Problems. Pure: the fixture test drives it on mutated text."""
    pins, problems = read_pins(cmake_text)
    data, more = read_data(shim_text)
    problems += more
    for name, (version, commit) in sorted(pins.items()):
        if not re.search(r"^## %s %s\b" % (re.escape(name), re.escape(version)), licenses_text, re.M):
            problems.append("THIRD-PARTY-LICENSES.md has no heading '## %s %s'" % (name, version))
        if commit not in licenses_text:
            problems.append("THIRD-PARTY-LICENSES.md does not name %s's pinned commit %s" % (name, commit))
    known = {c for _, c in pins.values()} | set(data.values())
    for stray in sorted(set(re.findall(r"\b[0-9a-f]{40}\b", licenses_text)) - known):
        problems.append("THIRD-PARTY-LICENSES.md names a commit that is not a pin: %s" % stray)
    if "Tesseract" in pins and "Leptonica" in pins:
        said = "tesseract %s; leptonica %s" % (pins["Tesseract"][0], pins["Leptonica"][0])
        if said not in selftest_text:
            problems.append('tests/engine-selftest.lc does not expect "%s" from ocrLibraryVersion' % said)
        if said not in re.sub(r"\s+", " ", lcb_text):
            problems.append('src/ocrxt.lcb: ocrLibraryVersion\'s doc block does not give "%s"' % said)
    for repo, commit in sorted(data.items()):
        for label, text in (("tests/smoke_test.c", smoke_text), ("tests/engine-selftest.lc", selftest_text)):
            if "%s/%s" % (repo, commit) not in text:
                problems.append("%s does not expect %s at the shim's commit %s" % (label, repo, commit))
            for other in sorted(set(re.findall(r"%s/([0-9a-f]{40})" % repo, text)) - {commit}):
                problems.append("%s expects %s at %s, not the shim's commit" % (label, repo, other))
    return problems


def check_source(folder, pins):
    problems = []
    for _, fetch, name in LIBRARIES:
        if name not in pins:
            continue
        checkout = None
        for cand in (os.path.join(folder, fetch + "-src"), os.path.join(folder, fetch)):
            if os.path.isdir(cand):
                checkout = cand
                break
        if checkout is None and name in ANDROID_ONLY:
            continue
        if checkout is None:
            problems.append("no checkout of %s in %s (%s-src or %s)" % (name, folder, fetch, fetch))
            continue
        try:
            head = subprocess.run(["git", "-C", checkout, "rev-parse", "HEAD"], capture_output=True,
                                  text=True, check=True).stdout.strip()
        except (OSError, subprocess.CalledProcessError) as e:
            problems.append("cannot ask git for %s's commit: %s" % (name, e))
            continue
        if head != pins[name][1]:
            problems.append("the %s checkout is at %s, the pin is %s" % (name, head, pins[name][1]))
    return problems


def main(argv):
    try:
        texts = [open(os.path.join(ROOT, *p), encoding="utf-8").read() for p in FILES]
    except OSError as e:
        print("check-pins: cannot read its inputs: %s" % e)
        return 2
    problems = check(*texts)
    pins, _ = read_pins(texts[0])
    source = None
    if "--source" in argv:
        i = argv.index("--source")
        source = argv[i + 1] if i + 1 < len(argv) else None
        if source is None:
            print("check-pins: --source needs a folder")
            return 2
    if source and not problems:
        problems += check_source(source, pins)
    if problems:
        print("check-pins: FAILED")
        for p in problems:
            print("  - " + p)
        return 1
    print("check-pins: OK (%s; the language data at two pinned commits%s)" % (
        ", ".join("%s %s" % (n, pins[n][0]) for _, _, n in LIBRARIES),
        "; the fetched sources agree" if source else ""))
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
