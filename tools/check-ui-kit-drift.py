#!/usr/bin/env python3
"""check-ui-kit-drift.py - the demo UI kit is ONE block, byte-identical
everywhere it is carried.

tools/ui-kit.livecodescript is the master; each adopting demo stack embeds
the block between its BEGIN/END marker lines verbatim, so every demo stays a
single paste-and-run file (the suite rule) while the suite keeps one look.
That is the same shape as the per-member checker copies, and it fails the
same way the checkers once did: a fix applied to one copy and not the others.
check-checker-drift.py is the precedent; this gate is that idea for the kit.

Four failure modes, all fatal:
  - a registered adopter whose embedded block differs from the master
    (drift: the look was patched in place instead of in the master);
  - a file that carries the BEGIN marker but is not registered below
    (adoption must be deliberate, so a new adopter is a one-line change
    HERE in the same commit);
  - a registered adopter with no marker (the kit was dropped or the file
    moved, and the registry would otherwise rot into a list of exemptions
    nobody re-reads - the coverage-gate lesson);
  - a stack that BUILDS A WINDOW (it sizes a stack or calls uiChrome) but
    neither adopts the kit nor carries a written exemption below. This is
    what makes "every demo is a kit adopter" a property of the tree rather
    than of one cleanup pass - the fleet was unified once (2026-08-14) and
    without this check the next demo would fork the look again.

The suite paste's hand-written half, tests/suite-selftest.core.livecodescript,
is an ADOPTER since D-23 (2026-09-24) - it left EXEMPT that day - and the
GENERATED paste built from it is skipped by exact path through
GENERATED_CARRIERS, never by content. tools/test-ui-kit-drift.py proves each
of those fires: drift in the core, a byte copy of the paste planted elsewhere,
the table emptied, the core re-exempted, the core unregistered.
"""

import glob
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)

MASTER = os.path.join("tools", "ui-kit.livecodescript")

# Adopters, repo-relative. Adding a demo to the kit means carrying the block
# AND adding it here, in the same commit.
ADOPTERS = [
    "start-here.livecodescript",
    os.path.join("coinxt", "examples", "coinxt-demo.livecodescript"),
    os.path.join("coinxt", "examples", "coin-wallet.livecodescript"),
    os.path.join("datachannelxt", "examples", "datachannel-dht-chat.livecodescript"),
    os.path.join("datachannelxt", "examples", "datachannel-loopback.livecodescript"),
    os.path.join("enetxt", "examples", "enet-internet-chat.livecodescript"),
    os.path.join("enetxt", "examples", "enet-lan-chat.livecodescript"),
    os.path.join("onionxt", "examples", "onionxt-demo.livecodescript"),
    os.path.join("onionxt", "examples", "onion-httpd", "spike.livecodescript"),
    os.path.join("riptide", "examples", "riptide-social.livecodescript"),
    os.path.join("sodiumxt", "examples", "sodium-demo.livecodescript"),
    os.path.join("torrentxt", "examples", "torrent-client.livecodescript"),
    os.path.join("torrentxt", "examples", "torrent-dht-channels.livecodescript"),
    os.path.join("torrentxt", "examples", "torrent-quickshare.livecodescript"),
    os.path.join("torrentxt", "examples", "torrent-rp1-chat.livecodescript"),
    os.path.join("xlsxt", "examples", "xlsxt-demo.livecodescript"),
    os.path.join("tests", "suite-closing-pass.livecodescript"),
    os.path.join("nostrxt", "examples", "nostrxt-demo.livecodescript"),
    # render3dxt's Box3D-driven picture (2026-11-20): the kit's chrome round
    # one image the stack itself builds
    os.path.join("render3dxt", "examples",
                 "render3d-physics-demo.livecodescript"),
    # box3dxt's Kit game wears the demos' look: its view is the Kit's image and
    # its side panel is form chrome (unlike box2dxt's canvas games, D-18)
    os.path.join("box3dxt", "examples", "box3dxt-orb-island.livecodescript"),
    # mqttxt's desk (2026-12-26): three cards of form chrome
    os.path.join("mqttxt", "examples", "mqtt-desk.livecodescript"),
    # the suite paste's hand-written half: it wears the demos' look since D-23
    # (2026-09-24) and keeps the harness scaffold for its report plumbing
    os.path.join("tests", "suite-selftest.core.livecodescript"),
    # spellxt's demo (2026-12-26): a field checked as it is typed in
    os.path.join("spellxt", "examples", "spellxt-demo.livecodescript"),
]

