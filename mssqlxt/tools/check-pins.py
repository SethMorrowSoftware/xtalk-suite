#!/usr/bin/env python3
"""check-pins.py - the pinned FreeTDS, said the same way everywhere.

mssqlxt builds FreeTDS from source at a pinned commit (CMakeLists.txt). Its
version is then WRITTEN in more places, and a hand-copied number goes stale
silently (the suite root's lesson): the line in CMakeLists.txt's comment
table, THIRD-PARTY-LICENSES.md (which a package ships as the notice of what
is inside it, with the source a user may ask for under the LGPL), the
version text the smoke test and the engine self-test expect from the built
library, and the example in the binding's doc block.

    python3 tools/check-pins.py
        the gate, compiler-free.

    python3 tools/check-pins.py --source <checkout>
        also, over the FETCHED source of a configured build (the native
        lane runs this): the checkout is at the pinned commit, and the five
        headers FreeTDS generates with Perl and gperf, made again from it,
        are the ones committed in src/freetds/generated/ (bar each one's
        stamp line, which names a path or a date). Needs perl and gperf.

Exit status: 0 held, 1 a difference, 2 an input could not be read.
"""
import os
import re
import shutil
import subprocess
import sys
import tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
FILES = (("CMakeLists.txt",), ("THIRD-PARTY-LICENSES.md",), ("tests", "smoke_test.c"),
         ("tests", "engine-selftest.lc"), ("src", "mssqlxt.lcb"))
GENERATED = os.path.join(ROOT, "src", "freetds", "generated")
# Where FreeTDS's own CMake makes each (src/tds/CMakeLists.txt): the folder
# the script runs in and its arguments; encodings.pl writes two files.
TDS_SCRIPTS = (("tds_willconvert.h", ["tds_willconvert.pl", "../../include/freetds/proto.h"]),
               ("num_limits.h", ["num_limits.pl"]),
               ("tds_types.h", ["types.pl", "../../misc/types.csv", "../../include/freetds/proto.h"]))
ENCODING_FILES = ("encodings.h", "charset_lookup.h")
# The one line of each generated file that records where and when it was
# made, never what it holds.
STAMP = re.compile(r"^.*(This file produced from|Command-line:).*$", re.M)


def read_pin(cmake_text):
    """((version, commit), problems) from CMakeLists.txt."""
    c = re.search(r'set\(MSSQLXT_FREETDS_COMMIT\s+"([0-9a-f]{40})"\)\s+#\s*v([0-9.]+)', cmake_text)
    v = re.search(r"^#   FreeTDS ([0-9][0-9.]*)\s+LGPL", cmake_text, re.M)
    if not c or not v:
        return None, ["CMakeLists.txt: cannot find the FreeTDS pin (MSSQLXT_FREETDS_COMMIT with its "
                      "version comment, and the line in the comment's table)"]
    problems = []
    if c.group(2) != v.group(1):
        problems.append("CMakeLists.txt names FreeTDS %s (commit comment) and %s (table)"
                        % (c.group(2), v.group(1)))
    return (v.group(1), c.group(1)), problems


