#!/usr/bin/env python3
"""check-timer-stack-pin.py - a delayed message must know which stack it is on.

WHY THIS EXISTS
    An unqualified control reference - `field "uiStatus"`, `button pBtn` -
    resolves against **the defaultStack**, not against the stack whose script
    is running. Inside `openStack` those are the same thing, which is why every
    demo's startup status line has always worked. A handler that arrives from
    `send ... in` has no such guarantee: with another stack in front, the write
    lands on the wrong stack or resolves to nothing.

    On 2026-08-18 enet-lan-chat's once-a-second dashboard threw
    "Chunk: error in object expression" REPEATEDLY, from `uiStatus`. The same
    fault was present in datachannel-dht-chat and did NOT throw, because that
    demo guards with `if there is a field` - so its status line just stopped
    updating. Silently. That is the worse of the two outcomes and it is the one
    a human is least likely to report, which is the argument for a gate rather
    than a fix.

WHAT IT CHECKS
    A handler the ENGINE (or a library) calls LATER must pin the defaultStack
    if anything REACHABLE from it touches an unqualified control. The pin is
    `set the defaultStack to the short name of this stack` - holde-em's idiom,
    engine-proven there, whose own comment names this hazard.

    THREE ENTRY CLASSES, and the second and third were added 2026-09-09
    because the scan had only ever known the first:
      1. `send ... to me in ...`.
      2. Engine socket / URL callbacks - the name in `with message "X"` on a
         read/write/open socket or load URL, plus socketError / socketClosed /
         socketTimeout where the file defines one.
      3. Library-dispatched callbacks - the names handed to oxSetStreamCallback
         / oxSetStatusCallback / oxSetPeerCallback / nxrSetCallback / oxhRoute,
         which onionxt's oxDispatch, nostr-relay's nxrDispatch and onion-httpd's
         oxhHandle deliver with `dispatch <variable>` from inside a socket
         callback - so the name appears at NO call site the closure can follow.
         mqttxt's (2026-12-26) are of this class twice over: the handler
         named in mqttSubscribe, and the seven messages the library delivers
         BY NAME from its own timer (mqttConnected, mqttMessage, ...), which
         an app registers nowhere at all, it only defines them. A file whose
         one delayed handler is such a message is scanned too.

    The rule was always about DELIVERY, not about `send`: a handler called back
    later has no defaultStack guarantee whatever put it in the queue. Knowing
    only class 1 left 24 chains across 9 files invisible, in exactly the code
    most likely to hit the hazard - inbound socket handlers in apps that also
    open other stacks. The gate reported OK over all 24 for as long as it had
    existed. Every finding now names WHICH class delivered the handler, so the
    message cannot claim a `send` that is not there.

    "Reachable" is a closure over the handlers defined in the SAME FILE, plus
    the ui* kit master. The first version knew about ONE carried block - the ui
    kit - so it asked "does this armed handler call an unpinned ui* handler?"
    and never asked the same question about anything else, including the OTHER
    carried block. The suite core's pump (then `stPump`, `suPump` since
    2026-09-25) is armed by `send ... to me in 33 milliseconds` and calls
    `stShow`, which writes `field "stResults"` unqualified; the gate read the
    pump's own body, found no
    control reference, checked the kit list, and passed. A one-callee-list
    check is a check for the bug you already found - the ONE hop the ui-kit
    fix had already closed.

    Widening it to a real closure on 2026-08-20 found 40 unpinned timer chains
    across 15 files: every demo's own xxLog / xxRefresh / xxSetStatus helper,
    reached from its poll or dashboard tick. None of those 40 is a diagnosed
    engine failure. What IS diagnosed is the class: enet-lan-chat's ecDashOnce
    threw "Chunk: error in object expression" REPEATEDLY on 2026-08-18 through
    the kit's uiStatus, and these are the same shape one call deeper. They were
    pinned at the timer entry point, which is where the ambiguity starts and
    the only place one line covers everything downstream.

    A HANDLER THAT PINS IS A WALL. The walk stops there rather than reporting
    what it calls, because everything below a pin already runs with the
    defaultStack set - following through would name hazards that cannot happen.

TWO PARSING TRAPS, BOTH PAID FOR BY THIS FILE'S DRAFTS
    - THE ARMED NAME MUST COME FROM RAW TEXT. Noise-stripping blanks string
      literals, so `send "ecDashOnce" to me in` becomes `send "" to me in` and
      the probe found ZERO armed handlers across the whole tree while printing
      nothing at all. It is the third time in one session that literal-blanking
      made a scanner silently blind; a scanner that needs the CONTENT of a
      literal must read the raw line.
    - A SEND CAN BE COMPUTED. The kit arms its own callback as
      `send ("uiCopyFlashReset" && quote & pBtn & quote) to me in 1200`, which
      a `send "(\\w+)"` pattern does not match - so the one kit handler that
      genuinely needed the pin was invisible to the first draft.

USAGE
    python3 tools/check-timer-stack-pin.py
    Exit 0 when clean, 1 on any finding.
"""
import glob
import importlib.util
import os
import re
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
_spec = importlib.util.spec_from_file_location(
    "chc", os.path.join(ROOT, "tools", "check-handler-calls.py"))