# GENERATED CARRIERS, skipped BY EXACT PATH and never by content. The suite
# paste carries the core's copy of this block, but tools/build-suite-selftest.py
# writes it and hoists the block's constants above the paste's first handler,
# so it is deliberately NOT byte-identical to the master; its --check pins it
# to the core, whose copy this gate checks. The same table is in all three
# carried-block drift gates, at module level so each fixture can prove the
# skip is load-bearing and path-exact.
GENERATED_CARRIERS = {
    os.path.join("tests", "suite-selftest.livecodescript"):
        "generated from the core by tools/build-suite-selftest.py, which hoists "
        "its carried blocks' declarations; --check pins it to the core",
}

BEGIN = ("-- ==== SUITE UI KIT v2 BEGIN (verbatim copy; master: "
         "tools/ui-kit.livecodescript; gate: tools/check-ui-kit-drift.py) ====")
END = "-- ==== SUITE UI KIT v2 END ===="

# Window-building stacks that legitimately do NOT carry the kit, each with
# the reason a reader needs. A stale entry (file gone, or it adopted after
# all) fails the gate, so this cannot rot into folklore.
EXEMPT = {
    os.path.join("enetxt", "tests", "enet-selftest.livecodescript"):
        "carries the harness scaffold block instead (its own drift gate)",
    os.path.join("datachannelxt", "tests", "datachannel-selftest.livecodescript"):
        "carries the harness scaffold block instead (its own drift gate)",
    os.path.join("torrentxt", "tests", "torrent-selftest.livecodescript"):
        "carries the harness scaffold block instead (its own drift gate)",
    os.path.join("coinxt", "tests", "coin-selftest.livecodescript"):
        "carries the harness scaffold block instead (its own drift gate)",
    # box2dxt's stacks are GAMES: canvas worlds drawn by the member's own
    # b2k Kit (whose embedded copies have their own sync gate,
    # box2dxt/tools/sync-embedded-kit.py) - form chrome is not their UI
    # language. PERMANENT by owner decision D-18 (2026-08-27; box2dxt/CLAUDE.md
    # section 10): converting would add a second 300-line block to every
    # paste for no visual change. These reasons said "phase-2" until
    # 2026-09-24, a deferral the decision had already closed.
    os.path.join("box2dxt", "examples", "box2dxt-demo.livecodescript"):
        "game canvas on the member's own embedded Kit; permanent by D-18",
    os.path.join("box2dxt", "examples", "box2dxt-platformer.livecodescript"):
        "game canvas on the member's own embedded Kit; permanent by D-18",
    os.path.join("box2dxt", "examples", "box2dxt-slingshot.livecodescript"):
        "game canvas on the member's own embedded Kit; permanent by D-18",
    os.path.join("box2dxt", "examples", "box2dxt-contraption-builder.livecodescript"):
        "game canvas on the member's own embedded Kit; permanent by D-18",
    os.path.join("box2dxt", "examples", "box2dxt-spike-gamekit.livecodescript"):
        "game canvas on the member's own embedded Kit; permanent by D-18",
    os.path.join("box2dxt", "examples", "box2dxt-selftest.livecodescript"):
        "box2dxt's harness matches the kit by value, not by block; permanent by D-18",
    # holde-em's table is a game in the box2dxt mold: a canvas drawn by the
    # b2k Kit's sprites (cards) and bodies (chips), with the member's own
    # dark-felt chrome. Permanent by the same decision the box2dxt games
    # carry, D-18 (2026-08-27; holde-em/CLAUDE.md rule 10).
    os.path.join("holde-em", "src", "holdem.livecodescript"):
        "game table on the b2k Kit; permanent by D-18",
    # No Cloud Quick Share is a product, not a demo, and since 2026-12-24 one
    # script is its desktop window, the same window in the system's dark
    # colours, and a page on a phone 320 points wide. The kit is one light
    # look at fixed places. The app draws its own instead (the `qu` handlers):
    # every colour from one of two tables (quTheme), every control placed anew
    # for the window it finds. It is where the kit's card look came from; the
    # kit keeps it for the demos.
    os.path.join("nocloud", "src", "nocloudquickshare.livecodescript"):
        "a product with a light and a dark look and a phone's width, all its own (2026-12-24)",
    # audioxt's Sound Stage is a showcase on a dark stage, in OXT-Beyond's
    # look (the Render3D Tour's palette), which the owner asked every new
    # extension's demo to wear (2026-11-21); the kit's look is a light form.
    # Its own drive holds what the kit would: every field and button with
    # its own colours, no system control, no words cut off.
    os.path.join("audioxt", "examples", "audioxt-demo.livecodescript"):
        "a dark showcase stage in OXT-Beyond's look, held by audioxt/tests/demo-drive.livecodescript",
    # curlxt Live wears OXT-Beyond's own look (the Render3D Tour's dark
    # stage and orange section heads), at the owner's request on
    # 2026-11-21: it is one of the showcase demos Beyond's users meet next
    # to the 3D tour, and the kit's light cards would make it the odd one
    # out there. It still carries the boot self-check (held by
    # check-demo-selfcheck-drift.py) and writes the status line through its
    # own uiStatus, in the dark palette.
    os.path.join("curlxt", "examples", "curlxt-live.livecodescript"):
        "OXT-Beyond's dark showcase look at the owner's request (2026-11-21); carries the boot self-check",
    # pdfxt's demo is a showcase in OXT-Beyond's dark look (the Render3D
    # Tour's palette), to the owner's ask of 2026-11-21 that the suite's
    # demos match its polished showcase demos. It left the kit that day: the
    # kit's palette is light and fixed, and under Windows' dark appearance
    # OXT-Beyond gave the kit's fields white text on their white ground
    # (the maintainer's Windows, 2026-11-21). It says every colour of every
    # control itself, and its drive holds that (pdfxt/tests/demo-drive).
    os.path.join("pdfxt", "examples", "pdfxt-demo.livecodescript"):
        "a showcase in OXT-Beyond's dark look, every colour its own (2026-11-21)",
    # gamepadxt's Gamepad Lab is a showcase in the dark look of the 3D demos
    # (Render3D Tour, the physics demo, Box3D Playground), to the bar the
    # owner set on 2026-11-21: a dark stage, the OXT-Beyond header, and every
    # colour set by the stack itself so a dark system theme changes nothing.
    # The kit's light card look is not that language. The colours are held
    # by its drive test instead (gamepadxt/tests/demo-drive.livecodescript:
    # every field, button and slider sets its own, and every word reads at
    # 4.5 to 1 or better against what is behind it).
    os.path.join("gamepadxt", "examples", "gamepad-lab.livecodescript"):
        "a dark showcase in the 3D demos' look (the 2026-11-21 demo bar); its colours held by its drive test",
    # ShowControl's three showcases wear OXT-Beyond's dark stage (the
    # Render3D Tour's palette and flat buttons), not the light card look, at
    # the owner's request of 2026-11-21: the same bar as Beyond's own demos.
    # Each sets every field's and button's own colours, so a dark system
    # theme cannot turn their words white on white (each demo_test pins it).
    os.path.join("oscxt", "examples", "osc-show-surface.livecodescript"):
        "OXT-Beyond's dark showcase look, by the owner's request (2026-11-21)",
    os.path.join("midixt", "examples", "midi-stage.livecodescript"):
        "OXT-Beyond's dark showcase look, by the owner's request (2026-11-21)",
    os.path.join("artnetxt", "examples", "artnet-light-board.livecodescript"):
        "OXT-Beyond's dark showcase look, by the owner's request (2026-11-21)",
    # serialxt's Serial Bench is a showcase to the same bar: OXT-Beyond's
    # dark stage, playing the moment it opens, every colour of every field
    # and button its own. Its drive test holds that (serialxt/tests/
    # demo-drive.livecodescript: a colour set on each, 4.5 to 1 or better
    # against what is behind it, no words cut off, no system-drawn control).
    os.path.join("serialxt", "examples", "serial-bench.livecodescript"):
        "a dark showcase in OXT-Beyond's look (the 2026-11-21 demo bar); its colours held by its drive test",
}

