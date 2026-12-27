script "xtIdePackages"
-- ide-packages.livecodescript - the suite's .lce packages inside a running
-- IDE, handled as the Extension Manager handles them for a person.
--
-- OXT-Beyond's own driver (tools/ci/ui_tour.py --script, in that repository)
-- starts the IDE with this file on its command line, and
-- tools/run-packages-in-ide.py starts that driver three times over one
-- user's folders, naming the phase in XT_PHASE:
--
--   install   each package goes through revIDEExtensionInstall, the command
--             behind the Manager's +, and answers its probe; then the
--             Dictionary is asked for its entries
--   again     the IDE was started again: each is there by itself and
--             answers; then each is uninstalled, a package before the ones
--             it requires, installed anew, and uninstalled
--   gone      the IDE was started once more: none is there; then each is
--             installed anew, and uninstalled
--
-- Nothing is decided here. Each fact is one line in the driver's log,
--   PASS <fact> <package file> <detail>   or   FAIL <fact> <file> <why>
-- and the runner says which facts every package owes. STARTED, INFO, ERROR,
-- STEP and DONE are the driver's own words. XT_TABLE is a file with one
-- package on a line, tab separated, in the order to install them: file, id,
-- title, how many Dictionary entries its api.lcdoc holds, a probe, and the
-- regular expression the probe's value must match.

-- what one install may take, and the Dictionary, whose entries the IDE
-- writes some time after an install returns (milliseconds)
constant kInstallWait = 30000
constant kDictionaryWait = 180000

local sStarted, sLog, sOut, sTable

on openStack
   if sStarted is not true and $OXT_TOUR_LOG is not empty then
      put true into sStarted
      put $OXT_TOUR_LOG into sLog
      put $OXT_TOUR_OUT into sOut
      hide stack "xtIdePackages"
      send "ipWhenStarted 0" to me in 1 second
   end if
   pass openStack
end openStack

-- The engine opens this stack while the IDE is still loading its extensions
on ipWhenStarted pTries
   local tLaunching
   put false into tLaunching
   if there is a stack "Home" then
      put the cREVLaunching of stack "Home" into tLaunching
   end if
   if tLaunching is true and pTries < 240 then
      send "ipWhenStarted" && pTries + 1 to me in 500 milliseconds
   else
      send "ipRun" to me in 2 seconds
   end if
end ipWhenStarted

on ipRun
   local tTasks, tTask, tError
   ipRecord "STARTED"
   ipRecord "INFO platform" && the platform && the systemVersion && the processor
   ipRecord "INFO version" && the version && the buildNumber && the screenRect
   ipRecord "INFO phase" && $XT_PHASE
   ipCatchErrors
   send "ipWatchAnswer" to me in 1 second
   switch $XT_PHASE
      case "install"
         put "packages,dictionary" into tTasks
         break
      case "again"
         put "again,uninstall,anew,uninstall" into tTasks
         break
      case "gone"
         put "gone,anew,uninstall" into tTasks
         break
      default
         ipRecord "STEP phase FAILED XT_PHASE names no phase"
   end switch
   repeat for each item tTask in tTasks
      try
         if sTable is empty then
            put textDecode(URL ("binfile:" & $XT_TABLE), "UTF-8") into sTable
            if sTable is empty then throw "XT_TABLE holds no package"
         end if
         dispatch "ip_" & tTask to me
         ipRecord "STEP" && tTask && "ok"
      catch tError
         ipRecord "STEP" && tTask && "FAILED" && ipJoin(tError)
         ipShot "failed-" & tTask
      end try
   end repeat
   ipRecord "DONE"
end ipRun

command ipRecord pLine
   put textEncode(pLine & lf, "UTF-8") after URL ("binfile:" & sLog)
end ipRecord

function ipJoin pText
   replace crlf with return in pText
   replace return with " | " in pText
   return char 1 to 300 of pText
end ipJoin

command ipShot pName
   local tError
   try
      export snapshot from rect (the screenRect) to file (sOut & slash & pName & ".png") as PNG
      ipRecord "SHOT" && pName & ".png" && the screenRect
   catch tError
      ipRecord "INFO no picture of the screen:" && ipJoin(tError)
   end try
end ipShot

