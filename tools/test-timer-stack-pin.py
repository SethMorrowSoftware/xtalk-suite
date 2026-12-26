#!/usr/bin/env python3
"""test-timer-stack-pin.py - fixture tests for tools/check-timer-stack-pin.py.

WHY THIS FILE EXISTS
    check-timer-stack-pin.py has been widened twice, and both widenings were
    the same mistake found late: the gate asked the question that described
    the bug already found (one callee list on 2026-08-17; one entry class,
    `send ... to me in`, until 2026-09-09) and reported OK over everything the
    question could not see - 40 chains the first time, 24 the second. Neither
    widening was pinned by a fixture, so a third narrowing could land the same
    way: quietly, as a gate that still prints OK.

    This file drives the REAL gate (its main(), the way build-all.sh runs it)
    over a temporary tree shaped like the traps, with a minimal ui-kit master
    beside it, and asserts what it must conclude:

      - all THREE delivery classes are entries: `send ... to me in` (the plain
        and the computed spelling), `with message "X"`, the engine's own socket
        messages, and a name handed to a library registrar (oxSetStreamCallback
        / oxhRoute, curlxt's cuRequestAsync / tsNetGet since 2026-11-21, and
        mqttxt's mqttSubscribe since 2026-12-26) - the last of which appears
        at NO call site;
      - a library's own messages are entries where a file defines one
        (mqttxt's mqttMessage and the rest), and a file with no other delayed
        handler is still scanned for them;
      - each finding names the class that delivered the handler, and never
        claims a `send` for a handler the engine or a library delivers;
      - the closure is real (a hazard two calls deep is found) and a pinned
        handler is a WALL (a hazard below a pin is NOT reported);
      - the carried kit is consulted (an armed handler calling an unpinned ui*
        helper is found);
      - a clean tree passes and says how many handlers it looked at;
      - a tree with no delayed handler at all is refused as a broken scan;
      - after a `go` to another stack (2026-12-26) nothing takes a control, or
        `this stack`, without saying whose: not in the handler, not in one it
        calls, not when a handler it calls did the going, not in the next
        round of a loop, and a pin that says `this stack` is no way back;
      - what says whose, or comes back by name, is left alone, and so is the
        other arm of an if;
      - start-here.livecodescript passes, and does not with the line taken out
        that brings the launcher back after it opened a demo.

    python3 tools/test-timer-stack-pin.py

Exit code 0 = every fixture behaved, 1 = a rule regressed.
"""
import contextlib
import importlib.util
import io
import os
import shutil
import sys
import tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))


def load_gate():
    path = os.path.join(ROOT, "tools", "check-timer-stack-pin.py")
    spec = importlib.util.spec_from_file_location("check_timer_stack_pin", path)
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    return mod


# A minimal kit master: one ui* helper that touches a control unqualified and
# does not pin (the hazard the real uiStatus had until 2026-08-18), and one
# that pins (must NOT be counted as unpinned).
KIT = '''script "kit-fixture"
on uiStatus pText, pKind
   put pText into field "uiStatus"
end uiStatus

on uiPinned pText
   set the defaultStack to the short name of this stack
   put pText into field "uiStatus"
end uiPinned
'''

# Every trap in one stack, so one run of the gate must find exactly these.
TRAPS = '''script "fixture-traps"
on openStack
   send "faTick" to me in 100 milliseconds
   send ("faFlash" && quote & "x" & quote) to me in 1200 milliseconds
   send "faWallTick" to me in 1 millisecond
   send "faViaWall" to me in 1 millisecond
   send "faKitTick" to me in 1 millisecond
   read from socket "127.0.0.1:1" with message "faData"
   oxSetStreamCallback "faStream"
   oxhRoute "GET", "/", "faServe"
   get cuRequestAsync("GET", "http://127.0.0.1:1/", empty, empty, empty, the long id of me, "faFetched")
   get tsNetGet("fa1", "http://127.0.0.1:1/", empty, "faTsDone")
   mqttSubscribe 1, "attic/+/temperature", 1, "faTemp"
end openStack

on faTemp pClient, pTopic, pMessage
   put pMessage into field "faLog"
end faTemp

on mqttMessage pClient, pTopic, pMessage
   faLog pMessage
end mqttMessage

on mqttConnected pClient
   set the defaultStack to the short name of this stack
   faLog "safe: pinned at the entry point"
end mqttConnected

on faTick
   faLog "tick"
end faTick

on faLog pText
   put pText & return after field "faLog"
end faLog

on faFlash pBtn
   set the label of button pBtn to "Copied"
end faFlash

on faData pSock, pData
   put pData into field "faLog"
end faData

on faStream pStream, pEvent, pData
   faServe pStream
end faStream

on faServe pStream
   faLog "serve"
end faServe

on socketError pSock, pErr
   faLog pErr
end socketError

on faFetched pReq
   put pReq into field "faLog"
end faFetched

on faTsDone pID, pResult, pBytes, pCurlCode
   faLog pResult
end faTsDone

on faWallTick
   set the defaultStack to the short name of this stack
   faLog "safe: pinned at the entry point"
end faWallTick

on faViaWall
   faWall
end faViaWall

on faWall
   set the defaultStack to the short name of this stack
   faLog "safe: below a wall"
end faWall

on faKitTick
   uiStatus "hello", "ok"
end faKitTick
'''

