#!/usr/bin/env python3
"""check-demo-selfcheck-drift.py - the demo boot self-check is ONE block,
byte-identical everywhere it is carried.

tools/demo-selfcheck.livecodescript is the master; each adopting demo embeds
the block between its BEGIN/END marker lines verbatim. This is the
checker-drift / ui-kit-drift / harness-scaffold-drift model applied a fourth
time, and it exists BEFORE the drift rather than after it: the first version
of this block was written inline in one demo, and inlining it seventeen times
is precisely how the checker copies, the five harness scaffoldings and the
demo UI each drifted before each got a master and a gate.

Four failure modes, all fatal:
  - a registered adopter whose block differs from the master;
  - a file carrying the BEGIN marker that is not registered (adoption must be
    deliberate);
  - a registered adopter with no marker;
  - a registered adopter whose <pfx>ScRun body does not actually drive the
    block: no scBegin, no assertion, or no scArmProbe. That last one is the
    failure a copy-paste rollout produces - a demo that ships the plumbing and
    reports nothing.

    THAT CHECK WAS DEAD CODE UNTIL 2026-08-20 and this is the lesson worth
    keeping. It was written as `"scBegin" not in text`, tested against the
    WHOLE FILE - and every adopter carries the master block, which DEFINES
    `command scBegin`. The substring is present in every carrier by
    construction, so the branch was unreachable. Proven by mutation: deleting
    the only real call, `scBegin "ecLog"` in enet-lan-chat, left the gate
    printing OK with exit 0. A check must look where the thing it forbids would
    actually be, and "is this string in the file" is almost never that place.

Generated files are skipped: they are pinned to their sources by their own
--check. The suite paste's hand-written core is an adopter since D-23
(2026-09-24, prefix "su"); the GENERATED paste built from it is skipped by
exact path through GENERATED_CARRIERS, never by content.
tools/test-demo-selfcheck-drift.py proves both halves fire.
"""

import glob
import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)

MASTER = os.path.join("tools", "demo-selfcheck.livecodescript")

# Every adopter, with the prefix of the handler that drives it. A demo is added
# here in the same change that carries the block into it - never separately.
ADOPTERS = {
    # the launcher itself, the fourteenth adopter (2026-08-27): the front
    # door now prints its own boot record like everything it launches
    "start-here.livecodescript": "sl",
    os.path.join("enetxt", "examples", "enet-internet-chat.livecodescript"): "ei",
    os.path.join("enetxt", "examples", "enet-lan-chat.livecodescript"): "ec",
    os.path.join("datachannelxt", "examples",
                 "datachannel-dht-chat.livecodescript"): "wx",
    os.path.join("torrentxt", "examples",
                 "torrent-rp1-chat.livecodescript"): "rc",
    os.path.join("torrentxt", "examples",
                 "torrent-dht-channels.livecodescript"): "ch",
    os.path.join("torrentxt", "examples",
                 "torrent-client.livecodescript"): "tc",
    os.path.join("torrentxt", "examples",
                 "torrent-quickshare.livecodescript"): "qs",
    os.path.join("nocloud", "src", "nocloudquickshare.livecodescript"): "qs",
    os.path.join("datachannelxt", "examples",
                 "datachannel-loopback.livecodescript"): "lb",
    os.path.join("onionxt", "examples",
                 "onionxt-demo.livecodescript"): "demo",
    os.path.join("onionxt", "examples", "onion-httpd",
                 "spike.livecodescript"): "demo",
    os.path.join("riptide", "examples",
                 "riptide-social.livecodescript"): "ra",
    os.path.join("nostrxt", "examples",
                 "nostrxt-demo.livecodescript"): "nd",
    os.path.join("coinxt", "examples",
                 "coin-wallet.livecodescript"): "wa",
    # curlxt Live (2026-11-21), which wears OXT-Beyond's look instead of
    # the kit's but carries this block like every other demo
    os.path.join("curlxt", "examples",
                 "curlxt-live.livecodescript"): "cd",
    os.path.join("render3dxt", "examples",
                 "render3d-physics-demo.livecodescript"): "rd",
    # mqttxt's desk (2026-12-26)
    os.path.join("mqttxt", "examples", "mqtt-desk.livecodescript"): "md",
    # the suite paste's hand-written half, since D-23 (2026-09-24)
    os.path.join("tests", "suite-selftest.core.livecodescript"): "su",
    # spellxt's demo (2026-12-26)
    os.path.join("spellxt", "examples", "spellxt-demo.livecodescript"): "sp",
}

# GENERATED CARRIERS, skipped BY EXACT PATH and never by content. The suite
# paste carries the core's copy of this block, but tools/build-suite-selftest.py
# writes it and hoists the block's declarations above the paste's first
# handler, so it is deliberately NOT byte-identical to the master; its --check
# pins it to the core, whose copy this gate checks. The same table is in all
# three carried-block drift gates, at module level so each fixture can prove
# the skip is load-bearing and path-exact.
GENERATED_CARRIERS = {
    os.path.join("tests", "suite-selftest.livecodescript"):
        "generated from the core by tools/build-suite-selftest.py, which hoists "
        "its carried blocks' declarations; --check pins it to the core",
}

