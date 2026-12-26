#!/usr/bin/env python3
"""test-stack-size.py - prove the 720p budget gate fires on all three legs.

The gate reported "OK (43 stack window dimension(s) in 27 file(s))" for months
while measuring NOTHING in nocloud, whose only sizing call parenthesises its
title. That is a count of what it PARSED, printed as what it CHECKED - the shape
root CLAUDE.md records for coinxt's constant gate. Rewriting nocloud's window to
1600x1200 did not change the number or the verdict.

So the fixtures are deliberately not just "an oversize window fails". The three
legs are:
  1. STRICT   - an oversize dimension it can read.
  2. LOOSE    - a sizing line it CANNOT read is a failure, not a silent skip.
  3. CROSS    - a stack that builds a window (per check-ui-kit-drift's ADOPTERS
                or EXEMPT) and contributes no dimension at all is a failure.
Leg 3 is the one that would have caught the original bug, and legs 1 and 2 both
pass against the blind version - which is why all three are here.

The fixtures were cut into nocloud's own line until 2026-12-24, when that app
left the kit and with it `uiChrome`. They are cut into sodium-demo's now, and
leg 1 writes the parenthesised title there, so that spelling stays proven with
no shipped stack using it.

USAGE
    python3 tools/test-stack-size.py
"""

import contextlib
import importlib.util
import io
import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
HOST = os.path.join(ROOT, "sodiumxt", "examples", "sodium-demo.livecodescript")

spec = importlib.util.spec_from_file_location(
    "css", os.path.join(HERE, "check-stack-size.py"))
GATE = importlib.util.module_from_spec(spec)
spec.loader.exec_module(GATE)

CHROME = 'uiChrome "SodiumXT - authenticated crypto for xTalk", 820, 640'


def run():
    buf = io.StringIO()
    with contextlib.redirect_stdout(buf):
        rc = GATE.main()
    return rc, buf.getvalue()


CASES = [
    ("STRICT: an oversize window it CAN read",
     lambda t: t.replace(CHROME, CHROME.replace("820, 640", "1600, 1200"), 1),
     "exceeds the 720p budget"),
    ("STRICT: the same behind a title in parentheses, with a band height",
     lambda t: t.replace(CHROME, 'uiChrome ("SodiumXT " & kVersion), 1600, 1200, 56', 1),
     "exceeds the 720p budget"),
    ("LOOSE: a sizing line it CANNOT read is a failure, not a skip",
     lambda t: t.replace(CHROME, 'uiChrome tTitle, tW, tH, 56', 1),
     "measured by NOTHING"),
    ("CROSS: a window-building stack contributing no dimension at all",
     lambda t: t.replace(CHROME, '-- ' + CHROME, 1),
     "contributes no measured dimension"),
    ("LINE: a line excused in one file is still a miss in another",
     lambda t: t.replace(CHROME, CHROME + "\n   set the width of this stack to tW", 1),
     "measured by NOTHING"),
]