# The same shapes, every one pinned at its entry: the gate must pass.
CLEAN = '''script "fixture-clean"
on openStack
   send "fbTick" to me in 100 milliseconds
   read from socket "127.0.0.1:1" with message "fbData"
end openStack

on fbTick
   set the defaultStack to the short name of this stack
   fbLog "tick"
end fbTick

on fbData pSock, pData
   set the defaultStack to the short name of this stack
   fbLog pData
end fbData

on fbLog pText
   put pText & return after field "fbLog"
end fbLog
'''

# (handler, the delivery class the finding MUST name, a fragment of the WHY)
EXPECTED = [
    ("faTick",      "armed by `send ... to me in`",            "reaches faLog"),
    ("faFlash",     "armed by `send ... to me in`",            "touches"),
    ("faKitTick",   "armed by `send ... to me in`",            "calls uiStatus"),
    ("faData",      "named by `with message`",                 "touches"),
    ("faStream",    "registered as a library callback",        "reaches faServe -> faLog"),
    ("faServe",     "registered as a library callback",        "reaches faLog"),
    ("faFetched",   "registered as a library callback",        "touches"),
    ("faTsDone",    "registered as a library callback",        "reaches faLog"),
    ("socketError", "engine socket message delivered by the ENGINE", "reaches faLog"),
    ("faTemp",      "registered as a library callback",        "touches"),
    ("mqttMessage", "mqttxt message delivered later by the LIBRARY", "reaches faLog"),
]
# Delayed handlers that must NOT be reported: pinned at the entry, or only
# reaching a hazard through a handler that pins (the wall).
SILENT = ["faWallTick", "faViaWall", "faWall", "faLog", "openStack", "GET", "mqttConnected"]

# An app that only connects and listens: its ONE delayed handler is a message
# the library delivers by name. No `send ... in`, no `with message`, no
# registrar line, so a scan that looks for those alone skips the file.
LISTENER = '''script "fixture-listener"
on openStack
   mqttConnect "mqtt://127.0.0.1:1"
end openStack

on mqttError pClient, pError
   put pError into field "fcStatus"
end mqttError
'''

# The word in a comment and in a string defines nothing: with no delayed
# handler anywhere, the scan is still refused as broken.
MENTION = '''script "fixture-mention"
on openStack
   -- on mqttMessage would be the handler
   put "on mqttMessage" into tWords
end openStack
'''