_chc = importlib.util.module_from_spec(_spec)
_spec.loader.exec_module(_chc)
strip_noise = _chc.strip_noise

HSTART = re.compile(r'^(?:private\s+)?(?:command|function|on|getprop|setprop)\s+(\w+)')
BLOCK_END = re.compile(r'^end\s+(if|repeat|switch|try)\b', re.I)
END_ANY = re.compile(r'^end\s+(\w+)')
# both spellings: send "name" to me in ... / send ("name" && ...) to me in ...
ARMED = re.compile(r'send\s+\(?\s*"(\w+)"[^\n]*?\bto\s+me\s+in\b')

# THE OTHER TWO WAYS A HANDLER ARRIVES DELAYED (added 2026-09-09).
#
# The rule this gate holds is about DELIVERY, not about `send`: a handler the
# ENGINE calls later has no guarantee about the defaultStack, so an unqualified
# control reference in it resolves against whatever stack happens to be in
# front. `send ... to me in` was the only entry class the scan knew, so two
# equally-delayed classes were invisible to it and the gate reported OK over
# them for as long as it has existed.
#
# 1. ENGINE SOCKET / URL CALLBACKS. `read from socket ... with message "X"`,
#    `write ... with message "X"`, `open socket ... with message "X"`,
#    `load URL ... with message "X"` - the engine calls X later, from its own
#    loop. Plus the three socket messages the engine delivers by name.
WITHMSG = re.compile(r'with\s+message\s+\(?\s*"(\w+)"')
SOCKET_MSGS = {"socketError", "socketClosed", "socketTimeout"}

# 2. LIBRARY-DISPATCHED CALLBACKS. An app hands a handler NAME to one of these
#    registrars, and the library delivers it with `dispatch <variable>` from
#    inside a socket callback - so the closure cannot follow it and the name
#    never appears at a call site at all. Take every quoted word on a
#    registration line and keep the ones that name a handler in THIS file;
#    "GET" and "/" filter themselves out by not being handler names.
#    libURLSetStatusCallback and libURLDownloadToFile (added 2026-09-16 with
#    archivext's download path) are the Internet library's own registrars:
#    the quoted handler name is delivered later from libURL's socket
#    callbacks, the same delivery class as `load URL ... with message`.
#    curlxt's (added 2026-11-21 with its first demo, curlxt Live): the
#    helpers' cuRequestAsync, cuWatch, cuWsOpen and cuWsWatch, and the tsNet
#    layer's calls that take a callback, all deliver the name later from the
#    helpers' poll timer (`dispatch ... to <target>`), so the handler meets
#    whatever stack is in front then.
REGISTRAR = re.compile(r'\b(?:oxSetStreamCallback|oxSetStatusCallback'
                       r'|oxSetPeerCallback|nxrSetCallback|oxhRoute'
                       r'|axSetCallback|libURLSetStatusCallback'
                       r'|libURLDownloadToFile'
                       r'|cuRequestAsync|cuWatch|cuWsOpen|cuWsWatch'
                       r'|tsNetGet|tsNetPost|tsNetHead|tsNetCustom'
                       r'|tsNetGetFile|tsNetUpload|tsNetUploadFile|tsNetSmtp'
                       r'|tsNetSetStatusCallback|mqttSubscribe)\b[^\n]*')
# 3. A LIBRARY'S OWN MESSAGES, DELIVERED BY NAME (added 2026-12-26 with
#    mqttxt). mqttxt tells an app what happened with messages it names
#    itself, queued when a socket message arrives and delivered later from
#    its timer (mqttOnDeliver), so the app's handler meets whatever stack is
#    in front then. The app registers nothing: defining `on mqttMessage` is
#    the whole of it, so these are entries wherever a file defines one, as
#    the engine's socket messages are - and, unlike those, a file may hold
#    no other delayed handler at all (an app that only connects and
#    listens), so such a file must not be skipped as having none.
#    mqttSubscribe's fourth parameter, a handler of the app's for one
#    subscription, is a registrar's name like any other, above.
LIBRARY_MSGS = {"mqttConnected", "mqttDisconnected", "mqttError", "mqttMessage",
                "mqttSubscribed", "mqttUnsubscribed", "mqttPublished"}
LIBRARY_MSG_DEF = re.compile(r'^[ \t]*on[ \t]+(?:' + "|".join(sorted(LIBRARY_MSGS)) + r')\b', re.M)
QUOTED = re.compile(r'"(\w+)"')
CTRL = re.compile(r'\b(field|button|graphic|image|scrollbar|player)\s+'
                  r'("[^"]*"|\w+)(?!\s+of\b)')
PIN = "defaultStack"
KIT = os.path.join(ROOT, "tools", "ui-kit.livecodescript")


