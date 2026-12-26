script "Serial Bench"

-- serial-bench.livecodescript - serialxt's showcase.
--
-- A serial monitor and a plotter in one window, with a board on the other
-- end that needs no hardware: serialxt's simulated board. It behaves as a
-- small Arduino sketch does. A second after its port opens it says READY,
-- then it sends a reading on every line (a temperature, a light level, its
-- LED), and it answers a few commands. Every byte the window shows came
-- through the handlers a real port uses: serialOpen, serialWriteText,
-- serialReadLine, serialNextEvent, serialSignals, serialStatus. So the
-- picture is the proof: if the lines climb and the lamp lights, the bytes
-- went out, came back and were read.
--
-- It opens straight into motion and plays five scenes, one capability each:
--   1. Readings      lines read whole with serialReadLine, split and drawn
--   2. Commands      text written with serialWriteText, and the answers
--   3. Signal lines  RING watched, RTS and DTR set; DTR coming on restarts
--                    the board, as it does an Arduino
--   4. Wrong speed   the port set to 19200 while the board talks at 9600:
--                    rubbish, and a framing error counted for every byte
--   5. Unplugged     the board pulled out: the port says so once, and the
--                    stack closes it and opens it again
-- A scene button plays its scene once; "Play them all" goes round them;
-- "Pause" holds the picture still, and the simulated board with it.
--
-- THEN IT IS YOURS. The buttons ask the board, the line under the monitor
-- sends what you type, and DTR, RTS, Ring and Unplug move its lines. PORTS
-- lists the simulated ports and this computer's own: click one to open it
-- at the speed chosen under the list. Lines that hold numbers are drawn,
-- the first two of each line, or the ones named temp and light.
--
-- A REAL PORT is opened only when you click it, and it is then sent only
-- what you type or click. Opening a serial port raises its DTR line, which
-- restarts most Arduino boards: that is how their ports work, and nothing
-- this window adds.
--
-- A REAL BOARD THAT SPEAKS THIS LANGUAGE: the sketch beside this file,
-- serialxt-board/serialxt-board.ino, makes an Arduino say what the
-- simulated board says and answer what it answers. Upload it, click the
-- board's port in the list, and its readings are drawn and the buttons
-- switch its lamp.
--
-- HOW TO OPEN: start-here.livecodescript's Open button (it does the next
-- three steps for you), or paste THIS whole file into a new stack's STACK
-- script, Apply, then close the stack and open it again. Opening the file
-- itself loads the script and builds no window (the suite's engine notes,
-- 5.5). It needs the serialxt extension. Without it the window still opens,
-- says so in words, and plays the scenes as a recording: a board kept by
-- this stack's own script, which opens no port.
--
-- THE LOOK is OXT-Beyond's dark stage (the Render3D Tour's palette), not the
-- suite's light UI kit, to the bar set for the suite's demos on 2026-11-21,
-- so this stack is in tools/check-ui-kit-drift.py's EXEMPT list. Every field
-- and button sets its own colours, because OXT-Beyond gives a control
-- without one white text under a dark system theme, and every switch is a
-- button, not a tick box, which the system draws in its own colours.
--
-- THE CLOCK. The window steps the simulated port itself (serialSimStep), a
-- frame at a time, so the board's clock is the window's: Pause really stops
-- it, and a test that steps the window gets the same bytes at the same
-- moments every run. A real port is never stepped: its bytes arrive when
-- the device sends them.
--
-- FOR THE TESTS (tests/demo-drive.livecodescript): sbTestBegin stops the
-- clock's loop and starts the show again from the board's first moment,
-- sbTestStep moves it on by so many seconds and draws, sbTestEnd hands the
-- clock back to the loop, sbState() says how things are, and sbGhostLine()
-- is the recording's reading for a moment, which the drive holds to the
-- simulated board's own. tests/demo-drive-mutants.py breaks a copy of this
-- file one way at a time and wants the drive to fail at the check it
-- names: an edit here that moves a line it breaks brings that list up to
-- date.
--
-- HONESTY (the suite convention), all on 2026-12-26 and on Linux: the drive
-- test built it, played every scene and pressed every button, with
-- serialxt, without it, and with serialxt's native library missing, on
-- OXT-Beyond's desktop engine (9.7.1-OXT, x86_64), headless and on a
-- virtual display. Then it ran in the OXT-Beyond 0.2.10 IDE on a virtual
-- display, worked with the system's mouse and keyboard by a script
-- (xdotool): pasted as said above and opened from start-here, played,
-- clicked and typed into, its pictures looked at. That run found typing
-- dead after a click in the list of ports, mended here. No person has sat
-- at its window, and it has opened on no other system: its feel under a
-- hand, its look on Windows and macOS, and a click on a real port's row
-- are verified statically; needs an OXT pass. No real serial device has
-- been opened by it.

constant kSbUiVersion = "serial-bench-1"
constant kSbW = 1100
constant kSbH = 620
constant kSbFrameMs = 50           -- twenty pictures a second
constant kSbScenes = 5
constant kSbSceneNames = "Readings,Commands,Signal lines,Wrong speed,Unplugged"
constant kSbSceneSecs = "10,12,12,12,10"
constant kSbBoardPort = "sim:board:bench"
constant kSbLoopPort = "sim:loopback:bench"
constant kSbBoardBaud = 9600
constant kSbBoardRate = 100        -- milliseconds between readings, as the window asks
constant kSbBauds = "9600,19200,57600,115200"
constant kSbPlotPoints = 120       -- readings kept for the plot: twelve seconds of them
constant kSbMonitorLines = 8
constant kSbMonitorChars = 72
constant kSbPortRows = 6

-- What each scene does and when: seconds|what|with, a step after each ";".
-- A scene leaves the board as it found it, so the next one can begin.
constant kSbScript1 = "3|send|RATE 50;7|send|RATE 100"
constant kSbScript2 = "1|send|PING;2.5|send|LED ON;4.5|send|ID;6.5|send|ECHO hello from xTalk;8.5|send|LED OFF;10|send|LED?"
constant kSbScript3 = "1|ring|on;2.5|ring|off;4|rts|off;5.5|rts|on;7|dtr|off;8.5|dtr|on"
constant kSbScript4 = "1|baud|19200;7.5|baud|9600"
constant kSbScript5 = "1.5|unplug|;5.5|reopen|"

-- OXT-Beyond's dark stage: the Render3D Tour's colours
constant kSbPage = "18,21,31"
constant kSbPanel = "28,33,48"
constant kSbWell = "12,15,23"
constant kSbInk = "238,241,247"
constant kSbSoft = "169,178,199"
constant kSbAccent = "255,138,61"
constant kSbOnText = "18,21,31"    -- words on a lit button
constant kSbButton = "42,49,70"
constant kSbLine = "58,66,92"
constant kSbOff = "44,49,66"       -- a lamp that is not lit
constant kSbGood = "92,214,150"
constant kSbCool = "110,190,255"
constant kSbBad = "255,107,107"
constant kSbBoardFill = "24,74,66" -- the board's own green
constant kSbBoardEdge = "40,110,96"
constant kSbChipFill = "20,24,34"
constant kSbPlug = "150,158,176"

-- The geometry, in one place
constant kSbStageL = 16
constant kSbStageT = 86
constant kSbStageR = 780
constant kSbStageB = 590
constant kSbPlotL = 44             -- the traces' own box, inside the plot's well
constant kSbPlotT = 152
constant kSbPlotR = 542
constant kSbPlotB = 318
constant kSbBoardL = 576           -- the drawing of the board
constant kSbBoardR = 766
constant kSbSideL = 796
constant kSbSideR = 1084

-- What the recording's port reads when it is set to the wrong speed
constant kSbRubbish = "x.?~^#}|{<q@$%&*(z)>!u=+"

-- ===== State =================================================================

local sMyStack            -- the stack's short name: every delayed message pins it
local sRunning, sGen      -- the loop runs; its generation (a stale tick dies)
local sClockMs            -- the milliseconds at the last frame
local sClock              -- seconds the show has played, pauses left out
local sFrames             -- pictures drawn since the stack opened
local sScene, sSceneT     -- the scene playing (0 for none), the seconds it has played
local sStep               -- how many steps of the scene's script have run
local sHold               -- the scene waits for the board to be up before its clock starts
local sTour, sPaused
local sHave, sWhyNot      -- serialxt answers; why not, when it does not
local sWhyShort           -- that reason in a line the footer holds
local sGhost              -- true when the recording plays instead (no serialxt)
local sVersion            -- serialLibraryVersion(), "serialxt ABI 1; Linux", for the footer
local sTrouble            -- an error the loop caught
-- the port
local sPort               -- its handle from serialOpen; 0 when none is open
local sOpen               -- a port, or the recording, is open
local sPortName, sPortBaud, sPortSim, sPortShape
local sOpenWhy            -- why the last open failed
local sLost, sLostWhy     -- the device is gone, and the port's own reason
local sSig                -- serialSignals, as last read
local sRingOn             -- the simulated RING line, as last set
local sRate               -- milliseconds between the board's readings, as it last said
local sCounts             -- serialStatus, as last read
local sLinesIn, sLinesOut, sEvents
local sErrAt              -- the show's clock when damaged bytes were last reported
local sPortsAt            -- the show's clock when the list of ports was last checked
-- what the lines said
local sName1, sName2, sValue1, sValue2
local sPts1, sPts2        -- the readings kept for the plot, a line each, newest last
local sLed, sReadingN, sReadings
local sRxGlow, sTxGlow    -- seconds a lamp stays lit after bytes moved
local sWaitT              -- how long bytes have waited with no line end after them
-- the monitor
local sLog                -- its lines
local sLogReading         -- true when its last line is a reading (the next replaces it)
local sDirtyPlot, sDirtyLog
-- the list of ports
local sPortList           -- the port each row of the list opens, a line each
local sBaud               -- the speed a port clicked in the list is opened at
-- the recording's board, when there is no serialxt
local sG
-- the colour the labels being built sit on, which each names as its ground
local sGround

-- ===== The stack's own messages =============================================

on preOpenStack
   put the short name of this stack into sMyStack
   sbBuild
end preOpenStack

on openStack
   sbStart
end openStack

on closeStack
   sbStop
end closeStack

on mouseUp
   local tName
   put the short name of the target into tName
   if tName begins with "sbScene" then
      sbUserScene char 8 to -1 of tName
      exit mouseUp
   end if
   if tName begins with "sbBaud" then
      sbUserBaud item (char 7 to -1 of tName) of kSbBauds
      exit mouseUp
   end if
   switch tName
      case "sbTour"
         sbUserTour
         break
      case "sbPause"
         sbUserPause
         break
      case "sbPing"
         sbUserSend "PING"
         break
      case "sbId"
         sbUserSend "ID"
         break
      case "sbHelp"
         sbUserSend "HELP"
         break
      case "sbLedBtn"
         if sLed is 1 then
            sbUserSend "LED OFF"
         else
            sbUserSend "LED ON"
         end if
         break
      case "sbSlow"
         sbUserRate 2
         break
      case "sbFast"
         sbUserRate 0.5
         break
      case "sbDtr"
         sbUserLine "dtr"
         break
      case "sbRts"
         sbUserLine "rts"
         break
      case "sbRing"
         sbUserRing
         break
      case "sbUnplug"
         sbUserUnplug
         break
      case "sbSendBtn"
         sbUserTyped
         break
      case "sbPorts"
         sbUserPort
         sbCaret
         break
   end switch