# After a go. `sfStatus` is the kit's uiStatus as every demo carries it, with
# the pin that sets the defaultStack to itself.
AFTER_GO = '''script "fixture-go"
on sfStatus pText
   set the defaultStack to the short name of this stack
   put pText into field "sfStatus"
end sfStatus

on sfTick
   set the defaultStack to the short name of this stack
   sfStatus "a delayed handler, for the scan to have one"
   send "sfTick" to me in 1 second
end sfTick

on badKit
   go stack tName
   sfStatus "opened"
end badKit

on badPlain
   go invisible stack tName
   put "opened" into field "sfStatus"
end badPlain

on badThis
   open stack tName
   put the filename of this stack into tFile
end badThis

on badCard
   go to card 2 of stack tName
   put the number of buttons of this card into tCount
end badCard

on badCatch
   try
      go stack tName
   catch tErr
      sfStatus tErr
      exit badCatch
   end try
   set the defaultStack to the short name of me
   sfStatus "opened"
end badCatch

on badAfterIf
   if tNew then
      go stack tName
   else
      sfStatus "it was open"
   end if
   sfStatus "opened"
end badAfterIf

on badOneLine
   if tNew then go stack tName
   sfStatus "opened"
end badOneLine

on badLoop
   repeat for each line tName in tNames
      sfStatus "opening"
      go stack tName
   end repeat
end badLoop

on badPinInArm
   go stack tName
   if tNew then
      set the defaultStack to the short name of me
   end if
   sfStatus "opened"
end badPinInArm

on sfGoes
   go stack tName
end sfGoes

on badCaller
   sfGoes
   sfStatus "opened"
end badCaller

on sfGoesAndLeaves
   if tNew then
      go stack tName
      exit sfGoesAndLeaves
   end if
   set the defaultStack to the short name of me
end sfGoesAndLeaves

on badLeaver
   sfGoesAndLeaves
   sfStatus "opened"
end badLeaver

on okMe
   go stack tName
   set the defaultStack to the short name of me
   sfStatus "opened"
   put the filename of this stack into tFile
end okMe

on okSaved
   put the defaultStack into tMine
   go stack tName
   set the loc of stack tName to the screenLoc
   set the defaultStack to tMine
   sfStatus "opened"
end okSaved

on okWhose
   go stack tName
   put "opened" into field "sfStatus" of me
   put "opened" into field pField of stack tName
end okWhose

on okOtherArm
   if tNew then
      go stack tName
      set the defaultStack to the short name of me
   else
      sfStatus "it was open"
   end if
   switch tKind
      case "go"
         go stack tName
         break
      case "say"
         sfStatus "nothing opened"
         break
   end switch
end okOtherArm

on okBefore
   sfStatus "opening"
   go stack tName
end okBefore

on okOwnCard
   go to card 2
   go to the first card
   topLevel stack tName
   sfStatus "still here"
end okOwnCard

on okComesBack
   go stack tName
   set the defaultStack to the short name of me
end okComesBack

on okCaller
   okComesBack
   sfStatus "opened"
end okCaller

on okFile
   open file tPath for read
   open socket to tHost
   sfStatus "opened"
end okFile
'''

# (handler, what the finding must say it takes)
GO_EXPECTED = [
    ("badKit",      "calls sfStatus, which touches 'field"),
    ("badPlain",    "then touches 'field"),
    ("badThis",     "then touches 'this stack'"),
    ("badCard",     "then touches 'this card'"),
    ("badCatch",    "calls sfStatus"),
    ("badAfterIf",  "calls sfStatus"),
    ("badOneLine",  "calls sfStatus"),
    ("badLoop",     "calls sfStatus"),
    ("badPinInArm", "calls sfStatus"),
    ("badCaller",   "calls sfStatus"),
    ("badLeaver",   "calls sfStatus"),
]
# The line that brings the launcher back to its own window, as it stands after
# its go and in the catch before that.
WAY_BACK = "   set the defaultStack to the short name of me\n"


def run_gate(gate, files):
    """Build a temp tree holding `files` plus the kit master, point the REAL
    gate at it, and return (exit code, printed lines)."""
    tmp = tempfile.mkdtemp(prefix="timer-pin-fixture-")
    try:
        os.makedirs(os.path.join(tmp, "tools"))
        with open(os.path.join(tmp, "tools", "ui-kit.livecodescript"), "w",
                  encoding="utf-8") as f:
            f.write(KIT)
        for name, text in files.items():
            with open(os.path.join(tmp, name), "w", encoding="utf-8") as f:
                f.write(text)
        gate.ROOT = tmp
        gate.KIT = os.path.join(tmp, "tools", "ui-kit.livecodescript")
        out = io.StringIO()
        with contextlib.redirect_stdout(out):
            code = gate.main([])
        return code, out.getvalue().splitlines()
    finally:
        shutil.rmtree(tmp, ignore_errors=True)