# The three spellings that mean "this file builds a window". Until the
# 2026-08-15 holde-em fold this regex ended in a literal BACKSPACE byte -
# a \b word boundary that was baked in as \x08 somewhere upstream - so the
# width/height spelling never matched and only uiChrome callers were ever
# classified as window-building. The box2dxt EXEMPT entries above were
# written for a pass that could not actually see those stacks; the repaired
# regex confirms they are all correctly exempt. The rect spelling joined at
# the same time (holde-em sizes its stack with `set the rect of this stack
# to kHeStackRect` and would otherwise dodge the gate).
import re
SIZES_RE = re.compile(
    r'(?m)^\s*(?:set\s+the\s+(?:width|height|rect)\s+of\s+this\s+stack\s+to\b'
    r'|uiChrome\s+")')


def extract(path):
    """The kit block of one file, marker lines included, or an error string.
    Inclusive of the markers so a tampered marker line is itself drift."""
    text = open(os.path.join(ROOT, path), encoding="utf-8").read()
    lines = text.split("\n")
    begins = [i for i, l in enumerate(lines) if l.strip() == BEGIN]
    ends = [i for i, l in enumerate(lines) if l.strip() == END]
    if len(begins) != 1 or len(ends) != 1:
        return None, ("%s: expected exactly one BEGIN and one END marker, "
                      "found %d/%d" % (path, len(begins), len(ends)))
    if ends[0] <= begins[0]:
        return None, "%s: END marker precedes BEGIN" % path
    return "\n".join(lines[begins[0]:ends[0] + 1]), None