end mouseUp

-- The second of two quick clicks comes as this message, not as another
-- mouseUp: for the two buttons that step the board's speed it is a step too
on mouseDoubleUp
   switch the short name of the target
      case "sbSlow"
         sbUserRate 2
         break
      case "sbFast"
         sbUserRate 0.5
         break
      default
         pass mouseDoubleUp
   end switch
end mouseDoubleUp

-- Pressed in the list of ports and let go of somewhere else: no port is
-- opened, and the open one's row is the chosen one again
on mouseRelease
   if the short name of the target is "sbPorts" then
      sbShowPorts
      sbCaret
   else
      pass mouseRelease
   end if
end mouseRelease

-- Return in the line under the monitor sends it
on returnInField
   if the short name of the target is "sbEntry" then
      sbUserTyped
   else
      pass returnInField
   end if
end returnInField

on enterInField
   if the short name of the target is "sbEntry" then
      sbUserTyped
   else
      pass enterInField
   end if
end enterInField

-- ===== Starting and stopping =================================================

command sbStart
   if sMyStack is not empty then
      set the defaultStack to sMyStack
   end if
   sbProbe
   put (sHave is not true) into sGhost
   put empty into sTrouble
   put 0 into sFrames
   put 0 into sClock
   put 0 into sPort
   put false into sOpen
   put empty into sPortName
   put kSbBoardBaud into sBaud
   put false into sPaused
   put true into sTour
   put 0 into sScene
   put empty into sLog
   put false into sLogReading
   put 0 into sRxGlow
   put 0 into sTxGlow
   put -10 into sErrAt
   put 0 into sPortsAt
   if sGhost is true then
      sbLogSay "!", sWhyNot
      sbLogSay "!", "What follows is a recording kept by this stack: no port is open."
   end if
   sbLeftovers
   sbOpenPort kSbBoardPort, kSbBoardBaud
   sbListPorts
   sbGo 1
   put true into sRunning
   add 1 to sGen
   put the milliseconds into sClockMs
   sbRender
   send ("sbFrame" && sGen) to me in kSbFrameMs milliseconds
end sbStart

-- Stops the loop and closes this window's port, and no other: another
-- stack's ports are its own.
command sbStop
   put false into sRunning
   add 1 to sGen
   sbClosePort
end sbStop

-- serialxt answers, or why not
command sbProbe
   local tErr, tAbi
   put false into sHave
   put empty into sWhyNot
   put empty into sWhyShort
   put empty into sVersion
   try
      put serialABIVersion() into tAbi
      put (tAbi is an integer and tAbi >= 1) into sHave
      if sHave then
         put serialLibraryVersion() into sVersion
      else
         put "serialxt's native library answered" && tAbi & ", which is no ABI number." into sWhyNot
         put sWhyNot into sWhyShort
      end if
   catch tErr
      if "org.openxtalk.library.serialxt" is among the lines of the loadedExtensions then
         put "serialxt is loaded, but its native library did not load:" && sbEngineSays(tErr) & "." into sWhyNot
         put "serialxt is loaded, but its native library did not load (the monitor said why as the window opened)." into sWhyShort
      else
         put "serialxt is not installed in this OXT." into sWhyNot
         put sWhyNot into sWhyShort
      end if
   end try
end sbProbe

-- The sentence in an engine error (its lines are code,line,column,hint, and
-- one hint is the message itself): the first hint with a space in it
function sbEngineSays pErr
   local tLine
   repeat for each line tLine in pErr
      if item 4 to -1 of tLine contains space then
         return item 4 to -1 of tLine
      end if
   end repeat
   return "the engine gave no reason"
end sbEngineSays

-- A port of this window's that an earlier run left open (a script applied
-- again forgets its handles, and a port refuses a second open). It is found
-- by its name, which only this window uses, and closed.
command sbLeftovers
   local tLine
   if sGhost is true then
      exit sbLeftovers
   end if
   repeat for each line tLine in serialOpenPorts()
      if item 2 to -1 of tLine is kSbBoardPort or item 2 to -1 of tLine is kSbLoopPort then
         serialClose item 1 of tLine
      end if
   end repeat
end sbLeftovers

-- ===== The loop =============================================================

on sbFrame pGen
   local tNow, tDt, tErr
   if pGen is not sGen or sRunning is not true then
      exit sbFrame
   end if
   if sMyStack is not empty then
      -- A closed window stops its own show. closeStack stops it, but a
      -- close made with messages locked sends none, and the IDE keeps a
      -- closed stack in memory, where this loop would run on unseen with
      -- its port open. An invisible window is open: only a closed stack
      -- is mode 0.
      if the mode of stack sMyStack is 0 then
         sbStop
         exit sbFrame
      end if
      set the defaultStack to sMyStack
   end if
   put the milliseconds into tNow
   put (tNow - sClockMs) / 1000 into tDt
   put tNow into sClockMs
   -- a stall (a dialog, a drag of the window) must not jump the show ahead
   if tDt > 0.2 then
      put 0.2 into tDt
   end if
   if tDt < 0 then
      put 0 into tDt
   end if
   try
      sbAdvance tDt
   catch tErr
      put tErr into sTrouble
      put false into sRunning
      sbShowStatus
      exit sbFrame
   end try
   send ("sbFrame" && pGen) to me in kSbFrameMs milliseconds
end sbFrame

-- One frame: pDt seconds of the show, unless it is paused, and its
-- picture. The clock's loop and the tests' steps both come through here, so
-- that what a test steps is what a person watches.
command sbAdvance pDt
   if sPaused is not true then
      sbTick pDt
   end if
   sbRender
end sbAdvance

-- The show moves on by pDt seconds: the scene's hands, then the port's
-- world, then whatever that world sent.
command sbTick pDt
   add pDt to sClock
   -- a scene's clock starts once the board is up and reading ten times a
   -- second: one opened a moment ago takes a second to speak
   if sHold is true and sRate is kSbBoardRate then
      put false into sHold
   end if
   if sScene > 0 and sHold is not true then
      add pDt to sSceneT
      sbSceneStep
      if sSceneT >= item sScene of kSbSceneSecs then
         if sTour is true then
            sbGo (sScene mod kSbScenes) + 1
         else
            put 0 into sScene
            sbShowScenes
         end if
      end if
   end if
   sbIoStep pDt
   sbTakeEvents
   sbTakeLines pDt
   sbReadSignals
   sbReadCounts
   put max(0, sRxGlow - pDt) into sRxGlow
   put max(0, sTxGlow - pDt) into sTxGlow
   -- a board plugged in a moment ago joins the list (asked once a second)
   if sClock - sPortsAt >= 1 then
      put sClock into sPortsAt
      if sGhost is not true then
         if serialPortsChanged() then
            sbListPorts
         end if
      end if
   end if
end sbTick

-- ===== The scenes ===========================================================

-- Plays scene pScene from its start, on the simulated board
command sbGo pScene
   if pScene is not an integer or pScene < 1 or pScene > kSbScenes then
      exit sbGo
   end if
   sbBoardReady
   put pScene into sScene
   put 0 into sSceneT
   put 0 into sStep
   put (sRate is not kSbBoardRate) into sHold
   sbShowScenes
end sbGo

-- A scene plays on the simulated board as it is when nobody has touched
-- it: open, at its own speed, its lines up, ten readings a second. A board
-- left any other way is opened afresh, which is what a person does with a
-- board they are unsure of. One that is only reading faster or slower, or
-- has a line moved, is put right where it stands.
command sbBoardReady
   if sOpen is not true or sPortName is not kSbBoardPort or sLost is true \
         or sPortBaud is not kSbBoardBaud or sSig["dtr"] is false then
      sbOpenPort kSbBoardPort, kSbBoardBaud
      sbListPorts
      exit sbBoardReady
   end if
   if sSig["rts"] is false then
      sbSetLine "rts", true
   end if
   if sRingOn is true then
      sbSetRing false
   end if
   if sRate is not empty and sRate is not kSbBoardRate then
      sbSend "RATE" && kSbBoardRate
   end if
end sbBoardReady

-- The steps of the playing scene whose moment has come
command sbSceneStep
   local tSteps, tStep
   put sbSceneScript(sScene) into tSteps
   set the itemDelimiter to "|"
   repeat while sStep < the number of lines of tSteps
      put line (sStep + 1) of tSteps into tStep
      if sSceneT < item 1 of tStep then
         exit repeat
      end if
      add 1 to sStep
      sbDo item 2 of tStep, item 3 of tStep
   end repeat
end sbSceneStep

function sbSceneScript pScene
   local tSteps
   switch pScene
      case 1
         put kSbScript1 into tSteps
         break
      case 2
         put kSbScript2 into tSteps
         break
      case 3
         put kSbScript3 into tSteps
         break
      case 4
         put kSbScript4 into tSteps
         break
      case 5
         put kSbScript5 into tSteps
         break
   end switch
   replace ";" with return in tSteps
   return tSteps
end sbSceneScript

-- One thing done to the port, by a scene or by a button
command sbDo pWhat, pWith
   switch pWhat
      case "send"
         sbSend pWith
         break
      case "ring"
         sbSetRing (pWith is "on")
         break
      case "rts"
         sbSetLine "rts", (pWith is "on")
         break
      case "dtr"
         sbSetLine "dtr", (pWith is "on")
         break
      case "baud"
         sbSetBaud pWith
         break
      case "unplug"
         sbUnplug
         break
      case "reopen"
         sbOpenPort sPortName, sPortBaud
         break
   end switch
end sbDo

function sbAbout pScene
   switch pScene
      case 1
         return "serialReadLine hands the stack one whole line at a time, however the bytes were chunked on the way. Each reading is split into its numbers and drawn. The stack asks for them faster, then slower."
      case 2
         return "serialWriteText sends a command, and the board's answer comes back as a line like any other. LED ON lights the lamp on the board, and the readings after it say led=1."
      case 3
         return "serialSetDTR and serialSetRTS move the two lines a stack owns, and serialSignals reads the four it does not. Dropping DTR and raising it again restarts the board, as it does an Arduino."
      case 4
         return "The port is set to 19200 baud while the board still talks at 9600. What arrives is rubbish, and serialStatus counts a framing error for every byte. Set back to 9600, the lines read true again."
      case 5
         return "The board is pulled out. The port says so once, as a lost event, and refuses everything after that. The stack closes it and opens it again, and the board starts as if plugged back in."
   end switch
   if sGhost is true then
      return "serialxt is not installed here, so no port can be opened: the board is a recording kept by this stack's script. The scenes play it and the buttons ask it. Install serialxt to open real ports."
   end if
   return "The port is yours. The buttons ask the board, the line under the monitor sends what you type, and DTR, RTS, Ring and Unplug move its lines. Click a port in the list to open that one instead."
