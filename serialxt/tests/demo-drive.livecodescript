script "SerialBenchDrive"
-- demo-drive.livecodescript - examples/serial-bench.livecodescript driven on
-- a real engine with no person at it.
--
--    SB_DEMO=examples/serial-bench.livecodescript \
--    SB_LCM=<serialxt.lcm> SB_LIBRARY=<the library, no extension> \
--       <OXT-Beyond>/LiveCode-Community -ui tests/demo-drive.livecodescript
--
-- With SB_LCM it loads serialxt, opens a port of its own as another stack
-- would, and opens the window. It watches the window start on the engine's
-- own clock, then steps it (sbTestBegin, sbTestStep) through the five
-- scenes as the tour plays them, looking at what each one says it shows:
-- the board's first words, the readings drawn, each command's answer, the
-- lamp, RING, RTS and DTR, the board restarted by DTR, rubbish and framing
-- errors at the wrong speed, the board unplugged and opened again. Then it
-- does what a person would: every button, a typed line, the speed buttons,
-- the loopback plug chosen from the list of ports and lines sent through
-- it, a scene from its button, Pause, the script applied again over an open
-- port, and closing the window.
--
-- With no SB_LCM it opens the window in an engine with no serialxt, where
-- it must still open moving and say so in words: the recording, through the
-- same scenes and the same buttons.
--
-- With SB_MODE=broken (and SB_LCM) the binding loads and its native library
-- is not there: the window says which of the two is missing, and plays the
-- recording.
--
-- With SB_MODE=screen (and SB_LCM) the window is on a screen, a virtual one
-- will do, and the engine's own pointer and keys work it (click at, drag
-- from, type): every control lies under the pointer where it is drawn, and
-- what is typed after a click in the list of ports is sent. It needs the
-- windowed engine, not -ui (below).
--
-- The native lane runs all four (the suite's .github/workflows/
-- native-serialxt.yml, job `engine`) and wants an exit of 0 AND a last line
-- "DRIVE <passed> 0" from each: an engine that printed nothing must not
-- read as a pass.
--
-- NO REAL PORT IS OPENED. The window lists this machine's serial ports
-- (reading the list opens none), and the drive clicks only the rows of
-- simulated ports, which it finds by name.
--
-- A click is the message the engine sends (mouseUp, returnInField), and no
-- pointer moves, in every mode but `screen`. That one was added on
-- 2026-12-26, when the window was first worked by hand in an IDE: after a
-- click in the list of ports what was typed went nowhere, and no message
-- could have said so.
--
-- SB_SHOTS (optional) names a folder for pictures of the window at a moment
-- of each scene.
--
-- A SCREEN, for SB_MODE=screen and for SB_SHOTS, takes the windowed engine:
-- copy this file to Toolset/home.rev beside the engine (its startup stack)
-- and run the engine with no arguments, on a display or under
-- `xvfb-run -a -s "-screen 0 1280x800x24"`.
--
-- CAN IT FAIL? tests/demo-drive-mutants.py breaks a copy of the window one
-- way at a time and wants this drive to fail at the check it names. A check
-- added here for something the window must do earns a mutant there.
--
-- WHAT THIS IS EVIDENCE OF: the window's logic and its timing on the engine
-- it ran on, over simulated ports, and in `screen` its pointer and keys as
-- the engine plays them. tests/run-on-engines.py takes the first three modes
-- to OXT-Beyond's engines for Windows, macOS and ARM Linux; `screen` has run
-- on Linux only. It is not a person at a screen or a real serial device.

constant kStack = "SerialBenchRun"
constant kBoard = "sim:board:bench"
constant kLoop = "sim:loopback:bench"
constant kMine = "sim:loopback:drive"
constant kCheckBoard = "sim:board:drive"
constant kW = 1100
constant kH = 620
-- The window's colours this drive looks for
constant kAccent = "255,138,61"
constant kButton = "42,49,70"
constant kOff = "44,49,66"
constant kGood = "92,214,150"
constant kBad = "255,107,107"
constant kSoft = "169,178,199"
-- The traces' box
constant kPlotL = 44
constant kPlotT = 152
constant kPlotR = 542
constant kPlotB = 318
-- The second font every look at the window's words measures them in
constant kWideFont = "DejaVu Sans"

local sPassed, sFailed, sShots, sOpenedAt
local sMode               -- "library", "recording", "broken" or "screen"
local sMine               -- the drive's own port, which the window must leave alone
-- The boxes seen showing less than all their words, and how many times
-- the drive looked
local sUnfit, sFitLooks
local sClicked            -- every control the drive clicked, a line each
local sStepped, sStepMs   -- seconds of the show the drive stepped through, and what that took

on startup
   local tError
   put 0 into sPassed
   put 0 into sFailed
   put 0 into sFitLooks
   put empty into sUnfit
   put empty into sClicked
   put 0 into sStepped
   put 0 into sStepMs
   put $SB_SHOTS into sShots
   put "recording" into sMode
   if $SB_LCM is not empty then
      put "library" into sMode
      if $SB_MODE is among the items of "broken,screen" then
         put $SB_MODE into sMode
      end if
   end if
   try
      switch sMode
         case "library"
            drLibraryRun
            break
         case "broken"
            drBrokenRun
            break
         case "screen"
            drScreenRun
            break
         default
            drRecordingRun
      end switch
      drDrawnInTime
   catch tError
      drCheck false, "the drive ran to its end", line 1 to 4 of tError
   end try
   drSay "DRIVE" && sPassed && sFailed
   if sFailed is 0 and sPassed > 0 then
      quit 0
   end if
   quit 1
end startup

----------------------------------------------------------------
-- Checks and the window's controls

command drSay pLine
   write pLine & return to stdout
end drSay

command drCheck pOk, pLabel, pDetail
   if pOk is true then
      add 1 to sPassed
      drSay "PASS  " & pLabel
   else
      add 1 to sFailed
      drSay "FAIL  " & pLabel & "  [" & pDetail & "]"
   end if
end drCheck

function drState
   return value("sbState()", stack kStack)
end drState

function drText pField
   return the text of field pField of card 1 of stack kStack
end drText

function drBg pControl
   return the backgroundColor of control pControl of card 1 of stack kStack
end drBg

function drFg pControl
   return the foregroundColor of control pControl of card 1 of stack kStack
end drFg

function drLabel pButton
   return the label of button pButton of card 1 of stack kStack
end drLabel

function drShown pControl
   return the visible of control pControl of card 1 of stack kStack
end drShown

function drPoints pGraphic
   return the points of graphic pGraphic of card 1 of stack kStack
end drPoints

-- A click, as the engine sends it
command drClick pControl
   put pControl & return after sClicked
   dispatch "mouseUp" to control pControl of card 1 of stack kStack with 1
end drClick

-- The drive's own claim, held: it pressed every button the window has, so
-- a button added to the window and not to this drive is a failure here
command drEveryButton
   local tI, tName, tMissed
   put empty into tMissed
   repeat with tI = 1 to the number of buttons of card 1 of stack kStack
      put the short name of button tI of card 1 of stack kStack into tName
      if tName is not among the lines of sClicked then
         put tName & space after tMissed
      end if
   end repeat
   drCheck tMissed is empty and the number of buttons of card 1 of stack kStack > 10, "this drive pressed every button the window has", tMissed
end drEveryButton

-- One of the window's own handlers
command drCall pHandler, pWith
   dispatch pHandler to stack kStack with pWith
end drCall

-- The window's clock moved on by the test, a frame at a time
command drStep pSeconds
   local tBegan
   put the milliseconds into tBegan
   dispatch "sbTestStep" to stack kStack with pSeconds
   add the milliseconds - tBegan to sStepMs
   add pSeconds to sStepped
end drStep

-- What the steps cost, all of them together: a show that takes longer to
-- work out and draw than it plays for cannot keep up with its own clock
command drDrawnInTime
   local tEach
   if sStepped is 0 then
      exit drDrawnInTime
   end if
   put sStepMs / sStepped into tEach
   drCheck tEach < 1000, "the show is drawn in less time than it plays for", round(tEach) && "ms for each of its seconds"
   drSay "INFO  a second of the show takes" && round(tEach) && "ms to work out and draw (over" && round(sStepped) && "seconds of it)"
end drDrawnInTime

