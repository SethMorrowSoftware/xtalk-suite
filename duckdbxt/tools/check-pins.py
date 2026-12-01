#!/usr/bin/env python3
"""check-pins.py - the pinned DuckDB, said the same way everywhere.

duckdbxt builds DuckDB from source at a pinned commit (CMakeLists.txt). Its
version is then WRITTEN in more places, and a hand-copied number goes stale
silently (the suite root's lesson): the line in CMakeLists.txt's comment and
its OVERRIDE_GIT_DESCRIBE (which is what DuckDB reports as its version),
THIRD-PARTY-LICENSES.md (which a package ships as the notice of what is
inside it), the version text the smoke test and the engine self-test expect
from the built library, and the example in the binding's doc block.

    python3 tools/check-pins.py
        the gate, compiler-free.

    python3 tools/check-pins.py --source <checkout>
        also, over the FETCHED source of a configured build (the native
        lane runs this): the checkout is at the pinned commit's tree, and
        its third_party/ holds exactly the folders THIRD-PARTY-LICENSES.md
        accounts for, so a pin bump that brings a new bundled library fails
        here until the notice names it.

Exit status: 0 held, 1 a difference, 2 an input could not be read.
"""
import os
import re
import subprocess
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
FILES = (("CMakeLists.txt",), ("THIRD-PARTY-LICENSES.md",), ("tests", "smoke_test.c"),
         ("tests", "engine-selftest.lc"), ("src", "duckdbxt.lcb"))


def read_pin(cmake_text):
    """((version, commit), problems) from CMakeLists.txt."""
    c = re.search(r'set\(DUCKDBXT_DUCKDB_COMMIT\s+"([0-9a-f]{40})"\)\s+#\s*v([0-9.]+)', cmake_text)
    v = re.search(r"^#   DuckDB ([0-9][0-9.]*)\s+MIT", cmake_text, re.M)
    d = re.search(r'set\(DUCKDBXT_DUCKDB_DESCRIBE\s+"v([0-9.]+)-0-g([0-9a-f]{10})"\)', cmake_text)
    if not c or not v or not d:
        return None, ["CMakeLists.txt: cannot find the DuckDB pin (DUCKDBXT_DUCKDB_COMMIT with its "
                      "version comment, DUCKDBXT_DUCKDB_DESCRIBE, and the line in the comment's table)"]
    problems = []
    if len({c.group(2), v.group(1), d.group(1)}) != 1:
        problems.append("CMakeLists.txt names DuckDB %s (commit comment), %s (table) and %s (describe)"
                        % (c.group(2), v.group(1), d.group(1)))
    if not c.group(1).startswith(d.group(2)):
        problems.append("CMakeLists.txt: DUCKDBXT_DUCKDB_DESCRIBE's g%s is not the pinned commit %s"
                        % (d.group(2), c.group(1)))
    return (v.group(1), c.group(1)), problems


def check(cmake_text, licenses_text, smoke_text, selftest_text, lcb_text):
    """Problems. Pure: the fixture test drives it on mutated text."""
    pin, problems = read_pin(cmake_text)
    if pin is None:
        return problems
    version, commit = pin
    if not re.search(r"\bDuckDB %s\b" % re.escape(version), licenses_text):
        problems.append("THIRD-PARTY-LICENSES.md does not name DuckDB %s" % version)
    if commit not in licenses_text:
        problems.append("THIRD-PARTY-LICENSES.md does not name the pinned commit %s" % commit)
    for stray in sorted(set(re.findall(r"\b[0-9a-f]{40}\b", licenses_text)) - {commit}):
        problems.append("THIRD-PARTY-LICENSES.md names a commit that is not the pin: %s" % stray)
    if '"v%s"' % version not in smoke_text:
        problems.append('tests/smoke_test.c does not expect "v%s" from ddx_library_version' % version)
    if '"v%s"' % version not in selftest_text:
        problems.append('tests/engine-selftest.lc does not expect "v%s" from duckLibraryVersion' % version)
    if 'such as "v%s"' % version not in re.sub(r"\s+", " ", lcb_text):
        problems.append('src/duckdbxt.lcb: duckLibraryVersion\'s doc block does not give "v%s"' % version)
    return problems


def bundled(licenses_text):
    """The third_party/ folders the notice accounts for: `third_party/<name>`
    written in it."""
    return set(re.findall(r"`third_party/([A-Za-z0-9_.-]+)`", licenses_text))


def check_source(checkout, commit, licenses_text):
    problems = []
    try:
        head = subprocess.run(["git", "-C", checkout, "rev-parse", "HEAD"], capture_output=True,
                              text=True, check=True).stdout.strip()
        if head != commit:
            problems.append("the checkout is at %s, the pin is %s" % (head, commit))
    except (OSError, subprocess.CalledProcessError) as e:
        problems.append("cannot ask git for the checkout's commit: %s" % e)
    tp = os.path.join(checkout, "third_party")
    try:
        have = {d for d in os.listdir(tp) if os.path.isdir(os.path.join(tp, d))}
    except OSError as e:
        return problems + ["cannot list %s: %s" % (tp, e)]
    named = bundled(licenses_text)
    for d in sorted(have - named):
        problems.append("third_party/%s is in the source and THIRD-PARTY-LICENSES.md does not account for it" % d)
    for d in sorted(named - have):
        problems.append("THIRD-PARTY-LICENSES.md accounts for third_party/%s, which the source does not have" % d)
    return problems


def main(argv):
    try:
        texts = [open(os.path.join(ROOT, *p), encoding="utf-8").read() for p in FILES]
    except OSError as e:
        print("check-pins: cannot read its inputs: %s" % e)
        return 2
    problems = check(*texts)
    pin, _ = read_pin(texts[0])
    source = None
    if "--source" in argv:
        i = argv.index("--source")
        source = argv[i + 1] if i + 1 < len(argv) else None
        if source is None:
            print("check-pins: --source needs a folder")
            return 2
    if source and not problems:
        problems += check_source(source, pin[1], texts[1])
    if problems:
        print("check-pins: FAILED")
        for p in problems:
            print("  - " + p)
        return 1
    print("check-pins: OK (DuckDB %s at %s%s)" % (pin[0], pin[1][:10],
                                                  "; the fetched source agrees" if source else ""))
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