end sbAbout

-- ===== What a person does ===================================================

-- A person's hand on the port stops whatever was playing
command sbUserTakes
   if sScene is 0 and sTour is not true then
      exit sbUserTakes
   end if
   put false into sTour
   put 0 into sScene
   sbShowScenes
end sbUserTakes

command sbUserScene pScene
   put false into sTour
   sbGo pScene
end sbUserScene

command sbUserTour
   if sTour is true then
      sbUserTakes
   else
      put true into sTour
      sbGo 1
   end if
end sbUserTour

command sbUserPause
   put (sPaused is not true) into sPaused
   sbShowScenes
end sbUserPause

command sbUserSend pLine
   sbUserTakes
   sbSend pLine
end sbUserSend

-- The caret back in the line under the monitor. A press in the list of
-- ports takes it out of there, and while the line is empty a click on it
-- does not bring it back: what is typed then goes nowhere (engine note
-- 5.26).
command sbCaret
   select after text of field "sbEntry"
end sbCaret

command sbUserTyped
   local tLine
   put line 1 of the text of field "sbEntry" into tLine
   if tLine is empty then
      exit sbUserTyped
   end if
   sbUserTakes
   sbSend tLine
   set the text of field "sbEntry" to empty
end sbUserTyped

-- Readings twice as often, or half: pTimes multiplies the wait between two
command sbUserRate pTimes
   local tRate
   put sRate into tRate
   if tRate is not a number or tRate < 1 then
      put kSbBoardRate into tRate
   end if
   put round(tRate * pTimes) into tRate
   put max(20, min(2000, tRate)) into tRate
   sbUserSend "RATE" && tRate
end sbUserRate

command sbUserLine pWhich
   sbUserTakes
   sbSetLine pWhich, (sSig[pWhich] is not true)
end sbUserLine

command sbUserRing
   sbUserTakes
   sbSetRing (sRingOn is not true)
end sbUserRing

-- Unplug, and once it is gone, Plug in: the port closed and opened again
command sbUserUnplug
   sbUserTakes
   if sOpen is not true or sLost is true then
      sbOpenPort sPortName, sPortBaud
      sbListPorts
   else
      sbUnplug
   end if
end sbUserUnplug

-- A speed button: the speed a clicked port opens at, and the open port's
-- speed from now on
command sbUserBaud pBaud
   if pBaud is not an integer then
      exit sbUserBaud
   end if
   sbUserTakes
   put pBaud into sBaud
   if sOpen is true and sLost is not true and sPortBaud is not pBaud then
      sbSetBaud pBaud
   end if
   sbShowBaud
end sbUserBaud

-- A click in the list of ports opens that port
command sbUserPort
   local tRow, tName
   put the hilitedLine of field "sbPorts" into tRow
   put empty into tName
   if tRow is an integer and tRow > 0 then
      put line tRow of sPortList into tName
   end if
   if tName is empty or sGhost is true then
      sbShowPorts
      exit sbUserPort
   end if
   sbUserTakes
   -- the simulated board talks at 9600, whatever speed was chosen last
   if tName is kSbBoardPort then
      put kSbBoardBaud into sBaud
   end if
   sbOpenPort tName, sBaud
   sbShowPorts
   sbShowBaud
end sbUserPort

-- ===== The port ==============================================================

-- Opens pName at pBaud, closing whatever was open. From here on every
-- sbIo... and sb... handler below works on that port, or on the recording
-- when there is no serialxt.
command sbOpenPort pName, pBaud
   local tPort, tSame
   sbClosePort
   put (pName is sPortName) into tSame
   put pName into sPortName
   put pBaud into sPortBaud
   put (pName begins with "sim:") into sPortSim
   put false into sLost
   put empty into sLostWhy
   put empty into sOpenWhy
   put empty into sRate
   put empty into sSig
   put empty into sCounts
   put false into sRingOn
   put 0 into sWaitT
   put 0 into sLinesIn
   put 0 into sLinesOut
   put 0 into sEvents
   put 0 into sLed
   put empty into sReadingN
   put 0 into sReadings
   put -10 into sErrAt
   if not tSame then
      -- another device, other numbers: the plot starts again
      put empty into sPts1
      put empty into sPts2
      put empty into sName1
      put empty into sName2
      put empty into sValue1
      put empty into sValue2
   end if
   if sGhost is true then
      sbGhostOpen
      put true into sOpen
   else
      put serialOpen(pName, pBaud) into tPort
      if tPort is not an integer or tPort < 1 then
         put serialLastError() into sOpenWhy
         put 0 into sPort
         put false into sOpen
      else
         put tPort into sPort
         put true into sOpen
      end if
   end if
   if sOpen is true then
      sbLogAdd "*", "opened" && pName && "at" && pBaud && "baud"
   else
      sbLogSay "!", "could not open" && pName & ":" && sOpenWhy
   end if
   sbReadShape
   sbReadSignals
   sbReadCounts
   sbShowBaud
   put true into sDirtyPlot
end sbOpenPort

command sbClosePort
   if sOpen is true then
      if sGhost is true then
         put empty into sG
      else if sPort is an integer and sPort > 0 then
         serialClose sPort
      end if
   end if
   put 0 into sPort
   put false into sOpen
end sbClosePort

-- The port's world moves on: the window steps a simulated port itself, so
-- the board keeps the window's time. A real port is never stepped.
command sbIoStep pDt
   if sOpen is not true or sLost is true then
      exit sbIoStep
   end if
   if sGhost is true then
      sbGhostStep pDt
   else if sPortSim is true then
      get serialSimStep(sPort, pDt * 1000)
   end if
end sbIoStep

-- A line of text to the device, ended as an Arduino's monitor ends one: a
-- line feed
command sbSend pLine
   local tSent
   if sOpen is not true then
      sbLogSay "!", "not sent: no port is open"
      exit sbSend
   end if
   if sGhost is true then
      put sbGhostSend(pLine) into tSent
   else
      put serialWriteText(sPort, pLine & numToChar(10)) into tSent
   end if
   if tSent is true then
      add 1 to sLinesOut
      put 0.15 into sTxGlow
      sbLogAdd ">", pLine
   else
      sbLogSay "!", "not sent:" && sbLastError()
   end if
end sbSend

function sbLastError
   if sGhost is true then
      return sG["error"]
   end if
   return serialLastError()
end sbLastError

-- Whole lines first, each as serialReadLine hands it over. Then bytes that
-- no line end follows: rubbish read at a wrong speed, or a device that
-- sends none. After half a second, or 200 of them, they are shown as they
-- are.
command sbTakeLines pDt
   local tCount, tI, tLine, tWaiting
   if sOpen is not true or sLost is true then
      exit sbTakeLines
   end if
   if sGhost is true then
      repeat for each line tLine in sbGhostLines()
         sbLineIn tLine
      end repeat
      exit sbTakeLines
   end if
   put serialLineCount(sPort) into tCount
   repeat with tI = 1 to tCount
      sbLineIn serialReadLine(sPort)
   end repeat
   put serialAvailable(sPort) into tWaiting
   if tCount > 0 or tWaiting < 1 then
      put 0 into sWaitT
      exit sbTakeLines
   end if
   add pDt to sWaitT
   if sWaitT >= 0.5 or tWaiting >= 200 then
      put 0 into sWaitT
      put 0.15 into sRxGlow
      sbLogAdd "<", serialReadText(sPort)
   end if
end sbTakeLines

-- One line from the device: drawn if it holds numbers, and written in the
-- monitor. The simulated board's own words are acted on too.
command sbLineIn pLine
   local tDrawn, tBoard
   add 1 to sLinesIn
   put 0.15 into sRxGlow
   put sbTakeReading(pLine) into tDrawn
   put (sPortName is kSbBoardPort) into tBoard
   if tDrawn and tBoard and sLogReading is true then
      -- one line of the monitor follows the board's readings, so that an
      -- answer stays in sight among ten of them a second
      put sbLogLine("<", pLine) into line -1 of sLog
      put true into sDirtyLog
   else
      sbLogAdd "<", pLine
      put (tDrawn and tBoard) into sLogReading
   end if
   if not tBoard then
      exit sbLineIn
   end if
   if pLine begins with "READY" then
      -- the board has just started, reading once a second: the window
      -- asks it for ten a second. Only the simulated board is ever sent
      -- anything a person did not ask for.
      put 1000 into sRate
      put 0 into sLed
      sbSend "RATE" && kSbBoardRate
   else if pLine begins with "OK RATE " then
      put word 3 of pLine into sRate
   else if pLine is "OK LED ON" or pLine is "LED ON" then
      put 1 into sLed
   else if pLine is "OK LED OFF" or pLine is "LED OFF" then
      put 0 into sLed
   end if
end sbLineIn

