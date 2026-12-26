#!/usr/bin/env python3
"""demo-drive-mutants.py - can tests/demo-drive.livecodescript fail?

A drive that passes says the window is right only if it would have failed
on a wrong one, and a blind check still prints PASS. Each entry of MUTANTS
breaks examples/serial-bench.livecodescript in one way an edit might (a
line dropped, a number changed, a guard removed) and names the check of the
drive that must then FAIL. The broken copy is written to a temporary folder
(the demo itself is never touched), the drive is run over it on the engine,
and the entry passes when the drive exits non-zero AND prints that check as
a FAIL. Other checks may fail beside it; the named one must.

    OXT_ENGINE=<OXT-Beyond>/LiveCode-Community \\
    SB_LCM=<serialxt.lcm> SB_LIBRARY=<the library, no extension> \\
       python3 tests/demo-drive-mutants.py [words of a mutant's name ...]

It first runs the drive over the demo as it is, in each of its four modes,
and wants each green: a mutant "caught" by a drive that fails anyway proves
nothing. The `screen` mode runs the windowed engine on a virtual display of
its own (xvfb-run), one at a time.

It needs an engine and xvfb-run, so it is the native lane's (the suite's
.github/workflows/native-serialxt.yml, job `engine`) and not
tools/run-gates.sh's. With either missing it says so and exits 2: a fixture
that did not run is not a pass.

A mutant whose text is no longer in the demo exactly once is a failure of
this file, named as such: the demo was edited under it, and the entry is
brought up to date (or dropped, when what it broke is gone).

Exit 0 = every mutant was caught by the check it names; 1 = the list of
those that were not.
"""

import concurrent.futures
import os
import shutil
import subprocess
import sys
import tempfile
import threading

HERE = os.path.dirname(os.path.abspath(__file__))
MEMBER = os.path.dirname(HERE)
DEMO = os.path.join(MEMBER, "examples", "serial-bench.livecodescript")
DRIVE = os.path.join(HERE, "demo-drive.livecodescript")

# The drive's four modes: with serialxt, with none (the recording), with the
# binding loaded and its native library missing, and on a screen.
MODES = ("library", "recording", "broken", "screen")

# Two xvfb-runs that start together can choose the same display.
ONE_SCREEN = threading.Lock()

# The engine sleeps through most of a drive, so more of them than there are
# processors cost little; each has its own copy of the demo and its own ports.
WORKERS = min(8, 2 * (os.cpu_count() or 1))