def handler_bodies(text):
    bodies, name, acc = {}, None, []
    for line in text.splitlines():
        s = line.strip()
        m = HSTART.match(s)
        if m:
            name, acc = m.group(1), []
            continue
        if name and not BLOCK_END.match(s) and END_ANY.match(s):
            bodies[name] = "\n".join(acc)
            name = None
            continue
        if name is not None:
            acc.append(s)
    return bodies


WORD = re.compile(r"[A-Za-z_]\w*")


def reaches_unpinned(start, bodies, mentions, unpinned):
    """Walk the same-file call graph from `start`, stopping at any handler
    that pins. Returns the path to the first unpinned control-toucher, or None.

    A handler that pins is a WALL, not just a clean node: everything it calls
    runs with the defaultStack already set, so following through it would
    report a hazard that cannot happen."""
    seen, queue = {start}, [(start, [start])]
    while queue:
        name, path = queue.pop(0)
        if name in unpinned:
            return path
        for nxt in sorted(mentions.get(name, ())):
            if nxt in seen or nxt not in bodies:
                continue
            if PIN in bodies[nxt]:
                continue
            seen.add(nxt)
            queue.append((nxt, path + [nxt]))
    return None


def main(argv):
    kit_bodies = handler_bodies(strip_noise(open(KIT, encoding="utf-8").read()))
    kit_unpinned = {n for n, b in kit_bodies.items()
                    if n.startswith("ui") and CTRL.search(b) and PIN not in b}

    findings, nfiles, narmed = [], 0, 0
    for path in sorted(glob.glob(os.path.join(ROOT, "**", "*.livecodescript"),
                                 recursive=True)):
        rel = os.path.relpath(path, ROOT)
        if rel.startswith(".git"):
            continue
        raw = open(path, encoding="utf-8", errors="replace").read()
        # RAW (not noise-stripped): see the header. Each entry carries WHY it
        # is delayed, so the finding can name the real delivery path instead of
        # claiming everything arrives from `send ... in`.
        entries = {}
        for n in ARMED.findall(raw):
            entries.setdefault(n, "is armed by `send ... to me in`")
        for n in WITHMSG.findall(raw):
            entries.setdefault(n, "is named by `with message` and is called "
                                  "later by the ENGINE")
        for line in REGISTRAR.findall(raw):
            for n in QUOTED.findall(line):
                entries.setdefault(n, "is registered as a library callback and "
                                      "is delivered by `dispatch`")
        if not entries and not LIBRARY_MSG_DEF.search(raw):
            continue
        bodies = handler_bodies(strip_noise(raw))
        # The engine's own socket messages, only where this file defines one.
        for n in SOCKET_MSGS:
            if n in bodies:
                entries.setdefault(n, "is an engine socket message delivered "
                                      "by the ENGINE")
        # A library's own messages, the same way.
        for n in LIBRARY_MSGS:
            if n in bodies:
                entries.setdefault(n, "is an mqttxt message delivered later "
                                      "by the LIBRARY")
        if not entries:
            continue    # the word stood in a comment or a string
        nfiles += 1
        # one tokenise per body, intersected with the file's own handler names:
        # a name-by-name regex sweep is quadratic and this file walks a 36k-line
        # generated harness.
        known = set(bodies)
        mentions = {n: (set(WORD.findall(b)) & known) - {n}
                    for n, b in bodies.items()}
        unpinned = {n for n, b in bodies.items()
                    if CTRL.search(b) and PIN not in b}
        for h in sorted(entries):
            body = bodies.get(h)
            if body is None:
                continue
            narmed += 1
            if PIN in body:
                continue
            how = entries[h]
            own = CTRL.search(body)
            if own:
                findings.append((rel, h, how, f"touches {own.group(0).strip()!r} "
                                 "unqualified"))
                continue
            hit = reaches_unpinned(h, bodies, mentions, unpinned)
            if hit and len(hit) > 1:
                findings.append((rel, h, how, "reaches " + " -> ".join(hit[1:])
                                 + ", which touches a control unqualified "
                                 "and does not pin"))
                continue
            for k in sorted(kit_unpinned):
                if re.search(r'\b' + k + r'\b', body):
                    findings.append((rel, h, how,
                                     f"calls {k}, which touches a control "
                                     "unqualified and does not pin"))
                    break

    for rel, h, how, why in findings:
        print(f"{rel}: {h}() {how} and {why}.\n"
              "    Add: set the defaultStack to the short name of this stack")
    if findings:
        print(f"check-timer-stack-pin: {len(findings)} finding(s)")
        return 1
    if narmed == 0:
        print("check-timer-stack-pin: found NO armed handlers - the scan is "
              "broken, and a clean report would be a lie")
        return 1
    print(f"check-timer-stack-pin: OK ({narmed} delayed handler(s) across "
          f"{nfiles} file(s); {len(kit_unpinned)} kit handler(s) touch controls "
          "unqualified and none is reachable from one)")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