-- A line is a reading when every word of it is a number, alone or with a
-- name: "21.5 300", "temp=21.5 light=300", "temp: 21.5, light: 300" (what
-- the Arduino IDE's plotter draws). A line with any other word in it, such
-- as "OK RATE 100", is words and is not drawn. The two numbers drawn are
-- the ones named temp and light, or else the first two of the line. True
-- if the line was a reading.
function sbTakeReading pLine
   local tLine, tWord, tAt, tKey, tVal, tCount, tNames, tVals, tNamed, tWaiting
   local tName1, tName2, tVal1, tVal2
   put pLine into tLine
   replace comma with space in tLine
   replace tab with space in tLine
   replace ";" with space in tLine
   replace quote with space in tLine
   put 0 into tCount
   put empty into tWaiting
   repeat for each word tWord in tLine
      put offset("=", tWord) into tAt
      if tAt is 0 then
         put offset(":", tWord) into tAt
      end if
      if tAt > 0 then
         put char 1 to tAt - 1 of tWord into tKey
         put char tAt + 1 to -1 of tWord into tVal
         if tVal is empty and tKey is not empty and tWaiting is empty then
            -- a name whose number is the next word: "temp: 21.5"
            put tKey into tWaiting
            next repeat
         end if
      else
         put tWaiting into tKey
         put tWord into tVal
      end if
      put empty into tWaiting
      if not sbPlainNumber(tVal) then
         return false
      end if
      add 1 to tCount
      put tKey into tNames[tCount]
      put tVal into tVals[tCount]
      if tKey is not empty then
         put tVal into tNamed[tKey]
      end if
   end repeat
   if tCount is 0 or tWaiting is not empty then
      return false
   end if
   put empty into tName2
   put empty into tVal2
   if tNamed["temp"] is not empty and tNamed["light"] is not empty then
      put "temp" into tName1
      put tNamed["temp"] into tVal1
      put "light" into tName2
      put tNamed["light"] into tVal2
   else
      put tNames[1] into tName1
      put tVals[1] into tVal1
      if tName1 is empty then
         put "first" into tName1
      end if
      if tCount > 1 then
         put tNames[2] into tName2
         put tVals[2] into tVal2
         if tName2 is empty then
            put "second" into tName2
         end if
      end if
   end if
   sbPlotAdd tName1, tVal1, tName2, tVal2
   if tNamed["led"] is not empty then
      if tNamed["led"] is 0 then
         put 0 into sLed
      else
         put 1 into sLed
      end if
   end if
   if tNamed["n"] is not empty then
      put tNamed["n"] into sReadingN
   end if
   add 1 to sReadings
   return true
end sbTakeReading

-- Digits, with a sign or a fraction: 12, -3, 21.5. Nothing else is drawn
-- (the engine reads "0x1F" and "1e9" as numbers too).
function sbPlainNumber pWord
   return matchText(pWord, "^-?[0-9]{1,12}(\.[0-9]{1,6})?$")
end sbPlainNumber

command sbPlotAdd pName1, pVal1, pName2, pVal2
   -- a line of another shape (other names): the plot starts again
   if ("n" & pName1) is not ("n" & sName1) or ("n" & pName2) is not ("n" & sName2) then
      put empty into sPts1
      put empty into sPts2
   end if
   put pName1 into sName1
   put pName2 into sName2
   put pVal1 into sValue1
   put pVal2 into sValue2
   put pVal1 & return after sPts1
   if the number of lines of sPts1 > kSbPlotPoints then
      delete line 1 of sPts1
   end if
   if pName2 is not empty then
      put pVal2 & return after sPts2
      if the number of lines of sPts2 > kSbPlotPoints then
         delete line 1 of sPts2
      end if
   end if
   put true into sDirtyPlot
end sbPlotAdd

-- What the port has to tell: a line that changed, damaged bytes, a device
-- that is gone
command sbTakeEvents
   local tEvent, tGuard
   if sOpen is not true then
      exit sbTakeEvents
   end if
   if sGhost is true then
      repeat for each line tEvent in sbGhostEvents()
         sbEventIn item 1 of tEvent, item 2 of tEvent, item 3 of tEvent
      end repeat
      exit sbTakeEvents
   end if
   put 0 into tGuard
   repeat while serialEventCount(sPort) > 0 and tGuard < 400
      add 1 to tGuard
      put serialNextEvent(sPort) into tEvent
      sbEventIn tEvent["kind"], tEvent["on"], tEvent["count"]
   end repeat
end sbTakeEvents

command sbEventIn pKind, pOn, pCount
   add 1 to sEvents
   switch pKind
      case "cts"
      case "dsr"
      case "dcd"
      case "ring"
         if pOn is true then
            sbLogAdd "*", toUpper(pKind) && "came on"
         else
            sbLogAdd "*", toUpper(pKind) && "went off"
         end if
         break
      case "framing"
      case "parity"
         -- one line for a run of them: at a wrong speed they come with
         -- every look at the port, and the count beside the monitor climbs
         if sClock - sErrAt > 2 then
            sbLogSay "*", pKind && "errors: the speed or shape set here is not the device's"
         end if
         put sClock into sErrAt
         break
      case "overrun"
         sbLogSay "*", pCount && "bytes were lost: they came faster than they were read"
         break
      case "break"
         sbLogAdd "*", "a break was heard"
         break
      case "full"
         sbLogAdd "*", "the receive buffer is full"
         break
      case "lost"
         sbNowLost
         break
   end switch
end sbEventIn

-- The device is gone: said once, with the port's own reason
command sbNowLost
   if sLost is true then
      exit sbNowLost
   end if
   put true into sLost
   sbReadCounts
   put sCounts["lostReason"] into sLostWhy
   if sLostWhy is empty then
      put "the device is gone" into sLostWhy
   end if
   sbLogSay "!", "the port is gone:" && sLostWhy
end sbNowLost

command sbReadSignals
   if sOpen is not true then
      put empty into sSig
   else if sGhost is true then
      put sbGhostSignals() into sSig
   else
      put serialSignals(sPort) into sSig
   end if
end sbReadSignals

command sbReadCounts
   if sOpen is not true then
      put empty into sCounts
   else if sGhost is true then
      put sbGhostStatus() into sCounts
   else
      put serialStatus(sPort) into sCounts
   end if
   -- the belt to the lost event's braces
   if sOpen is true and sLost is not true and sCounts["connected"] is false then
      sbNowLost
   end if
end sbReadCounts

-- The port's speed and shape in words, from serialSettings
command sbReadShape
   local tSet
   put empty into sPortShape
   if sOpen is not true then
      exit sbReadShape
   end if
   if sGhost is true then
      put sG["baud"] && "baud, 8 bits, no parity, 1 stop bit" into sPortShape
      exit sbReadShape
   end if
   put serialSettings(sPort) into tSet
   if tSet["baud"] is empty then
      exit sbReadShape
   end if
   put tSet["baud"] && "baud," && tSet["dataBits"] && "bits," into sPortShape
   if tSet["parity"] is "none" then
      put " no parity," after sPortShape
   else
      put space & tSet["parity"] && "parity," after sPortShape
   end if
   if tSet["stopBits"] is 1 then
      put " 1 stop bit" after sPortShape
   else
      put space & tSet["stopBits"] && "stop bits" after sPortShape
   end if
end sbReadShape

-- DTR or RTS, the two lines this end owns
command sbSetLine pWhich, pOn
   local tDone, tWasOff
   if sOpen is not true then
      exit sbSetLine
   end if
   put (sSig[pWhich] is false) into tWasOff
   if sGhost is true then
      put sbGhostSetLine(pWhich, pOn) into tDone
   else if pWhich is "dtr" then
      put serialSetDTR(sPort, pOn) into tDone
   else
      put serialSetRTS(sPort, pOn) into tDone
   end if
   if tDone is not true then
      sbLogSay "!", toUpper(pWhich) && "not set:" && sbLastError()
   else if pOn is true then
      sbLogAdd "*", toUpper(pWhich) && "set on"
      if pWhich is "dtr" and tWasOff and sPortName is kSbBoardPort then
         -- DTR coming on restarts the board: until it says READY again
         -- nothing is known of it
         put empty into sRate
         put 0 into sLed
      end if
   else
      sbLogAdd "*", toUpper(pWhich) && "set off"
   end if
   sbReadSignals
end sbSetLine

-- The RING line belongs to the far end, so only a simulated port's can be
-- moved from here
command sbSetRing pOn
   local tDone, tWhat
   if sOpen is not true then
      exit sbSetRing
   end if
   if pOn is true then
      put "ring on" into tWhat
   else
      put "ring off" into tWhat
   end if
   if sGhost is true then
      put sbGhostInject(tWhat) into tDone
   else if sPortSim is true then
      put serialSimInject(sPort, tWhat) into tDone
   else
      sbLogSay "!", "RING is the far end's line: only a simulated port's can be moved from here"
      exit sbSetRing
   end if
   if tDone is true then
      put (pOn is true) into sRingOn
   else
      sbLogSay "!", "RING not moved:" && sbLastError()
   end if
   -- the port's own account of it, now and not a frame later
   sbTakeEvents
   sbReadSignals
end sbSetRing

command sbUnplug
   local tDone
   if sOpen is not true then
      exit sbUnplug
   end if
   if sGhost is true then
      put sbGhostInject("unplug") into tDone
   else if sPortSim is true then
      put serialSimInject(sPort, "unplug") into tDone
   else
      sbLogSay "!", "a real device is unplugged by hand: pull its cable out and the port says so"
      exit sbUnplug
   end if
   if tDone is not true then
      sbLogSay "!", "not unplugged:" && sbLastError()
   end if
   sbTakeEvents
   sbReadSignals
end sbUnplug

command sbSetBaud pBaud
   local tDone
   if sOpen is not true then
      exit sbSetBaud
   end if
   if sGhost is true then
      put pBaud into sG["baud"]
      put true into tDone
   else
      put serialSetBaud(sPort, pBaud) into tDone
      if tDone is true then
         -- what was waiting was read at the old speed
         get serialDiscard(sPort, "input")
      end if
   end if
   if tDone is true then
      put pBaud into sPortBaud
      put 0 into sWaitT
      sbLogAdd "*", "the port is set to" && pBaud && "baud"
   else
      sbLogSay "!", "speed not set:" && sbLastError()
   end if
   sbReadShape
   sbShowBaud
end sbSetBaud

-- ===== The monitor's lines ===================================================

command sbLogAdd pMark, pWords
   put sbLogLine(pMark, pWords) & return after sLog
   if the number of lines of sLog > 400 then
      delete line 1 to 200 of sLog
   end if
   put false into sLogReading
   put true into sDirtyLog
end sbLogAdd

-- A sentence of the window's own (an event, a refusal), on as many of the
-- monitor's lines as it needs: what a port says of a failure is worth
-- reading whole. What a device sent is one line, cut (sbLogAdd).
command sbLogSay pMark, pWords
   local tWord, tLine, tRoom
   put kSbMonitorChars - 3 into tRoom
   put empty into tLine
   repeat for each word tWord in sbPrintable(pWords)
      if tLine is not empty and the number of chars of tLine + 1 + the number of chars of tWord > tRoom then
         sbLogAdd pMark, tLine
         put empty into tLine
      end if
      if tLine is empty then
         put tWord into tLine
      else
         put space & tWord after tLine
      end if
   end repeat
   if tLine is not empty then
      sbLogAdd pMark, tLine
   end if
end sbLogSay

-- A line as the monitor shows it: its mark, then its words with every byte
-- that is not plain text as a dot, cut to the monitor's width
function sbLogLine pMark, pWords
   local tLine
   put pMark & "  " & sbPrintable(pWords) into tLine
   if the number of chars of tLine > kSbMonitorChars then
      put char 1 to kSbMonitorChars - 3 of tLine & "..." into tLine
   end if
   return tLine
end sbLogLine

function sbPrintable pWords
   local tOut, tChar, tCode
   put empty into tOut
   repeat for each char tChar in char 1 to 400 of pWords
      put charToNum(tChar) into tCode
      if tCode is an integer and tCode >= 32 and tCode <= 126 then
         put numToChar(tCode) after tOut
      else
         put "." after tOut
      end if
   end repeat
   return tOut
end sbPrintable

-- ===== The recording: a board kept by this script ==========================
-- With no serialxt there is no port to open, so the window plays a board of
-- its own: the simulated board's words and numbers, made here. It opens
-- nothing and reaches nothing outside this stack.

command sbGhostOpen
   put empty into sG
   put 0 into sG["clock"]
   put 1 into sG["bootAt"]
   put false into sG["booted"]
   put -1 into sG["readingAt"]
   put 1000 into sG["rate"]
   put 0 into sG["led"]
   put 0 into sG["n"]
   put kSbBoardBaud into sG["baud"]
   put true into sG["dtr"]
   put true into sG["rts"]
   put false into sG["ring"]
   put false into sG["lost"]
   put 0 into sG["in"]
   put 0 into sG["out"]
   put 0 into sG["framing"]
   put 7 into sG["seed"]
   put empty into sG["lines"]
   put empty into sG["error"]
   -- a port that has just been opened reports the lines that are already on
   put "cts,true,0" & return & "dsr,true,0" & return & "dcd,true,0" & return into sG["events"]
end sbGhostOpen

-- The recording's board lives pDt seconds: it starts a second after its
-- port opened or its DTR came on, and then reads as often as it was told
command sbGhostStep pDt
   local tTarget, tWhen, tWhat, tLine, tWait
   if sG["lost"] is true then
      exit sbGhostStep
   end if
   put sG["clock"] + pDt into tTarget
   repeat 400 times
      put empty into tWhat
      put tTarget into tWhen
      if sG["bootAt"] >= 0 and sG["bootAt"] <= tWhen then
         put sG["bootAt"] into tWhen
         put "boot" into tWhat
      end if
      if sG["readingAt"] >= 0 and sG["readingAt"] <= tWhen then
         put sG["readingAt"] into tWhen
         put "reading" into tWhat
      end if
      if tWhat is empty then
         exit repeat
      end if
      put tWhen into sG["clock"]
      if tWhat is "boot" then
         put -1 into sG["bootAt"]
         put true into sG["booted"]
         sbGhostPrint "READY serialxt simulated board"
      else
         add 1 to sG["n"]
         put sbGhostLine(sG["clock"], sG["n"], sG["led"]) into tLine
         sbGhostPrint tLine
      end if
      if sG["rate"] > 0 then
         -- a board asked for readings faster than its line carries them
         -- sends each as the one before it has gone: 960 letters a second
         put sG["rate"] / 1000 into tWait
         if tWhat is "reading" then
            put max(tWait, (the number of chars of tLine + 2) / 960) into tWait
         end if
         put sG["clock"] + tWait into sG["readingAt"]
      else
         put -1 into sG["readingAt"]
      end if
   end repeat
   put tTarget into sG["clock"]
end sbGhostStep

-- The board's reading pSeconds after its port opened: the simulated
-- board's own sums (serialxt's shim, board_reading), which the drive test
-- holds this to
function sbGhostLine pSeconds, pN, pLed
   local tTenths, tLight
   put 180 + trunc(80 * sbGhostWave(pSeconds, 60) + 0.5) into tTenths
   put 200 + trunc(600 * sbGhostWave(pSeconds, 17) + 0.5) into tLight
   return "n=" & pN && "temp=" & (tTenths div 10) & "." & (tTenths mod 10) && "light=" & tLight && "led=" & pLed