-- A script error in the IDE's own windows goes to the log, not to a dialog
-- nobody answers (the switch is OXT-Beyond's own tests')
command ipCatchErrors
   local tError, tDefault, tQuoted
   try
      dispatch "revSetTestEnvironment" to stack "Home" with true
      put the defaultStack into tDefault
      set the defaultStack to "xtIdePackages"
      put quote & "xtIdePackages" & quote into tQuoted
      lock messages
      create invisible button "xtIdeErrors"
      set the script of button "xtIdeErrors" of stack "xtIdePackages" to "on errorDialog pError" & return & \
            "   dispatch " & quote & "ipScriptError" & quote & " to stack " & tQuoted & " with pError" & return & \
            "end errorDialog"
      insert the script of button "xtIdeErrors" of stack "xtIdePackages" into front
      unlock messages
      set the defaultStack to tDefault
   catch tError
      unlock messages
      ipRecord "INFO the IDE's errors are not caught:" && ipJoin(tError)
   end try
end ipCatchErrors

on ipScriptError pError
   ipRecord "ERROR" && ipJoin(pError)
end ipScriptError

-- What the IDE says in an answer dialog (a failed uninstall does) would wait
-- for a click that never comes: written down as an error and put away
on ipWatchAnswer
   local tStack, tI, tText
   repeat for each line tStack in the openStacks
      if tStack is "Answer Dialog" then
         put empty into tText
         repeat with tI = 1 to the number of fields of this card of stack tStack
            put the text of field tI of this card of stack tStack & "; " after tText
         end repeat
         ipRecord "ERROR the IDE asks or says:" && ipJoin(tText)
         close stack tStack
      end if
   end repeat
   send "ipWatchAnswer" to me in 1 second
end ipWatchAnswer

-- ---- what is asked of a package ---------------------------------------------

function ipInstalled pId
   return revIDEExtensionProperty(pId, "status") is "installed"
end ipInstalled

-- "ok" and what the probe gave, or "no" and why not
function ipAsk pProbe, pExpect
   local tGot, tSaid, tError
   try
      put value(pProbe) into tGot
      if matchText(tGot, pExpect) then
         put "ok answered" && quote & ipJoin(tGot) & quote into tSaid
      else
         put "no" && pProbe && "gave" && quote & ipJoin(tGot) & quote into tSaid
      end if
   catch tError
      put "no" && pProbe && "threw" && ipJoin(tError) into tSaid
   end try
   return tSaid
end ipAsk

-- how many entries the Dictionary has under a library's title
function ipEntries pTitle
   local tEntries, tCount, tError
   put 0 into tCount
   try
      put ideDocsFetchLibraryEntries(pTitle) into tEntries
      if tEntries is an array then
         put the number of elements of tEntries into tCount
      else
         put the number of lines of tEntries into tCount
      end if
   catch tError
      put 0 into tCount
   end try
   return tCount
end ipEntries

-- ---- the phases -------------------------------------------------------------

-- Each package through revIDEExtensionInstall, and its probe: told as pFact
command ipInstallAll pFact
   local tLine, tFile, tId, tProbe, tExpect, tStart, tTook, tSaid, tError, tBad
   repeat for each line tLine in sTable
      set the itemDelimiter to tab
      put item 1 of tLine into tFile
      put item 2 of tLine into tId
      put item 5 of tLine into tProbe
      put item 6 of tLine into tExpect
      put empty into tError
      if ipInstalled(tId) then
         ipRecord "FAIL" && pFact && tFile && "it was there before it was installed"
         put tFile & " " after tBad
         next repeat
      end if
      put the milliseconds into tStart
      try
         revIDEExtensionInstall $XT_PACKAGES & slash & tFile
      catch tError
      end try
      repeat until ipInstalled(tId) or tError is not empty or the milliseconds - tStart > kInstallWait
         wait 50 milliseconds with messages
      end repeat
      put the milliseconds - tStart into tTook
      if ipInstalled(tId) then
         put ipAsk(tProbe, tExpect) into tSaid
      else
         put "no status" && quote & revIDEExtensionProperty(tId, "status") & quote && ipJoin(tError) into tSaid
      end if
      if tSaid begins with "ok" then
         ipRecord "PASS" && pFact && tFile && char 4 to -1 of tSaid && "after" && tTook && "ms"
      else
         ipRecord "FAIL" && pFact && tFile && char 4 to -1 of tSaid
         put tFile & " " after tBad
      end if
      wait 50 milliseconds with messages
   end repeat
   if tBad is not empty then throw "not these:" && tBad