# (name, mode, the demo's text, what replaces it, the check that must FAIL)
MUTANTS = [
    # ---- the scenes ------------------------------------------------------
    ("scene 2 never sends PING", "library",
     '"1|send|PING;2.5|send|LED ON', '"2.5|send|LED ON',
     "PING is answered PONG"),
    ("a scene does not wait for the board to start", "library",
     "put (sRate is not kSbBoardRate) into sHold", "put false into sHold",
     "scene 1 waits while the board starts"),
    ("readings fill the monitor, a line each", "library",
     "if tDrawn and tBoard and sLogReading is true then", "if tDrawn and tBoard and sLogReading is 7 then",
     "one line of the monitor follows the readings"),
    ("the plot keeps every reading", "library",
     "   if the number of lines of sPts1 > kSbPlotPoints then\n      delete line 1 of sPts1\n   end if\n", "",
     "the plot keeps the last 120 readings"),
    ("a trace is drawn taller than the plot", "library",
     "put kSbPlotB - (tV - tMin) / tSpan * tH into tY", "put kSbPlotB - (tV - tMin) / tSpan * tH * 1.2 into tY",
     "every point of both traces is inside the plot"),
    ("the lamp on the board never lights", "library",
     "   if sLed is 1 and sLost is not true and sOpen is true then\n      set the backgroundColor of graphic \"sbLed\" to kSbAccent",
     "   if sLed is 7 and sLost is not true and sOpen is true then\n      set the backgroundColor of graphic \"sbLed\" to kSbAccent",
     "the lamp on the board is lit, by what the board said"),
    ("the lamp is lit by the asking", "library",
     "      add 1 to sLinesOut\n", "      add 1 to sLinesOut\n      if pLine is \"LED ON\" then\n         put 1 into sLed\n      end if\n",
     "LED on asked at the wrong speed is sent and not heard"),
    ("a restart by DTR is not shown", "library",
     '      if pWhich is "dtr" and tWasOff and sPortName is kSbBoardPort then', '      if pWhich is "dtr" and tWasOff and sPortName is 7 then',
     "DTR set on again restarts the board"),
    ("the speed buttons do not follow the port", "library",
     "   sbReadShape\n   sbShowBaud\nend sbSetBaud", "   sbReadShape\nend sbSetBaud",
     "the speed button that is lit is the port's"),
    ("framing errors are said with every look at the port", "library",
     "if sClock - sErrAt > 2 then", "if sClock - sErrAt > -1 then",
     "the monitor says it once for the whole run of them"),
    ("the loss of the port is said twice", "library",
     '   sbLogSay "!", "the port is gone:" && sLostWhy\n', '   sbLogSay "!", "the port is gone:" && sLostWhy\n   sbLogSay "!", "the port is gone:" && sLostWhy\n',
     "it says so once, as a lost event"),
    ("an unplugged board is not shown until the next frame", "library",
     "   sbTakeEvents\n   sbReadSignals\nend sbUnplug", "end sbUnplug",
     "Unplug takes the board away at once"),
    ("the traces show round the words over the plot", "library",
     '      set the visible of graphic "sbTrace1" to false\n      set the visible of graphic "sbTrace2" to false\n   end if\nend sbShowOver', "   end if\nend sbShowOver",
     "and puts the traces away while the words are up"),
    ("the traces stay away when the words go", "library",
     '         set the visible of field "sbOver" to false\n         sbShowPlot\n', '         set the visible of field "sbOver" to false\n',
     "with no new reading to draw, its traces still come back when the words go"),
    # ---- what a person does ---------------------------------------------
    ("the tour plays on under a person's hand", "library",
     "command sbUserSend pLine\n   sbUserTakes\n", "command sbUserSend pLine\n",
     "a click on PING stops the tour and sends PING"),
    ("an empty line is sent", "library",
     "   if tLine is empty then\n      exit sbUserTyped\n   end if\n", "",
     "an empty line is not sent"),
    ("the board's row opens at the speed chosen last", "library",
     "   if tName is kSbBoardPort then\n      put kSbBoardBaud into sBaud\n   end if\n", "",
     "a click on the board's row opens the board again, at its own 9600"),
    ("READY is answered on any port", "library",
     "   if not tBoard then\n      exit sbLineIn\n   end if\n", "",
     "READY from a port that is not the simulated board is answered with nothing"),
    ("a line with a word in it is drawn", "library",
     "      if not sbPlainNumber(tVal) then\n         return false\n      end if\n", "      if not sbPlainNumber(tVal) then\n         next repeat\n      end if\n",
     "a line with a word in it is words, not a reading"),
    ("what the engine alone calls a number is drawn", "library",
     'return matchText(pWord, "^-?[0-9]{1,12}(\\.[0-9]{1,6})?$")', "return pWord is a number",
     "nor is one the engine alone would read as numbers"),
    ("a scene plays on a board left unplugged", "library",
     "   if sOpen is not true or sPortName is not kSbBoardPort or sLost is true \\\n", "   if sOpen is not true or sPortName is not kSbBoardPort \\\n",
     "a scene begun on an unplugged board opens it afresh"),
    ("Pause holds the picture and not the board", "library",
     "   if sPaused is not true then\n      sbTick pDt\n   end if\n   sbRender\nend sbAdvance", "   sbTick pDt\n   sbRender\nend sbAdvance",
     "it holds the picture still, and the simulated board with it"),
    ("the last scene leaves the board unplugged", "library",
     'constant kSbScript5 = "1.5|unplug|;5.5|reopen|"', 'constant kSbScript5 = "1.5|unplug|"',
     "the stack closes the port and opens it again"),
    ("the window has a button the drive never presses", "library",
     '   sbButton "sbPause", "Pause", kSbSideL + 148, 260, kSbSideR, 284\n', '   sbButton "sbPause", "Pause", kSbSideL + 148, 260, kSbSideR, 284\n   sbButton "sbExtra", "Extra", kSbSideL + 148, 260, kSbSideR, 284\n',
     "this drive pressed every button the window has"),
    # ---- its ports and its clock ----------------------------------------
    ("the clock draws four pictures a second", "library",
     "constant kSbFrameMs = 50 ", "constant kSbFrameMs = 250 ",
     "a timer draws it, twenty times a second where a wait ends in time"),
    ("a picture takes longer to draw than it is shown for", "library",
     "command sbRender\n   add 1 to sFrames\n", "command sbRender\n   add 1 to sFrames\n   wait 60 milliseconds\n",
     "the show is drawn in less time than it plays for"),
    ("closing the window leaves its port open", "library",
     "   add 1 to sGen\n   sbClosePort\nend sbStop", "   add 1 to sGen\nend sbStop",
     "closing the window closes its port at once, and no other"),
    ("closing the window closes every port", "library",
     "   add 1 to sGen\n   sbClosePort\nend sbStop", "   add 1 to sGen\n   sbClosePort\n   serialCloseAll\nend sbStop",
     "closing the window closes its port at once, and no other"),
    ("closeStack stops nothing", "library",
     "on closeStack\n   sbStop", "on closeStack\n   get 1",
     "closing the window closes its port at once, and no other"),
    ("a closed window's clock runs on", "library",
     "      if the mode of stack sMyStack is 0 then\n", "      if the mode of stack sMyStack is 99 then\n",
     "its own loop sees that the window is closed"),
    ("a port left open by an earlier run is not closed", "library",
     "         serialClose item 1 of tLine\n", "         get item 1 of tLine\n",
     "opened again, the window closes the port it left behind"),
    ("opening the window closes other stacks' simulated ports", "library",
     "      if item 2 to -1 of tLine is kSbBoardPort or item 2 to -1 of tLine is kSbLoopPort then", '      if item 2 to -1 of tLine begins with "sim:" then',
     "beside the drive's port, which stays open"),
    # ---- the recording ---------------------------------------------------
    ("the recording answers PING with another word", "recording",
     'sbGhostPrint "PONG"', 'sbGhostPrint "PONGO"',
     "PING is answered PONG"),
    ("the recording's temperature is a tenth out", "library",
     "put 180 + trunc(80 * sbGhostWave(pSeconds, 60) + 0.5) into tTenths", "put 181 + trunc(80 * sbGhostWave(pSeconds, 60) + 0.5) into tTenths",
     "the recording's readings are the simulated board's"),
    ("the recording's light turns in eighteen seconds", "library",
     "sbGhostWave(pSeconds, 17)", "sbGhostWave(pSeconds, 18)",
     "the recording's readings are the simulated board's"),
    ("the recording rounds its light down", "library",
     "trunc(600 * sbGhostWave(pSeconds, 17) + 0.5)", "trunc(600 * sbGhostWave(pSeconds, 17))",
     "the recording's readings are the simulated board's"),
    ("the recording outruns its line", "recording",
     "put max(tWait, (the number of chars of tLine + 2) / 960) into tWait", "put tWait into tWait",
     "asked for readings faster than its line carries them, the board sends as many as it can"),
    ("the recording's lamp is lit by the asking", "recording",
     "      add 1 to sLinesOut\n", "      add 1 to sLinesOut\n      if pLine is \"LED ON\" then\n         put 1 into sLed\n      end if\n",
     "LED on asked at the wrong speed is sent and not heard"),
    ("the recording gives no reason for a lost port", "recording",
     "      put \"the recording's board was unplugged\" into tCounts[\"lostReason\"]\n", "",
     "the board is pulled out, and the port gives its reason"),
    ("the recording counts no framing errors", "recording",
     '   add tLength to sG["framing"]\n', "",
     "serialStatus counts a framing error for every byte"),
    ("the recording's board is not restarted by DTR", "recording",
     '         put sG["clock"] + 1 into sG["bootAt"]\n', "",
     "it says READY a second time"),
    ("the recording's footer does not say it is one", "recording",
     'put "A recording plays, and no port is open:" && sWhyShort into tWords', 'put "No port is open:" && sWhyShort into tWords',
     "in its footer, in the accent colour"),
    ("a click in the recording's list opens a port", "recording",
     "   if tName is empty or sGhost is true then\n", "   if tName is empty then\n",
     "a click in the list of ports opens nothing and changes nothing"),
    ("a missing native library is called a missing extension", "broken",
     '      if "org.openxtalk.library.serialxt" is among the lines of the loadedExtensions then', '      if "org.openxtalk.library.nothing" is among the lines of the loadedExtensions then',
     "with the binding loaded and its native library missing"),
    ("the footer carries the engine's whole reason", "broken",
     'put "serialxt is loaded, but its native library did not load (the monitor said why as the window opened)." into sWhyShort', "put sWhyNot into sWhyShort",
     "its footer says so in a line that fits"),
    # ---- the window's look ----------------------------------------------
    ("the window is wider than 720p allows", "library",
     "constant kSbW = 1100", "constant kSbW = 1210",
     "the window is 1100 x 620"),
    ("a control is below the window", "library",
     'sbLabel "sbStatus", empty, 11, kSbSoft, "plain", kSbStageL, 594, kSbSideR, 614', 'sbLabel "sbStatus", empty, 11, kSbSoft, "plain", kSbStageL, 604, kSbSideR, 624',
     "every control is inside the window"),
    ("the soft words are too dim to read", "library",
     'constant kSbSoft = "169,178,199"', 'constant kSbSoft = "90,96,110"',
     "every word on it reads at 4.5 to 1 or better"),
    ("a lit button keeps its light words", "library",
     "      set the foregroundColor of button pName to kSbOnText\n", "      set the foregroundColor of button pName to kSbInk\n",
     "a lit button's words turn dark, and read on the accent"),
    ("the red of an error is too dark for the stage", "library",
     'constant kSbBad = "255,107,107"', 'constant kSbBad = "150,40,40"',
     "which reads against the stage"),
    ("a label is not lifted to its line", "library",
     'to "2," & (6 + max(0, (pB - pT - round(pSize * 1.5)) div 2)) & ",2,1"', 'to "2," & (0 + max(0, (pB - pT - round(pSize * 1.5)) div 2)) & ",2,1"',
     "every box showed all its words"),
    ("words that wrap start above their box", "library",
     '   set the margins of field pName to "2,7,2,1"', '   set the margins of field pName to "2,1,2,1"',
     "every box showed all its words"),
    ("a label is too narrow for its words", "library",
     'sbLabel "sbPortsKey", "click one to open it at the speed below", 10, kSbSoft, "plain", kSbSideL + 60, 420, kSbSideR, 440',
     'sbLabel "sbPortsKey", "click one to open it at the speed below", 10, kSbSoft, "plain", kSbSideL + 60, 420, kSbSideL + 180, 440',
     "every box showed all its words"),
    ("the port's speed and shape are too long a line for a wide font", "library",
     'put tSet["baud"] && "baud," && tSet["dataBits"] && "bits," into sPortShape',
     'put tSet["baud"] && "baud," && tSet["dataBits"] && "data bits," into sPortShape',
     "every box showed all its words"),
    ("a scene's words are too many for their box", "library",
     'The stack asks for them faster, then slower."',
     'The stack asks for them faster, then slower. " & "And then it says a great deal more than its box can hold, line after line after line, until the words run out below the box and into the list of ports under it."',
     "what each scene shows, and the words when none plays, fit the box"),
    ("a button takes the keyboard", "library",
     "   set the traversalOn of button pName to false", "   set the traversalOn of button pName to true",
     "no button takes the keyboard"),
    ("a button is a tick box", "library",
     '   sbButton "sbPause", "Pause", kSbSideL + 148, 260, kSbSideR, 284\n', '   sbButton "sbPause", "Pause", kSbSideL + 148, 260, kSbSideR, 284\n   set the style of button "sbPause" to "checkbox"\n',
     "no control is a tick box"),
    ("a field names no ground of its own", "library",
     "   set the backgroundColor of field pName to sGround\n", "",
     "every field and button sets its own colours"),
    ("a button has no colour for the moment it is pressed", "library",
     "   set the hiliteColor of button pName to kSbAccent\n", "",
     "every field and button sets its own colours"),
    ("a label names a ground it does not sit on", "library",
     '   set the backgroundColor of field "sbRxTag" to kSbBoardFill\n', "",
     "every see-through label names the colour it really sits on"),
    ("the monitor draws the engine's scroll bar", "library",
     '   sbWell "sbMonitor"\n', '   sbWell "sbMonitor"\n   set the vScrollbar of field "sbMonitor" to true\n',
     "no box draws the engine's own scroll bar"),
    ("opening it again builds everything twice", "library",
     "   lock messages\n   sbClear\n", "   lock messages\n",
     "opening it again builds nothing twice"),
    ("a quick second click on Slower does nothing", "library",
     'on mouseDoubleUp\n   switch the short name of the target\n      case "sbSlow"\n',
     'on mouseDoubleUp\n   switch the short name of the target\n      case "sbNone"\n',
     "the second of two quick clicks on Slower slows it again"),
    # ---- the pointer and the keys ----------------------------------------
    ("a click in the list of ports takes the caret and keeps it", "screen",
     "         sbUserPort\n         sbCaret\n", "         sbUserPort\n",
     "what is typed after a click in the list of ports is sent"),
    ("a press let go of outside the list takes the caret and keeps it", "screen",
     "      sbShowPorts\n      sbCaret\n", "      sbShowPorts\n",
     "and what is typed after it is sent"),
    ("a press let go of outside the list leaves its row chosen", "screen",
     "      sbShowPorts\n      sbCaret\n", "      sbCaret\n",
     "and the open port's row is the chosen one again"),
    ("a clicked button keeps the keyboard", "screen",
     "   set the traversalOn of button pName to false\n", "   set the traversalOn of button pName to true\n",
     "a clicked button does not keep the keyboard: the space bar presses it no second time"),
    ("what a scene shows lies over the tour's button and Pause", "screen",
     'sbText "sbAbout", empty, 12, kSbInk, kSbSideL, 314, kSbSideR, 416', 'sbText "sbAbout", empty, 12, kSbInk, kSbSideL, 250, kSbSideR, 416',
     "each button, and the list of ports, is under the pointer where it is drawn"),
]