end sbGhostLine

-- A value that rises and falls evenly between 0 and 1, once a pPeriod
function sbGhostWave pSeconds, pPeriod
   local tPhase
   put pSeconds / pPeriod into tPhase
   subtract trunc(tPhase) from tPhase
   if tPhase < 0.5 then
      return tPhase * 2
   end if
   return 2 - tPhase * 2
end sbGhostWave

-- What the board prints reaches the port whole when the port is at the
-- board's speed, and as rubbish when it is not: every byte damaged, and
-- each one a framing error
command sbGhostPrint pLine
   local tLength, tI, tOut
   put the number of chars of pLine + 2 into tLength
   add tLength to sG["in"]
   if sG["baud"] is kSbBoardBaud then
      put pLine & return after sG["lines"]
      exit sbGhostPrint
   end if
   put empty into tOut
   repeat with tI = 1 to tLength
      put (sG["seed"] * 75 + 74) mod 65537 into sG["seed"]
      put char (sG["seed"] mod 24) + 1 of kSbRubbish after tOut
   end repeat
   add tLength to sG["framing"]
   put tOut & return after sG["lines"]
   put "framing,false," & tLength & return after sG["events"]
end sbGhostPrint

-- A line sent to the recording's board. It answers as the simulated board
-- does; one that is starting, or hears another speed, makes nothing of it.
function sbGhostSend pLine
   local tRate
   if sG["lost"] is true then
      put "the port is gone (the recording's board was unplugged); close it" into sG["error"]
      return false
   end if
   add the number of chars of pLine + 1 to sG["out"]
   if sG["booted"] is not true or sG["baud"] is not kSbBoardBaud or pLine is empty then
      return true
   end if
   if pLine is "PING" then
      sbGhostPrint "PONG"
   else if pLine is "ID" then
      sbGhostPrint "ID serialxt simulated board 1"
   else if pLine is "LED ON" then
      put 1 into sG["led"]
      sbGhostPrint "OK LED ON"
   else if pLine is "LED OFF" then
      put 0 into sG["led"]
      sbGhostPrint "OK LED OFF"
   else if pLine is "LED?" then
      if sG["led"] is 1 then
         sbGhostPrint "LED ON"
      else
         sbGhostPrint "LED OFF"
      end if
   else if pLine begins with "RATE " then
      put char 6 to -1 of pLine into tRate
      if matchText(tRate, "^[0-9]{1,6}$") and (tRate + 0 is 0 or (tRate >= 10 and tRate <= 60000)) then
         put tRate + 0 into sG["rate"]
         if sG["rate"] > 0 then
            put sG["clock"] + sG["rate"] / 1000 into sG["readingAt"]
         else
            put -1 into sG["readingAt"]
         end if
         sbGhostPrint "OK RATE" && sG["rate"]
      else
         sbGhostPrint "ERR RATE takes 0, or 10 to 60000 milliseconds"
      end if
   else if pLine begins with "ECHO " then
      sbGhostPrint char 6 to -1 of pLine
   else if pLine is "HELP" then
      sbGhostPrint "COMMANDS PING, ID, LED ON, LED OFF, LED?, RATE ms, ECHO text, HELP"
   else
      sbGhostPrint "ERR unknown command:" && pLine
   end if
   return true
end sbGhostSend

function sbGhostLines
   local tLines
   put sG["lines"] into tLines
   put empty into sG["lines"]
   return tLines
end sbGhostLines

function sbGhostEvents
   local tEvents
   put sG["events"] into tEvents
   put empty into sG["events"]
   return tEvents
end sbGhostEvents

function sbGhostSignals
   local tSig
   put (sG["lost"] is not true) into tSig["cts"]
   put tSig["cts"] into tSig["dsr"]
   put tSig["cts"] into tSig["dcd"]
   put (sG["ring"] is true and sG["lost"] is not true) into tSig["ring"]
   put (sG["dtr"] is true) into tSig["dtr"]
   put (sG["rts"] is true) into tSig["rts"]
   put false into tSig["break"]
   return tSig
end sbGhostSignals

function sbGhostStatus
   local tCounts
   put (sG["lost"] is not true) into tCounts["connected"]
   put sG["in"] into tCounts["bytesRead"]
   put sG["out"] into tCounts["bytesWritten"]
   put sG["framing"] into tCounts["framingErrors"]
   put 0 into tCounts["parityErrors"]
   put 0 into tCounts["bytesLost"]
   put 0 into tCounts["breaks"]
   put false into tCounts["full"]
   put empty into tCounts["lostReason"]
   if sG["lost"] is true then
      put "the recording's board was unplugged" into tCounts["lostReason"]
   end if
   return tCounts
end sbGhostStatus

-- DTR coming on is what restarts a board
function sbGhostSetLine pWhich, pOn
   if sG["lost"] is true then
      put "the port is gone (the recording's board was unplugged); close it" into sG["error"]
      return false
   end if
   if pWhich is "dtr" then
      if pOn is true and sG["dtr"] is not true then
         put false into sG["booted"]
         put sG["clock"] + 1 into sG["bootAt"]
         put -1 into sG["readingAt"]
         put 1000 into sG["rate"]
         put 0 into sG["led"]
         put 0 into sG["n"]
      end if
      put (pOn is true) into sG["dtr"]
   else
      put (pOn is true) into sG["rts"]
   end if
   return true
end sbGhostSetLine

function sbGhostInject pWhat
   if sG["lost"] is true then
      put "the port is gone (the recording's board was unplugged); close it" into sG["error"]
      return false
   end if
   switch pWhat
      case "ring on"
         if sG["ring"] is not true then
            put "ring,true,0" & return after sG["events"]
         end if
         put true into sG["ring"]
         break
      case "ring off"
         if sG["ring"] is true then
            put "ring,false,0" & return after sG["events"]
         end if
         put false into sG["ring"]
         break
      case "unplug"
         put true into sG["lost"]
         put "lost,false,0" & return after sG["events"]
         break
   end switch
   return true
end sbGhostInject

-- ===== Drawing ==============================================================

command sbRender
   add 1 to sFrames
   lock screen
   sbShowChip
   if sDirtyPlot is true then
      sbShowPlot
   end if
   if sDirtyLog is true then
      sbShowMonitor
   end if
   sbShowBoard
   sbShowLines
   sbShowCounts
   sbShowOver
   sbShowStatus
   unlock screen
end sbRender

-- The line over the stage: what plays, and how far it has got
command sbShowChip
   local tWords, tSecs, tRight
   if sTrouble is not empty then
      put "Stopped" into tWords
   else if sScene > 0 then
      put "Scene" && sScene into tWords
      if sTour is true then
         put " of" && kSbScenes after tWords
      end if
      put ":" && item sScene of kSbSceneNames after tWords
   else
      put "Hands on" into tWords
   end if
   if sPaused is true and sTrouble is empty then
      put "Paused  -  " before tWords
   end if
   set the text of field "sbChip" to tWords
   if sScene > 0 then
      put item sScene of kSbSceneSecs into tSecs
      put (kSbBoardL + 1) + round((kSbBoardR - kSbBoardL - 1) * min(1, sSceneT / tSecs)) into tRight
      set the rect of graphic "sbBarFill" to kSbBoardL, 110, tRight, 114
   end if
   set the visible of graphic "sbBarFill" to (sScene > 0)
   set the visible of graphic "sbBarTrack" to (sScene > 0)
end sbShowChip

command sbShowPlot
   put false into sDirtyPlot
   sbTrace "sbTrace1", sPts1
   sbTrace "sbTrace2", sPts2
   if sName1 is empty then
      set the text of field "sbSeries1" to empty
   else
      set the text of field "sbSeries1" to sName1 && sValue1 & "    " & sbRangeWords(sPts1)
   end if
   if sName2 is empty then
      set the text of field "sbSeries2" to empty
   else
      set the text of field "sbSeries2" to sName2 && sValue2 & "    " & sbRangeWords(sPts2)
   end if
end sbShowPlot

-- The least and the most of a trace's readings, "least,most"
function sbRangeOf pPts
   local tMin, tMax, tV
   put line 1 of pPts into tMin
   put tMin into tMax
   repeat for each line tV in pPts
      if tV < tMin then
         put tV into tMin
      end if
      if tV > tMax then
         put tV into tMax
      end if
   end repeat
   return tMin & comma & tMax