# THE BUILDERS THAT MUST SAY THEIR TEXT COLOUR. A control that leaves its
# foregroundColor unset draws its words in the system theme's, and a dark
# theme's is white: on Windows, 2026-11-20, the physics demo's log and the
# labels of its two checkboxes were white on the white the kit paints. These
# three paint (or sit on) a light ground of the kit's own, so the words are
# the kit's to colour. uiButton is not here: a plain button is the system's
# whole, ground and words together, and stays readable under any theme.
SAYS_ITS_INK = ("uiInput", "uiArea", "uiCheckbox")
INK_RE = re.compile(r"(?m)^\s*set\s+the\s+foregroundColor\s+of\s+"
                    r"(?:field|button)\s+pName\s+to\s+kUiInk\s*$")


def ink_problems(master_block):
    """One sentence for each builder of SAYS_ITS_INK that sets no text colour
    (or is gone from the master)."""
    found = []
    for name in SAYS_ITS_INK:
        body = re.search(r"(?ms)^command %s\b.*?^end %s\s*$" % (name, name),
                         master_block)
        if not body:
            found.append("the master has no builder %s (SAYS_ITS_INK names "
                         "it)" % name)
        elif not INK_RE.search(body.group(0)):
            found.append("the master's %s sets no foregroundColor: under a "
                         "dark system theme its words are white on the kit's "
                         "white" % name)
    return found