-- Waits pMs, and returns how many waits of 50 milliseconds, one after the
-- other, this machine made in that time. The window asks for its next
-- picture in 50 milliseconds, so its pictures are held to this count and
-- not to the clock: a wait ends late, by a millisecond on most machines,
-- and by up to a tenth of a second on a Mac for a program that nobody is
-- looking at, as GitHub's are: nine pictures in a second were seen there
-- (the suite's engine note 5.27).
function drTurns pMs
   local tUntil, tTurns
   put 0 into tTurns
   put the milliseconds + pMs into tUntil
   repeat while the milliseconds < tUntil
      wait 50 milliseconds with messages
      add 1 to tTurns
   end repeat
   return tTurns
end drTurns

-- A line typed under the monitor, and Return
command drType pLine
   set the text of field "sbEntry" of card 1 of stack kStack to pLine
   dispatch "returnInField" to field "sbEntry" of card 1 of stack kStack
end drType

-- A row of the list of ports clicked
command drPick pRow
   set the hilitedLine of field "sbPorts" of card 1 of stack kStack to pRow
   drClick "sbPorts"
end drPick

-- Steps the window until scene pScene has played pSeconds. False if it
-- never gets there (a minute of the window's clock is the most it waits).
function drReach pScene, pSeconds
   local tI, tS
   repeat with tI = 1 to 1200
      put drState() into tS
      if tS["scene"] is pScene and tS["sceneTime"] >= pSeconds - 0.001 then
         return true
      end if
      drStep 0.05
   end repeat
   return false
end drReach

-- Steps the window until no scene plays
function drReachIdle
   local tI, tS
   repeat with tI = 1 to 600
      put drState() into tS
      if tS["scene"] is 0 then
         return true
      end if
      drStep 0.05
   end repeat
   return false
end drReachIdle

-- The window's whole log, a line each
function drLog
   local tS
   put drState() into tS
   return tS["log"]
end drLog

-- The last line of the log
function drLast
   local tLog
   put drLog() into tLog
   return line (the number of lines of tLog) of tLog
end drLast

-- Whether the log holds the line pLine
function drLogHas pLine
   return pLine is among the lines of drLog()
end drLogHas

-- How many lines of the log begin with pStart
function drCount pStart
   local tLine, tCount
   put 0 into tCount
   repeat for each line tLine in drLog()
      if tLine begins with pStart then
         add 1 to tCount
      end if
   end repeat
   return tCount
end drCount

-- Whether the LAST line pFirst of the log has a line pThen somewhere after
-- it: a command, and then its answer
function drAfter pFirst, pThen
   local tLog, tCount, tI, tAt
   put drLog() into tLog
   put the number of lines of tLog into tCount
   put 0 into tAt
   repeat with tI = tCount down to 1
      if line tI of tLog is pFirst then
         put tI into tAt
         exit repeat
      end if
   end repeat
   if tAt is 0 or tAt is tCount then
      return false
   end if
   return pThen is among the lines of line (tAt + 1) to tCount of tLog
end drAfter

-- Whether a line that begins with pStart follows the last line pFirst
function drAfterStart pFirst, pStart
   local tLog, tCount, tI, tAt
   put drLog() into tLog
   put the number of lines of tLog into tCount
   put 0 into tAt
   repeat with tI = tCount down to 1
      if line tI of tLog is pFirst then
         put tI into tAt
         exit repeat
      end if
   end repeat
   if tAt is 0 then
      return false
   end if
   repeat with tI = tAt + 1 to tCount
      if line tI of tLog begins with pStart then
         return true
      end if
   end repeat
   return false
end drAfterStart

-- Whether every point of a trace is inside the plot
function drPointsInside pGraphic
   local tPoint
   repeat for each line tPoint in drPoints(pGraphic)
      if tPoint is empty then
         next repeat
      end if
      if item 1 of tPoint < kPlotL or item 1 of tPoint > kPlotR or item 2 of tPoint < kPlotT or item 2 of tPoint > kPlotB then
         return false
      end if
   end repeat
   return true
end drPointsInside

-- How many timer messages of the window wait to run
function drFramesPending
   local tLine, tCount
   put 0 into tCount
   repeat for each line tLine in the pendingMessages
      if item 3 of tLine is "sbFrame" then
         add 1 to tCount
      end if
   end repeat
   return tCount
end drFramesPending

command drShot pName
   if sShots is empty then
      exit drShot
   end if
   export snapshot from rect (the rect of card 1 of stack kStack) of card 1 of stack kStack to file (sShots & slash & pName & ".png") as PNG
end drShot

-- The fields of the window whose words do not sit inside them, now. The
-- engine starts a field's first line 6 pixels above its top margin (engine
-- note 5.19), so a label's letters can rise out of its box with nothing
-- said; the boxes measured are the ones the engine lays the lines out in,
-- so no display is needed, and a hidden field is laid out as a shown one
-- is. A line that does not wrap must also fit across its field.
-- The window names no font of its own (its monitor apart), so its words are
-- as wide as the machine's: every look measures them in the font this
-- engine picked and again in kWideFont, the widest a Linux desktop commonly
-- has. Where that font is not installed the second look repeats the first.
command drFits pWhen
   local tWas
   add 1 to sFitLooks
   put the textFont of stack kStack into tWas
   drFitsNow pWhen
   set the textFont of stack kStack to kWideFont
   drFitsNow pWhen & "," && kWideFont
   set the textFont of stack kStack to tWas
end drFits

-- What drFits measured in, for the line that reports it
function drFonts
   if kWideFont is among the lines of the fontNames then
      return "this engine's own font and in" && kWideFont
   end if
   return "this engine's own font alone (" & kWideFont && "is not installed here)"
end drFonts

command drFitsNow pWhen
   local tI, tF, tName, tBox, tRect
   repeat with tI = 1 to the number of fields of card 1 of stack kStack
      put the long id of field tI of card 1 of stack kStack into tF
      if the text of tF is empty then
         next repeat
      end if
      put the short name of tF into tName
      put the formattedRect of line 1 to -1 of tF into tBox
      put the rect of tF into tRect
      if item 2 of tBox < item 2 of tRect or item 4 of tBox > item 4 of tRect then
         put tName && "(" & pWhen & ": its lines" && item 2 of tBox & "-" & item 4 of tBox & ", the field" \
               && item 2 of tRect & "-" & item 4 of tRect & ") " after sUnfit
      end if
      if the dontWrap of tF then
         if the formattedWidth of tF > the width of tF then
            put tName && "(" & pWhen & ": a line needs" && the formattedWidth of tF && "of" && the width of tF & ") " after sUnfit
         end if
      end if
   end repeat
end drFitsNow

----------------------------------------------------------------
-- Opening the window

command drOpen
   local tTook
   create stack kStack
   set the script of stack kStack to textDecode(URL ("binfile:" & $SB_DEMO), "UTF-8")
   drCheck the result is empty, "the window's script compiles", the result
   -- as the window's header tells a person: the script pasted, the stack
   -- closed and opened again (a stack just created is already open, and
   -- going to it sends no opening message)
   close stack kStack
   put the milliseconds into sOpenedAt
   go stack kStack
   put the milliseconds - sOpenedAt into tTook
   drCheck tTook < 1500, "it is built and running within a second and a half of opening", tTook && "ms"
   drCheck the width of stack kStack is kW and the height of stack kStack is kH, \
         "the window is 1100 x 620, inside 720p's 1200 x 640", the width of stack kStack && the height of stack kStack
   drCheck drText("sbBrand") is "OXT-BEYOND" and drText("sbTitle") is "Serial Bench" \
         and drText("sbByline") is "an xTalk Suite demo" and drText("sbSub") is not empty, \
         "the header: OXT-Beyond, the demo's name, what it does, whose it is", drText("sbBrand") & "/" & drText("sbTitle") & "/" & drText("sbByline")
end drOpen

-- The first seconds, on the engine's own clock
command drOpening
   local tS, tFrames, tUntil, tTurns
   put drState() into tS
   drCheck tS["running"] is true and tS["trouble"] is empty, "its clock runs", tS["running"] && tS["trouble"]
   drCheck tS["scene"] is 1 and tS["tour"] is true and drText("sbChip") is "Scene 1 of 5: Readings", \
         "it opens playing: scene 1 of 5", tS["scene"] && drText("sbChip")
   drCheck drLabel("sbTour") is "Stop the tour" and drBg("sbScene1") is kAccent and drBg("sbScene2") is kButton, \
         "the playing scene's button is lit, and the tour can be stopped", drLabel("sbTour") && drBg("sbScene1")
   drCheck drFg("sbScene1") is not drFg("sbScene2") and drContrast(drFg("sbScene1"), drBg("sbScene1")) >= 4.5, \
         "a lit button's words turn dark, and read on the accent", drFg("sbScene1") && "on" && drBg("sbScene1")
   drCheck drText("sbAbout") begins with "serialReadLine hands the stack one whole line", "what it shows is said beside it", line 1 of drText("sbAbout")
   put the milliseconds + 5000 into tUntil
   repeat while the milliseconds < tUntil
      put drState() into tS
      if tS["readings"] >= 5 then
         exit repeat
      end if
      wait 20 milliseconds with messages
   end repeat
   drCheck tS["readings"] >= 5 and tS["rate"] is 100, \
         "within a few seconds of opening the board has started, been asked for ten readings a second, and five are drawn", tS["readings"] && tS["rate"]
   drCheck the milliseconds - sOpenedAt < 4000, "(in under four seconds here)", the milliseconds - sOpenedAt
   put tS["frames"] into tFrames
   put drTurns(1000) into tTurns
   put drState() into tS
   drCheck tS["frames"] - tFrames >= 0.6 * tTurns, "a timer draws it, twenty times a second where a wait ends in time", \
         tS["frames"] - tFrames && "frames in" && tTurns && "waits of 50 ms"
   drSay "INFO " && tS["frames"] - tFrames && "pictures in a second, and" && tTurns && "waits of 50 ms"
   drCheck drShown("sbTrace1") and drShown("sbTrace2") and not drShown("sbOver"), "both traces are on the plot, with no words over them", drShown("sbTrace1") && drShown("sbOver")
   drCheck tS["trouble"] is empty, "and no frame has thrown", tS["trouble"]
end drOpening

----------------------------------------------------------------
-- The five scenes, on the test's clock

command drScenes
   local tS, tWas, tErrors, tPort, tLostWhy
   drCall "sbTestBegin"
   wait 150 milliseconds with messages
   put drState() into tS
   drCheck tS["running"] is not true and drFramesPending() is 0, "the test's clock: the window's own loop has stopped", tS["running"] && drFramesPending()
   drCheck tS["scene"] is 1 and tS["clock"] is 0 and tS["readings"] is 0 and tS["open"] is true and tS["portName"] is kBoard, \
         "and the show is at the board's first moment", tS["scene"] && tS["clock"] && tS["readings"] && tS["portName"]

   -- scene 1: readings
   drStep 0.5
   put drState() into tS
   drCheck tS["hold"] is true and tS["sceneTime"] is 0 and tS["rate"] is empty, "scene 1 waits while the board starts", tS["hold"] && tS["sceneTime"] && tS["rate"]
   drCheck drShown("sbOver") and line 1 of drText("sbOver") is "THE BOARD IS STARTING", "and the window says so over the plot", drText("sbOver")
   drCheck drLogHas("*  opened sim:board:bench at 9600 baud"), "the monitor says what was opened", line 1 of drLog()
   drCheck drLogHas("*  CTS came on") and drLogHas("*  DSR came on") and drLogHas("*  DCD came on"), \
         "each line that was on when the port opened came as an event", drLog()
   drCheck drBg("sbCts") is kGood and drBg("sbDsr") is kGood and drBg("sbDcd") is kGood and drBg("sbRi") is kOff, \
         "CTS, DSR and DCD are lit as the port reports them, and RING is not", drBg("sbCts") && drBg("sbRi")
   drCheck drBg("sbDtr") is kAccent and drBg("sbRts") is kAccent, "a port opens with DTR and RTS on, and their buttons are lit", drBg("sbDtr") && drBg("sbRts")
   drFits "the board starting"
   drShot "1-starting"
   drCheck drReach(1, 0.5), "the scene's clock starts once the board reads ten times a second", drText("sbChip")
   put drState() into tS
   drCheck drAfter("<  READY serialxt simulated board", ">  RATE 100") and drAfter(">  RATE 100", "<  OK RATE 100"), \
         "the board says READY, the window asks it for ten readings a second, and the board agrees", line 1 to 9 of tS["log"]
   drCheck tS["rate"] is 100 and tS["clock"] > 1 and tS["clock"] < 2.5, "a little over a second after its port opened", tS["clock"]
   drCheck tS["readings"] >= 3 and tS["name1"] is "temp" and tS["name2"] is "light", "readings arrive and are split into temp and light", tS["readings"] && tS["name1"] && tS["name2"]
   drCheck drText("sbSeries1") begins with ("temp" && tS["value1"]) and drText("sbSeries2") begins with ("light" && tS["value2"]), \
         "the plot's captions say the latest of each", drText("sbSeries1") & " | " & drText("sbSeries2")
   drCheck drShown("sbTrace1") and drShown("sbTrace2") and the number of lines of drPoints("sbTrace1") is tS["points1"] \
         and the number of lines of drPoints("sbTrace2") is tS["points2"], \
         "each is a trace with a point for every reading kept", the number of lines of drPoints("sbTrace1") && tS["points1"]
   drCheck drText("sbReadingN") is ("reading" && tS["readingN"]) and tS["readingN"] is tS["readings"], \
         "the board numbers its readings, and the window has had every one", drText("sbReadingN") && tS["readings"]
   drCheck drLast() begins with "<  n=" and drCount("<  n=") is 1, \
         "one line of the monitor follows the readings, so that an answer stays in sight", drCount("<  n=") && drLast()
   drCheck not drShown("sbOver"), "the words over the plot are gone", drText("sbOver")
   drCheck drText("sbStatus") contains "sim:board:bench is open at 9600 baud" or sMode is not "library", \
         "the footer says what is open", drText("sbStatus")
   drCheck drReach(1, 3.5), "(three and a half seconds into scene 1)", drText("sbChip")
   put drState() into tS
   drCheck drAfter(">  RATE 50", "<  OK RATE 50") and tS["rate"] is 50, "the window asks for twenty readings a second, and the board agrees", tS["rate"]
   put tS["readings"] into tWas
   drStep 2
   put drState() into tS
   drCheck tS["readings"] - tWas >= 36 and tS["readings"] - tWas <= 44, "and twenty a second arrive", tS["readings"] - tWas && "in two seconds"
   drCheck drReach(1, 7.5), "(seven and a half seconds in)", drText("sbChip")
   put drState() into tS
   drCheck tS["rate"] is 100, "then ten a second again", tS["rate"]
   put tS["readings"] into tWas
   drStep 1
   put drState() into tS
   drCheck tS["readings"] - tWas >= 8 and tS["readings"] - tWas <= 12, "and ten a second arrive", tS["readings"] - tWas && "in a second"
   drCheck drReach(1, 9.5), "(nine and a half seconds in)", drText("sbChip")
   put drState() into tS
   drCheck tS["readings"] > 120 and tS["points1"] is 120 and tS["points2"] is 120, "the plot keeps the last 120 readings", tS["readings"] && tS["points1"]
   drCheck drPointsInside("sbTrace1") and drPointsInside("sbTrace2"), "and every point of both traces is inside the plot", line 1 to 3 of drPoints("sbTrace1")
   drCheck item 1 of line -1 of drPoints("sbTrace1") is kPlotR, "the newest reading at its right edge", line -1 of drPoints("sbTrace1")
   drFits "scene 1"
   drShot "2-readings"

   -- scene 2: commands
   drCheck drReach(2, 0.2), "the tour moves on to scene 2", drText("sbChip")
   drCheck drText("sbChip") is "Scene 2 of 5: Commands" and drBg("sbScene2") is kAccent and drBg("sbScene1") is kButton \
         and drText("sbAbout") begins with "serialWriteText sends a command", \
         "its button is lit, and what it shows is said", drText("sbChip") && drBg("sbScene2")
   drCheck drReach(2, 1.5) and drAfter(">  PING", "<  PONG"), "PING is answered PONG", drLast()
   drCheck drReach(2, 3), "(three seconds into scene 2)", drText("sbChip")
   put drState() into tS
   drCheck drAfter(">  LED ON", "<  OK LED ON") and tS["led"] is 1, "LED ON is answered OK LED ON", tS["led"]
   drCheck drBg("sbLed") is kAccent and drText("sbLedTag") is "LED on" and drLabel("sbLedBtn") is "LED off" \
         and the blendLevel of graphic "sbLedHalo" of card 1 of stack kStack is 55, \
         "the lamp on the board is lit, by what the board said", drBg("sbLed") && drText("sbLedTag") && drLabel("sbLedBtn")
   drCheck drLast() ends with "led=1", "and the readings after it say led=1", drLast()
   drShot "3-commands"
   drCheck drReach(2, 5) and drAfter(">  ID", "<  ID serialxt simulated board 1"), "ID is answered with the board's name", drLast()
   drCheck drReach(2, 7) and drAfter(">  ECHO hello from xTalk", "<  hello from xTalk"), "ECHO sends the words back", drLast()
   drCheck drReach(2, 9), "(nine seconds into scene 2)", drText("sbChip")
   put drState() into tS
   drCheck drAfter(">  LED OFF", "<  OK LED OFF") and tS["led"] is 0 and drBg("sbLed") is kOff and drText("sbLedTag") is "LED off", \
         "LED OFF puts the lamp out", tS["led"] && drBg("sbLed")
   drCheck drReach(2, 10.5) and drAfter(">  LED?", "<  LED OFF"), "LED? is answered with how it is", drLast()
   drFits "scene 2"

   -- scene 3: signal lines
   drCheck drReach(3, 1.5), "(scene 3)", drText("sbChip")
   put drState() into tS
   drCheck tS["ring"] is true and drBg("sbRi") is kAccent and drLogHas("*  RING came on") and drBg("sbRing") is kAccent, \
         "RING comes on: the port says so with an event, and its lamp lights", tS["ring"] && drBg("sbRi")
   drShot "4-lines"
   drCheck drReach(3, 3), "(three seconds into scene 3)", drText("sbChip")
   put drState() into tS
   drCheck tS["ring"] is false and drBg("sbRi") is kOff and drLogHas("*  RING went off"), "and goes off", tS["ring"] && drBg("sbRi")
   drCheck drReach(3, 4.5), "(four and a half seconds in)", drText("sbChip")
   put drState() into tS
   drCheck tS["rts"] is false and drBg("sbRts") is kButton and drLogHas("*  RTS set off"), "RTS is set off, and its button goes dark", tS["rts"] && drBg("sbRts")
   drCheck drReach(3, 6), "(six seconds in)", drText("sbChip")
   put drState() into tS
   drCheck tS["rts"] is true and drBg("sbRts") is kAccent, "and on again", tS["rts"] && drBg("sbRts")
   drCheck drReach(3, 7.5), "(seven and a half seconds in)", drText("sbChip")
   put drState() into tS
   drCheck tS["dtr"] is false and drBg("sbDtr") is kButton and drLogHas("*  DTR set off"), "DTR is set off", tS["dtr"] && drBg("sbDtr")
   put tS["readings"] into tWas
   drStep 0.5
   put drState() into tS
   drCheck tS["readings"] > tWas, "the board reads on with DTR down", tS["readings"] && tWas
   drCheck drReach(3, 9), "(nine seconds in)", drText("sbChip")
   put drState() into tS
   drCheck tS["dtr"] is true and tS["rate"] is empty and tS["led"] is 0 and line 1 of drText("sbOver") is "THE BOARD IS STARTING" and drShown("sbOver"), \
         "DTR set on again restarts the board, as it does an Arduino: the window waits for it", tS["dtr"] && tS["rate"] && drText("sbOver")
   drCheck drReach(3, 11), "(eleven seconds in)", drText("sbChip")
   put drState() into tS
   drCheck drCount("<  READY serialxt simulated board") is 2 and tS["rate"] is 100 and tS["readingN"] < 30 and tS["readingN"] > 0, \
         "it says READY a second time and counts its readings from 1 again", drCount("<  READY") && tS["rate"] && tS["readingN"]
   drFits "scene 3"

   -- scene 4: the wrong speed
   drCheck drReach(4, 1.5), "(scene 4)", drText("sbChip")
   put drState() into tS
   drCheck tS["portBaud"] is 19200 and drLogHas("*  the port is set to 19200 baud") and tS["portShape"] begins with "19200 baud", \
         "the port is set to 19200 baud", tS["portBaud"] && tS["portShape"]
   drCheck drShown("sbOver") and line 1 of drText("sbOver") is "WRONG SPEED", "the window says what is wrong over the plot", drText("sbOver")
   drCheck not drShown("sbTrace1") and not drShown("sbTrace2") and tS["points1"] > 100, \
         "and puts the traces away while the words are up, keeping their readings", drShown("sbTrace1") && tS["points1"]
   drCheck drBg("sbBaud2") is kAccent and drBg("sbBaud1") is kButton and drText("sbPortShape") begins with "19200 baud", \
         "the speed button that is lit is the port's", drBg("sbBaud2") && drBg("sbBaud1") && drText("sbPortShape")
   put tS["readings"] into tWas
   put tS["framingErrors"] into tErrors
   drStep 3
   put drState() into tS
   drCheck tS["readings"] is tWas, "no reading can be read", tS["readings"] && tWas
   drCheck tS["framingErrors"] - tErrors > 500, "serialStatus counts a framing error for every byte", tS["framingErrors"] - tErrors && "in three seconds"
   drCheck drFg("sbErrors") is kBad and drText("sbErrors") begins with ("framing" && tS["framingErrors"]), "the count is shown, in red", drFg("sbErrors") && drText("sbErrors")
   drCheck drContrast(drFg("sbErrors"), drBg("sbErrors")) >= 4.5 and drBg("sbErrors") is drBg("sbStage"), "which reads against the stage", drContrast(drFg("sbErrors"), drBg("sbErrors"))
   drCheck drCount("*  framing errors:") is 1, "the monitor says it once for the whole run of them", drCount("*  framing errors:")
   drCheck drLast() begins with "<  " and not (drLast() begins with "<  n="), "and shows the rubbish that arrives", drLast()
   drFits "the wrong speed"
   drShot "5-wrong-speed"
   drCheck drReach(4, 8.5), "(eight and a half seconds into scene 4)", drText("sbChip")
   put drState() into tS
   drCheck tS["portBaud"] is 9600 and not drShown("sbOver") and drBg("sbBaud1") is kAccent and drBg("sbBaud2") is kButton, \
         "set back to 9600", tS["portBaud"] && drShown("sbOver")
   drCheck drShown("sbTrace1") and drShown("sbTrace2") and the number of lines of drPoints("sbTrace1") is tS["points1"], \
         "the traces are back with the words gone", drShown("sbTrace1") && tS["points1"]
   put tS["readings"] into tWas
   put tS["framingErrors"] into tErrors
   drStep 1
   put drState() into tS
   drCheck tS["readings"] > tWas and tS["framingErrors"] is tErrors, "the lines read true again, and the errors stop", tS["readings"] - tWas && tS["framingErrors"] - tErrors
   drFits "scene 4"

   -- scene 5: unplugged
   put tS["port"] into tPort
   put "the simulated device was unplugged" into tLostWhy
   if sMode is not "library" then
      put "the recording's board was unplugged" into tLostWhy
   end if
   drCheck drReach(5, 2), "(scene 5)", drText("sbChip")
   put drState() into tS
   drCheck tS["lost"] is true and tS["lostWhy"] is tLostWhy, "the board is pulled out, and the port gives its reason", tS["lost"] && tS["lostWhy"]
   drCheck drCount("!  the port is gone:") is 1 and drLogHas("!  the port is gone:" && tLostWhy), "it says so once, as a lost event", drCount("!  the port is gone:")
   drCheck drShown("sbOver") and line 1 of drText("sbOver") is "UNPLUGGED" and drText("sbOver") contains tLostWhy, "the window says so over the plot", drText("sbOver")
   drCheck drLabel("sbUnplug") is "Plug in" and drBg("sbUnplug") is kAccent, "the Unplug button now plugs it in", drLabel("sbUnplug") && drBg("sbUnplug")
   drCheck drBg("sbCts") is kOff and drBg("sbDsr") is kOff and drBg("sbDcd") is kOff and drBg("sbDtr") is kButton and drBg("sbRts") is kButton, \
         "every lamp and line is dark", drBg("sbCts") && drBg("sbDtr")
   drCheck drText("sbPortShape") is "gone", "and the board's label says gone", drText("sbPortShape")
   if sMode is "library" then
      drCheck serialIsOpen(tPort) and drStatusOf(tPort, "connected") is false, "the port is still open and no longer connected: the stack must close it", serialIsOpen(tPort) && drStatusOf(tPort, "connected")
      drCheck drFg("sbStatus") is kBad and drText("sbStatus") contains "sim:board:bench is gone", "the footer says it is gone, in red", drText("sbStatus")
      drCheck drContrast(drFg("sbStatus"), drBg("sbStatus")) >= 4.5, "which reads against the page", drContrast(drFg("sbStatus"), drBg("sbStatus"))
   end if
   put tS["bytesRead"] into tWas
   drStep 1
   put drState() into tS
   drCheck tS["bytesRead"] is tWas, "nothing more arrives", tS["bytesRead"] && tWas
   drFits "unplugged"
   drShot "6-unplugged"
   drCheck drReach(5, 6), "(six seconds into scene 5)", drText("sbChip")
   put drState() into tS
   drCheck tS["lost"] is false and tS["open"] is true and drLabel("sbUnplug") is "Unplug" and drBg("sbUnplug") is kButton, \
         "the stack closes the port and opens it again", tS["lost"] && tS["open"] && drLabel("sbUnplug")
   if sMode is "library" then
      drCheck tS["port"] is not tPort and not serialIsOpen(tPort) and serialIsOpen(tS["port"]), "the old handle is closed and a new one is open", tPort && tS["port"]
   end if
   drCheck drReach(5, 8.5), "(eight and a half seconds in)", drText("sbChip")
   put drState() into tS
   drCheck drCount("<  READY serialxt simulated board") is 3 and tS["rate"] is 100 and tS["readings"] > 0, \
         "and the board starts as if plugged back in", drCount("<  READY") && tS["rate"] && tS["readings"]
   drCheck drReach(1, 0.2), "after scene 5 the tour goes round to scene 1", drText("sbChip")
   put drState() into tS
   drCheck tS["tour"] is true and tS["trouble"] is empty, "still on tour, and no frame has thrown", tS["tour"] && tS["trouble"]
end drScenes

-- One count of serialStatus for a port
function drStatusOf pPort, pKey
   local tStatus
   put serialStatus(pPort) into tStatus
   return tStatus[pKey]
end drStatusOf

----------------------------------------------------------------
-- What a person does

command drHandsOn
   local tS, tWas, tCount, tI, tLit
   -- anything a person does stops the tour
   drClick "sbPing"
   put drState() into tS
   drCheck tS["tour"] is false and tS["scene"] is 0 and drLast() is ">  PING", "a click on PING stops the tour and sends PING", tS["tour"] && tS["scene"] && drLast()
   drStep 0.2
   put empty into tLit
   repeat with tI = 1 to 5
      if drBg("sbScene" & tI) is not kButton then
         put tI & space after tLit
      end if
   end repeat
   drCheck drText("sbChip") is "Hands on" and drLabel("sbTour") is "Play them all" and drBg("sbTour") is kButton and tLit is empty, \
         "the window says Hands on, and no scene is lit", drText("sbChip") && drLabel("sbTour") && tLit
   if sMode is "library" then
      drCheck drText("sbAbout") begins with "The port is yours.", "and says what a person can do", line 1 of drText("sbAbout")
   else
      drCheck drText("sbAbout") begins with "serialxt is not installed here, so no port can be opened: the board is a recording", \
            "and says that this is a recording, and why", line 1 of drText("sbAbout")
   end if
   drCheck drAfter(">  PING", "<  PONG"), "the board answers PONG", drLast()

   -- the lamp
   drClick "sbLedBtn"
   drStep 0.3
   put drState() into tS
   drCheck tS["led"] is 1 and drBg("sbLed") is kAccent and drLabel("sbLedBtn") is "LED off" and drAfter(">  LED ON", "<  OK LED ON"), \
         "LED on lights the lamp, and the button now offers LED off", tS["led"] && drLabel("sbLedBtn")
   drClick "sbLedBtn"
   drStep 0.3
   put drState() into tS
   drCheck tS["led"] is 0 and drBg("sbLed") is kOff and drLabel("sbLedBtn") is "LED on", "and LED off puts it out", tS["led"] && drLabel("sbLedBtn")

   -- faster and slower
   drClick "sbFast"
   drStep 0.3
   put drState() into tS
   drCheck tS["rate"] is 50 and drAfter(">  RATE 50", "<  OK RATE 50"), "Faster halves the wait between readings", tS["rate"]
   drClick "sbSlow"
   drStep 0.3
   drClick "sbSlow"
   drStep 0.3
   put drState() into tS
   drCheck tS["rate"] is 200 and drAfter(">  RATE 200", "<  OK RATE 200"), "Slower doubles it, twice", tS["rate"]
   drClick "sbFast"
   drStep 0.3
   drClick "sbId"
   drClick "sbHelp"
   drStep 0.4
   drCheck drAfter(">  ID", "<  ID serialxt simulated board 1") and drAfterStart(">  HELP", "<  COMMANDS PING, ID, LED ON"), "ID and HELP are answered", drLast()

   -- the two lines this end owns
   drClick "sbRts"
   drStep 0.05
   put drState() into tS
   drCheck tS["rts"] is false and drBg("sbRts") is kButton, "the RTS button sets RTS off", tS["rts"] && drBg("sbRts")
   drClick "sbRts"
   drStep 0.05
   put drState() into tS
   drCheck tS["rts"] is true and drBg("sbRts") is kAccent, "and on", tS["rts"] && drBg("sbRts")
   drClick "sbDtr"
   drStep 0.05
   put drState() into tS
   drCheck tS["dtr"] is false and drBg("sbDtr") is kButton, "the DTR button sets DTR off", tS["dtr"] && drBg("sbDtr")
   drClick "sbDtr"
   drStep 0.05
   put drState() into tS
   drCheck tS["dtr"] is true and tS["rate"] is empty and drShown("sbOver"), "and on, which restarts the board", tS["dtr"] && tS["rate"]
   drStep 1.6
   put drState() into tS
   drCheck tS["rate"] is 100, "which is asked for ten readings a second when it says READY", tS["rate"]

   -- the far end's line and the plug
   drClick "sbRing"
   drStep 0.05
   put drState() into tS
   drCheck tS["ring"] is true and drBg("sbRi") is kAccent and drBg("sbRing") is kAccent, "Ring moves the simulated port's RING line, and its lamp lights", tS["ring"] && drBg("sbRi")
   drClick "sbRing"
   drStep 0.05
   put drState() into tS
   drCheck tS["ring"] is false and drBg("sbRi") is kOff and drBg("sbRing") is kButton, "and back", tS["ring"] && drBg("sbRi")
   drClick "sbUnplug"
   put drState() into tS
   drCheck tS["lost"] is true, "Unplug takes the board away at once", tS["lost"]
   drStep 0.05
   drCheck drLabel("sbUnplug") is "Plug in", "and offers Plug in", drLabel("sbUnplug")
   drType "PING"
   put drState() into tS
   drCheck drAfterStart("!  the port is gone:" && tS["lostWhy"], "!  not sent: the port is gone"), \
         "a line sent to a port that is gone is refused, in the port's own words", line -3 to -1 of tS["log"]
   drClick "sbUnplug"
   put drState() into tS
   drCheck tS["lost"] is false and tS["open"] is true, "Plug in opens it again", tS["lost"] && tS["open"]
   drStep 1.6
   put drState() into tS
   drCheck tS["rate"] is 100 and tS["readings"] > 0, "and the board is back", tS["rate"] && tS["readings"]

   -- a typed line
   drType "ECHO typed by hand"
   drCheck drLast() is ">  ECHO typed by hand" and drText("sbEntry") is empty, "Return in the line under the monitor sends it and empties it", drLast() && drText("sbEntry")
   drStep 0.3
   drCheck drAfter(">  ECHO typed by hand", "<  typed by hand"), "and the board's answer comes back", drLast()
   -- readings every 10 milliseconds would be 200 in two seconds, and 9600
   -- baud carries 58 of them: the board, simulated or recorded, sends those
   drType "RATE 10"
   drStep 0.3
   put drState() into tS
   put tS["readings"] into tWas
   drStep 2
   put drState() into tS
   drCheck tS["rate"] is 10 and tS["readings"] - tWas > 50 and tS["readings"] - tWas < 66, \
         "asked for readings faster than its line carries them, the board sends as many as it can", tS["rate"] && tS["readings"] - tWas
   drType "RATE 100"
   drStep 0.3
   put drState() into tS
   drCheck tS["rate"] is 100 and drAfter(">  RATE 100", "<  OK RATE 100"), "and hears at once that it may slow down", tS["rate"] && drLast()
   set the text of field "sbEntry" of card 1 of stack kStack to "PING"
   drClick "sbSendBtn"
   drCheck drLast() is ">  PING" and drText("sbEntry") is empty, "the Send button sends it too", drLast()
   drStep 0.2
   put the number of lines of drLog() into tCount
   put drState() into tS
   put tS["linesOut"] into tWas
   drClick "sbSendBtn"
   put drState() into tS
   drCheck tS["linesOut"] is tWas and the number of lines of drLog() is tCount, "an empty line is not sent", tS["linesOut"] && tWas

   -- the speed buttons
   put tS["framingErrors"] into tWas
   drClick "sbBaud4"
   drStep 1
   put drState() into tS
   drCheck tS["portBaud"] is 115200 and tS["baud"] is 115200 and drBg("sbBaud4") is kAccent and drBg("sbBaud1") is kButton, \
         "a speed button sets the open port's speed", tS["portBaud"] && drBg("sbBaud4")
   drCheck tS["framingErrors"] > tWas and line 1 of drText("sbOver") is "WRONG SPEED" and drShown("sbOver"), \
         "which is the wrong one for the board, and the window says so", tS["framingErrors"] && drText("sbOver")
   -- the longest speed and shape the window ever writes
   drFits "the fastest speed"
   drClick "sbLedBtn"
   drStep 0.4
   put drState() into tS
   drCheck drLogHas(">  LED ON") and tS["led"] is 0 and drBg("sbLed") is kOff and drLabel("sbLedBtn") is "LED on", \
         "LED on asked at the wrong speed is sent and not heard, and the lamp stays out: it is lit by what the board says, never by what it was asked", tS["led"] && drBg("sbLed") && drLabel("sbLedBtn")
   drClick "sbBaud1"
   put drState() into tS
   put tS["readings"] into tWas
   drStep 0.6
   put drState() into tS
   drCheck tS["portBaud"] is 9600 and tS["readings"] > tWas and not drShown("sbOver"), "9600 puts it right", tS["portBaud"] && tS["readings"] - tWas
   -- a board told to stop reading: nothing new will be drawn, so the
   -- traces must come back by themselves when the words go
   drType "RATE 0"
   drStep 0.3
   put drState() into tS
   put tS["readings"] into tWas
   drCheck drAfter(">  RATE 0", "<  OK RATE 0") and tS["rate"] is 0, "RATE 0, typed, stops the readings", tS["rate"]
   drClick "sbBaud2"
   drStep 0.3
   drCheck drShown("sbOver") and not drShown("sbTrace1") and not drShown("sbTrace2"), "(the wrong speed again: the words are up and the traces away)", drShown("sbOver") && drShown("sbTrace1")
   drClick "sbBaud1"
   drStep 0.3
   put drState() into tS
   drCheck tS["readings"] is tWas and not drShown("sbOver") and drShown("sbTrace1") and drShown("sbTrace2"), \
         "with no new reading to draw, its traces still come back when the words go", tS["readings"] - tWas && drShown("sbOver") && drShown("sbTrace1")
   drClick "sbFast"
   drStep 0.3
   put drState() into tS
   drCheck tS["rate"] is 50 and tS["readings"] > tWas, "Faster starts a stopped board reading again", tS["rate"] && tS["readings"] - tWas
   drClick "sbSlow"
   drStep 0.3
   -- two quick clicks: the second comes as mouseDoubleUp
   drClick "sbSlow"
   drStep 0.2
   dispatch "mouseDoubleUp" to button "sbSlow" of card 1 of stack kStack with 1
   drStep 0.3
   put drState() into tS
   drCheck tS["rate"] is 400, "the second of two quick clicks on Slower slows it again", tS["rate"]
   drClick "sbFast"
   drStep 0.2
   dispatch "mouseDoubleUp" to button "sbFast" of card 1 of stack kStack with 1
   drStep 0.3
   put drState() into tS
   drCheck tS["rate"] is 100, "and of two on Faster speeds it again", tS["rate"]
   drCheck tS["trouble"] is empty, "and no frame has thrown", tS["trouble"]
   drFits "hands on"
   drShot "7-hands-on"
end drHandsOn

-- The loopback plug, chosen from the list of ports: what a window does with
-- lines that are not the simulated board's. (With serialxt only: the
-- recording has one row.)
command drLoopback
   local tS, tRow, tPort, tName, tMissing, tWas, tShown
   put drState() into tS
   set the wholeMatches to true
   put lineOffset(kLoop, tS["portList"]) into tRow
   drCheck line 1 of tS["portList"] is kBoard and tRow > 1 and tRow is the number of lines of tS["portList"], \
         "the list of ports: the simulated board first, the loopback plug last", tS["portList"]
   put empty into tMissing
   put 0 into tShown
   repeat for each line tName in serialPorts()
      if tName is empty then
         next repeat
      end if
      add 1 to tShown
      if tShown <= 4 and tName is not among the lines of tS["portList"] then
         put tName & space after tMissing
      end if
   end repeat
   drCheck tMissing is empty, "with this machine's own ports between them (" & tShown && "here; listed, and none opened)", tMissing
   drCheck the number of lines of drText("sbPorts") is the number of lines of tS["portList"] and the number of lines of drText("sbPorts") <= 6, \
         "a row for each, six at most", the number of lines of drText("sbPorts")
   drCheck the hilitedLine of field "sbPorts" of card 1 of stack kStack is 1, "the open port's row is the chosen one", the hilitedLine of field "sbPorts" of card 1 of stack kStack
   put tS["port"] into tPort

   drPick tRow
   drStep 0.1
   put drState() into tS
   drCheck tS["portName"] is kLoop and tS["open"] is true and tS["portSim"] is true and not serialIsOpen(tPort), \
         "a click on the loopback plug's row closes the board and opens the plug", tS["portName"] && tS["open"] && serialIsOpen(tPort)
   drCheck serialOpenCount() is 2, "(two ports open: the drive's and the window's)", serialOpenPorts()
   drCheck tS["points1"] is 0 and drText("sbSeries1") is empty and not drShown("sbTrace1"), "the plot starts again for another device", tS["points1"] && drText("sbSeries1")
   drCheck drText("sbPortName") is kLoop and the hilitedLine of field "sbPorts" of card 1 of stack kStack is tRow and not drShown("sbOver"), \
         "its name is under the board and its row is chosen", drText("sbPortName")
   drCheck drText("sbStatus") contains "sim:loopback:bench is open at 9600 baud. Nothing is plugged in: this port is simulated.", "the footer says what is open", drText("sbStatus")

   drType "12 34"
   drStep 0.3
   put drState() into tS
   drCheck drAfter(">  12 34", "<  12 34"), "what is sent comes back", drLast()
   drCheck tS["name1"] is "first" and tS["value1"] is 12 and tS["name2"] is "second" and tS["value2"] is 34, \
         "a line of bare numbers is a reading: the first two are drawn", tS["name1"] && tS["value1"] && tS["name2"] && tS["value2"]
   drCheck drText("sbSeries1") begins with "first 12" and drText("sbSeries2") begins with "second 34", "and named in the plot's captions", drText("sbSeries1") && drText("sbSeries2")
   drType "temp: 21.5, light: 300"
   drStep 0.3
   put drState() into tS
   drCheck tS["name1"] is "temp" and tS["value1"] is 21.5 and tS["name2"] is "light" and tS["value2"] is 300 and tS["points1"] is 1, \
         "numbers with names are drawn under their names, and a line of another shape starts the plot again", tS["name1"] && tS["value1"] && tS["name2"] && tS["value2"] && tS["points1"]
   put tS["readings"] into tWas
   drType "OK RATE 100"
   drStep 0.3
   put drState() into tS
   drCheck drAfter(">  OK RATE 100", "<  OK RATE 100") and tS["readings"] is tWas and tS["rate"] is empty, \
         "a line with a word in it is words, not a reading, and only the simulated board's words are acted on", tS["readings"] && tWas && tS["rate"]
   drType "1e9 0x1F"
   drStep 0.3
   put drState() into tS
   drCheck tS["readings"] is tWas, "nor is one the engine alone would read as numbers (1e9, 0x1F)", tS["readings"] && tWas
   drType "-3 4.25"
   drStep 0.3
   put drState() into tS
   drCheck tS["readings"] is tWas + 1 and tS["value1"] is -3 and tS["value2"] is 4.25, "a sign and a fraction are", tS["value1"] && tS["value2"]
   put tS["linesOut"] into tWas
   drType "READY"
   drStep 0.5
   put drState() into tS
   drCheck drAfter(">  READY", "<  READY") and tS["linesOut"] is tWas + 1, \
         "READY from a port that is not the simulated board is answered with nothing: such a port is sent only what a person asks", tS["linesOut"] && tWas
   drClick "sbBaud2"
   drType "still clean"
   drStep 0.3
   put drState() into tS
   drCheck tS["portBaud"] is 19200 and drAfter(">  still clean", "<  still clean") and not drShown("sbOver"), \
         "the plug sends back what it is sent at any speed", tS["portBaud"] && drLast()
   drClick "sbRing"
   drStep 0.05
   put drState() into tS
   drCheck tS["ring"] is true and drBg("sbRi") is kAccent, "its RING line can be moved too", tS["ring"]
   drClick "sbRing"
   drFits "the loopback plug"
   drShot "8-loopback"

   put tS["port"] into tPort
   drPick 1
   drStep 0.1
   put drState() into tS
   drCheck tS["portName"] is kBoard and tS["portBaud"] is 9600 and tS["baud"] is 9600 and drBg("sbBaud1") is kAccent and not serialIsOpen(tPort), \
         "a click on the board's row opens the board again, at its own 9600 whatever speed was chosen", tS["portName"] && tS["portBaud"] && tS["baud"]
   drStep 1.6
   put drState() into tS
   drCheck tS["rate"] is 100 and tS["name1"] is "temp", "and it reads again", tS["rate"] && tS["name1"]
