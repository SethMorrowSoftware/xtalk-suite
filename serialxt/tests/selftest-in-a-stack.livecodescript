script "SerialxtSelftestRun"
-- selftest-in-a-stack.livecodescript - tests/engine-selftest.lc on a DESKTOP
-- engine: LiveCode Community 9's, OpenXTalk Lite's, or any other of the
-- family that has no server engine beside it.
--
--    SX_MODULE=<serialxt.lcm> SX_LIBRARY=<the library, no extension> \
--    SX_OUT=<a file it may write> [SX_PORT=<port> SX_PEER=<port>] \
--       <engine> -ui tests/selftest-in-a-stack.livecodescript
--
-- It reads the self-test from the file beside this one, gives its handlers
-- to a stack and runs them: the same checks, in the same words, on the same
-- simulated ports. Only the way out differs. The lines go to SX_OUT, because
-- a Windows program made for a screen has no standard output of its own. The
-- last line is SUMMARY passed failed, and the exit status is the number of
-- failures.
--
-- <engine> can be the one an IDE makes standalones with, the file called
-- Standalone in its Runtime folder. It takes -ui and a stack as the IDE's
-- own does, and a copy of it runs from any folder.

constant kTest = "engine-selftest.lc"
constant kStack = "SerialxtSelftest"
-- Two lines of the self-test: the one that starts it and the one that prints
constant kStart = "runSelftest $0, $1, $2, $3"
constant kPrint = "   put pLine & return"

on startup
   local tFailed, tError
   try
      runTheTest
      put the result into tFailed
   catch tError
      put 1 into tFailed
      put "FAIL the self-test did not run - " & line 1 to 4 of tError & return & "SUMMARY 0 1" & return after URL ("file:" & $SX_OUT)
   end try
   quit tFailed
end startup

command runTheTest
   local tText, tStart, tPrint
   put empty into URL ("file:" & $SX_OUT)
   put URL ("binfile:" & folderOfThis() & kTest) into tText
   if tText is empty then
      throw "there is no" && kTest && "beside this stack"
   end if
   replace numToChar(13) & numToChar(10) with return in tText
   put lineNumber(kStart, tText) into tStart
   put lineNumber(kPrint, tText) into tPrint
   if tStart is 0 or tPrint is 0 or line 1 of tText is not "<?lc" then
      throw kTest && "is not as this stack knows it"
   end if
   put "   put pLine & return after URL (" & quote & "file:" & quote && "& $SX_OUT)" into line tPrint of tText
   create stack kStack
   set the script of stack kStack to line 2 to tStart - 1 of tText
   if the result is not empty then
      throw "the self-test does not compile here:" && the result
   end if
   dispatch "runSelftest" to stack kStack with $SX_MODULE, $SX_LIBRARY, $SX_PORT, $SX_PEER
   return the result
end runTheTest

-- The folder this file is in, with the slash at its end
function folderOfThis
   local tPath
   put the filename of this stack into tPath
   set the itemDelimiter to slash
   if the number of items of tPath < 2 then
      return empty
   end if
   return item 1 to -2 of tPath & slash
end folderOfThis

-- Which line of pText is pLine and nothing else, or 0
function lineNumber pLine, pText
   set the wholeMatches to true
   set the caseSensitive to true
   return lineOffset(pLine, pText)
end lineNumber