def main():
    rc, out = run()
    if rc != 0:
        print("test-stack-size: the tree is not clean to begin with\n" + out)
        return 1
    # 47 since 2026-08-24: enet-internet-chat landed with its own uiChrome.
    # 48 since 2026-08-29: riptide-social's fifth card (the phase-8 Nostr
    # rail, re-landed with the boot runner), and every card calls uiChrome.
    # 49 since 2026-08-31: coinxt/examples/coin-wallet.livecodescript, the
    # wallet app, whose single uiChrome call sizes its one card.
    # 50 since 2026-09-15: archivext/examples/archivext-demo.livecodescript,
    # the three-apps-in-one explorer, one uiChrome call at 1180x630.
    # 51 since 2026-09-20: archivext/examples/archive-gallery.livecodescript,
    # the picture gallery, one uiChrome call at the same 1180x630.
    # 49 since 2026-09-21: archivext left for its own repository, taking
    # both of its stacks with it.
    # 50 since 2026-09-24: tests/suite-selftest.core.livecodescript adopted
    # the kit (D-23), so its uiChrome call now sizes the suite paste's board
    # at kStWidth x kStHeight beside the scaffold's own sizing lines.
    # 52 since 2026-09-25: the same core's stamped rebuild re-asserts that
    # size, a width line and a height line at kStWidth x kStHeight (review:
    # a board resized and reopened failed its own 1200 x 640 boot check).
    # 53 since 2026-11-20: render3dxt/examples/render3d-physics-demo
    # .livecodescript, one uiChrome call at kRdWinW x kRdWinH (980 x 620).
    # 55 since 2026-11-21: curlxt/examples/curlxt-live.livecodescript, the
    # first curlxt demo, a width line and a height line at 1180 x 640.
    # 56 the same day: box3dxt/examples/box3dxt-orb-island.livecodescript,
    # the b3k Kit's example game, one uiChrome call at 1104x640.
    # 58 since 2026-11-21: audioxt/examples/audioxt-demo.livecodescript, a
    # width line and a height line at kAdWidth x kAdHeight (960 x 600).
    # 59 since 2026-11-21: xlsxt/examples/xlsxt-demo.livecodescript, one
    # uiChrome call at kXdWidth x kXdHeight (960 x 640).
    # 61 the same day: gamepadxt/examples/gamepad-lab.livecodescript,
    # Gamepad Lab, a width line and a height line at 1180 x 640.
    # 67 the same day: the three ShowControl showcases, each a width line
    # and a height line at 1100 x 620 (oscxt's osc-show-surface at kOsdW x
    # kOsdH, midixt's midi-stage at kMdsW x kMdsH, artnetxt's
    # artnet-light-board at kAlbW x kAlbH).
    # 69 the same day, merged with the pdfxt branch: pdfxt/examples/
    # pdfxt-demo.livecodescript, the PDF viewer, a width line and a height
    # line at kPvWidth x kPvHeight (1180 x 630). (It first carried one
    # uiChrome call at that size, then left the kit for OXT-Beyond's dark
    # look the same day.)
    # 70 since 2026-12-24: nocloud left the kit, so its one uiChrome call
    # became a width line and a height line at kQsWinWidth x kQsWinHeight
    # (1040 x 640).
    # 71 since 2026-12-26: mqttxt/examples/mqtt-desk.livecodescript, MQTT
    # Desk, one uiChrome call at 900 x 600.
    # 73 since the same day: serialxt/examples/serial-bench.livecodescript,
    # Serial Bench, a width line and a height line at kSbW x kSbH
    # (1100 x 620).
    # 74 since 2026-12-26: spellxt/examples/spellxt-demo.livecodescript, one
    # uiChrome call at kSpWinW x kSpWinH (1000 x 620).
    if "74 stack window dimension" not in out:
        print("test-stack-size: expected 74 measured dimensions, got:\n" + out)
        return 1

    original = open(HOST, encoding="utf-8").read()
    if CHROME not in original:
        print("test-stack-size: fixture stale - sodium-demo's uiChrome line changed")
        return 1

    bad = 0
    try:
        for label, mutate, expect in CASES:
            open(HOST, "w", encoding="utf-8").write(mutate(original))
            rc, out = run()
            if rc == 0:
                bad += 1
                print("  SURVIVED: %s" % label)
            elif expect not in out:
                bad += 1
                print("  MISDIAGNOSED: %s\n      wanted %r in the output, got:\n%s"
                      % (label, expect, out))
    finally:
        open(HOST, "w", encoding="utf-8").write(original)

    # STALE: an excuse whose line has gone is a failure
    GATE.LOOSE_LINE_EXEMPT[(GATE.ORB, "set the width of this stack to tGone")] = "a test"
    try:
        rc, out = run()
        if rc == 0 or "a stale excuse" not in out:
            bad += 1
            print("  SURVIVED: STALE: an excuse for a line that is not there")
    finally:
        del GATE.LOOSE_LINE_EXEMPT[(GATE.ORB, "set the width of this stack to tGone")]

    if bad:
        print("test-stack-size: %d leg(s) not proven" % bad)
        return 1
    rc, _ = run()
    if rc != 0:
        print("test-stack-size: sodium-demo was NOT restored")
        return 1
    print("test-stack-size: OK (%d leg(s), each fires and names its own reason, "
          "tree restored)" % (len(CASES) + 1))
    return 0


if __name__ == "__main__":
    sys.exit(main())