def windowed(engine, folder):
    """A windowed engine whose startup stack is the drive: (its command, its
    folder). It opens Toolset/home.rev beside itself, so it is a copy."""
    os.makedirs(os.path.join(folder, "Toolset"))
    copy = os.path.join(folder, os.path.basename(engine))
    shutil.copy2(engine, copy)
    shutil.copy(DRIVE, os.path.join(folder, "Toolset", "home.rev"))
    # `timeout` ends the display and the engine with it, which killing
    # xvfb-run alone does not
    return ["timeout", "290", "xvfb-run", "-a", "-s", "-screen 0 1280x800x24", copy]


def run_drive(engine, mode, demo, lcm, library):
    """The drive over `demo` in `mode`: (exit status, FAIL lines, last line)."""
    env = dict(os.environ)
    for key in ("SB_LCM", "SB_LIBRARY", "SB_MODE", "SB_SHOTS"):
        env.pop(key, None)
    env["SB_DEMO"] = demo
    if mode != "recording":
        env["SB_LCM"] = lcm
    if mode in ("library", "screen"):
        env["SB_LIBRARY"] = library
    if mode in ("broken", "screen"):
        env["SB_MODE"] = mode
    try:
        if mode == "screen":
            with ONE_SCREEN, tempfile.TemporaryDirectory(prefix="serialxt-screen-") as folder:
                done = subprocess.run(windowed(engine, folder), env=env, cwd=folder, stdout=subprocess.PIPE,
                                      stderr=subprocess.DEVNULL, timeout=300)
        else:
            done = subprocess.run([engine, "-ui", DRIVE], env=env, stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                                  timeout=300)
    except subprocess.TimeoutExpired:
        return 124, [], "(the drive did not end in five minutes)"
    lines = done.stdout.decode("utf-8", "replace").splitlines()
    fails = [line for line in lines if line.startswith("FAIL")]
    return done.returncode, fails, (lines[-1] if lines else "(it printed nothing)")