end sbRangeOf

function sbRangeWords pPts
   local tRange
   if pPts is empty then
      return empty
   end if
   put sbRangeOf(pPts) into tRange
   return item 1 of tRange && "to" && item 2 of tRange
end sbRangeWords

-- One trace: the readings kept, the newest at the plot's right edge and
-- each older one a step to its left, between the least and the most of
-- them
command sbTrace pName, pPts
   local tCount, tRange, tMin, tSpan, tV, tI, tX, tY, tPoints, tW, tH
   put the number of lines of pPts into tCount
   if tCount < 2 then
      set the visible of graphic pName to false
      exit sbTrace
   end if
   put sbRangeOf(pPts) into tRange
   put item 1 of tRange into tMin
   put item 2 of tRange - tMin into tSpan
   if tSpan < 0.000001 then
      -- readings that are all the same draw a level line across the middle
      put 1 into tSpan
      subtract 0.5 from tMin
   end if
   put kSbPlotR - kSbPlotL into tW
   put kSbPlotB - kSbPlotT into tH
   put 0 into tI
   put empty into tPoints
   repeat for each line tV in pPts
      add 1 to tI
      put kSbPlotR - (tCount - tI) * tW / (kSbPlotPoints - 1) into tX
      put kSbPlotB - (tV - tMin) / tSpan * tH into tY
      put round(tX) & comma & round(tY) & return after tPoints
   end repeat
   delete the last char of tPoints
   set the points of graphic pName to tPoints
   set the visible of graphic pName to true
end sbTrace

command sbShowMonitor
   local tCount
   put false into sDirtyLog
   put the number of lines of sLog into tCount
   set the text of field "sbMonitor" to line max(1, tCount - kSbMonitorLines + 1) to tCount of sLog
end sbShowMonitor

-- The drawing of the board: its lamp lit by what the board last SAID, never
-- by what it was asked
command sbShowBoard
   local tWords
   if sLed is 1 and sLost is not true and sOpen is true then
      set the backgroundColor of graphic "sbLed" to kSbAccent
      set the foregroundColor of graphic "sbLed" to kSbAccent
      set the blendLevel of graphic "sbLedHalo" to 55
      set the text of field "sbLedTag" to "LED on"
   else
      set the backgroundColor of graphic "sbLed" to kSbOff
      set the foregroundColor of graphic "sbLed" to kSbOff
      set the blendLevel of graphic "sbLedHalo" to 100
      set the text of field "sbLedTag" to "LED off"
   end if
   sbLamp "sbRx", (sRxGlow > 0), kSbGood
   sbLamp "sbTx", (sTxGlow > 0), kSbCool
   if sPortName is empty then
      put "no port" into tWords
   else if sGhost is true then
      put "a recording" into tWords
   else
      put sPortName into tWords
   end if
   set the text of field "sbPortName" to tWords
   if sOpen is not true then
      put "closed" into tWords
   else if sLost is true then
      put "gone" into tWords
   else
      put sPortShape into tWords
   end if
   set the text of field "sbPortShape" to tWords
   if sReadings is 0 or sReadings is empty then
      put "no reading yet" into tWords
   else if sReadingN is not empty then
      put "reading" && sReadingN into tWords
   else
      put sReadings && "readings" into tWords
   end if
   set the text of field "sbReadingN" to tWords
   set the label of button "sbLedBtn" to sbLedLabel()
end sbShowBoard

function sbLedLabel
   if sLed is 1 then
      return "LED off"
   end if
   return "LED on"
end sbLedLabel

command sbLamp pName, pOn, pColor
   if pOn is true then
      set the backgroundColor of graphic pName to pColor
      set the foregroundColor of graphic pName to pColor
   else
      set the backgroundColor of graphic pName to kSbOff
      set the foregroundColor of graphic pName to kSbOff
   end if
end sbLamp

-- The four lines the far end owns are lamps; the two this end owns are
-- buttons, lit while they are on
command sbShowLines
   local tLive
   put (sOpen is true and sLost is not true) into tLive
   sbLamp "sbCts", (tLive and sSig["cts"] is true), kSbGood
   sbLamp "sbDsr", (tLive and sSig["dsr"] is true), kSbGood
   sbLamp "sbDcd", (tLive and sSig["dcd"] is true), kSbGood
   sbLamp "sbRi", (tLive and sSig["ring"] is true), kSbAccent
   sbLit "sbDtr", (tLive and sSig["dtr"] is true)
   sbLit "sbRts", (tLive and sSig["rts"] is true)
   sbLit "sbRing", (tLive and sRingOn is true)
   if sOpen is not true or sLost is true then
      set the label of button "sbUnplug" to "Plug in"
   else
      set the label of button "sbUnplug" to "Unplug"
   end if
   sbLit "sbUnplug", (sOpen is not true or sLost is true)
end sbShowLines

command sbShowCounts
   local tWords, tBad
   if sOpen is not true or sCounts["bytesRead"] is empty then
      set the text of field "sbCounts" to "in: nothing yet" & return & "out: nothing yet"
      set the text of field "sbErrors" to empty
      exit sbShowCounts
   end if
   put "in:" && sCounts["bytesRead"] && "bytes," && sLinesIn && "lines" & return \
         & "out:" && sCounts["bytesWritten"] && "bytes," && sLinesOut && "lines" & return \
         & "events:" && sEvents into tWords
   set the text of field "sbCounts" to tWords
   put sCounts["framingErrors"] + sCounts["parityErrors"] + sCounts["bytesLost"] into tBad
   put "framing" && sCounts["framingErrors"] & ", parity" && sCounts["parityErrors"] & ", lost" && sCounts["bytesLost"] into tWords
   set the text of field "sbErrors" to tWords
   if tBad > 0 then
      set the foregroundColor of field "sbErrors" to kSbBad
   else
      set the foregroundColor of field "sbErrors" to kSbSoft
   end if
end sbShowCounts

-- Words over the plot when nothing can be drawn, and why. The traces are
-- put away while the words are up (they would show round the words' box as
-- cut ends), and come back with their readings when the words go.
command sbShowOver
   local tWords
   put empty into tWords
   if sOpen is not true then
      put "NO PORT IS OPEN" & return & sOpenWhy into tWords
   else if sLost is true then
      put "UNPLUGGED" & return & "The port said so once, as a lost event:" && sLostWhy & "." into tWords
   else if sPortName is kSbBoardPort and sPortBaud is not kSbBoardBaud then
      put "WRONG SPEED" & return & "The port is at" && sPortBaud && "baud and the board at" && kSbBoardBaud & ": every byte arrives damaged." into tWords
   else if sPortName is kSbBoardPort and sRate is empty then
      put "THE BOARD IS STARTING" & return & "It speaks a second after its port opens, as an Arduino does." into tWords
   end if
   if tWords is empty then
      if the visible of field "sbOver" then
         set the visible of field "sbOver" to false
         sbShowPlot
      end if
   else
      set the text of field "sbOver" to tWords
      set the textStyle of line 1 of field "sbOver" to "bold"
      set the visible of field "sbOver" to true
      set the visible of graphic "sbTrace1" to false
      set the visible of graphic "sbTrace2" to false
   end if
end sbShowOver

-- The footer: what is open, or what is missing
command sbShowStatus
   local tWords, tColor
   put kSbSoft into tColor
   if sTrouble is not empty then
      put "The window stopped on an error:" && sbEngineSays(sTrouble) into tWords
      put kSbBad into tColor
   else if sGhost is true then
      put "A recording plays, and no port is open:" && sWhyShort into tWords
      put kSbAccent into tColor
   else if sOpen is not true then
      put sVersion & ". Could not open" && sPortName & ":" && sOpenWhy into tWords
      put kSbBad into tColor
   else if sLost is true then
      put sVersion & "." && sPortName && "is gone:" && sLostWhy & ". Plug in opens it again." into tWords
      put kSbBad into tColor
   else if sPortSim is true then
      put sVersion & "." && sPortName && "is open at" && sPortBaud && "baud. Nothing is plugged in: this port is simulated." into tWords
   else
      put sVersion & "." && sPortName && "is open at" && sPortBaud && "baud, and is sent only what you type or click." into tWords
   end if
   set the text of field "sbStatus" to tWords
   set the foregroundColor of field "sbStatus" to tColor
end sbShowStatus

-- The side's buttons: the playing scene lit, the tour's and the pause's
-- words, and what the scene shows
command sbShowScenes
   local tI
   lock screen
   repeat with tI = 1 to kSbScenes
      sbLit "sbScene" & tI, (tI is sScene)
   end repeat
   if sTour is true then
      set the label of button "sbTour" to "Stop the tour"
   else
      set the label of button "sbTour" to "Play them all"
   end if
   sbLit "sbTour", (sTour is true)
   if sPaused is true then
      set the label of button "sbPause" to "Resume"
   else
      set the label of button "sbPause" to "Pause"
   end if
   sbLit "sbPause", (sPaused is true)
   set the text of field "sbAbout" to sbAbout(sScene)
   sbShowBaud
   unlock screen
end sbShowScenes

-- The speed buttons: the open port's speed lit, or with no port the speed
-- the next one opens at
command sbShowBaud
   local tI, tLit
   put sBaud into tLit
   if sOpen is true then
      put sPortBaud into tLit
   end if
   repeat with tI = 1 to the number of items of kSbBauds
      sbLit "sbBaud" & tI, (item tI of kSbBauds is tLit)
   end repeat
end sbShowBaud

-- The list of ports: the simulated board first, then this computer's own
-- (the first four), then the loopback plug, or how many more there are
command sbListPorts
   local tRows, tName, tInfo, tWhat, tReal, tShown, tMore
   put empty into sPortList
   put empty into tRows
   if sGhost is true then
      put "the simulated board (a recording)" into tRows
      put kSbBoardPort into sPortList
      set the text of field "sbPortsKey" to "install serialxt to list real ports"
   else
      set the text of field "sbPortsKey" to "click one to open it at the speed below"
      put kSbBoardPort & "   the simulated board" & return into tRows
      put kSbBoardPort & return into sPortList
      put serialPorts() into tReal
      filter tReal without empty
      put 0 into tShown
      repeat for each line tName in tReal
         if tShown >= kSbPortRows - 2 then
            exit repeat
         end if
         add 1 to tShown
         put serialPortInfo(tName) into tInfo
         put tInfo["description"] into tWhat
         if tWhat is empty then
            put tInfo["product"] into tWhat
         end if
         if tWhat is empty then
            put tInfo["transport"] into tWhat
         end if
         put sbShort(sbPrintable(tName & "   " & tWhat), 42) & return after tRows
         put tName & return after sPortList
      end repeat
      put the number of lines of tReal - tShown into tMore
      if tMore > 0 then
         put "and" && tMore && "more: serialPorts() lists them all" after tRows
      else
         put kSbLoopPort & "   sends back what it is sent" after tRows
         put kSbLoopPort after sPortList
      end if
   end if
   set the text of field "sbPorts" to tRows
   sbShowPorts