end drLoopback

-- A scene from its button, and the board put right for it
command drByHand
   local tS, tRow
   drClick "sbScene4"
   put drState() into tS
   drCheck tS["tour"] is false and tS["scene"] is 4 and drBg("sbScene4") is kAccent and drLabel("sbTour") is "Play them all", \
         "a scene's button plays that scene, off the tour", tS["tour"] && tS["scene"]
   drCheck drReach(4, 2), "(two seconds into it)", drText("sbChip")
   put drState() into tS
   drCheck drText("sbChip") is "Scene 4: Wrong speed" and tS["portBaud"] is 19200, "it plays", drText("sbChip") && tS["portBaud"]
   drCheck drReachIdle(), "(to its end)", drText("sbChip")
   put drState() into tS
   drCheck drText("sbChip") is "Hands on" and tS["portBaud"] is 9600 and drBg("sbScene4") is kButton, "once, and hands the port back as it found it", drText("sbChip") && tS["portBaud"]

   -- a board left unplugged
   drClick "sbUnplug"
   drClick "sbScene2"
   put drState() into tS
   drCheck tS["lost"] is false and tS["open"] is true and tS["scene"] is 2 and tS["hold"] is true and tS["sceneTime"] is 0, \
         "a scene begun on an unplugged board opens it afresh, and waits for it to start", tS["lost"] && tS["open"] && tS["hold"]
   drCheck drReach(2, 1.5) and drAfter(">  PING", "<  PONG"), "so its first command is answered", drLast()

   -- a board left at the wrong speed
   drClick "sbBaud3"
   drStep 0.3
   drClick "sbScene1"
   put drState() into tS
   drCheck tS["portBaud"] is 9600 and tS["scene"] is 1 and tS["hold"] is true, "one begun at the wrong speed opens it afresh at 9600", tS["portBaud"] && tS["hold"]
   drCheck drReach(1, 0.5), "(and plays)", drText("sbChip")

   -- a board left reading slowly, or with RTS down and RING on, is put right where it stands
   drClick "sbSlow"
   drStep 0.3
   drClick "sbRts"
   drClick "sbRing"
   drStep 0.1
   put drState() into tS
   drCheck tS["rate"] is 200 and tS["rts"] is false and tS["ring"] is true, "(left reading slowly, RTS down, RING on)", tS["rate"] && tS["rts"] && tS["ring"]
   drClick "sbScene3"
   drStep 0.3
   put drState() into tS
   drCheck tS["rate"] is 100 and tS["rts"] is true and tS["ring"] is false and tS["scene"] is 3 and drCount("*  opened sim:board:bench") > 0, \
         "one begun on a board that only needs its rate and lines put right does that, without opening it again", tS["rate"] && tS["rts"] && tS["ring"]

   -- the last scene from its button: it must not leave the board unplugged
   drClick "sbScene5"
   drCheck drReach(5, 2), "(scene 5 from its button)", drText("sbChip")
   put drState() into tS
   drCheck tS["lost"] is true and tS["tour"] is false, "scene 5 from its button pulls the board out", tS["lost"] && tS["tour"]
   drCheck drReachIdle(), "(to its end)", drText("sbChip")
   put drState() into tS
   drCheck tS["lost"] is false and tS["open"] is true and drLabel("sbUnplug") is "Unplug" and drText("sbChip") is "Hands on" and tS["readings"] > 0, \
         "and ends with it plugged in and reading", tS["lost"] && tS["open"] && tS["readings"]

   if sMode is "library" then
      -- another port open
      put drState() into tS
      set the wholeMatches to true
      put lineOffset(kLoop, tS["portList"]) into tRow
      drPick tRow
      drClick "sbScene1"
      put drState() into tS
      drCheck tS["portName"] is kBoard and tS["scene"] is 1 and the hilitedLine of field "sbPorts" of card 1 of stack kStack is 1, \
            "a scene begun with another port open opens the board: the scenes are the simulated board's", tS["portName"]
   end if

   -- the tour again
   drClick "sbTour"
   put drState() into tS
   drCheck tS["tour"] is true and tS["scene"] is 1 and drLabel("sbTour") is "Stop the tour" and drBg("sbTour") is kAccent, "Play them all starts the tour at scene 1", tS["tour"] && tS["scene"]
   drClick "sbTour"
   put drState() into tS
   drCheck tS["tour"] is false and tS["scene"] is 0 and drLabel("sbTour") is "Play them all", "and Stop the tour stops it", tS["tour"] && tS["scene"]
