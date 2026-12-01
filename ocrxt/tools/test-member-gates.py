#!/usr/bin/env python3
"""test-member-gates.py - prove tools/check-pins.py FIRES.

A gate that cannot fail prints OK over anything (the suite root's "fixture
before gate"). Each case takes the REAL files, breaks one of them one way in
memory, and requires the gate to refuse the result with a problem that names
the break. The unbroken files must pass. A case whose text is no longer in
its file fails as "the fixture is stale".
"""
import importlib.util
import os
import sys

HERE = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
spec = importlib.util.spec_from_file_location("ocx_check_pins", os.path.join(HERE, "tools", "check-pins.py"))
PINS = importlib.util.module_from_spec(spec)
spec.loader.exec_module(PINS)

# (label, file index in PINS.FILES, old, new, a word the problem must contain)
CASES = [
    ("a commit moved without its version comment", 0,
     'set(OCRXT_TESSERACT_COMMIT "4292f6890aa86ef64eba32090358f40f69dd6d28")  # 5.5.5',
     'set(OCRXT_TESSERACT_COMMIT "4292f6890aa86ef64eba32090358f40f69dd6d28")  # 5.5.6', "5.5.6"),
    ("a pin no FetchContent fetches", 0,
     "GIT_TAG        ${OCRXT_LEPTONICA_COMMIT}", "GIT_TAG        1.87.0", "OCRXT_LEPTONICA_COMMIT"),
    ("the table line left behind", 0, "#   libpng          1.6.59", "#   libpng          1.6.58", "1.6.58"),
    ("a pin gone", 0, 'set(OCRXT_ZLIB_COMMIT', 'set(OCRXT_ZLIB_REV', "zlib's pin"),
    ("the notice names another version", 1, "## Leptonica 1.87.0", "## Leptonica 1.86.0",
     "'## Leptonica 1.87.0'"),
    ("the notice lacks a commit", 1, "9217719d3a58633923b096af4c1d50d304768a64",
     "a0a0a0a0a0a0a0a0a0a0a0a0a0a0a0a0a0a0a0a0", "not a pin"),
    ("the shim's language data unpinned", 2, '"tessdata_best/e12c65a915945e4c28e237a9b52bc4a8f39a0cec"',
     '"tessdata_best/main"', "tessdata_best"),
    ("the shim's language data moved alone", 2, '"tessdata_fast/87416418657359cb625c412a48b6e1d6d41c29bd"',
     '"tessdata_fast/1111111111111111111111111111111111111111"', "smoke_test.c"),
    ("the smoke test expects other language data", 3,
     '"tessdata_fast/87416418657359cb625c412a48b6e1d6d41c29bd/eng',
     '"tessdata_fast/2222222222222222222222222222222222222222/eng', "smoke_test.c"),
    ("the engine self-test expects another Tesseract", 4, "tesseract 5.5.5; leptonica 1.87.0",
     "tesseract 5.5.4; leptonica 1.87.0", "engine-selftest.lc"),
    ("the doc block's example is stale", 5, "tesseract 5.5.5; leptonica 1.87.0",
     "tesseract 5.5.4; leptonica 1.87.0", "doc block"),
]


def main():
    texts = [open(os.path.join(HERE, *p), encoding="utf-8").read() for p in PINS.FILES]
    failed = 0
    if PINS.check(*texts):
        print("FAIL the unbroken files must pass: %s" % PINS.check(*texts)[:3])
        failed += 1
    for label, which, old, new, want in CASES:
        if old not in texts[which]:
            print("FAIL %s: the fixture is stale (its text is not in %s)" % (label, "/".join(PINS.FILES[which])))
            failed += 1
            continue
        mutated = list(texts)
        mutated[which] = texts[which].replace(old, new, 1)
        problems = PINS.check(*mutated)
        if not problems:
            print("FAIL %s: the gate passed it" % label)
            failed += 1
        elif not any(want in p for p in problems):
            print("FAIL %s: refused, but no problem says %r: %s" % (label, want, problems[:3]))
            failed += 1
    # the source half: a checkout at another commit, and one missing
    import subprocess
    import tempfile
    with tempfile.TemporaryDirectory() as tmp:
        repo = os.path.join(tmp, "tesseract-src")
        os.makedirs(repo)
        env = dict(os.environ, GIT_AUTHOR_NAME="t", GIT_AUTHOR_EMAIL="t@t", GIT_COMMITTER_NAME="t",
                   GIT_COMMITTER_EMAIL="t@t")
        subprocess.run(["git", "init", "-q", repo], check=True, env=env)
        subprocess.run(["git", "-C", repo, "commit", "-q", "--allow-empty", "-m", "x"], check=True, env=env)
        pins, _ = PINS.read_pins(texts[0])
        problems = PINS.check_source(tmp, pins)
        if not any("the Tesseract checkout is at" in p for p in problems):
            print("FAIL a checkout at another commit: not refused: %s" % problems[:3])
            failed += 1
        if not any("no checkout of zlib" in p for p in problems):
            print("FAIL a missing checkout: not refused: %s" % problems[:3])
            failed += 1
    if failed:
        print("test-member-gates: FAILED (%d)" % failed)
        return 1
    print("test-member-gates: OK (%d mutations of the pin each refused by name; the unbroken files pass)"
          % len(CASES))
    return 0


if __name__ == "__main__":
    sys.exit(main())
