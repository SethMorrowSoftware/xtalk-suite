#!/usr/bin/env python3
"""check-checker-drift.py - every member's copy of a carried file is the SAME
file.

Each member carries its own tools/check-livecodescript.py (and, where it has
docs gates, tools/check-docs-style.py) so the member stays self-contained
when worked on in isolation or mirrored to a standalone repository. The
standing cost of copy-per-member is drift, and the suite paid it in full:
the copies diverged into two independent implementations, sodiumxt's did not
know `switch` (it reported phantom problems in dispatchers and would have
hidden a real imbalance), and a fix applied to one copy was not applied to
the suite. The copies are unified now, and this gate is what keeps them
unified: it FAILS when any copy's bytes differ from its siblings', so "fix
one copy" is no longer a state the tree can quietly be in.

Since 2026-08-15 the same rule covers the carried family engineering
template (templates/CLAUDE.md) - the TEMPLATE_SETS registry below records
why - and since 2026-11-21 the in-engine test runners of oscxt, midixt and
artnetxt, with their harness halves under tests/ (TESTS_SETS).

    python3 tools/check-checker-drift.py

Exit code 0 = every copy set is byte-identical, 1 = drift.
"""
import hashlib
import os
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))

# tool name -> the members that must carry a byte-identical copy under
# <member>/tools/
COPY_SETS = {
    "check-livecodescript.py": ["sodiumxt", "torrentxt", "enetxt",
                                "datachannelxt", "onionxt", "coinxt",
                                "riptide", "nocloud", "box2dxt",
                                "holde-em", "nostrxt", "curlxt", "box3dxt",
                                "audioxt", "render3dxt", "pdfxt", "xlsxt", "gamepadxt",
                                "barcodext", "webpxt", "oscxt", "midixt",
                                "artnetxt", "duckdbxt",
                                "docxt", "mailxt", "mssqlxt", "ocrxt", "aixt", "jsxt", "lanxt",
                                "gpioxt", "camxt", "mqttxt", "serialxt", "spellxt"],
    # The shim-coverage gate and its fixture (2026-11-20): written once for
    # barcodext and webpxt, which find their own files by name, so the
    # copies are one file and stay one (aixt's since 2026-11-30).
    "check-shim-coverage.py": ["barcodext", "webpxt", "aixt", "jsxt", "lanxt", "gpioxt",
                               "camxt", "serialxt", "spellxt"],
    "test-shim-coverage.py": ["barcodext", "webpxt", "aixt", "jsxt", "lanxt", "gpioxt",
                              "camxt", "serialxt", "spellxt"],
    "check-docs-style.py": ["sodiumxt", "onionxt", "coinxt", "riptide",
                            "nostrxt"],
    # ONE interpreter, two carriers (2026-08-23): the nostrxt execution gate
    # extended coinxt's lcs-interp.py IN ITS HOME (coinxt's 300-check gate is
    # the regression proof that the extension is additive) and carries a
    # byte-identical copy, the checker model exactly - so an interpreter
    # lesson learned in one member cannot quietly not apply to the other.
    # archivext was the third carrier from 2026-09-15 (it brought the ONE
    # additive extension its JSON reader needed, offset/byteOffset with the
    # engine's skip argument, made in coinxt's home copy first) until it left
    # for its own repository on 2026-09-21; the extension stays in both
    # remaining copies.
    "lcs-interp.py": ["coinxt", "nostrxt"],
    # The three ShowControl members (2026-11-21) share the runners that
    # compile and RUN their code in a real engine with no window: one copy
    # per member so each stands alone, and one implementation, so a fix to
    # how a test is staged, timed out or counted reaches all three. What
    # differs per member (which suites, which peers, which libraries) lives
    # in each member's tools/runner_config.py, which is NOT in this set.
    "run-lcb-tests.py": ["oscxt", "midixt", "artnetxt"],
    "run-lcs-tests.py": ["oscxt", "midixt", "artnetxt"],
    "build-api-reference.py": ["oscxt", "midixt", "artnetxt"],
}

# The other halves of those runners, under <member>/tests/: the in-engine
# harness every Script suite runs inside, and the LCB assertion module
# every LCB suite imports. A drifted harness would count, time out or
# report differently in one member, and the runners read its output.
TESTS_SETS = {
    "lcs/_runner.livecodescript": ["oscxt", "midixt", "artnetxt"],
    "lcb/_support.lcb": ["oscxt", "midixt", "artnetxt"],
}

# carried document name -> the members that must carry a byte-identical copy
# under <member>/templates/. The family engineering template was, until
# 2026-08-15, the one carried family file with NO drift machinery at all,
# which is exactly the pre-unification checker state this gate exists to
# forbid. Its own header calls it a living document whose value "is
# proportional to how faithfully it is updated" and warns that a lesson not
# written down "will be paid for again" - and the 2026-08-15 audit found that
# state in the tree: the two copies identical only by discipline, the content
# two days stale against the family's newest lessons, and nothing anywhere to
# fail a build over either. Same law as the checkers now: edit one copy, copy
# byte-identically to the rest in the same change, and this gate proves it
# happened.
TEMPLATE_SETS = {
    "CLAUDE.md": ["onionxt", "coinxt"],
}


def main():
    failures = []
    checked = 0
    sets = 0
    for subdir, registry in (("tools", COPY_SETS),
                             ("templates", TEMPLATE_SETS),
                             ("tests", TESTS_SETS)):
        for name, members in sorted(registry.items()):
            sets += 1
            rel = subdir + "/" + name
            digests = {}
            for member in members:
                path = os.path.join(ROOT, member, subdir, name)
                if not os.path.exists(path):
                    failures.append("%s: missing from %s/" % (rel, member))
                    continue
                with open(path, "rb") as f:
                    digests.setdefault(
                        hashlib.sha256(f.read()).hexdigest(),
                        []).append(member)
                checked += 1
            if len(digests) > 1:
                groups = ", ".join("{%s}" % ", ".join(ms)
                                   for ms in sorted(digests.values()))
                failures.append(
                    "%s has DRIFTED into %d variants: %s - re-sync every "
                    "copy byte-identically (edit one, copy to the rest) in "
                    "the same change" % (rel, len(digests), groups))
    if failures:
        print("check-checker-drift: %d FAILURE(S)" % len(failures))
        for f in failures:
            print("  " + f)
        return 1
    print("check-checker-drift: OK (%d copies across %d carried files, "
          "byte-identical per file)" % (checked, sets))
    return 0


if __name__ == "__main__":
    sys.exit(main())