end drByHand

command drPause
   local tS, tWas, tBytes
   drStep 1.6
   drClick "sbPause"
   drStep 0.05
   put drState() into tS
   drCheck tS["paused"] is true and drLabel("sbPause") is "Resume" and drBg("sbPause") is kAccent and drText("sbChip") begins with "Paused", \
         "Pause says Paused and offers Resume", tS["paused"] && drLabel("sbPause") && drText("sbChip")
   put tS["readings"] into tWas
   put tS["bytesRead"] into tBytes
   drStep 1
   put drState() into tS
   drCheck tS["readings"] is tWas and tS["bytesRead"] is tBytes, "it holds the picture still, and the simulated board with it: not a byte arrives", tS["readings"] - tWas && tS["bytesRead"] - tBytes
   drClick "sbPause"
   drStep 1
   put drState() into tS
   drCheck tS["paused"] is false and tS["readings"] > tWas and drLabel("sbPause") is "Pause", "Resume lets it run on", tS["readings"] - tWas
end drPause

----------------------------------------------------------------
-- The window's look

-- What each scene shows, and the words before any, each put in the box as
-- a scene puts it and measured: none may run below it. Where one does, the
-- lines it was broken into are told too: on 2026-12-26 one run of ten on
-- LiveCode Community 9.6.3's engine (Windows 11, -ui) measured scenes 1 to 5
-- three to seven times too tall in the engine's own font, and told no more.
command drAboutsFit
   local tWas, tWasFont, tFont, tScene, tBox, tRect, tOver, tBroken
   put drText("sbAbout") into tWas
   put the textFont of stack kStack into tWasFont
   put the rect of field "sbAbout" of card 1 of stack kStack into tRect
   put empty into tOver
   repeat for each item tFont in (tWasFont & comma & kWideFont)
      set the textFont of stack kStack to tFont
      repeat with tScene = 0 to 5
         set the text of field "sbAbout" of card 1 of stack kStack to value("sbAbout(" & tScene & ")", stack kStack)
         put the formattedRect of line 1 to -1 of field "sbAbout" of card 1 of stack kStack into tBox
         if item 4 of tBox > item 4 of tRect or item 2 of tBox < item 2 of tRect then
            put the formattedText of field "sbAbout" of card 1 of stack kStack into tBroken
            replace return with "/" in tBroken
            put "scene" && tScene && tFont & ": its lines" && item 2 of tBox & "-" & item 4 of tBox & ", the box" && item 2 of tRect & "-" & item 4 of tRect & ", broken as" && tBroken & "; " after tOver
         end if
      end repeat
   end repeat
   set the textFont of stack kStack to tWasFont
   set the text of field "sbAbout" of card 1 of stack kStack to tWas
   drCheck tOver is empty, "what each scene shows, and the words when none plays, fit the box under WHAT THIS SHOWS", tOver