def check(cmake_text, licenses_text, smoke_text, selftest_text, lcb_text):
    """Problems. Pure: the fixture test drives it on mutated text."""
    pin, problems = read_pin(cmake_text)
    if pin is None:
        return problems
    version, commit = pin
    # The two iconv libraries inside the companion (prepare.cmake, edit 2):
    # the notice names the same pins the build fetches.
    allowed = {commit}
    wi = re.search(r'set\(MSSQLXT_WINICONV_COMMIT\s+"([0-9a-f]{40})"\)\s+#\s*v([0-9.]+)', cmake_text)
    li_v = re.search(r'set\(MSSQLXT_LIBICONV_VERSION\s+"([0-9.]+)"\)', cmake_text)
    li_s = re.search(r'set\(MSSQLXT_LIBICONV_SHA256\s+"([0-9a-f]{64})"\)', cmake_text)
    if not wi or not li_v or not li_s:
        problems.append("CMakeLists.txt: cannot find the win-iconv and GNU libiconv pins "
                        "(MSSQLXT_WINICONV_COMMIT with its version comment, MSSQLXT_LIBICONV_VERSION, "
                        "MSSQLXT_LIBICONV_SHA256)")
    else:
        allowed.add(wi.group(1))
        if wi.group(1) not in licenses_text or ("win-iconv %s" % wi.group(2)) not in licenses_text:
            problems.append("THIRD-PARTY-LICENSES.md does not name win-iconv %s at %s"
                            % (wi.group(2), wi.group(1)))
        if ("GNU libiconv %s" % li_v.group(1)) not in licenses_text or li_s.group(1) not in licenses_text:
            problems.append("THIRD-PARTY-LICENSES.md does not name GNU libiconv %s with its SHA-256"
                            % li_v.group(1))
    if not re.search(r"\bFreeTDS %s\b" % re.escape(version), licenses_text):
        problems.append("THIRD-PARTY-LICENSES.md does not name FreeTDS %s" % version)
    if commit not in licenses_text:
        problems.append("THIRD-PARTY-LICENSES.md does not name the pinned commit %s" % commit)
    for stray in sorted(set(re.findall(r"\b[0-9a-f]{40}\b", licenses_text)) - allowed):
        problems.append("THIRD-PARTY-LICENSES.md names a commit that is not the pin: %s" % stray)
    want = "freetds v%s" % version
    if want not in smoke_text:
        problems.append('tests/smoke_test.c does not expect "%s" from msx_library_version' % want)
    if want not in selftest_text:
        problems.append('tests/engine-selftest.lc does not expect "%s" from mssqlLibraryVersion' % want)
    if 'such as "mssqlxt ABI 1; %s"' % want not in re.sub(r"\s+", " ", lcb_text):
        problems.append('src/mssqlxt.lcb: mssqlLibraryVersion\'s doc block does not give "%s"' % want)
    return problems


def unstamped(text):
    return STAMP.sub("", text)


def regenerate(checkout, out):
    """Makes the five headers from the checkout into `out`; problems."""
    tds = os.path.join(checkout, "src", "tds")
    enc = os.path.join(checkout, "include", "freetds")
    try:
        for name, args in TDS_SCRIPTS:
            with open(os.path.join(out, name), "w", encoding="utf-8") as f:
                subprocess.run(["perl"] + args, cwd=tds, stdout=f, check=True)
        with open(os.path.join(out, "encodings.h"), "w", encoding="utf-8") as f:
            subprocess.run(["perl", os.path.join(enc, "encodings.pl"), enc, "gperf"], cwd=out,
                           stdout=f, stderr=subprocess.DEVNULL, check=True)
    except (OSError, subprocess.CalledProcessError) as e:
        return ["cannot make FreeTDS's generated headers (perl and gperf are needed): %s" % e]
    return []


def check_source(checkout, commit):
    problems = []
    try:
        head = subprocess.run(["git", "-C", checkout, "rev-parse", "HEAD"], capture_output=True,
                              text=True, check=True).stdout.strip()
        if head != commit:
            problems.append("the checkout is at %s, the pin is %s" % (head, commit))
    except (OSError, subprocess.CalledProcessError) as e:
        problems.append("cannot ask git for the checkout's commit: %s" % e)
    out = tempfile.mkdtemp(prefix="mssqlxt-generated-")
    try:
        problems += regenerate(checkout, out)
        if problems:
            return problems
        for name in [n for n, _ in TDS_SCRIPTS] + list(ENCODING_FILES):
            try:
                made = open(os.path.join(out, name), encoding="utf-8").read()
                kept = open(os.path.join(GENERATED, name), encoding="utf-8").read()
            except OSError as e:
                problems.append("cannot read %s: %s" % (name, e))
                continue
            if unstamped(made) != unstamped(kept):
                problems.append("src/freetds/generated/%s is not what the pinned FreeTDS generates: "
                                "copy the new one in (with its stamp line made neutral)" % name)
    finally:
        shutil.rmtree(out, ignore_errors=True)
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
        problems += check_source(source, pin[1])
    if problems:
        print("check-pins: FAILED")
        for p in problems:
            print("  - " + p)
        return 1
    print("check-pins: OK (FreeTDS %s at %s%s)" % (pin[0], pin[1][:10],
                                                   "; the fetched source agrees and makes the same "
                                                   "five headers" if source else ""))
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
