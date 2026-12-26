script "SerialGuideExample"
-- guide-example.livecodescript - does the worked example of
-- docs/getting-started.md work?
--
-- The guide's section "An Arduino, start to finish" is a whole stack script,
-- and "Events" under it is the checkEvents handler that script calls. People
-- copy both. This takes the two blocks OUT OF THE GUIDE, as they are printed
-- there, puts them into a stack with the four controls they name, and runs
-- that stack against the simulated board: it must find the board, show its
-- readings, switch its lamp both ways, notice the board unplugged, and close
-- its port. A guide whose example was edited into something that no longer
-- runs fails here, by the check that names what broke.
--
--   SB_GUIDE=<docs/getting-started.md> SB_LCM=<serialxt.lcm> \
--   SB_LIBRARY=<the library, no extension> \
--      LiveCode-Community -ui tests/guide-example.livecodescript
--
-- TWO THINGS ARE CHANGED in the example before it runs, and both are checked
-- to have been there to change:
--
--   * serialFindPorts is replaced by a function that finds nothing. As
--     printed, the example looks for an Arduino, then for any USB port, and
--     opens what it finds. A test has no business with whatever is plugged
--     into the machine it runs on (CLAUDE.md, rule 11), so here it finds
--     nothing and falls back on "sim:board", which is the third thing the
--     example does anyway.
--   * a function is added that returns the example's port, so that this can
--     step the simulated board's clock. The example reads on a timer; this
--     calls its readPort directly after each step, so nothing here depends
--     on the real clock, and the timers the example sets are cancelled at
--     the end.
--
-- Every check prints PASS or FAIL; the last line is GUIDE passed failed, and
-- the exit status is 0 only when failed is 0 and passed is not.
--
-- What this is NOT: a person following the guide in the IDE, or a board.

local sPassed, sFailed

on gdSay pLine
   write pLine & return to stdout
end gdSay

on gdCheck pName, pOk, pDetail
   if pOk is true then
      add 1 to sPassed
      gdSay "PASS " & pName
   else
      add 1 to sFailed
      gdSay "FAIL " & pName & " - " & pDetail
      gdSay "::error title=serialxt guide example::" & pName & " - " & pDetail
   end if
end gdCheck

function gdOneLine pText
   replace return with " | " in pText
   return pText
end gdOneLine

-- The fenced livecodescript blocks of the guide that hold pMust: each as its
-- text, with a NUL after it
function gdBlocks pGuide, pMust
   local tOut, tLine, tIn, tBlock
   put false into tIn
   repeat for each line tLine in pGuide
      if tIn then
         if tLine begins with "```" then
            put false into tIn
            if pMust is in tBlock then
               put tBlock & numToChar(0) after tOut
            end if
         else
            put tLine & return after tBlock
         end if
      else if tLine is "```livecodescript" then
         put true into tIn
         put empty into tBlock
      end if
   end repeat
   return tOut
end gdBlocks

-- How many times pOf is in pText. (offset counts from where it was told
-- to skip to, so the skip is a sum.)
function gdCount pText, pOf
   local tCount, tAt, tSkip
   put 0 into tCount
   put 0 into tSkip
   repeat
      put offset(pOf, pText, tSkip) into tAt
      if tAt is 0 then
         exit repeat
      end if
      add tAt to tSkip
      add 1 to tCount
   end repeat
   return tCount
end gdCount

function gdStatus
   return the text of field "status" of stack "GuideExample"
end gdStatus

function gdPort
   return value("guidePort()", stack "GuideExample")
end gdPort

-- pMs of the simulated board's clock, then the example's own reading handler
command gdStep pMs
   get serialSimStep(gdPort(), pMs)
   send "readPort" to stack "GuideExample"
end gdStep