end drAboutsFit

-- The colour behind control number pNumber: the topmost shown, filled
-- graphic under its middle, of those drawn before it
function drUnder pNumber
   local tLoc, tI, tC
   put the loc of control pNumber of card 1 of stack kStack into tLoc
   repeat with tI = pNumber - 1 down to 1
      put the long id of control tI of card 1 of stack kStack into tC
      if word 1 of tC is "graphic" and the visible of tC and the opaque of tC and tLoc is within the rect of tC then
         return the backgroundColor of tC
      end if
   end repeat
   return the backgroundColor of card 1 of stack kStack
end drUnder

-- WCAG's relative luminance of "r,g,b"
function drLuminance pRGB
   local tSum, tI, tC
   put 0 into tSum
   repeat with tI = 1 to 3
      put item tI of pRGB / 255 into tC
      if tC <= 0.03928 then
         put tC / 12.92 into tC
      else
         -- the power in a statement of its own (engine note 1.9)
         put (tC + 0.055) / 1.055 into tC
         put tC ^ 2.4 into tC
      end if
      add tC * item tI of "0.2126,0.7152,0.0722" to tSum
   end repeat
   return tSum
end drLuminance

function drContrast pA, pB
   local tA, tB
   put drLuminance(pA) into tA
   put drLuminance(pB) into tB
   return (max(tA, tB) + 0.05) / (min(tA, tB) + 0.05)