end sbListPorts

function sbShort pWords, pChars
   if the number of chars of pWords > pChars then
      return char 1 to pChars - 3 of pWords & "..."
   end if
   return pWords
end sbShort

-- The open port's row is the chosen one
command sbShowPorts
   local tRow
   put 0 into tRow
   if sOpen is true and sPortName is not empty then
      set the wholeMatches to true
      put lineOffset(sPortName, sPortList) into tRow
   end if
   set the hilitedLine of field "sbPorts" to tRow
end sbShowPorts

-- A button lit (the accent, dark words) or not
command sbLit pName, pOn
   if pOn is true then
      set the backgroundColor of button pName to kSbAccent
      set the foregroundColor of button pName to kSbOnText
   else
      set the backgroundColor of button pName to kSbButton
      set the foregroundColor of button pName to kSbInk
   end if
end sbLit

-- ===== For the tests ========================================================

-- Stops the clock's loop and starts the show again from the board's first
-- moment: the port is opened afresh, so a simulated board's clock starts
-- at nothing and moves only as sbTestStep moves it
command sbTestBegin
   if sMyStack is not empty then
      set the defaultStack to sMyStack
   end if
   put false into sRunning
   add 1 to sGen
   put false into sPaused
   put true into sTour
   put 0 into sClock
   put 0 into sPortsAt
   put empty into sLog
   put empty into sPortName
   sbOpenPort kSbBoardPort, kSbBoardBaud
   sbListPorts
   sbGo 1
   sbRender
end sbTestBegin

-- Moves the show on by pSeconds, a frame at a time, drawing each frame
command sbTestStep pSeconds
   local tSteps, tI
   if sMyStack is not empty then
      set the defaultStack to sMyStack
   end if
   put max(1, round(pSeconds * 1000 / kSbFrameMs)) into tSteps
   repeat with tI = 1 to tSteps
      sbAdvance kSbFrameMs / 1000
   end repeat
end sbTestStep

-- Starts the clock's loop again after sbTestBegin
command sbTestEnd
   if sMyStack is not empty then
      set the defaultStack to sMyStack
   end if
   put true into sRunning
   add 1 to sGen
   put the milliseconds into sClockMs
   send ("sbFrame" && sGen) to me in kSbFrameMs milliseconds
end sbTestEnd

function sbState
   local tState
   put kSbUiVersion into tState["uiVersion"]
   put sScene into tState["scene"]
   put sSceneT into tState["sceneTime"]
   put sStep into tState["step"]
   put sTour into tState["tour"]
   put sPaused into tState["paused"]
   put sRunning into tState["running"]
   put sFrames into tState["frames"]
   put sClock into tState["clock"]
   put sHave into tState["have"]
   put sGhost into tState["ghost"]
   put sWhyNot into tState["whyNot"]
   put sHold into tState["hold"]
   put sVersion into tState["version"]
   put sTrouble into tState["trouble"]
   put sPort into tState["port"]
   put sOpen into tState["open"]
   put sPortName into tState["portName"]
   put sPortBaud into tState["portBaud"]
   put sPortSim into tState["portSim"]
   put sPortShape into tState["portShape"]
   put sOpenWhy into tState["openWhy"]
   put sLost into tState["lost"]
   put sLostWhy into tState["lostWhy"]
   put sSig["cts"] into tState["cts"]
   put sSig["dsr"] into tState["dsr"]
   put sSig["dcd"] into tState["dcd"]
   put sSig["ring"] into tState["ring"]
   put sSig["dtr"] into tState["dtr"]
   put sSig["rts"] into tState["rts"]
   put sRingOn into tState["ringSet"]
   put sRate into tState["rate"]
   put sCounts["bytesRead"] into tState["bytesRead"]
   put sCounts["bytesWritten"] into tState["bytesWritten"]
   put sCounts["framingErrors"] into tState["framingErrors"]
   put sLinesIn into tState["linesIn"]
   put sLinesOut into tState["linesOut"]
   put sEvents into tState["events"]
   put sName1 into tState["name1"]
   put sName2 into tState["name2"]
   put sValue1 into tState["value1"]
   put sValue2 into tState["value2"]
   put the number of lines of sPts1 into tState["points1"]
   put the number of lines of sPts2 into tState["points2"]
   put sLed into tState["led"]
   put sReadingN into tState["readingN"]
   put sReadings into tState["readings"]
   put sLog into tState["log"]
   put sPortList into tState["portList"]
   put sBaud into tState["baud"]
   return tState
end sbState

-- ===== Building the window ==================================================