BEGIN = ("-- ==== DEMO SELF-CHECK v1 BEGIN (verbatim copy; master: "
         "tools/demo-selfcheck.livecodescript; gate: "
         "tools/check-demo-selfcheck-drift.py) ====")
END = "-- ==== DEMO SELF-CHECK v1 END ===="

GENERATED = "GENERATED - do not edit"


def handler_body(text, name):
    """The body of `command <name>` / `on <name>`, or None."""
    m = re.search(r"^(?:command|on)\s+%s\b" % re.escape(name), text, re.M)
    if not m:
        return None
    rest = text[m.end():]
    end = re.search(r"^end\s+%s\b" % re.escape(name), rest, re.M)
    return rest[:end.start()] if end else None


def lifecycle_bodies(text):
    """The bodies of `on openStack` / `on preOpenStack`, whole."""
    bodies = []
    for m in re.finditer(r"^on (pre)?[oO]pen[sS]tack\b", text, re.M):
        rest = text[m.end():]
        end = re.search(r"^end (pre)?[oO]pen[sS]tack\b", rest, re.M)
        bodies.append(rest[:end.start()] if end else rest)
    return bodies


def extract(path):
    text = open(os.path.join(ROOT, path), encoding="utf-8").read()
    lines = text.split("\n")
    begins = [i for i, l in enumerate(lines) if l.strip() == BEGIN]
    ends = [i for i, l in enumerate(lines) if l.strip() == END]
    if len(begins) != 1 or len(ends) != 1:
        return None, text, ("%s: expected exactly one BEGIN and one END marker, "
                            "found %d/%d" % (path, len(begins), len(ends)))
    if ends[0] <= begins[0]:
        return None, text, "%s: END marker precedes BEGIN" % path
    return "\n".join(lines[begins[0]:ends[0] + 1]), text, None


def main():
    problems = []
    master_block, _, err = extract(MASTER)
    if err:
        print(err)
        return 1

    for rel, prefix in sorted(ADOPTERS.items()):
        full = os.path.join(ROOT, rel)
        if not os.path.exists(full):
            problems.append("%s: registered adopter does not exist" % rel)
            continue
        block, text, err = extract(rel)
        if err:
            problems.append(err)
            continue
        if block != master_block:
            problems.append("%s: self-check block DIFFERS from the master. "
                            "Edit %s and re-carry; never patch an adopter."
                            % (rel, MASTER))
        # The block is inert unless the demo drives it. Both halves are
        # required: a run handler that calls scBegin, and openStack calling it.
        run = "%sScRun" % prefix
        if ("command %s" % run) not in text:
            problems.append("%s: carries the block but defines no %s"
                            % (rel, run))
        else:
            body = handler_body(text, run)
            if body is None:
                problems.append("%s: %s has no `end %s`" % (rel, run, run))
            else:
                nbegin = len(re.findall(r"\bscBegin\b", body))
                narm = len(re.findall(r"\bscArmProbe\b", body))
                nsay = len(re.findall(r"\bsc(?:Assert|Skip)\b", body))
                if nbegin != 1:
                    problems.append("%s: %s calls scBegin %d times (want 1) - "
                                    "without it the block reports nothing"
                                    % (rel, run, nbegin))
                if nsay == 0:
                    problems.append("%s: %s makes no assertion - it would print "
                                    "a header and a count of zero" % (rel, run))
                if narm != 1:
                    problems.append(
                        "%s: %s calls scArmProbe %d times (want 1) - without it "
                        "scTickProbe never fires, so scFinish never runs and the "
                        "report ends on its own \"still to come\" line, which is "
                        "indistinguishable from a hang" % (rel, run, narm))
        # EITHER lifecycle hook, and the WHOLE handler body. Three demos build
        # their window in preOpenStack and never define openStack at all, so
        # requiring the one spelling would have kept the block out of them; and
        # a fixed character window is not a substitute for reading the handler -
        # the first version allowed 600 characters after the `on` line and
        # reported both onionxt demos as never calling their run handler when
        # each calls it perfectly well, six builder calls and a comment block
        # further down. Extract the body, then look inside it.
        if not any(re.search(r"\b%s\b" % run, b) for b in lifecycle_bodies(text)):
            problems.append("%s: %s is never reached from openStack or "
                            "preOpenStack" % (rel, run))

    for path in sorted(glob.glob(os.path.join(ROOT, "**", "*.livecodescript"),
                                 recursive=True)):
        rel = os.path.relpath(path, ROOT)
        if rel == MASTER or rel in ADOPTERS or rel.startswith(".git"):
            continue
        if rel in GENERATED_CARRIERS:
            continue
        head = open(path, encoding="utf-8", errors="replace").read(4000)
        if GENERATED in head:
            continue
        body = open(path, encoding="utf-8", errors="replace").read()
        if BEGIN in body:
            problems.append("%s: carries the self-check block but is not "
                            "registered in ADOPTERS" % rel)

    for p in problems:
        print(p)
    if problems:
        print("check-demo-selfcheck-drift: %d problem(s)" % len(problems))
        return 1
    print("check-demo-selfcheck-drift: OK (%d adopter(s) byte-identical to the "
          "master, each driven from openStack)" % len(ADOPTERS))
    return 0


if __name__ == "__main__":
    sys.exit(main())