command gdRun
   local tGuide, tStack, tEvents, tScript, tPort, tLight, tMessage
   put url ("binfile:" & $SB_GUIDE) into tGuide
   replace numToChar(13) with empty in tGuide
   gdCheck "the guide is there", tGuide is not empty, "SB_GUIDE names no file: " & $SB_GUIDE
   if tGuide is empty then
      exit gdRun
   end if
   set the itemDelimiter to numToChar(0)
   put gdBlocks(tGuide, "on setLamp") into tStack
   put gdBlocks(tGuide, "on checkEvents") into tEvents
   gdCheck "the guide has one worked stack script", the number of items in tStack is 1 and "on openStack" is in tStack and "on readPort" is in tStack and "on closeStack" is in tStack, \
         (the number of items in tStack) && "blocks hold setLamp"
   gdCheck "and one checkEvents handler", the number of items in tEvents is 1, (the number of items in tEvents) && "blocks hold checkEvents"
   if sFailed > 0 then
      exit gdRun
   end if
   put item 1 of tStack & return & item 1 of tEvents into tScript
   -- the two changes the header names
   gdCheck "the example looks for a board twice before it settles for the simulated one", gdCount(tScript, "serialFindPorts(") is 2 and quote & "sim:board" & quote is in tScript, \
         gdCount(tScript, "serialFindPorts(") && "calls of serialFindPorts"
   replace "serialFindPorts(" with "guideFindsNothing(" in tScript
   put return & "function guideFindsNothing pText" & return & "   return empty" & return & "end guideFindsNothing" & return after tScript
   put return & "function guidePort" & return & "   return sPort" & return & "end guidePort" & return after tScript

   create invisible stack "GuideExample"
   set the defaultStack to "GuideExample"
   create field "status"
   create scrollbar "light"
   set the style of scrollbar "light" to "progress"
   set the endValue of scrollbar "light" to 1023
   create button "Lamp"
   set the script of stack "GuideExample" to tScript
   gdCheck "the example compiles as a stack's script", the result is empty, gdOneLine(the result)
   if sFailed > 0 then
      exit gdRun
   end if

   send "openStack" to stack "GuideExample"
   put gdPort() into tPort
   gdCheck "openStack opens the simulated board", tPort is an integer and tPort > 0 and line 1 of serialOpenPorts() is (tPort & ",sim:board"), \
         "port [" & tPort & "], open: " & gdOneLine(serialOpenPorts())
   gdCheck "and says it is waiting for it", gdStatus() is "Waiting for the board on sim:board", gdStatus()
   if tPort is not an integer or tPort < 1 then
      exit gdRun
   end if
   send "setLamp true" to stack "GuideExample"
   gdStep 100
   gdCheck "nothing is sent before the board has said a word", serialElementOf(serialStatus(tPort), "bytesWritten") is 0, serialElementOf(serialStatus(tPort), "bytesWritten")

   gdStep 1100
   gdCheck "the board's greeting is shown", gdStatus() is "READY serialxt simulated board", gdStatus()
   gdStep 1000
   put the thumbPosition of scrollbar "light" of stack "GuideExample" into tLight
   gdCheck "a reading moves the light bar", tLight is 341, tLight
   gdCheck "and shows the lamp out", the hilite of button "Lamp" of stack "GuideExample" is false, the hilite of button "Lamp" of stack "GuideExample"

   send "setLamp true" to stack "GuideExample"
   gdStep 200
   gdCheck "setLamp true is answered", gdStatus() is "OK LED ON", gdStatus()
   gdStep 1000
   gdCheck "and the next reading lights the lamp button", the hilite of button "Lamp" of stack "GuideExample" is true, the hilite of button "Lamp" of stack "GuideExample"
   send "setLamp false" to stack "GuideExample"
   gdStep 200
   gdCheck "setLamp false is answered", gdStatus() is "OK LED OFF", gdStatus()
   gdStep 1000
   gdCheck "and the next reading puts it out", the hilite of button "Lamp" of stack "GuideExample" is false, the hilite of button "Lamp" of stack "GuideExample"

   get serialSimInject(tPort, "unplug")
   send "readPort" to stack "GuideExample"
   gdCheck "the board unplugged is said", gdStatus() is "The board was unplugged.", gdStatus()
   gdCheck "its port is closed and forgotten", gdPort() is 0 and serialOpenCount() is 0, "port [" & gdPort() & "], open: " & serialOpenCount()
   send "setLamp true" to stack "GuideExample"
   gdCheck "a button pressed after that is refused quietly", gdStatus() is "The board was unplugged.", gdStatus()

   -- once more, to close it the ordinary way
   send "openStack" to stack "GuideExample"
   gdCheck "openStack opens it again", gdPort() > 0 and serialOpenCount() is 1, "port [" & gdPort() & "], open: " & serialOpenCount()
   send "closeStack" to stack "GuideExample"
   gdCheck "closeStack closes the port", serialOpenCount() is 0, serialOpenCount()
   -- the example's reading timers: none may outlive the stack here
   repeat for each line tMessage in the pendingMessages
      if item 2 of tMessage is not empty then
         set the itemDelimiter to comma
         if item 3 of tMessage is "readPort" then
            cancel item 1 of tMessage
         end if
         set the itemDelimiter to numToChar(0)
      end if
   end repeat
end gdRun

-- One element of an array a function returned (script cannot index a call)
function serialElementOf pArray, pName
   return pArray[pName]
end serialElementOf

on startup
   local tError
   put 0 into sPassed
   put 0 into sFailed
   gdSay "INFO engine " & the version && the platform && the processor
   try
      set the revLibraryMapping["serialxt"] to $SB_LIBRARY
      load extension from file $SB_LCM
      gdCheck "the extension loads", "org.openxtalk.library.serialxt" is among the lines of the loadedExtensions, "result '" & gdOneLine(the result) & "'"
      if sFailed is 0 then
         gdRun
      end if
   catch tError
      gdCheck "the run finished", false, gdOneLine(tError)
   end try
   gdSay "GUIDE " & sPassed && sFailed
   if sFailed is 0 and sPassed > 0 then
      quit 0
   end if
   quit 1
end startup