def main():
    gate = load_gate()
    problems = []
    nfixtures = 0

    def ok(cond, label):
        nonlocal nfixtures
        nfixtures += 1
        if not cond:
            problems.append(label)

    # --- 1. every trap, one run ------------------------------------------
    code, lines = run_gate(gate, {"traps.livecodescript": TRAPS})
    findings = [l for l in lines if "()" in l and " and " in l]
    ok(code == 1, "the trap tree must FAIL the gate")
    for name, how, why in EXPECTED:
        mine = [l for l in findings if l.split(":", 1)[1].strip().startswith(name + "()")]
        ok(len(mine) == 1,
           f"{name}: expected exactly one finding, got {len(mine)}: {mine}")
        if mine:
            ok(how in mine[0], f"{name}: the finding must say it {how!r}; got {mine[0]!r}")
            ok(why in mine[0], f"{name}: the finding must explain {why!r}; got {mine[0]!r}")
            if "send" not in how:
                ok("send" not in mine[0],
                   f"{name}: a handler the engine or a library delivers must not be "
                   f"described as armed by `send`; got {mine[0]!r}")
    for name in SILENT:
        mine = [l for l in findings if l.split(":", 1)[1].strip().startswith(name + "()")]
        ok(not mine, f"{name}: must NOT be reported (pinned, or below a wall); got {mine}")
    ok(any(l.strip() == f"check-timer-stack-pin: {len(EXPECTED)} finding(s)" for l in lines),
       f"the count line must say {len(EXPECTED)} finding(s); got {lines[-1:] }")

    # --- 2. the clean tree passes, and says what it looked at ------------
    code, lines = run_gate(gate, {"clean.livecodescript": CLEAN})
    ok(code == 0, f"the clean tree must PASS the gate; got {code}: {lines}")
    ok(any("OK (2 delayed handler(s) across 1 file(s)" in l for l in lines),
       f"the OK line must count both delivery classes in the clean tree; got {lines}")

    # --- 3. no delayed handler anywhere is a broken scan, not a pass ------
    code, lines = run_gate(gate, {})
    ok(code == 1 and any("found NO armed handlers" in l for l in lines),
       f"an empty tree must be refused as a broken scan; got {code}: {lines}")

    # --- 4. a library's message is an entry by itself ---------------------
    code, lines = run_gate(gate, {"listener.livecodescript": LISTENER})
    findings = [l for l in lines if "()" in l and " and " in l]
    ok(code == 1 and len(findings) == 1 and "mqttError()" in findings[0]
       and "mqttxt message delivered later by the LIBRARY" in findings[0]
       and "touches" in findings[0] and "send" not in findings[0],
       f"a file whose only delayed handler is mqttError must be scanned and "
       f"its unpinned control found; got {code}: {lines}")
    code, lines = run_gate(gate, {"mention.livecodescript": MENTION})
    ok(code == 1 and any("found NO armed handlers" in l for l in lines),
       f"a message's name in a comment or a string is not a handler; got {code}: {lines}")

    # --- 5. after a go ----------------------------------------------------
    code, lines = run_gate(gate, {"go.livecodescript": AFTER_GO})
    findings = [l for l in lines if "goes to another stack" in l]
    ok(code == 1 and len(findings) == len(GO_EXPECTED),
       f"the go tree must give {len(GO_EXPECTED)} findings; got {code}: {lines}")
    for name, what in GO_EXPECTED:
        mine = [l for l in findings if l.split(":", 1)[1].strip().startswith(name + "()")]
        ok(len(mine) == 1 and what in mine[0],
           f"{name}: expected one finding that says {what!r}; got {mine}")
    ok(not any(" ok" in l for l in findings),
       f"what says whose control it takes must NOT be reported; got {findings}")
    ok(any("short name of me" in l for l in lines),
       f"the finding must name the pin that works after a go; got {lines}")

    # --- 6. the launcher, with and without its way back -------------------
    with open(os.path.join(ROOT, "start-here.livecodescript"), encoding="utf-8") as f:
        launcher = f.read()
    code, lines = run_gate(gate, {"start-here.livecodescript": launcher})
    ok(code == 0 and any("handler(s) go to another stack" in l and "; 1 handler(s) go" in l for l in lines),
       f"the launcher must pass, seen as the one that goes; got {code}: {lines}")
    ok(launcher.count(WAY_BACK) >= 2, "the launcher's way back is not spelled as this test takes it out")
    code, lines = run_gate(gate, {"start-here.livecodescript": launcher.replace(WAY_BACK, "")})
    ok(code == 1 and any("slOpenSelected() goes to another stack" in l for l in lines),
       f"the launcher without its way back must be found; got {code}: {lines}")

    if problems:
        for p in problems:
            print("  FAIL " + p)
        print(f"test-timer-stack-pin: {len(problems)} of {nfixtures} fixture(s) FAILED")
        return 1
    print(f"test-timer-stack-pin: OK ({nfixtures} fixture(s): three delivery classes, "
          "a library's own messages, the closure, the wall, the kit, a clean tree, "
          "the empty-scan refusal, and what may follow a go)")
    return 0


if __name__ == "__main__":
    sys.exit(main())
