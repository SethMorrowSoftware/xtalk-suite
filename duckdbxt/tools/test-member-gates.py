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
spec = importlib.util.spec_from_file_location("ddx_check_pins", os.path.join(HERE, "tools", "check-pins.py"))
PINS = importlib.util.module_from_spec(spec)
spec.loader.exec_module(PINS)

# (label, file index in PINS.FILES, old, new, a word the problem must contain)
CASES = [
    ("the commit moved without its version comment", 0,
     'set(DUCKDBXT_DUCKDB_COMMIT "069cc9f9b5be802405797faecc284961b07c70ef")  # v1.5.6',
     'set(DUCKDBXT_DUCKDB_COMMIT "069cc9f9b5be802405797faecc284961b07c70ef")  # v1.5.7', "1.5.7"),
    ("the describe names another commit", 0,
     '"v1.5.6-0-g069cc9f9b5"', '"v1.5.6-0-g1111111111"', "DESCRIBE"),
    ("the table line left behind", 0, "#   DuckDB 1.5.6   MIT", "#   DuckDB 1.5.5   MIT", "1.5.5"),
    ("the notice names another version", 1, "## DuckDB 1.5.6", "## DuckDB 1.5.5", "does not name DuckDB 1.5.6"),
    ("the notice lacks the commit", 1, "069cc9f9b5be802405797faecc284961b07c70ef",
     "a0a0a0a0a0a0a0a0a0a0a0a0a0a0a0a0a0a0a0a0", "not the pin"),
    ("the smoke test expects another version", 2, '"v1.5.6"', '"v1.5.5"', "smoke_test.c"),
    ("the engine self-test expects another version", 3, '"v1.5.6"', '"v1.5.5"', "engine-selftest.lc"),
    ("the doc block's example is stale", 4, 'such as "v1.5.6"', 'such as "v1.5.5"', "doc block"),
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
    # the source half: a third_party folder the notice does not account for
    named = PINS.bundled(texts[1])
    if "zstd" not in named or "catch" not in named:
        print("FAIL the notice's accounted folders were not read (zstd, catch): %s" % sorted(named)[:5])
        failed += 1
    if failed:
        print("test-member-gates: FAILED (%d)" % failed)
        return 1
    print("test-member-gates: OK (%d mutations of the pin each refused by name; the unbroken files pass)"
          % len(CASES))
    return 0


if __name__ == "__main__":
    sys.exit(main())