def main(argv):
    engine = os.environ.get("OXT_ENGINE", "")
    lcm = os.environ.get("SB_LCM", "")
    library = os.environ.get("SB_LIBRARY", "")
    if not engine or not lcm or not library:
        print("demo-drive-mutants: NOT RUN - it needs OXT_ENGINE (OXT-Beyond's LiveCode-Community), SB_LCM "
              "(the compiled serialxt.lcm) and SB_LIBRARY (the built library's path, no extension)")
        return 2
    for path in (engine, lcm, DEMO, DRIVE):
        if not os.path.isfile(path):
            print("demo-drive-mutants: NOT RUN - there is no file %s" % path)
            return 2
    if not shutil.which("xvfb-run"):
        print("demo-drive-mutants: NOT RUN - the drive's screen mode needs a virtual display (xvfb-run)")
        return 2
    with open(DEMO, encoding="utf-8") as handle:
        source = handle.read()

    problems = []
    names = [m[0] for m in MUTANTS]
    for name in sorted(set(n for n in names if names.count(n) > 1)):
        problems.append("two mutants are named %r" % name)
    for name, mode, old, new, label in MUTANTS:
        if mode not in MODES:
            problems.append("%r: there is no mode %r" % (name, mode))
        if source.count(old) != 1:
            problems.append("%r: its text is in the demo %d times, not once - the demo was edited under it"
                            % (name, source.count(old)))
        if old == new:
            problems.append("%r changes nothing" % name)
    if problems:
        for problem in problems:
            print("demo-drive-mutants: FAIL - " + problem)
        return 1

    # the drive over the demo as it is: green in each mode, or nothing
    # below means anything
    with concurrent.futures.ThreadPoolExecutor(max_workers=WORKERS) as pool:
        greens = list(pool.map(lambda mode: run_drive(engine, mode, DEMO, lcm, library), MODES))
    for mode, (code, fails, last) in zip(MODES, greens):
        words = last.split()
        if code != 0 or fails or len(words) != 3 or words[0] != "DRIVE" or words[2] != "0" or words[1] == "0":
            print("demo-drive-mutants: FAIL - the drive is not green over the demo as it is (%s: exit %d, %s)"
                  % (mode, code, last))
            for line in fails[:10]:
                print("    " + line[:300])
            return 1
        print("green  the demo as it is, %s: %s" % (mode, last))

    wanted = [m for m in MUTANTS if not argv or any(word in m[0] for word in argv)]
    if not wanted:
        print("demo-drive-mutants: FAIL - no mutant's name holds any of: %s" % " ".join(argv))
        return 1

    missed = []
    with tempfile.TemporaryDirectory(prefix="serialxt-mutants-") as folder:

        def one(index):
            name, mode, old, new, label = wanted[index]
            path = os.path.join(folder, "mutant-%d.livecodescript" % index)
            with open(path, "w", encoding="utf-8") as handle:
                handle.write(source.replace(old, new))
            return run_drive(engine, mode, path, lcm, library)

        with concurrent.futures.ThreadPoolExecutor(max_workers=WORKERS) as pool:
            results = list(pool.map(one, range(len(wanted))))

    for (name, mode, old, new, label), (code, fails, last) in zip(wanted, results):
        seen = [line for line in fails if label in line]
        if code != 0 and seen:
            print("caught  %s  [%s: %s]" % (name, mode, label))
            continue
        missed.append(name)
        if code == 0:
            print("MISSED  %s  [%s] the drive passed over it: %s" % (name, mode, last))
        else:
            print("MISSED  %s  [%s] the drive failed, but not at \"%s\" (exit %d, %s)" % (name, mode, label, code, last))
            for line in fails[:6]:
                print("        " + line[:260])

    print()
    if missed:
        print("demo-drive-mutants: FAIL - %d of %d mutants were not caught by the check they name: %s"
              % (len(missed), len(wanted), "; ".join(missed)))
        return 1
    print("demo-drive-mutants: OK - %d of %d mutants run, each caught by the check it names"
          % (len(wanted), len(MUTANTS)))
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
