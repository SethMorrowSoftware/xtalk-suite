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
spec = importlib.util.spec_from_file_location("msx_check_pins", os.path.join(HERE, "tools", "check-pins.py"))
PINS = importlib.util.module_from_spec(spec)
spec.loader.exec_module(PINS)

# (label, file index in PINS.FILES, old, new, a word the problem must contain)
CASES = [
    ("the commit moved without its version comment", 0,
     'set(MSSQLXT_FREETDS_COMMIT "5212de1c52dbf50c42576f575ed4ac23d12faaf0")  # v1.5.9',
     'set(MSSQLXT_FREETDS_COMMIT "5212de1c52dbf50c42576f575ed4ac23d12faaf0")  # v1.5.10', "1.5.10"),
    ("the table line left behind", 0, "#   FreeTDS 1.5.9   LGPL", "#   FreeTDS 1.5.8   LGPL", "1.5.8"),
    ("the notice names another version", 1, "## FreeTDS 1.5.9", "## FreeTDS 1.5.8", "does not name FreeTDS 1.5.9"),
    ("the notice lacks the commit", 1, "5212de1c52dbf50c42576f575ed4ac23d12faaf0",
     "a0a0a0a0a0a0a0a0a0a0a0a0a0a0a0a0a0a0a0a0", "not the pin"),
    ("the notice names another win-iconv", 1, "win-iconv 0.0.11", "win-iconv 0.0.10", "win-iconv"),
    ("the win-iconv pin moved without the notice", 0, "70a279dcfe6318bbe63e019e33b3230b55c19762",
     "b0b0b0b0b0b0b0b0b0b0b0b0b0b0b0b0b0b0b0b0", "win-iconv"),
    ("the notice names another libiconv", 1, "GNU libiconv 1.18", "GNU libiconv 1.17", "libiconv 1.18"),
    ("the libiconv hash moved without the notice", 0,
     "3b08f5f4f9b4eb82f151a7040bfd6fe6c6fb922efe4b1659c66ea933276965e8",
     "1111111111111111111111111111111111111111111111111111111111111111", "SHA-256"),
    ("the smoke test expects another version", 2, "freetds v1.5.9", "freetds v1.5.8", "smoke_test.c"),
    ("the engine self-test expects another version", 3, "freetds v1.5.9", "freetds v1.5.8", "engine-selftest.lc"),
    ("the doc block's example is stale", 4, '"mssqlxt ABI 1; freetds v1.5.9"', '"mssqlxt ABI 1; freetds v1.5.8"', "doc block"),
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
    # the source half: a generated header's stamp line is ignored, its body is not
    body = "/*\n * This file produced from /x/encodings.pl on Mon\n */\nint a;\n"
    if PINS.unstamped(body) != PINS.unstamped(body.replace("/x/", "/y/")):
        print("FAIL a stamp line that differs only in its path must compare equal")
        failed += 1
    if PINS.unstamped(body) == PINS.unstamped(body.replace("int a;", "int b;")):
        print("FAIL a generated header whose body differs must compare different")
        failed += 1
    if failed:
        print("test-member-gates: FAILED (%d)" % failed)
        return 1
    print("test-member-gates: OK (%d mutations of the pin each refused by name; the unbroken files pass)"
          % len(CASES))
    return 0


if __name__ == "__main__":
    sys.exit(main())
