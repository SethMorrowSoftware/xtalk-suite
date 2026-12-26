#!/usr/bin/env python3
"""check-timer-stack-pin.py - a script must know which stack it is on: in a
delayed message, and after it went to another one.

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

AND AFTER A `go` (added 2026-12-26)
    The rule above was filed from the documentation. The run it asked for was
    made on 2026-12-26, and the engine does more than the documentation says:
    it makes the target's own stack the defaultStack for every message it
    delivers, late or not, whichever stack is in front. So a delayed handler
    starts on its own stack and its pin changes nothing (engine note 5.3).

    What does move the defaultStack is a `go stack X` or `open stack X`, in
    the handler itself or in one it calls, and it stays moved until the
    handler that the engine called has ended. There the pin above is worth
    nothing: `this stack` IS the defaultStack, so it sets X to X. The
    launcher, start-here, met it: it opened a demo and then wrote "Opened
    MQTT Desk from ..." into the demo's status line, through a uiStatus that
    pins in just that way, and lost its own log's line, because `the filename
    of this stack` was the demo's.

    So: after a go, nothing may take a control, or `this stack` or `this
    card`, without saying whose, before the script is back on its own stack.
    The pin that brings it back names it:

        set the defaultStack to the short name of me

    (in a stack's script `me` is the stack), or names a stack in any other
    way than `this stack`. The walk follows the calls, through the handlers of
    the same file (a carried kit is among them), and knows both arms of an
    if, a loop that comes round again, and a catch. It does not know that a
    `wait ... with messages` can move the defaultStack too, when a message
    that came in between went to another stack.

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
# (The \\b after the name keeps `field pName of stack X` from matching as
# `field pNam`, which is not followed by `of`.)
CTRL = re.compile(r'\b(field|button|graphic|image|scrollbar|player)\s+'
                  r'("[^"]*"|\w+\b)(?!\s+of\b)')
PIN = "defaultStack"

# AFTER A GO. What moves the defaultStack, what brings it back, and what is
# then somebody else's. (`topLevel`, `palette`, `modeless`, `create stack` and
# `show stack` do not move it; engine note 5.3.)
GO_STACK = re.compile(r'^(?:(?:if\b.*\bthen|else)\s+)?(?:go|open)\s+(?:(?:to|invisible)\s+)*'
                      r'(?:(?:card|cd|first|last|any)\b.*\bof\s+)?stack\b', re.I)
NAMES_ITS_STACK = re.compile(r'^set\s+the\s+defaultStack\s+to\s+(?!.*\bthis\s+stack\b)', re.I)
SETS_DEFAULT = re.compile(r'^set\s+the\s+defaultStack\b', re.I)
THIS_ONE = re.compile(r'\bthis\s+(?:stack|card)\b(?!\s+of\b)', re.I)
OPENS = re.compile(r'^(?:(if)\b.*\bthen|(repeat)\b.*|(switch)\b.*|(try))$', re.I)
OTHER_ARM = re.compile(r'^(else|case|default|catch|finally)\b', re.I)
ANY_GO = re.compile(r'^[ \t]*(?:(?:if\b.*\bthen|else)[ \t]+)?(?:go|open)[ \t].*\bstack\b', re.I | re.M)
LEAVES = re.compile(r'^(?:(?:if\b.*\bthen|else)\s+)?'
                    r'(?:exit\s+(?!repeat\b|switch\b)\w+|return|pass|throw)\b', re.I)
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


def whole_lines(body):
    """The handler's lines, each continued one (`\\` at its end) joined."""
    lines = []
    for line in body.splitlines():
        if lines and lines[-1].endswith("\\"):
            lines[-1] = lines[-1][:-1] + " " + line
        else:
            lines.append(line)
    return lines