command sbBuild
   local tI, tX, tY, tWasQuiet
   -- Built with messages locked. In the IDE every scripted create, rename
   -- and delete sends an engine message that runs the IDE's own script
   -- (the suite's engine note 5.15), and a window of this many controls
   -- held OXT-Beyond's IDE for most of a minute that way. Nothing here
   -- asks a question or needs an engine message, and the caller's lock is
   -- given back at the end.
   put the lockMessages into tWasQuiet
   lock screen
   lock messages
   sbClear
   set the width of this stack to kSbW
   set the height of this stack to kSbH
   -- Then centred on the screen: a new stack is 32,32,288,288 and a size
   -- set keeps its centre (engine note 5.18), which would put this
   -- window's left edge far off the screen.
   set the loc of this stack to the screenLoc
   set the resizable of this stack to false
   set the label of this stack to "Serial Bench - OXT-Beyond"
   set the backgroundColor of this stack to kSbPage
   set the foregroundColor of this stack to kSbInk
   set the textSize of this stack to 13
   set the backgroundColor of this card to kSbPage
   set the foregroundColor of this card to kSbInk

   -- the header: OXT-Beyond, the demo's name, what it does, whose it is
   put kSbPage into sGround
   sbLabel "sbBrand", "OXT-BEYOND", 11, kSbAccent, "bold", 20, 6, 400, 26
   sbLabel "sbTitle", "Serial Bench", 22, kSbInk, "bold", 20, 24, 560, 60
   sbLabel "sbSub", "Serial ports from xTalk with serialxt: a board's readings drawn as they arrive, its answers in a monitor, its lines as lamps.", 12, kSbSoft, "plain", 20, 60, 940, 82
   sbLabel "sbByline", "an xTalk Suite demo", 12, kSbSoft, "plain", 880, 30, kSbSideR, 52
   set the textAlign of field "sbByline" to "right"

   -- the stage: the plot and the board above, the monitor below
   put kSbPanel into sGround
   sbRect "sbStage", kSbPanel, kSbStageL, kSbStageT, kSbStageR, kSbStageB
   sbLabel "sbCapBoard", "THE BOARD", 11, kSbAccent, "bold", 30, 90, 300, 110
   sbLabel "sbChip", empty, 11, kSbSoft, "plain", 300, 90, kSbBoardR, 110
   set the textAlign of field "sbChip" to "right"
   sbRect "sbBarTrack", kSbButton, kSbBoardL, 110, kSbBoardR, 114
   sbRect "sbBarFill", kSbAccent, kSbBoardL, 110, kSbBoardL + 1, 114

   -- the plot
   sbRect "sbPlot", kSbWell, 30, 118, 556, 330
   sbRect "sbGrid1", kSbLine, kSbPlotL, kSbPlotT, kSbPlotR, kSbPlotT + 1
   sbRect "sbGrid2", kSbLine, kSbPlotL, (kSbPlotT + kSbPlotB) div 2, kSbPlotR, (kSbPlotT + kSbPlotB) div 2 + 1
   sbRect "sbGrid3", kSbLine, kSbPlotL, kSbPlotB, kSbPlotR, kSbPlotB + 1
   sbLine "sbTrace2", kSbCool
   sbLine "sbTrace1", kSbAccent
   sbLabel "sbSeries1", empty, 11, kSbAccent, "bold", 40, 124, 292, 144
   sbLabel "sbSeries2", empty, 11, kSbCool, "bold", 294, 124, 546, 144
   set the textAlign of field "sbSeries2" to "right"
   set the backgroundColor of field "sbSeries1" to kSbWell
   set the backgroundColor of field "sbSeries2" to kSbWell
   sbText "sbOver", empty, 12, kSbInk, 74, 198, 512, 272
   set the textAlign of field "sbOver" to "center"
   set the opaque of field "sbOver" to true
   set the backgroundColor of field "sbOver" to kSbWell
   set the visible of field "sbOver" to false

   -- the board: a plug, a chip, a lamp, and two that blink as bytes move
   sbRoundRect "sbPcb", kSbBoardFill, kSbBoardL, 118, kSbBoardR, 262
   set the lineSize of graphic "sbPcb" to 2
   set the foregroundColor of graphic "sbPcb" to kSbBoardEdge
   sbRect "sbUsb", kSbPlug, kSbBoardL - 8, 172, kSbBoardL + 20, 206
   sbRect "sbMcu", kSbChipFill, 620, 164, 700, 212
   sbOval "sbLedHalo", kSbAccent, 714, 128, 754, 168
   set the blendLevel of graphic "sbLedHalo" to 100
   sbOval "sbLed", kSbOff, 724, 138, 744, 158
   sbLabel "sbLedTag", "LED off", 9, kSbInk, "plain", 700, 170, 764, 188
   set the textAlign of field "sbLedTag" to "center"
   set the backgroundColor of field "sbLedTag" to kSbBoardFill
   sbOval "sbRx", kSbOff, 604, 232, 616, 244
   sbLabel "sbRxTag", "RX", 9, kSbInk, "plain", 620, 229, 650, 247
   set the backgroundColor of field "sbRxTag" to kSbBoardFill
   sbOval "sbTx", kSbOff, 668, 232, 680, 244
   sbLabel "sbTxTag", "TX", 9, kSbInk, "plain", 684, 229, 714, 247
   set the backgroundColor of field "sbTxTag" to kSbBoardFill
   sbLabel "sbPortName", empty, 11, kSbInk, "bold", kSbBoardL, 266, kSbBoardR, 286
   sbLabel "sbPortShape", empty, 9, kSbSoft, "plain", kSbBoardL, 286, kSbStageR - 1, 304
   sbLabel "sbReadingN", empty, 10, kSbSoft, "plain", kSbBoardL, 306, kSbBoardR, 326

   -- the lines: four lamps the far end owns, two buttons this end owns,
   -- and the two things only a simulated port lets a window do
   sbLabel "sbCapLines", "LINES", 10, kSbSoft, "bold", 30, 340, 80, 360
   repeat with tI = 1 to 4
      put 84 + (tI - 1) * 82 into tX
      sbOval "sb" & item tI of "Cts,Dsr,Dcd,Ri", kSbOff, tX, 344, tX + 12, 356
      sbLabel "sbTag" & tI, item tI of "CTS,DSR,DCD,RING", 10, kSbSoft, "plain", tX + 16, 340, tX + 66, 360
   end repeat
   sbButton "sbDtr", "DTR", 420, 338, 484, 362
   sbButton "sbRts", "RTS", 490, 338, 554, 362
   sbButton "sbRing", "Ring", kSbBoardL, 338, 660, 362
   sbButton "sbUnplug", "Unplug", 668, 338, kSbBoardR, 362

   -- the monitor, and the line that sends
   sbRect "sbSplit", kSbLine, kSbStageL + 14, 368, kSbStageR - 14, 369
   sbLabel "sbCapMon", "THE MONITOR", 11, kSbAccent, "bold", 30, 372, 150, 392
   sbLabel "sbMonKey", "< from the device    > to it    * an event    ! a refusal", 10, kSbSoft, "plain", 152, 372, 556, 392
   set the textAlign of field "sbMonKey" to "right"
   sbText "sbMonitor", empty, 11, kSbInk, 30, 394, 556, 542
   set the textFont of field "sbMonitor" to sbMonoFont()
   set the dontWrap of field "sbMonitor" to true
   sbWell "sbMonitor"
   sbEntry "sbEntry", 30, 550, 470, 578
   sbButton "sbSendBtn", "Send", 478, 550, 556, 578

   -- beside the monitor: ask the board, and the port's counts
   sbLabel "sbCapAsk", "ASK THE BOARD", 11, kSbAccent, "bold", kSbBoardL, 372, kSbBoardR, 392
   sbButton "sbPing", "PING", kSbBoardL, 394, 668, 418
   sbButton "sbId", "ID", 674, 394, kSbBoardR, 418
   sbButton "sbLedBtn", "LED on", kSbBoardL, 424, 668, 448
   sbButton "sbHelp", "HELP", 674, 424, kSbBoardR, 448
   sbButton "sbSlow", "Slower", kSbBoardL, 454, 668, 478
   sbButton "sbFast", "Faster", 674, 454, kSbBoardR, 478
   sbText "sbCounts", empty, 10, kSbSoft, kSbBoardL, 484, kSbBoardR + 10, 540
   set the dontWrap of field "sbCounts" to true
   sbLabel "sbCapErrors", "ERRORS", 10, kSbSoft, "bold", kSbBoardL, 542, kSbBoardR, 560
   sbLabel "sbErrors", empty, 10, kSbSoft, "plain", kSbBoardL, 560, kSbBoardR + 10, 580

   -- the side: scenes, what this shows, the ports
   put kSbPage into sGround
   sbLabel "sbCapScenes", "SCENES", 11, kSbAccent, "bold", kSbSideL, 86, kSbSideR, 106
   repeat with tI = 1 to kSbScenes
      put 108 + (tI - 1) * 30 into tY
      sbButton "sbScene" & tI, tI & ".  " & item tI of kSbSceneNames, kSbSideL, tY, kSbSideR, tY + 26
   end repeat
   sbButton "sbTour", "Play them all", kSbSideL, 260, kSbSideL + 140, 284
   sbButton "sbPause", "Pause", kSbSideL + 148, 260, kSbSideR, 284
   sbLabel "sbCapAbout", "WHAT THIS SHOWS", 11, kSbAccent, "bold", kSbSideL, 292, kSbSideR, 312
   sbText "sbAbout", empty, 12, kSbInk, kSbSideL, 314, kSbSideR, 416
   sbLabel "sbCapPorts", "PORTS", 11, kSbAccent, "bold", kSbSideL, 420, kSbSideL + 60, 440
   sbLabel "sbPortsKey", "click one to open it at the speed below", 10, kSbSoft, "plain", kSbSideL + 60, 420, kSbSideR, 440
   set the textAlign of field "sbPortsKey" to "right"
   sbList "sbPorts", kSbSideL, 442, kSbSideR, 556
   repeat with tI = 1 to the number of items of kSbBauds
      put kSbSideL + (tI - 1) * 73 into tX
      sbButton "sbBaud" & tI, item tI of kSbBauds, tX, 562, tX + 69, 584
   end repeat

   -- the footer: what is open, or what is missing
   sbLabel "sbStatus", empty, 11, kSbSoft, "plain", kSbStageL, 594, kSbSideR, 614
   set the lockMessages to tWasQuiet
   unlock screen
end sbBuild

-- Remove what an earlier build made (and only that): every control this
-- stack makes is named sb...
command sbClear
   local tI
   repeat with tI = the number of controls of this card down to 1
      if the short name of control tI of this card begins with "sb" then
         delete control tI of this card
      end if
   end repeat
end sbClear

function sbMonoFont
   if the platform is "MacOS" then
      return "Menlo"
   else if the platform is "Win32" then
      return "Consolas"
   end if
   return "DejaVu Sans Mono"
end sbMonoFont

-- A field nobody types into, every colour its own. A line is given a
-- height, half again its size: left to the font, a line is as tall as the
-- system that BUILT the stack wanted, and on Windows the tops of capitals
-- were cut off (the Render3D Tour, 2026-11-21).
command sbField pName, pSize, pColor
   create field pName
   set the lockText of field pName to true
   set the traversalOn of field pName to false
   set the opaque of field pName to false
   set the showBorder of field pName to false
   set the threeD of field pName to false
   set the borderWidth of field pName to 0
   set the vScrollbar of field pName to false
   set the hScrollbar of field pName to false
   set the autoHilite of field pName to false
   set the listBehavior of field pName to false
   set the textSize of field pName to pSize
   set the textStyle of field pName to "plain"
   set the fixedLineHeight of field pName to true
   set the textHeight of field pName to round(pSize * 1.5)
   set the foregroundColor of field pName to pColor
   -- its ground is not painted (the field is see-through), but it names
   -- the colour it sits on, so that its words can be held to that colour
   set the backgroundColor of field pName to sGround
   set the hiliteColor of field pName to kSbButton
   set the borderColor of field pName to kSbLine
end sbField

-- One line of words. The engine lays a field's first line out 6 pixels
-- above its top margin (engine note 5.19): 6 brings the line to the field's
-- top edge, and half of the room the field has beyond its line centres it.
command sbLabel pName, pWords, pSize, pColor, pStyle, pL, pT, pR, pB
   sbField pName, pSize, pColor
   set the dontWrap of field pName to true
   set the textStyle of field pName to pStyle
   set the rect of field pName to pL, pT, pR, pB
   set the margins of field pName to "2," & (6 + max(0, (pB - pT - round(pSize * 1.5)) div 2)) & ",2,1"
   set the text of field pName to pWords
end sbLabel

-- Words that wrap, from the field's top
command sbText pName, pWords, pSize, pColor, pL, pT, pR, pB
   sbField pName, pSize, pColor
   set the dontWrap of field pName to false
   set the rect of field pName to pL, pT, pR, pB
   set the margins of field pName to "2,7,2,1"
   set the text of field pName to pWords
end sbText

-- A sunken box for a field of mono text
command sbWell pName
   set the opaque of field pName to true
   set the backgroundColor of field pName to kSbWell
   set the margins of field pName to "8,10,8,4"
end sbWell

-- A list to click a line of. The ground of the chosen line: off a Mac the
-- engine draws chosen words in the field's ground colour, dark here, so
-- the ground they sit on must be light (the accent); on a Mac they keep
-- their own colour, light, so it must be dark.
command sbList pName, pL, pT, pR, pB
   sbText pName, empty, 11, kSbInk, pL, pT, pR, pB
   set the dontWrap of field pName to true
   sbWell pName
   set the listBehavior of field pName to true
   set the multipleHilites of field pName to false
   set the autoHilite of field pName to true
   if the platform is "MacOS" then
      set the hiliteColor of field pName to kSbLine
   else
      set the hiliteColor of field pName to kSbAccent
   end if
end sbList

-- The one field that is typed into
command sbEntry pName, pL, pT, pR, pB
   sbField pName, 12, kSbInk
   set the lockText of field pName to false
   set the traversalOn of field pName to true
   set the autoHilite of field pName to true
   set the opaque of field pName to true
   set the dontWrap of field pName to true
   set the showBorder of field pName to true
   set the borderWidth of field pName to 1
   set the backgroundColor of field pName to kSbWell
   set the hiliteColor of field pName to kSbLine
   set the textFont of field pName to sbMonoFont()
   set the rect of field pName to pL, pT, pR, pB
   set the margins of field pName to "8," & (6 + max(0, (pB - pT - 2 - 18) div 2)) & ",8,3"
end sbEntry

-- A flat button: lit (the accent) while it is on or chosen, and for the
-- moment it is pressed. Never one that takes the keyboard: a button that
-- was clicked would be pressed again by the space bar (engine note 5.21).
command sbButton pName, pLabel, pL, pT, pR, pB
   create button pName
   set the label of button pName to pLabel
   set the style of button pName to "roundrect"
   set the opaque of button pName to true
   set the showBorder of button pName to false
   set the threeD of button pName to false
   set the shadow of button pName to false
   set the hiliteBorder of button pName to false
   set the showFocusBorder of button pName to false
   set the traversalOn of button pName to false
   set the autoHilite of button pName to true
   set the textSize of button pName to 12
   set the textStyle of button pName to "plain"
   set the backgroundColor of button pName to kSbButton
   set the foregroundColor of button pName to kSbInk
   set the hiliteColor of button pName to kSbAccent
   set the borderColor of button pName to kSbLine
   set the rect of button pName to pL, pT, pR, pB
end sbButton

command sbRect pName, pColor, pL, pT, pR, pB
   create graphic pName
   set the style of graphic pName to "rectangle"
   sbFill pName, pColor
   set the rect of graphic pName to pL, pT, pR, pB
end sbRect

command sbRoundRect pName, pColor, pL, pT, pR, pB
   create graphic pName
   set the style of graphic pName to "roundrect"
   set the roundRadius of graphic pName to 10
   sbFill pName, pColor
   set the rect of graphic pName to pL, pT, pR, pB
end sbRoundRect

command sbOval pName, pColor, pL, pT, pR, pB
   create graphic pName
   set the style of graphic pName to "oval"
   sbFill pName, pColor
   set the antialiased of graphic pName to true
   set the rect of graphic pName to pL, pT, pR, pB
end sbOval

command sbFill pName, pColor
   set the opaque of graphic pName to true
   set the lineSize of graphic pName to 0
   set the backgroundColor of graphic pName to pColor
   set the foregroundColor of graphic pName to pColor
   set the showName of graphic pName to false
end sbFill

-- A trace of the plot: a line through points, with no fill and nothing
-- drawn until it has two readings
command sbLine pName, pColor
   create graphic pName
   set the style of graphic pName to "polygon"
   set the opaque of graphic pName to false
   set the lineSize of graphic pName to 2
   set the antialiased of graphic pName to true
   set the foregroundColor of graphic pName to pColor
   set the backgroundColor of graphic pName to pColor
   set the showName of graphic pName to false
   set the points of graphic pName to (kSbPlotL & comma & kSbPlotB & return & kSbPlotR & comma & kSbPlotB)
   set the visible of graphic pName to false
end sbLine