end drContrast

command drLook
   local tI, tC, tType, tName, tRect, tOutside, tBare, tBars, tBoxes, tKeys, tWrong
   local tFg, tBg, tRatio, tWorst, tWorstAt, tCount, tWas
   put empty into tOutside
   put empty into tBare
   put empty into tBars
   put empty into tBoxes
   put empty into tKeys
   put empty into tWrong
   put 99 into tWorst
   put 0 into tCount
   repeat with tI = 1 to the number of controls of card 1 of stack kStack
      put the long id of control tI of card 1 of stack kStack into tC
      put word 1 of tC into tType
      put the short name of tC into tName
      put the rect of tC into tRect
      if item 1 of tRect < 0 or item 2 of tRect < 0 or item 3 of tRect > kW or item 4 of tRect > kH then
         put tName & space after tOutside
      end if
      if not (tName begins with "sb") then
         put tName & "(name) " after tWrong
      end if
      put empty into tFg
      put empty into tBg
      switch tType
         case "field"
            if the foregroundColor of tC is empty or the backgroundColor of tC is empty then
               put tName & space after tBare
            end if
            if the vScrollbar of tC or the hScrollbar of tC then
               put tName & space after tBars
            end if
            if the listBehavior of tC and the hiliteColor of tC is empty then
               put tName & "(hilite) " after tBare
            end if
            if the lockText of tC is false and the hiliteColor of tC is empty then
               put tName & "(selection) " after tBare
            end if
            if the text of tC is not empty then
               put the foregroundColor of tC into tFg
               put the backgroundColor of tC into tBg
               -- a see-through label names the colour it sits on: it must
               -- be the colour that is really behind it
               if not the opaque of tC and tBg is not drUnder(tI) then
                  put tName & "(names" && tBg & ", sits on" && drUnder(tI) & ") " after tWrong
               end if
            end if
            break
         case "button"
            if the foregroundColor of tC is empty or the backgroundColor of tC is empty or the hiliteColor of tC is empty then
               put tName & space after tBare
            end if
            if the style of tC is among the items of "checkbox,radioButton,menu" then
               put tName & space after tBoxes
            end if
            if the traversalOn of tC then
               put tName & space after tKeys
            end if
            if not the opaque of tC then
               put tName & "(see-through) " after tWrong
            end if
            put the foregroundColor of tC into tFg
            put the backgroundColor of tC into tBg
            break
      end switch
      if tFg is not empty and tBg is not empty then
         add 1 to tCount
         put drContrast(tFg, tBg) into tRatio
         if tRatio < tWorst then
            put tRatio into tWorst
            put tName && tFg && "on" && tBg into tWorstAt
         end if
      end if
   end repeat
   drCheck tOutside is empty, "every control is inside the window", tOutside
   drCheck tBare is empty, "every field and button sets its own colours (a list its chosen line's, the typed line its selection's), so a dark system theme changes none", tBare
   drCheck tWrong is empty, "every see-through label names the colour it really sits on, and every button is filled", tWrong
   drCheck tCount > 40 and tWorst >= 4.5, "every word on it reads at 4.5 to 1 or better against what is behind it (" & tCount && "checked)", \
         format("%.2f", tWorst) && tWorstAt
   drCheck drContrast(kOff, drBg("sbStage")) < drContrast(kGood, drBg("sbStage")) and drContrast(kAccent, "24,74,66") > 3, \
         "a lit lamp stands out from an unlit one, on the stage and on the board", drContrast(kAccent, "24,74,66")
   drCheck tBars is empty, "no box draws the engine's own scroll bar, which is light on a dark system whatever the box's colours", tBars
   drCheck tBoxes is empty, "no control is a tick box, a radio button or a menu, which the system draws in its own colours", tBoxes
   drCheck tKeys is empty, "no button takes the keyboard, so the space bar presses nothing (engine note 5.21)", tKeys
   drCheck the traversalOn of field "sbEntry" of card 1 of stack kStack and not the lockText of field "sbEntry" of card 1 of stack kStack, \
         "the line under the monitor is the one place that is typed into", the lockText of field "sbEntry" of card 1 of stack kStack
   drAboutsFit
   drFits "the end"
   drCheck sUnfit is empty and sFitLooks >= 6, "every box showed all its words, each of the" && sFitLooks && "times the drive looked, in" && drFonts(), sUnfit
   put the number of controls of card 1 of stack kStack into tWas
   send "preOpenStack" to stack kStack
   drCheck the number of controls of card 1 of stack kStack is tWas and tWas > 60, "opening it again builds nothing twice", tWas && the number of controls of card 1 of stack kStack
   drStep 0.1
   drCheck drLabel("sbTour") is not empty and drText("sbStatus") is not empty, "and the next frame fills what was built", drText("sbStatus")