def on_another_stack(name, lines, moved, stray, moves):
    """Reads one handler. `moved` says whether the defaultStack is another
    stack's when it starts; `stray` and `moves` are what is known of the
    others. Returns the path to the first thing it would take of the wrong
    stack (or None), and whether it leaves the defaultStack moved."""
    found, left, i = None, False, 0
    blocks = []         # [first line, moved before it, moved after an arm, a go in it, second round]
    while i < len(lines):
        line = lines[i]
        i += 1
        if BLOCK_END.match(line) and blocks:
            first, before, arms, gone, again = blocks.pop()
            if moved and not before and not again and lines[first - 1].lower().startswith("repeat"):
                # the loop comes round, and starts where it ended
                blocks.append([first, before, arms, gone, True])
                i = first
                continue
            moved = moved or before or arms
            continue
        arm = OTHER_ARM.match(line)
        if arm and blocks:
            block = blocks[-1]
            block[2] = block[2] or moved
            moved = block[1] or (block[3] and arm.group(1).lower() in ("catch", "finally"))
        calls = [w for w in WORD.findall(line) if w in stray and w != name]
        if moved and found is None and not SETS_DEFAULT.match(line):
            own = CTRL.search(line) or THIS_ONE.search(line)
            if own:
                found = [f"touches {own.group(0).strip()!r}"]
            else:
                for callee in calls:
                    if stray[callee]:
                        found = [callee] + stray[callee]
                        break
        if GO_STACK.match(line) or any(moves[w] for w in calls):
            moved = True
            for block in blocks:
                block[3] = True
        elif NAMES_ITS_STACK.match(line):
            moved = False
        if LEAVES.match(line):
            left = left or moved
        if OPENS.match(line):
            blocks.append([i, moved, False, False, False])
    return found, left or moved


def after_a_go(bodies):
    """Every handler of one file that goes to another stack and then takes
    something of its own window's without saying so: (handler, path), and the
    names of the handlers that go to one at all."""
    lines = {n: whole_lines(b) for n, b in bodies.items()}
    goers = sorted(n for n, ls in lines.items() if any(GO_STACK.match(l) for l in ls))
    if not goers:
        return [], []
    # what each handler does depends on what those it calls do: go round
    # until nothing changes any more
    stray, moves = dict.fromkeys(lines), dict.fromkeys(lines, False)
    while True:
        now = {n: on_another_stack(n, ls, True, stray, moves)[0] for n, ls in lines.items()}
        then = {n: on_another_stack(n, ls, False, stray, moves)[1] for n, ls in lines.items()}
        if (now, then) == (stray, moves):
            break
        stray, moves = now, then
    found = []
    for n, ls in sorted(lines.items()):
        path = on_another_stack(n, ls, False, stray, moves)[0]
        if path:
            found.append((n, path))
    return found, goers


def main(argv):
    kit_bodies = handler_bodies(strip_noise(open(KIT, encoding="utf-8").read()))
    kit_unpinned = {n for n, b in kit_bodies.items()
                    if n.startswith("ui") and CTRL.search(b) and PIN not in b}

    findings, nfiles, narmed, strays, ngoers = [], 0, 0, [], 0
    for path in sorted(glob.glob(os.path.join(ROOT, "**", "*.livecodescript"),
                                 recursive=True)):
        rel = os.path.relpath(path, ROOT)
        if rel.startswith(".git"):
            continue
        raw = open(path, encoding="utf-8", errors="replace").read()
        if ANY_GO.search(raw):
            found, goers = after_a_go(handler_bodies(strip_noise(raw)))
            strays += [(rel, h, p) for h, p in found]
            ngoers += len(goers)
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
    for rel, h, path in strays:
        print(f"{rel}: {h}() goes to another stack and then "
              + (f"{path[0]}" if len(path) == 1 else
                 f"calls {' -> '.join(path[:-1])}, which {path[-1]}")
              + ", which is then that stack's.\n"
              "    Add, after the go: set the defaultStack to the short name of me")
    if findings or strays:
        print(f"check-timer-stack-pin: {len(findings) + len(strays)} finding(s)")
        return 1
    if narmed == 0:
        print("check-timer-stack-pin: found NO armed handlers - the scan is "
              "broken, and a clean report would be a lie")
        return 1
    print(f"check-timer-stack-pin: OK ({narmed} delayed handler(s) across "
          f"{nfiles} file(s); {len(kit_unpinned)} kit handler(s) touch controls "
          "unqualified and none is reachable from one; "
          f"{ngoers} handler(s) go to another stack, and none then takes a "
          "control without saying whose)")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