end ipInstallAll

on ip_packages
   ipInstallAll "installed"
end ip_packages

-- After an uninstall, as people do when something seems wrong. On Windows a
-- package then meets the folder it left, with a library in it that is still
-- loaded (again), or no longer (gone)
on ip_anew
   ipInstallAll "anew"
end ip_anew

on ip_dictionary
   local tLeft, tStill, tLine, tEnd, tCount
   put sTable into tLeft
   put the milliseconds + kDictionaryWait into tEnd
   set the itemDelimiter to tab
   repeat until tLeft is empty or the milliseconds > tEnd
      wait 2 seconds with messages
      put empty into tStill
      repeat for each line tLine in tLeft
         put ipEntries(item 3 of tLine) into tCount
         if tCount is item 4 of tLine then
            ipRecord "PASS dictionary" && item 1 of tLine && tCount && "entries under" && item 3 of tLine
         else
            put tLine & return after tStill
         end if
      end repeat
      put tStill into tLeft
   end repeat
   repeat for each line tLine in tLeft
      ipRecord "FAIL dictionary" && item 1 of tLine && ipEntries(item 3 of tLine) && "entries under" && item 3 of tLine & \
            ", its documentation has" && item 4 of tLine
   end repeat
   if tLeft is not empty then throw the number of lines of tLeft && "packages are not in the Dictionary as they are documented"
end ip_dictionary

on ip_again
   local tLine, tSaid, tBad
   set the itemDelimiter to tab
   repeat for each line tLine in sTable
      if ipInstalled(item 2 of tLine) then
         put ipAsk(item 5 of tLine, item 6 of tLine) into tSaid
      else
         put "no the IDE did not load it at its start: status" && \
               quote & revIDEExtensionProperty(item 2 of tLine, "status") & quote into tSaid
      end if
      if tSaid begins with "ok" then
         ipRecord "PASS again" && item 1 of tLine && char 4 to -1 of tSaid
      else
         ipRecord "FAIL again" && item 1 of tLine && char 4 to -1 of tSaid
         put item 1 of tLine & " " after tBad
      end if
   end repeat
   if tBad is not empty then throw "not these:" && tBad
end ip_again

on ip_uninstall
   local tI, tLine, tFolder, tWhat, tWhy, tBad
   set the itemDelimiter to tab
   repeat with tI = the number of lines of sTable down to 1
      put line tI of sTable into tLine
      put revIDEExtensionProperty(item 2 of tLine, "install_path") into tFolder
      put empty into tWhy
      revIDEExtensionUninstall item 2 of tLine
      wait 100 milliseconds with messages
      if ipInstalled(item 2 of tLine) then
         put "it is still installed" into tWhy
      else if ipEntries(item 3 of tLine) > 0 then
         put "the Dictionary still has it" into tWhy
      end if
      if tWhy is empty then
         -- (Windows keeps the file of a library the engine has loaded, so the
         -- folder can outlive this session: said here, no failure of its own)
         put "and its folder is gone" into tWhat
         if tFolder is not empty and there is a folder tFolder then
            put "but its folder is still there:" && tFolder into tWhat
         end if
         ipRecord "PASS uninstalled" && item 1 of tLine && tWhat
      else
         ipRecord "FAIL uninstalled" && item 1 of tLine && tWhy
         put item 1 of tLine & " " after tBad
      end if
   end repeat
   if tBad is not empty then throw "not these:" && tBad
end ip_uninstall

on ip_gone
   local tLine, tStatus, tBad
   set the itemDelimiter to tab
   repeat for each line tLine in sTable
      put revIDEExtensionProperty(item 2 of tLine, "status") into tStatus
      if tStatus is empty then
         ipRecord "PASS gone" && item 1 of tLine
      else
         ipRecord "FAIL gone" && item 1 of tLine && "it came back: status" && quote & tStatus & quote
         put item 1 of tLine & " " after tBad
      end if
   end repeat
   if tBad is not empty then throw "not these:" && tBad
end ip_gone