end drLook

----------------------------------------------------------------
-- With serialxt

command drLibraryRun
   local tS
   set the revLibraryMapping["serialxt"] to $SB_LIBRARY
   load extension from file $SB_LCM
   drCheck the result is empty, "serialxt loads", the result
   drCheck serialABIVersion() is 1, "its native library answers, ABI 1", serialLibraryVersion()
   -- as another stack would leave things: a port of its own open before
   -- the window is, which the window must leave alone
   put serialOpen(kMine, 9600) into sMine
   drCheck sMine > 0 and serialOpenCount() is 1, "the drive opens a port of its own first, as another stack would", serialLastError()
   drOpen
   put drState() into tS
   drCheck tS["have"] is true and tS["ghost"] is false and tS["open"] is true and tS["port"] > 0 and tS["portName"] is kBoard, \
         "the window finds serialxt and opens the simulated board", tS["have"] && tS["ghost"] && tS["portName"] && tS["openWhy"]
   drCheck serialOpenCount() is 2 and serialIsOpen(sMine), "beside the drive's port, which stays open", serialOpenPorts()
   drCheck drText("sbStatus") is (serialLibraryVersion() & ". sim:board:bench is open at 9600 baud. Nothing is plugged in: this port is simulated."), \
         "the footer names the library, the port, its speed, and that nothing is plugged in", drText("sbStatus")
   drCheck drText("sbPortName") is kBoard and drText("sbPortShape") is "9600 baud, 8 bits, no parity, 1 stop bit", \
         "under the board: the port's name, and its speed and shape as serialSettings gives them", drText("sbPortName") && drText("sbPortShape")
   drOpening
   drScenes
   drHandsOn
   drLoopback
   drByHand
   drPause
   drBoardAndRecording
   drEveryButton
   drLook
   drRealTimeAgain
   drReapplied
   drClosing
end drLibraryRun

-- The recording's readings are the simulated board's: a board of the
-- drive's own, stepped a second at a time, against sbGhostLine for the same
-- moments, over more than one whole wave of each number
command drBoardAndRecording
   local tPort, tI, tLine, tWant, tWrong, tGot
   put serialOpen(kCheckBoard, 9600) into tPort
   drCheck tPort > 0, "(the drive opens a simulated board of its own)", serialLastError()
   get serialSimStep(tPort, 1100)
   put serialReadLine(tPort) into tLine
   drCheck tLine is "READY serialxt simulated board", "(which says READY a second after it is opened)", tLine
   get serialSimStep(tPort, 900)
   put empty into tWrong
   put 0 into tGot
   repeat with tI = 1 to 70
      get serialSimStep(tPort, 1000)
      put serialReadLine(tPort) into tLine
      put value("sbGhostLine(" & (tI + 1) & comma & tI & ",0)", stack kStack) into tWant
      if tLine is not empty then
         add 1 to tGot
      end if
      if ("t" & tLine) is not ("t" & tWant) then
         put tI & ": the board [" & tLine & "] the recording [" & tWant & "]; " after tWrong
      end if
   end repeat
   drCheck tGot is 70 and tWrong is empty, "the recording's readings are the simulated board's, number for number, over seventy seconds", char 1 to 300 of tWrong
   serialClose tPort
end drBoardAndRecording

command drRealTimeAgain
   local tS, tFrames, tWas, tTurns
   drClick "sbTour"
   drCall "sbTestEnd"
   put drState() into tS
   put tS["frames"] into tFrames
   put tS["readings"] into tWas
   put drTurns(1500) into tTurns
   put drState() into tS
   drCheck tS["running"] is true and tS["frames"] - tFrames >= 0.6 * tTurns and tS["readings"] > tWas and tS["trouble"] is empty, \
         "back on the engine's own clock the window runs on", tS["frames"] - tFrames && "frames in" && tTurns && "waits of 50 ms, and" && tS["readings"] - tWas && "readings"
end drRealTimeAgain

-- The script applied again while its port is open, as a person editing it
-- does: the new script knows nothing of the old one's handle, and the port
-- would refuse a second open
command drReapplied
   local tS, tWas
   put drState() into tS
   put tS["port"] into tWas
   set the script of stack kStack to textDecode(URL ("binfile:" & $SB_DEMO), "UTF-8")
   drCheck serialIsOpen(tWas) and serialOpenCount() is 2, "(the script applied again: its old port is still open, and forgotten)", serialOpenPorts()
   close stack kStack
   go stack kStack
   put drState() into tS
   drCheck tS["open"] is true and tS["port"] is not tWas and not serialIsOpen(tWas) and serialOpenCount() is 2 and tS["openWhy"] is empty, \
         "opened again, the window closes the port it left behind and opens the board", tS["open"] && tS["openWhy"] && serialOpenPorts()
   wait 2500 milliseconds with messages
   put drState() into tS
   drCheck tS["readings"] > 0 and tS["trouble"] is empty and tS["running"] is true, "and it plays", tS["readings"] && tS["trouble"]
end drReapplied

command drClosing
   local tS, tFrames
   -- closed with messages locked, as a script may close it: no closeStack
   -- is sent, and a closed stack stays in memory with its timer running
   put drState() into tS
   lock messages
   close stack kStack
   unlock messages
   drCheck serialIsOpen(tS["port"]) and the mode of stack kStack is 0, "(closed with messages locked: no closeStack is sent, and its port is still open)", serialOpenPorts()
   wait 400 milliseconds with messages
   drCheck not serialIsOpen(tS["port"]) and serialOpenCount() is 1 and drFramesPending() is 0, \
         "its own loop sees that the window is closed, closes its port and stops", serialOpenPorts() && drFramesPending()
   -- opened again, and closed as a person closes it
   go stack kStack
   wait 300 milliseconds with messages
   put drState() into tS
   drCheck tS["open"] is true and tS["running"] is true and serialOpenCount() is 2, "(opened once more)", serialOpenPorts()
   close stack kStack
   drCheck not serialIsOpen(tS["port"]) and serialOpenCount() is 1 and serialIsOpen(sMine), \
         "closing the window closes its port at once, and no other", serialOpenPorts()
   wait 300 milliseconds with messages
   put drState() into tS
   put tS["frames"] into tFrames
   wait 300 milliseconds with messages
   put drState() into tS
   drCheck tS["running"] is not true and tS["frames"] is tFrames and drFramesPending() is 0, "and stops its clock", tS["running"] && drFramesPending()
   get serialWriteText(sMine, "still here" & numToChar(10))
   get serialSimStep(sMine, 100)
   drCheck serialReadLine(sMine) is "still here", "the drive's own port still works", serialLastError()
   serialClose sMine
   drCheck serialOpenCount() is 0, "and with it closed, none is open", serialOpenPorts()
end drClosing

----------------------------------------------------------------
-- With no serialxt: the recording

