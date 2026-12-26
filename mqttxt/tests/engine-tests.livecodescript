script "mqttxt-engine-tests"
-- engine-tests.livecodescript - mqttxt's tests, run on a real engine.
--
-- tools/run-engine-tests.py starts the brokers (tools/mqttbroker.py, and
-- Mosquitto where it is installed), then runs this file on OXT-Beyond's
-- standalone engine with -ui:
--
--    standalone-community -ui tests/engine-tests.livecodescript
--
-- Each check writes one TAP-style line ("ok N - name" or "not ok N - name
-- # got ... want ...") to the file $MQTTXT_OUT; the last line is
-- "SUMMARY passed failed". The runner holds that line to a floor, so a run
-- that stopped part way cannot pass. Ports and paths arrive in the file
-- $MQTTXT_CONF, one "name=value" a line (an engine reads flags anywhere on
-- its command line, so nothing travels as an argument).
--
-- IN A WEB PAGE (the runner's --web): the same file is the stack that
-- OXT-Beyond's Stack Player opens in a browser, from a .zip that holds it,
-- the library (as mqttxt-library.txt, so that the player finds one stack)
-- and conf.txt. There the lines go to the browser's console, the groups
-- that are about sockets and TLS are left out (a page has neither: the
-- browser's WebSocket carries everything), and every listener the other
-- groups name is a WebSocket one. What differs is asked of sPage, in a
-- few marked places; a test that is not marked runs the same code in a
-- page as on a desktop engine.
--
-- Nothing here reaches a broker that is anyone's: every address is
-- 127.0.0.1, or "localhost" where a certificate needs a name.

local sPassed, sFailed, sCount
-- name -> value, from $MQTTXT_CONF (in a page: conf.txt beside the stack)
local sConf
-- true in a web page; where the lines go, which groups run, how much is said
local sPage, sStarted, sFolder, sOut, sOnly, sVerbose
-- true when the library is loaded the way an IDE loads an installed
-- extension: into the backscripts, and not with "start using"
local sAsExtension
-- What the library told this stack, one line an event:
--    connected <client> <sessionPresent>     disconnected <client> <reason>
--    error <client> <text>                   published <client> <number>
--    subscribed <client> <granted> <filter>  unsubscribed <client> <filter>
--    message <client> <handler> <topic>
local sEv
-- The messages that arrived: sMsg[n]["client"], ["handler"], ["topic"],
-- ["text"] and ["info"], n from 1 to sMsgCount.
local sMsg, sMsgCount
local sThrows, sErrorDialogs
-- testBeat's: when it came last, and the longest it had to wait.
local sBeatAt, sBeatMost

on startup
   local tLoaded
   put false into sPage
   put $MQTTXT_OUT into sOut
   put $MQTTXT_ONLY into sOnly
   put ($MQTTXT_VERBOSE is "1") into sVerbose
   readConf url ("file:" & $MQTTXT_CONF)
   if $MQTTXT_EXPLICIT is "1" then set the explicitVariables to true
   put ($MQTTXT_EXTENSION is "1") into sAsExtension
   runAll $MQTTXT_LIB
   put the result into tLoaded
   if tLoaded is not empty then quit 1
   quit 0
end startup

-- IN A PAGE nothing sends startup to a stack that the Stack Player opens:
-- the run starts when the stack opens, and a moment later, because the
-- player is still inside the handler that opened it.
on openStack
   if the platform is "HTML5" and sStarted is not true then
      put true into sStarted
      send "runInPage" to me in 500 milliseconds
   end if
end openStack

on runInPage
   put true into sPage
   put false into sAsExtension
   put the effective filename of me into sFolder
   set the itemDelimiter to slash
   delete item -1 of sFolder
   set the itemDelimiter to comma
   readConf url ("file:" & sFolder & "/conf.txt")
   put sConf["run.only"] into sOnly
   put (sConf["run.verbose"] is "1") into sVerbose
   runAll sFolder & "/mqttxt-library.txt"
end runInPage

on readConf pText
   local tLine, tAt
   repeat for each line tLine in pText
      put offset("=", tLine) into tAt
      if tAt > 1 then put char (tAt + 1) to -1 of tLine into sConf[char 1 to (tAt - 1) of tLine]
   end repeat
end readConf

-- Loads the library and runs every group that has a place where this is
-- running. Returns empty, or what kept the library from loading.
command runAll pLibrary
   local tErr
   put 0 into sPassed
   put 0 into sFailed
   put 0 into sCount
   put 0 into sMsgCount
   put 0 into sThrows
   put 0 into sErrorDialogs
   -- What this ran on: a record of a run is worth little without it.
   emit "# RUN ON: engine" && the version & ", build" && the buildNumber & "," && the platform && the processor
   try
      if sAsExtension then
         insert the script of stack pLibrary into back
      else
         start using stack pLibrary
      end if
   catch tErr
      emit "not ok 0 - the library loads # " & line 1 of tErr
      emit "SUMMARY 0 1"
      return "not loaded"
   end try
   try
      runGroup "pure"
      if sPage then
         runGroup "page"
      else
         runGroup "refusals"
      end if
      runGroup "py"
      runGroup "mosq"
      if not sPage then
         runGroup "tls"
         runGroup "ws"
         runGroup "faults"
      end if
      runGroup "inject"
      runGroup "quiet"
      runGroup "alive"
      runGroup "busy"
      runGroup "objects"
      runGroup "log"
      if not sPage then
         runGroup "demo"
         runGroup "ha"
      end if
      runGroup "all"
   catch tErr
      add 1 to sFailed
      emit "not ok - the run threw: " & tErr
   end try
   emit "SUMMARY" && sPassed && sFailed
   return empty
end runAll

-- One group of tests. The runner's --only, when given, names the groups
-- to run.
on runGroup pName
   if sOnly is not empty and pName is not among the items of sOnly then exit runGroup
   emit "# group" && pName
   switch pName
      case "pure"
         testPure
         break
      case "refusals"
         testRefusals
         break
      case "page"
         testPage
         break
      case "py"
         testBroker "py"
         break
      case "mosq"
         if sConf["mosq.tcp"] is empty then
            emit "# no Mosquitto: its group is skipped"
         else
            testBroker "mosq"
         end if
         break
      case "tls"
         testTls
         break
      case "ws"
         testWebSockets
         break
      case "faults"
         testFaults
         break
      case "inject"
         testInject
         break
      case "quiet"
         testQuiet
         break
      case "alive"
         testAlive
         break
      case "busy"
         testBusy
         break
      case "objects"
         testObjects
         break
      case "log"
         testLog
         break
      case "demo"
         testDemo
         break
      case "ha"
         testHomeAssistant
         break
      case "all"
         testDisconnectAll
         break
   end switch
end runGroup

--------------------------------------------------------------------------
-- Reporting
--------------------------------------------------------------------------

on emit pLine
   local tB64
   if sPage then
      -- IN A PAGE: one line to the browser's console, where the runner
      -- reads it. It travels as base64, so that nothing in a test's name
      -- or in what a broker sent is ever JavaScript.
      put base64Encode(textEncode(pLine, "UTF-8")) into tB64
      replace return with empty in tB64
      replace numToChar(13) with empty in tB64
      do "console.log('MQTTXT ' + new TextDecoder().decode(Uint8Array.from(atob('" & tB64 & "'), function (c) { return c.charCodeAt(0); })))" as "javascript"
   else
      put pLine & return after url ("file:" & sOut)
   end if
end emit

on check pCond, pName, pDetail
   add 1 to sCount
   if pCond is true then
      add 1 to sPassed
      emit "ok" && sCount && "-" && pName
   else
      add 1 to sFailed
      if pDetail is empty then
         emit "not ok" && sCount && "-" && pName
      else
         replace return with "\n" in pDetail
         emit "not ok" && sCount && "-" && pName && "# " & char 1 to 400 of pDetail
      end if
   end if
end check

-- Exactly the same text: case counts, and "07" is not "7".
function strictly pGot, pWant
   set the caseSensitive to true
   return (("s" & pGot) is ("s" & pWant))
end strictly

on same pGot, pWant, pName
   add 1 to sCount
   if strictly(pGot, pWant) then
      add 1 to sPassed
      emit "ok" && sCount && "-" && pName
   else
      add 1 to sFailed
      replace return with "\n" in pGot
      replace return with "\n" in pWant
      emit "not ok" && sCount && "-" && pName && "# got [" & char 1 to 300 of pGot & "] want [" & char 1 to 300 of pWant & "]"
   end if
end same

-- The result begins with pStart (an expected refusal).
on refused pResult, pStart, pName
   add 1 to sCount
   if pResult begins with pStart then
      add 1 to sPassed
      emit "ok" && sCount && "-" && pName
   else
      add 1 to sFailed
      emit "not ok" && sCount && "-" && pName && "# result [" & char 1 to 300 of pResult & "] want it to begin [" & pStart & "]"
   end if
end refused

function utf8 pCodes
   local tOut, tCode
   repeat for each item tCode in pCodes
      put numToCodepoint(tCode) after tOut
   end repeat
   return tOut
end utf8

function hexBytes pHex
   replace space with empty in pHex
   return binaryEncode("H*", pHex)
end hexBytes

function hexOf pBytes
   local tHex
   if pBytes is empty then return empty
   get binaryDecode("H*", pBytes, tHex)
   return tHex
end hexOf

-- pCount bytes: 0, 1, 2 ... 255, 0, 1 ... (tools/run-engine-tests.py
-- builds the same to compare with).
function patterned pCount
   local tOut, tI
   repeat with tI = 0 to 255
      put numToByte(tI) after tOut
   end repeat
   repeat while the number of bytes of tOut < pCount
      put tOut after tOut
   end repeat
   return byte 1 to pCount of tOut
end patterned

function bytesEqual pA, pB
   if the number of bytes of pA is not the number of bytes of pB then return false
   return (hexOf(sha1Digest(pA)) is hexOf(sha1Digest(pB)))
end bytesEqual

--------------------------------------------------------------------------
-- What the library sends this stack
--------------------------------------------------------------------------

-- One event, one line: a reason the library hands over is one line too,
-- and a test that finds a second line in one fails on the spot.
on noteEvent pLine
   if the number of lines of pLine > 1 then
      check false, "an event's text is one line", pLine
      replace return with " / " in pLine
   end if
   put pLine & return after sEv
   if sVerbose then emit "# ev:" && pLine
end noteEvent

on mqttConnected pClient, pSessionPresent
   noteEvent "connected" && pClient && pSessionPresent
end mqttConnected

on mqttDisconnected pClient, pReason
   noteEvent "disconnected" && pClient && pReason
end mqttDisconnected

on mqttError pClient, pError
   noteEvent "error" && pClient && pError
end mqttError

on mqttSubscribed pClient, pFilter, pGranted
   noteEvent "subscribed" && pClient && pGranted && pFilter
end mqttSubscribed

on mqttUnsubscribed pClient, pFilter
   noteEvent "unsubscribed" && pClient && pFilter
end mqttUnsubscribed

on mqttPublished pClient, pNumber
   noteEvent "published" && pClient && pNumber
end mqttPublished

on mqttMessage pClient, pTopic, pMessage, pInfo
   noteMessage "mqttMessage", pClient, pTopic, pMessage, pInfo
end mqttMessage

on tempArrived pClient, pTopic, pMessage, pInfo
   noteMessage "tempArrived", pClient, pTopic, pMessage, pInfo
end tempArrived

on doorArrived pClient, pTopic, pMessage, pInfo
   noteMessage "doorArrived", pClient, pTopic, pMessage, pInfo
end doorArrived

on throwingHandler pClient, pTopic, pMessage, pInfo
   noteMessage "throwingHandler", pClient, pTopic, pMessage, pInfo
   if pMessage is "boom" then
      add 1 to sThrows
      throw "a handler of the app's that fails"
   end if
end throwingHandler

on cancellingHandler pClient, pTopic, pMessage, pInfo
   noteMessage "cancellingHandler", pClient, pTopic, pMessage, pInfo
   if pMessage is "cancel" then cancelTheirs
end cancellingHandler

-- What an app does that stops its own timers by cancelling every pending
-- message there is, as far as mqttxt's timers go: its clock, and what it
-- hands over. (The engine's messages about a socket are in the same list.
-- One that is cancelled is lost, with the bytes it carried, and the
-- connection hears nothing more until its keep-alive time runs out. IN A
-- PAGE the player's own are there too.)
on cancelTheirs
   local tLine
   repeat for each line tLine in the pendingMessages
      if item 3 of tLine is among the items of "mqttOnTick,mqttOnDeliver" then cancel item 1 of tLine
   end repeat
end cancelTheirs

on errorDialog pError
   add 1 to sErrorDialogs
end errorDialog

on noteMessage pHandler, pClient, pTopic, pMessage, pInfo
   add 1 to sMsgCount
   put pClient into sMsg[sMsgCount]["client"]
   put pHandler into sMsg[sMsgCount]["handler"]
   put pTopic into sMsg[sMsgCount]["topic"]
   put pMessage into sMsg[sMsgCount]["text"]
   put pInfo into sMsg[sMsgCount]["info"]
   noteEvent "message" && pClient && pHandler && pTopic
end noteMessage

-- The lines of the event log a wildcard pattern matches.
function evLines pPattern
   local tLines
   put sEv into tLines
   filter lines of tLines with pPattern
   return tLines
end evLines

-- The number of the pNth line of the event log that begins with pStart,
-- or 0.
function evLineOf pStart, pNth
   local tLine, tI, tFound
   put 0 into tI
   put 0 into tFound
   repeat for each line tLine in sEv
      add 1 to tI
      if tLine begins with pStart then add 1 to tFound
      if tFound is pNth then return tI
   end repeat
   return 0
end evLineOf

function evCount pPattern
   return the number of lines of evLines(pPattern)
end evCount

function awaitEv pPattern, pMs
   return awaitEvCount(pPattern, 1, pMs)
end awaitEv

function awaitEvCount pPattern, pCount, pMs
   local tUntil
   if pMs is empty then put 15000 into pMs
   put the milliseconds + pMs into tUntil
   wait until evCount(pPattern) >= pCount or the milliseconds > tUntil with messages
   return (evCount(pPattern) >= pCount)
end awaitEvCount

-- The number of the pNth message for a client, a topic and a handler
-- (each may be empty: any), or 0.
function msgIndex pClient, pTopic, pHandler, pNth
   local tI, tFound
   set the caseSensitive to true
   if pNth is empty then put 1 into pNth
   put 0 into tFound
   repeat with tI = 1 to sMsgCount
      if pClient is not empty and sMsg[tI]["client"] is not pClient then next repeat
      if pTopic is not empty and ("s" & sMsg[tI]["topic"]) is not ("s" & pTopic) then next repeat
      if pHandler is not empty and sMsg[tI]["handler"] is not pHandler then next repeat
      add 1 to tFound
      if tFound is pNth then return tI
   end repeat
   return 0
end msgIndex

function msgCount pClient, pTopic, pHandler
   local tI, tFound
   set the caseSensitive to true
   put 0 into tFound
   repeat with tI = 1 to sMsgCount
      if pClient is not empty and sMsg[tI]["client"] is not pClient then next repeat
      if pTopic is not empty and ("s" & sMsg[tI]["topic"]) is not ("s" & pTopic) then next repeat
      if pHandler is not empty and sMsg[tI]["handler"] is not pHandler then next repeat
      add 1 to tFound
   end repeat
   return tFound
end msgCount

function awaitMsg pClient, pTopic, pHandler, pNth, pMs
   local tUntil
   if pMs is empty then put 15000 into pMs
   put the milliseconds + pMs into tUntil
   wait until msgIndex(pClient, pTopic, pHandler, pNth) > 0 or the milliseconds > tUntil with messages
   return msgIndex(pClient, pTopic, pHandler, pNth)
end awaitMsg

-- Waits until the library's log (mqttSetLog true) holds pText, and says
-- whether it came to.
function awaitLog pText, pMs
   local tUntil
   if pMs is empty then put 15000 into pMs
   put the milliseconds + pMs into tUntil
   wait until mqttLog() contains pText or the milliseconds > tUntil with messages
   return (mqttLog() contains pText)
end awaitLog

on settle pMs
   wait pMs milliseconds with messages
end settle

-- The same time with the engine kept busy: no message is looked at.
on keepBusy pMs
   local tUntil
   put the milliseconds + pMs into tUntil
   repeat until the milliseconds >= tUntil
   end repeat
end keepBusy

-- One value of mqttInfo (a function's result cannot be subscripted).
function infoOf pClient, pKey
   local tInfo
   put mqttInfo(pClient) into tInfo
   return tInfo[pKey]
end infoOf

--------------------------------------------------------------------------
-- Small helpers for the broker tests
--------------------------------------------------------------------------

-- The options every test client starts from. Both test brokers know the
-- user "tester".
function opts pClientId
   local tOpts
   put pClientId into tOpts["clientId"]
   put "tester" into tOpts["username"]
   put "secret word" into tOpts["password"]
   put 8000 into tOpts["timeout"]
   return tOpts
end opts

function addressOf pScheme, pName
   -- IN A PAGE there are WebSockets only: the runner has a WebSocket
   -- listener under every name, and "the plain one" is ws://.
   if sPage and pScheme is "mqtt" then put "ws" into pScheme
   if sPage and pScheme is "mqtts" then put "wss" into pScheme
   switch pScheme
      case "mqtt"
         return "mqtt://127.0.0.1:" & sConf[pName]
      case "mqtts"
         return "mqtts://localhost:" & sConf[pName]
      case "ws"
         return "ws://127.0.0.1:" & sConf[pName] & "/mqtt"
      case "wss"
         return "wss://localhost:" & sConf[pName] & "/mqtt"
   end switch
   return empty
end addressOf

-- The address of a plain listener with the test user and its password
-- in it, percent-encoded.
function addressWithUser pName
   if sPage then return "ws://tester:secret%20word@127.0.0.1:" & sConf[pName] & "/mqtt"
   return "mqtt://tester:secret%20word@127.0.0.1:" & sConf[pName]
end addressWithUser

-- Connects, and returns the client's number, or 0 with the refusal noted
-- as a failed check.
function connectTo pAddress, pOptions
   local tRefusal, tClient
   mqttConnect pAddress, pOptions
   put the result into tRefusal
   put it into tClient
   if tRefusal is not empty or tClient is not an integer then
      check false, "mqttConnect" && pAddress, tRefusal
      return 0
   end if
   return tClient
end connectTo

-- The engine's name for the socket of mqttxt's that is open, or empty.
function openOne
   local tLine, tSock
   put empty into tSock
   repeat for each line tLine in the openSockets
      if tLine contains "|mqttxt" then put tLine into tSock
   end repeat
   return tSock
end openOne

-- The same for a client that was made just now: the library's timer opens
-- its socket, a moment after mqttConnect (__mqttOpenSoon). Its handler is
-- called from here, so that the test has the socket before the engine has
-- looked at it. Where nothing listens, a slow computer could otherwise
-- have the refusal first.
function openedOne
   local tUntil
   put the milliseconds + 15000 into tUntil
   repeat until openOne() is not empty or the milliseconds > tUntil
      keepBusy 60
      mqttOnTick
   end repeat
   return openOne()
end openedOne

-- True when the client is connected, or gets there.
-- ENGINE (docs/engine-findings.md, finding 6): an engine before OXT-Beyond
-- 0.2.8 can hold the first TLS write back, on Windows without a window
-- often enough to do it on every socket of a try. There, and nowhere else,
-- the client is told to try again, and it is said.
function isUp pClient
   local tOk
   repeat 5 times
      mqttWaitForConnection pClient, 15000
      put it into tOk
      if tOk is true then return true
      if the platform is not "Win32" or $MQTTXT_WINDOW is "1" or $MQTTXT_STRICT_NAMES is "1" then return false
      if not (mqttLastError(pClient) contains "while starting TLS") then return false
      emit "# ENGINE: no TLS write went out in a whole try (finding 6); once more"
      mqttReconnect pClient
   end repeat
   return false
end isUp

-- True when a message that TLS client pClient sent itself, after its
-- connection had been quiet for a while, arrives.
-- ENGINE (docs/engine-findings.md, finding 6): on Windows, without a
-- window, an engine before OXT-Beyond 0.2.8 sends nothing on a TLS
-- connection that has been quiet until the broker has sent something. So
-- there, and nowhere else, the broker is made to, with a message to
-- pNudge, and what was held back must arrive then.
function arrivesAfterQuiet pClient, pTopic, pNudge
   local tN
   if the platform is "Win32" and $MQTTXT_WINDOW is not "1" and awaitMsg(pClient, pTopic, empty, 1, 3000) is 0 then
      put connectTo(addressOf("mqtt", "py.tcp"), opts("mx-nudge")) into tN
      mqttPublish tN, pNudge, "say something", 1
      get delivered(tN)
      bye tN
      emit "# ENGINE: nothing was sent on the quiet TLS connection until the broker had sent something (finding 6)"
   end if
   return (awaitMsg(pClient, pTopic) > 0)
end arrivesAfterQuiet

function delivered pClient, pMs
   local tOk
   if pMs is empty then put 15000 into pMs
   mqttWaitForDelivery pClient, pMs
   put it into tOk
   return (tOk is true)
end delivered

on bye pClient
   mqttDisconnect pClient
   get awaitEv("disconnected" && pClient & " *", 10000)
end bye

--------------------------------------------------------------------------
-- Without a broker
--------------------------------------------------------------------------

on testPure
   local tP, tQ, tBytes, tCase, tKind, tHex, tName, tInfo, tKeys, tSockets
   refused mqttVersion(), "mqttxt 0.", "mqttVersion"

   -- topics
   set the itemDelimiter to "|"
   repeat for each item tCase in "a|a/b|/|a//b|sensors/attic/temperature|$SYS/broker/uptime|" & utf8("233,8364") & "/x| a b "
      check mqttTopicIsValid(tCase), "a topic:" && tCase
   end repeat
   repeat for each item tCase in "a/+|a/#|#|+|a+|a#b"
      check not mqttTopicIsValid(tCase), "not a topic:" && tCase
   end repeat
   check not mqttTopicIsValid(empty), "an empty topic is not a topic"
   check not mqttTopicIsValid("a" & numToCodepoint(0) & "b"), "a topic holds no null character"
   repeat for each item tCase in "a|a/b|#|+|a/#|a/+/b|+/+|/#|$share/group/a/+|+/a/#"
      check mqttFilterIsValid(tCase), "a filter:" && tCase
   end repeat
   repeat for each item tCase in "a/#/b|a#|#a|a+|+a|a/b+/c|a/#/"
      check not mqttFilterIsValid(tCase), "not a filter:" && tCase
   end repeat
   check not mqttFilterIsValid(empty), "an empty filter is not a filter"
   -- filter, topic, verdict (MQTT 3.1.1 section 4.7)
   set the itemDelimiter to space
   repeat for each line tCase in "a/b a/b true" & return & "a/+ a/b true" & return & "a/# a/b/c true" & return & \
         "a/# a true" & return & "# a/b true" & return & "+/+ a/b true" & return & "a/+/c a/b/c true" & return & \
         "+ a true" & return & "a/+ a/ true" & return & "/+ /a true" & return & "$SYS/# $SYS/x true" & return & \
         "$share/g/a/+ a/b true" & return & "+/monitor/Clients $SYS/monitor/Clients false" & return & \
         "a/b a/c false" & return & "a/+ a/b/c false" & return & "a/# b false" & return & "+ a/b false" & return & \
         "a a/b false" & return & "# $SYS/x false" & return & "+/x $SYS/x false" & return & "a/+ a false" & return & \
         "A/b a/b false" & return & "a/b/# a/b true" & return & "a/+/# a/b true" & return & "a/+/# a false"
      same mqttTopicMatches(item 1 of tCase, item 2 of tCase), item 3 of tCase, "mqttTopicMatches" && item 1 of tCase && item 2 of tCase
   end repeat
   set the itemDelimiter to comma

   -- packets whose bytes are known (worked out by hand from the standard)
   put "pingreq" into tP["type"]
   same hexOf(mqttEncode(tP)), "c000", "PINGREQ is C0 00"
   put "disconnect" into tP["type"]
   same hexOf(mqttEncode(tP)), "e000", "DISCONNECT is E0 00"
   put empty into tP
   put "publish" into tP["type"]
   put "a/b" into tP["topic"]
   put "hi" into tP["data"]
   same hexOf(mqttEncode(tP)), "30070003612f626869", "a QoS 0 PUBLISH"
   put 1 into tP["qos"]
   put 10 into tP["id"]
   put true into tP["retain"]
   put true into tP["dup"]
   same hexOf(mqttEncode(tP)), "3b090003612f62000a6869", "a QoS 1 PUBLISH, retained and a duplicate"
   put empty into tP
   put "subscribe" into tP["type"]
   put 1 into tP["id"]
   put "a/#" into tP["filters"][1]["filter"]
   put 1 into tP["filters"][1]["qos"]
   same hexOf(mqttEncode(tP)), "82080001" & "0003612f2301", "SUBSCRIBE"
   put empty into tP
   put "connect" into tP["type"]
   put "c" into tP["clientId"]
   put 60 into tP["keepAlive"]
   same hexOf(mqttEncode(tP)), "100d00044d5154540402003c000163", "CONNECT with defaults"
   put "u" into tP["username"]
   put "p" into tP["password"]
   put "w" into tP["willTopic"]
   put "x" into tP["willData"]
   put 1 into tP["willQos"]
   put true into tP["willRetain"]
   put false into tP["cleanSession"]
   -- flags: user 80, password 40, will retain 20, will qos 1 = 08, will 04
   same hexOf(mqttEncode(tP)), "101900044d51545404ec003c00016300017700017800017500" & "0170", "CONNECT with a will, a user and a password"
   put empty into tP
   put "pubrel" into tP["type"]
   put 2 into tP["id"]
   same hexOf(mqttEncode(tP)), "62020002", "PUBREL carries flags 2"
   put empty into tP
   put "unsubscribe" into tP["type"]
   put 258 into tP["id"]
   put "a" into tP["filters"][1]["filter"]
   same hexOf(mqttEncode(tP)), "a2050102000161", "UNSUBSCRIBE"

   -- lengths: 127 fits one byte, 128 needs two, 16384 three
   put empty into tP
   put "publish" into tP["type"]
   put "t" into tP["topic"]
   put patterned(124) into tP["data"]
   same hexOf(byte 1 to 2 of mqttEncode(tP)), "307f", "a remaining length of 127 is one byte"
   put patterned(125) into tP["data"]
   same hexOf(byte 1 to 3 of mqttEncode(tP)), "308001", "a remaining length of 128 is two"
   put patterned(16381) into tP["data"]
   same hexOf(byte 1 to 4 of mqttEncode(tP)), "30808001", "a remaining length of 16384 is three"
   put mqttDecode(mqttEncode(tP)) into tQ
   check bytesEqual(tQ["data"], tP["data"]), "mqttDecode reads a three-byte length back"

   -- decode gives back what encode was given, for every kind
   put empty into tP
   put "connect" into tP["type"]
   put "id" & utf8("233") into tP["clientId"]
   put 5 into tP["keepAlive"]
   put false into tP["cleanSession"]
   put "user" into tP["username"]
   put hexBytes("00ff10") into tP["password"]
   put "w/t" into tP["willTopic"]
   put hexBytes("80818283") into tP["willData"]
   put 2 into tP["willQos"]
   put true into tP["willRetain"]
   put mqttDecode(mqttEncode(tP)) into tQ
   same tQ["type"] & "|" & tQ["clientId"] & "|" & tQ["keepAlive"] & "|" & tQ["cleanSession"] & "|" & tQ["username"] & "|" & tQ["willTopic"] & "|" & tQ["willQos"] & "|" & tQ["willRetain"], \
         "connect|id" & utf8("233") & "|5|false|user|w/t|2|true", "CONNECT round trip"
   same hexOf(tQ["password"]) && hexOf(tQ["willData"]), "00ff10 80818283", "... with a binary password and will"
   put empty into tP
   put "connack" into tP["type"]
   put true into tP["sessionPresent"]
   put 0 into tP["code"]
   put mqttDecode(mqttEncode(tP)) into tQ
   same tQ["type"] && tQ["sessionPresent"] && tQ["code"], "connack true 0", "CONNACK round trip"
   put empty into tP
   put "suback" into tP["type"]
   put 7 into tP["id"]
   put "0,1,2,128" into tP["codes"]
   put mqttDecode(mqttEncode(tP)) into tQ
   same tQ["type"] && tQ["id"] && tQ["codes"], "suback 7 0,1,2,128", "SUBACK round trip"
   repeat for each item tKind in "puback,pubrec,pubrel,pubcomp,unsuback"
      put empty into tP
      put tKind into tP["type"]
      put 65535 into tP["id"]
      put mqttDecode(mqttEncode(tP)) into tQ
      same tQ["type"] && tQ["id"], tKind && 65535, toUpper(tKind) && "round trip"
   end repeat
   repeat for each item tKind in "pingreq,pingresp,disconnect"
      put empty into tP
      put tKind into tP["type"]
      put mqttDecode(mqttEncode(tP)) into tQ
      same tQ["type"], tKind, toUpper(tKind) && "round trip"
   end repeat
   put empty into tP
   put "publish" into tP["type"]
   put "caf" & utf8("233") & "/" & utf8("8364") into tP["topic"]
   put patterned(256) into tP["data"]
   put 2 into tP["qos"]
   put 4660 into tP["id"]
   put mqttDecode(mqttEncode(tP)) into tQ
   same tQ["topic"] && tQ["qos"] && tQ["id"] && tQ["retain"] && tQ["dup"], tP["topic"] && "2 4660 false false", "PUBLISH round trip, a topic that is not ASCII"
   check bytesEqual(tQ["data"], patterned(256)), "... with every byte value in its payload"

   -- what is not a packet is refused, with the reason
   set the itemDelimiter to "|"
   repeat for each line tCase in "0000|no such type" & return & "f000|no such type" & return & \
         "360500016100|a publish with qos 3" & return & "380300016100|a duplicate at qos 0" & return & \
         "3205000161" & "0000|a publish with id 0" & return & "800600010001610" & "0|a subscribe without flags 2" & return & \
         "82020001|a subscribe with no filter" & return & "8206000100016103|a subscription with qos 3" & return & \
         "60020001|a pubrel without flags 2" & return & "c001|a length that does not fit" & return & \
         "c00100|a ping with a body" & return & "4003000100|bytes after the end" & return & \
         "40020000|an acknowledgement with id 0" & return & "20020200|connack with reserved flags" & return & \
         "100d00044d5154540403003c000163|connect with its reserved flag" & return & \
         "101000044d5154540442003c000163000170|a password without a user name" & return & \
         "100d00044d5154540502003c000163|a protocol level that is not 4" & return & \
         "30|one byte" & return & "30ffffffff01|a length of five bytes" & return & "3005000a61|a field that runs past the end"
      put item 1 of tCase into tHex
      put item 2 of tCase into tName
      put mqttDecode(hexBytes(tHex)) into tQ
      check (tQ["error"] begins with "mqttxt:" and tQ["type"] is empty), "mqttDecode refuses" && tName, tQ["error"] && tQ["type"]
   end repeat
   set the itemDelimiter to comma
   -- a publish to a wildcard is read, so that it can be acknowledged and dropped
   put mqttDecode(hexBytes("32070003612f2b0009")) into tQ
   check (tQ["type"] is "publish" and tQ["badTopic"] is not empty and tQ["id"] is 9 and tQ["topic"] is empty), "a PUBLISH to a/+ is read with badTopic set", tQ["badTopic"]
   put mqttDecode(hexBytes("30040002c328")) into tQ
   check (tQ["type"] is "publish" and tQ["badTopic"] is not empty), "a PUBLISH whose topic is not UTF-8 is read with badTopic set"

   -- what mqttEncode will not build
   put empty into tP
   check (mqttEncode("text") is empty and mqttLastError() begins with "mqttxt:"), "mqttEncode refuses what is not an array"
   put "telegram" into tP["type"]
   check (mqttEncode(tP) is empty and mqttLastError() begins with "mqttxt:"), "mqttEncode refuses a type that does not exist"
   put "publish" into tP["type"]
   put "a/#" into tP["topic"]
   check (mqttEncode(tP) is empty), "mqttEncode refuses a PUBLISH to a wildcard"
   put "a" into tP["topic"]
   put 1 into tP["qos"]
   check (mqttEncode(tP) is empty), "mqttEncode refuses a QoS 1 PUBLISH with no id"
   put 3 into tP["qos"]
   put 5 into tP["id"]
   check (mqttEncode(tP) is empty), "mqttEncode refuses qos 3"
   put empty into tP
   put "subscribe" into tP["type"]
   put 5 into tP["id"]
   check (mqttEncode(tP) is empty), "mqttEncode refuses a SUBSCRIBE with no filter"
   put "puback" into tP["type"]
   put 0 into tP["id"]
   check (mqttEncode(tP) is empty), "mqttEncode refuses id 0"
   put 65536 into tP["id"]
   check (mqttEncode(tP) is empty), "mqttEncode refuses id 65536"
   put "pingreq" into tP["type"]
   check (mqttEncode(tP) is not empty and mqttLastError() is empty), "a packet that is built clears the last error"

   -- nothing is anybody's before a client exists
   same mqttState(424242), empty, "mqttState of no client is empty"
   same mqttIsConnected(424242), false, "mqttIsConnected of no client is false"
   check (mqttInfo(424242) is empty), "mqttInfo of no client is empty"
   same mqttSubscriptions(424242), empty, "mqttSubscriptions of no client is empty"
   same mqttLastError(424242), empty, "mqttLastError of no client is empty"
   mqttPublish 424242, "a", "b"
   refused the result, "mqttxt: no such client", "mqttPublish to no client is refused"
   mqttSubscribe 424242, "a"
   refused the result, "mqttxt: no such client", "mqttSubscribe for no client is refused"
   mqttUnsubscribe empty, "a"
   refused the result, "mqttxt: no such client", "mqttUnsubscribe for no client is refused"
   mqttDisconnect 424242
   refused the result, "mqttxt: no such client", "mqttDisconnect of no client is refused"
   mqttDrop 424242
   refused the result, "mqttxt: no such client", "mqttDrop of no client is refused"
   mqttReconnect 424242
   refused the result, "mqttxt: no such client", "mqttReconnect of no client is refused"
   mqttWaitForConnection 424242
   refused the result, "mqttxt: no such client", "mqttWaitForConnection for no client is refused"
   mqttWaitForDelivery 424242
   refused the result, "mqttxt: no such client", "mqttWaitForDelivery for no client is refused"

   -- the socket messages of sockets that are not mqttxt's are not mqttxt's
   same mqttSocketClosed("127.0.0.1:9"), false, "mqttSocketClosed is false for a socket that is not ours"
   same mqttSocketError("127.0.0.1:9|mine", "an error"), false, "mqttSocketError is false for a socket that is not ours"
   same mqttSocketTimeout("127.0.0.1:9"), false, "mqttSocketTimeout is false for a socket that is not ours"
   same mqttSocketClosed("127.0.0.1:9|mqttxtzzzzzz-7"), false, "a socket of another copy of the library is not this copy's"

   -- an address read without connecting. Every scheme's own port is asked
   -- for here and nowhere else: a client given such an address would open
   -- a connection on this computer's standard ports, where a broker of the
   -- tester's own may be listening, and no test touches one of those.
   put the openSockets into tSockets
   set the itemDelimiter to comma
   repeat for each line tCase in "mqtt://localhost,tcp,1883" & return & "tcp://localhost,tcp,1883" & return & \
         "mqtts://localhost,tls,8883" & return & "ssl://localhost,tls,8883" & return & "tls://localhost,tls,8883" & return & \
         "ws://localhost,ws,80" & return & "wss://localhost,wss,443" & return & "MQTT://localhost,tcp,1883" & return & \
         "localhost,tcp,1883"
      put mqttAddressInfo(item 1 of tCase) into tInfo
      same tInfo["transport"] && tInfo["port"], item 2 of tCase && item 3 of tCase, item 1 of tCase && "is" && item 2 of tCase && "on port" && item 3 of tCase
   end repeat
   put mqttAddressInfo("mqtts://Home.Example.TEST") into tInfo
   same tInfo["transport"] && tInfo["host"] && tInfo["port"] && tInfo["secure"], "tls home.example.test 8883 true", "mqttAddressInfo reads mqtts://: TLS, the name in lower case, port 8883"
   same tInfo["address"] && "[" & tInfo["path"] & "]", "mqtts://home.example.test:8883 []", "... and writes the address out in full, with no path"
   put mqttAddressInfo("ws://us%65r:p%40ss%3Aword@127.0.0.1:9001") into tInfo
   same tInfo["transport"] && tInfo["port"] && tInfo["path"] && tInfo["secure"], "ws 9001 /mqtt false", "a WebSocket address with no path gets /mqtt, and ws:// is not secure"
   same tInfo["address"], "ws://127.0.0.1:9001/mqtt", "... and its address is written without the user and the password"
   put the keys of tInfo into tKeys
   sort lines of tKeys
   replace return with comma in tKeys
   same tKeys, "address,host,path,port,secure,transport", "mqttAddressInfo answers with six keys: no user name and no password among them"
   put mqttAddressInfo("wss://127.0.0.1/a/path?x=1#part") into tInfo
   same tInfo["port"] && tInfo["path"] && tInfo["secure"], "443 /a/path?x=1 true", "a WebSocket address keeps its path and its query"
   same tInfo["address"], "wss://127.0.0.1:443/a/path?...", "... and what follows the ? is not shown: some services put a key there"
   put mqttAddressInfo("http://127.0.0.1") into tInfo
   check (tInfo["error"] begins with "mqttxt: an address begins" and the number of lines of the keys of tInfo is 1), "an address mqttConnect would refuse: one key, error", tInfo["error"]
   put mqttAddressInfo("mqtt://someone:hunter2secret@127.0.0.1:99999") into tInfo
   check (tInfo["error"] begins with "mqttxt:" and not (tInfo["error"] contains "hunter2secret") and not (tInfo["error"] contains "someone")), "... and its refusal does not repeat the address", tInfo["error"]
   -- a / ? or # in a password that was not written as %XX: what is left
   -- of the password must not be taken for a path, and be shown as one
   repeat for each item tCase in "mqtt://someone:hunter2/secret@127.0.0.1,ws://someone/x:hunter2secret@127.0.0.1,wss://someone?hunter2secret@127.0.0.1/mqtt,ws://someone#hunter2secret@127.0.0.1"
      put mqttAddressInfo(tCase) into tInfo
      check (tInfo["error"] begins with "mqttxt: the address has an @ after its path has begun" and not (tInfo["error"] contains "hunter2") and not (tInfo["error"] contains "someone")), "an @ after the path has begun is refused, and not repeated:" && char 1 to offset("someone", tCase) - 1 of tCase & "...", tInfo["error"]
   end repeat
   put mqttAddressInfo("ws://127.0.0.1/a%40b") into tInfo
   same tInfo["path"], "/a%40b", "... an @ of the path's own is written %40"
   put mqttAddressInfo(empty) into tInfo
   same tInfo["error"], "mqttxt: no broker address", "no address at all is refused"
   same the openSockets, tSockets, "mqttAddressInfo opened no socket"
   same mqttClients(), empty, "... and made no client"
end testPure

on testRefusals
   local tOpts, tCase, tStart, tClient, tInfo, tSock
   -- addresses that are not addresses: nothing is opened for any of them
   set the itemDelimiter to "|"
   repeat for each line tCase in "|empty" & return & "http://127.0.0.1|a scheme that is not MQTT's" & return & \
         "mqtt://|no host" & return & "mqtt://127.0.0.1:0|port 0" & return & "mqtt://127.0.0.1:70000|port 70000" & return & \
         "mqtt://127.0.0.1:1e3|a port that is not digits" & return & "mqtt://[::1]:1883|an IPv6 address" & return & \
         "mqtt://127.0.0.1/some/path|a path that is not a WebSocket's" & return & \
         "mqtt://caf" & utf8("233") & ".example.test|a host that is not ASCII" & return & \
         "mqtt://127.0.0.1:1883:1|two ports" & return & "mqtt://a b|a space in the host"
      mqttConnect item 1 of tCase
      put the result into tStart
      put it into tClient
      check (tStart begins with "mqttxt:" and tClient is empty), "mqttConnect refuses" && item 2 of tCase, tStart && "/" && tClient
   end repeat
   set the itemDelimiter to comma
   -- a refusal never repeats the address: it may hold a password
   mqttConnect "mqtt://someone:hunter2secret@127.0.0.1:99999"
   put the result into tStart
   check (tStart begins with "mqttxt:" and not (tStart contains "hunter2secret") and not (tStart contains "someone")), "a refusal does not repeat the address", tStart

   -- options that are not options (the address is the port nothing
   -- listens on: were one of them taken, the client would reach nobody)
   repeat for each line tCase in "colour,red,not an option" & return & "keepAlive,70000,keepAlive" & return & \
         "keepAlive,soon,keepAlive" & return & "cleanSession,perhaps,cleanSession" & return & \
         "willMessage,gone,willMessage needs a willTopic" & return & "willQos,1,willQos needs a willTopic" & return & \
         "verify,maybe,verify" & return & "timeout,5,timeout" & return & "reconnectMin,1,reconnectMin" & return & \
         "maxInflight,0,maxInflight" & return & "maxQueue,-1,maxQueue" & return & "maxPacket,3,maxPacket" & return & \
         "caFile,/nowhere/ca.pem,caFile is for" & return & "target,button 99 of stack nowhere,the target" & return & \
         "password,alone,MQTT 3.1.1 takes a password only with a user name" & return & "cleanSession,false,a session the broker keeps"
      put empty into tOpts
      put item 2 of tCase into tOpts[item 1 of tCase]
      mqttConnect "mqtt://127.0.0.1:" & sConf["dead"], tOpts
      put the result into tStart
      put it into tClient
      check (tStart begins with ("mqttxt: " & item 3 of tCase) and tClient is empty), "the option" && item 1 of tCase && "=" && item 2 of tCase && "is refused", tStart
   end repeat
   put empty into tOpts
   put "a/#" into tOpts["willTopic"]
   mqttConnect "mqtt://127.0.0.1:" & sConf["dead"], tOpts
   refused the result, "mqttxt: the willTopic is not a topic", "a will to a wildcard is refused"
   put "a" into tOpts["willTopic"]
   put "x" into tOpts["willMessage"]
   put "y" into tOpts["willData"]
   mqttConnect "mqtt://127.0.0.1:" & sConf["dead"], tOpts
   refused the result, "mqttxt: give willMessage or willData", "a will with a message and data is refused"
   put empty into tOpts
   put "/nowhere/ca.pem" into tOpts["caFile"]
   mqttConnect "mqtts://localhost:" & sConf["dead"], tOpts
   refused the result, "mqttxt: no file at the caFile", "a caFile that is not there is refused"
   put sConf["ca"] into tOpts["caFile"]
   put false into tOpts["verify"]
   mqttConnect "mqtts://localhost:" & sConf["dead"], tOpts
   refused the result, "mqttxt: caFile has no use when verify is false", "caFile with verify false is refused"
   mqttConnect "mqtt://127.0.0.1:" & sConf["dead"], "not an array"
   refused the result, "mqttxt: the options are an array", "options that are not an array are refused"
   same mqttClients(), empty, "no refused connection left a client behind"

   -- what an address says, read back (nothing answers on the dead port;
   -- the client is dropped before it finds out)
   put empty into tOpts
   put false into tOpts["reconnect"]
   mqttConnect "127.0.0.1:" & sConf["dead"], tOpts
   put it into tClient
   put mqttInfo(tClient) into tInfo
   same tInfo["transport"] && tInfo["host"] && tInfo["port"] && tInfo["address"], "tcp 127.0.0.1" && sConf["dead"] && "mqtt://127.0.0.1:" & sConf["dead"], "a host and port alone are mqtt://"
   check matchText(tInfo["clientId"], "^mqttxt[0-9a-f]{16}$"), "a clientId is made up when none is given", tInfo["clientId"]
   same tInfo["keepAlive"] && tInfo["cleanSession"] && tInfo["state"], "60 true connecting", "the defaults: keepAlive 60, cleanSession true"
   mqttReconnect tClient
   refused the result, "mqttxt: the client is connecting", "mqttReconnect is refused while a client connects, before its socket is there"
   -- the engine knows a socket by its name, and mqttxt knows its own by
   -- theirs, also once it has let go of them
   put openedOne() into tSock
   check matchText(tSock, "^127\.0\.0\.1:[0-9]+\|mqttxt[0-9a-f]{6}-[0-9]+$"), "an mqttxt socket is named host:port|mqttxt, this copy's tag and a number", tSock
   mqttReconnect tClient
   refused the result, "mqttxt: the client is connecting", "... and once it is"
   same mqttSocketClosed(tSock), true, "a message for a socket of a live client is mqttxt's"
   mqttDrop tClient
   same mqttSocketClosed(tSock), true, "a socket mqttxt has let go of is still its own"
   mqttConnect "wss://us%65r:p%40ss%3Aword@LOCALHOST:" & sConf["dead"] & "/a/path?x=1", tOpts
   put it into tClient
   put mqttInfo(tClient) into tInfo
   same tInfo["transport"] && tInfo["host"] && tInfo["port"], "wss localhost" && sConf["dead"], "wss:// with a user, a password and a path"
   same tInfo["address"], "wss://localhost:" & sConf["dead"] & "/a/path?...", "the address is shown without the user, the password and what follows the ?"
   mqttDrop tClient
   same mqttClients(), empty, "a dropped client is gone"
   settle 300

   -- what a client refuses
   mqttConnect "mqtt://127.0.0.1:" & sConf["dead"], tOpts
   put it into tClient
   mqttPublish tClient, "a/#", "x"
   refused the result, "mqttxt: not a topic to publish to", "mqttPublish to a wildcard is refused"
   mqttPublish tClient, "a", "x", 3
   refused the result, "mqttxt: qos is 0, 1 or 2", "mqttPublish with qos 3 is refused"
   mqttPublish tClient, "a", "x", 1, "sometimes"
   refused the result, "mqttxt: retain is true or false", "mqttPublish with a retain that is not a flag is refused"
   mqttSubscribe tClient, "a/#/b"
   refused the result, "mqttxt: not a topic filter", "mqttSubscribe to a filter that is not one is refused"
   mqttSubscribe tClient, "a", 4
   refused the result, "mqttxt: qos is 0, 1 or 2", "mqttSubscribe with qos 4 is refused"
   mqttSubscribe tClient, "a", 1, "not a handler"
   refused the result, "mqttxt: not a handler name", "mqttSubscribe with a handler name that is not one is refused"
   mqttSubscribe tClient, "$share/group"
   refused the result, "mqttxt: a shared subscription is", "a shared subscription with no filter is refused"
   mqttUnsubscribe tClient, "a/#/b"
   refused the result, "mqttxt: not a topic filter", "mqttUnsubscribe from a filter that is not one is refused"
   mqttDisconnect tClient, "soon"
   refused the result, "mqttxt: the wait is", "mqttDisconnect with a wait that is not a number is refused"
   mqttDrop tClient
   settle 300
end testRefusals

--------------------------------------------------------------------------
-- A broker that behaves: the Python one, and Mosquitto
--------------------------------------------------------------------------

on testBroker pName
   local tBase
   put "t/" & pName into tBase
   if not sPage then
      exchange pName && "tcp", addressOf("mqtt", pName & ".tcp"), tBase & "/tcp", 70000
      exchange pName && "tls", addressOf("mqtts", pName & ".tls"), tBase & "/tls", 70000
   end if
   exchange pName && "ws", addressOf("ws", pName & ".ws"), tBase & "/ws", 70000
   exchange pName && "wss", addressOf("wss", pName & ".wss"), tBase & "/wss", 70000
   retainedAndWill pName, addressOf("mqtt", pName & ".tcp"), tBase
   handlersAndFilters pName, addressOf("mqtt", pName & ".tcp"), tBase
   burst pName, addressOf("mqtt", pName & ".tcp"), tBase
   passwords pName, tBase
   keptSession pName, addressOf("mqtt", pName & ".tcp"), tBase
   withThePeer pName, addressOf("mqtt", pName & ".tcp"), tBase
end testBroker

-- One client over one transport: everything asked for before the
-- connection is up, all three qualities of service, text and bytes.
on exchange pLabel, pAddress, pBase, pBigSize
   local tOpts, tC, tRefusal, tI, tQos, tBig, tInfo, tOk, tNumber, tWant, tName
   put pBase into tName
   replace "/" with "-" in tName
   put opts("mx-" & tName) into tOpts
   -- (IN A PAGE the browser decides whom it trusts: the runner starts it
   -- trusting the test broker's key, and a caFile would be refused)
   if (pAddress begins with "mqtts:" or pAddress begins with "wss:") and not sPage then put sConf["ca"] into tOpts["caFile"]
   mqttConnect pAddress, tOpts
   put the result into tRefusal
   put it into tC
   same tRefusal, empty, pLabel & ": mqttConnect is accepted"
   check (tC is an integer and tC > 0), pLabel & ": it is the client's number", tC
   if tC is not an integer then exit exchange
   check (mqttState(tC) is "connecting" and not mqttIsConnected(tC)), pLabel & ": the client starts out connecting"
   -- asked for before the connection is up: kept, and sent when it is
   mqttSubscribe tC, pBase & "/#", 2
   same the result, empty, pLabel & ": mqttSubscribe before the connection is accepted"
   mqttPublish tC, pBase & "/q0", "zero", 0
   put it into tNumber
   same tNumber, 1, pLabel & ": the first message is number 1"
   mqttPublish tC, pBase & "/q1", "one" && utf8("233,8364"), 1
   mqttPublish tC, pBase & "/q2", "two", 2
   put it into tNumber
   same tNumber, 3, pLabel & ": the third message is number 3"
   mqttWaitForConnection tC, 15000
   put the result into tRefusal
   put it into tOk
   check (tOk is true), pLabel & ": mqttWaitForConnection", tRefusal && "/" && mqttLastError(tC)
   check (mqttState(tC) is "connected" and mqttIsConnected(tC)), pLabel & ": the client is connected"
   check awaitEv("connected" && tC && "false"), pLabel & ": mqttConnected, with no session present"
   check awaitEv("subscribed" && tC && "2" && pBase & "/#"), pLabel & ": mqttSubscribed, with the quality of service granted"
   repeat for each item tQos in "0,1,2"
      put awaitMsg(tC, pBase & "/q" & tQos) into tI
      put item (tQos + 1) of ("zero,one" && utf8("233,8364") & ",two") into tWant
      same sMsg[tI]["text"], tWant, pLabel & ": the QoS" && tQos && "message arrives"
      same sMsg[tI]["info"]["qos"] && sMsg[tI]["info"]["retained"] && sMsg[tI]["info"]["duplicate"] && sMsg[tI]["info"]["filter"], \
            tQos && "false false" && pBase & "/#", pLabel & ": ... with its quality of service and its filter"
      check awaitEv("published" && tC && (tQos + 1)), pLabel & ": mqttPublished for message" && (tQos + 1)
   end repeat
   same hexOf(sMsg[msgIndex(tC, pBase & "/q1")]["info"]["data"]), "6f6e6520c3a9e282ac", pLabel & ": text travels as UTF-8"
   -- bytes
   mqttPublishData tC, pBase & "/bin", patterned(256), 1
   put awaitMsg(tC, pBase & "/bin") into tI
   check (tI > 0 and bytesEqual(sMsg[tI]["info"]["data"], patterned(256))), pLabel & ": all 256 byte values arrive unchanged"
   check (tI > 0 and bytesEqual(sMsg[tI]["text"], patterned(256))), pLabel & ": a message that is not UTF-8 is handed over as its bytes"
   mqttPublish tC, pBase & "/empty", empty, 1
   put awaitMsg(tC, pBase & "/empty") into tI
   check (tI > 0 and sMsg[tI]["text"] is empty and sMsg[tI]["info"]["data"] is empty), pLabel & ": an empty message arrives empty"
   mqttPublishData tC, pBase & "/mid", patterned(200), 0
   put awaitMsg(tC, pBase & "/mid") into tI
   check (tI > 0 and bytesEqual(sMsg[tI]["info"]["data"], patterned(200))), pLabel & ": 200 bytes"
   put patterned(pBigSize) into tBig
   mqttPublishData tC, pBase & "/big", tBig, 2
   put awaitMsg(tC, pBase & "/big", empty, 1, 30000) into tI
   check (tI > 0 and bytesEqual(sMsg[tI]["info"]["data"], tBig)), pLabel & ":" && pBigSize && "bytes at QoS 2"
   mqttWaitForDelivery tC, 15000
   put it into tOk
   check (tOk is true), pLabel & ": mqttWaitForDelivery"
   put mqttInfo(tC) into tInfo
   same tInfo["state"] && tInfo["queued"] && tInfo["inFlight"] && tInfo["subscriptions"] && tInfo["connections"] && tInfo["sessionPresent"], \
         "connected 0 0 1 1 false", pLabel & ": mqttInfo"
   same tInfo["transport"], word 2 of pLabel, pLabel & ": the transport"
   same mqttSubscriptions(tC), "2" & tab & "mqttMessage" & tab & pBase & "/#", pLabel & ": mqttSubscriptions"
   check (tC is among the lines of mqttClients()), pLabel & ": mqttClients lists it"
   mqttDisconnect tC
   same the result, empty, pLabel & ": mqttDisconnect is accepted"
   check awaitEv("disconnected" && tC & " *"), pLabel & ": mqttDisconnected"
   same line 1 of evLines("disconnected" && tC & " *"), "disconnected" && tC & space, pLabel & ": ... with an empty reason"
   same mqttState(tC), empty, pLabel & ": the client's number names nothing afterwards"
   same evLines("error" && tC & " *"), empty, pLabel & ": no mqttError on the way"
end exchange

on retainedAndWill pName, pAddress, pBase
   local tA, tB, tC, tD, tOpts, tI
   put connectTo(pAddress, opts("mx-" & pName & "-ra")) into tA
   check isUp(tA), pName & ": a publisher connects"
   mqttPublish tA, pBase & "/r/kept", "remember me", 1, true
   mqttPublish tA, pBase & "/r/passing", "not kept", 1, false
   check delivered(tA), pName & ": a retained and a passing message are delivered"
   put connectTo(pAddress, opts("mx-" & pName & "-rb")) into tB
   mqttSubscribe tB, pBase & "/r/#", 1
   put awaitMsg(tB, pBase & "/r/kept") into tI
   check (tI > 0 and sMsg[tI]["text"] is "remember me" and sMsg[tI]["info"]["retained"] is true), pName & ": a later subscriber gets the retained message, marked retained"
   settle 300
   same msgCount(tB, pBase & "/r/passing"), 0, pName & ": ... and not the one that was not retained"
   -- an empty retained message clears the topic
   mqttPublish tA, pBase & "/r/kept", empty, 1, true
   put awaitMsg(tB, pBase & "/r/kept", empty, 2) into tI
   check (tI > 0 and sMsg[tI]["info"]["retained"] is false), pName & ": a subscriber gets the clearing message live, not marked retained"
   check delivered(tA), pName & ": the clearing message is delivered"
   put connectTo(pAddress, opts("mx-" & pName & "-rc")) into tC
   mqttSubscribe tC, pBase & "/r/#", 1
   check awaitEv("subscribed" && tC && "1" && pBase & "/r/#"), pName & ": a third client subscribes"
   settle 300
   same msgCount(tC, empty), 0, pName & ": ... and nothing is retained any more"
   bye tC

   -- the will: published when the client vanishes, not when it leaves
   mqttSubscribe tA, pBase & "/will/#", 1
   check awaitEv("subscribed" && tA && "1" && pBase & "/will/#"), pName & ": a witness subscribes to the wills"
   put opts("mx-" & pName & "-wd") into tOpts
   put pBase & "/will/vanished" into tOpts["willTopic"]
   put "gone without a word" && utf8("9760") into tOpts["willMessage"]
   put 1 into tOpts["willQos"]
   put connectTo(pAddress, tOpts) into tD
   check isUp(tD), pName & ": a client with a will connects"
   put opts("mx-" & pName & "-we") into tOpts
   put pBase & "/will/left" into tOpts["willTopic"]
   put hexBytes("00ff80") into tOpts["willData"]
   put connectTo(pAddress, tOpts) into tC
   check isUp(tC), pName & ": another client with a will connects"
   bye tC
   mqttDrop tD
   same the result, empty, pName & ": mqttDrop is accepted"
   put awaitMsg(tA, pBase & "/will/vanished") into tI
   check (tI > 0 and sMsg[tI]["text"] is ("gone without a word" && utf8("9760"))), pName & ": the broker publishes the will of a client that vanished"
   same line 1 of evLines("disconnected" && tD & " *"), "disconnected" && tD & space, pName & ": mqttDrop sends mqttDisconnected with an empty reason"
   same mqttState(tD), empty, pName & ": ... and the dropped client is gone"
   settle 300
   same msgCount(tA, pBase & "/will/left"), 0, pName & ": the will of a client that said goodbye is not published"
   bye tA
   bye tB
end retainedAndWill

on handlersAndFilters pName, pAddress, pBase
   local tA, tI, tH, tLines, tOnce
   put pBase & "/h" into tH
   put connectTo(pAddress, opts("mx-" & pName & "-h")) into tA
   mqttSubscribe tA, tH & "/+/temp", 1, "tempArrived"
   mqttSubscribe tA, tH & "/door/#", 0, "doorArrived"
   mqttSubscribe tA, tH & "/#", 1
   check isUp(tA), pName & ": a client with three subscriptions connects"
   check awaitEvCount("subscribed" && tA && "*", 3), pName & ": all three are confirmed"
   same mqttSubscriptions(tA), "1" & tab & "tempArrived" & tab & tH & "/+/temp" & return & "0" & tab & "doorArrived" & tab & tH & "/door/#" & return & \
         "1" & tab & "mqttMessage" & tab & tH & "/#", pName & ": mqttSubscriptions lists them in order"
   mqttPublish tA, tH & "/attic/temp", "21.5", 1
   mqttPublish tA, tH & "/door/front", "open", 1
   mqttPublish tA, tH & "/other", "x", 1
   mqttPublish tA, tH & "/last", "end", 1
   check (awaitMsg(tA, tH & "/last") > 0), pName & ": four messages come back"
   -- A broker may send one copy for each subscription that matches
   -- (Mosquitto can be set to); each copy calls each handler once.
   put (pName is "py") into tOnce
   put msgCount(tA, tH & "/attic/temp", "tempArrived") into tI
   check ((tOnce and tI is 1) or (not tOnce and tI >= 1)), pName & ": the handler named for home/+/temp gets its message", tI
   same sMsg[msgIndex(tA, tH & "/attic/temp", "tempArrived")]["info"]["filter"], tH & "/+/temp", pName & ": ... and is told which filter matched"
   put msgCount(tA, tH & "/attic/temp", "mqttMessage") into tI
   check ((tOnce and tI is 1) or (not tOnce and tI >= 1)), pName & ": mqttMessage gets it too, through the wider filter", tI
   same msgCount(tA, tH & "/attic/temp", "doorArrived"), 0, pName & ": a handler whose filter does not match is not called"
   check (msgCount(tA, tH & "/door/front", "doorArrived") >= 1), pName & ": the door handler gets the door's message"
   same msgCount(tA, tH & "/other", "tempArrived") + msgCount(tA, tH & "/other", "doorArrived"), 0, pName & ": a message only the wide filter matches goes to mqttMessage alone"
   check (msgCount(tA, tH & "/other", "mqttMessage") >= 1), pName & ": ... and arrives there"

   -- the same filter again changes its handler
   mqttSubscribe tA, tH & "/door/#", 1, "tempArrived"
   check awaitEv("subscribed" && tA && "1" && tH & "/door/#"), pName & ": subscribing again is confirmed with the new quality of service"
   same the number of lines of mqttSubscriptions(tA), 3, pName & ": ... and adds no subscription"
   mqttPublish tA, tH & "/door/back", "shut", 1
   check (awaitMsg(tA, tH & "/door/back", "tempArrived") > 0), pName & ": ... and the new handler gets the messages"
   same msgCount(tA, tH & "/door/back", "doorArrived"), 0, pName & ": ... the old one none"

   -- unsubscribing
   mqttUnsubscribe tA, tH & "/#"
   same the result, empty, pName & ": mqttUnsubscribe is accepted"
   check awaitEv("unsubscribed" && tA && tH & "/#"), pName & ": mqttUnsubscribed"
   same the number of lines of mqttSubscriptions(tA), 2, pName & ": the subscription is off the list"
   mqttPublish tA, tH & "/other2", "y", 1
   check delivered(tA), pName & ": a message for the filter that is gone is delivered to the broker"
   settle 300
   same msgCount(tA, tH & "/other2"), 0, pName & ": ... and does not come back"

   -- a subscription at QoS 0 gets a QoS 2 message at QoS 0
   mqttSubscribe tA, pBase & "/low", 0
   mqttPublish tA, pBase & "/low", "down", 2
   put awaitMsg(tA, pBase & "/low") into tI
   check (tI > 0 and sMsg[tI]["info"]["qos"] is 0), pName & ": a message arrives at the lower of the two qualities of service"
   bye tA
end handlersAndFilters

on burst pName, pAddress, pBase
   local tA, tI, tOrder, tWant, tT0, tOpts
   put opts("mx-" & pName & "-burst") into tOpts
   put connectTo(pAddress, tOpts) into tA
   mqttSubscribe tA, pBase & "/burst/#", 1
   check isUp(tA), pName & ": a client connects for a burst"
   put the milliseconds into tT0
   repeat with tI = 1 to 200
      mqttPublish tA, pBase & "/burst/" & tI, "message" && tI, 1
   end repeat
   check delivered(tA, 60000), pName & ": 200 QoS 1 messages are acknowledged"
   check awaitEvCount("message" && tA && "mqttMessage" && pBase & "/burst/*", 200, 60000), pName & ": all 200 come back"
   emit "# " & pName & ": 200 messages out and back in" && (the milliseconds - tT0) && "ms"
   put empty into tOrder
   put empty into tWant
   repeat with tI = 1 to sMsgCount
      if sMsg[tI]["client"] is tA and sMsg[tI]["topic"] begins with (pBase & "/burst/") then put sMsg[tI]["text"] & return after tOrder
   end repeat
   repeat with tI = 1 to 200
      put "message" && tI & return after tWant
   end repeat
   same tOrder, tWant, pName & ": ... in the order they were published"
   check awaitEvCount("published" && tA && "*", 200), pName & ": mqttPublished is sent for each"
   same evCount("published" && tA && "*"), 200, pName & ": ... once"
   bye tA
end burst

on passwords pName, pBase
   local tOpts, tC, tOk, tRefusal, tText, tN
   put opts("mx-" & pName & "-badpw") into tOpts
   put "not the password" into tOpts["password"]
   put connectTo(addressOf("mqtt", pName & ".tcp"), tOpts) into tC
   mqttWaitForConnection tC, 15000
   put the result into tRefusal
   put it into tOk
   check (tOk is empty and tRefusal begins with "mqttxt: the broker refused the connection"), pName & ": a wrong password is refused", tRefusal
   same mqttState(tC), "closed", pName & ": ... and the client is closed: it does not guess again"
   check awaitEv("error" && tC && "mqttxt: the broker refused the connection*"), pName & ": ... with an mqttError"
   same mqttLastError(tC), tRefusal, pName & ": mqttLastError keeps the reason"
   settle 700
   same evCount("error" && tC & " *"), 1, pName & ": ... and no second try was made"
   mqttPublish tC, pBase & "/x", "x"
   refused the result, "mqttxt: the client is closed", pName & ": a closed client takes no message"
   mqttReconnect tC
   same the result, empty, pName & ": mqttReconnect starts a closed client again"
   check awaitEvCount("error" && tC && "mqttxt: the broker refused the connection*", 2), pName & ": ... and it is refused again"
   mqttDisconnect tC
   check awaitEv("disconnected" && tC & " *"), pName & ": mqttDisconnect ends a closed client"
   same mqttState(tC), empty, pName & ": ... for good"

   -- the user and the password in the address, percent-encoded
   put empty into tOpts
   put "mx-" & pName & "-urlpw" into tOpts["clientId"]
   put connectTo(addressWithUser(pName & ".tcp"), tOpts) into tC
   check isUp(tC), pName & ": a user and a password in the address"
   same infoOf(tC, "address"), addressOf("mqtt", pName & ".tcp"), pName & ": ... which mqttInfo does not show"
   bye tC
   -- nobody
   put empty into tOpts
   put "mx-" & pName & "-anon" into tOpts["clientId"]
   put connectTo(addressOf("mqtt", pName & ".tcp"), tOpts) into tC
   check isUp(tC), pName & ": a client with no user name (this broker allows it)"
   bye tC
end passwords

on keptSession pName, pAddress, pBase
   local tOpts, tK, tP, tI, tS
   put pBase & "/s" into tS
   put opts("mx-" & pName & "-keeper") into tOpts
   put false into tOpts["cleanSession"]
   put connectTo(pAddress, tOpts) into tK
   check isUp(tK), pName & ": a client that keeps its session connects"
   check awaitEv("connected" && tK && "false"), pName & ": ... the first time there is no session yet"
   mqttSubscribe tK, tS & "/#", 1
   check awaitEv("subscribed" && tK && "1" && tS & "/#"), pName & ": ... it subscribes"
   bye tK
   put connectTo(pAddress, opts("mx-" & pName & "-sp")) into tP
   check isUp(tP), pName & ": while it is away, another client publishes"
   mqttPublish tP, tS & "/a", "kept a", 1
   mqttPublish tP, tS & "/b", "kept b", 2
   check delivered(tP), pName & ": ... two messages"
   put connectTo(pAddress, tOpts) into tK
   check isUp(tK), pName & ": the client comes back, as a new client with the same clientId"
   check awaitEv("connected" && tK && "true"), pName & ": mqttConnected says the session was kept"
   same infoOf(tK, "sessionPresent"), true, pName & ": mqttInfo says so too"
   put awaitMsg(tK, tS & "/a") into tI
   check (tI > 0 and sMsg[tI]["text"] is "kept a" and sMsg[tI]["info"]["qos"] is 1), pName & ": the first message it missed arrives, with no subscribing again"
   put awaitMsg(tK, tS & "/b") into tI
   check (tI > 0 and sMsg[tI]["text"] is "kept b"), pName & ": the second too"
   same sMsg[tI]["handler"] && "[" & sMsg[tI]["info"]["filter"] & "]", "mqttMessage []", pName & ": a message no subscription of this run matches goes to mqttMessage"
   -- the broker still holds the subscription: this run can end it
   mqttUnsubscribe tK, tS & "/#"
   check awaitEv("unsubscribed" && tK && tS & "/#"), pName & ": a subscription kept from an earlier run can be ended"
   mqttPublish tP, tS & "/c", "after", 1
   check delivered(tP), pName & ": a message after that is delivered to the broker"
   settle 300
   same msgCount(tK, tS & "/c"), 0, pName & ": ... and not to the client"
   bye tK
   bye tP
   -- the session is thrown away by connecting once with cleanSession true
   put true into tOpts["cleanSession"]
   put connectTo(pAddress, tOpts) into tK
   check isUp(tK), pName & ": the same clientId with cleanSession true"
   check awaitEv("connected" && tK && "false"), pName & ": ... finds no session"
   bye tK
end keptSession

-- A client nobody here wrote is at the same broker (the small Python one
-- in tools/mqttbroker.py): it answers a question with four messages.
on withThePeer pName, pAddress, pBase
   local tA, tI, tT
   put pBase & "/peer" into tT
   put connectTo(pAddress, opts("mx-" & pName & "-peer")) into tA
   mqttSubscribe tA, tT & "/tell/#", 2
   check isUp(tA), pName & ": a client connects to talk to the Python peer"
   check awaitEv("subscribed" && tA && "2" && tT & "/tell/#"), pName & ": ... and subscribes to its answers"
   mqttPublish tA, tT & "/ask", "go", 1
   check (awaitMsg(tA, tT & "/tell/done", empty, 1, 30000) > 0), pName & ": the peer answers"
   put msgIndex(tA, tT & "/tell/text") into tI
   check (tI > 0 and sMsg[tI]["text"] is ("from python: gr" & utf8("252,223") & "e" && utf8("8364")) and sMsg[tI]["info"]["qos"] is 1), pName & ": the peer's text arrives as text", sMsg[tI]["text"]
   put msgIndex(tA, tT & "/tell/bin") into tI
   check (tI > 0 and bytesEqual(sMsg[tI]["info"]["data"], patterned(256)) and sMsg[tI]["info"]["qos"] is 2), pName & ": the peer's 256 byte values arrive unchanged"
   put msgIndex(tA, tT & "/tell/empty") into tI
   check (tI > 0 and sMsg[tI]["text"] is empty), pName & ": the peer's empty message"
   put msgIndex(tA, tT & "/tell/big") into tI
   check (tI > 0 and bytesEqual(sMsg[tI]["info"]["data"], patterned(100000))), pName & ": the peer's 100000 bytes"
   bye tA
end withThePeer

--------------------------------------------------------------------------
-- TLS: who is trusted
--------------------------------------------------------------------------

-- A timer of this stack's own: how long it had to wait at most.
on testBeat
   if sBeatAt is empty then exit testBeat
   put max(sBeatMost, the milliseconds - sBeatAt) into sBeatMost
   put the milliseconds into sBeatAt
   send "testBeat" to me in 20 milliseconds
end testBeat

on testTls
   local tOpts, tC, tSaved, tText, tUntil, tA, tB
   put the sslCertificates into tSaved
   -- caFile is this client's alone: the app's own setting is as it was
   set the sslCertificates to "/nowhere/the-apps-own.pem"
   put opts("mx-tls-ca") into tOpts
   put sConf["ca"] into tOpts["caFile"]
   put connectTo(addressOf("mqtts", "py.tls"), tOpts) into tC
   check isUp(tC), "caFile: a broker whose authority is in the file is trusted", mqttLastError(tC)
   same the sslCertificates, "/nowhere/the-apps-own.pem", "caFile: the sslCertificates is what the app had set"
   bye tC
   -- ENGINE (docs/engine-findings.md): a folder in the sslCertificates is
   -- read from the current folder instead, so caFile is a file
   put sConf["cafolder"] into tOpts["caFile"]
   mqttConnect addressOf("mqtts", "py.tls"), tOpts
   refused the result, "mqttxt: no file at the caFile", "caFile: a folder is refused"
   put sConf["ca"] into tOpts["caFile"]
   -- without caFile the app's setting decides
   set the sslCertificates to sConf["ca"]
   put opts("mx-tls-app") into tOpts
   put connectTo(addressOf("mqtts", "py.tls"), tOpts) into tC
   check isUp(tC), "no caFile: the app's own sslCertificates is used", mqttLastError(tC)
   bye tC
   set the sslCertificates to empty
   -- and with neither, the computer's roots do not know the tests' authority
   put opts("mx-tls-unknown") into tOpts
   put false into tOpts["reconnect"]
   put connectTo(addressOf("mqtts", "py.tls"), tOpts) into tC
   check awaitEv("error" && tC && "*certificate*"), "an authority nobody trusts: mqttError names the certificate", line -1 of sEv
   same mqttState(tC), "closed", "... and the client is closed"
   mqttDisconnect tC
   -- a certificate for another name
   put opts("mx-tls-wrongname") into tOpts
   put sConf["ca"] into tOpts["caFile"]
   put connectTo(addressOf("mqtts", "f.wrongname"), tOpts) into tC
   check awaitEv("error" && tC && "*certificate*"), "a certificate for another host: mqttError", line -1 of sEv
   put line 1 of evLines("error" && tC && "*") into tText
   emit "# wrong name: " & tText
   same mqttState(tC), "closed", "... the client is closed, though reconnect is on: waiting does not change a certificate"
   check (mqttLastError(tC) contains "certificate"), "... mqttLastError keeps the reason"
   mqttDisconnect tC
   -- a certificate from an authority that is not in the file
   put "mx-tls-stray" into tOpts["clientId"]
   put connectTo(addressOf("mqtts", "f.stray"), tOpts) into tC
   check awaitEv("error" && tC && "*certificate*"), "a certificate from another authority: mqttError", line -1 of sEv
   put line 1 of evLines("error" && tC && "*") into tText
   emit "# another authority: " & tText
   same mqttState(tC), "closed", "... and the client is closed"
   mqttDisconnect tC
   -- the address has to carry the name the certificate is for
   put "mx-tls-ip" into tOpts["clientId"]
   put connectTo("mqtts://127.0.0.1:" & sConf["py.tls"], tOpts) into tC
   check awaitEv("error" && tC && "*certificate*"), "a certificate for localhost does not cover 127.0.0.1", line -1 of sEv
   mqttDisconnect tC
   -- a broker reached by its address, as on a home network: its
   -- certificate names the address (as its common name too, which is what
   -- engines up to OXT-Beyond 0.2.9 go by)
   put "mx-tls-address" into tOpts["clientId"]
   put connectTo("mqtts://127.0.0.1:" & sConf["py.tlsip"], tOpts) into tC
   check isUp(tC), "a certificate made for the address 127.0.0.1 is taken for that address", mqttLastError(tC)
   bye tC
   -- ENGINE (docs/engine-findings.md, finding 12): a trusted certificate
   -- that names only another host and has NO common name. Engines up to
   -- OXT-Beyond 0.2.9, and LiveCode's, take it for any host; mqttxt never
   -- sees a certificate, so it cannot refuse what the engine took. The
   -- test says which engine this is. It fails when it is neither, and when
   -- the runner was told that this engine refuses it (--strict-names).
   put opts("mx-tls-nocn") into tOpts
   put sConf["ca"] into tOpts["caFile"]
   put false into tOpts["reconnect"]
   put connectTo(addressOf("mqtts", "f.nocn"), tOpts) into tC
   put the milliseconds + 20000 into tUntil
   wait until evCount("connected" && tC && "*") > 0 or evCount("error" && tC && "*") > 0 or the milliseconds > tUntil with messages
   if evCount("error" && tC && "*certificate*") > 0 then
      check true, "a trusted certificate with no common name, for another host: this engine refuses it"
   else if evCount("connected" && tC && "*") > 0 and $MQTTXT_STRICT_NAMES is not "1" then
      emit "# ENGINE: a trusted certificate with no common name, for another host, was TAKEN (finding 12)"
      check true, "a trusted certificate with no common name, for another host: this engine takes it (its fault, noted)"
   else
      check false, "a trusted certificate with no common name, for another host: refused, or taken by an engine known to take it", line -1 of sEv
   end if
   mqttDisconnect tC
   -- verify false: no check at all
   put opts("mx-tls-noverify") into tOpts
   put false into tOpts["verify"]
   put connectTo(addressOf("mqtts", "f.stray"), tOpts) into tC
   check isUp(tC), "verify false: the same broker is taken", mqttLastError(tC)
   bye tC
   -- A broker that takes longer to start TLS (1.1 seconds) than a third of
   -- the timeout. The first two tries give their sockets up, for the
   -- engines that hold the first write back (finding 6); the third stays
   -- with its first. An engine that really holds it back needs luck then,
   -- so there is time for many tries. (Under Wine a Windows engine with a
   -- window keeps its timers waiting while TLS starts, finding 15: it is said
   -- how long.)
   put opts("mx-tls-slow") into tOpts
   put sConf["ca"] into tOpts["caFile"]
   put 2400 into tOpts["timeout"]
   put 100 into tOpts["reconnectMin"]
   put 100 into tOpts["reconnectMax"]
   put 0 into sBeatMost
   put the milliseconds into sBeatAt
   testBeat
   put connectTo(addressOf("mqtts", "f.latetls"), tOpts) into tC
   check awaitEv("connected" && tC && "*", 120000), "a broker that is slow at starting TLS: the client connects in the end", mqttLastError(tC)
   put empty into sBeatAt
   emit "# ... after" && evCount("error" && tC && "*") && "tries that failed; the longest this stack's own timer had to wait was" && sBeatMost && "ms"
   bye tC
   -- TLS asked of a port that does not speak it
   put opts("mx-tls-plainport") into tOpts
   put sConf["ca"] into tOpts["caFile"]
   put false into tOpts["reconnect"]
   put connectTo(addressOf("mqtts", "f.misc"), tOpts) into tC
   check awaitEv("error" && tC && "*TLS*"), "mqtts:// to a port without TLS: mqttError says TLS", line -1 of sEv
   -- ENGINE (docs/engine-findings.md, finding 10): the client before this
   -- one did not verify, which leaves the engine holding a text about a
   -- certificate for the next TLS failure of any socket. This is that
   -- failure, and the text is not its reason. (Where the engine only says
   -- that the socket closed, as on Windows, mqttxt names what can end a
   -- connection there, a certificate among it: that is not this text.)
   put line 1 of evLines("error" && tC && "*") into tText
   emit "# TLS to a port without it: " & tText
   check (tText is not empty and not (tText contains "the certificate of" or tText contains "issue")), "... and not an earlier connection's certificate", tText
   same mqttState(tC), "closed", "... and with reconnect false the client is closed"
   mqttDisconnect tC
   -- and no TLS asked of a port that does
   put opts("mx-tls-notls") into tOpts
   put false into tOpts["reconnect"]
   put connectTo(addressOf("mqtt", "py.tls"), tOpts) into tC
   check awaitEv("error" && tC && "*"), "mqtt:// to a TLS port: mqttError", line -1 of sEv
   put line 1 of evLines("error" && tC && "*") into tText
   emit "# plain to TLS: " & tText
   check (tText contains "not MQTT" or tText contains "closed the connection" or tText contains "no answer"), "... that says what happened", tText
   mqttDisconnect tC
   -- ENGINE (docs/engine-findings.md, finding 10): what goes wrong on one
   -- TLS connection of an app can end another that was well, on engines up
   -- to OXT-Beyond 0.2.9. So a client stands beside two that fail, one
   -- whose broker's certificate is refused and one whose broker hangs up
   -- without TLS's goodbye. Whatever the engine does to it, it is there in
   -- the end, and what it was given to send arrives.
   put opts("mx-tls-beside") into tOpts
   put sConf["ca"] into tOpts["caFile"]
   put 100 into tOpts["reconnectMin"]
   put 400 into tOpts["reconnectMax"]
   put connectTo(addressOf("mqtts", "py.tls"), tOpts) into tA
   mqttSubscribe tA, "t/beside/#", 1
   check isUp(tA), "a TLS client connects, to stand beside two that fail"
   check awaitEv("subscribed" && tA && "1 t/beside/#"), "... and subscribes"
   put opts("mx-tls-refused") into tOpts
   put sConf["ca"] into tOpts["caFile"]
   put false into tOpts["reconnect"]
   put connectTo(addressOf("mqtts", "f.stray"), tOpts) into tC
   check awaitEv("error" && tC && "*certificate*"), "beside it, a certificate is refused", line -1 of sEv
   mqttPublish tA, "t/beside/one", "after a refused certificate", 1
   check arrivesAfterQuiet(tA, "t/beside/one", "t/beside/nudge1"), "... and the client still sends and receives", mqttLastError(tA)
   mqttDisconnect tC
   put "mx-tls-twice" into tOpts["clientId"]
   put connectTo(addressOf("mqtts", "py.tls"), tOpts) into tC
   check isUp(tC), "beside it, a client connects", mqttLastError(tC)
   put connectTo(addressOf("mqtts", "py.tls"), tOpts) into tB
   check isUp(tB), "... and another with the same clientId", mqttLastError(tB)
   check awaitEv("disconnected" && tC && "mqttxt:*"), "... so that the broker hangs up on the first", line -1 of sEv
   put line 1 of evLines("disconnected" && tC && "*") into tText
   emit "# a broker that hangs up without TLS's goodbye: " & tText
   mqttPublish tA, "t/beside/two", "after a broker hung up", 1
   check arrivesAfterQuiet(tA, "t/beside/two", "t/beside/nudge2"), "... and the client beside them still sends and receives", mqttLastError(tA)
   same mqttState(tA), "connected", "... it is connected"
   emit "# ENGINE: the client beside them was connected" && infoOf(tA, "connections") && "time(s) (finding 10)"
   mqttDisconnect tC
   bye tB
   bye tA
   set the sslCertificates to tSaved
   settle 300
end testTls

--------------------------------------------------------------------------
-- WebSockets: a server that answers wrongly
--------------------------------------------------------------------------

on testWebSockets
   local tOpts, tC, tText, tI
   -- a path of the app's own
   put opts("mx-ws-path") into tOpts
   mqttSetLog true
   put connectTo("ws://127.0.0.1:" & sConf["py.ws"] & "/some/path?token=sesame", tOpts) into tC
   check isUp(tC), "ws://host:port/some/path?token=sesame connects", mqttLastError(tC)
   bye tC
   put mqttLog() into tText
   check (tText contains "GET /some/path?... (the WebSocket request)" and not (tText contains "sesame")), "... and the log leaves out what follows the ?", tText
   mqttSetLog false
   put "mx-ws-nopath" into tOpts["clientId"]
   put connectTo("ws://127.0.0.1:" & sConf["py.ws"], tOpts) into tC
   check isUp(tC), "ws://host:port with no path connects (the path is /mqtt)", mqttLastError(tC)
   bye tC
   -- answers that are not a WebSocket's
   put false into tOpts["reconnect"]
   put "mx-ws-404" into tOpts["clientId"]
   put connectTo(addressOf("ws", "f.ws404"), tOpts) into tC
   check awaitEv("error" && tC && "*answered the WebSocket request with*404*"), "a 404: mqttError repeats the server's answer", line -1 of sEv
   same mqttState(tC), "closed", "... and with reconnect false the client is closed"
   mqttDisconnect tC
   put "mx-ws-badaccept" into tOpts["clientId"]
   put connectTo(addressOf("ws", "f.wsbadaccept"), tOpts) into tC
   check awaitEv("error" && tC && "*does not belong to this request*"), "a wrong Sec-WebSocket-Accept is refused", line -1 of sEv
   mqttDisconnect tC
   put "mx-ws-wrongprotocol" into tOpts["clientId"]
   put connectTo(addressOf("ws", "f.wswrongprotocol"), tOpts) into tC
   check awaitEv("error" && tC && "*chose the WebSocket protocol chat*"), "a server that chooses another protocol is refused", line -1 of sEv
   mqttDisconnect tC
   put "mx-ws-noprotocol" into tOpts["clientId"]
   put connectTo(addressOf("ws", "f.wsnoprotocol"), tOpts) into tC
   check isUp(tC), "a server that names no protocol is taken, as browsers take it", mqttLastError(tC)
   bye tC
   -- a WebSocket asked of a port that speaks plain MQTT
   put "mx-ws-plainport" into tOpts["clientId"]
   put connectTo(addressOf("ws", "f.misc"), tOpts) into tC
   check awaitEv("error" && tC && "*WebSocket*"), "ws:// to a port that is not a WebSocket's: mqttError says so", line -1 of sEv
   mqttDisconnect tC
   -- a text frame ends the connection
   put opts("mx-ws-text") into tOpts
   put false into tOpts["reconnect"]
   put connectTo(addressOf("ws", "f.wstext"), tOpts) into tC
   check awaitEv("disconnected" && tC && "*sent text over the WebSocket*"), "a text frame from the server ends the connection", line -1 of sEv
   same mqttState(tC), "closed", "... the client is closed (reconnect false)"
   mqttDisconnect tC
   -- the server closes the WebSocket and says why, in two lines
   put opts("mx-ws-close") into tOpts
   put false into tOpts["reconnect"]
   put connectTo(addressOf("ws", "f.wsinject"), tOpts) into tC
   check isUp(tC), "a client connects to a WebSocket server that takes orders"
   mqttPublishData tC, "$test/wsclose", binaryEncode("n", 4001) & textEncode("out of" & return & "service", "UTF-8"), 0
   check awaitEv("disconnected" && tC && "*closed the WebSocket (code 4001: out of service)"), "... it closes with a reason: mqttDisconnected gives it, as one line", line -1 of sEv
   mqttDisconnect tC
   -- messages in pieces, with a ping in the middle of each
   exchange "pieces ws", addressOf("ws", "f.wspieces"), "t/pieces", 3000
   settle 300
end testWebSockets

--------------------------------------------------------------------------
-- Brokers that are not there, or not well
--------------------------------------------------------------------------

on testFaults
   local tOpts, tC, tOk, tRefusal, tN, tCase, tSock, tA, tI, tLog
   -- nothing listens
   put opts("mx-dead") into tOpts
   put false into tOpts["reconnect"]
   put connectTo(addressOf("mqtt", "dead"), tOpts) into tC
   check awaitEv("error" && tC && "mqttxt: could not connect to 127.0.0.1:*", 30000), "nothing listening: mqttError says it could not connect", line -1 of sEv
   same mqttState(tC), "closed", "... and with reconnect false the client is closed"
   check (mqttLastError(tC) begins with "mqttxt: could not connect to 127.0.0.1:"), "... mqttLastError keeps the reason"
   mqttWaitForConnection tC, 200
   put the result into tRefusal
   put it into tOk
   check (tOk is empty and tRefusal begins with "mqttxt: could not connect"), "mqttWaitForConnection on a closed client returns its error at once", tRefusal
   mqttReconnect tC
   check awaitEvCount("error" && tC && "mqttxt: could not connect*", 2, 30000), "mqttReconnect tries again, and it fails again", line -1 of sEv
   mqttDisconnect tC
   check awaitEv("disconnected" && tC & " *"), "mqttDisconnect ends it"
   -- waiting for a client that has given up ends when it does
   put opts("mx-gaveup") into tOpts
   put false into tOpts["reconnect"]
   put connectTo(addressOf("mqtt", "dead"), tOpts) into tC
   mqttPublish tC, "t/never", "kept", 1
   put the milliseconds into tN
   mqttWaitForDelivery tC, 60000
   put the result into tRefusal
   check (tRefusal begins with "mqttxt: 1 of the client's messages and subscriptions were not delivered: the client is closed (could not connect to 127.0.0.1:" and the milliseconds - tN < 30000), "mqttWaitForDelivery ends when its client has closed for good, and says why", tRefusal
   same infoOf(tC, "queued"), 1, "... whose queue is kept"
   mqttDisconnect tC
   -- ENGINE (docs/engine-findings.md, finding 11): the open message of a
   -- refused connection can come when the engine has let go of the socket
   -- already. That is a matter of moments, so it is staged here: the
   -- socket is closed behind mqttxt's back, which the engine reports to
   -- nobody, and when it is gone its open message is sent.
   put opts("mx-gone") into tOpts
   put false into tOpts["reconnect"]
   put connectTo(addressOf("mqtt", "dead"), tOpts) into tC
   put openedOne() into tSock
   close socket tSock
   wait 200 milliseconds with messages
   check (peerAddress(tSock) is "not an open socket" and mqttState(tC) is "connecting"), "a socket that is gone while its client waits for it to open", peerAddress(tSock) && mqttState(tC)
   mqttOnSocketOpen tSock
   check awaitEv("error" && tC && "*", 30000), "... its open message comes: mqttError", line -1 of sEv
   check (mqttLastError(tC) begins with "mqttxt: could not connect to 127.0.0.1:"), "... says that it could not connect, not that it could not send", mqttLastError(tC)
   mqttDisconnect tC

   -- The engine's words about a socket carry the system's error number,
   -- and mqttxt says what that number means: only for the number itself.
   -- ("Error 0 on socket" is what a Windows engine says of a write that
   -- failed, and a 0 is part of other numbers on every system; so is the
   -- beginning of a number.)
   if the platform is "Win32" then
      put 10061 into tN
   else if the platform is "MacOS" or the platform is "iphone" then
      put 61 into tN
   else
      put 111 into tN
   end if
   set the itemDelimiter to "|"
   repeat for each line tCase in ("Error" && tN && "reading socket|: the connection was refused|the number of a refused connection is said in words") & return & \
         "Error 0 on socket||the number 0 is explained as nothing" & return & \
         ("Error" && char 1 to -2 of tN && "on socket||the beginning of a number is not that number") & return & \
         "Error 32 on socket|: the other side had closed the connection|a write to a connection the other side has closed"
      -- Windows has another number for the last one
      if the platform is "Win32" and item 1 of tCase is "Error 32 on socket" then put "Error 10058 on socket" into item 1 of tCase
      put opts("mx-errno") into tOpts
      put false into tOpts["reconnect"]
      put connectTo(addressOf("mqtt", "py.tcp"), tOpts) into tC
      if not isUp(tC) then
         check false, "a client is up for:" && item 3 of tCase
         next repeat
      end if
      put openOne() into tSock
      same mqttSocketError(tSock, item 1 of tCase), true, "mqttSocketError takes the message for its socket (" & item 1 of tCase & ")"
      same mqttLastError(tC), "mqttxt: the connection to 127.0.0.1 failed (" & item 1 of tCase & item 2 of tCase & ")", item 3 of tCase
      same mqttState(tC), "closed", "... and the connection is over"
      mqttDrop tC
      settle 100
   end repeat
   -- ENGINE (docs/engine-findings.md, finding 13): a Windows engine with a
   -- window gives a connection that the other side ended as the number of
   -- one that was cut, where others say that it closed. Before the first
   -- answer that is what a wrong port does, so the reason has to say more
   -- than the number. A port that never answers holds a client at each of
   -- the three steps (the log says when it is there), and the number is
   -- handed over as the engine does it.
   if the platform is "Win32" then
      put "Error 10053 on socket: the connection was aborted" into tN
   else if the platform is "MacOS" or the platform is "iphone" then
      put "Error 54 on socket: the connection was reset" into tN
   else
      put "Error 104 on socket: the connection was reset" into tN
   end if
   repeat for each line tCase in "mqtt|127.0.0.1 closed the connection instead of accepting it (NUMBER)|a broker that cuts the line instead of accepting|> CONNECT" & return & \
         "ws|127.0.0.1 closed the connection instead of answering the WebSocket request (NUMBER)|a server that cuts the line instead of answering the WebSocket request|> GET " & return & \
         "mqtts|localhost closed the connection while TLS was starting (NUMBER; a broker whose certificate is not trusted ends this way too, and so does a port that does not speak TLS)|a port that cuts the line while TLS starts|-- TLS starting"
      replace "NUMBER" with tN in tCase
      put opts("mx-cut") into tOpts
      put false into tOpts["reconnect"]
      mqttSetLog true
      put connectTo(addressOf(item 1 of tCase, "f.silent"), tOpts) into tC
      -- its first bytes gone, and nothing but silence after them
      get awaitLog("[" & tC & "]" && item 4 of tCase)
      settle 200
      put openOne() into tSock
      same mqttState(tC), "connecting", item 3 of tCase & ": the client waits for its answer"
      get mqttSocketError(tSock, char 1 to (offset(":", tN) - 1) of tN)
      same mqttLastError(tC), "mqttxt:" && item 2 of tCase, "... the reason says what that means, and gives the number"
      mqttDrop tC
      mqttSetLog false
      settle 100
   end repeat
   set the itemDelimiter to comma

   -- ENGINE (docs/engine-findings.md, finding 5): what the engine has yet
   -- to say about a socket that was closed reaches the next one that is
   -- opened, and ends it. That is made as bad as it gets here: a socket
   -- whose other side has hung up is closed before the engine has looked,
   -- and a client is made in the same handler, which in every second round
   -- goes on for a while. mqttxt's log says whether its first socket was
   -- the one that got through.
   repeat with tI = 1 to 10
      if tI <= 5 then
         put "a client whose broker had hung up is dropped" into tCase
         put connectTo(addressOf("mqtt", "f.inject"), opts("mx-left-" & tI)) into tA
         check isUp(tA), tCase && "(" & tI & "): it was connected", mqttLastError(tA)
         mqttPublish tA, "$test/drop", "now", 0
         keepBusy 60
         mqttDrop tA
      else
         put "a socket of the app's own is closed after the other side" into tCase
         put "127.0.0.1:" & sConf["f.misc"] & "|own" & tI into tSock
         open socket to tSock
         -- a packet of kind 0, which there is not: the broker hangs up
         write numToByte(0) & numToByte(0) to socket tSock
         keepBusy 60
         close socket tSock
      end if
      mqttSetLog true
      put connectTo(addressOf("mqtt", "py.tcp"), opts("mx-right-" & tI)) into tC
      if tI mod 2 is 0 then keepBusy 120
      check isUp(tC), tCase && "(" & tI & "), and a new client is made at once: it connects", mqttLastError(tC)
      put mqttLog() into tLog
      mqttSetLog false
      check (tLog contains "connecting to" and not (tLog contains "once more") and evCount("error" && tC && "*") is 0), "... with its first socket", tLog
      bye tC
   end repeat

   -- a broker that hangs up
   put opts("mx-closing") into tOpts
   put 100 into tOpts["reconnectMin"]
   put 300 into tOpts["reconnectMax"]
   put connectTo(addressOf("mqtt", "f.closing"), tOpts) into tC
   check awaitEvCount("error" && tC && "*closed the connection instead of accepting it*", 3, 30000), "a broker that hangs up: the client keeps trying", line -1 of sEv
   check (mqttState(tC) is among the items of "waiting,connecting"), "... its state is waiting or connecting", mqttState(tC)
   mqttWaitForConnection tC, 300
   put the result into tRefusal
   put it into tOk
   check (tOk is empty and tRefusal begins with "mqttxt:"), "mqttWaitForConnection gives up after its time", tRefusal
   mqttReconnect tC
   put the result into tRefusal
   check (tRefusal is empty or tRefusal begins with "mqttxt: the client is connecting"), "mqttReconnect during the wait starts the next try now", tRefusal
   mqttDisconnect tC
   check awaitEv("disconnected" && tC & " *"), "mqttDisconnect ends a client that was trying"
   put evCount("error" && tC & " *") into tN
   settle 800
   same evCount("error" && tC & " *"), tN, "... and it tries no more"

   -- an answer that is not MQTT
   put opts("mx-garbage") into tOpts
   put false into tOpts["reconnect"]
   put connectTo(addressOf("mqtt", "f.garbage"), tOpts) into tC
   check awaitEv("error" && tC && "*answered with something that is not MQTT*"), "a web server on the port: mqttError says it is not MQTT, at once", line -1 of sEv
   mqttDisconnect tC

   -- a broker that sends one byte at a time
   exchange "fragment tcp", addressOf("mqtt", "f.fragment"), "t/fragment", 1500

   brokerSays
   settle 300
end testFaults

-- What a broker says that is not "welcome", and what follows from it.
-- None of it is about what carries the connection, so a page runs it
-- too (testPage).
on brokerSays
   local tOpts, tC, tOk, tRefusal, tT0, tN, tI, tTook, tLimit, tWhy, tLog
   -- every refusal a broker can give
   repeat with tI = 1 to 5
      put connectTo(addressOf("mqtt", "f.refuse" & tI), opts("mx-refuse" & tI)) into tC
      check awaitEv("error" && tC && "mqttxt: the broker refused the connection: *" & item tI of "does not speak MQTT 3.1.1,does not take the clientId mx-refuse2,is not available now,the user name or password is wrong,is not allowed to connect" & "*"), \
            "CONNACK" && tI & ": mqttError says why", line -1 of sEv
      if tI is 3 then
         check (mqttState(tC) is among the items of "waiting,connecting"), "CONNACK 3 (not available): the client tries again", mqttState(tC)
      else
         same mqttState(tC), "closed", "CONNACK" && tI & ": the client is closed"
      end if
      mqttDisconnect tC
   end repeat

   -- A broker that never answers, and a queue with a limit. A computer that
   -- stops for a moment can use up a short timeout before the broker is
   -- reached at all, and the reason then says "while connecting". That is
   -- not what is tested here, so it is said, and tried with a longer one.
   repeat for each item tLimit in "1200,6000,30000"
      put opts("mx-silent") into tOpts
      put tLimit into tOpts["timeout"]
      put false into tOpts["reconnect"]
      put 3 into tOpts["maxQueue"]
      mqttSetLog true
      put the milliseconds into tT0
      put connectTo(addressOf("mqtt", "f.silent"), tOpts) into tC
      if tLimit is 1200 then
         repeat with tI = 1 to 3
            mqttPublish tC, "t/silent/" & tI, "waiting", 1
         end repeat
         same the result, empty, "maxQueue 3: three messages wait for the connection"
         mqttPublish tC, "t/silent/4", "one too many", 1
         refused the result, "mqttxt: not connected, and no more than 3 messages wait", "... the fourth is refused"
         same infoOf(tC, "queued"), 3, "... mqttInfo counts the three"
         mqttWaitForDelivery tC, 200
         put the result into tRefusal
         put it into tOk
         check (tOk is empty and tRefusal begins with "mqttxt: 3 of the client's messages"), "mqttWaitForDelivery says what was not delivered", tRefusal
      end if
      get awaitEv("error" && tC && "*", tLimit * 2 + 15000)
      put the milliseconds - tT0 into tTook
      put mqttLastError(tC) into tWhy
      put mqttLog() into tLog
      if tWhy is not "mqttxt: no answer from 127.0.0.1 while connecting" then exit repeat
      emit "# a timeout of" && tLimit && "ms was used up before the broker was reached"
      mqttDisconnect tC
   end repeat
   mqttSetLog false
   check (tWhy begins with "mqttxt: no answer from 127.0.0.1 while waiting for it to accept the connection"), "a broker that never answers: mqttError after the timeout", tWhy & return & tLog
   check (tTook >= tLimit - 100 and tTook < tLimit * 2 + 8000), "... after about the time asked for", tTook && "of" && tLimit
   same mqttState(tC), "closed", "... the client is closed (reconnect false)"
   mqttDisconnect tC

   -- two clients with one clientId: the broker throws the first out
   put opts("mx-twin") into tOpts
   put false into tOpts["reconnect"]
   put connectTo(addressOf("mqtt", "py.tcp"), tOpts) into tC
   check isUp(tC), "a client connects"
   put connectTo(addressOf("mqtt", "py.tcp"), tOpts) into tN
   check isUp(tN), "a second client with the same clientId connects"
   check awaitEv("disconnected" && tC && "mqttxt: the broker closed the connection*"), "... and the first is told that the broker closed its connection", line -1 of sEv
   same mqttState(tC) && mqttIsConnected(tN), "closed true", "... the first is closed, the second stays"
   mqttDisconnect tC
   bye tN

   -- maxInflight 1: one message at a time
   put opts("mx-one") into tOpts
   put 1 into tOpts["maxInflight"]
   put connectTo(addressOf("mqtt", "py.tcp"), tOpts) into tC
   check isUp(tC), "a client with maxInflight 1 connects"
   repeat with tI = 1 to 6
      mqttPublish tC, "t/one/" & tI, "m" & tI, (tI mod 2) + 1
   end repeat
   check (infoOf(tC, "inFlight") is 1 and infoOf(tC, "queued") is 5), "maxInflight 1: one message is on its way, five wait", infoOf(tC, "inFlight") && infoOf(tC, "queued")
   check delivered(tC), "... and all six are delivered"
   bye tC

   -- a subscription the broker refuses
   put connectTo(addressOf("mqtt", "py.tcp"), opts("mx-refusedsub")) into tC
   mqttSubscribe tC, "refused/x", 1
   mqttSubscribe tC, "t/allowed", 1
   check awaitEv("error" && tC && "mqttxt: the broker refused the subscription to refused/x"), "a subscription the broker refuses: mqttError", line -1 of sEv
   check awaitEv("subscribed" && tC && "1 t/allowed"), "... the other subscription is made"
   same mqttSubscriptions(tC), "1" & tab & "mqttMessage" & tab & "t/allowed", "... and the refused one is off the list"
   same mqttState(tC), "connected", "... the client stays connected"
   bye tC
end brokerSays

--------------------------------------------------------------------------
-- IN A PAGE: what the browser allows, and what it tells
--------------------------------------------------------------------------

on testPage
   local tOpts, tC, tRefusal, tCase, tInfo, tN
   same the platform, "HTML5", "this run is in a web page"
   -- what a page cannot do is refused before anything is tried
   repeat for each item tCase in "mqtt://127.0.0.1:1883,mqtts://localhost:8883,127.0.0.1:1883,tcp://127.0.0.1"
      mqttConnect tCase
      put the result into tRefusal
      put it into tC
      check (tRefusal begins with "mqttxt: a web page reaches a broker only over WebSockets" and tC is empty), "in a page" && tCase && "is refused: WebSockets only", tRefusal
   end repeat
   put false into tOpts["verify"]
   mqttConnect "wss://localhost:" & sConf["dead"], tOpts
   refused the result, "mqttxt: in a web page the browser checks the broker's certificate", "verify false is refused in a page"
   put empty into tOpts
   put sFolder & "/conf.txt" into tOpts["caFile"]
   mqttConnect "wss://localhost:" & sConf["dead"], tOpts
   refused the result, "mqttxt: in a web page the browser checks the broker's certificate", "a caFile is refused in a page"
   put empty into tOpts
   put "colour" into tOpts["red"]
   mqttConnect "ws://127.0.0.1:" & sConf["dead"], tOpts
   refused the result, "mqttxt: not an option", "an option that is not one is refused as anywhere"
   same mqttClients(), empty, "no refused connection left a client behind"

   -- what an address says, read back (the client is dropped before the
   -- browser finds out that nothing listens there)
   put empty into tOpts
   put false into tOpts["reconnect"]
   mqttConnect "wss://us%65r:p%40ss%3Aword@LOCALHOST:" & sConf["dead"] & "/a/path?x=1", tOpts
   put it into tC
   put mqttInfo(tC) into tInfo
   same tInfo["transport"] && tInfo["host"] && tInfo["port"] && tInfo["state"], "wss localhost" && sConf["dead"] && "connecting", "wss:// with a user, a password and a path"
   same tInfo["address"], "wss://localhost:" & sConf["dead"] & "/a/path?...", "the address is shown without the user, the password and what follows the ?"
   mqttDrop tC
   same mqttClients(), empty, "a dropped client is gone"
   settle 300

   -- nothing listens
   put opts("mx-page-dead") into tOpts
   put false into tOpts["reconnect"]
   put connectTo(addressOf("ws", "dead"), tOpts) into tC
   check awaitEv("error" && tC && "mqttxt: the browser could not connect to ws://127.0.0.1:" & sConf["dead"] & "/mqtt*", 30000), "nothing listening: mqttError says the browser could not connect", line -1 of sEv
   same mqttState(tC), "closed", "... and with reconnect false the client is closed"
   check (mqttLastError(tC) begins with "mqttxt: the browser could not connect to"), "... mqttLastError keeps the reason"
   mqttReconnect tC
   check awaitEvCount("error" && tC && "mqttxt: the browser could not connect*", 2, 30000), "mqttReconnect tries again, and it fails again"
   mqttDisconnect tC
   check awaitEv("disconnected" && tC & " *"), "mqttDisconnect ends it"

   -- Answers that are not a WebSocket's. A browser tells a page that the
   -- connection failed and never why, so the three read alike.
   repeat for each item tCase in "ws404,wsbadaccept,wswrongprotocol"
      put opts("mx-page-" & tCase) into tOpts
      put false into tOpts["reconnect"]
      put connectTo(addressOf("ws", "f." & tCase), tOpts) into tC
      check awaitEv("error" && tC && "mqttxt: the browser could not connect to ws://*"), tCase & ": the browser could not connect", line -1 of sEv
      same mqttState(tC), "closed", tCase & ": ... and the client is closed (reconnect false)"
      mqttDisconnect tC
   end repeat

   -- a certificate the browser does not trust
   put opts("mx-page-stray") into tOpts
   put false into tOpts["reconnect"]
   put connectTo(addressOf("wss", "f.stray"), tOpts) into tC
   check awaitEv("error" && tC && "mqttxt: the browser could not connect to wss://localhost:*"), "a certificate the browser does not trust: it could not connect", line -1 of sEv
   mqttDisconnect tC

   -- a broker that hangs up
   put opts("mx-page-closing") into tOpts
   put 100 into tOpts["reconnectMin"]
   put 300 into tOpts["reconnectMax"]
   put connectTo(addressOf("ws", "f.closing"), tOpts) into tC
   check awaitEvCount("error" && tC && "*closed the connection instead of accepting it*", 3, 30000), "a broker that hangs up: the client keeps trying", line -1 of sEv
   check (mqttState(tC) is among the items of "waiting,connecting,handshaking"), "... its state is waiting or connecting", mqttState(tC)
   mqttDisconnect tC
   check awaitEv("disconnected" && tC & " *"), "mqttDisconnect ends a client that was trying"
   put evCount("error" && tC & " *") into tN
   settle 800
   same evCount("error" && tC & " *"), tN, "... and it tries no more"

   -- a text frame ends the connection
   put opts("mx-page-text") into tOpts
   put false into tOpts["reconnect"]
   put connectTo(addressOf("ws", "f.wstext"), tOpts) into tC
   check awaitEv("disconnected" && tC && "*sent text over the WebSocket*"), "a text frame from the server ends the connection", line -1 of sEv
   same mqttState(tC), "closed", "... the client is closed (reconnect false)"
   mqttDisconnect tC

   -- a path of the app's own, and none
   put opts("mx-page-path") into tOpts
   mqttSetLog true
   put connectTo("ws://127.0.0.1:" & sConf["py.ws"] & "/some/path?token=sesame", tOpts) into tC
   check isUp(tC), "ws://host:port/some/path?token=sesame connects", mqttLastError(tC)
   bye tC
   put mqttLog() into tCase
   check (tCase contains "/some/path?..." and not (tCase contains "sesame")), "... and the log leaves out what follows the ?", tCase
   mqttSetLog false
   -- the server closes the WebSocket with a code of its own
   put opts("mx-page-close") into tOpts
   put false into tOpts["reconnect"]
   put connectTo(addressOf("ws", "f.inject"), tOpts) into tC
   check isUp(tC), "a client connects to a server that takes orders"
   mqttPublishData tC, "$test/wsclose", binaryEncode("n", 4001) & textEncode("out of service", "UTF-8"), 0
   check awaitEv("disconnected" && tC && "*closed the connection (WebSocket close code 4001)"), "... it closes with code 4001: mqttDisconnected gives the code", line -1 of sEv
   mqttDisconnect tC
   put "mx-page-nopath" into tOpts["clientId"]
   put connectTo("ws://127.0.0.1:" & sConf["py.ws"], tOpts) into tC
   check isUp(tC), "ws://host:port with no path connects (the path is /mqtt)", mqttLastError(tC)
   bye tC

   brokerSays
   settle 300
end testPage

--------------------------------------------------------------------------
-- A broker that can be told to go wrong (the "inject" listener)
--------------------------------------------------------------------------

-- Has the broker send pBytes back to pClient as they are.
on inject pClient, pBytes
   mqttPublishData pClient, "$test/inject", pBytes, 0
end inject

on testInject
   local tOpts, tA, tI, tCase, tN, tP, tLog, tBefore
   put opts("mx-inj") into tOpts
   put 600 into tOpts["reconnectMin"]
   put 600 into tOpts["reconnectMax"]
   put connectTo(addressOf("mqtt", "f.inject"), tOpts) into tA
   mqttSubscribe tA, "t/inj/#", 1
   check isUp(tA), "a client connects to the broker that takes orders"
   check awaitEv("subscribed" && tA && "1 t/inj/#"), "... and subscribes"

   -- the line is cut
   mqttPublish tA, "$test/drop", empty, 0
   check awaitEv("disconnected" && tA && "mqttxt: the broker closed the connection*"), "a cut line: mqttDisconnected with the reason", line -1 of sEv
   same mqttState(tA), "waiting", "... the client waits to try again"
   repeat with tI = 1 to 3
      mqttPublish tA, "t/inj/q" & tI, "queued" && tI, 1
   end repeat
   same infoOf(tA, "queued"), 3, "... and what is published meanwhile waits"
   check awaitEvCount("connected" && tA && "*", 2), "it connects again by itself"
   check awaitEvCount("subscribed" && tA && "1 t/inj/#", 2), "its subscription is made again"
   check (awaitMsg(tA, "t/inj/q3") > 0), "the messages that waited are sent, and come back"
   check (msgIndex(tA, "t/inj/q1") > 0 and msgIndex(tA, "t/inj/q1") < msgIndex(tA, "t/inj/q2") and msgIndex(tA, "t/inj/q2") < msgIndex(tA, "t/inj/q3")), "... in order"
   same infoOf(tA, "connections"), 2, "mqttInfo counts two connections"

   -- what a broker must never send ends the connection, each with its reason
   put 2 into tN
   set the itemDelimiter to "|"
   repeat for each line tCase in "f000|is not MQTT 3.1.1|a packet type that does not exist" & return & \
         "36050001610001|is not MQTT 3.1.1|a publish with qos 3" & return & \
         "308080808001|a packet whose length is not a length|a length of five bytes" & return & \
         "30ffffff7f|over the limit of 16777216|a packet of 256 megabytes announced" & return & \
         "c000|a pingreq packet, which a broker never sends|a PINGREQ" & return & \
         "20020000|a connack packet, which a broker never sends|a second CONNACK"
      inject tA, hexBytes(item 1 of tCase)
      add 1 to tN
      check awaitEv("disconnected" && tA && "*" & item 2 of tCase & "*"), item 3 of tCase & ": the connection is ended, with the reason", line -1 of sEv
      check awaitEvCount("connected" && tA && "*", tN), "... and the client connects again"
   end repeat
   set the itemDelimiter to comma
   check awaitEvCount("subscribed" && tA && "1 t/inj/#", tN), "its subscription has been made again every time"

   -- answers to questions nobody asked are noted, and nothing more
   mqttSetLog true
   repeat for each item tCase in "40021234,900312340" & "0,b0021234,70021234,d000,50021234"
      inject tA, hexBytes(tCase)
   end repeat
   mqttPublish tA, "t/inj/still", "here", 1
   check (awaitMsg(tA, "t/inj/still") > 0), "acknowledgements nobody asked for do not disturb the connection"
   same evCount("connected" && tA && "*"), tN, "... which is still the same one"
   put mqttLog() into tLog
   check (tLog contains "an acknowledgement for a message that is not on its way (4660)" and tLog contains "a SUBACK nobody asked for (4660)" and tLog contains "an UNSUBACK nobody asked for (4660)" and tLog contains "a PUBCOMP for a message that is not on its way (4660)"), "... the log notes each", tLog
   mqttSetLog false

   -- a QoS 2 message the broker repeats is handed over once
   put "publish" into tP["type"]
   put "t/inj/twice" into tP["topic"]
   put "once" into tP["data"]
   put 2 into tP["qos"]
   put 77 into tP["id"]
   inject tA, mqttEncode(tP)
   put true into tP["dup"]
   inject tA, mqttEncode(tP)
   mqttPublish tA, "t/inj/after-twice", "x", 1
   check (awaitMsg(tA, "t/inj/after-twice") > 0), "a QoS 2 message is injected twice"
   same msgCount(tA, "t/inj/twice"), 1, "... and handed over once"
   -- a message to a topic that is not one is acknowledged and dropped
   inject tA, hexBytes("32070003612f2b004e")
   check awaitEv("error" && tA && "mqttxt: a message was dropped:*"), "a PUBLISH to a wildcard is dropped, with an mqttError", line -1 of sEv
   -- a message no subscription matches goes to mqttMessage
   put empty into tP
   put "publish" into tP["type"]
   put "elsewhere/x" into tP["topic"]
   put "stray" into tP["data"]
   inject tA, mqttEncode(tP)
   put awaitMsg(tA, "elsewhere/x") into tI
   check (tI > 0 and sMsg[tI]["handler"] is "mqttMessage" and sMsg[tI]["info"]["filter"] is empty), "a message no subscription matches goes to mqttMessage, with no filter"
   same evCount("connected" && tA && "*"), tN, "none of that ended the connection"

   -- a handler of the app's that fails does not stop the ones after it
   mqttSubscribe tA, "t/throw/#", 1, "throwingHandler"
   check awaitEv("subscribed" && tA && "1 t/throw/#"), "a handler that can fail is subscribed"
   mqttPublish tA, "t/throw/1", "boom", 1
   mqttPublish tA, "t/throw/2", "after", 1
   mqttPublish tA, "t/throw/3", "boom", 1
   mqttPublish tA, "t/throw/4", "last", 1
   check (awaitMsg(tA, "t/throw/4", "throwingHandler") > 0), "after a handler throws, later messages still arrive"
   same sThrows && msgCount(tA, "t/throw/2", "throwingHandler"), "2 1", "... each exactly once"
   emit "# errorDialog was sent" && sErrorDialogs && "time(s) for 2 throws"
   same mqttState(tA), "connected", "... and the client is still connected"
   bye tA
   settle 300
   testHasty
   testQosOne
end testInject

-- What a hasty app does: it asks for something else before it has an
-- answer, publishes on a connection that has just gone, and leaves while a
-- large message is still being written.
on testHasty
   local tOpts, tA, tN, tSock, tLine, tBig
   put opts("mx-hasty") into tOpts
   put 100 into tOpts["reconnectMin"]
   put 300 into tOpts["reconnectMax"]
   put connectTo(addressOf("mqtt", "f.inject"), tOpts) into tA
   mqttSubscribe tA, "t/hasty/#", 1
   check (isUp(tA) and delivered(tA)), "a client in a hurry connects and subscribes"
   mqttReconnect tA
   refused the result, "mqttxt: the client is connected", "mqttReconnect of a client that is connected is refused"
   -- one filter asked for twice: the last answer is the one that counts
   mqttSubscribe tA, "t/twice", 0
   mqttSubscribe tA, "t/twice", 1, "tempArrived"
   check awaitEv("subscribed" && tA && "1 t/twice"), "a filter subscribed to twice in a row: mqttSubscribed says what the second was granted", line -1 of sEv
   check delivered(tA), "... and both are answered"
   settle 100
   same evCount("subscribed" && tA && "* t/twice"), 1, "... and it comes once"
   -- taken, dropped, taken again and dropped again, before any answer
   mqttSubscribe tA, "t/toggle", 1
   mqttUnsubscribe tA, "t/toggle"
   mqttSubscribe tA, "t/toggle", 1
   mqttUnsubscribe tA, "t/toggle"
   check awaitEv("unsubscribed" && tA && "t/toggle"), "a filter taken and dropped twice in a row: mqttUnsubscribed comes"
   check delivered(tA), "... and all four are answered"
   mqttPublish tA, "t/toggle", "for nobody", 1
   mqttPublish tA, "t/hasty/after", "x", 1
   check (awaitMsg(tA, "t/hasty/after") > 0), "... a message to it and one to another topic are published"
   same msgCount(tA, "t/toggle") && evCount("unsubscribed" && tA && "t/toggle"), "0 1", "... and the first does not arrive: the broker has dropped the filter too"
   if sPage then
      -- (a page's bytes are the browser's to send: what follows is about
      -- the engine's sockets)
      bye tA
      exit testHasty
   end if
   -- a message at QoS 0 handed to a connection that has just gone
   put openOne() into tSock
   close socket tSock
   mqttPublish tA, "t/hasty/kept", "not lost", 0
   put it into tN
   check awaitEv("disconnected" && tA && "mqttxt: could not send to the broker*"), "a message published on a connection that is gone: mqttDisconnected says it could not be sent", line -1 of sEv
   check (awaitMsg(tA, "t/hasty/kept") > 0), "... the message goes out on the next connection"
   settle 100
   same evCount("published" && tA && tN), 1, "... mqttPublished comes once for it"
   check (evLineOf("connected" && tA & space, 2) > 0 and evLineOf("connected" && tA & space, 2) < evLineOf("published" && tA && tN, 1)), "... and only then", sEv
   bye tA
   -- A large message that a broker is slow to take is still with the
   -- engine when mqttPublish is long done with it. (tools/
   -- run-engine-tests.py checks that all of it arrived.)
   put patterned(8000000) into tBig
   put connectTo(addressOf("mqtt", "f.inject"), opts("mx-slow-wait")) into tA
   check isUp(tA), "a client connects to a broker that will stop reading"
   -- (the time is counted from before the broker is told to stop, so that
   -- it is never less on a slow computer)
   put the milliseconds into tN
   mqttPublish tA, "$test/sleep", "1500", 0
   mqttPublishData tA, "t/slow/waited", tBig, 0
   check delivered(tA, 40000), "mqttWaitForDelivery waits until a large message is out"
   put the milliseconds - tN into tN
   -- (Windows takes a write of any size at once and sends it on its own:
   -- docs/engine-findings.md, finding 13)
   if the platform is "Win32" then emit "# on Windows a message of 8000000 bytes was out after" && tN && "ms"
   check (tN > 1000 or the platform is "Win32"), "... which is not before the broker reads again", tN && "ms"
   mqttDrop tA
   put opts("mx-slow-bye") into tOpts
   put "t/slow/will" into tOpts["willTopic"]
   put "lost" into tOpts["willMessage"]
   put connectTo(addressOf("mqtt", "f.inject"), tOpts) into tA
   check isUp(tA), "another connects"
   mqttPublish tA, "$test/sleep", "3000", 0
   mqttPublishData tA, "t/slow/left", tBig, 0
   mqttDisconnect tA, 40000
   check awaitEv("disconnected" && tA & " *", 45000), "mqttDisconnect lets a large message go out first"
   -- The connection is cut while a large message is being written: the
   -- broker has read its beginning, waits, and hangs up. At QoS 0 nobody
   -- says whether it arrived, so nobody may say that it did.
   put opts("mx-slow-cut") into tOpts
   put 100 into tOpts["reconnectMin"]
   put 300 into tOpts["reconnectMax"]
   put connectTo(addressOf("mqtt", "f.inject"), tOpts) into tA
   check isUp(tA), "a third connects"
   mqttPublish tA, "$test/cut", "500", 0
   mqttPublishData tA, "t/slow/cut", tBig, 0
   mqttWaitForDelivery tA, 40000
   put the result into tLine
   put it into tN
   -- (on Windows it is out of the engine's hands by then, and nobody
   -- hears what becomes of it)
   if the platform is "Win32" then emit "# on Windows mqttWaitForDelivery answered" && quote & tN & quote && tLine
   check ((tN is empty and tLine is "mqttxt: the connection was lost while a message at quality of service 0 was being sent") or (tN is true and the platform is "Win32")), "a large message is cut off with its connection: mqttWaitForDelivery does not call it delivered", tN && tLine
   check awaitEv("disconnected" && tA && "mqttxt: *"), "... mqttDisconnected gives a reason", line -1 of sEv
   check awaitEvCount("connected" && tA & " *", 2), "... and the client connects again"
   check delivered(tA), "... with nothing left to wait for"
   mqttPublish tA, "t/slow/next", "still working", 1
   check delivered(tA), "... and goes on working"
   bye tA
   settle 300
end testHasty

-- Some brokers do not do QoS 2, and RabbitMQ is one: it grants 1 for it,
-- and answers a message sent at 2 as one sent at 1. That answer says the
-- message has arrived, so nothing more may be waited for.
on testQosOne
   local tOpts, tA, tI, tOnce
   put opts("mx-qos1") into tOpts
   put 2 into tOpts["maxInflight"]
   put connectTo(addressOf("mqtt", "f.qos1"), tOpts) into tA
   check isUp(tA), "a client connects to a broker that does not do QoS 2"
   mqttSubscribe tA, "t/qos1/#", 2
   check awaitEv("subscribed" && tA && "1 t/qos1/#"), "... and asks for it: mqttSubscribed says that 1 was granted", line -1 of sEv
   repeat with tI = 1 to 5
      mqttPublish tA, "t/qos1/" & tI, "number" && tI, 2
   end repeat
   check awaitEv("published" && tA && "1"), "a message sent at QoS 2 and acknowledged as one at QoS 1 is delivered"
   check delivered(tA), "... and so are the four after it, no more than two on their way at a time"
   check (awaitMsg(tA, "t/qos1/5") > 0), "... the last of them comes back"
   settle 100
   put 0 into tOnce
   repeat with tI = 1 to 5
      if msgCount(tA, "t/qos1/" & tI) is 1 and evCount("published" && tA && tI) is 1 then add 1 to tOnce
   end repeat
   same tOnce, 5, "... each of the five arrived once, and mqttPublished came once for it"
   same infoOf(tA, "inFlight") && infoOf(tA, "connections"), "0 1", "... nothing is left on its way, and the connection is still the first"
   bye tA
   settle 300
end testQosOne

--------------------------------------------------------------------------
-- A broker that goes quiet: what was not acknowledged is sent again
--------------------------------------------------------------------------

on testQuiet
   local tOpts, tM, tW, tI, tLost
   put connectTo(addressOf("mqtt", "py.tcp"), opts("mx-witness")) into tW
   mqttSubscribe tW, "t/mute/#", 2
   mqttSubscribe tW, "t/mute2/#", 2
   check isUp(tW), "a witness connects"
   check awaitEvCount("subscribed" && tW && "2 *", 2), "... and subscribes"

   -- with a session kept at the broker
   put opts("mx-mute") into tOpts
   put false into tOpts["cleanSession"]
   put 1 into tOpts["keepAlive"]
   put 700 into tOpts["pingTimeout"]
   put 100 into tOpts["reconnectMin"]
   put 200 into tOpts["reconnectMax"]
   put connectTo(addressOf("mqtt", "f.inject"), tOpts) into tM
   check isUp(tM), "a client with a kept session connects"
   mqttPublish tM, "$test/mute", empty, 0
   mqttPublish tM, "t/mute/one", "at least once", 1
   mqttPublish tM, "t/mute/two", "exactly once", 2
   same infoOf(tM, "inFlight"), 2, "the broker goes quiet: two messages are on their way"
   check awaitEv("disconnected" && tM && "mqttxt: the broker stopped answering*"), "after the keep-alive time and the ping's, mqttDisconnected says the broker stopped answering", line -1 of sEv
   check awaitEv("connected" && tM && "true"), "the client connects again and finds its session"
   check awaitEv("published" && tM && "2"), "the QoS 1 message is acknowledged at last"
   check awaitEv("published" && tM && "3"), "the QoS 2 message too"
   put evLineOf("disconnected" && tM, 1) into tLost
   check (tLost < evLineOf("published" && tM && "2", 1) and tLost < evLineOf("published" && tM && "3", 1)), "... and neither was before the connection was made again"
   check delivered(tM), "nothing is left on its way"
   get awaitMsg(tW, "t/mute/two")
   settle 400
   same msgCount(tW, "t/mute/two"), 1, "the witness got the QoS 2 message exactly once"
   check (msgCount(tW, "t/mute/one") >= 1), "... and the QoS 1 message at least once"
   bye tM
   -- throw the kept session away
   put true into tOpts["cleanSession"]
   put connectTo(addressOf("mqtt", "f.inject"), tOpts) into tM
   check isUp(tM), "the kept session is cleared"
   bye tM

   -- without a session: published again from the start
   put opts("mx-mute2") into tOpts
   put 1 into tOpts["keepAlive"]
   put 700 into tOpts["pingTimeout"]
   put 100 into tOpts["reconnectMin"]
   put 200 into tOpts["reconnectMax"]
   put connectTo(addressOf("mqtt", "f.inject"), tOpts) into tM
   check isUp(tM), "a client with no kept session connects"
   mqttPublish tM, "$test/mute", empty, 0
   mqttPublish tM, "t/mute2/one", "again", 1
   check awaitEv("disconnected" && tM && "mqttxt: the broker stopped answering*"), "the broker goes quiet again", line -1 of sEv
   check awaitEvCount("connected" && tM && "false", 2), "the client connects again, with no session"
   check awaitEv("published" && tM && "2"), "the message is published again and acknowledged"
   check (awaitMsg(tW, "t/mute2/one") > 0), "the witness got it"
   bye tM
   bye tW
   settle 300
end testQuiet

--------------------------------------------------------------------------
-- Keeping a connection alive
--------------------------------------------------------------------------

on testAlive
   local tOpts, tA, tB, tC, tAlive, tSeen
   -- keepAlive 0: no pings at all
   put opts("mx-ka0") into tOpts
   put 0 into tOpts["keepAlive"]
   put connectTo(addressOf("mqtt", "py.tcp"), tOpts) into tB
   -- a broker that never answers a ping
   put opts("mx-noping") into tOpts
   put 1 into tOpts["keepAlive"]
   put 500 into tOpts["pingTimeout"]
   put 100 into tOpts["reconnectMin"]
   put 200 into tOpts["reconnectMax"]
   put connectTo(addressOf("mqtt", "f.noping"), tOpts) into tC
   check (isUp(tB) and isUp(tC)), "two clients connect: keepAlive 0, and one to a broker that answers no ping"
   check awaitEv("disconnected" && tC && "mqttxt: the broker stopped answering*"), "no answer to a ping: mqttDisconnected says the broker stopped answering", line -1 of sEv
   check awaitEvCount("connected" && tC && "*", 2), "... and the client connects again"
   -- Pings that are answered: the connection stays. A broker hangs up on a
   -- client it has not heard from for one and a half times keepAlive, so
   -- with 1 second a computer that stops for half a second loses it. That
   -- is not what is tested here: it is said, and tried with a longer one.
   repeat for each item tAlive in "1,3,10"
      put opts("mx-ka" & tAlive) into tOpts
      put tAlive into tOpts["keepAlive"]
      put connectTo(addressOf("mqtt", "py.tcp"), tOpts) into tA
      get isUp(tA)
      settle 3600 * tAlive
      put mqttState(tA) && infoOf(tA, "connections") into tSeen
      if tSeen is "connected 1" then exit repeat
      emit "# a keepAlive of" && tAlive && "was too short:" && line 1 of evLines("disconnected" && tA && "*")
      bye tA
   end repeat
   same tSeen, "connected 1", "keepAlive" && tAlive & ": an idle connection stays up, kept alive by pings"
   same mqttState(tB) && infoOf(tB, "connections"), "connected 1", "keepAlive 0: an idle connection stays up with none"
   same evCount("disconnected" && tA & " *") + evCount("disconnected" && tB & " *"), 0, "... neither was ever lost"
   bye tA
   bye tB
   bye tC
   settle 300
end testAlive

--------------------------------------------------------------------------
-- An app that is busy for a while
--------------------------------------------------------------------------

-- While a handler of the app's runs, the engine does not look at its
-- sockets. What a broker said meanwhile waits there, and when the handler
-- ends mqttxt's clock comes round before it is read. The time the app took
-- is not the broker's silence: no connection may be given up for it. (The
-- broker here is one that takes its time over an answer, as one that is
-- far away does.)
on testBusy
   local tOpts, tA, tB, tC, tD, tW, tI, tT0, tTimes, tP, tBytes
   -- how long it takes when the app is not busy: only said, never judged
   repeat with tI = 1 to 5
      put the milliseconds into tT0
      put connectTo(addressOf("mqtt", "py.tcp"), opts("mx-how-long")) into tA
      get isUp(tA)
      put (the milliseconds - tT0) & space after tTimes
      bye tA
   end repeat
   emit "# from mqttConnect to connected, five times:" && tTimes & "ms"

   -- CONNECT is out, and its answer is not read before the time is up
   put opts("mx-busy-connect") into tOpts
   put 1500 into tOpts["timeout"]
   put false into tOpts["reconnect"]
   mqttSetLog true
   put connectTo(addressOf("mqtt", "f.late"), tOpts) into tA
   check awaitLog("[" & tA & "] > CONNECT"), "a client connects: CONNECT is out"
   keepBusy 2300
   check isUp(tA), "... the app is busy for longer than the timeout, and the client connects all the same", mqttLastError(tA)
   bye tA
   -- Three at once: one that is asked for only now, one that waits for the
   -- answer to its ping, and one that has just said goodbye.
   put connectTo(addressOf("mqtt", "py.tcp"), opts("mx-busy-witness")) into tW
   mqttSubscribe tW, "t/busy/#", 1
   check awaitEv("subscribed" && tW && "1 t/busy/#"), "a witness subscribes"
   put opts("mx-busy-bye") into tOpts
   put "t/busy/will" into tOpts["willTopic"]
   put "lost" into tOpts["willMessage"]
   put connectTo(addressOf("mqtt", "py.tcp"), tOpts) into tD
   -- its own message comes back to it, and lies there unread: a connection
   -- that is closed on unread bytes is reset, and its goodbye is lost
   mqttSubscribe tD, "t/busy/last", 0
   put opts("mx-busy-ping") into tOpts
   put 3 into tOpts["keepAlive"]
   put 1500 into tOpts["pingTimeout"]
   put connectTo(addressOf("mqtt", "f.late"), tOpts) into tC
   check (isUp(tC) and awaitEv("subscribed" && tD && "0 t/busy/last")), "two clients connect"
   mqttSetLog true
   check awaitLog("[" & tC & "] > PINGREQ"), "... the second has sent a ping"
   -- (the engine says that the ping has gone out, and nothing more yet)
   settle 100
   mqttPublishData tD, "t/busy/last", patterned(8000000), 0
   mqttDisconnect tD, 0
   put opts("mx-busy-new") into tOpts
   put 1500 into tOpts["timeout"]
   put false into tOpts["reconnect"]
   put connectTo(addressOf("mqtt", "f.late"), tOpts) into tB
   -- (mqttxt gives a goodbye 2000 ms to leave)
   keepBusy 2800
   check isUp(tB), "a client is made, and the app is busy for longer than its timeout: it connects", mqttLastError(tB)
   check awaitEv("disconnected" && tD & " *"), "... the client that said goodbye is gone"
   put awaitMsg(tW, "t/busy/last") into tI
   check (tI > 0 and bytesEqual(sMsg[tI]["info"]["data"], patterned(8000000))), "... and the large message it had published arrived whole"
   same msgCount(tW, "t/busy/will"), 0, "... with its goodbye behind it: the broker publishes no will"
   same mqttState(tC) && infoOf(tC, "connections"), "connected 1", "... the client whose ping was out is still connected, and was all the time"
   bye tB
   bye tC

   -- mqttDisconnect gives what is queued a time to be sent in, and the app
   -- is busy for all of it
   put connectTo(addressOf("mqtt", "py.tcp"), opts("mx-busy-leave")) into tD
   check isUp(tD), "a client connects"
   repeat with tI = 1 to 200
      mqttPublish tD, "t/busy/leave", tI, 1
   end repeat
   mqttDisconnect tD, 1000
   keepBusy 2000
   check awaitEv("disconnected" && tD && "*"), "... it leaves with 200 messages queued, and the app is busy for longer than the wait it was given"
   get awaitMsg(tW, "t/busy/leave", empty, 200)
   same msgCount(tW, "t/busy/leave"), 200, "... all of them were sent before it left"
   bye tW

   -- TLS takes longer to start, and a certificate that is refused is looked
   -- at twice, the second time on a socket of its own
   if not sPage then
      put opts("mx-busy-tls") into tOpts
      put sConf["ca"] into tOpts["caFile"]
      put 1500 into tOpts["timeout"]
      put 100 into tOpts["reconnectMin"]
      put 100 into tOpts["reconnectMax"]
      put connectTo(addressOf("mqtts", "py.tls"), tOpts) into tA
      check awaitLog("[" & tA & "] -- TLS starting"), "a client starts TLS"
      keepBusy 2300
      settle 100
      check (evCount("error" && tA & " *") is 0 and not (mqttLog() contains "the first TLS write has not gone out")), "... the app is busy for longer than the timeout: neither the try nor its socket is given up for that", line 1 of evLines("error" && tA & " *")
      -- (an engine that holds the first TLS write back may need another)
      check isUp(tA), "... and the client connects", mqttLastError(tA)
      bye tA
      put false into tOpts["reconnect"]
      put "mx-busy-cert" into tOpts["clientId"]
      put 3600 into tOpts["timeout"]
      put connectTo(addressOf("mqtts", "f.latestray"), tOpts) into tA
      -- (where the engine only says that the socket closed, as on Windows,
      -- there is one look, and mqttError comes at once)
      put the milliseconds + 15000 into tT0
      wait until mqttLog() contains "looking once more" or evCount("error" && tA && "*") > 0 or the milliseconds > tT0 with messages
      keepBusy 4200
      check awaitEv("error" && tA && "*certificate*"), "a certificate is refused, and the app is busy before the second look at it: mqttError names it", line -1 of sEv
      mqttDisconnect tA
   end if
   mqttSetLog false

   -- An app that stops its own timers by cancelling every pending message
   -- there is stops mqttxt's clock with them, and what was on its way to
   -- the app's handlers. Both start again.
   put opts("mx-cancel-1") into tOpts
   put 300 into tOpts["reconnectMin"]
   put 300 into tOpts["reconnectMax"]
   put connectTo(addressOf("mqtt", "f.inject"), tOpts) into tA
   mqttSubscribe tA, "t/cancel/#", 1, "cancellingHandler"
   check awaitEv("subscribed" && tA && "1 t/cancel/#"), "a client connects and subscribes"
   cancelTheirs
   put connectTo(addressOf("mqtt", "py.tcp"), opts("mx-cancel-2")) into tB
   check isUp(tB), "the app cancels every pending message: a client that is made then connects", mqttState(tB)
   bye tB
   -- (sixty in one piece, more than one pass of the library hands over)
   put "publish" into tP["type"]
   put "cancel" into tP["data"]
   repeat with tI = 1 to 60
      put "t/cancel/" & tI into tP["topic"]
      put mqttEncode(tP) after tBytes
      put "go on" into tP["data"]
   end repeat
   inject tA, tBytes
   check awaitEvCount("message" && tA && "cancellingHandler *", 60), "a handler that cancels them: the messages behind it still arrive", evCount("message" && tA && "cancellingHandler *")
   mqttPublish tA, "$test/drop", empty, 0
   check awaitEv("disconnected" && tA && "mqttxt: *"), "the broker hangs up, and the client waits to connect again", line -1 of sEv
   cancelTheirs
   settle 1200
   same infoOf(tA, "connections"), 1, "... the app cancels every pending message, and it waits for good"
   mqttPublish tA, "t/cancel/after", "again", 1
   check awaitEv("published" && tA && it), "... until it has something to do: it connects, and the message is delivered", mqttState(tA)
   -- a broker that does not hang up on a goodbye, or not for a while
   mqttPublish tA, "$test/sleep", "20000", 0
   settle 100
   cancelTheirs
   mqttDisconnect tA, 0
   check awaitEvCount("disconnected" && tA & " *", 2), "the app cancels every pending message, and a client that says goodbye then is gone in the end", mqttState(tA)
   settle 300
end testBusy

--------------------------------------------------------------------------
-- Who is told: the target option, and sockets that are not mqttxt's
--------------------------------------------------------------------------

on testObjects
   local tOpts, tA, tSink, tScript, tSeen, tSock, tP, tLog, tWasDefault, tUntil
   local tInterval
   put the defaultStack into tWasDefault
   create invisible stack "mqttxtTestHolder"
   set the defaultStack to "mqttxtTestHolder"
   create button "sink"
   put "on mqttConnected pClient" & return & "set the uSeen of me to the uSeen of me & " & quote & "connected " & quote & " & pClient & return" & return & "end mqttConnected" & return & \
         "on mqttMessage pClient, pTopic, pMessage" & return & "set the uSeen of me to the uSeen of me & " & quote & "message " & quote & " & pTopic && pMessage & return" & return & \
         "set the uDefault of me to the short name of the defaultStack" & return & "end mqttMessage" into tScript
   set the script of button "sink" to tScript
   put the long id of button "sink" into tSink
   put opts("mx-target") into tOpts
   put tSink into tOpts["target"]
   put connectTo(addressOf("mqtt", "py.tcp"), tOpts) into tA
   mqttSubscribe tA, "t/target/#", 1
   check isUp(tA), "a client with a target connects"
   -- another stack is the defaultStack when the message comes, as it is
   -- in an app with two windows
   set the defaultStack to tWasDefault
   mqttPublish tA, "t/target/a", "for the button", 1
   check delivered(tA), "... and publishes"
   put the milliseconds + 15000 into tUntil
   wait until the uSeen of tSink contains "message" or the milliseconds > tUntil with messages
   settle 300
   put the uSeen of tSink into tSeen
   set the defaultStack to "mqttxtTestHolder"
   same tSeen, "connected" && tA & return & "message t/target/a for the button" & return, "the target gets the client's messages"
   same the uDefault of tSink, "mqttxtTestHolder", "... with its own stack as the defaultStack: the fields beside it need no long name"
   same evCount("connected" && tA & " *") + msgCount(tA, empty), 0, "... and the object that called mqttConnect does not"
   -- the target goes away: nothing breaks
   mqttSetLog true
   delete button "sink"
   mqttPublish tA, "t/target/b", "for nobody", 1
   check delivered(tA), "with its target deleted the client goes on"
   settle 300
   put mqttLog() into tLog
   check (tLog contains "the object for mqttMessage is gone"), "... and the log says the object is gone", tLog
   mqttSetLog false
   same mqttState(tA), "connected", "... still connected"
   mqttDisconnect tA
   settle 300

   -- A socket of the app's own. This stack has no socketClosed handler,
   -- so the message reaches mqttxt (a library is behind every stack) and
   -- must be passed on: the backscript below is behind mqttxt. (Not IN A
   -- PAGE, where an app has no sockets.)
   if not sPage then
      create button "behind"
      put "on socketClosed pSocket" & return & "set the uGot of me to pSocket" & return & "end socketClosed" & return & \
            "on mqttxtTestOpened pSocket" & return & "end mqttxtTestOpened" into tScript
      set the script of button "behind" to tScript
      insert the script of button "behind" into back
      put "connect" into tP["type"]
      put "mx-own-socket" into tP["clientId"]
      put 30 into tP["keepAlive"]
      put "127.0.0.1:" & sConf["f.closing"] & "|the-apps-own" into tSock
      open socket to tSock
      -- With a message: a write that names none waits, and when the other
      -- side hangs up in that time the engine says so in the result and
      -- sends no socketClosed at all (docs/engine-findings.md, finding 13).
      write mqttEncode(tP) to socket tSock with message "mqttxtTestOpened"
      put the milliseconds + 15000 into tUntil
      wait until the uGot of button "behind" is not empty or the milliseconds > tUntil with messages
      settle 500
      same the uGot of button "behind", tSock, "socketClosed for a socket of the app's own is passed on by mqttxt"
      remove the script of button "behind" from back
      if tSock is among the lines of the openSockets then close socket tSock

      -- The engine sends socketTimeout each time a read has waited for the
      -- socketTimeoutInterval, and on Windows, without a window, an engine
      -- before OXT-Beyond 0.2.10 can stop for ever when it does (docs/
      -- engine-findings.md, finding 14). What mqttxt reads and writes has a
      -- limit of its own: a quiet connection sends none, and the property
      -- is what the app made it. (The frontscript is asked before mqttxt,
      -- which takes the message for its own sockets away.)
      create button "front"
      put "on socketTimeout pSocket" & return & "set the uTimeouts of me to the uTimeouts of me + 1" & return & "pass socketTimeout" & return & "end socketTimeout" into tScript
      set the script of button "front" to tScript
      set the uTimeouts of button "front" to 0
      insert the script of button "front" into front
      put the socketTimeoutInterval into tInterval
      set the socketTimeoutInterval to 300
      put opts("mx-nolimit") into tOpts
      put 0 into tOpts["keepAlive"]
      put connectTo(addressOf("mqtt", "py.tcp"), tOpts) into tA
      check isUp(tA), "with the socketTimeoutInterval at 300 ms, a client connects"
      settle 1500
      same the uTimeouts of button "front", 0, "... its connection is quiet for 1500 ms and no socketTimeout is sent"
      same the socketTimeoutInterval, 300, "... the property is what this stack made it"
      mqttPublish tA, "t/nolimit/a", "still there", 1
      check delivered(tA), "... and the connection carries a message"
      bye tA
      remove the script of button "front" from front
      set the socketTimeoutInterval to tInterval
   end if

   -- An older MQTT library in the same app. libMQTTxt has handlers of the
   -- same names, some of them functions where mqttxt has commands, and all
   -- with parameters of its own. An app that uses it has to get ITS answers
   -- when mqttxt is there too: the engine asks a library that is in use
   -- before an installed extension, and the one that was used last before
   -- the others.
   create invisible stack "mqttxtTestOlder"
   put "function mqttIsConnected pHost, pPort" & return & "return " & quote & "older" & quote & " && pHost && pPort" & return & "end mqttIsConnected" & return & \
         "function mqttPublish pHost, pPort, pTopic, pMessage" & return & "return " & quote & "older" & quote & " && pHost && pPort && pTopic && pMessage" & return & "end mqttPublish" & return & \
         "command mqttDisconnect pHost, pPort" & return & "set the uGot of me to " & quote & "older" & quote & " && pHost && pPort" & return & "end mqttDisconnect" into tScript
   set the script of stack "mqttxtTestOlder" to tScript
   put connectTo(addressOf("mqtt", "py.tcp"), opts("mx-older")) into tA
   check isUp(tA), "a client connects before an older library of the same names is used"
   start using stack "mqttxtTestOlder"
   same mqttIsConnected("a.host", 99), "older a.host 99", "the older library's function answers its app"
   same mqttPublish("a.host", 99, "a/b", "text"), "older a.host 99 a/b text", "... also one that mqttxt has as a command"
   mqttDisconnect "a.host", 99
   same the uGot of stack "mqttxtTestOlder", "older a.host 99", "... and so does its command"
   stop using stack "mqttxtTestOlder"
   same mqttIsConnected(tA), true, "with the older library gone mqttxt answers, and its client was not touched"
   bye tA
   set the defaultStack to tWasDefault
   delete stack "mqttxtTestOlder"
   delete stack "mqttxtTestHolder"
end testObjects

--------------------------------------------------------------------------
-- The log
--------------------------------------------------------------------------

on testLog
   local tOpts, tC, tLog
   mqttSetLog true
   put opts("mx-log") into tOpts
   put "t/log/will" into tOpts["willTopic"]
   put "bye" into tOpts["willMessage"]
   put connectTo(addressWithUser("py.tcp"), tOpts) into tC
   mqttSubscribe tC, "t/log/#", 1
   mqttPublish tC, "t/log/a", "a message", 1
   check isUp(tC), "a client connects with the log on"
   check delivered(tC), "... and publishes"
   bye tC
   put mqttLog() into tLog
   check (tLog contains "> CONNECT clientId=mx-log" and tLog contains "< CONNACK code=0" and tLog contains "> SUBSCRIBE id=" and tLog contains "< SUBACK" and tLog contains "> PUBLISH t/log/a qos=1" and tLog contains "< PUBACK" and tLog contains "> DISCONNECT"), "the log has a line for every packet", tLog
   check (tLog contains "username=(given)" and tLog contains "password=(given)"), "... it says a user name and a password were given"
   check (not (tLog contains "secret") and not (tLog contains "tester")), "... and holds neither", tLog
   check (tLog contains addressOf("mqtt", "py.tcp") and not (tLog contains "@")), "... nor the address as it was typed"
   mqttSetLog false
   same mqttLog(), empty, "mqttSetLog false empties the log"
   put connectTo(addressOf("mqtt", "py.tcp"), opts("mx-nolog")) into tC
   check isUp(tC), "a client connects with the log off"
   bye tC
   same mqttLog(), empty, "... and nothing is logged"
   check (not (sEv contains "secret word") and not (sEv contains "hunter2")), "no message this stack was sent in the whole run holds a password"
end testLog

--------------------------------------------------------------------------
-- The demo, examples/mqtt-desk.livecodescript, driven as a person would
--------------------------------------------------------------------------

-- Waits until a field of the demo's holds what pPattern (a wildcard
-- pattern) asks for, and says whether it came to.
function deskShows pField, pPattern, pMs
   local tUntil, tText
   if pMs is empty then put 15000 into pMs
   put the milliseconds + pMs into tUntil
   repeat
      put field pField of stack "MQTT Desk" into tText
      filter lines of tText with pPattern
      if tText is not empty then return true
      if the milliseconds > tUntil then return false
      wait 50 milliseconds with messages
   end repeat
end deskShows

-- What a click on one of the desk's buttons does: the button gets mouseUp,
-- and the stack's script decides by the button's name.
command deskClick pButton
   dispatch "mouseUp" to button pButton of stack "MQTT Desk"
end deskClick

on testDemo
   local tScript, tWasDefault, tLog, tBase, tAddress
   if sConf["demo"] is empty then
      emit "# no demo is named: its group is skipped"
      exit testDemo
   end if
   put url ("file:" & sConf["demo"]) into tScript
   -- as pasting it into a stack's script does: the first line names a
   -- script-only stack, and a stack's own script has no such line
   put "--" into line 1 of tScript
   put the defaultStack into tWasDefault
   create invisible stack "MQTT Desk"
   set the script of stack "MQTT Desk" to tScript
   same line 1 of the result, empty, "the demo compiles as a stack's script"
   set the defaultStack to "MQTT Desk"
   send "openStack" to stack "MQTT Desk"
   check (there is a field "mdLog" of stack "MQTT Desk" and there is a button "mdConnect" of stack "MQTT Desk" and there is a graphic "mdLampGfx" of stack "MQTT Desk"), "openStack builds the demo's window"
   same the width of stack "MQTT Desk" & "x" & the height of stack "MQTT Desk", "900x600", "... 900 by 600"
   -- the boot self-check's last check comes from a timer, 400 ms on
   check deskShows("mdLog", "*boot self-check GREEN*"), "the demo's boot self-check is green", field "mdLog" of stack "MQTT Desk"
   put field "mdLog" of stack "MQTT Desk" into tLog
   check (not (tLog contains "FAIL  ") and tLog contains "PASS  every control this script names exists"), "... with every control it names in place, and no failure", tLog
   check (field "uiStatus" of stack "MQTT Desk" begins with "Ready."), "the status line says it is ready, and connects nowhere by itself", field "uiStatus" of stack "MQTT Desk"
   put word 4 of field "mdTopicsCap" of stack "MQTT Desk" into tBase
   replace "/attic/temperature," with empty in tBase
   check matchText(tBase, "^mqttxt-demo/[0-9a-f]{6}$"), "this run's topics have a base of their own", tBase

   -- Connect
   put addressOf("mqtt", "py.tcp") into field "mdAddress" of stack "MQTT Desk"
   deskClick "mdConnect"
   check deskShows("uiStatus", "Connected to*"), "Connect: the desk connects to the broker in the field, and says so", field "uiStatus" of stack "MQTT Desk"
   same field "mdPill" of stack "MQTT Desk", "connected", "... the pill says connected"

   -- Plug the device in
   deskClick "mdUnplug"
   same field "uiStatus" of stack "MQTT Desk", "No device is plugged in.", "Pull its plug before there is one: the status line says so"
   deskClick "mdPlug"
   same field "uiStatus" of stack "MQTT Desk", "The device is plugged in. It connects as a client of its own.", "Plug the device in: the status line says so"
   check deskShows("mdDeviceSays", "*online*"), "... and the desk hears, through the broker, that it is online", field "mdDeviceSays" of stack "MQTT Desk"
   deskClick "mdPlug"
   same field "uiStatus" of stack "MQTT Desk", "The device is plugged in already.", "... a second click plugs nothing in"
   check deskShows("mdTemp", "*[0-9].[0-9]"), "the thermometer's reading arrives", field "mdTemp" of stack "MQTT Desk"
   check matchText(field "mdTemp" of stack "MQTT Desk", "^[0-9]+\.[0-9]$"), "... as a number with one decimal", field "mdTemp" of stack "MQTT Desk"
   check deskShows("mdLampCap", "desk lamp: OFF"), "the device says how its lamp is: off", field "mdLampCap" of stack "MQTT Desk"

   -- Switch the lamp
   deskClick "mdLamp"
   check deskShows("mdLampCap", "desk lamp: ON"), "Switch the lamp: the desk asks, the device does it and says so", field "mdLampCap" of stack "MQTT Desk"
   same the backgroundColor of graphic "mdLampGfx" of stack "MQTT Desk", "255,196,58", "... and the lamp is painted lit"
   deskClick "mdLamp"
   check deskShows("mdLampCap", "desk lamp: OFF"), "Switch the lamp again: off", field "mdLampCap" of stack "MQTT Desk"

   -- the log, and saying something
   check deskShows("mdLog", "*" & tBase & "/attic/temperature  *"), "the log lists what arrives: a temperature"
   check deskShows("mdLog", "*" & tBase & "/lamp/state  ON*"), "... and the lamp's state"
   deskClick "mdPublish"
   check deskShows("mdLog", "*" & tBase & "/hello  hello from the desk*"), "Publish: what the desk says comes back through its own subscription"
   deskClick "mdRetain"
   same the hilite of button "mdRetain" of stack "MQTT Desk", true, "a click ticks the box"
   put tBase & "/kept" into field "mdTopic" of stack "MQTT Desk"
   deskClick "mdPublish"
   check deskShows("mdLog", "*" & tBase & "/kept  hello from the desk*"), "Publish with the box ticked"
   -- stop listening, and listen again: the kept message is handed over, marked
   deskClick "mdUnsubscribe"
   same field "uiStatus" of stack "MQTT Desk", "The log no longer lists what matches " & tBase & "/#.", "Stop: the status line says so"
   deskClick "mdUnsubscribe"
   same field "uiStatus" of stack "MQTT Desk", "The log is not subscribed to anything.", "... and a second click has nothing to stop"
   settle 300
   put empty into field "mdLog" of stack "MQTT Desk"
   deskClick "mdSubscribe"
   same field "uiStatus" of stack "MQTT Desk", "The log lists what matches " & tBase & "/#.", "Subscribe: the status line says so"
   check deskShows("mdLog", "*" & tBase & "/kept  hello from the desk  (retained)*"), "... the broker hands over what it kept, and the log marks it retained", field "mdLog" of stack "MQTT Desk"

   -- Pull its plug
   deskClick "mdUnplug"
   check (field "uiStatus" of stack "MQTT Desk" begins with "The plug is out"), "Pull its plug: the status line says so", field "uiStatus" of stack "MQTT Desk"
   check deskShows("mdDeviceSays", "*OFFLINE*"), "... and the desk learns of it from the device's last will", field "mdDeviceSays" of stack "MQTT Desk"

   -- a mistake in the address, typed while the desk is connected: it is
   -- said, it stays said, and the connection stays up
   put field "mdAddress" of stack "MQTT Desk" into tAddress
   put "http://127.0.0.1" into field "mdAddress" of stack "MQTT Desk"
   deskClick "mdConnect"
   settle 800
   check (field "uiStatus" of stack "MQTT Desk" begins with "mqttxt:"), "a wrong address while connected: the status line says so, and goes on saying so", field "uiStatus" of stack "MQTT Desk"
   same field "mdPill" of stack "MQTT Desk", "connected", "... and the desk is still connected"
   -- the device uses the address the desk connected with, whatever is in
   -- the field by now
   deskClick "mdPlug"
   check deskShows("mdDeviceSays", "The device says it is online."), "... and the device can still be plugged in: it uses the desk's address, not what is being typed", field "mdDeviceSays" of stack "MQTT Desk"
   put tAddress into field "mdAddress" of stack "MQTT Desk"

   -- a second Connect while connected starts over, with nothing left of
   -- what the desk knew
   check deskShows("mdTemp", "*[0-9].[0-9]"), "the thermometer reads again"
   deskClick "mdConnect"
   same field "mdTemp" of stack "MQTT Desk", "--.-", "Connect again starts over: the old reading is gone"
   -- asked for before the broker has said yes: the desk says that it
   -- waits, and it goes out then
   put tBase & "/waited" into field "mdTopic" of stack "MQTT Desk"
   deskClick "mdRetain"
   same the hilite of button "mdRetain" of stack "MQTT Desk", false, "a second click clears the box"
   deskClick "mdPublish"
   same field "uiStatus" of stack "MQTT Desk", "No connection just now. It goes to " & tBase & "/waited as soon as there is one.", "Publish while the desk is still connecting: the status line says that it waits"
   deskClick "mdLamp"
   same field "uiStatus" of stack "MQTT Desk", "No connection just now. The lamp is asked for ON as soon as there is one.", "... and so does the lamp's switch"
   check deskShows("uiStatus", "Connected to*"), "... and the desk connects"
   check deskShows("mdLog", "*" & tBase & "/waited  hello from the desk*"), "... and what waited is published", field "mdLog" of stack "MQTT Desk"
   settle 500
   same field "mdPill" of stack "MQTT Desk", "connected", "... and stays connected: the goodbye of the connection before is not its own"
   -- Disconnect
   deskClick "mdDisconnect"
   check deskShows("uiStatus", "Disconnected."), "Disconnect: the desk says goodbye", field "uiStatus" of stack "MQTT Desk"
   same field "mdPill" of stack "MQTT Desk", "not connected", "... and the pill says not connected"

   -- a broker that says no, which is final
   put addressOf("mqtt", "f.refuse5") into field "mdAddress" of stack "MQTT Desk"
   deskClick "mdConnect"
   check deskShows("mdPill", "refused"), "a broker that refuses the desk: the pill says so", field "mdPill" of stack "MQTT Desk"
   check (field "uiStatus" of stack "MQTT Desk" begins with "mqttxt:"), "... and the status line says why", field "uiStatus" of stack "MQTT Desk"
   deskClick "mdPublish"
   check (field "uiStatus" of stack "MQTT Desk" begins with "Connect first:"), "... Publish asks for Connect, and keeps nothing for a broker that said no", field "uiStatus" of stack "MQTT Desk"
   deskClick "mdPlug"
   check (field "uiStatus" of stack "MQTT Desk" begins with "Connect the desk first:"), "... and so does the device's plug", field "uiStatus" of stack "MQTT Desk"

   -- an address that is not one
   put "http://127.0.0.1" into field "mdAddress" of stack "MQTT Desk"
   deskClick "mdConnect"
   check (field "uiStatus" of stack "MQTT Desk" begins with "mqttxt:"), "an address that is not a broker's is refused in the status line", field "uiStatus" of stack "MQTT Desk"

   send "closeStack" to stack "MQTT Desk"
   same the pendingMessages contains "mdDeviceTick", false, "closing the stack leaves no clock of the device's running"
   set the defaultStack to tWasDefault
   delete stack "MQTT Desk"
   settle 300
end testDemo

--------------------------------------------------------------------------
-- mqttDisconnectAll: everything ends, at once and quietly
--------------------------------------------------------------------------

-- The Home Assistant example, run as its header says: pasted into a
-- stack's script, started with an address. This stack plays Home
-- Assistant's part: it listens where Home Assistant listens and flips the
-- switch the way Home Assistant does. What the example put on the wire
-- (the two discovery messages as JSON, the will) is read by the runner.
on testHomeAssistant
   local tScript, tWatch, tBase, tI, tSeen
   if sConf["ha"] is empty then
      emit "# no Home Assistant example is named: its group is skipped"
      exit testHomeAssistant
   end if
   put url ("file:" & sConf["ha"]) into tScript
   put "--" into line 1 of tScript
   -- the handler the example's header tells an app to write
   put return & "on haSwitchChanged pOn" & return & "set the cSwitchSaid of me to pOn" & return \
         & "end haSwitchChanged" & return after tScript
   create invisible stack "HA Device"
   set the script of stack "HA Device" to tScript
   same line 1 of the result, empty, "the Home Assistant example compiles as a stack's script"
   put "oxt/oxt_stack_1" into tBase
   same value("haBase()", stack "HA Device"), tBase, "its topics begin with the name in its constant"

   -- Home Assistant's part
   put connectTo(addressOf("mqtt", "py.tcp"), opts("mx-ha-watch")) into tWatch
   if tWatch is 0 then exit testHomeAssistant
   check isUp(tWatch), "the watcher connects"
   mqttSubscribe tWatch, "homeassistant/#", 1
   mqttSubscribe tWatch, tBase & "/#", 1
   check delivered(tWatch), "... and listens where Home Assistant listens"

   -- before haStart: told what is missing, nothing thrown
   send "haReport 20" to stack "HA Device"
   check (the result begins with "not started"), "haReport before haStart says so, and keeps the reading", the result
   send "haReport " & quote & "warm" & quote to stack "HA Device"
   check (the result begins with "not a number"), "haReport refuses what is not a number", the result

   send "haStart " & quote & addressWithUser("py.tcp") & quote to stack "HA Device"
   check (awaitMsg(tWatch, "homeassistant/sensor/oxt_stack_1_temperature/config") > 0), "haStart: the sensor is announced on its discovery topic"
   check (awaitMsg(tWatch, "homeassistant/switch/oxt_stack_1_switch/config") > 0), "... and the switch on its own"
   put awaitMsg(tWatch, tBase & "/availability") into tI
   check (tI > 0 and sMsg[tI]["text"] is "online"), "... and the device says it is online", sMsg[tI]["text"]
   put awaitMsg(tWatch, tBase & "/switch/state") into tI
   check (tI > 0 and sMsg[tI]["text"] is "OFF"), "... and that its switch is off", sMsg[tI]["text"]
   put sMsg[awaitMsg(tWatch, "homeassistant/sensor/oxt_stack_1_temperature/config")]["text"] into tSeen
   check (char 1 of tSeen is "{" and char -1 of tSeen is "}" and tSeen contains quote & "state_topic" & quote & ":" & quote & tBase & "/temperature" & quote), "the announcement is one JSON object that names the readings' topic", tSeen

   -- a reading
   put awaitMsg(tWatch, tBase & "/temperature") into tI
   check (tI > 0 and sMsg[tI]["text"] is "20.0"), "the reading given before haStart is told once connected", sMsg[tI]["text"]
   send "haReport 21.46" to stack "HA Device"
   put awaitMsg(tWatch, tBase & "/temperature", empty, 2) into tI
   check (tI > 0 and sMsg[tI]["text"] is "21.5"), "haReport: the reading arrives with one decimal", sMsg[tI]["text"]

   -- Home Assistant flips the switch
   mqttPublish tWatch, tBase & "/switch/set", "ON", 1
   put awaitMsg(tWatch, tBase & "/switch/state", empty, 2) into tI
   check (tI > 0 and sMsg[tI]["text"] is "ON"), "the switch, flipped from Home Assistant's side, says ON on its state topic", sMsg[tI]["text"]
   same the cSwitchSaid of stack "HA Device", true, "... and the app is told: haSwitchChanged true"
   mqttPublish tWatch, tBase & "/switch/set", "sideways", 1
   mqttPublish tWatch, tBase & "/switch/set", "OFF", 1
   put awaitMsg(tWatch, tBase & "/switch/state", empty, 3) into tI
   check (tI > 0 and sMsg[tI]["text"] is "OFF"), "OFF the same way, and a word that is neither changed nothing", sMsg[tI]["text"]
   same the cSwitchSaid of stack "HA Device", false, "... haSwitchChanged false"

   -- Home Assistant restarts: it says "online", and is told everything again
   mqttPublish tWatch, "homeassistant/status", "online", 1
   check (awaitMsg(tWatch, "homeassistant/sensor/oxt_stack_1_temperature/config", empty, 2) > 0), "Home Assistant says online: the sensor is announced again"
   check (awaitMsg(tWatch, "homeassistant/switch/oxt_stack_1_switch/config", empty, 2) > 0), "... and the switch"
   put awaitMsg(tWatch, tBase & "/temperature", empty, 3) into tI
   check (tI > 0 and sMsg[tI]["text"] is "21.5"), "... and the last reading, so that Home Assistant shows one", sMsg[tI]["text"]

   -- haForget, then haStop
   send "haForget" to stack "HA Device"
   put awaitMsg(tWatch, "homeassistant/sensor/oxt_stack_1_temperature/config", empty, 3) into tI
   check (tI > 0 and sMsg[tI]["text"] is empty), "haForget: an empty message on the sensor's discovery topic", sMsg[tI]["text"]
   put awaitMsg(tWatch, "homeassistant/switch/oxt_stack_1_switch/config", empty, 3) into tI
   check (tI > 0 and sMsg[tI]["text"] is empty), "... and on the switch's", sMsg[tI]["text"]
   send "haStop" to stack "HA Device"
   put awaitMsg(tWatch, tBase & "/availability", empty, 3) into tI
   check (tI > 0 and sMsg[tI]["text"] is "offline"), "haStop: the device says offline itself before it goes", sMsg[tI]["text"]
   send "haReport 22" to stack "HA Device"
   check (the result begins with "not started"), "after haStop a reading is kept, and not sent", the result

   -- the broker keeps nothing of this for the groups that follow
   mqttPublish tWatch, tBase & "/availability", empty, 1, true
   mqttPublish tWatch, tBase & "/switch/state", empty, 1, true
   check delivered(tWatch), "the kept messages are cleared"
   settle 300
   bye tWatch
   delete stack "HA Device"
   settle 300
end testHomeAssistant

on testDisconnectAll
   local tOpts, tA, tB, tC, tBefore, tI, tPending
   put opts("mx-all-a") into tOpts
   put "t/all/will/a" into tOpts["willTopic"]
   put "a vanished" into tOpts["willMessage"]
   put connectTo(addressOf("mqtt", "py.tcp"), tOpts) into tA
   put opts("mx-all-b") into tOpts
   put "t/all/will/b" into tOpts["willTopic"]
   put "b vanished" into tOpts["willMessage"]
   put connectTo(addressOf("ws", "py.ws"), tOpts) into tB
   put opts("mx-all-c") into tOpts
   put false into tOpts["reconnect"]
   put connectTo(addressOf("mqtt", "f.silent"), tOpts) into tC
   check (isUp(tA) and isUp(tB)), "two clients are connected and a third is still trying"
   same the number of lines of mqttClients(), 3, "mqttClients lists three"
   mqttSubscribe tA, "t/all/#", 1
   check awaitEv("subscribed" && tA && "1 t/all/#"), "one of them subscribes"
   repeat with tI = 1 to 20
      mqttPublish tA, "t/all/" & tI, "m", 0
   end repeat
   put sEv into tBefore
   mqttDisconnectAll
   same mqttClients(), empty, "after mqttDisconnectAll there is no client"
   same mqttState(tA) & mqttState(tB) & mqttState(tC), empty, "... every number names nothing"
   settle 800
   check strictly(sEv, tBefore), "... and no message is sent to the app afterwards, not even the ones that were waiting"
   put the pendingMessages into tPending
   check (not (tPending contains "mqttOn")), "... no timer of the library is left running", tPending
   mqttConnect addressOf("mqtt", "py.tcp"), opts("mx-all-again")
   put it into tA
   check isUp(tA), "a new client can connect afterwards"
   bye tA
   settle 300
end testDisconnectAll