def main():
    problems = []
    master_block, err = extract(MASTER)
    if err:
        print("check-ui-kit-drift: FAILED - %s" % err)
        return 1
    problems.extend(ink_problems(master_block))

    # every stack that CARRIES the marker must be registered - member examples
    # (subdirectories included), app sources, and the suite-level stacks in
    # root tests/ alike. The generated suite paste inherits the core's block and
    # is checked at the SOURCE - the core is a registered adopter (D-23) - so the
    # paste is skipped by exact path through GENERATED_CARRIERS rather than
    # registered; its freshness gate (build-suite-selftest.py --check) pins it to
    # the core. A byte copy of it under any other name is still a carrier.
    # A demo's EMBEDDED region is the same case: sync-demo-embeds.py --check pins
    # it to the provider, and the provider is registered in its own right.
    carriers = []
    for pattern in ("*.livecodescript",
                    "*/examples/*.livecodescript",
                    "*/examples/*/*.livecodescript",
                    "*/src/*.livecodescript",
                    "tests/*.livecodescript"):
        for path in sorted(glob.glob(os.path.join(ROOT, pattern))):
            rel = os.path.relpath(path, ROOT)
            if rel in GENERATED_CARRIERS:
                continue
            text = open(path, encoding="utf-8").read()
            if "GENERATED - do not edit" in text[:4000]:
                continue
            if BEGIN in text:
                carriers.append(rel)
    for rel in carriers:
        if rel not in ADOPTERS:
            problems.append("%s carries the kit but is not in ADOPTERS - "
                            "register it here in the same commit" % rel)

    # every window-building stack in the scanned set must adopt or be excused
    for pattern in ("*.livecodescript",
                    "*/examples/*.livecodescript",
                    "*/examples/*/*.livecodescript",
                    "*/src/*.livecodescript",
                    "*/tests/*.livecodescript",
                    "tests/*.livecodescript"):
        for path in sorted(glob.glob(os.path.join(ROOT, pattern))):
            rel = os.path.relpath(path, ROOT)
            if rel in GENERATED_CARRIERS:
                continue  # generated; its source is checked above
            text = open(path, encoding="utf-8").read()
            if "GENERATED - do not edit" in text[:4000]:
                continue
            if not SIZES_RE.search(text):
                continue  # no window: libraries, helpers, pure harless files
            if rel in ADOPTERS:
                continue
            if rel in EXEMPT:
                continue
            problems.append("%s builds a window but neither adopts the kit "
                            "nor carries an exemption - adopt it, or add it "
                            "to EXEMPT with the reason" % rel)
    for rel in list(EXEMPT):
        if not os.path.exists(os.path.join(ROOT, rel)):
            problems.append("EXEMPT entry %s no longer exists - remove it" % rel)
        elif rel in ADOPTERS:
            problems.append("EXEMPT entry %s is also in ADOPTERS - drop the "
                            "exemption" % rel)

    checked = 0
    for rel in ADOPTERS:
        if not os.path.exists(os.path.join(ROOT, rel)):
            problems.append("%s is registered but does not exist" % rel)
            continue
        block, err = extract(rel)
        if err:
            problems.append(err)
            continue
        if block != master_block:
            mlines = master_block.split("\n")
            blines = block.split("\n")
            where = "line counts differ (%d vs master %d)" % (
                len(blines), len(mlines))
            for i, (a, b) in enumerate(zip(blines, mlines)):
                if a != b:
                    where = "first divergence at block line %d" % (i + 1)
                    break
            problems.append("%s: kit block DIFFERS from the master (%s) - "
                            "edit tools/ui-kit.livecodescript and re-carry"
                            % (rel, where))
            continue
        checked += 1

    if problems:
        print("check-ui-kit-drift: FAILED")
        for p in problems:
            print("  - %s" % p)
        return 1
    print("check-ui-kit-drift: OK (%d adopter(s) byte-identical to the "
          "master kit)" % checked)
    return 0


if __name__ == "__main__":
    sys.exit(main())