command drRecordingRun
   local tS, tWas, tLines
   if "org.openxtalk.library.serialxt" is among the lines of the loadedExtensions then
      drCheck false, "this engine has no serialxt", "it is loaded: run the drive with SB_LCM to drive it"
      exit drRecordingRun
   end if
   drOpen
   put drState() into tS
   drCheck tS["have"] is false and tS["ghost"] is true and tS["whyNot"] is "serialxt is not installed in this OXT.", \
         "with no serialxt the window says so", tS["have"] && tS["ghost"] && tS["whyNot"]
   drCheck drText("sbStatus") is "A recording plays, and no port is open: serialxt is not installed in this OXT." and drFg("sbStatus") is kAccent, \
         "in its footer, in the accent colour: a recording plays, and no port is open", drText("sbStatus")
   drCheck drContrast(drFg("sbStatus"), drBg("sbStatus")) >= 4.5, "which reads against the page", drContrast(drFg("sbStatus"), drBg("sbStatus"))
   drCheck drLogHas("!  serialxt is not installed in this OXT."), "and in its monitor", line 1 to 3 of drLog()
   drCheck drText("sbPortName") is "a recording" and drText("sbPorts") is "the simulated board (a recording)" \
         and drText("sbPortsKey") is "install serialxt to list real ports", \
         "under the board and in the list of ports it says a recording, and what would list real ports", drText("sbPortName") && drText("sbPorts") && drText("sbPortsKey")
   drOpening
   drScenes
   drHandsOn
   drByHand
   drPause
   -- the list has one row, and a click on it opens nothing
   put drState() into tS
   put tS["readings"] into tWas
   put the number of lines of tS["log"] into tLines
   drPick 1
   put drState() into tS
   drCheck tS["ghost"] is true and tS["open"] is true and tS["trouble"] is empty and tS["readings"] is tWas and tWas > 0 \
         and the number of lines of tS["log"] is tLines and the hilitedLine of field "sbPorts" of card 1 of stack kStack is 1, \
         "a click in the list of ports opens nothing and changes nothing: there is no port to open", tS["open"] && tS["readings"] && tWas && tS["trouble"]
   drEveryButton
   drLook
   drCall "sbTestEnd"
   wait 600 milliseconds with messages
   put drState() into tS
   drCheck tS["running"] is true and tS["trouble"] is empty, "back on the engine's own clock the recording plays on", tS["running"] && tS["trouble"]
   close stack kStack
   wait 300 milliseconds with messages
   put drState() into tS
   drCheck tS["running"] is not true and tS["open"] is false and drFramesPending() is 0, "closing the window stops it", tS["running"] && tS["open"] && drFramesPending()
end drRecordingRun

----------------------------------------------------------------
-- The binding loaded, its native library missing

command drBrokenRun
   local tS
   set the revLibraryMapping["serialxt"] to "/nowhere/at/all/serialxt"
   load extension from file $SB_LCM
   drCheck the result is empty and "org.openxtalk.library.serialxt" is among the lines of the loadedExtensions, "the binding loads", the result
   drOpen
   put drState() into tS
   drCheck tS["have"] is false and tS["ghost"] is true and tS["whyNot"] begins with "serialxt is loaded, but its native library did not load: unable to load foreign library", \
         "with the binding loaded and its native library missing, the window says which of the two it is", tS["whyNot"]
   drCheck drText("sbStatus") is "A recording plays, and no port is open: serialxt is loaded, but its native library did not load (the monitor said why as the window opened).", \
         "its footer says so in a line that fits", drText("sbStatus")
   drCheck drLogHas("!  serialxt is loaded, but its native library did not load: unable to") or drCount("!  serialxt is loaded, but its native library did not load:") > 0, \
         "and its monitor gives the engine's own reason, on as many lines as it needs", line 1 to 5 of drLog()
   drFits "the library missing"
   drCall "sbTestBegin"
   drCheck drReach(1, 2), "the recording plays", drText("sbChip")
   put drState() into tS
   drCheck tS["readings"] > 10 and tS["trouble"] is empty, "and its readings are drawn", tS["readings"] && tS["trouble"]
   drFits "the library missing, playing"
   drCheck sUnfit is empty, "every box showed all its words, in" && drFonts(), sUnfit
   close stack kStack
end drBrokenRun

----------------------------------------------------------------
-- On a screen: the engine's own pointer and keys

-- A click that is a message (drClick) reaches its control whatever lies
-- over it and moves no focus. Here the pointer presses and lets go where a
-- control is drawn, and keys go where the engine sends a person's.
command drScreenRun
   local tS, tI, tName, tWrong, tWas, tOut
   drCheck item 3 of the screenRect > 0 and "command line" is not in the environment, "there is a screen", the screenRect && the environment
   set the revLibraryMapping["serialxt"] to $SB_LIBRARY
   load extension from file $SB_LCM
   drCheck the result is empty and serialABIVersion() is 1, "serialxt loads", the result
   drOpen
   drCall "sbTestBegin"
   drStep 2
   put drState() into tS
   drCheck tS["portName"] is kBoard and tS["rate"] is 100, "(the simulated board is open and reading)", tS["portName"] && tS["rate"]

   -- nothing lies over a control: each is what the pointer finds at its middle
   put empty into tWrong
   drEyes true
   repeat with tI = 1 to the number of buttons of card 1 of stack kStack
      put the short name of button tI of card 1 of stack kStack into tName
      if drFound(the loc of button tI of card 1 of stack kStack) is not tName then
         put tName & ": it finds" && drFound(the loc of button tI of card 1 of stack kStack) & "; " after tWrong
      end if
   end repeat
   put the number of lines of drText("sbPorts") into tI
   if drFound(drRowLoc(tI)) is not "sbPorts" then
      put "the list of ports: it finds" && drFound(drRowLoc(tI)) & "; " after tWrong
   end if
   drEyes false
   drCheck tWrong is empty and tI > 1, "each button, and the list of ports, is under the pointer where it is drawn", tWrong
   put drState() into tS
   drCheck tS["portName"] is kBoard and tS["scene"] is 1 and tS["tour"] is true, "(and none of those clicks reached the window)", tS["portName"] && tS["scene"] && tS["tour"]

   -- a typed line, as a person types it
   drPointAt the loc of field "sbEntry" of card 1 of stack kStack
   type "PING" & return
   drStep 0.4
   put drState() into tS
   drCheck drAfter(">  PING", "<  PONG") and drText("sbEntry") is empty and tS["scene"] is 0, \
         "a line typed into the line under the monitor is sent with Return, and answered", drText("sbEntry") && drLast()
   put tS["linesOut"] into tOut
   drPointAt the loc of button "sbId" of card 1 of stack kStack
   drStep 0.4
   type space
   drStep 0.4
   put drState() into tS
   drCheck tS["linesOut"] is tOut + 1 and drText("sbEntry") is space, \
         "a clicked button does not keep the keyboard: the space bar presses it no second time", tS["linesOut"] - tOut && quote & drText("sbEntry") & quote
   type "PING"
   drPointAt the loc of button "sbSendBtn" of card 1 of stack kStack
   drStep 0.4
   put drState() into tS
   drCheck tS["linesOut"] is tOut + 2 and drText("sbEntry") is empty, "Send sends it too, and the line is empty again", tS["linesOut"] - tOut && drText("sbEntry")

   -- and the same after the list of ports was clicked, with the line empty
   put lineOffset(kLoop, tS["portList"]) into tI
   drPointAt drRowLoc(tI)
   put drState() into tS
   drCheck tS["portName"] is kLoop and tS["open"] is true, "a click on the loopback plug's row opens it", tS["portName"] && tS["open"]
   type "temp=21.5 light=300" & return
   drStep 0.4
   drCheck drAfter(">  temp=21.5 light=300", "<  temp=21.5 light=300"), "what is typed after a click in the list of ports is sent", quote & drText("sbEntry") & quote && drLast()
   drPointAt drRowLoc(tI)
   drPointAt the loc of field "sbEntry" of card 1 of stack kStack
   type "temp=22.5 light=301" & return
   drStep 0.4
   drCheck drAfter(">  temp=22.5 light=301", "<  temp=22.5 light=301"), "and with a click on the empty line first", quote & drText("sbEntry") & quote && drLast()

   -- pressed on the board's row and let go of over the window's title
   put drState() into tS
   put tS["port"] into tWas
   drDrag drRowLoc(1), the loc of field "sbTitle" of card 1 of stack kStack
   put drState() into tS
   drCheck tS["portName"] is kLoop and tS["port"] is tWas, "a press in the list let go of outside it opens nothing", tS["portName"]
   drCheck the hilitedLine of field "sbPorts" of card 1 of stack kStack is tI, "and the open port's row is the chosen one again", the hilitedLine of field "sbPorts" of card 1 of stack kStack
   type "temp=23.5 light=302" & return
   drStep 0.4
   drCheck drAfter(">  temp=23.5 light=302", "<  temp=23.5 light=302"), "and what is typed after it is sent", quote & drText("sbEntry") & quote && drLast()
   put drState() into tS
   drCheck tS["trouble"] is empty, "with no frame thrown", tS["trouble"]
   drShot "9-screen"
   close stack kStack
   drCheck serialOpenCount() is 0, "closing the window closes its port", serialOpenPorts()
end drScreenRun

-- The pointer pressed and let go of at pLoc of the window's card
command drPointAt pLoc
   set the defaultStack to kStack
   click at pLoc
end drPointAt

command drDrag pFrom, pTo
   set the defaultStack to kStack
   drag from pFrom to pTo
end drDrag

-- The middle of a row of the list of ports, a little in from its left
function drRowLoc pRow
   get the formattedRect of line pRow of field "sbPorts" of card 1 of stack kStack
   return (item 1 of it + 20) & comma & (item 2 of it + item 4 of it) div 2
end drRowLoc

-- While its eyes are open the drive takes every mouseUp before the window
-- does and keeps the name of what it was sent to
command drEyes pOpen
   if there is not a button "drEyes" of me then
      set the defaultStack to the short name of me
      create invisible button "drEyes"
      set the script of button "drEyes" of me to "on mouseUp" & return & "global gDrFound" & return \
            & "put the short name of the target into gDrFound" & return & "end mouseUp" & return
   end if
   if pOpen is true then
      insert the script of button "drEyes" of me into front
   else
      remove the script of button "drEyes" of me from front
   end if
end drEyes

-- What the pointer finds at pLoc: the control a click there is sent to
function drFound pLoc
   global gDrFound
   put empty into gDrFound
   drPointAt pLoc
   return gDrFound
end drFound
