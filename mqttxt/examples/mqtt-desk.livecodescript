script "MQTT Desk"

-- mqtt-desk.livecodescript - mqttxt's demo.
--
-- A desk for a broker: connect, watch what arrives, say something. And so
-- that there is something to watch at once, a PRETEND DEVICE lives in the
-- same stack, as a second MQTT client of its own: a thermometer in the
-- attic that reports every two seconds, and a desk lamp that does what it
-- is told. The desk never talks to the device directly. Everything goes
-- through the broker, as it would with a real ESP32 on the shelf:
--
--   the device publishes   <base>/attic/temperature   21.4
--                          <base>/lamp/state          ON     (retained)
--                          <base>/status              online (retained)
--   the desk publishes     <base>/lamp/set            ON
--
-- "Pull its plug" drops the device without a goodbye, and the broker then
-- publishes the device's LAST WILL, "offline", which the desk shows: that
-- is how a panel knows a sensor has died. <base> is mqttxt-demo/ and six
-- characters made up when the stack opens, so two people trying this on
-- one broker do not switch each other's lamp.
--
-- WHAT TO LOOK AT: mdConnect and mdPlug (two calls each: mqttConnect, then
-- mqttSubscribe with the handler that gets the messages), the four small
-- handlers mdTempArrived, mdLampArrived, mdStatusArrived and mdSetArrived,
-- and mqttMessage, which gets whatever no named handler was given for.
--
-- HOW TO OPEN: start-here.livecodescript's Open button (it does the next
-- three steps for you), or paste THIS whole file into a new stack's STACK
-- script, Apply, then close the stack and open it again. Opening the file
-- itself loads the script and builds no window (the suite's engine notes,
-- 5.5). The mqttxt library is embedded below, so there is nothing to
-- install and nothing to `start using`.
--
-- IT NEEDS A BROKER, and only you can say which: nothing here knows of
-- one, and it connects nowhere until you press Connect. On your own
-- computer Mosquitto does (mosquitto.org; after installing it the address
-- already in the field works). With Home Assistant, turn on its Mosquitto
-- broker add-on and use mqtt://user:password@homeassistant.local:1883.
-- The address is used as typed and is not saved with the stack.
--
-- THE LOOK is the suite UI kit, carried verbatim between the marker lines
-- (master: tools/ui-kit.livecodescript; the drift gate holds every copy
-- byte-identical). Change the look in the master, never here.
--
-- HONESTY (the suite convention): the library under it has run on engines
-- against two brokers (mqttxt's README says which). THIS stack was built
-- and driven by script on OXT-Beyond's standalone engines 0.2.10, 0.2.9
-- and 0.2.7-rc.6, on Linux and Windows, and on those of LiveCode Community
-- 9.6.3 and OpenXTalk Lite 9.7.1 on Windows (2026-12-26, the "demo" group
-- of mqttxt's tests): against a broker, with the fields and the lamp showing
-- what they should. The same day, on Linux and a virtual screen, it was
-- opened from start-here in the IDE of 0.2.10, its buttons were clicked
-- with the screen's own mouse, and the pictures were looked at. No person
-- has used it by hand, and no IDE on Windows or a Mac has opened it: that
-- is verified statically; needs an OXT pass.

-- >>> BEGIN EMBEDDED LIBRARIES (tools/sync-demo-embeds.py) >>>
-- Pasted from the sources below so this demo runs with NO `start
-- using` wiring. Do not edit inside these sentinels: run
-- `python3 tools/sync-demo-embeds.py` instead. The sources under
-- src/ stay the single source of truth for real projects.
--
-- Libraries come FIRST because OXT resolves script-level constants
-- and locals by lexical position.

-- ---- mqttxt/src/mqttxt.livecodescript ----
-- mqttxt.livecodescript - MQTT for xTalk: talk to Home Assistant, ESP32 and
-- Arduino boards, and any MQTT broker.
--
-- WHAT IT IS. One script library, pure LiveCodeScript: an MQTT 3.1.1 client.
-- It connects to a broker over plain TCP (mqtt://), TLS (mqtts://) or
-- WebSockets (ws://, wss://), publishes, subscribes with wildcards, keeps
-- the connection alive, comes back by itself when the connection is lost,
-- and hands every message to a handler of yours. Quality of service 0, 1
-- and 2, retained messages, a last will, a user name and password, and
-- sessions the broker keeps are all here.
--
-- NO NATIVE CODE. On the desktop and on mobile it uses the engine's own
-- sockets, which exist unchanged in OXT-Beyond, HyperXTalk and LiveCode
-- Community 9, so this one file works in all three with no extension
-- beside it. In a web page (the platform is "HTML5"), where the engine has
-- no sockets, each connection is the browser's own WebSocket, driven from
-- script, and the handlers and messages are the same.
--
-- HOW IT TALKS TO YOU. Nothing here blocks: mqttConnect returns at once and
-- the work goes on while your app runs. What happens later arrives as
-- MESSAGES, sent to the object whose script called mqttConnect:
--
--    mqttConnected pClient, pSessionPresent
--    mqttMessage pClient, pTopic, pMessage, pInfo
--    mqttDisconnected pClient, pReason
--    mqttError pClient, pError
--    mqttSubscribed pClient, pFilter, pGrantedQos
--    mqttUnsubscribed pClient, pFilter
--    mqttPublished pClient, pNumber
--
-- They are queued and delivered from the engine's own message loop, never
-- from inside a socket handler, so an error in one of your handlers is
-- yours to see and cannot leave a connection half handled.
--
-- THE ENGINE TRAPS IT IS BUILT AROUND (docs/engine-findings.md has each).
-- A read is always the message form and is never armed on a TLS socket
-- before its handshake has ended: with a read waiting, LiveCode's engine,
-- and OXT-Beyond's until that was put right there, accepts a certificate
-- made for another host. So TLS is `secure socket ... with verification
-- for host` on a socket opened plain, and the client's own first bytes
-- (the CONNECT packet, or the WebSocket request) are the write that
-- drives the handshake. Engines before OXT-Beyond 0.2.8 can hold that
-- first write back for good when the broker's session tickets are read
-- first; a first write that has not gone out in a third of the timeout is
-- taken for that, and the connection is opened again.
--
-- WHAT IT CANNOT DO FOR YOU. Script never sees a broker's certificate:
-- checking it is the engine's work. Engines up to OXT-Beyond 0.2.9 take a
-- trusted certificate that has no common name for any host (finding 12),
-- and no library can close that. Give caFile an authority of your own, or
-- use an engine that has the fix.
--
-- CONVENTIONS. Public names begin with "mqtt". A command returns its value
-- in `it` and an error in `the result` (text beginning "mqttxt:"); a
-- command that succeeded leaves the result empty. A client is a whole
-- number from mqttConnect; a number that names no client is refused, never
-- an error thrown. Topics are text. A payload you publish with mqttPublish
-- is text, sent as UTF-8; mqttPublishData sends bytes as they are.
--
-- STATUS. Run on OXT-Beyond's standalone engines 0.2.10, 0.2.9 and
-- 0.2.7-rc.6 (Linux and Windows 11, x86-64, 2026-12-26) by
-- tools/run-engine-tests.py, against the test broker of
-- tools/mqttbroker.py and, on Linux, against Mosquitto, over all four
-- transports; on the engines of LiveCode Community 9.6.3 and OpenXTalk
-- Lite 9.7.1 (Windows 11), against the test broker; in the web Stack
-- Player of 0.2.10 in headless Chromium, over ws:// and wss://; and in
-- 0.2.10's IDE on Linux. macOS runs it in the suite's lane only. No run
-- has been on Android or iOS, in an IDE on Windows or macOS or in LiveCode
-- Community's, in HyperXTalk, or against a real Home Assistant or a board:
-- verified statically; needs an OXT pass.
-- docs/testing.md says what a green run proves and what it does not.

constant kMqttVersion = "0.1.1"
-- How often the housekeeping runs: deadlines, keep-alive, reconnecting.
constant kMqttTickMs = 200
-- A round of it that comes this much later than it was due has found the
-- app busy (__mqttMoreTime).
constant kMqttBusyMs = 500
-- How often, at most, the clock is looked for (__mqttWatch).
constant kMqttWatchMs = 50
-- ENGINE (finding 5): how long before a socket is opened, counted from when
-- it is asked for and from when mqttxt last closed one (__mqttOpenSoon),
-- and how many rounds the second of these can put it off.
constant kMqttSettleMs = 50
constant kMqttSettleRounds = 20
-- In a web page the same timer also takes what the browser's WebSockets
-- have queued, so it runs faster while a web client is open.
constant kMqttWebTickMs = 40
-- How long one try at connecting may take, from the first byte to the
-- broker's CONNACK, unless the options say otherwise.
constant kMqttConnectMs = 15000
-- ENGINE (docs/engine-findings.md, finding 6): a first TLS write that has
-- not gone out after a third of the timeout is taken for the write hold
-- of old engines, and the connection is opened again: this many sockets
-- for one try. But a broker can also just be slow at starting TLS: after
-- this many tries in a row that got no further on any of their sockets,
-- one stays with its first for the whole of its time.
constant kMqttHoldTries = 3
constant kMqttHeldTries = 2
-- ENGINE (finding 3): how long a socket that closed during the TLS
-- handshake waits for the engine to say why.
constant kMqttGraceMs = 250
-- A connection that lasted this long was a good one: the waits between
-- tries start again from the shortest.
constant kMqttStableMs = 10000
-- How long a goodbye may take to leave before the socket is closed anyway.
constant kMqttCloseMs = 2000
-- The most writes handed to the engine and not yet reported done.
constant kMqttMaxWrites = 64
-- ENGINE (finding 14): the socketTimeoutInterval mqttxt's own reads and
-- writes are asked for with, in milliseconds: 24 days (see __mqttRead).
constant kMqttNoLimit = 2147483647
-- A packet the broker sends may be this big, unless the options say
-- otherwise: a broker that announces more is cut off, not obeyed.
constant kMqttMaxPacket = 16777216
-- The most an MQTT packet can carry after its fixed header.
constant kMqttMaxRemaining = 268435455
constant kMqttWsGuid = "258EAFA5-E914-47DA-95CA-C5AB0DC85B11"
-- The most bytes one WebSocket frame of ours carries. A longer packet goes
-- in several: MQTT allows it, and some brokers (ActiveMQ Artemis is one)
-- hang up on a frame of more than 65536 bytes.
constant kMqttFrameBytes = 65535
-- What else can be behind a connection that ends while TLS starts.
constant kMqttTlsEnds = "a broker whose certificate is not trusted ends this way too, and so does a port that does not speak TLS"
-- How many of your handlers one pass of the delivery loop calls before it
-- lets the engine do other things.
constant kMqttDeliverBatch = 32
constant kMqttLogLines = 400

-- sMqttC[id] - one client. The fields a reader needs to know:
--   ["transport"] tcp | tls | ws | wss, ["host"] ["port"] ["path"]
--   ["secure"] ["ws"] ["shown"]   where it goes and how
--   ["web"]    true in a web page: the browser's WebSocket carries it
--   ["clientId"] ["username"] ["password"] ["keepAlive"] ["cleanSession"]
--   ["willTopic"] ["willData"] ["willQos"] ["willRetain"]
--   ["verify"] ["caFile"] ["timeout"] ["pingTimeout"] ["reconnect"]
--   ["reconnectMin"] ["reconnectMax"] ["maxQueue"] ["maxInflight"]
--   ["maxPacket"] ["target"]   the options, checked
--   ["state"]  connecting (the socket is opening) | securing (the TLS
--              handshake, run by the first write) | upgrading (the
--              WebSocket request is out) | handshaking (CONNECT is out) |
--              connected | waiting (to try again) | closing (DISCONNECT is
--              out) | closed (it will not try again by itself)
--   ["leaving"] mqttDisconnect was called: finish what is queued, then go,
--   at the latest at ["leaveAt"], ["leaveMs"] after it was called
--   ["socket"] the engine socket's name, or "web:<n>" in a web page
--   ["deadline"] when the try that is running gives up (0 until its first
--   socket is opened); ["moreTime"] a time limit ran out while the app was
--   busy, and was given once more; ["retryAt"] when a waiting client tries
--   again; ["delay"] the next wait; ["reopen"] true while it waits only
--   for the moment before a socket is opened, which is part of the try
--   (mqttState says "connecting"), and ["askedIn"] the round it began in
--   ["holdTry"] which of the try's sockets this is, while TLS starts;
--   ["held"] how many tries in a row ended there, and ["patient"] this one
--   stays with its first socket (kMqttHeldTries)
--   ["buf"] MQTT bytes not yet a whole packet, ["wsBuf"] WebSocket bytes
--   not yet a whole frame, ["httpBuf"] the WebSocket answer's head
--   ["writes"] writes handed to the engine and not yet reported done,
--   ["q0Left"] how many of them until the newest QoS 0 message is out,
--   ["cut"] how often a connection ended before that
--   ["pingDue"] when a ping that stays unanswered ends the connection (0:
--   none is waiting), ["pingBehind"] the writes it still stands behind
--   ["out"][n] publishes not yet sent, from ["outHead"]+1 to ["outTail"]
--   ["inflight"][packet id] publishes sent and not yet acknowledged
--   ["pend"][packet id] SUBSCRIBE and UNSUBSCRIBE not yet acknowledged
--   ["subs"][key] the subscriptions, ["subOrder"] their keys in order
--   ["unsubs"][key] unsubscriptions the broker has not confirmed
--   (["pid"] of either: the packet that asked for it last; an answer to
--   an earlier one is not its answer)
--   ["rx2"][packet id] QoS 2 messages received and not yet released
local sMqttC
-- sMqttSock[socket name] - the client that owns that socket.
local sMqttSock
local sMqttNextId
-- The pending housekeeping message's id, or empty.
local sMqttTickMsg
-- When that message is due, how often it has come (the round), and when it
-- was last looked for (__mqttWatch).
local sMqttTickAt
local sMqttRound
local sMqttWatchedAt
-- When what the engine has to say about the last socket mqttxt closed has
-- been said, and the round it was closed in (__mqttOpenSoon).
local sMqttSettledAt
local sMqttClosedIn
-- The messages for your handlers, waiting their turn: sMqttEvents[n] from
-- sMqttEvHead + 1 to sMqttEvTail, and the pending delivery message's id.
local sMqttEvents
local sMqttEvHead
local sMqttEvTail
local sMqttDeliverMsg
local sMqttLogOn
local sMqttLog
local sMqttLogStart
-- The last refusal of a function that has no result to put it in.
local sMqttLastError
-- A number for each socket opened, so that no two ever share a name, and
-- a tag of this copy of the library's own in front of it: a stack that
-- carries mqttxt inside its script can be open beside the library in
-- use, each numbering from 1, and the engine knows a socket by its name.
local sMqttSockSeq
local sMqttCopy
-- In a web page: the page's side of the WebSocket transport is installed.
local sMqttWebReady

--------------------------------------------------------------------------
-- Version, log, small helpers
--------------------------------------------------------------------------

/**
Title: mqttxt
Author: xTalk Suite contributors
Description:
mqttxt is an MQTT client: it lets a stack talk to Home Assistant, to
ESP32 and Arduino boards, and to any MQTT broker. It connects, publishes
messages, subscribes to topics (with the + and # wildcards), keeps the
connection alive and reconnects by itself when the connection is lost.

It speaks MQTT 3.1.1 over plain TCP (mqtt://), TLS (mqtts://) and
WebSockets (ws:// and wss://). On the desktop and on mobile it uses the
engine's own sockets, so it needs no extension and works in OXT-Beyond,
HyperXTalk and LiveCode Community 9. In a web page it uses the browser's
WebSocket, so there the address must begin ws:// or wss://.

Nothing blocks. <mqttConnect> returns at once with a client number in it,
and what happens later arrives as messages, sent to the object that
called <mqttConnect>: mqttConnected, mqttMessage, mqttDisconnected,
mqttError, mqttSubscribed, mqttUnsubscribed and mqttPublished. Write a
handler for the ones you want; the rest are ignored. A handler must not
be private.

A command puts its answer in it, and an error in the result: text
beginning "mqttxt:". A command that worked leaves the result empty.

The library defines the engine's socketClosed, socketError and
socketTimeout messages for its own sockets and passes every other
socket's message on. Call <mqttDisconnectAll> when your app closes.

Tags: Networking, MQTT, IoT
*/

/**
Summary: Returns the mqttxt name and version.

Returns: The text "mqttxt" followed by a space and the version number.

Example:
put mqttVersion() into field "Version"

Description:
Use <mqttVersion> to check that the library is loaded. It opens no
connection.
*/
function mqttVersion
   return "mqttxt" && kMqttVersion
end mqttVersion

/**
Summary: Turns the protocol log on or off.

pOn: true to start keeping a log, false to stop and empty it.

Example:
mqttSetLog true
mqttConnect "mqtt://192.168.1.10"
-- later
put mqttLog() into field "Log"

Description:
While the log is on, every packet sent and received and every change of
a connection is noted in one line, with the time in milliseconds since
the log started and the client's number. The log keeps its newest 400
lines. A password is never written to it.

References: mqttLog (function)
*/
command mqttSetLog pOn
   put (pOn is true) into sMqttLogOn
   put empty into sMqttLog
   put the milliseconds into sMqttLogStart
   return empty
end mqttSetLog

/**
Summary: Returns the protocol log.

Returns: The log's lines, oldest first, or empty when the log is off.

Example:
put mqttLog() into field "Log"

Description:
Each line is the time in milliseconds since the log was turned on with
<mqttSetLog>, the client's number in brackets, a direction (> sent,
< received, -- a note) and what happened.

References: mqttSetLog (command)
*/
function mqttLog
   return sMqttLog
end mqttLog

private command __mqttNote pId, pDir, pText
   if sMqttLogOn is not true then exit __mqttNote
   put (the milliseconds - sMqttLogStart) && "[" & pId & "]" && pDir && pText & return after sMqttLog
   if the number of lines of sMqttLog > kMqttLogLines + 50 then
      delete line 1 to 50 of sMqttLog
   end if
end __mqttNote

/**
Summary: Returns the last error of a client, or of a function.

pClient: A client number, or empty for the last refusal of a function such as mqttEncode.

Returns: The error text, beginning "mqttxt:", or empty when there was none.

Example:
if mqttState(tClient) is "closed" then answer mqttLastError(tClient)

Description:
A client keeps the reason of its last failure: a refused connection, a
broker that stopped answering, a certificate that was not trusted. The
same text was sent as mqttError or mqttDisconnected.
*/
function mqttLastError pClient
   if pClient is empty then return sMqttLastError
   if sMqttC[pClient] is not an array then return empty
   return sMqttC[pClient]["lastError"]
end mqttLastError

private function __mqttUtf8 pText
   return textEncode(pText, "UTF-8")
end __mqttUtf8

-- True when pBytes is UTF-8, with its text in rText. ENGINE: textDecode
-- does not refuse bad UTF-8, it drops or replaces what it cannot read, so
-- the test is that the text encodes back to the same bytes.
private function __mqttIsUtf8 pBytes, @rText
   local tErr, tBack
   put empty into rText
   if pBytes is empty then return true
   try
      put textDecode(pBytes, "UTF-8") into rText
      put textEncode(rText, "UTF-8") into tBack
   catch tErr
      put empty into rText
      return false
   end try
   if the number of bytes of tBack is not the number of bytes of pBytes then return false
   return ("b" & base64Encode(tBack)) is ("b" & base64Encode(pBytes))
end __mqttIsUtf8

-- Bytes from what a caller handed over as data. Data that was joined with
-- text is native text by now, one character a byte; "Native" gives the
-- bytes back on every platform.
private function __mqttBytes pData
   if pData is empty then return empty
   if pData is strictly a binary string then return pData
   return textEncode(pData, "Native")
end __mqttBytes

private function __mqttU16 pNumber
   return numToByte(pNumber div 256) & numToByte(pNumber mod 256)
end __mqttU16

-- A length-prefixed field: two bytes of length, then the bytes.
private function __mqttField pBytes
   return numToByte((the number of bytes of pBytes) div 256) & numToByte((the number of bytes of pBytes) mod 256) & pBytes
end __mqttField

-- MQTT's variable-length number: seven bits a byte, low bits first.
private function __mqttVarint pNumber
   local tOut, tDigit
   repeat
      put pNumber mod 128 into tDigit
      put pNumber div 128 into pNumber
      if pNumber > 0 then add 128 to tDigit
      put numToByte(tDigit) after tOut
      if pNumber is 0 then exit repeat
   end repeat
   return tOut
end __mqttVarint

-- A key for an array, from text that must be told apart exactly. ENGINE:
-- array keys fold case, so "Home/#" and "home/#" would be one element; the
-- hex of the text's UTF-8 bytes cannot be folded together.
private function __mqttKey pText
   local tKey
   get binaryDecode("H*", textEncode(pText, "UTF-8"), tKey)
   return "k" & tKey
end __mqttKey

private function __mqttRandomBytes pCount
   local tErr, tData, tI
   try
      put randomBytes(pCount) into tData
   catch tErr
      put empty into tData
   end try
   if the number of bytes of tData is pCount then return tData
   -- No SSL library to ask (it is what randomBytes uses): the engine's own
   -- generator. These bytes are client names and WebSocket masks, which
   -- must differ, not stay secret.
   put empty into tData
   repeat with tI = 1 to pCount
      put numToByte(random(256) - 1) after tData
   end repeat
   return tData
end __mqttRandomBytes

private function __mqttHexOf pBytes
   local tText
   get binaryDecode("H*", pBytes, tText)
   return tText
end __mqttHexOf

private function __mqttOops pText
   put "mqttxt:" && pText into sMqttLastError
   return sMqttLastError
end __mqttOops

--------------------------------------------------------------------------
-- Topics
--------------------------------------------------------------------------

-- The levels of a topic or filter: the text between its slashes, empty
-- ones included ("a//b" has three, "a/" has two). By code point, never by
-- `item`: the engine ignores one trailing delimiter when it counts items,
-- and a character can be several code points. ENGINE: no skip is given to
-- codepointOffset, which answers from the start of the text where offset
-- answers from the skip (docs/engine-findings.md); the text is cut instead.
private command __mqttLevels pText, @rLevels, @rCount
   local tAt
   put empty into rLevels
   put 0 into rCount
   repeat
      put codepointOffset("/", pText) into tAt
      add 1 to rCount
      if tAt is 0 then
         put pText into rLevels[rCount]
         exit repeat
      end if
      put codepoint 1 to (tAt - 1) of pText into rLevels[rCount]
      delete codepoint 1 to tAt of pText
   end repeat
end __mqttLevels

/**
Summary: Tells whether a text can be the topic of a message.

pTopic: The topic to check.

Returns: true when a message can be published to the topic, otherwise false.

Example:
if not mqttTopicIsValid(field "Topic") then answer "A topic cannot hold + or #."

Description:
A topic is not empty, holds neither wildcard (+ or #) nor a null
character, and is at most 65535 bytes long as UTF-8. Topics are case
sensitive, and a leading or trailing slash makes a different topic.

References: mqttFilterIsValid (function), mqttTopicMatches (function)
*/
function mqttTopicIsValid pTopic
   set the caseSensitive to true
   set the formSensitive to true
   if pTopic is empty then return false
   if pTopic contains "+" or pTopic contains "#" then return false
   if pTopic contains numToCodepoint(0) then return false
   if the number of bytes of textEncode(pTopic, "UTF-8") > 65535 then return false
   return true
end mqttTopicIsValid

/**
Summary: Tells whether a text can be subscribed to.

pFilter: The topic filter to check.

Returns: true when the filter is well formed, otherwise false.

Example:
put mqttFilterIsValid("home/+/temperature") into tOk -- true
put mqttFilterIsValid("home/#/temperature") into tOk -- false

Description:
A topic filter is a topic that may hold wildcards. The + wildcard stands
for exactly one level and must be a whole level ("home/+/temperature").
The # wildcard stands for any number of levels and must be the last
level ("home/#"). A filter is not empty, holds no null character and is
at most 65535 bytes long as UTF-8.

References: mqttTopicIsValid (function), mqttTopicMatches (function)
*/
function mqttFilterIsValid pFilter
   local tLevels, tCount, tI
   set the caseSensitive to true
   set the formSensitive to true
   if pFilter is empty then return false
   if pFilter contains numToCodepoint(0) then return false
   if the number of bytes of textEncode(pFilter, "UTF-8") > 65535 then return false
   __mqttLevels pFilter, tLevels, tCount
   repeat with tI = 1 to tCount
      if tLevels[tI] contains "#" then
         if tLevels[tI] is not "#" or tI is not tCount then
            return false
         end if
      else if tLevels[tI] contains "+" then
         if tLevels[tI] is not "+" then
            return false
         end if
      end if
   end repeat
   return true
end mqttFilterIsValid

/**
Summary: Tells whether a topic filter matches a topic.

pFilter: A topic filter, which may hold the + and # wildcards.

pTopic: The topic of a message.

Returns: true when a subscription to the filter receives messages published to the topic, otherwise false.

Example:
put mqttTopicMatches("home/+/temperature", "home/kitchen/temperature") -- true
put mqttTopicMatches("home/#", "home") -- true
put mqttTopicMatches("#", "$SYS/broker/uptime") -- false

Description:
The rules are MQTT's own. Levels are compared exactly, upper and lower
case apart. + matches one whole level, an empty one too. # matches the
rest of the topic, and the level above it as well. A wildcard at the
start of a filter does not match a topic that begins with $, such as the
broker's own $SYS topics. A shared subscription ("$share/group/filter")
is matched by the filter after the group.

References: mqttSubscribe (command), mqttFilterIsValid (function)
*/
function mqttTopicMatches pFilter, pTopic
   local tFilter, tFilterCount, tTopic, tTopicCount
   put __mqttMatchPart(pFilter) into pFilter
   if pFilter is empty or pTopic is empty then return false
   __mqttLevels pFilter, tFilter, tFilterCount
   __mqttLevels pTopic, tTopic, tTopicCount
   return __mqttLevelsMatch(tFilter, tFilterCount, tTopic, tTopicCount, (codepoint 1 of pTopic is "$"))
end mqttTopicMatches

--------------------------------------------------------------------------
-- The packet codec: every MQTT 3.1.1 packet, both ways
--------------------------------------------------------------------------

private function __mqttTextOrData pValue
   if pValue is empty then return empty
   if pValue is strictly a binary string then return pValue
   return textEncode(pValue, "UTF-8")
end __mqttTextOrData

-- A packet identifier: a whole number from 1 to 65535.
private function __mqttIdOk pNumber
   if pNumber is not an integer then return false
   return (pNumber >= 1 and pNumber <= 65535)
end __mqttIdOk

/**
Summary: Builds the bytes of one MQTT packet.

pPacket: An array that describes the packet. Its "type" is one of connect, connack, publish, puback, pubrec, pubrel, pubcomp, subscribe, suback, unsubscribe, unsuback, pingreq, pingresp and disconnect.

Returns: The packet as binary data, or empty when the array does not describe a packet; <mqttLastError> then says why.

Example:
put "publish" into tPacket["type"]
put "home/door" into tPacket["topic"]
put "open" into tPacket["data"]
put mqttEncode(tPacket) into tBytes

Description:
You do not need <mqttEncode> to use a broker: <mqttPublish>,
<mqttSubscribe> and the other commands build their own packets with it.
It is public for testing, and for a stack that speaks MQTT some other
way.

The other keys depend on the type. For connect they are clientId,
keepAlive, cleanSession, username, password, willTopic, willData, willQos
and willRetain; for connack, sessionPresent and code; for publish, topic,
data, qos, retain, dup and (when qos is 1 or 2) id. The types puback,
pubrec, pubrel, pubcomp and unsuback take id. A subscribe takes id and
filters, a numbered list of arrays with filter and qos; a suback takes id
and codes, a comma-separated list; an unsubscribe takes id and filters.
Text is sent as UTF-8; data, willData and password may be binary data,
which is sent as it is.

References: mqttDecode (function), mqttLastError (function)
*/
function mqttEncode pPacket
   local tKind, tFirst, tBody, tFlagBits, tBytes, tQos, tI, tCount, tCode
   put empty into sMqttLastError
   put empty into tBody
   if pPacket is not an array then
      get __mqttOops("a packet is an array")
      return empty
   end if
   put pPacket["type"] into tKind
   switch tKind
      case "connect"
         if pPacket["keepAlive"] is empty then put 0 into pPacket["keepAlive"]
         if pPacket["keepAlive"] is not an integer or pPacket["keepAlive"] < 0 or pPacket["keepAlive"] > 65535 then
            get __mqttOops("keepAlive is a whole number of seconds from 0 to 65535")
            return empty
         end if
         put __mqttUtf8(pPacket["clientId"]) into tBytes
         if the number of bytes of tBytes > 65535 then
            get __mqttOops("the clientId is too long")
            return empty
         end if
         put 0 into tFlagBits
         if pPacket["cleanSession"] is not false then add 2 to tFlagBits
         put __mqttField(tBytes) into tBody
         if pPacket["willTopic"] is not empty then
            if not mqttTopicIsValid(pPacket["willTopic"]) then
               get __mqttOops("the will's topic is not a topic:" && pPacket["willTopic"])
               return empty
            end if
            put pPacket["willQos"] into tQos
            if tQos is empty then put 0 into tQos
            if tQos is not among the items of "0,1,2" then
               get __mqttOops("the will's qos is 0, 1 or 2")
               return empty
            end if
            add 4 + tQos * 8 to tFlagBits
            if pPacket["willRetain"] is true then add 32 to tFlagBits
            put __mqttTextOrData(pPacket["willData"]) into tBytes
            if the number of bytes of tBytes > 65535 then
               get __mqttOops("the will's message is over 65535 bytes")
               return empty
            end if
            put __mqttField(__mqttUtf8(pPacket["willTopic"])) & __mqttField(tBytes) after tBody
         end if
         if pPacket["username"] is not empty then
            add 128 to tFlagBits
            put __mqttUtf8(pPacket["username"]) into tBytes
            if the number of bytes of tBytes > 65535 then
               get __mqttOops("the user name is too long")
               return empty
            end if
            put __mqttField(tBytes) after tBody
         end if
         if pPacket["password"] is not empty then
            if pPacket["username"] is empty then
               get __mqttOops("MQTT 3.1.1 takes a password only with a user name")
               return empty
            end if
            add 64 to tFlagBits
            put __mqttTextOrData(pPacket["password"]) into tBytes
            if the number of bytes of tBytes > 65535 then
               get __mqttOops("the password is too long")
               return empty
            end if
            put __mqttField(tBytes) after tBody
         end if
         put __mqttField(__mqttUtf8("MQTT")) & numToByte(4) & numToByte(tFlagBits) & __mqttU16(pPacket["keepAlive"]) & tBody into tBody
         put 16 into tFirst
         break
      case "connack"
         if pPacket["code"] is empty then put 0 into pPacket["code"]
         if pPacket["code"] is not an integer or pPacket["code"] < 0 or pPacket["code"] > 255 then
            get __mqttOops("a connack's code is a number from 0 to 255")
            return empty
         end if
         if pPacket["sessionPresent"] is true then
            put numToByte(1) & numToByte(pPacket["code"]) into tBody
         else
            put numToByte(0) & numToByte(pPacket["code"]) into tBody
         end if
         put 32 into tFirst
         break
      case "publish"
         if not mqttTopicIsValid(pPacket["topic"]) then
            get __mqttOops("not a topic to publish to:" && pPacket["topic"])
            return empty
         end if
         put pPacket["qos"] into tQos
         if tQos is empty then put 0 into tQos
         if tQos is not among the items of "0,1,2" then
            get __mqttOops("qos is 0, 1 or 2")
            return empty
         end if
         put 48 + tQos * 2 into tFirst
         if pPacket["retain"] is true then add 1 to tFirst
         if pPacket["dup"] is true then
            if tQos is 0 then
               get __mqttOops("a qos 0 message is never a duplicate")
               return empty
            end if
            add 8 to tFirst
         end if
         put __mqttField(__mqttUtf8(pPacket["topic"])) into tBody
         if tQos > 0 then
            if not __mqttIdOk(pPacket["id"]) then
               get __mqttOops("a qos 1 or 2 message needs an id from 1 to 65535")
               return empty
            end if
            put __mqttU16(pPacket["id"]) after tBody
         end if
         put __mqttBytes(pPacket["data"]) after tBody
         break
      case "puback"
      case "pubrec"
      case "pubrel"
      case "pubcomp"
      case "unsuback"
         if not __mqttIdOk(pPacket["id"]) then
            get __mqttOops("the packet needs an id from 1 to 65535")
            return empty
         end if
         put __mqttU16(pPacket["id"]) into tBody
         put item (itemOffset(tKind, "puback,pubrec,pubrel,pubcomp,unsuback")) of "64,80,98,112,176" into tFirst
         break
      case "subscribe"
      case "unsubscribe"
         if not __mqttIdOk(pPacket["id"]) then
            get __mqttOops("the packet needs an id from 1 to 65535")
            return empty
         end if
         put __mqttU16(pPacket["id"]) into tBody
         put 0 into tCount
         if pPacket["filters"] is an array then put the number of elements of pPacket["filters"] into tCount
         if tCount is 0 then
            get __mqttOops("the packet needs at least one filter")
            return empty
         end if
         repeat with tI = 1 to tCount
            if not mqttFilterIsValid(pPacket["filters"][tI]["filter"]) then
               get __mqttOops("not a topic filter:" && pPacket["filters"][tI]["filter"])
               return empty
            end if
            put __mqttField(__mqttUtf8(pPacket["filters"][tI]["filter"])) after tBody
            if tKind is "subscribe" then
               put pPacket["filters"][tI]["qos"] into tQos
               if tQos is empty then put 0 into tQos
               if tQos is not among the items of "0,1,2" then
                  get __mqttOops("qos is 0, 1 or 2")
                  return empty
               end if
               put numToByte(tQos) after tBody
            end if
         end repeat
         if tKind is "subscribe" then
            put 130 into tFirst
         else
            put 162 into tFirst
         end if
         break
      case "suback"
         if not __mqttIdOk(pPacket["id"]) then
            get __mqttOops("the packet needs an id from 1 to 65535")
            return empty
         end if
         put __mqttU16(pPacket["id"]) into tBody
         if pPacket["codes"] is empty then
            get __mqttOops("a suback needs at least one code")
            return empty
         end if
         repeat for each item tCode in pPacket["codes"]
            if tCode is not among the items of "0,1,2,128" then
               get __mqttOops("a suback's code is 0, 1, 2 or 128")
               return empty
            end if
            put numToByte(tCode) after tBody
         end repeat
         put 144 into tFirst
         break
      case "pingreq"
         put 192 into tFirst
         break
      case "pingresp"
         put 208 into tFirst
         break
      case "disconnect"
         put 224 into tFirst
         break
      default
         get __mqttOops("not a packet type:" && tKind)
         return empty
   end switch
   if the number of bytes of tBody > kMqttMaxRemaining then
      get __mqttOops("the packet is over MQTT's limit of 268435455 bytes")
      return empty
   end if
   return __mqttBytes(numToByte(tFirst) & __mqttVarint(the number of bytes of tBody) & tBody)
end mqttEncode

-- The length-prefixed field at xPos of pBytes, which ends at pLast: the
-- field in rField and xPos moved past it, or false when it runs over.
private function __mqttTake pBytes, @xPos, pLast, @rField
   local tSize
   put empty into rField
   if xPos + 1 > pLast then return false
   put byteToNum(byte xPos of pBytes) * 256 + byteToNum(byte (xPos + 1) of pBytes) into tSize
   add 2 to xPos
   if xPos + tSize - 1 > pLast then return false
   if tSize > 0 then put byte xPos to (xPos + tSize - 1) of pBytes into rField
   add tSize to xPos
   return true
end __mqttTake

private function __mqttBad pText
   local tPacket
   put "mqttxt:" && pText into tPacket["error"]
   return tPacket
end __mqttBad

-- Where the packet that starts at pPos of pBytes ends: its whole length in
-- rSize. Returns "more" when its length cannot be told yet or the rest
-- has not arrived, "bad" when the length runs over four bytes, else "ok".
private function __mqttMeasure pBytes, pPos, pHave, @rSize
   local tAt, tMul, tRem, tDigit
   put 0 into rSize
   put pPos + 1 into tAt
   put 1 into tMul
   put 0 into tRem
   repeat
      if tAt > pHave then return "more"
      put byteToNum(byte tAt of pBytes) into tDigit
      add (tDigit mod 128) * tMul to tRem
      if tDigit < 128 then exit repeat
      if tAt - pPos >= 4 then return "bad"
      multiply tMul by 128
      add 1 to tAt
   end repeat
   put (tAt - pPos + 1) + tRem into rSize
   if pPos + rSize - 1 > pHave then return "more"
   return "ok"
end __mqttMeasure

/**
Summary: Reads the bytes of one MQTT packet.

pBytes: One whole packet, as binary data.

Returns: An array that describes the packet, with the keys <mqttEncode> takes. When the bytes are not a well-formed MQTT 3.1.1 packet the array has one key, "error".

Example:
put mqttDecode(tBytes) into tPacket
if tPacket["error"] is not empty then answer tPacket["error"]
if tPacket["type"] is "publish" then put tPacket["topic"] into field "Topic"

Description:
<mqttDecode> is strict: flags that MQTT reserves, a length that does not
fit the bytes, an identifier of 0, a quality of service of 3 and a field
that runs past the end are all errors, as the protocol requires.

A publish packet whose topic is not UTF-8, or holds a wildcard, is read
with an empty topic and the reason in "badTopic", so that it can be
acknowledged and dropped. Its "data" is always the payload's bytes.

References: mqttEncode (function)
*/
function mqttDecode pBytes
   local tPacket, tHave, tFirst, tKind, tFlagBits, tSize, tPos, tLast, tRem
   local tField, tText, tI, tDigit, tLevel, tConnect, tQos, tCodes
   put __mqttBytes(pBytes) into pBytes
   put the number of bytes of pBytes into tHave
   if tHave < 2 then return __mqttBad("a packet has at least two bytes")
   get __mqttMeasure(pBytes, 1, tHave, tSize)
   if it is "bad" then return __mqttBad("the packet's length runs over four bytes")
   if it is "more" or tSize is not tHave then return __mqttBad("the packet's length does not fit its bytes")
   put byteToNum(byte 1 of pBytes) into tFirst
   put tFirst div 16 into tKind
   put tFirst mod 16 into tFlagBits
   put tHave into tLast
   -- the first byte after the fixed header
   put 3 into tPos
   repeat while byteToNum(byte (tPos - 1) of pBytes) >= 128
      add 1 to tPos
   end repeat
   put tLast - tPos + 1 into tRem
   if tKind is 3 then
      -- PUBLISH: its flags are dup, qos and retain
      put (tFlagBits div 2) mod 4 into tQos
      if tQos is 3 then return __mqttBad("a publish packet with qos 3")
      put "publish" into tPacket["type"]
      put tQos into tPacket["qos"]
      put (tFlagBits mod 2 is 1) into tPacket["retain"]
      put (tFlagBits div 8 is 1) into tPacket["dup"]
      if tPacket["dup"] and tQos is 0 then return __mqttBad("a qos 0 publish packet marked as a duplicate")
      if not __mqttTake(pBytes, tPos, tLast, tField) then return __mqttBad("a publish packet's topic runs past its end")
      if tField is empty then return __mqttBad("a publish packet with no topic")
      if tQos > 0 then
         if tPos + 1 > tLast then return __mqttBad("a publish packet's id runs past its end")
         put byteToNum(byte tPos of pBytes) * 256 + byteToNum(byte (tPos + 1) of pBytes) into tPacket["id"]
         if tPacket["id"] is 0 then return __mqttBad("a publish packet with id 0")
         add 2 to tPos
      end if
      if tPos > tLast then
         put empty into tPacket["data"]
      else
         put byte tPos to tLast of pBytes into tPacket["data"]
      end if
      put empty into tPacket["topic"]
      if not __mqttIsUtf8(tField, tText) then
         put "its topic is not UTF-8" into tPacket["badTopic"]
      else if not mqttTopicIsValid(tText) then
         put "its topic holds a wildcard or a null character" into tPacket["badTopic"]
      else
         put tText into tPacket["topic"]
      end if
      return tPacket
   end if
   -- every other packet has fixed flags
   if tKind is 6 or tKind is 8 or tKind is 10 then
      if tFlagBits is not 2 then
         return __mqttBad("a packet with flags MQTT reserves")
      end if
   else
      if tFlagBits is not 0 then
         return __mqttBad("a packet with flags MQTT reserves")
      end if
   end if
   switch tKind
      case 1
         put "connect" into tPacket["type"]
         if not __mqttTake(pBytes, tPos, tLast, tField) then return __mqttBad("a connect packet cut short")
         if not __mqttIsUtf8(tField, tText) then return __mqttBad("a connect packet's protocol name is not UTF-8")
         put tText into tPacket["protocol"]
         if tPos + 3 > tLast then return __mqttBad("a connect packet cut short")
         put byteToNum(byte tPos of pBytes) into tLevel
         put tLevel into tPacket["level"]
         if ("p" & tText) is not "pMQTT" or tLevel is not 4 then return __mqttBad("not MQTT 3.1.1 (protocol" && tText && "level" && tLevel & ")")
         put byteToNum(byte (tPos + 1) of pBytes) into tConnect
         put byteToNum(byte (tPos + 2) of pBytes) * 256 + byteToNum(byte (tPos + 3) of pBytes) into tPacket["keepAlive"]
         add 4 to tPos
         if tConnect mod 2 is 1 then return __mqttBad("a connect packet with its reserved flag set")
         put ((tConnect div 2) mod 2 is 1) into tPacket["cleanSession"]
         if not __mqttTake(pBytes, tPos, tLast, tField) then return __mqttBad("a connect packet's clientId runs past its end")
         if not __mqttIsUtf8(tField, tText) then return __mqttBad("a connect packet's clientId is not UTF-8")
         put tText into tPacket["clientId"]
         if (tConnect div 4) mod 2 is 1 then
            put (tConnect div 8) mod 4 into tPacket["willQos"]
            if tPacket["willQos"] is 3 then return __mqttBad("a will with qos 3")
            put ((tConnect div 32) mod 2 is 1) into tPacket["willRetain"]
            if not __mqttTake(pBytes, tPos, tLast, tField) then return __mqttBad("a connect packet's will runs past its end")
            if not __mqttIsUtf8(tField, tText) or not mqttTopicIsValid(tText) then return __mqttBad("a will whose topic is not a topic")
            put tText into tPacket["willTopic"]
            if not __mqttTake(pBytes, tPos, tLast, tField) then return __mqttBad("a connect packet's will runs past its end")
            put tField into tPacket["willData"]
         else
            if (tConnect div 8) mod 8 is not 0 then return __mqttBad("will flags without a will")
         end if
         if tConnect div 128 is 1 then
            if not __mqttTake(pBytes, tPos, tLast, tField) then return __mqttBad("a connect packet's user name runs past its end")
            if not __mqttIsUtf8(tField, tText) then return __mqttBad("a connect packet's user name is not UTF-8")
            put tText into tPacket["username"]
         end if
         if (tConnect div 64) mod 2 is 1 then
            if tConnect div 128 is 0 then return __mqttBad("a password without a user name")
            if not __mqttTake(pBytes, tPos, tLast, tField) then return __mqttBad("a connect packet's password runs past its end")
            put tField into tPacket["password"]
         end if
         if tPos is not tLast + 1 then return __mqttBad("a connect packet with bytes after its end")
         break
      case 2
         put "connack" into tPacket["type"]
         if tRem is not 2 then return __mqttBad("a connack packet is four bytes")
         put byteToNum(byte tPos of pBytes) into tDigit
         if tDigit > 1 then return __mqttBad("a connack packet with flags MQTT reserves")
         put (tDigit is 1) into tPacket["sessionPresent"]
         put byteToNum(byte (tPos + 1) of pBytes) into tPacket["code"]
         break
      case 4
      case 5
      case 6
      case 7
      case 11
         put item (itemOffset(tKind, "4,5,6,7,11")) of "puback,pubrec,pubrel,pubcomp,unsuback" into tPacket["type"]
         if tRem is not 2 then return __mqttBad("a" && tPacket["type"] && "packet is four bytes")
         put byteToNum(byte tPos of pBytes) * 256 + byteToNum(byte (tPos + 1) of pBytes) into tPacket["id"]
         if tPacket["id"] is 0 then return __mqttBad("a" && tPacket["type"] && "packet with id 0")
         break
      case 8
      case 10
         if tKind is 8 then
            put "subscribe" into tPacket["type"]
         else
            put "unsubscribe" into tPacket["type"]
         end if
         if tRem < 2 then return __mqttBad("a" && tPacket["type"] && "packet cut short")
         put byteToNum(byte tPos of pBytes) * 256 + byteToNum(byte (tPos + 1) of pBytes) into tPacket["id"]
         if tPacket["id"] is 0 then return __mqttBad("a" && tPacket["type"] && "packet with id 0")
         add 2 to tPos
         put 0 into tI
         repeat while tPos <= tLast
            if not __mqttTake(pBytes, tPos, tLast, tField) then return __mqttBad("a filter runs past the packet's end")
            if not __mqttIsUtf8(tField, tText) or not mqttFilterIsValid(tText) then return __mqttBad("a filter that is not a topic filter")
            add 1 to tI
            put tText into tPacket["filters"][tI]["filter"]
            if tKind is 8 then
               if tPos > tLast then return __mqttBad("a filter without its qos")
               put byteToNum(byte tPos of pBytes) into tQos
               if tQos > 2 then return __mqttBad("a subscription with qos" && tQos)
               put tQos into tPacket["filters"][tI]["qos"]
               add 1 to tPos
            end if
         end repeat
         if tI is 0 then return __mqttBad("a" && tPacket["type"] && "packet with no filter")
         break
      case 9
         put "suback" into tPacket["type"]
         if tRem < 3 then return __mqttBad("a suback packet cut short")
         put byteToNum(byte tPos of pBytes) * 256 + byteToNum(byte (tPos + 1) of pBytes) into tPacket["id"]
         if tPacket["id"] is 0 then return __mqttBad("a suback packet with id 0")
         add 2 to tPos
         put empty into tCodes
         repeat while tPos <= tLast
            put byteToNum(byte tPos of pBytes) into tDigit
            if tDigit is not among the items of "0,1,2,128" then return __mqttBad("a suback packet with code" && tDigit)
            put tDigit & comma after tCodes
            add 1 to tPos
         end repeat
         delete the last char of tCodes
         put tCodes into tPacket["codes"]
         break
      case 12
      case 13
      case 14
         put item (tKind - 11) of "pingreq,pingresp,disconnect" into tPacket["type"]
         if tRem is not 0 then return __mqttBad("a" && tPacket["type"] && "packet is two bytes")
         break
      default
         return __mqttBad("a packet of a type MQTT 3.1.1 does not have (" & tKind & ")")
   end switch
   return tPacket
end mqttDecode

--------------------------------------------------------------------------
-- Addresses and options
--------------------------------------------------------------------------

-- "%41" read back to "A". Not urlDecode, which also turns "+" into a
-- space, and a password may hold a plus sign.
private function __mqttUnescape pText
   local tOut, tI, tCount, tChar, tText
   if pText is empty or not (pText contains "%") then return pText
   put the number of chars of pText into tCount
   put 1 into tI
   repeat while tI <= tCount
      put char tI of pText into tChar
      if tChar is "%" and matchText(char (tI + 1) to (tI + 2) of pText, "^[0-9A-Fa-f][0-9A-Fa-f]$") then
         put binaryEncode("H2", char (tI + 1) to (tI + 2) of pText) after tOut
         add 3 to tI
      else
         put textEncode(tChar, "UTF-8") after tOut
         add 1 to tI
      end if
   end repeat
   put __mqttBytes(tOut) into tOut
   if not __mqttIsUtf8(tOut, tText) then return pText
   return tText
end __mqttUnescape

-- Reads a broker address. rUrl gets transport (tcp, tls, ws or wss), host,
-- port, path, secure, ws, username, password and shown (the address
-- for the log and for errors: without its user name and password, and
-- without what follows a ?, where some services put a key).
-- Returns empty, or why the address was refused. A refusal never repeats
-- the address: it may hold a password.
private function __mqttReadAddress pAddress, @rUrl
   local tRest, tScheme, tAt, tCut, tChar, tAuth, tPath, tUser, tPass
   local tHost, tPort, tColon, tDefault, tShown, tErr
   put empty into rUrl
   put word 1 to -1 of pAddress into tRest
   if tRest is empty then return "mqttxt: no broker address"
   if matchText(tRest, "[^\x21-\x7E]") then
      return "mqttxt: a broker address is plain ASCII with no spaces (write other characters as %XX)"
   end if
   put offset("://", tRest) into tAt
   if tAt is 1 then return "mqttxt: the address has nothing before ://"
   if tAt > 1 then
      put toLower(char 1 to (tAt - 1) of tRest) into tScheme
      delete char 1 to (tAt + 2) of tRest
   else
      put "mqtt" into tScheme
   end if
   put false into rUrl["secure"]
   put false into rUrl["ws"]
   switch tScheme
      case "mqtt"
      case "tcp"
         put "tcp" into rUrl["transport"]
         put "mqtt" into tShown
         put 1883 into tDefault
         break
      case "mqtts"
      case "ssl"
      case "tls"
         put "tls" into rUrl["transport"]
         put "mqtts" into tShown
         put true into rUrl["secure"]
         put 8883 into tDefault
         break
      case "ws"
         put "ws" into rUrl["transport"]
         put "ws" into tShown
         put true into rUrl["ws"]
         put 80 into tDefault
         break
      case "wss"
         put "wss" into rUrl["transport"]
         put "wss" into tShown
         put true into rUrl["secure"]
         put true into rUrl["ws"]
         put 443 into tDefault
         break
      default
         return "mqttxt: an address begins mqtt://, mqtts://, ws:// or wss://, not" && (char 1 to 16 of tScheme) & "://"
   end switch
   -- where the host and port end: the first / ? or #
   put 0 into tCut
   repeat for each item tChar in "/,?,#"
      put offset(tChar, tRest) into tAt
      if tAt > 0 and (tCut is 0 or tAt < tCut) then put tAt into tCut
   end repeat
   if tCut is 0 then
      put tRest into tAuth
      put empty into tPath
   else
      put char 1 to (tCut - 1) of tRest into tAuth
      put char tCut to -1 of tRest into tPath
   end if
   -- "user:pa/ss@host" would be read as the host "user": the rest of a
   -- password would then be a path, and be shown as one
   if tPath contains "@" then
      put "mqttxt: the address has an @ after its path has begun: in a user name or password" into tErr
      put " write / as %2F, ? as %3F and # as %23, and in a path write @ as %40" after tErr
      return tErr
   end if
   put offset("#", tPath) into tAt
   if tAt > 0 then delete char tAt to -1 of tPath
   if tPath begins with "?" then put "/" before tPath
   -- a user name and password stand before the LAST @
   put 0 into tAt
   repeat
      get offset("@", tAuth, tAt)
      if it is 0 then exit repeat
      add it to tAt
   end repeat
   put empty into tUser
   put empty into tPass
   if tAt > 0 then
      put char 1 to (tAt - 1) of tAuth into tUser
      delete char 1 to tAt of tAuth
      put offset(":", tUser) into tColon
      if tColon > 0 then
         put __mqttUnescape(char (tColon + 1) to -1 of tUser) into tPass
         delete char tColon to -1 of tUser
      end if
      put __mqttUnescape(tUser) into tUser
   end if
   put tUser into rUrl["username"]
   put tPass into rUrl["password"]
   -- ENGINE: a socket's name is host:port, and its sockets are IPv4.
   if tAuth begins with "[" then
      return "mqttxt: an IPv6 address is not supported; give a host name or an IPv4 address"
   end if
   put offset(":", tAuth) into tColon
   if tColon > 0 then
      put char (tColon + 1) to -1 of tAuth into tPort
      put char 1 to (tColon - 1) of tAuth into tHost
      if not matchText(tPort, "^[0-9]{1,5}$") then return "mqttxt: the address has a port that is not a number"
      put tPort + 0 into tPort
      if tPort < 1 or tPort > 65535 then
         return "mqttxt: a port is a number from 1 to 65535"
      end if
   else
      put tAuth into tHost
      put tDefault into tPort
   end if
   if tHost is empty then return "mqttxt: the address has no host"
   if not matchText(tHost, "^[A-Za-z0-9._\-]+$") then return "mqttxt: not a host name:" && tHost
   -- one spelling for a name, whatever was typed: it is what the socket is
   -- called, what the certificate is held to and what the Host header says
   put toLower(tHost) into tHost
   if rUrl["ws"] then
      -- Brokers that care about the path want this one (HiveMQ, EMQX, AWS);
      -- Mosquitto takes any.
      if tPath is empty then
         put "/mqtt" into tPath
      end if
   else
      if tPath is not empty and tPath is not "/" then return "mqttxt: only a ws:// or wss:// address has a path"
      put empty into tPath
   end if
   put tHost into rUrl["host"]
   put tPort into rUrl["port"]
   put tPath into rUrl["path"]
   put tShown & "://" & tHost & ":" & tPort & __mqttShownPath(tPath) into rUrl["shown"]
   return empty
end __mqttReadAddress

-- A path as the log and an error may show it: what follows a ? is left
-- out, because some services sign an address there or take a key in it.
private function __mqttShownPath pPath
   local tAt
   put offset("?", pPath) into tAt
   if tAt is 0 then return pPath
   return char 1 to tAt of pPath & "..."
end __mqttShownPath

-- true or false from an option that must be one of the two.
private function __mqttFlag pValue, pDefault, @rFlag
   put pDefault into rFlag
   if pValue is empty then return true
   if pValue is true then
      put true into rFlag
      return true
   end if
   if pValue is false then
      put false into rFlag
      return true
   end if
   return false
end __mqttFlag

-- A whole number from an option, within its bounds.
private function __mqttWhole pValue, pDefault, pMin, pMax, @rNumber
   put pDefault into rNumber
   if pValue is empty then return true
   if pValue is not an integer then return false
   if pValue < pMin or pValue > pMax then return false
   put pValue + 0 into rNumber
   return true
end __mqttWhole

-- The object a text names, as its long id, or empty.
private function __mqttLongId pRef
   local tErr, tId
   put empty into tId
   if pRef is empty then return empty
   try
      if exists(pRef) then put the long id of pRef into tId
   catch tErr
      put empty into tId
   end try
   return tId
end __mqttLongId

-- The object of one line of the executionContexts: what stands before the
-- first comma that is outside quotes (an object's name may hold a comma).
private function __mqttObjectOf pContext
   local tInQuote, tI, tChar, tRef
   put false into tInQuote
   put 0 into tI
   put empty into tRef
   repeat for each char tChar in pContext
      add 1 to tI
      if tChar is quote then
         put not tInQuote into tInQuote
      else if tChar is comma and not tInQuote then
         put char 1 to (tI - 1) of pContext into tRef
         exit repeat
      end if
   end repeat
   return __mqttLongId(tRef)
end __mqttObjectOf

-- Checks the options of mqttConnect against the address and fills in what
-- was left out. rClient gets the settings; returns empty, or the refusal.
private function __mqttReadOptions pOptions, pUrl, @rClient
   local tKey, tFlag, tNumber, tBytes
   put empty into rClient
   if pOptions is not empty and pOptions is not an array then return "mqttxt: the options are an array"
   if pOptions is an array then
      repeat for each key tKey in pOptions
         if tKey is not among the items of "clientId,username,password,keepAlive,cleanSession,willTopic,willMessage,willData,willQos,willRetain,verify,caFile,timeout,pingTimeout,reconnect,reconnectMin,reconnectMax,target,maxQueue,maxInflight,maxPacket" then
            return "mqttxt: not an option:" && tKey
         end if
      end repeat
   end if
   repeat for each item tKey in "transport,host,port,path,secure,ws,shown"
      put pUrl[tKey] into rClient[tKey]
   end repeat
   -- who we are
   put pOptions["username"] into rClient["username"]
   if rClient["username"] is empty then put pUrl["username"] into rClient["username"]
   put pOptions["password"] into rClient["password"]
   if rClient["password"] is empty then put pUrl["password"] into rClient["password"]
   if rClient["password"] is not empty and rClient["username"] is empty then
      return "mqttxt: MQTT 3.1.1 takes a password only with a user name"
   end if
   if the number of bytes of __mqttUtf8(rClient["username"]) > 65535 then return "mqttxt: the user name is too long"
   if the number of bytes of __mqttTextOrData(rClient["password"]) > 65535 then return "mqttxt: the password is too long"
   if not __mqttFlag(pOptions["cleanSession"], true, tFlag) then return "mqttxt: cleanSession is true or false"
   put tFlag into rClient["cleanSession"]
   put pOptions["clientId"] into rClient["clientId"]
   if rClient["clientId"] is empty then
      if not rClient["cleanSession"] then
         return "mqttxt: a session the broker keeps (cleanSession false) needs a clientId of your own"
      end if
      -- 22 characters, all letters and digits: what every broker must take
      put "mqttxt" & __mqttHexOf(__mqttRandomBytes(8)) into rClient["clientId"]
   end if
   if the number of bytes of __mqttUtf8(rClient["clientId"]) > 65535 or rClient["clientId"] contains numToCodepoint(0) then
      return "mqttxt: not a clientId"
   end if
   if not __mqttWhole(pOptions["keepAlive"], 60, 0, 65535, tNumber) then
      return "mqttxt: keepAlive is a whole number of seconds from 0 to 65535"
   end if
   put tNumber into rClient["keepAlive"]
   -- the last will
   put pOptions["willTopic"] into rClient["willTopic"]
   if rClient["willTopic"] is empty then
      repeat for each item tKey in "willMessage,willData,willQos,willRetain"
         if pOptions[tKey] is not empty then return "mqttxt:" && tKey && "needs a willTopic"
      end repeat
   else
      if not mqttTopicIsValid(rClient["willTopic"]) then return "mqttxt: the willTopic is not a topic to publish to"
      if pOptions["willMessage"] is not empty and pOptions["willData"] is not empty then
         return "mqttxt: give willMessage or willData, not both"
      end if
      if pOptions["willData"] is not empty then
         put __mqttBytes(pOptions["willData"]) into tBytes
      else
         put __mqttTextOrData(pOptions["willMessage"]) into tBytes
      end if
      if the number of bytes of tBytes > 65535 then return "mqttxt: the will's message is over 65535 bytes"
      put tBytes into rClient["willData"]
      if not __mqttWhole(pOptions["willQos"], 0, 0, 2, tNumber) then return "mqttxt: willQos is 0, 1 or 2"
      put tNumber into rClient["willQos"]
      if not __mqttFlag(pOptions["willRetain"], false, tFlag) then return "mqttxt: willRetain is true or false"
      put tFlag into rClient["willRetain"]
   end if
   -- trust
   if not __mqttFlag(pOptions["verify"], true, tFlag) then return "mqttxt: verify is true or false"
   put tFlag into rClient["verify"]
   put pOptions["caFile"] into rClient["caFile"]
   if rClient["caFile"] is not empty then
      if not rClient["secure"] then return "mqttxt: caFile is for an mqtts:// or wss:// address"
      if not rClient["verify"] then return "mqttxt: caFile has no use when verify is false"
      -- ENGINE (docs/engine-findings.md, finding 7): the engine would
      -- take a folder too, but reads the current folder in its place.
      if there is not a file rClient["caFile"] then
         return "mqttxt: no file at the caFile" && rClient["caFile"]
      end if
   end if
   -- patience
   if not __mqttWhole(pOptions["timeout"], kMqttConnectMs, 100, 3600000, tNumber) then
      return "mqttxt: timeout is a number of milliseconds from 100 to 3600000"
   end if
   put tNumber into rClient["timeout"]
   if not __mqttWhole(pOptions["pingTimeout"], rClient["timeout"], 100, 3600000, tNumber) then
      return "mqttxt: pingTimeout is a number of milliseconds from 100 to 3600000"
   end if
   put tNumber into rClient["pingTimeout"]
   if not __mqttFlag(pOptions["reconnect"], true, tFlag) then return "mqttxt: reconnect is true or false"
   put tFlag into rClient["reconnect"]
   if not __mqttWhole(pOptions["reconnectMin"], 1000, 50, 3600000, tNumber) then
      return "mqttxt: reconnectMin is a number of milliseconds from 50 to 3600000"
   end if
   put tNumber into rClient["reconnectMin"]
   if not __mqttWhole(pOptions["reconnectMax"], max(60000, tNumber), tNumber, 86400000, tNumber) then
      return "mqttxt: reconnectMax is a number of milliseconds, at least reconnectMin and at most 86400000"
   end if
   put tNumber into rClient["reconnectMax"]
   -- limits
   if not __mqttWhole(pOptions["maxQueue"], 1000, 0, 10000000, tNumber) then
      return "mqttxt: maxQueue is a whole number, 0 or more"
   end if
   put tNumber into rClient["maxQueue"]
   if not __mqttWhole(pOptions["maxInflight"], 20, 1, 65535, tNumber) then
      return "mqttxt: maxInflight is a whole number from 1 to 65535"
   end if
   put tNumber into rClient["maxInflight"]
   if not __mqttWhole(pOptions["maxPacket"], kMqttMaxPacket, 16, kMqttMaxRemaining + 5, tNumber) then
      return "mqttxt: maxPacket is a number of bytes from 16 to 268435460"
   end if
   put tNumber into rClient["maxPacket"]
   -- who hears about it
   put empty into rClient["target"]
   if pOptions["target"] is not empty then
      put __mqttLongId(pOptions["target"]) into rClient["target"]
      if rClient["target"] is empty then return "mqttxt: the target is not an object that exists"
   end if
   return empty
end __mqttReadOptions

--------------------------------------------------------------------------
-- Connecting
--------------------------------------------------------------------------

/**
Summary: Connects to an MQTT broker.

pAddress: Where the broker is: mqtt://host for plain TCP (port 1883), mqtts://host for TLS (port 8883), ws://host or wss://host for WebSockets (ports 80 and 443). A port, a user name and a password can be part of it: mqtts://user:password@host:8883. A host alone means mqtt://host.

pOptions (optional array): An array of settings; every key can be left out. clientId, username, password, keepAlive (seconds, 60), cleanSession (true), willTopic, willMessage, willData, willQos, willRetain, verify (true), caFile, timeout (milliseconds, 15000), pingTimeout, reconnect (true), reconnectMin (1000), reconnectMax (60000), target, maxQueue (1000), maxInflight (20) and maxPacket (16777216).

The result: Empty, or why the address or an option was refused.

It: The client: a whole number for the other commands.

Example:
mqttConnect "mqtt://192.168.1.10"
put it into sClient

Example:
put "front-door-panel" into tOptions["clientId"]
put "panel" into tOptions["username"]
put field "Password" into tOptions["password"]
put "panels/front-door/status" into tOptions["willTopic"]
put "offline" into tOptions["willMessage"]
put true into tOptions["willRetain"]
mqttConnect "mqtts://homeassistant.local", tOptions
if the result is not empty then answer the result
put it into sClient

Description:
<mqttConnect> returns at once. The connection is made while your app
runs, and the object that called <mqttConnect> (or the target option) is
sent the message mqttConnected, with the client and whether the broker
kept a session for it, when the broker has accepted it. A handler for
mqttConnected is a good place to subscribe. You may also subscribe and
publish before that: what you ask for is kept and sent when the
connection is up.

When a try fails the object is sent mqttError with the reason, and when a
connection that was up is lost it is sent mqttDisconnected. Either way
the client waits and tries again, at first after reconnectMin
milliseconds and then after twice as long each time, up to reconnectMax;
its subscriptions are made again and what was not delivered is sent
again. Set reconnect to false to have it stop instead. A broker that
refuses the client (a wrong password, a clientId it does not take) ends
it at once: its state is "closed" and it does not try again until
<mqttReconnect>. So does a certificate that is not trusted, when the
client has never been connected.

The will is a message the broker publishes for you if the connection is
lost without <mqttDisconnect>: willTopic, willMessage (text) or willData
(bytes), willQos and willRetain.

With cleanSession false and a clientId of your own, the broker keeps
your subscriptions and the messages you missed while you were away.

Over TLS the broker's certificate is checked against the computer's
trusted roots and against the host name of the address. Give caFile (a
file of certificates in PEM form) to trust your own authority instead,
as a broker on a home network usually needs. verify
false turns the check off, and with it what TLS is for: use it only to
try something out.

In a web page only ws:// and wss:// addresses work, and the browser does
the checking.

References: mqttDisconnect (command), mqttSubscribe (command), mqttPublish (command), mqttWaitForConnection (command), mqttState (function), mqttAddressInfo (function)

Tags: Networking, MQTT
*/
command mqttConnect pAddress, pOptions
   local tCaller, tUrl, tClient, tErr, tId
   put line -2 of the executionContexts into tCaller
   put __mqttReadAddress(pAddress, tUrl) into tErr
   if tErr is not empty then return tErr for error
   put __mqttReadOptions(pOptions, tUrl, tClient) into tErr
   if tErr is not empty then return tErr for error
   -- In a web page the engine has no sockets: the browser's own WebSocket
   -- carries the connection, and the browser alone decides whom it trusts.
   put (the platform is "HTML5") into tClient["web"]
   if tClient["web"] then
      if not tClient["ws"] then
         return "mqttxt: a web page reaches a broker only over WebSockets: the address must begin ws:// or wss://" for error
      end if
      if tClient["caFile"] is not empty or not tClient["verify"] then
         return "mqttxt: in a web page the browser checks the broker's certificate; caFile and verify cannot change that" for error
      end if
   end if
   if tClient["target"] is empty then put __mqttObjectOf(tCaller) into tClient["target"]
   if tClient["target"] is empty then
      return "mqttxt: no object to send the messages to; give a target in the options" for error
   end if
   add 1 to sMqttNextId
   put sMqttNextId into tId
   put "closed" into tClient["state"]
   put false into tClient["leaving"]
   put false into tClient["everUp"]
   put 0 into tClient["connections"]
   put 0 into tClient["outHead"]
   put 0 into tClient["outTail"]
   put 0 into tClient["inflightCount"]
   put 0 into tClient["sendSeq"]
   put 0 into tClient["pubSeq"]
   put 0 into tClient["lastPid"]
   put 0 into tClient["cut"]
   put 0 into tClient["held"]
   put tClient["reconnectMin"] into tClient["delay"]
   put tClient into sMqttC[tId]
   __mqttNote tId, "--", "client" && tClient["clientId"] && "for" && tClient["shown"]
   __mqttBegin tId
   __mqttArmTick
   return tId for value
end mqttConnect

/**
Summary: Reads a broker address as mqttConnect would, without connecting.

pAddress: The broker's address, as <mqttConnect> takes it.

Returns: An array with the keys transport (tcp, tls, ws or wss), host, port, path (of a WebSocket address, otherwise empty), secure (true when the connection would use TLS) and address (the address written out in full, without a user name and password, and with ... in the place of what follows a ?). When the address is one <mqttConnect> would refuse, the array has one key, "error".

Example:
put mqttAddressInfo("mqtts://homeassistant.local") into tWhere
put tWhere["host"] && "on port" && tWhere["port"] into field "Where"

Example:
put mqttAddressInfo(field "Address") into tWhere
if tWhere["error"] is not empty then answer tWhere["error"]

Description:
Nothing is opened and no name is looked up: the answer is what the address
says and what <mqttConnect> fills in, such as port 1883 after mqtt://, 8883
after mqtts://, 80 after ws://, 443 after wss://, and the path /mqtt of a
WebSocket address that gives none. Use it to check an address someone
typed, or to show where a client will connect, before connecting.

A user name and a password in the address are not in the answer. Its
address leaves out what follows a ? too, because some services put a key
there; its path has all of it.

In a web page <mqttConnect> takes WebSocket addresses only;
<mqttAddressInfo> reads every address the same way everywhere.

References: mqttConnect (command), mqttInfo (function)

Tags: Networking, MQTT
*/
function mqttAddressInfo pAddress
   local tUrl, tErr, tInfo, tKey
   put __mqttReadAddress(pAddress, tUrl) into tErr
   if tErr is not empty then
      put tErr into tInfo["error"]
      return tInfo
   end if
   repeat for each item tKey in "transport,host,port,path,secure"
      put tUrl[tKey] into tInfo[tKey]
   end repeat
   put tUrl["shown"] into tInfo["address"]
   return tInfo
end mqttAddressInfo

-- Starts one try at connecting. From its first socket on it has the
-- client's timeout to reach the broker's CONNACK, however many sockets
-- that takes.
private command __mqttBegin pId
   put 0 into sMqttC[pId]["deadline"]
   put false into sMqttC[pId]["moreTime"]
   put (sMqttC[pId]["held"] >= kMqttHeldTries) into sMqttC[pId]["patient"]
   if sMqttC[pId]["patient"] then
      put kMqttHoldTries into sMqttC[pId]["holdTry"]
      put 0 into sMqttC[pId]["held"]
   else
      put 1 into sMqttC[pId]["holdTry"]
   end if
   put false into sMqttC[pId]["certLook"]
   put false into sMqttC[pId]["quick"]
   put false into sMqttC[pId]["reopen"]
   if sMqttC[pId]["web"] then
      __mqttOpen pId
   else
      __mqttOpenSoon pId
   end if
end __mqttBegin

-- Has the housekeeping open the socket of the try that is running, in a
-- moment.
--
-- ENGINE (docs/engine-findings.md, finding 5): what the engine has yet to
-- say about a socket that was closed can reach the next one that is
-- opened, and ends it. The handler this runs in may have closed one, of
-- mqttxt's or of the app's own. So no socket is opened here: the engine's
-- own loop comes round first, and has its say.
--
-- Whether it HAS come round cannot be read off the clock. The first round
-- of the housekeeping after a handler that took a while is due already
-- when that handler ends, and is sent before the engine looks at a socket.
-- So the socket is opened in the round after that one: twice half the time
-- when the app is at rest, and later only by what the app itself takes.
private command __mqttOpenSoon pId
   put true into sMqttC[pId]["reopen"]
   put the milliseconds + kMqttSettleMs into sMqttC[pId]["retryAt"]
   put sMqttRound into sMqttC[pId]["askedIn"]
   put "waiting" into sMqttC[pId]["state"]
   __mqttArmTick kMqttSettleMs div 2
end __mqttOpenSoon

-- Opens the socket of the try that is running. Only the housekeeping calls
-- this (see __mqttOpenSoon), and __mqttBegin in a web page, where there
-- are no sockets of the engine's.
private command __mqttOpen pId
   local tSock, tErr
   put empty into sMqttC[pId]["buf"]
   put empty into sMqttC[pId]["wsBuf"]
   put empty into sMqttC[pId]["httpBuf"]
   put 0 into sMqttC[pId]["wsLeft"]
   put false into sMqttC[pId]["wsOpen"]
   put 0 into sMqttC[pId]["writes"]
   put 0 into sMqttC[pId]["q0Left"]
   put false into sMqttC[pId]["first"]
   put 0 into sMqttC[pId]["holdAt"]
   put 0 into sMqttC[pId]["goneAt"]
   put 0 into sMqttC[pId]["pingDue"]
   put 0 into sMqttC[pId]["pingBehind"]
   if sMqttC[pId]["deadline"] is 0 then put the milliseconds + sMqttC[pId]["timeout"] into sMqttC[pId]["deadline"]
   put "connecting" into sMqttC[pId]["state"]
   if sMqttC[pId]["web"] then
      __mqttWebOpen pId
      exit __mqttOpen
   end if
   -- The name carries a number of its own, so a message about an earlier
   -- socket of this client can never be taken for this one's.
   add 1 to sMqttSockSeq
   put sMqttC[pId]["host"] & ":" & sMqttC[pId]["port"] & "|mqttxt" & __mqttCopyTag() & "-" & sMqttSockSeq into tSock
   put tSock into sMqttC[pId]["socket"]
   put pId into sMqttSock[tSock]
   __mqttNote pId, "--", "connecting to" && sMqttC[pId]["shown"]
   open socket to tSock with message "mqttOnSocketOpen"
   put the result into tErr
   if tErr is not empty then
      __mqttDown pId, "could not connect to" && sMqttC[pId]["host"] & ":" && tErr
   end if
end __mqttOpen

-- True while pSocket is the socket client pId is using.
private function __mqttOn pId, pSocket
   if pSocket is empty or sMqttC[pId] is not an array then return false
   return (("s" & sMqttC[pId]["socket"]) is ("s" & pSocket))
end __mqttOn

-- The engine sends this message when a socket mqttxt opened has
-- connected: the protocol starts here. Public only so that the engine can
-- reach it; nobody calls it, and no dictionary lists it (tools/
-- build-api-docs.py, NOT_API).
on mqttOnSocketOpen pSocket
   local tId, tErr, tHost, tNobody
   put sMqttSock[pSocket] into tId
   if tId is empty then exit mqttOnSocketOpen
   if not __mqttOn(tId, pSocket) or sMqttC[tId]["state"] is not "connecting" then exit mqttOnSocketOpen
   put sMqttC[tId]["host"] into tHost
   -- ENGINE (docs/engine-findings.md, finding 11): a socket's open message
   -- is sent when its connect has ENDED, well or badly. A connection that
   -- was refused arrives here as well, and what is written to it then
   -- ends as a plain close, which reads as a broker hanging up.
   put __mqttNobodyThere(pSocket) into tNobody
   if tNobody is not empty then
      __mqttDown tId, "could not connect to" && tHost & ":" & sMqttC[tId]["port"] && "(" & tNobody & ")"
      exit mqttOnSocketOpen
   end if
   if sMqttC[tId]["secure"] then
      -- ENGINE (docs/engine-findings.md, findings 1 and 2): TLS is always
      -- `secure socket ... for host` on a socket opened plain, and nothing
      -- is read before the handshake has ended.
      if sMqttC[tId]["verify"] then
         secure socket pSocket with verification for host tHost
      else
         secure socket pSocket without verification
      end if
      put the result into tErr
      if tErr is not empty then
         __mqttDown tId, "TLS with" && tHost && "could not start:" && tErr
         exit mqttOnSocketOpen
      end if
      put "securing" into sMqttC[tId]["state"]
      put the milliseconds + (sMqttC[tId]["timeout"] div kMqttHoldTries) into sMqttC[tId]["holdAt"]
      __mqttNote tId, "--", "TLS starting"
   else if sMqttC[tId]["ws"] then
      put "upgrading" into sMqttC[tId]["state"]
   else
      put "handshaking" into sMqttC[tId]["state"]
   end if
   __mqttFirstBytes tId
end mqttOnSocketOpen

-- Why a socket whose open message has come is not connected after all;
-- empty when it is. ENGINE (docs/engine-findings.md, finding 11): a socket
-- that is connected knows who is at its other end, and one that was
-- refused does not. By the time its message is handled the engine can
-- have let go of the refused one, and peerAddress then answers with a
-- sentence, so the list of open sockets is asked first. peerAddress is a
-- function of the desktop: on Android and iOS it is empty whoever is
-- there (and LiveCode 9.6.3's Android engine stops the app), so there the
-- first write finds out.
private function __mqttNobodyThere pSocket
   if pSocket is not among the lines of the openSockets then return "nothing accepted the connection there, or it ended at once"
   if the environment is "mobile" then return empty
   if peerAddress(pSocket) is empty then return "nothing accepted the connection there"
   return empty
end __mqttNobodyThere

-- The client's first bytes: the WebSocket request, or CONNECT. On a TLS
-- socket this write is what runs the handshake, and the read is armed only
-- when it has gone out (mqttOnSocketWritten).
private command __mqttFirstBytes pId
   local tSaved, tSwapped
   put false into tSwapped
   if sMqttC[pId]["secure"] and sMqttC[pId]["caFile"] is not empty then
      -- ENGINE (finding 4): the sslCertificates is read once for a socket,
      -- when its TLS context is made, and that happens inside the first
      -- write. So the property holds this client's authority for the
      -- length of that one call and is then what it was before: no other
      -- connection of the app is touched.
      put the sslCertificates into tSaved
      set the sslCertificates to sMqttC[pId]["caFile"]
      put true into tSwapped
   end if
   put true into sMqttC[pId]["first"]
   -- Whatever happens in the write, the property is put back: left as it
   -- is, every other TLS connection of the app would trust this client's
   -- authority and no other.
   try
      if sMqttC[pId]["ws"] then
         __mqttWsRequest pId
      else
         __mqttSendConnect pId
      end if
   finally
      if tSwapped then set the sslCertificates to tSaved
   end try
end __mqttFirstBytes

private command __mqttSendConnect pId
   local tPacket, tKey
   put "connect" into tPacket["type"]
   repeat for each item tKey in "clientId,keepAlive,cleanSession,username,password,willTopic,willData,willQos,willRetain"
      put sMqttC[pId][tKey] into tPacket[tKey]
   end repeat
   __mqttSendPacket pId, tPacket
end __mqttSendConnect

-- Hands bytes to the socket as they are. Every write has a message, so
-- nothing here waits, and the count of writes not yet reported is what
-- tells a full pipe from an empty one.
private command __mqttWrite pId, pBytes
   local tSock, tErr, tInterval
   put sMqttC[pId]["socket"] into tSock
   if tSock is empty then exit __mqttWrite
   put the milliseconds into sMqttC[pId]["lastOut"]
   if tSock begins with "web:" then
      __mqttWebSend pId, pBytes
      exit __mqttWrite
   end if
   add 1 to sMqttC[pId]["writes"]
   put the socketTimeoutInterval into tInterval
   set the socketTimeoutInterval to kMqttNoLimit
   try
      write pBytes to socket tSock with message "mqttOnSocketWritten"
      put the result into tErr
   finally
      set the socketTimeoutInterval to tInterval
   end try
   if tErr is not empty and __mqttOn(pId, tSock) then
      if sMqttC[pId]["first"] is true then
         -- not one byte went out (finding 11): there was no connection
         __mqttDown pId, "could not connect to" && sMqttC[pId]["host"] & ":" & sMqttC[pId]["port"] && "(" & tErr & ")"
      else
         __mqttDown pId, "could not send to the broker:" && tErr
      end if
   end if
end __mqttWrite

-- Asks the engine for whatever the socket brings next. Every read has a
-- message, so nothing here waits.
--
-- ENGINE (docs/engine-findings.md, finding 14): the engine gives a read or
-- a write the socketTimeoutInterval of the moment it was asked for (10
-- seconds, unless somebody set it), and sends socketTimeout each time it
-- has waited that long. On Windows, without a window (-ui), an engine
-- before OXT-Beyond 0.2.10 can stop for ever at that moment, in the middle
-- of a wait. A broker with nothing to say is no fault, and mqttxt keeps
-- time itself, so what mqttxt asks for has a limit that does not come. The
-- property is the whole app's: it is put back at once.
private command __mqttRead pSocket
   local tInterval
   put the socketTimeoutInterval into tInterval
   set the socketTimeoutInterval to kMqttNoLimit
   try
      read from socket pSocket with message "mqttOnSocketData"
   finally
      set the socketTimeoutInterval to tInterval
   end try
end __mqttRead

-- One MQTT packet, as bytes, to the broker: in WebSocket frames where the
-- connection is one. (A web page cuts it up itself, __mqttWebSource.)
private command __mqttSendBytes pId, pBytes
   local tSize, tAt, tFrames
   if not sMqttC[pId]["ws"] or sMqttC[pId]["web"] then
      __mqttWrite pId, pBytes
      exit __mqttSendBytes
   end if
   put the number of bytes of pBytes into tSize
   put 1 into tAt
   repeat while tAt <= tSize
      put __mqttWsFrame(2, byte tAt to (tAt + kMqttFrameBytes - 1) of pBytes) after tFrames
      add kMqttFrameBytes to tAt
   end repeat
   __mqttWrite pId, tFrames
end __mqttSendBytes

private command __mqttSendPacket pId, pPacket
   local tBytes
   put mqttEncode(pPacket) into tBytes
   if tBytes is empty then
      __mqttDown pId, "could not build a" && pPacket["type"] && "packet:" && (char 9 to -1 of sMqttLastError), true
      exit __mqttSendPacket
   end if
   if sMqttLogOn is true then __mqttNote pId, ">", __mqttDescribe(pPacket)
   __mqttSendBytes pId, tBytes
end __mqttSendPacket

-- One line of the log for a packet. A password is never in it, and a user
-- name is not either: some services use it for a token.
private function __mqttDescribe pPacket
   local tText
   put toUpper(pPacket["type"]) into tText
   switch pPacket["type"]
      case "connect"
         put " clientId=" & pPacket["clientId"] & " keepAlive=" & pPacket["keepAlive"] & " cleanSession=" & (pPacket["cleanSession"] is not false) after tText
         if pPacket["username"] is not empty then put " username=(given)" after tText
         if pPacket["password"] is not empty then put " password=(given)" after tText
         if pPacket["willTopic"] is not empty then put " will=" & pPacket["willTopic"] after tText
         break
      case "connack"
         put " code=" & pPacket["code"] & " sessionPresent=" & pPacket["sessionPresent"] after tText
         break
      case "publish"
         put space & pPacket["topic"] & " qos=" & pPacket["qos"] after tText
         if pPacket["id"] is not empty then put " id=" & pPacket["id"] after tText
         if pPacket["retain"] is true then put " retain" after tText
         if pPacket["dup"] is true then put " dup" after tText
         put " (" & the number of bytes of pPacket["data"] && "bytes)" after tText
         if pPacket["badTopic"] is not empty then put " BAD TOPIC" after tText
         break
      case "subscribe"
         put " id=" & pPacket["id"] && pPacket["filters"][1]["filter"] & " qos=" & pPacket["filters"][1]["qos"] after tText
         break
      case "unsubscribe"
         put " id=" & pPacket["id"] && pPacket["filters"][1]["filter"] after tText
         break
      case "suback"
         put " id=" & pPacket["id"] & " codes=" & pPacket["codes"] after tText
         break
      case "puback"
      case "pubrec"
      case "pubrel"
      case "pubcomp"
      case "unsuback"
         put " id=" & pPacket["id"] after tText
         break
   end switch
   return tText
end __mqttDescribe

-- The engine sends this message when a write mqttxt made has gone out.
-- Not for anybody to call (NOT_API, as above).
on mqttOnSocketWritten pSocket
   local tId
   put sMqttSock[pSocket] into tId
   if tId is empty then exit mqttOnSocketWritten
   if not __mqttOn(tId, pSocket) then exit mqttOnSocketWritten
   if sMqttC[tId]["writes"] > 0 then subtract 1 from sMqttC[tId]["writes"]
   if sMqttC[tId]["q0Left"] > 0 then subtract 1 from sMqttC[tId]["q0Left"]
   if sMqttC[tId]["pingBehind"] > 0 then
      -- A ping is still in the engine's queue, behind this write or as
      -- it: the time the broker has to answer starts when the ping has
      -- gone out, or a large message ahead of it would be taken for a
      -- dead broker. Once it is out, only what comes IN counts: a line
      -- that has died still takes what is sent for a long while.
      subtract 1 from sMqttC[tId]["pingBehind"]
      if sMqttC[tId]["pingDue"] > 0 then put the milliseconds + sMqttC[tId]["pingTimeout"] into sMqttC[tId]["pingDue"]
   end if
   if sMqttC[tId]["first"] then
      put false into sMqttC[tId]["first"]
      put 0 into sMqttC[tId]["holdAt"]
      if sMqttC[tId]["state"] is "securing" then
         put 0 into sMqttC[tId]["held"]
         -- (a broker that needed it needs it the next time as well)
         if sMqttC[tId]["patient"] then put kMqttHeldTries into sMqttC[tId]["held"]
         __mqttNote tId, "--", "TLS started"
         if sMqttC[tId]["ws"] then
            put "upgrading" into sMqttC[tId]["state"]
         else
            put "handshaking" into sMqttC[tId]["state"]
         end if
      end if
      -- The handshake is over (the write could not have gone out before
      -- it), so a read is safe now, and from here one is always waiting.
      __mqttRead pSocket
      exit mqttOnSocketWritten
   end if
   -- A client that is closing is NOT ended here, when its goodbye has
   -- gone out: see __mqttGoodbye.
   if sMqttC[tId]["state"] is "connected" then
      __mqttPump tId
      if sMqttC[tId] is an array and sMqttC[tId]["leaving"] then __mqttLeave tId
   end if
end mqttOnSocketWritten

-- The engine sends this message when a read mqttxt asked for completes.
-- Not for anybody to call (NOT_API, as above).
on mqttOnSocketData pSocket, pData
   local tId, tErr
   put sMqttSock[pSocket] into tId
   if tId is empty then exit mqttOnSocketData
   if not __mqttOn(tId, pSocket) then exit mqttOnSocketData
   try
      __mqttFeed tId, pData
   catch tErr
      -- A fault of the library's own. Say so and start the connection
      -- again, rather than leave it open and deaf.
      if __mqttOn(tId, pSocket) then __mqttDown tId, "internal error while reading (" & line 1 of tErr & ")"
   end try
   if __mqttOn(tId, pSocket) and pSocket is among the lines of the openSockets then
      __mqttRead pSocket
   end if
end mqttOnSocketData

-- What arrived, whatever carried it.
private command __mqttFeed pId, pData
   __mqttWatch
   put the milliseconds into sMqttC[pId]["lastIn"]
   if sMqttC[pId]["pingDue"] > 0 then put the milliseconds + sMqttC[pId]["pingTimeout"] into sMqttC[pId]["pingDue"]
   if pData is empty then exit __mqttFeed
   -- after DISCONNECT a client sends nothing more, so nothing that still
   -- arrives is answered or handed over; it is read to keep the line clear
   if sMqttC[pId]["state"] is "closing" then exit __mqttFeed
   if sMqttC[pId]["ws"] and not sMqttC[pId]["web"] then
      if sMqttC[pId]["state"] is "upgrading" then
         __mqttWsAnswer pId, pData
      else
         __mqttWsIn pId, pData
      end if
   else
      __mqttBytesIn pId, pData
   end if
end __mqttFeed

-- Closes the client's socket, if it has one, and forgets it.
private command __mqttCloseSocket pId
   local tSock
   put sMqttC[pId]["socket"] into tSock
   if tSock is empty then exit __mqttCloseSocket
   put empty into sMqttC[pId]["socket"]
   put the milliseconds + kMqttSettleMs into sMqttSettledAt
   put sMqttRound into sMqttClosedIn
   -- A QoS 0 message that was still being written: nobody can say now
   -- whether it arrived, and it is not sent again (at most once).
   if sMqttC[pId]["q0Left"] > 0 then add 1 to sMqttC[pId]["cut"]
   put 0 into sMqttC[pId]["q0Left"]
   delete variable sMqttSock[tSock]
   if tSock begins with "web:" then
      get __mqttWebCall("window.oxtMqttWeb.close(" & (char 5 to -1 of tSock) & ")")
   else if tSock is among the lines of the openSockets then
      close socket tSock
   end if
end __mqttCloseSocket

--------------------------------------------------------------------------
-- When a connection ends
--------------------------------------------------------------------------

-- The connection, or the try at one, has failed. pFatal: trying again
-- cannot help.
--
-- The socket is closed here and the next one is NEVER opened here: see
-- __mqttOpenSoon.
private command __mqttDown pId, pReason, pFatal
   local tWas, tText, tKey, tWait, tNow
   if sMqttC[pId] is not an array then exit __mqttDown
   put sMqttC[pId]["state"] into tWas
   if tWas is "closed" or tWas is "waiting" then exit __mqttDown
   put the milliseconds into tNow
   __mqttCloseSocket pId
   put 0 into sMqttC[pId]["pingDue"]
   put 0 into sMqttC[pId]["holdAt"]
   put 0 into sMqttC[pId]["goneAt"]
   if tWas is "closing" then
      -- it was being closed anyway
      __mqttFinish pId, empty
      exit __mqttDown
   end if
   if tWas is "connecting" and sMqttC[pId]["quick"] is not true and pFatal is not true then
      -- ENGINE (finding 5): one more try, unannounced, for what
      -- __mqttOpenSoon cannot know of: a socket that something else in the
      -- app closed just now. A broker that is really not there costs one
      -- more refusal.
      put true into sMqttC[pId]["quick"]
      __mqttNote pId, "--", pReason & "; once more"
      __mqttOpenSoon pId
      exit __mqttDown
   end if
   put "mqttxt:" && pReason into tText
   put tText into sMqttC[pId]["lastError"]
   __mqttNote pId, "--", pReason
   -- What was asked of the broker and not answered is asked again when the
   -- connection is back.
   put empty into sMqttC[pId]["pend"]
   if sMqttC[pId]["subs"] is an array then
      repeat for each key tKey in sMqttC[pId]["subs"]
         if sMqttC[pId]["subs"][tKey]["state"] is "sent" then put "new" into sMqttC[pId]["subs"][tKey]["state"]
      end repeat
   end if
   if sMqttC[pId]["unsubs"] is an array then
      repeat for each key tKey in sMqttC[pId]["unsubs"]
         put "new" into sMqttC[pId]["unsubs"][tKey]["state"]
      end repeat
   end if
   if tWas is "connected" then
      __mqttEmit pId, "mqttDisconnected", tText
      -- A connection that held is a fresh start for the waits. One that
      -- fell at once keeps backing off: two clients with one clientId
      -- throw each other out for ever otherwise.
      if tNow - sMqttC[pId]["upAt"] >= kMqttStableMs then
         put sMqttC[pId]["reconnectMin"] into sMqttC[pId]["delay"]
      end if
   else
      __mqttEmit pId, "mqttError", tText
   end if
   if sMqttC[pId]["leaving"] then
      -- mqttDisconnect was waiting for the queue to empty, and there is
      -- nothing left to wait for.
      if tWas is not "connected" then __mqttEmit pId, "mqttDisconnected", empty
      delete variable sMqttC[pId]
      exit __mqttDown
   end if
   if pFatal is true or sMqttC[pId]["reconnect"] is not true then
      put "closed" into sMqttC[pId]["state"]
      exit __mqttDown
   end if
   -- Wait, then try again: a little more or less than the delay, so that
   -- a room full of clients does not come back in one instant.
   put round(sMqttC[pId]["delay"] * (79 + random(41)) / 100) into tWait
   put min(sMqttC[pId]["delay"] * 2, sMqttC[pId]["reconnectMax"]) into sMqttC[pId]["delay"]
   put false into sMqttC[pId]["reopen"]
   put tNow + tWait into sMqttC[pId]["retryAt"]
   put "waiting" into sMqttC[pId]["state"]
   __mqttNote pId, "--", "trying again in" && tWait && "ms"
   __mqttArmTick
end __mqttDown

-- The client is done because you asked: its last message is queued, and
-- from here its number names nothing.
private command __mqttFinish pId, pReason
   if sMqttC[pId] is not an array then exit __mqttFinish
   __mqttCloseSocket pId
   __mqttNote pId, "--", "disconnected"
   __mqttEmit pId, "mqttDisconnected", pReason
   delete variable sMqttC[pId]
end __mqttFinish

-- A socket of mqttxt's: by the table, or by its name once the client that
-- opened it has let go of it. Another copy's socket (its tag is another)
-- is not ours, and its message is passed on to that copy.
private function __mqttOurs pSocket
   if sMqttSock[pSocket] is not empty then return true
   return matchText(pSocket, "\|mqttxt" & __mqttCopyTag() & "-[0-9]+$")
end __mqttOurs

-- Six hexadecimal digits, made up once for this copy of the library.
private function __mqttCopyTag
   if sMqttCopy is empty then put toLower(format("%06x", random(16777215))) into sMqttCopy
   return sMqttCopy
end __mqttCopyTag

-- The engine's socket messages, for mqttxt's sockets only. Each wrapper
-- asks the named function, which answers true when the socket was one of
-- mqttxt's; every other socket's message is passed on, so a stack with
-- sockets of its own still gets its messages.

/**
Summary: Handles the close of an mqttxt socket.

pSocket: The socket that closed.

Returns: true when the socket was one of mqttxt's, otherwise false.

Example:
-- in a socketClosed handler of your own, before anything else
if mqttSocketClosed(pSocket) then return empty
-- from here on it is a socket of yours

Description:
mqttxt handles the engine's socketClosed message for its own sockets and
passes every other socket's on. A stack that carries mqttxt inside a script
that has a socketClosed handler of its own calls this function there and
goes on only when it returns false.

References: mqttSocketError (function), mqttSocketTimeout (function)
*/
function mqttSocketClosed pSocket
   local tId, tHost
   if not __mqttOurs(pSocket) then return false
   put sMqttSock[pSocket] into tId
   if tId is empty then return true
   if not __mqttOn(tId, pSocket) then return true
   put sMqttC[tId]["host"] into tHost
   switch sMqttC[tId]["state"]
      case "securing"
         -- ENGINE (finding 3): a certificate that was refused can end the
         -- socket as a plain close, with the reason a moment behind it as
         -- socketError. The housekeeping waits that moment out.
         if sMqttC[tId]["goneAt"] is 0 then put the milliseconds + kMqttGraceMs into sMqttC[tId]["goneAt"]
         break
      case "connecting"
         __mqttDown tId, "could not connect to" && tHost & ":" & sMqttC[tId]["port"] && "(the connection closed)"
         break
      case "upgrading"
      case "handshaking"
         if sMqttC[tId]["first"] is true then
            -- not one byte went out (finding 11): there was no connection
            __mqttDown tId, "could not connect to" && tHost & ":" & sMqttC[tId]["port"] && "(the connection ended before anything was sent)"
         else
            __mqttDown tId, tHost && __mqttHungUp(tId)
         end if
         break
      default
         __mqttDown tId, "the broker closed the connection"
   end switch
   return true
end mqttSocketClosed

-- What the other side did that ended a connection before its first answer.
private function __mqttHungUp pId
   if sMqttC[pId]["state"] is "securing" then
      return "closed the connection while TLS was starting"
   else if sMqttC[pId]["state"] is "upgrading" then
      return "closed the connection instead of answering the WebSocket request"
   end if
   return "closed the connection instead of accepting it"
end __mqttHungUp

on socketClosed pSocket
   if mqttSocketClosed(pSocket) then exit socketClosed
   pass socketClosed
end socketClosed

/**
Summary: Handles an error on an mqttxt socket.

pSocket: The socket.

pError: The engine's error text.

Returns: true when the socket was one of mqttxt's, otherwise false.

Example:
-- in a socketError handler of your own, before anything else
if mqttSocketError(pSocket, pError) then return empty
-- from here on it is a socket of yours

Description:
mqttxt handles the engine's socketError message for its own sockets and
passes every other socket's on. A stack that carries mqttxt inside a script
that has a socketError handler of its own calls this function there and
goes on only when it returns false.

References: mqttSocketClosed (function), mqttSocketTimeout (function)
*/
function mqttSocketError pSocket, pError
   local tId, tHost, tText, tFatal, tKind, tWhy
   if not __mqttOurs(pSocket) then return false
   put sMqttSock[pSocket] into tId
   if tId is empty then return true
   if not __mqttOn(tId, pSocket) then return true
   put sMqttC[tId]["host"] into tHost
   put false into tFatal
   put __mqttWhy(pError, tKind) into tWhy
   -- (the app was busy, and this has come before the housekeeping)
   if the milliseconds - sMqttTickAt >= kMqttBusyMs then __mqttMoreTime tId, the milliseconds
   switch sMqttC[tId]["state"]
      case "connecting"
         put "could not connect to" && tHost & ":" & sMqttC[tId]["port"] && "(" & tWhy & ")" into tText
         break
      case "securing"
         if tKind is "authority" then
            -- the caFile could not be read: nothing stale about that
            put "TLS with" && tHost && "could not start (" & tWhy & ")" into tText
            put not sMqttC[tId]["everUp"] into tFatal
         else if tKind is "cut" then
            put tHost && __mqttHungUp(tId) && "(" & tWhy & ";" && kMqttTlsEnds & ")" into tText
         else if tKind is empty then
            put "TLS with" && tHost && "failed (" & tWhy & ")" into tText
         else if sMqttC[tId]["verify"] is not true then
            -- ENGINE (docs/engine-findings.md, finding 10): the engine keeps
            -- ONE text about certificates for all its sockets, writes it
            -- even when a connection does not verify, and hands it to
            -- whichever socket fails next. This client does not verify,
            -- so the text is not the reason this connection failed, and
            -- the real reason was lost behind it.
            put "TLS with" && tHost && "failed (the engine gives no reason for a connection made with verify false)" into tText
         else if sMqttC[tId]["certLook"] is not true and the milliseconds < sMqttC[tId]["deadline"] then
            -- ENGINE (finding 10, as above): the text may be an earlier
            -- socket's. Reading it has emptied it, so a second look, at
            -- once and unannounced, gets this broker's own answer: only
            -- that one is believed.
            put true into sMqttC[tId]["certLook"]
            __mqttNote tId, "--", "a certificate was refused (" & tWhy & "); looking once more"
            __mqttCloseSocket tId
            __mqttOpenSoon tId
            return true
         else
            -- A certificate that is refused before the client has ever
            -- been connected is a setting to put right, not a moment to
            -- wait out.
            if tKind is "name" then
               put "the certificate of" && tHost && "is not for that host name" into tText
            else
               put "the certificate of" && tHost && "was refused (" & tWhy & ")" into tText
            end if
            put not sMqttC[tId]["everUp"] into tFatal
         end if
         break
      default
         if tKind is "cut" and sMqttC[tId]["state"] is among the items of "upgrading,handshaking" then
            -- ENGINE (docs/engine-findings.md, finding 13): the other side
            -- ended the connection before its first answer, and a Windows
            -- engine with a window gives that as an error's number and not
            -- as a close. What it means is the same, a wrong port as often
            -- as not, so the same is said (mqttSocketClosed).
            put tHost && __mqttHungUp(tId) && "(" & tWhy & ")" into tText
         else if tKind is "name" or tKind is "chain" then
            -- finding 10 again: a text about a certificate, long after
            -- the certificate was accepted, is not about this failure
            put "the connection to" && tHost && "failed" into tText
         else
            put "the connection to" && tHost && "failed (" & tWhy & ")" into tText
         end if
   end switch
   __mqttDown tId, tText, tFatal
   return true
end mqttSocketError

-- What the engine said about a socket, as one line, and what kind of
-- thing it is about: "name" (the certificate is for another host), "chain"
-- (the certificate is not trusted), "authority" (the caFile could not be
-- read), "cut" (the other side ended the connection), or empty for
-- anything else.
private function __mqttWhy pError, @rKind
   local tReason, tIssuer, tSubject, tText
   put empty into rKind
   if pError contains "application verification" then
      put "name" into rKind
      return "the certificate is for another host name"
   end if
   if pError contains "Error loading CA" or pError contains "Error loading default CAs" then
      put "authority" into rKind
   else if pError contains "Error with certificate" then
      put "chain" into rKind
      -- "-Error with certificate at depth: 0 / issuer = ... / subject =
      -- ... / err 20:unable to get local issuer certificate"
      if matchText(pError, "err [0-9]+:([^\r\n]+)", tReason) then
         put word 1 to -1 of tReason into tText
         if matchText(pError, "subject +=([^\r\n]+)", tSubject) then put "; certificate of" && word 1 to -1 of tSubject after tText
         if matchText(pError, "issuer +=([^\r\n]+)", tIssuer) then put ", issued by" && word 1 to -1 of tIssuer after tText
         return tText
      end if
   else if pError contains "certificate" then
      put "chain" into rKind
   end if
   put __mqttOneLine(pError) into tText
   -- "Error 111 reading socket": the system's number, said in words
   if matchText(tText, "^Error ([0-9]+) ", tReason) then
      put __mqttErrnoMeans(tReason) into tReason
      if tReason is not empty then put ":" && tReason after tText
      if tReason is among the items of "the connection was reset,the connection was aborted,the other side had closed the connection" then put "cut" into rKind
   end if
   return tText
end __mqttWhy

-- A text as one line: an error's text always is.
private function __mqttOneLine pText
   replace crlf with space in pText
   replace return with space in pText
   replace numToCodepoint(13) with space in pText
   replace tab with space in pText
   repeat while pText contains "  "
      replace "  " with space in pText
   end repeat
   return word 1 to -1 of pText
end __mqttOneLine

-- What a system error number of a socket means. The numbers are each
-- system's own: Linux and Android, then macOS and iOS, then Windows.
-- Only the number itself is explained (wholeMatches): a Windows engine
-- says "Error 0 on socket" of a write that failed, and a 0 is part of
-- other numbers on every system.
private function __mqttErrnoMeans pNumber
   local tSet, tAt
   if the platform is "Win32" then
      put "10061,10060,10065,10051,10054,10053,10058" into tSet
   else if the platform is "MacOS" or the platform is "iphone" then
      put "61,60,65,51,54,53,32" into tSet
   else
      put "111,110,113,101,104,103,32" into tSet
   end if
   set the wholeMatches to true
   put itemOffset(pNumber, tSet) into tAt
   if tAt is 0 then return empty
   return item tAt of "the connection was refused,the connection timed out,no route to the host,the network is unreachable,the connection was reset,the connection was aborted,the other side had closed the connection"
end __mqttErrnoMeans

on socketError pSocket, pError
   if mqttSocketError(pSocket, pError) then exit socketError
   pass socketError
end socketError

/**
Summary: Handles the engine's timeout message for an mqttxt socket.

pSocket: The socket.

Returns: true when the socket was one of mqttxt's, otherwise false.

Example:
-- in a socketTimeout handler of your own, before anything else
if mqttSocketTimeout(pSocket) then return empty
-- from here on it is a socket of yours

Description:
mqttxt keeps its own deadlines, so for its sockets the engine's
socketTimeout message is only taken away. Every other socket's message is
passed on.

References: mqttSocketClosed (function), mqttSocketError (function)
*/
function mqttSocketTimeout pSocket
   return __mqttOurs(pSocket)
end mqttSocketTimeout

on socketTimeout pSocket
   if mqttSocketTimeout(pSocket) then exit socketTimeout
   pass socketTimeout
end socketTimeout

--------------------------------------------------------------------------
-- Housekeeping: one timer for every client
--------------------------------------------------------------------------

-- Has the housekeeping come round within pWithin milliseconds, or in its
-- usual time when that is empty.
private command __mqttArmTick pWithin
   local tNow
   if pWithin is empty then put kMqttTickMs into pWithin
   if the platform is "HTML5" then put min(pWithin, kMqttWebTickMs) into pWithin
   put the milliseconds into tNow
   if sMqttTickMsg is not empty then
      if sMqttTickAt <= tNow + pWithin and __mqttToCome(sMqttTickMsg) then exit __mqttArmTick
      cancel sMqttTickMsg
   end if
   send "mqttOnTick" to me in pWithin milliseconds
   put the result into sMqttTickMsg
   put tNow + pWithin into sMqttTickAt
end __mqttArmTick

-- True while a message that mqttxt sent itself is still to come. An app
-- can have cancelled it: going through the pendingMessages and cancelling
-- each is a common way to stop one's own timers, and stops every
-- library's with them.
private function __mqttToCome pMessageId
   if pMessageId is empty then return false
   return ((return & the pendingMessages) contains (return & pMessageId & comma))
end __mqttToCome

-- Starts the clock again when an app has cancelled it: called when
-- something has come in or is to go out, which can be thousands of times a
-- second, so it does not look each time.
private command __mqttWatch
   local tNow
   put the milliseconds into tNow
   if abs(tNow - sMqttWatchedAt) < kMqttWatchMs then exit __mqttWatch
   put tNow into sMqttWatchedAt
   __mqttArmTick
end __mqttWatch

-- mqttxt sends itself this message a few times a second while it has a
-- client that is not closed: it opens sockets, ends tries that take too
-- long, keeps connections alive, and connects again after a wait. Not for
-- anybody to call (tools/build-api-docs.py, NOT_API).
on mqttOnTick
   local tId, tNow, tLate, tBusy, tErr
   put empty into sMqttTickMsg
   if sMqttC is not an array then exit mqttOnTick
   put the milliseconds into tNow
   put tNow - sMqttTickAt into tLate
   add 1 to sMqttRound
   -- Armed before anything else, so that nothing below can stop the clock.
   __mqttArmTick
   -- (the messages for your handlers can have been cancelled too)
   if sMqttEvHead < sMqttEvTail and not __mqttToCome(sMqttDeliverMsg) then
      put empty into sMqttDeliverMsg
      __mqttArmDeliver
   end if
   if the platform is "HTML5" then
      __mqttWebPoll
      put the milliseconds into tNow
   end if
   put false into tBusy
   repeat for each key tId in sMqttC
      if sMqttC[tId] is not an array then next repeat
      try
         if tLate >= kMqttBusyMs then __mqttMoreTime tId, tNow
         __mqttTickOne tId, tNow
      catch tErr
         if sMqttC[tId] is an array then __mqttDown tId, "internal error in the housekeeping (" & line 1 of tErr & ")"
      end try
      if sMqttC[tId] is an array and sMqttC[tId]["state"] is not "closed" then put true into tBusy
   end repeat
   if not tBusy and sMqttTickMsg is not empty then
      cancel sMqttTickMsg
      put empty into sMqttTickMsg
   end if
end mqttOnTick

-- A round that comes late has found the app busy, and while a handler runs
-- the engine looks at no socket: what the broker said in that time is still
-- to be read. So a time limit that ran out in it says nothing about the
-- broker, and starts again. Once for each try, each ping, each wait of
-- mqttDisconnect's and each goodbye: a clock that is always late, as a
-- hidden browser tab's is, must not keep a dead connection for ever.
private command __mqttMoreTime pId, pNow
   local tLimits, tLimit, tKey, tMs
   if sMqttC[pId]["moreTime"] is true then exit __mqttMoreTime
   switch sMqttC[pId]["state"]
      case "closed"
         exit __mqttMoreTime
      case "connected"
         put "pingDue," & sMqttC[pId]["pingTimeout"] into tLimits
         put return & "leaveAt," & sMqttC[pId]["leaveMs"] after tLimits
         break
      case "closing"
         put "closeAt," & kMqttCloseMs into tLimits
         break
      case "waiting"
         -- (a client that waits to try again has no limit; one that is
         -- about to open another socket for the same try has)
         if sMqttC[pId]["reopen"] is not true then exit __mqttMoreTime
      default
         put "deadline," & sMqttC[pId]["timeout"] into tLimits
         put return & "holdAt," & (sMqttC[pId]["timeout"] div kMqttHoldTries) after tLimits
         put return & "goneAt," & kMqttGraceMs after tLimits
   end switch
   repeat for each line tLimit in tLimits
      put item 1 of tLimit into tKey
      put item 2 of tLimit into tMs
      -- (0, or empty, is no limit at the moment)
      if sMqttC[pId][tKey] > 0 and pNow >= sMqttC[pId][tKey] then
         put pNow + tMs into sMqttC[pId][tKey]
         put true into sMqttC[pId]["moreTime"]
         __mqttNote pId, "--", "the app was busy when a time limit ran out;" && tMs && "ms more"
      end if
   end repeat
end __mqttMoreTime

private command __mqttTickOne pId, pNow
   local tAlive, tWhat, tFrom
   switch sMqttC[pId]["state"]
      case "waiting"
         put sMqttC[pId]["retryAt"] into tFrom
         if sMqttC[pId]["reopen"] is true and sMqttRound < sMqttC[pId]["askedIn"] + kMqttSettleRounds then
            -- a whole round, and the time, since the socket was asked for
            -- and since mqttxt closed one (__mqttOpenSoon)
            put max(tFrom, sMqttSettledAt) into tFrom
            if sMqttRound < max(sMqttC[pId]["askedIn"], sMqttClosedIn) + 2 then put max(tFrom, pNow + kMqttSettleMs div 2) into tFrom
         end if
         if pNow < tFrom then
            -- (the round that is armed already comes soon enough for more)
            if tFrom - pNow < kMqttTickMs then
               __mqttArmTick tFrom - pNow
            end if
         else if sMqttC[pId]["reopen"] is true then
            put false into sMqttC[pId]["reopen"]
            __mqttOpen pId
         else
            __mqttBegin pId
         end if
         break
      case "securing"
         if sMqttC[pId]["goneAt"] > 0 and pNow >= sMqttC[pId]["goneAt"] then
            __mqttDown pId, sMqttC[pId]["host"] && __mqttHungUp(pId) && "(" & kMqttTlsEnds & ")"
            break
         end if
         if sMqttC[pId]["holdAt"] > 0 and pNow >= sMqttC[pId]["holdAt"] and sMqttC[pId]["holdTry"] < kMqttHoldTries and pNow < sMqttC[pId]["deadline"] then
            -- ENGINE (finding 6): the first TLS write has not gone out.
            -- Engines before OXT-Beyond 0.2.8 hold it back for good when
            -- the broker's session tickets were read first; the same try
            -- goes on with a new socket.
            add 1 to sMqttC[pId]["holdTry"]
            __mqttNote pId, "--", "the first TLS write has not gone out; opening the connection again"
            __mqttCloseSocket pId
            __mqttOpenSoon pId
            break
         end if
      case "connecting"
      case "upgrading"
      case "handshaking"
         if pNow >= sMqttC[pId]["deadline"] then
            switch sMqttC[pId]["state"]
               case "connecting"
                  put "connecting" into tWhat
                  break
               case "securing"
                  add 1 to sMqttC[pId]["held"]
                  put "starting TLS (an engine older than OXT-Beyond 0.2.8 can hold the first TLS write back, and a port that does not speak TLS ends this way too)" into tWhat
                  break
               case "upgrading"
                  put "waiting for its answer to the WebSocket request" into tWhat
                  break
               default
                  put "waiting for it to accept the connection" into tWhat
            end switch
            -- no second try for this one: the time is up
            put true into sMqttC[pId]["quick"]
            __mqttDown pId, "no answer from" && sMqttC[pId]["host"] && "while" && tWhat
         end if
         break
      case "connected"
         if sMqttC[pId]["leaving"] then
            __mqttLeave pId, (pNow >= sMqttC[pId]["leaveAt"])
            if sMqttC[pId] is not an array or sMqttC[pId]["state"] is not "connected" then break
         end if
         if sMqttC[pId]["keepAlive"] > 0 then
            put sMqttC[pId]["keepAlive"] * 1000 into tAlive
            if sMqttC[pId]["pingDue"] > 0 then
               if pNow >= sMqttC[pId]["pingDue"] then
                  __mqttDown pId, "the broker stopped answering (nothing came back for" && sMqttC[pId]["pingTimeout"] && "ms after a ping)"
               end if
            else if pNow - sMqttC[pId]["lastOut"] >= (tAlive * 3) div 4 or pNow - sMqttC[pId]["lastIn"] >= tAlive then
               -- Before the keep-alive time runs out with nothing sent, and
               -- when nothing has come in for that long: a connection that
               -- only receives must find out that it is dead too.
               put pNow + sMqttC[pId]["pingTimeout"] into sMqttC[pId]["pingDue"]
               put false into sMqttC[pId]["moreTime"]
               __mqttSendPacket pId, __mqttBare("pingreq")
               -- how many writes the engine has to report before the ping
               -- is out (mqttOnSocketWritten counts them down)
               if sMqttC[pId] is an array then put sMqttC[pId]["writes"] into sMqttC[pId]["pingBehind"]
            end if
         end if
         break
      case "closing"
         if pNow >= sMqttC[pId]["closeAt"] then __mqttFinish pId, empty
         break
   end switch
end __mqttTickOne

private function __mqttBare pKind
   local tPacket
   put pKind into tPacket["type"]
   return tPacket
end __mqttBare

--------------------------------------------------------------------------
-- The messages your handlers get
--------------------------------------------------------------------------

-- Queues a message for the client's object. Nothing is sent from here:
-- mqttOnDeliver sends it from the engine's own loop, so no handler of
-- yours ever runs inside a socket message.
private command __mqttEmit pId, pMessage, pA, pB, pC
   if sMqttC[pId] is not an array then exit __mqttEmit
   -- mqttDisconnectAll promised that nothing more is sent
   if sMqttC[pId]["quiet"] is true then exit __mqttEmit
   if sMqttEvTail is empty then
      put 0 into sMqttEvTail
      put 0 into sMqttEvHead
   end if
   add 1 to sMqttEvTail
   put sMqttC[pId]["target"] into sMqttEvents[sMqttEvTail]["to"]
   put pMessage into sMqttEvents[sMqttEvTail]["message"]
   put pId into sMqttEvents[sMqttEvTail]["client"]
   put pA into sMqttEvents[sMqttEvTail]["a"]
   put pB into sMqttEvents[sMqttEvTail]["b"]
   put pC into sMqttEvents[sMqttEvTail]["c"]
   __mqttArmDeliver
end __mqttEmit

private command __mqttArmDeliver
   if sMqttDeliverMsg is not empty then exit __mqttArmDeliver
   send "mqttOnDeliver" to me in 0 milliseconds
   put the result into sMqttDeliverMsg
end __mqttArmDeliver

-- mqttxt sends itself this message when it has something to tell an app:
-- mqttConnected, mqttMessage and the others are sent from here, in the
-- order they happened. Not for anybody to call (NOT_API, as above).
on mqttOnDeliver
   local tCount, tEvent, tWho
   put empty into sMqttDeliverMsg
   if sMqttEvTail is empty then exit mqttOnDeliver
   put 0 into tCount
   repeat while sMqttEvHead < sMqttEvTail
      add 1 to tCount
      if tCount > kMqttDeliverBatch then exit repeat
      add 1 to sMqttEvHead
      put sMqttEvents[sMqttEvHead] into tEvent
      delete variable sMqttEvents[sMqttEvHead]
      -- Armed BEFORE the handler runs: an error in it ends this pass, and
      -- the messages behind it must still arrive.
      if sMqttEvHead < sMqttEvTail then __mqttArmDeliver
      put tEvent["to"] into tWho
      if exists(tWho) then
         dispatch tEvent["message"] to tWho with tEvent["client"], tEvent["a"], tEvent["b"], tEvent["c"]
         if it is "unhandled" and sMqttLogOn is true then
            __mqttNote tEvent["client"], "--", "nothing handled" && tEvent["message"]
         end if
      else
         __mqttNote tEvent["client"], "--", "the object for" && tEvent["message"] && "is gone"
      end if
   end repeat
   if sMqttEvHead >= sMqttEvTail then
      put 0 into sMqttEvHead
      put 0 into sMqttEvTail
      put empty into sMqttEvents
      if sMqttDeliverMsg is not empty then
         cancel sMqttDeliverMsg
         put empty into sMqttDeliverMsg
      end if
   else if not __mqttToCome(sMqttDeliverMsg) then
      -- one of those handlers has cancelled it
      put empty into sMqttDeliverMsg
      __mqttArmDeliver
   end if
   -- ... or the clock, and in a web page nothing comes in without it
   if sMqttTickMsg is not empty then __mqttArmTick
end mqttOnDeliver

--------------------------------------------------------------------------
-- What the broker sends
--------------------------------------------------------------------------

-- MQTT bytes, in the order they came: every whole packet is handled, and
-- what is left waits for the rest of its packet.
--
-- The buffer is always joined into a local and walked with a position.
-- Bytes are never deleted from the front of it: that copies what remains
-- each time, which for a burst of small packets was seventy times slower
-- in the probes (docs/engine-findings.md, finding 8).
private command __mqttBytesIn pId, pData
   local tBuf, tHave, tPos, tSize, tHow, tPacket, tSock, tLimit
   put sMqttC[pId]["socket"] into tSock
   if sMqttC[pId]["buf"] is empty then
      put pData into tBuf
   else
      put sMqttC[pId]["buf"] & pData into tBuf
      put empty into sMqttC[pId]["buf"]
   end if
   put the number of bytes of tBuf into tHave
   put sMqttC[pId]["maxPacket"] into tLimit
   put 1 into tPos
   if sMqttC[pId]["state"] is "handshaking" and byteToNum(byte 1 of tBuf) is not 32 then
      -- A broker's first byte is CONNACK's. Anything else is a web server,
      -- a TLS port or some other service, and waiting for the rest of a
      -- "packet" its bytes seem to announce would only end in a timeout.
      __mqttDown pId, sMqttC[pId]["host"] && "answered with something that is not MQTT (is that the broker's port, and the right kind of address?)"
      exit __mqttBytesIn
   end if
   repeat while tPos <= tHave
      put __mqttMeasure(tBuf, tPos, tHave, tSize) into tHow
      if tHow is "bad" then
         __mqttDown pId, "the broker sent a packet whose length is not a length"
         exit __mqttBytesIn
      end if
      if tSize > tLimit then
         __mqttDown pId, "the broker sent a packet of" && tSize && "bytes, over the limit of" && tLimit && "(the maxPacket option)"
         exit __mqttBytesIn
      end if
      if tHow is "more" then exit repeat
      put mqttDecode(byte tPos to (tPos + tSize - 1) of tBuf) into tPacket
      add tSize to tPos
      __mqttPacketIn pId, tPacket
      -- the packet may have ended the connection, or the client
      if not __mqttOn(pId, tSock) then exit __mqttBytesIn
   end repeat
   if tPos <= tHave then
      if tPos is 1 then
         put tBuf into sMqttC[pId]["buf"]
      else
         put byte tPos to tHave of tBuf into sMqttC[pId]["buf"]
      end if
   end if
end __mqttBytesIn

private command __mqttPacketIn pId, pPacket
   local tId, tKey, tCode, tText
   if pPacket["error"] is not empty then
      __mqttDown pId, "the broker sent what is not MQTT 3.1.1:" && (char 9 to -1 of pPacket["error"])
      exit __mqttPacketIn
   end if
   if sMqttLogOn is true then __mqttNote pId, "<", __mqttDescribe(pPacket)
   if sMqttC[pId]["state"] is "handshaking" then
      if pPacket["type"] is not "connack" then
         __mqttDown pId, "the broker answered CONNECT with a" && pPacket["type"] && "packet"
         exit __mqttPacketIn
      end if
      __mqttConnackIn pId, pPacket
      exit __mqttPacketIn
   end if
   put pPacket["id"] into tId
   switch pPacket["type"]
      case "publish"
         __mqttPublishIn pId, pPacket
         break
      case "puback"
         -- Also what a message at QoS 2 gets from a broker that does not do
         -- 2 and takes it as one at 1 (RabbitMQ): it has arrived. To wait
         -- for a PUBREC would be to wait for ever, and a few such messages
         -- would hold up everything behind them.
         if sMqttC[pId]["inflight"][tId] is an array and sMqttC[pId]["inflight"][tId]["phase"] is not "pubrel" then
            __mqttSettle pId, tId
         else
            __mqttNote pId, "--", "an acknowledgement for a message that is not on its way (" & tId & ")"
         end if
         break
      case "pubrec"
         -- The payload is kept until PUBCOMP: if the broker forgets the
         -- session before then, the message is published again.
         if sMqttC[pId]["inflight"][tId] is an array and sMqttC[pId]["inflight"][tId]["qos"] is 2 then
            put "pubrel" into sMqttC[pId]["inflight"][tId]["phase"]
         end if
         -- answered even when unknown, so that the broker can finish
         __mqttSendPacket pId, __mqttAck("pubrel", tId)
         break
      case "pubcomp"
         if sMqttC[pId]["inflight"][tId] is an array and sMqttC[pId]["inflight"][tId]["phase"] is "pubrel" then
            __mqttSettle pId, tId
         else
            __mqttNote pId, "--", "a PUBCOMP for a message that is not on its way (" & tId & ")"
         end if
         break
      case "pubrel"
         delete variable sMqttC[pId]["rx2"][tId]
         __mqttSendPacket pId, __mqttAck("pubcomp", tId)
         break
      case "suback"
         if sMqttC[pId]["pend"][tId] is an array and sMqttC[pId]["pend"][tId]["kind"] is "subscribe" then
            put sMqttC[pId]["pend"][tId]["key"] into tKey
            delete variable sMqttC[pId]["pend"][tId]
            put item 1 of pPacket["codes"] into tCode
            -- Asked twice in a row (another qos, or dropped and taken
            -- again), only the answer to the last question counts.
            if sMqttC[pId]["subs"][tKey] is an array and sMqttC[pId]["subs"][tKey]["state"] is "sent" and sMqttC[pId]["subs"][tKey]["pid"] is tId then
               put sMqttC[pId]["subs"][tKey]["filter"] into tText
               if tCode is 128 then
                  -- kept out of the list: it would be refused at every reconnect
                  __mqttDropSub pId, tKey
                  __mqttEmit pId, "mqttError", "mqttxt: the broker refused the subscription to" && tText
               else
                  put "active" into sMqttC[pId]["subs"][tKey]["state"]
                  put tCode into sMqttC[pId]["subs"][tKey]["granted"]
                  __mqttEmit pId, "mqttSubscribed", tText, tCode
               end if
            end if
         else
            __mqttNote pId, "--", "a SUBACK nobody asked for (" & tId & ")"
         end if
         break
      case "unsuback"
         if sMqttC[pId]["pend"][tId] is an array and sMqttC[pId]["pend"][tId]["kind"] is "unsubscribe" then
            put sMqttC[pId]["pend"][tId]["key"] into tKey
            delete variable sMqttC[pId]["pend"][tId]
            if sMqttC[pId]["unsubs"][tKey] is an array and sMqttC[pId]["unsubs"][tKey]["pid"] is tId then
               put sMqttC[pId]["unsubs"][tKey]["filter"] into tText
               delete variable sMqttC[pId]["unsubs"][tKey]
               __mqttEmit pId, "mqttUnsubscribed", tText
            end if
         else
            __mqttNote pId, "--", "an UNSUBACK nobody asked for (" & tId & ")"
         end if
         break
      case "pingresp"
         put 0 into sMqttC[pId]["pingDue"]
         put 0 into sMqttC[pId]["pingBehind"]
         break
      default
         -- connect, connack again, subscribe, unsubscribe, pingreq and
         -- disconnect are never a broker's to send
         __mqttDown pId, "the broker sent a" && pPacket["type"] && "packet, which a broker never sends"
         exit __mqttPacketIn
   end switch
   if sMqttC[pId] is an array and sMqttC[pId]["leaving"] and sMqttC[pId]["state"] is "connected" then __mqttLeave pId
end __mqttPacketIn

private function __mqttAck pKind, pPacketId
   local tPacket
   put pKind into tPacket["type"]
   put pPacketId into tPacket["id"]
   return tPacket
end __mqttAck

private command __mqttConnackIn pId, pPacket
   local tCode, tText, tSession
   put pPacket["code"] into tCode
   if tCode is not 0 then
      switch tCode
         case 1
            put "it does not speak MQTT 3.1.1" into tText
            break
         case 2
            put "it does not take the clientId" && sMqttC[pId]["clientId"] into tText
            break
         case 3
            put "it is not available now" into tText
            break
         case 4
            put "the user name or password is wrong" into tText
            break
         case 5
            put "this client is not allowed to connect" into tText
            break
         default
            put "code" && tCode into tText
      end switch
      -- 3 can pass; the others are answers to what the client said, and
      -- saying it again gets the same answer (and can get an address
      -- banned for guessing passwords)
      __mqttDown pId, "the broker refused the connection:" && tText, (tCode is not 3)
      exit __mqttConnackIn
   end if
   put (pPacket["sessionPresent"] is true and sMqttC[pId]["cleanSession"] is false) into tSession
   put "connected" into sMqttC[pId]["state"]
   put true into sMqttC[pId]["everUp"]
   put tSession into sMqttC[pId]["sessionPresent"]
   put the milliseconds into sMqttC[pId]["upAt"]
   put sMqttC[pId]["upAt"] into sMqttC[pId]["lastIn"]
   put 0 into sMqttC[pId]["pingDue"]
   put empty into sMqttC[pId]["lastError"]
   add 1 to sMqttC[pId]["connections"]
   __mqttEmit pId, "mqttConnected", tSession
   __mqttResume pId, tSession
   if sMqttC[pId] is an array and sMqttC[pId]["state"] is "connected" then __mqttPump pId
end __mqttConnackIn

-- Picks up where the last connection stopped. With the session still at
-- the broker, what was on its way is sent again as MQTT says: PUBLISH
-- marked as a duplicate, PUBREL as it was. Without it the broker knows
-- nothing of us: every subscription is made again, and every message that
-- was not finished is published again from the start. For a QoS 2
-- message the broker had already taken, that can mean it arrives twice;
-- the other choice is that it may not arrive at all, and a client that
-- needs exactly once across connections keeps its session
-- (cleanSession false).
private command __mqttResume pId, pSession
   local tKey, tList, tLine, tId, tPacket
   if not pSession then
      put empty into sMqttC[pId]["rx2"]
      if sMqttC[pId]["subs"] is an array then
         repeat for each key tKey in sMqttC[pId]["subs"]
            put "new" into sMqttC[pId]["subs"][tKey]["state"]
         end repeat
      end if
      -- nothing is left at the broker to unsubscribe from
      if sMqttC[pId]["unsubs"] is an array then
         repeat for each line tKey in sMqttC[pId]["unsubOrder"]
            if sMqttC[pId]["unsubs"][tKey] is an array then __mqttEmit pId, "mqttUnsubscribed", sMqttC[pId]["unsubs"][tKey]["filter"]
         end repeat
      end if
      put empty into sMqttC[pId]["unsubs"]
      put empty into sMqttC[pId]["unsubOrder"]
   end if
   __mqttPumpControl pId
   if sMqttC[pId] is not an array or sMqttC[pId]["state"] is not "connected" then exit __mqttResume
   if sMqttC[pId]["inflight"] is not an array then exit __mqttResume
   -- in the order they were first sent
   put empty into tList
   repeat for each key tId in sMqttC[pId]["inflight"]
      put sMqttC[pId]["inflight"][tId]["seq"] & comma & tId & return after tList
   end repeat
   sort lines of tList numeric by item 1 of each
   repeat for each line tLine in tList
      put item 2 of tLine into tId
      if pSession and sMqttC[pId]["inflight"][tId]["phase"] is "pubrel" then
         __mqttSendPacket pId, __mqttAck("pubrel", tId)
      else
         put "publish" into sMqttC[pId]["inflight"][tId]["phase"]
         put empty into tPacket
         put "publish" into tPacket["type"]
         put sMqttC[pId]["inflight"][tId]["topic"] into tPacket["topic"]
         put sMqttC[pId]["inflight"][tId]["data"] into tPacket["data"]
         put sMqttC[pId]["inflight"][tId]["qos"] into tPacket["qos"]
         put sMqttC[pId]["inflight"][tId]["retain"] into tPacket["retain"]
         put tId into tPacket["id"]
         put pSession into tPacket["dup"]
         __mqttSendPacket pId, tPacket
      end if
      if sMqttC[pId] is not an array or sMqttC[pId]["state"] is not "connected" then exit __mqttResume
   end repeat
end __mqttResume

-- A message for us. QoS 1 is acknowledged, QoS 2 is noted and received:
-- it is handed over the first time only, however often the broker repeats
-- it before PUBREL.
private command __mqttPublishIn pId, pPacket
   local tQos, tId, tFresh
   put pPacket["qos"] into tQos
   put pPacket["id"] into tId
   put true into tFresh
   if tQos is 2 then
      if sMqttC[pId]["rx2"][tId] is true then
         put false into tFresh
      else
         put true into sMqttC[pId]["rx2"][tId]
      end if
   end if
   if tFresh then
      if pPacket["badTopic"] is not empty then
         -- acknowledged all the same, or the broker would send it for ever
         __mqttEmit pId, "mqttError", "mqttxt: a message was dropped:" && pPacket["badTopic"]
      else
         __mqttHandOver pId, pPacket
      end if
   end if
   if tQos is 1 then
      __mqttSendPacket pId, __mqttAck("puback", tId)
   else if tQos is 2 then
      __mqttSendPacket pId, __mqttAck("pubrec", tId)
   end if
end __mqttPublishIn

-- Queues a received message for every handler that subscribed to it: one
-- call a handler, however many of its filters match. A message no
-- subscription of this client matches (the broker kept a subscription
-- from an earlier run) goes to mqttMessage.
private command __mqttHandOver pId, pPacket
   local tInfo, tText, tKey, tLevels, tCount, tDollar, tHandler, tSeen, tAny
   put pPacket["data"] into tInfo["data"]
   put pPacket["qos"] into tInfo["qos"]
   put (pPacket["retain"] is true) into tInfo["retained"]
   put (pPacket["dup"] is true) into tInfo["duplicate"]
   if not __mqttIsUtf8(pPacket["data"], tText) then put pPacket["data"] into tText
   __mqttLevels pPacket["topic"], tLevels, tCount
   put (codepoint 1 of pPacket["topic"] is "$") into tDollar
   put false into tAny
   repeat for each line tKey in sMqttC[pId]["subOrder"]
      if sMqttC[pId]["subs"][tKey] is not an array then next repeat
      if not __mqttLevelsMatch(sMqttC[pId]["subs"][tKey]["levels"], sMqttC[pId]["subs"][tKey]["count"], tLevels, tCount, tDollar) then next repeat
      put sMqttC[pId]["subs"][tKey]["handler"] into tHandler
      if tSeen[tHandler] is true then next repeat
      put true into tSeen[tHandler]
      put true into tAny
      put sMqttC[pId]["subs"][tKey]["filter"] into tInfo["filter"]
      __mqttEmit pId, tHandler, pPacket["topic"], tText, tInfo
   end repeat
   if not tAny then
      put empty into tInfo["filter"]
      __mqttEmit pId, "mqttMessage", pPacket["topic"], tText, tInfo
   end if
end __mqttHandOver

--------------------------------------------------------------------------
-- Publishing
--------------------------------------------------------------------------

-- A packet identifier nothing is using, or 0 when all 65535 are taken.
private function __mqttFreeId pId
   local tN
   put sMqttC[pId]["lastPid"] into tN
   repeat 65535 times
      add 1 to tN
      if tN > 65535 then put 1 into tN
      if sMqttC[pId]["inflight"][tN] is not an array and sMqttC[pId]["pend"][tN] is not an array then
         put tN into sMqttC[pId]["lastPid"]
         return tN
      end if
   end repeat
   return 0
end __mqttFreeId

-- A message the broker has taken: tell the app, make room for the next.
private command __mqttSettle pId, pPacketId
   __mqttEmit pId, "mqttPublished", sMqttC[pId]["inflight"][pPacketId]["number"]
   delete variable sMqttC[pId]["inflight"][pPacketId]
   subtract 1 from sMqttC[pId]["inflightCount"]
   __mqttPump pId
end __mqttSettle

-- Puts a message in the queue and sends what can be sent. rNumber is the
-- message's number; returns empty, or the refusal.
private function __mqttQueue pClient, pTopic, pBytes, pQos, pRetain, @rNumber
   local tQos, tRetain, tTail, tRoom
   put empty into rNumber
   if pClient is empty or sMqttC[pClient] is not an array then return "mqttxt: no such client:" && pClient
   if sMqttC[pClient]["leaving"] or sMqttC[pClient]["state"] is "closing" then return "mqttxt: the client is disconnecting"
   if sMqttC[pClient]["state"] is "closed" then return "mqttxt:" && __mqttClosedWhy(pClient)
   if not mqttTopicIsValid(pTopic) then return "mqttxt: not a topic to publish to:" && pTopic
   if not __mqttWhole(pQos, 0, 0, 2, tQos) then return "mqttxt: qos is 0, 1 or 2"
   if not __mqttFlag(pRetain, false, tRetain) then return "mqttxt: retain is true or false"
   if the number of bytes of pBytes + the number of bytes of __mqttUtf8(pTopic) + 4 > kMqttMaxRemaining then
      return "mqttxt: the message is over MQTT's limit of 268435455 bytes"
   end if
   -- Room in the queue. While connected one message may always wait, or a
   -- maxQueue of 0 would refuse everything.
   put sMqttC[pClient]["maxQueue"] into tRoom
   if sMqttC[pClient]["state"] is "connected" then put max(1, tRoom) into tRoom
   if sMqttC[pClient]["outTail"] - sMqttC[pClient]["outHead"] >= tRoom then
      if sMqttC[pClient]["state"] is "connected" then
         return "mqttxt:" && tRoom && "messages are waiting to be sent already (the maxQueue option)"
      end if
      return "mqttxt: not connected, and no more than" && tRoom && "messages wait for the connection (the maxQueue option)"
   end if
   add 1 to sMqttC[pClient]["pubSeq"]
   put sMqttC[pClient]["pubSeq"] into rNumber
   add 1 to sMqttC[pClient]["outTail"]
   put sMqttC[pClient]["outTail"] into tTail
   put rNumber into sMqttC[pClient]["out"][tTail]["number"]
   put pTopic into sMqttC[pClient]["out"][tTail]["topic"]
   put pBytes into sMqttC[pClient]["out"][tTail]["data"]
   put tQos into sMqttC[pClient]["out"][tTail]["qos"]
   put tRetain into sMqttC[pClient]["out"][tTail]["retain"]
   __mqttPump pClient
   return empty
end __mqttQueue

-- Sends queued messages while the connection can take them: in order, at
-- most maxInflight of QoS 1 and 2 unanswered, and never more writes handed
-- to the engine than it has reported done (a slow line then fills the
-- queue, where maxQueue can see it, not the engine's memory).
private command __mqttPump pId
   local tHead, tRecord, tQos, tPacketId, tPacket
   if sMqttC[pId] is not an array then exit __mqttPump
   __mqttWatch
   repeat while sMqttC[pId]["state"] is "connected" and sMqttC[pId]["outHead"] < sMqttC[pId]["outTail"]
      if sMqttC[pId]["writes"] >= kMqttMaxWrites then exit repeat
      put sMqttC[pId]["outHead"] + 1 into tHead
      put sMqttC[pId]["out"][tHead]["qos"] into tQos
      put 0 into tPacketId
      if tQos > 0 then
         if sMqttC[pId]["inflightCount"] >= sMqttC[pId]["maxInflight"] then exit repeat
         put __mqttFreeId(pId) into tPacketId
         if tPacketId is 0 then exit repeat
      end if
      put sMqttC[pId]["out"][tHead] into tRecord
      delete variable sMqttC[pId]["out"][tHead]
      put tHead into sMqttC[pId]["outHead"]
      put empty into tPacket
      put "publish" into tPacket["type"]
      put tRecord["topic"] into tPacket["topic"]
      put tRecord["data"] into tPacket["data"]
      put tQos into tPacket["qos"]
      put tRecord["retain"] into tPacket["retain"]
      if tQos > 0 then
         put tPacketId into tPacket["id"]
         add 1 to sMqttC[pId]["sendSeq"]
         put sMqttC[pId]["sendSeq"] into tRecord["seq"]
         put "publish" into tRecord["phase"]
         put tRecord into sMqttC[pId]["inflight"][tPacketId]
         add 1 to sMqttC[pId]["inflightCount"]
      end if
      __mqttSendPacket pId, tPacket
      if sMqttC[pId] is not an array then exit __mqttPump
      if tQos is 0 then
         if sMqttC[pId]["state"] is not "connected" then
            -- The write was refused and the connection is down: this
            -- message did not leave, so it is the first of the queue
            -- again and goes out on the next connection. (QoS 1 and 2
            -- need no such thing: they are on their way until answered.)
            put tHead - 1 into sMqttC[pId]["outHead"]
            put tRecord into sMqttC[pId]["out"][tHead]
            exit __mqttPump
         end if
         -- QoS 0 is done when the engine has it; nothing more will be
         -- heard of it but that it has been written
         put sMqttC[pId]["writes"] into sMqttC[pId]["q0Left"]
         __mqttEmit pId, "mqttPublished", tRecord["number"]
      end if
   end repeat
   if sMqttC[pId]["outHead"] >= sMqttC[pId]["outTail"] then
      put 0 into sMqttC[pId]["outHead"]
      put 0 into sMqttC[pId]["outTail"]
      put empty into sMqttC[pId]["out"]
   end if
end __mqttPump

/**
Summary: Publishes a text message to a topic.

pClient: The client, from <mqttConnect>.

pTopic: The topic, such as "home/kitchen/light/set". It holds no + or #.

pMessage: The text of the message. It is sent as UTF-8.

pQos (optional integer): The quality of service. 0 (the default) sends the message once and does not wait for an answer; 1 makes sure it arrives, possibly more than once; 2 makes sure it arrives exactly once. A broker that does not do 2 (RabbitMQ is one) takes the message as at 1.

pRetain (optional boolean): true to have the broker keep the message and give it to everyone who subscribes to the topic later. The default is false.

The result: Empty, or why the message was refused.

It: The message's number: 1 for the client's first message, 2 for the next. mqttPublished is sent with it.

Example:
mqttPublish sClient, "home/kitchen/light/set", "ON"

Example:
-- the last state, kept for whoever subscribes later
mqttPublish sClient, "sensors/attic/temperature", "21.5", 1, true
if the result is not empty then answer the result

Description:
<mqttPublish> does not wait. If the client is not connected yet, or is
between two connections, the message waits in a queue (up to the
maxQueue option of <mqttConnect>, 1000 unless you say otherwise) and is
sent when the connection is up.

When the message is on its way for good, your object is sent
mqttPublished with the client and the message's number: for quality of
service 0 when it has been handed over to be sent, for 1 and 2 when the
broker has acknowledged it.

A message with quality of service 1 or 2 that was not acknowledged when
a connection was lost is sent again on the next one.

To clear a retained message, publish an empty message with pRetain true
to its topic.

References: mqttPublishData (command), mqttSubscribe (command), mqttWaitForDelivery (command)

Tags: Networking, MQTT
*/
command mqttPublish pClient, pTopic, pMessage, pQos, pRetain
   local tNumber, tErr
   put __mqttQueue(pClient, pTopic, __mqttTextOrData(pMessage), pQos, pRetain, tNumber) into tErr
   if tErr is not empty then return tErr for error
   return tNumber for value
end mqttPublish

/**
Summary: Publishes binary data to a topic.

pClient: The client, from <mqttConnect>.

pTopic: The topic. It holds no + or #.

pData: The bytes of the message, sent exactly as they are.

pQos (optional integer): The quality of service: 0 (the default), 1 or 2.

pRetain (optional boolean): true to have the broker keep the message. The default is false.

The result: Empty, or why the message was refused.

It: The message's number, as for <mqttPublish>.

Example:
mqttPublishData sClient, "cameras/porch/snapshot", url ("binfile:" & tPath), 1

Description:
Use <mqttPublishData> for a picture, a file or any payload that is not
text. <mqttPublish> would send the same bytes when it is handed binary
data, but text that only looks like data (a field's contents) it encodes
as UTF-8; <mqttPublishData> never changes a byte.

References: mqttPublish (command)

Tags: Networking, MQTT
*/
command mqttPublishData pClient, pTopic, pData, pQos, pRetain
   local tNumber, tErr
   put __mqttQueue(pClient, pTopic, __mqttBytes(pData), pQos, pRetain, tNumber) into tErr
   if tErr is not empty then return tErr for error
   return tNumber for value
end mqttPublishData

--------------------------------------------------------------------------
-- Subscribing
--------------------------------------------------------------------------

-- The part of a filter that topics are matched against: a shared
-- subscription ("$share/group/filter") is matched by its filter.
private function __mqttMatchPart pFilter
   local tAt
   set the caseSensitive to true
   if pFilter begins with "$share/" then
      delete codepoint 1 to 7 of pFilter
      put codepointOffset("/", pFilter) into tAt
      if tAt is 0 then return empty
      delete codepoint 1 to tAt of pFilter
   else if pFilter begins with "$queue/" then
      delete codepoint 1 to 7 of pFilter
   end if
   return pFilter
end __mqttMatchPart

-- Whether a filter's levels match a topic's. pDollar: the topic begins
-- with "$", which no wildcard at the start of a filter matches.
private function __mqttLevelsMatch pFilter, pFilterCount, pTopic, pTopicCount, pDollar
   local tI
   set the caseSensitive to true
   set the formSensitive to true
   if pFilterCount < 1 or pTopicCount < 1 then return false
   if pDollar then
      if pFilter[1] is "#" or pFilter[1] is "+" then return false
   end if
   repeat with tI = 1 to pFilterCount
      if pFilter[tI] is "#" then return (tI is pFilterCount)
      if tI > pTopicCount then return false
      if pFilter[tI] is "+" then next repeat
      -- ENGINE: two texts that both read as numbers are compared as
      -- numbers ("007" is "7"), so each side is given a letter first.
      if ("t" & pFilter[tI]) is not ("t" & pTopic[tI]) then return false
   end repeat
   return (pFilterCount is pTopicCount)
end __mqttLevelsMatch

private command __mqttDropSub pId, pKey
   local tAt
   delete variable sMqttC[pId]["subs"][pKey]
   set the wholeMatches to true
   put lineOffset(pKey, sMqttC[pId]["subOrder"]) into tAt
   if tAt > 0 then delete line tAt of sMqttC[pId]["subOrder"]
end __mqttDropSub

-- Sends the SUBSCRIBE and UNSUBSCRIBE packets that have not gone out:
-- what is unsubscribed first, so that a filter dropped and taken again
-- while the connection was away ends up subscribed.
private command __mqttPumpControl pId
   local tKey, tPacketId, tPacket
   __mqttWatch
   if sMqttC[pId] is not an array or sMqttC[pId]["state"] is not "connected" then exit __mqttPumpControl
   repeat for each line tKey in sMqttC[pId]["unsubOrder"]
      if sMqttC[pId]["unsubs"][tKey] is not an array then next repeat
      if sMqttC[pId]["unsubs"][tKey]["state"] is not "new" then next repeat
      put __mqttFreeId(pId) into tPacketId
      if tPacketId is 0 then exit __mqttPumpControl
      put "unsubscribe" into sMqttC[pId]["pend"][tPacketId]["kind"]
      put tKey into sMqttC[pId]["pend"][tPacketId]["key"]
      put "sent" into sMqttC[pId]["unsubs"][tKey]["state"]
      put tPacketId into sMqttC[pId]["unsubs"][tKey]["pid"]
      put empty into tPacket
      put "unsubscribe" into tPacket["type"]
      put tPacketId into tPacket["id"]
      put sMqttC[pId]["unsubs"][tKey]["filter"] into tPacket["filters"][1]["filter"]
      __mqttSendPacket pId, tPacket
      if sMqttC[pId] is not an array or sMqttC[pId]["state"] is not "connected" then exit __mqttPumpControl
   end repeat
   -- the list is tidied of what has been answered
   put empty into tPacket
   repeat for each line tKey in sMqttC[pId]["unsubOrder"]
      if sMqttC[pId]["unsubs"][tKey] is an array then put tKey & return after tPacket
   end repeat
   put tPacket into sMqttC[pId]["unsubOrder"]
   repeat for each line tKey in sMqttC[pId]["subOrder"]
      if sMqttC[pId]["subs"][tKey] is not an array then next repeat
      if sMqttC[pId]["subs"][tKey]["state"] is not "new" then next repeat
      put __mqttFreeId(pId) into tPacketId
      if tPacketId is 0 then exit __mqttPumpControl
      put "subscribe" into sMqttC[pId]["pend"][tPacketId]["kind"]
      put tKey into sMqttC[pId]["pend"][tPacketId]["key"]
      put "sent" into sMqttC[pId]["subs"][tKey]["state"]
      put tPacketId into sMqttC[pId]["subs"][tKey]["pid"]
      put empty into tPacket
      put "subscribe" into tPacket["type"]
      put tPacketId into tPacket["id"]
      put sMqttC[pId]["subs"][tKey]["filter"] into tPacket["filters"][1]["filter"]
      put sMqttC[pId]["subs"][tKey]["qos"] into tPacket["filters"][1]["qos"]
      __mqttSendPacket pId, tPacket
      if sMqttC[pId] is not an array or sMqttC[pId]["state"] is not "connected" then exit __mqttPumpControl
   end repeat
end __mqttPumpControl

/**
Summary: Subscribes to a topic or to many topics at once.

pClient: The client, from <mqttConnect>.

pFilter: A topic, or a topic filter with wildcards: + stands for one level ("home/+/temperature"), # for everything below ("home/#").

pQos (optional integer): The highest quality of service the broker should use for these messages: 0 (the default), 1 or 2. It can grant less: mqttSubscribed says what it granted.

pHandler (optional string): The name of the message your object is sent for each message that arrives. The default is mqttMessage.

The result: Empty, or why the subscription was refused.

Example:
mqttSubscribe sClient, "home/+/temperature"

Example:
-- one handler for each kind of message
mqttSubscribe sClient, "home/+/temperature", 1, "temperatureArrived"
mqttSubscribe sClient, "home/door/#", 1, "doorChanged"
-- and, in the same script, a handler named temperatureArrived with the
-- parameters pClient, pTopic, pMessage, pInfo, whose one line is:
put pMessage into field "Temperature"

Description:
Each message that arrives on a topic the filter matches is sent to your
object as mqttMessage, or as the message you name, with four parameters:
the client, the topic, the message and an array of details (pClient,
pTopic, pMessage and pInfo in the examples).

pMessage is the message as text when its bytes are UTF-8, otherwise the
bytes. pInfo is an array: data (the bytes, always), qos, retained (true
when the broker kept this message from before you subscribed),
duplicate, and filter (the subscription that matched).

When several of your filters match one message, each of their handlers
is called once for it, and two filters that name the same handler call
it once. (Some brokers send a copy of the message for each of your
subscriptions that matches; every copy is then handed over this way.)
The broker's answer arrives as mqttSubscribed with the client, the
filter and the quality of service it granted; a refusal arrives as
mqttError.

You can subscribe before the client is connected. Subscriptions are kept
and made again by themselves after every reconnect. Subscribing again to
a filter you already have changes its quality of service or its handler.

References: mqttUnsubscribe (command), mqttTopicMatches (function), mqttSubscriptions (function)

Tags: Networking, MQTT
*/
command mqttSubscribe pClient, pFilter, pQos, pHandler
   local tQos, tKey, tLevels, tCount
   if pClient is empty or sMqttC[pClient] is not an array then return "mqttxt: no such client:" && pClient for error
   if sMqttC[pClient]["leaving"] or sMqttC[pClient]["state"] is "closing" then return "mqttxt: the client is disconnecting" for error
   if not mqttFilterIsValid(pFilter) then return "mqttxt: not a topic filter:" && pFilter for error
   if __mqttMatchPart(pFilter) is empty then return "mqttxt: a shared subscription is $share/group/filter" for error
   if not __mqttWhole(pQos, 0, 0, 2, tQos) then return "mqttxt: qos is 0, 1 or 2" for error
   if pHandler is empty then put "mqttMessage" into pHandler
   if not matchText(pHandler, "^[A-Za-z_][A-Za-z0-9_.]*$") then return "mqttxt: not a handler name:" && pHandler for error
   put __mqttKey(pFilter) into tKey
   __mqttLevels __mqttMatchPart(pFilter), tLevels, tCount
   if sMqttC[pClient]["subs"][tKey] is not an array then put tKey & return after sMqttC[pClient]["subOrder"]
   put pFilter into sMqttC[pClient]["subs"][tKey]["filter"]
   put tQos into sMqttC[pClient]["subs"][tKey]["qos"]
   put pHandler into sMqttC[pClient]["subs"][tKey]["handler"]
   put tLevels into sMqttC[pClient]["subs"][tKey]["levels"]
   put tCount into sMqttC[pClient]["subs"][tKey]["count"]
   put "new" into sMqttC[pClient]["subs"][tKey]["state"]
   put empty into sMqttC[pClient]["subs"][tKey]["granted"]
   -- an unsubscribe of the same filter that has not gone out is overtaken
   if sMqttC[pClient]["unsubs"][tKey] is an array and sMqttC[pClient]["unsubs"][tKey]["state"] is "new" then
      delete variable sMqttC[pClient]["unsubs"][tKey]
   end if
   __mqttPumpControl pClient
   return empty
end mqttSubscribe

/**
Summary: Ends a subscription.

pClient: The client, from <mqttConnect>.

pFilter: The topic filter, written as it was subscribed to.

The result: Empty, or why it was refused.

Example:
mqttUnsubscribe sClient, "home/+/temperature"

Description:
Messages for the filter stop arriving, and the subscription is not made
again after a reconnect. When the broker has confirmed it, your object is
sent mqttUnsubscribed with the client and the filter.

A filter this client never subscribed to is still sent to the broker
when the client is connected or keeps a session there (cleanSession
false): the broker may hold it from an earlier run of your app.

References: mqttSubscribe (command), mqttSubscriptions (function)

Tags: Networking, MQTT
*/
command mqttUnsubscribe pClient, pFilter
   local tKey, tHad
   if pClient is empty or sMqttC[pClient] is not an array then return "mqttxt: no such client:" && pClient for error
   if sMqttC[pClient]["leaving"] or sMqttC[pClient]["state"] is "closing" then return "mqttxt: the client is disconnecting" for error
   if not mqttFilterIsValid(pFilter) then return "mqttxt: not a topic filter:" && pFilter for error
   put __mqttKey(pFilter) into tKey
   put (sMqttC[pClient]["subs"][tKey] is an array) into tHad
   if tHad then __mqttDropSub pClient, tKey
   if sMqttC[pClient]["state"] is not "connected" and sMqttC[pClient]["cleanSession"] is not false then
      -- nothing of it is at the broker, or will be
      __mqttEmit pClient, "mqttUnsubscribed", pFilter
      return empty
   end if
   if sMqttC[pClient]["unsubs"][tKey] is not an array then
      put tKey & return after sMqttC[pClient]["unsubOrder"]
      put pFilter into sMqttC[pClient]["unsubs"][tKey]["filter"]
      put "new" into sMqttC[pClient]["unsubs"][tKey]["state"]
   else if tHad then
      -- It was subscribed to again after the UNSUBSCRIBE that is still
      -- unanswered had gone out: one more has to follow.
      put "new" into sMqttC[pClient]["unsubs"][tKey]["state"]
   end if
   __mqttPumpControl pClient
   return empty
end mqttUnsubscribe

--------------------------------------------------------------------------
-- Disconnecting
--------------------------------------------------------------------------

-- A client that is leaving: when nothing is waiting any more, or its time
-- is up, it says goodbye. Whether it is up is for the housekeeping to say
-- (pTimeUp), which knows when the app was busy (__mqttMoreTime).
private command __mqttLeave pId, pTimeUp
   local tWaiting
   if sMqttC[pId] is not an array or sMqttC[pId]["state"] is not "connected" then exit __mqttLeave
   put (sMqttC[pId]["outTail"] > sMqttC[pId]["outHead"]) or (sMqttC[pId]["inflightCount"] > 0) into tWaiting
   if not tWaiting and sMqttC[pId]["pend"] is an array and the number of elements of sMqttC[pId]["pend"] > 0 then put true into tWaiting
   -- A large message can still be in the engine's hands: the time a
   -- goodbye gets (kMqttCloseMs) is not meant for it.
   if sMqttC[pId]["q0Left"] > 0 then put true into tWaiting
   if tWaiting and pTimeUp is not true then exit __mqttLeave
   __mqttGoodbye pId, kMqttCloseMs
end __mqttLeave

-- Says goodbye: DISCONNECT tells the broker this is no accident, so it
-- does not publish the will.
--
-- The socket is NOT closed when the goodbye has been written. A broker
-- hangs up when it has read DISCONNECT, and the client waits for that
-- (mqttSocketClosed ends it), or for pLingerMs. Closing first is the
-- quick way to lose the goodbye: when anything the broker sent is still
-- unread, closing resets the connection, and a reset makes the broker's
-- system throw away what it had not read yet, DISCONNECT included; the
-- will is then published for a client that left politely (seen in the
-- tests, 2026-12-26).
private command __mqttGoodbye pId, pLingerMs
   put "closing" into sMqttC[pId]["state"]
   put the milliseconds + pLingerMs into sMqttC[pId]["closeAt"]
   put false into sMqttC[pId]["moreTime"]
   __mqttSendPacket pId, __mqttBare("disconnect")
   if sMqttC[pId] is not an array then exit __mqttGoodbye
   if sMqttC[pId]["web"] then
      -- the browser sends what is queued, and does the waiting itself
      __mqttFinish pId, empty
   else if sMqttC[pId]["ws"] then
      __mqttWrite pId, __mqttWsFrame(8, numToByte(3) & numToByte(232))
   end if
end __mqttGoodbye

/**
Summary: Ends a client's connection to its broker.

pClient: The client, from <mqttConnect>.

pWaitMs (optional integer): How long, in milliseconds, to go on sending what is queued and waiting for the broker's acknowledgements before saying goodbye. The default is 5000; 0 says goodbye at once.

The result: Empty, or "mqttxt: no such client".

Example:
mqttDisconnect sClient

Description:
<mqttDisconnect> returns at once. The messages you published are sent
first, the broker is told that the client is leaving (so it does not
publish the client's will), and the connection is closed. Your object is
then sent mqttDisconnected with the client and an empty reason, and the
client's number names nothing any more.

A client that is not connected (still connecting, waiting to try again,
or closed after a failure) is simply ended, and mqttDisconnected is sent
for it too. Call <mqttDisconnect> for every client you are done with.

When your app is closing, <mqttDisconnectAll> does the same for every
client without waiting.

References: mqttConnect (command), mqttDisconnectAll (command), mqttDrop (command)

Tags: Networking, MQTT
*/
command mqttDisconnect pClient, pWaitMs
   local tWait
   if pClient is empty or sMqttC[pClient] is not an array then return "mqttxt: no such client:" && pClient for error
   if not __mqttWhole(pWaitMs, 5000, 0, 3600000, tWait) then return "mqttxt: the wait is a number of milliseconds from 0 to 3600000" for error
   switch sMqttC[pClient]["state"]
      case "connected"
         put true into sMqttC[pClient]["leaving"]
         put tWait into sMqttC[pClient]["leaveMs"]
         put the milliseconds + tWait into sMqttC[pClient]["leaveAt"]
         put false into sMqttC[pClient]["moreTime"]
         __mqttArmTick
         __mqttLeave pClient, (tWait is 0)
         break
      case "closing"
         break
      default
         __mqttFinish pClient, empty
   end switch
   return empty
end mqttDisconnect

/**
Summary: Cuts a client's connection without telling the broker.

pClient: The client, from <mqttConnect>.

The result: Empty, or "mqttxt: no such client".

Example:
-- see what the other devices make of this one vanishing
mqttDrop sClient

Description:
The connection is closed as if the cable had been pulled: nothing queued
is sent, and the broker, hearing no goodbye, publishes the client's will
if it has one. Your object is sent mqttDisconnected with an empty
reason, and the client's number names nothing any more.

<mqttDrop> is for trying out a will. To leave politely use
<mqttDisconnect>.

References: mqttDisconnect (command), mqttConnect (command)

Tags: Networking, MQTT
*/
command mqttDrop pClient
   if pClient is empty or sMqttC[pClient] is not an array then return "mqttxt: no such client:" && pClient for error
   __mqttFinish pClient, empty
   return empty
end mqttDrop

/**
Summary: Ends every client, for when your app closes.

pWaitMs (optional integer): The longest to wait, in milliseconds, for the brokers to take the goodbyes. The default is 500; 0 does not wait.

The result: Empty, or why the wait was refused.

Example:
-- in your closeStack handler
mqttDisconnectAll

Description:
Every connected client says goodbye to its broker, so that no will is
published, and every client is ended. Nothing that was queued is sent.
No message is sent to your objects afterwards, the ones already queued
included, and every client number names nothing any more.

A broker hangs up when it has read a goodbye, and <mqttDisconnectAll>
waits for that before it closes the sockets: usually a few milliseconds,
never longer than pWaitMs for all the clients together. Your app keeps
running meanwhile.

Call it when your stack closes or your app quits. Until then use
<mqttDisconnect>, which lets a client finish what it was sending.

References: mqttDisconnect (command)

Tags: Networking, MQTT
*/
command mqttDisconnectAll pWaitMs
   local tId, tWait, tIds, tUntil
   if not __mqttWhole(pWaitMs, 500, 0, 10000, tWait) then
      return "mqttxt: the wait is a number of milliseconds from 0 to 10000" for error
   end if
   put empty into tIds
   if sMqttC is an array then put the keys of sMqttC into tIds
   repeat for each line tId in tIds
      if sMqttC[tId] is not an array then next repeat
      put true into sMqttC[tId]["quiet"]
      if sMqttC[tId]["state"] is "connected" and tWait > 0 then
         put true into sMqttC[tId]["leaving"]
         __mqttGoodbye tId, tWait
      else if sMqttC[tId]["state"] is "connected" then
         -- no time to wait: the goodbye is handed over and the socket
         -- closed behind it, which is as much as can be done
         __mqttSendPacket tId, __mqttBare("disconnect")
         __mqttFinish tId, empty
      else if sMqttC[tId]["state"] is not "closing" then
         __mqttFinish tId, empty
      end if
   end repeat
   -- nothing that was waiting for a handler is delivered
   put empty into sMqttEvents
   put 0 into sMqttEvHead
   put 0 into sMqttEvTail
   if sMqttDeliverMsg is not empty then cancel sMqttDeliverMsg
   put empty into sMqttDeliverMsg
   if tWait > 0 and not __mqttGone(tIds) then
      put the milliseconds + tWait into tUntil
      wait until __mqttGone(tIds) or the milliseconds >= tUntil with messages
   end if
   repeat for each line tId in tIds
      if sMqttC[tId] is an array then __mqttFinish tId, empty
   end repeat
   if sMqttC is not an array or the number of elements of sMqttC is 0 then
      put empty into sMqttC
      put empty into sMqttSock
      if sMqttTickMsg is not empty then cancel sMqttTickMsg
      put empty into sMqttTickMsg
   end if
   return empty
end mqttDisconnectAll

-- True when none of the clients in pIds (one a line) is left.
private function __mqttGone pIds
   local tId
   repeat for each line tId in pIds
      if sMqttC[tId] is an array then return false
   end repeat
   return true
end __mqttGone

/**
Summary: Makes a client try to connect now.

pClient: The client, from <mqttConnect>.

The result: Empty, or why nothing was done.

Example:
-- in your mqttError handler: one more try when the client gave up
if mqttState(pClient) is "closed" then mqttReconnect pClient

Description:
A client that is waiting to try again does so at once, and its waits
start again from the shortest. A client that closed after a failure (a
refused password, or the reconnect option false) is started again, with
its subscriptions and its queue as they were.

It does nothing for a client that is connecting or connected.

References: mqttConnect (command), mqttState (function)

Tags: Networking, MQTT
*/
command mqttReconnect pClient
   if pClient is empty or sMqttC[pClient] is not an array then return "mqttxt: no such client:" && pClient for error
   if mqttState(pClient) is not "waiting" and mqttState(pClient) is not "closed" then
      return "mqttxt: the client is" && mqttState(pClient) for error
   end if
   put sMqttC[pClient]["reconnectMin"] into sMqttC[pClient]["delay"]
   __mqttBegin pClient
   __mqttArmTick
   return empty
end mqttReconnect

--------------------------------------------------------------------------
-- Waiting, for scripts that want to go step by step
--------------------------------------------------------------------------

private function __mqttSettled pClient
   if sMqttC[pClient] is not an array then return true
   return (sMqttC[pClient]["state"] is "connected" or sMqttC[pClient]["state"] is "closed")
end __mqttSettled

private function __mqttGaveUp pClient
   if sMqttC[pClient] is not an array then return false
   return (sMqttC[pClient]["state"] is "closed")
end __mqttGaveUp

-- "the client is closed", and the reason it closed with.
private function __mqttClosedWhy pClient
   return "the client is closed (" & char 9 to -1 of sMqttC[pClient]["lastError"] & ")"
end __mqttClosedWhy

private function __mqttUnsent pClient
   local tCount
   if sMqttC[pClient] is not an array then return 0
   put sMqttC[pClient]["outTail"] - sMqttC[pClient]["outHead"] + sMqttC[pClient]["inflightCount"] into tCount
   if sMqttC[pClient]["pend"] is an array then add the number of elements of sMqttC[pClient]["pend"] to tCount
   if sMqttC[pClient]["subs"] is an array or sMqttC[pClient]["unsubs"] is an array then add __mqttUnasked(pClient) to tCount
   -- the engine is still writing the last of it
   if tCount is 0 and sMqttC[pClient]["q0Left"] > 0 then return 1
   return tCount
end __mqttUnsent

-- Subscriptions and unsubscriptions that have not been sent yet.
private function __mqttUnasked pClient
   local tKey, tCount
   put 0 into tCount
   if sMqttC[pClient]["subs"] is an array then
      repeat for each key tKey in sMqttC[pClient]["subs"]
         if sMqttC[pClient]["subs"][tKey]["state"] is "new" then add 1 to tCount
      end repeat
   end if
   if sMqttC[pClient]["unsubs"] is an array then
      repeat for each key tKey in sMqttC[pClient]["unsubs"]
         if sMqttC[pClient]["unsubs"][tKey]["state"] is "new" then add 1 to tCount
      end repeat
   end if
   return tCount
end __mqttUnasked

/**
Summary: Waits until a client is connected.

pClient: The client, from <mqttConnect>.

pMs (optional integer): The longest to wait, in milliseconds. The default is the client's timeout option.

The result: Empty when the client is connected, otherwise why it is not.

It: true when the client is connected, otherwise empty.

Example:
mqttConnect "mqtt://192.168.1.10"
put it into tClient
mqttWaitForConnection tClient, 5000
put the result into tProblem
if tProblem is empty then mqttPublish tClient, "doorbell/ring", "ding", 1
if tProblem is not empty then answer "No broker:" && tProblem
mqttDisconnect tClient

Description:
<mqttWaitForConnection> is for a script that wants to connect, do one
thing and be done. The rest of your app keeps running while it waits:
messages are delivered, buttons work.

It returns as soon as the client is connected or has closed for good. A
client that is still trying when the time is up keeps trying; call
<mqttDisconnect> to stop it.

References: mqttConnect (command), mqttWaitForDelivery (command), mqttState (function)

Tags: Networking, MQTT
*/
command mqttWaitForConnection pClient, pMs
   local tUntil, tWait
   if pClient is empty or sMqttC[pClient] is not an array then return "mqttxt: no such client:" && pClient for error
   if not __mqttWhole(pMs, sMqttC[pClient]["timeout"], 0, 86400000, tWait) then return "mqttxt: the wait is a number of milliseconds" for error
   put the milliseconds + tWait into tUntil
   if sMqttC[pClient]["state"] is not "closed" then __mqttArmTick
   wait until __mqttSettled(pClient) or the milliseconds >= tUntil with messages
   if sMqttC[pClient] is not an array then return "mqttxt: the client was disconnected while it was connecting" for error
   if sMqttC[pClient]["state"] is "connected" then return true for value
   if sMqttC[pClient]["lastError"] is not empty then return sMqttC[pClient]["lastError"] for error
   return "mqttxt: not connected after" && tWait && "milliseconds" for error
end mqttWaitForConnection

/**
Summary: Waits until everything a client was asked to send has been delivered.

pClient: The client, from <mqttConnect>.

pMs (optional integer): The longest to wait, in milliseconds. The default is the client's timeout option.

The result: Empty when everything was delivered, otherwise what was not.

It: true when everything was delivered, otherwise empty.

Example:
mqttPublish tClient, "doorbell/ring", "ding", 1
mqttWaitForDelivery tClient, 5000
if the result is not empty then answer the result

Description:
Delivered means: every message you published has been sent and, for
quality of service 1 and 2, acknowledged by the broker, and every
subscription and unsubscription has been answered. The rest of your app
keeps running while it waits.

It does not wait for a client that has closed for good: what is left
then stays in the client's queue until <mqttReconnect>. When the
connection is lost while a message of quality of service 0 is being
sent, it says so at once: such a message is not sent again, and nobody
can tell whether it arrived. (Windows takes a whole message at once,
however large, so there it counts as sent from then on.) Send what must
arrive with 1 or 2.

References: mqttPublish (command), mqttWaitForConnection (command)

Tags: Networking, MQTT
*/
command mqttWaitForDelivery pClient, pMs
   local tUntil, tWait, tLeft, tCut
   if pClient is empty or sMqttC[pClient] is not an array then return "mqttxt: no such client:" && pClient for error
   if not __mqttWhole(pMs, sMqttC[pClient]["timeout"], 0, 86400000, tWait) then return "mqttxt: the wait is a number of milliseconds" for error
   put the milliseconds + tWait into tUntil
   if sMqttC[pClient]["state"] is not "closed" then __mqttArmTick
   put sMqttC[pClient]["cut"] into tCut
   wait until __mqttUnsent(pClient) is 0 or __mqttGaveUp(pClient) or sMqttC[pClient]["cut"] is not tCut or the milliseconds >= tUntil with messages
   if sMqttC[pClient] is not an array then return "mqttxt: the client was disconnected while it was sending" for error
   if sMqttC[pClient]["cut"] is not tCut then
      return "mqttxt: the connection was lost while a message at quality of service 0 was being sent" for error
   end if
   put __mqttUnsent(pClient) into tLeft
   if tLeft is 0 then return true for value
   if __mqttGaveUp(pClient) then
      return "mqttxt:" && tLeft && "of the client's messages and subscriptions were not delivered:" && __mqttClosedWhy(pClient) for error
   end if
   return "mqttxt:" && tLeft && "of the client's messages and subscriptions were not delivered after" && tWait && "milliseconds" for error
end mqttWaitForDelivery

--------------------------------------------------------------------------
-- Asking how things are
--------------------------------------------------------------------------

/**
Summary: Returns what a client is doing.

pClient: The client, from <mqttConnect>.

Returns: "connecting", "connected", "waiting" (to try again after a failure), "disconnecting", "closed" (it will not try again by itself), or empty when the number names no client.

Example:
if mqttState(sClient) is "connected" then set the hilite of button "Online" to true

Description:
A closed client keeps its subscriptions and its queue: <mqttReconnect>
starts it again, <mqttDisconnect> ends it. <mqttLastError> says why it
closed.

References: mqttIsConnected (function), mqttLastError (function), mqttInfo (function)

Tags: Networking, MQTT
*/
function mqttState pClient
   if pClient is empty or sMqttC[pClient] is not an array then return empty
   switch sMqttC[pClient]["state"]
      case "connected"
         if sMqttC[pClient]["leaving"] then return "disconnecting"
         return "connected"
      case "waiting"
         -- the unannounced second try of a connection is still that try
         if sMqttC[pClient]["reopen"] is true then return "connecting"
         return "waiting"
      case "closing"
         return "disconnecting"
      case "closed"
         return "closed"
   end switch
   return "connecting"
end mqttState

/**
Summary: Tells whether a client is connected to its broker.

pClient: The client, from <mqttConnect>.

Returns: true when the broker has accepted the connection and the client is not leaving, otherwise false.

Example:
if not mqttIsConnected(sClient) then put "offline" into field "Status"

References: mqttState (function)

Tags: Networking, MQTT
*/
function mqttIsConnected pClient
   if pClient is empty or sMqttC[pClient] is not an array then return false
   return (sMqttC[pClient]["state"] is "connected" and not sMqttC[pClient]["leaving"])
end mqttIsConnected

/**
Summary: Lists the clients.

Returns: The number of every client that has not been disconnected, one a line, lowest first.

Example:
put mqttClients() into tClients
put the number of lines of tClients && "clients; the first is" && mqttState(line 1 of tClients) into field "Status"

References: mqttConnect (command), mqttInfo (function)

Tags: Networking, MQTT
*/
function mqttClients
   local tList
   if sMqttC is not an array then return empty
   put the keys of sMqttC into tList
   sort lines of tList numeric
   return tList
end mqttClients

/**
Summary: Returns what is known about a client.

pClient: The client, from <mqttConnect>.

Returns: An array, or empty when the number names no client. Its keys: state, address (without user name and password, and with ... in the place of what follows a ?), host, port, transport (tcp, tls, ws or wss), clientId, keepAlive, cleanSession, sessionPresent, connections (how often it has connected), queued (messages waiting to be sent), inFlight (messages sent and not yet acknowledged), subscriptions (how many), and lastError.

Example:
put mqttInfo(sClient) into tInfo
put tInfo["queued"] && "waiting," && tInfo["inFlight"] && "on their way" into field "Traffic"

References: mqttState (function), mqttSubscriptions (function), mqttLastError (function), mqttAddressInfo (function)

Tags: Networking, MQTT
*/
function mqttInfo pClient
   local tInfo, tKey
   if pClient is empty or sMqttC[pClient] is not an array then return empty
   put mqttState(pClient) into tInfo["state"]
   put sMqttC[pClient]["shown"] into tInfo["address"]
   repeat for each item tKey in "host,port,transport,clientId,keepAlive,cleanSession,connections,lastError"
      put sMqttC[pClient][tKey] into tInfo[tKey]
   end repeat
   put (sMqttC[pClient]["sessionPresent"] is true) into tInfo["sessionPresent"]
   put sMqttC[pClient]["outTail"] - sMqttC[pClient]["outHead"] into tInfo["queued"]
   put sMqttC[pClient]["inflightCount"] into tInfo["inFlight"]
   put the number of lines of sMqttC[pClient]["subOrder"] into tInfo["subscriptions"]
   return tInfo
end mqttInfo

/**
Summary: Lists a client's subscriptions.

pClient: The client, from <mqttConnect>.

Returns: One line for each subscription, in the order they were made: the quality of service asked for, a tab, the handler, a tab, and the topic filter.

Example:
-- the topic filter of the client's first subscription
set the itemDelimiter to tab
put item 3 of line 1 of mqttSubscriptions(sClient) into field "Filter"

Description:
The list is what the client will subscribe to again after a reconnect,
whether or not the broker has answered yet.

References: mqttSubscribe (command), mqttUnsubscribe (command)

Tags: Networking, MQTT
*/
function mqttSubscriptions pClient
   local tKey, tList
   if pClient is empty or sMqttC[pClient] is not an array then return empty
   put empty into tList
   repeat for each line tKey in sMqttC[pClient]["subOrder"]
      if sMqttC[pClient]["subs"][tKey] is not an array then next repeat
      put sMqttC[pClient]["subs"][tKey]["qos"] & tab & sMqttC[pClient]["subs"][tKey]["handler"] & tab & sMqttC[pClient]["subs"][tKey]["filter"] & return after tList
   end repeat
   delete the last char of tList
   return tList
end mqttSubscriptions

--------------------------------------------------------------------------
-- WebSockets over the engine's sockets (RFC 6455)
--------------------------------------------------------------------------

private function __mqttB64 pBytes
   local tText
   put base64Encode(pBytes) into tText
   -- ENGINE: base64Encode breaks its lines; what goes into a header or a
   -- line of JavaScript must not have them.
   replace return with empty in tText
   replace numToCodepoint(13) with empty in tText
   return tText
end __mqttB64

-- Asks the server to turn the connection into a WebSocket that carries
-- MQTT. On a wss:// address this is the write that runs the TLS handshake.
private command __mqttWsRequest pId
   local tWsKey, tHostLine, tRequest
   put __mqttB64(__mqttRandomBytes(16)) into tWsKey
   put __mqttB64(sha1Digest(tWsKey & kMqttWsGuid)) into sMqttC[pId]["wsAccept"]
   put sMqttC[pId]["host"] into tHostLine
   if sMqttC[pId]["secure"] and sMqttC[pId]["port"] is not 443 then put ":" & sMqttC[pId]["port"] after tHostLine
   if not sMqttC[pId]["secure"] and sMqttC[pId]["port"] is not 80 then put ":" & sMqttC[pId]["port"] after tHostLine
   put "GET" && sMqttC[pId]["path"] && "HTTP/1.1" & crlf & \
         "Host:" && tHostLine & crlf & \
         "Upgrade: websocket" & crlf & \
         "Connection: Upgrade" & crlf & \
         "Sec-WebSocket-Key:" && tWsKey & crlf & \
         "Sec-WebSocket-Protocol: mqtt" & crlf & \
         "Sec-WebSocket-Version: 13" & crlf & crlf into tRequest
   __mqttNote pId, ">", "GET" && __mqttShownPath(sMqttC[pId]["path"]) && "(the WebSocket request)"
   __mqttWrite pId, textEncode(tRequest, "UTF-8")
end __mqttWsRequest

-- The server's answer to the request: it must be a 101 that belongs to
-- this request and settles on MQTT. Then CONNECT goes out.
private command __mqttWsAnswer pId, pData
   local tBuf, tAt, tHead, tRest, tLine, tStatus, tName, tValue, tHeaders, tColon, tHost, tSock, tWhy
   put sMqttC[pId]["host"] into tHost
   put sMqttC[pId]["socket"] into tSock
   if sMqttC[pId]["httpBuf"] is empty then
      put pData into tBuf
   else
      put sMqttC[pId]["httpBuf"] & pData into tBuf
   end if
   put byteOffset(crlf & crlf, tBuf) into tAt
   if tAt is 0 then
      if the number of bytes of tBuf > 16384 then
         __mqttDown pId, tHost && "answered the WebSocket request with more than such an answer holds (is that a WebSocket port?)"
         exit __mqttWsAnswer
      end if
      put tBuf into sMqttC[pId]["httpBuf"]
      exit __mqttWsAnswer
   end if
   put empty into sMqttC[pId]["httpBuf"]
   put textDecode(byte 1 to (tAt - 1) of tBuf, "Native") into tHead
   put empty into tRest
   if the number of bytes of tBuf > tAt + 3 then put byte (tAt + 4) to -1 of tBuf into tRest
   replace crlf with return in tHead
   replace numToCodepoint(13) with empty in tHead
   put line 1 of tHead into tStatus
   if not matchText(tStatus, "^HTTP/1\.[01] 101( |$)") then
      __mqttDown pId, tHost && "answered the WebSocket request with" && quote & (char 1 to 60 of tStatus) & quote && "(is that a WebSocket port, and the right path?)"
      exit __mqttWsAnswer
   end if
   repeat for each line tLine in line 2 to -1 of tHead
      put offset(":", tLine) into tColon
      if tColon < 2 then next repeat
      put toLower(word 1 to -1 of (char 1 to (tColon - 1) of tLine)) into tName
      put word 1 to -1 of (char (tColon + 1) to -1 of tLine) into tValue
      if tHeaders[tName] is empty then
         put tValue into tHeaders[tName]
      else
         put comma & tValue after tHeaders[tName]
      end if
   end repeat
   put empty into tWhy
   put toLower(tHeaders["sec-websocket-protocol"]) into tValue
   set the caseSensitive to true
   if toLower(tHeaders["upgrade"]) is not "websocket" or not (toLower(tHeaders["connection"]) contains "upgrade") then
      put "did not agree to a WebSocket" into tWhy
   else if ("a" & tHeaders["sec-websocket-accept"]) is not ("a" & sMqttC[pId]["wsAccept"]) then
      put "gave a WebSocket answer that does not belong to this request" into tWhy
   else if tValue is not empty and tValue is not "mqtt" then
      put "chose the WebSocket protocol" && tValue & ", not mqtt" into tWhy
   else if tHeaders["sec-websocket-extensions"] is not empty then
      put "turned on a WebSocket extension that was not asked for" into tWhy
   end if
   set the caseSensitive to false
   if tWhy is not empty then
      __mqttDown pId, tHost && tWhy
      exit __mqttWsAnswer
   end if
   __mqttNote pId, "<", "101 (the WebSocket is open)"
   put "handshaking" into sMqttC[pId]["state"]
   __mqttSendConnect pId
   if tRest is not empty and __mqttOn(pId, tSock) then __mqttWsIn pId, tRest
end __mqttWsAnswer

-- One WebSocket frame from the client, its payload no longer than
-- kMqttFrameBytes. A client's frames are always masked (RFC 6455, 5.3):
-- every byte of the payload is XORed with one of four random bytes. In
-- script that costs about half a second for each megabyte
-- (docs/engine-findings.md, finding 9), which a status message never
-- notices and a large file does.
private function __mqttWsFrame pCode, pPayload
   local tSize, tOut, tMask, tM, tI, tByte
   put __mqttBytes(pPayload) into pPayload
   put the number of bytes of pPayload into tSize
   put numToByte(128 + pCode) into tOut
   if tSize < 126 then
      put numToByte(128 + tSize) after tOut
   else
      put numToByte(254) & numToByte(tSize div 256) & numToByte(tSize mod 256) after tOut
   end if
   put __mqttRandomBytes(4) into tMask
   put tMask after tOut
   if tSize > 0 then
      put byteToNum(byte 1 of tMask) into tM[0]
      put byteToNum(byte 2 of tMask) into tM[1]
      put byteToNum(byte 3 of tMask) into tM[2]
      put byteToNum(byte 4 of tMask) into tM[3]
      put 0 into tI
      repeat for each byte tByte in pPayload
         put numToByte(byteToNum(tByte) bitXor tM[tI]) after tOut
         add 1 to tI
         if tI is 4 then put 0 into tI
      end repeat
   end if
   return tOut
end __mqttWsFrame

-- Why the server closed the WebSocket, from its close frame.
private function __mqttWsWhy pBody
   local tText, tReason
   if the number of bytes of pBody < 2 then return empty
   put " (code" && (byteToNum(byte 1 of pBody) * 256 + byteToNum(byte 2 of pBody)) into tText
   if the number of bytes of pBody > 2 then
      if __mqttIsUtf8(byte 3 to -1 of pBody, tReason) then put ":" && __mqttOneLine(tReason) after tText
   end if
   return tText & ")"
end __mqttWsWhy

-- WebSocket bytes from the server: frames, whose payloads are MQTT's
-- stream. A data frame's payload is passed on as it arrives, so a large
-- message is never held twice. A ping is answered, a close is answered
-- and ends the connection, and anything a server must not send ends it.
private command __mqttWsIn pId, pData
   local tBuf, tHave, tPos, tLeft, tTake, tFirst, tSecond, tCode, tFin, tSize, tHead, tBody, tSock, tHost, tWhy
   put sMqttC[pId]["socket"] into tSock
   put sMqttC[pId]["host"] into tHost
   if sMqttC[pId]["wsBuf"] is empty then
      put pData into tBuf
   else
      put sMqttC[pId]["wsBuf"] & pData into tBuf
      put empty into sMqttC[pId]["wsBuf"]
   end if
   put the number of bytes of tBuf into tHave
   put 1 into tPos
   put empty into tWhy
   repeat while tPos <= tHave
      put sMqttC[pId]["wsLeft"] into tLeft
      if tLeft > 0 then
         put min(tLeft, tHave - tPos + 1) into tTake
         subtract tTake from sMqttC[pId]["wsLeft"]
         add tTake to tPos
         __mqttBytesIn pId, byte (tPos - tTake) to (tPos - 1) of tBuf
         if not __mqttOn(pId, tSock) then exit __mqttWsIn
         next repeat
      end if
      -- a frame's head: two bytes, then none, two or eight of length
      if tPos + 1 > tHave then exit repeat
      put byteToNum(byte tPos of tBuf) into tFirst
      put byteToNum(byte (tPos + 1) of tBuf) into tSecond
      put (tFirst >= 128) into tFin
      put tFirst mod 16 into tCode
      if (tFirst div 16) mod 8 is not 0 then
         put "sent a WebSocket frame with bits that were not agreed on" into tWhy
         exit repeat
      end if
      if tSecond >= 128 then
         put "sent a masked WebSocket frame, which a server never does" into tWhy
         exit repeat
      end if
      put tSecond into tSize
      put 2 into tHead
      if tSize is 126 then
         if tPos + 3 > tHave then exit repeat
         put byteToNum(byte (tPos + 2) of tBuf) * 256 + byteToNum(byte (tPos + 3) of tBuf) into tSize
         put 4 into tHead
      else if tSize is 127 then
         if tPos + 9 > tHave then exit repeat
         if byteToNum(byte (tPos + 2) of tBuf) + byteToNum(byte (tPos + 3) of tBuf) + byteToNum(byte (tPos + 4) of tBuf) + byteToNum(byte (tPos + 5) of tBuf) > 0 then
            put "sent a WebSocket frame of more than four gigabytes" into tWhy
            exit repeat
         end if
         put byteToNum(byte (tPos + 6) of tBuf) * 16777216 + byteToNum(byte (tPos + 7) of tBuf) * 65536 + byteToNum(byte (tPos + 8) of tBuf) * 256 + byteToNum(byte (tPos + 9) of tBuf) into tSize
         put 10 into tHead
      end if
      if tCode >= 8 then
         -- a control frame: whole, short, never in pieces
         if not tFin or tSize > 125 then
            put "sent a WebSocket control frame that is not one" into tWhy
            exit repeat
         end if
         if tPos + tHead + tSize - 1 > tHave then exit repeat
         put empty into tBody
         if tSize > 0 then put byte (tPos + tHead) to (tPos + tHead + tSize - 1) of tBuf into tBody
         add tHead + tSize to tPos
         if tCode is 9 then
            __mqttWrite pId, __mqttWsFrame(10, tBody)
         else if tCode is 8 then
            -- answered in kind; then it is a lost connection like another
            __mqttWrite pId, __mqttWsFrame(8, tBody)
            put "closed the WebSocket" & __mqttWsWhy(tBody) into tWhy
            exit repeat
         else if tCode is not 10 then
            put "sent a WebSocket frame of a kind that does not exist" into tWhy
            exit repeat
         end if
         if not __mqttOn(pId, tSock) then exit __mqttWsIn
         next repeat
      end if
      -- a data frame
      if tCode is 0 and not sMqttC[pId]["wsOpen"] then
         put "continued a WebSocket message that was never begun" into tWhy
      else if tCode is 2 and sMqttC[pId]["wsOpen"] then
         put "began a WebSocket message inside another" into tWhy
      else if tCode is 0 or tCode is 2 then
         put empty into tWhy
      else if tCode is 1 then
         put "sent text over the WebSocket; MQTT is binary" into tWhy
      else
         put "sent a WebSocket frame of a kind that does not exist" into tWhy
      end if
      if tWhy is not empty then exit repeat
      put not tFin into sMqttC[pId]["wsOpen"]
      add tHead to tPos
      put tSize into sMqttC[pId]["wsLeft"]
   end repeat
   if tWhy is not empty then
      if __mqttOn(pId, tSock) then __mqttDown pId, tHost && tWhy
      exit __mqttWsIn
   end if
   if tPos <= tHave then put byte tPos to tHave of tBuf into sMqttC[pId]["wsBuf"]
end __mqttWsIn

--------------------------------------------------------------------------
-- In a web page: the browser's own WebSocket
--------------------------------------------------------------------------

-- The page's side, installed once as window.oxtMqttWeb. The browser's
-- WebSocket events are QUEUED there and taken by the housekeeping timer,
-- never delivered by calling into the engine: every handler of yours
-- still runs from the engine's own loop, in order. Bytes cross as base64,
-- so nothing a broker sends can change the JavaScript that carries it.
private function __mqttWebSource
   return "(function(){if(window.oxtMqttWeb)return 'ok';" & \
         "var M={n:0,s:{},q:[]};" & \
         "M.b=function(a){var u=new Uint8Array(a),r='';" & \
         "for(var i=0;i<u.length;i+=8192){r+=String.fromCharCode.apply(null,u.subarray(i,i+8192));}" & \
         "return btoa(r);};" & \
         "M.e=function(e){return 'error:'+String(e&&e.message||e).replace(/\s+/g,' ');};" & \
         "M.open=function(x){var id=++M.n,w;" & \
         "try{w=new WebSocket(atob(x),'mqtt');}catch(e){return M.e(e);}" & \
         "w.binaryType='arraybuffer';M.s[id]=w;" & \
         "w.onopen=function(){M.q.push(id+' open');};" & \
         "w.onmessage=function(e){if(typeof e.data==='string'){M.q.push(id+' text');}else{M.q.push(id+' data '+M.b(e.data));}};" & \
         "w.onerror=function(){M.q.push(id+' error');};" & \
         "w.onclose=function(e){M.q.push(id+' close '+e.code);delete M.s[id];};" & \
         "return 'id:'+id;};" & \
         "M.send=function(id,x){var w=M.s[id];if(!w)return 'gone';" & \
         "try{var a=atob(x),u=new Uint8Array(a.length);for(var i=0;i<a.length;i++){u[i]=a.charCodeAt(i);}" & \
         "for(i=0;i<u.length;i+=" & kMqttFrameBytes & "){w.send(u.subarray(i,i+" & kMqttFrameBytes & "));}return 'ok';}catch(e){return M.e(e);}};" & \
         "M.poll=function(){var r=M.q.join('\n');M.q=[];return r;};" & \
         "M.close=function(id){var w=M.s[id];if(!w)return 'gone';delete M.s[id];" & \
         "w.onopen=w.onmessage=w.onerror=w.onclose=null;" & \
         "try{w.close(1000);}catch(e){}return 'ok';};" & \
         "window.oxtMqttWeb=M;return 'ok';})()"
end __mqttWebSource

-- Runs one piece of JavaScript in the page and returns its value as text,
-- or "error:" and the reason.
private function __mqttWebCall pJs
   local tErr, tAnswer
   try
      if sMqttWebReady is not true then
         do __mqttWebSource() as "javascript"
         put the result into tAnswer
         if tAnswer is not "ok" then return "error:the page's WebSocket helper could not be installed (" & tAnswer & ")"
         put true into sMqttWebReady
      end if
      do pJs as "javascript"
      put the result into tAnswer
   catch tErr
      return "error:JavaScript is not available (" & line 1 of tErr & ")"
   end try
   return tAnswer
end __mqttWebCall

private command __mqttWebOpen pId
   local tUrl, tAnswer, tSock
   if sMqttC[pId]["secure"] then
      put "wss://" into tUrl
   else
      put "ws://" into tUrl
   end if
   put sMqttC[pId]["host"] & ":" & sMqttC[pId]["port"] & sMqttC[pId]["path"] after tUrl
   put __mqttWebCall("window.oxtMqttWeb.open('" & __mqttB64(textEncode(tUrl, "UTF-8")) & "')") into tAnswer
   if tAnswer begins with "id:" then
      put "web:" & (char 4 to -1 of tAnswer) into tSock
      put tSock into sMqttC[pId]["socket"]
      put pId into sMqttSock[tSock]
      __mqttNote pId, "--", "the browser is connecting to" && sMqttC[pId]["shown"]
   else
      -- no second try: the browser has said why
      put true into sMqttC[pId]["quick"]
      __mqttDown pId, "the browser would not open the WebSocket (" & (char 7 to -1 of tAnswer) & ")"
   end if
end __mqttWebOpen

private command __mqttWebSend pId, pBytes
   local tSock, tAnswer
   put sMqttC[pId]["socket"] into tSock
   put __mqttWebCall("window.oxtMqttWeb.send(" & (char 5 to -1 of tSock) & ",'" & __mqttB64(__mqttBytes(pBytes)) & "')") into tAnswer
   if tAnswer is not "ok" and __mqttOn(pId, tSock) then
      __mqttDown pId, "the browser could not send (" & tAnswer & ")"
   end if
end __mqttWebSend

-- Takes what the page's WebSockets have queued since the last look.
private command __mqttWebPoll
   local tEvents, tLine, tSock, tId, tErr
   if sMqttWebReady is not true then exit __mqttWebPoll
   put __mqttWebCall("window.oxtMqttWeb.poll()") into tEvents
   if tEvents is empty or tEvents begins with "error:" then exit __mqttWebPoll
   repeat for each line tLine in tEvents
      put "web:" & word 1 of tLine into tSock
      put sMqttSock[tSock] into tId
      if tId is empty then next repeat
      if not __mqttOn(tId, tSock) then next repeat
      switch word 2 of tLine
         case "open"
            if sMqttC[tId]["state"] is "connecting" then
               put "handshaking" into sMqttC[tId]["state"]
               __mqttSendConnect tId
            end if
            break
         case "data"
            try
               __mqttFeed tId, base64Decode(word 3 of tLine)
            catch tErr
               if __mqttOn(tId, tSock) then __mqttDown tId, "internal error while reading (" & line 1 of tErr & ")"
            end try
            break
         case "text"
            __mqttDown tId, "the broker sent text over the WebSocket; MQTT is binary"
            break
         case "close"
            -- The reasons are worded as a socket's are (mqttSocketClosed),
            -- so an app reads the same text wherever it runs.
            switch sMqttC[tId]["state"]
               case "connecting"
                  -- the browser tells a page nothing more than this
                  put true into sMqttC[tId]["quick"]
                  __mqttDown tId, "the browser could not connect to" && sMqttC[tId]["shown"] && "(it gives no reason: the broker must take WebSockets on that port, its certificate must be one the browser trusts, and a page served over https reaches only wss:// addresses)"
                  break
               case "handshaking"
                  __mqttDown tId, sMqttC[tId]["host"] && "closed the connection instead of accepting it"
                  break
               default
                  -- 1000, 1005 and 1006 say only that it closed
                  if word 3 of tLine is among the items of "1000,1005,1006" or word 3 of tLine is not an integer then
                     __mqttDown tId, "the broker closed the connection"
                  else
                     __mqttDown tId, "the broker closed the connection (WebSocket close code" && word 3 of tLine & ")"
                  end if
            end switch
            break
      end switch
   end repeat
end __mqttWebPoll

-- <<< END EMBEDDED LIBRARIES <<<

-- Bump when the generated UI changes so a saved stack rebuilds its controls.
constant kMdUiVersion = "mqtt-desk-1"
constant kMdDeviceMs = 2000
constant kMdLogLines = 200
constant kMdLampOn = "255,196,58"
constant kMdLampOff = "203,210,222"

local sMyStack        -- the stack's short name: every delayed message pins it
local sBase           -- this run's topics all begin with it
local sDesk           -- the desk's client number, or empty
local sDeskAddress    -- the address it was given: the device uses it too
local sDevice         -- the pretend device's client number, or empty
local sDeviceGen      -- the device's clock; a tick of an earlier one dies
local sDeviceMsg      -- the clock's pending message, to cancel it by
local sLampIsOn       -- the DEVICE's own truth
local sDeskLamp       -- what the desk was last told: ON, OFF or empty
local sDeskTemp       -- the last temperature the desk was told
local sDeskStatus     -- online, offline or empty
local sFilter         -- the filter the log is subscribed to, or empty

-- ==== SUITE UI KIT v2 BEGIN (verbatim copy; master: tools/ui-kit.livecodescript; gate: tools/check-ui-kit-drift.py) ====
-- The family look as one carried block: the kit owns colors, chrome, and
-- control construction; the adopting demo owns layout (explicit rects) and
-- logic. Builders are idempotent (create-if-missing), so a rebuild on
-- reopen is safe. Do not edit this block in place: change the master and
-- re-carry it.
constant kUiBg = "240,242,246"
constant kUiCard = "255,255,255"
constant kUiCardLine = "225,229,236"
constant kUiAccent = "44,90,160"
constant kUiAccentText = "255,255,255"
constant kUiAccentSub = "199,216,241"
constant kUiInk = "28,34,46"
constant kUiInkSoft = "95,104,118"
constant kUiMuted = "138,146,158"
constant kUiOk = "23,128,63"
constant kUiWarn = "150,110,40"
constant kUiBad = "176,58,46"
constant kUiFieldLine = "203,210,222"
constant kUiCodeBg = "244,246,250"
constant kUiCodeLine = "210,217,229"

-- The platform's own terminal face for codes, keys, tables and logs, so
-- the monospace surfaces look native instead of typewriter-Courier. A
-- missing face substitutes the engine default - a soft, safe failure.
function uiMonoFont
   if the platform is "MacOS" then
      return "Menlo"
   else if the platform is "Win32" then
      return "Consolas"
   end if
   return "DejaVu Sans Mono"
end uiMonoFont

-- The window chrome every adopter shares: stack size, page ground, the
-- title band, and the one status line under it (write it with uiStatus).
-- pBandH is optional (default 30); a taller band leaves room for an
-- adopter's tagline or status pill, placed by the adopter.
command uiChrome pTitle, pWidth, pHeight, pBandH
   local tFH
   if pBandH is empty then
      put 30 into pBandH
   end if
   set the width of this stack to pWidth
   set the height of this stack to pHeight
   -- The page ground has NO text colour, on purpose: every control on the
   -- card inherits one, and a native push button's face is the theme's -
   -- dark in the dark appearance - so kUiInk here would put dark words on
   -- it. Each builder below that puts words on a colour of the kit's sets
   -- their colour itself (tools/check-ui-kit-text-colour.py holds that).
   set the backgroundColor of this card to kUiBg
   set the title of this stack to pTitle
   uiGfx "uiBand", "0,0," & pWidth & "," & pBandH
   set the style of graphic "uiBand" to "rectangle"
   set the filled of graphic "uiBand" to true
   set the backgroundColor of graphic "uiBand" to kUiAccent
   set the lineSize of graphic "uiBand" to 0
   uiLabel "uiTitle", "  " & pTitle, "0,0," & pWidth & "," & pBandH, 15
   set the foregroundColor of field "uiTitle" to kUiAccentText
   set the textStyle of field "uiTitle" to "bold"
   -- center the title on the band midline by MEASURED height (never guess
   -- font metrics - the family's OXT passes clipped hand-sized labels)
   put the formattedHeight of field "uiTitle" into tFH
   if tFH > 0 and tFH < pBandH then
      set the height of field "uiTitle" to tFH
      set the top of field "uiTitle" to ((pBandH - tFH) div 2)
   end if
   uiLabel "uiStatus", empty, "16," & (pBandH + 4) & "," & (pWidth - 16) & "," & (pBandH + 22), 11
end uiChrome

-- The status line, colored by what it reports: "ok", "warn", "bad", or
-- anything else for neutral/muted. Demos route probe results through this
-- so a stack that cannot run says so in red, at the top, immediately.
command uiStatus pText, pKind
   -- PIN THE STACK, THEN CHECK THE FIELD EXISTS. Both halves were missing and
   -- both are load-bearing on a TIMER-driven call.
   --
   -- An unqualified `field "uiStatus"` resolves against the DEFAULTSTACK, not
   -- against the stack whose script is running. Inside openStack those are the
   -- same thing, which is why every demo's startup status line always worked.
   -- A handler arriving from `send ... in` has no such guarantee: with a second
   -- stack in front, the write lands in the wrong stack or resolves to nothing.
   --
   -- THE PIN RESTS ON THE DOCUMENTED RESOLUTION RULE, NOT ON A THROW WE SAW.
   -- This comment used to cite enet-lan-chat's once-a-second dashboard throwing
   -- "Chunk: error in object expression" REPEATEDLY on 2026-08-18, and dht-chat
   -- hiding the same fault behind a guard. Neither half held up: that throw was
   -- the ARGUMENT at the call site (`the number of keys of sPeers`, which does
   -- not parse - OXT-ENGINE-NOTES 1.7) and never reached uiStatus at all, and
   -- the guard credited to the kit was dht-chat's own wxSetStatus wrapper - the
   -- master had no existence check until the same commit that added this pin.
   -- What a guarded call site WOULD do if the defaultStack diverged is fail
   -- silently, which is the argument for a gate rather than for more guards.
   -- See OXT-ENGINE-NOTES 5.3, now classed DOCUMENTED.
   --
   -- The pin is holde-em's idiom, engine-proven there, and its comment names
   -- this exact hazard. The existence check stays as well: a demo may call the
   -- status line before its chrome is built, and a cosmetic line must never
   -- take down a poll chain.
   set the defaultStack to the short name of this stack
   if there is no field "uiStatus" then
      exit uiStatus
   end if
   put pText into field "uiStatus"
   if pKind is "ok" then
      set the foregroundColor of field "uiStatus" to kUiOk
   else if pKind is "warn" then
      set the foregroundColor of field "uiStatus" to kUiWarn
   else if pKind is "bad" then
      set the foregroundColor of field "uiStatus" to kUiBad
   else
      set the foregroundColor of field "uiStatus" to kUiInkSoft
   end if
end uiStatus

-- A static caption at a FIXED rect (idempotent, borderless, transparent).
-- Use uiWrap instead when the text may wrap or the exact height matters.
command uiLabel pName, pText, pRect, pSize
   if there is no field pName then
      create field
      set the name of the last field to pName
   end if
   set the rect of field pName to pRect
   set the lockText of field pName to true
   set the borderWidth of field pName to 0
   set the opaque of field pName to false
   set the threeD of field pName to false
   set the textSize of field pName to pSize
   set the foregroundColor of field pName to kUiInk
   put pText into field pName
end uiLabel

-- A caption FIT to its measured text height (top pinned). The fit does
-- double duty: it prevents clipping (hand-sized rects clipped text on a
-- real Windows pass), and it makes `the height of field` equal the TEXT
-- height, which midline centering relies on. GUARD: only resize on a sane
-- measurement - a 0/blank formattedHeight (possible before the window is
-- fully realized) would collapse the label. Empty labels are skipped
-- (they receive their text later).
command uiWrap pName, pText, pRect, pSize
   local tOldDelim, tTop, tFH
   uiLabel pName, pText, pRect, pSize
   if pText is not empty then
      put the itemDelimiter into tOldDelim
      set the itemDelimiter to comma
      put item 2 of pRect into tTop
      set the itemDelimiter to tOldDelim
      put the formattedHeight of field pName into tFH
      if tFH > 0 then
         set the height of field pName to tFH
         set the top of field pName to tTop
      end if
   end if
end uiWrap

-- A small, muted caption (hints, toggle descriptions, empty states).
command uiCap pName, pText, pRect
   uiWrap pName, pText, pRect, 10
   set the foregroundColor of field pName to kUiMuted
end uiCap

-- A numbered bold section header with a hairline divider placed below the
-- label's ACTUAL (fit-to-text) bottom, so it tracks the real header
-- height on any platform's line metrics.
command uiSection pName, pText, pRect
   local tOldDelim, tL, tR, tB
   uiWrap pName, pText, pRect, 13
   set the textStyle of field pName to "bold"
   put the itemDelimiter into tOldDelim
   set the itemDelimiter to comma
   put item 1 of pRect into tL
   put item 3 of pRect into tR
   set the itemDelimiter to tOldDelim
   put the bottom of field pName into tB
   uiGfx (pName & "Line"), (tL & comma & (tB + 1) & comma & tR & comma & (tB + 2))
   set the style of graphic (pName & "Line") to "rectangle"
   set the filled of graphic (pName & "Line") to true
   set the backgroundColor of graphic (pName & "Line") to kUiCardLine
   set the lineSize of graphic (pName & "Line") to 0
end uiSection

-- A one-line entry field, mono and flat ("modern input" chrome instead of
-- the engine's sunken-3D default), because hex, addresses and paths are
-- what this suite's demos edit.
command uiInput pName, pRect
   if there is no field pName then
      create field
      set the name of the last field to pName
   end if
   set the rect of field pName to pRect
   set the lockText of field pName to false
   set the traversalOn of field pName to true
   set the threeD of field pName to false
   set the borderWidth of field pName to 1
   set the borderColor of field pName to kUiFieldLine
   set the opaque of field pName to true
   -- SAY THE TEXT COLOUR. Left unset it is the system theme's, and a dark
   -- theme's is white: white words on the white this builder paints (seen on
   -- Windows, 2026-11-20, in a log and under two checkboxes).
   set the foregroundColor of field pName to kUiInk
   set the backgroundColor of field pName to kUiCard
   -- 4-item margins form ONLY: OXT ignored the single-number form on a
   -- real engine pass
   set the margins of field pName to "6,6,6,6"
   set the textSize of field pName to 11
   set the textFont of field pName to uiMonoFont()
end uiInput

-- A read-only output/log area: mono, flat, scrolling, hairline-bordered.
command uiArea pName, pRect
   if there is no field pName then
      create field
      set the name of the last field to pName
   end if
   set the rect of field pName to pRect
   set the lockText of field pName to true
   set the traversalOn of field pName to false
   set the threeD of field pName to false
   set the borderWidth of field pName to 1
   set the borderColor of field pName to kUiCardLine
   set the opaque of field pName to true
   set the backgroundColor of field pName to kUiCard
   -- and its words, for uiInput's reason: never the theme's
   set the foregroundColor of field pName to kUiInk
   set the margins of field pName to "6,6,6,6"
   set the vScrollbar of field pName to true
   set the textSize of field pName to 10
   set the textFont of field pName to uiMonoFont()
end uiArea

-- A row-selectable table: uiArea plus list behavior and tab stops
-- ("230,340"-style comma lists). Pair it with a uiLabel header carrying
-- the same tabStops, set by the adopter.
command uiTable pName, pRect, pTabStops
   uiArea pName, pRect
   set the listBehavior of field pName to true
   if pTabStops is not empty then
      set the tabStops of field pName to pTabStops
   end if
end uiTable

command uiButton pName, pLabel, pRect
   if there is no button pName then
      create button
      set the name of the last button to pName
   end if
   set the rect of button pName to pRect
   set the label of button pName to pLabel
end uiButton

-- A script-managed checkbox: autoHilite OFF because the family drives
-- toggle state from script locals (a mode the environment cannot honour
-- must never stay silently armed - the quickshare pill lesson), so the
-- hilite is set explicitly by the adopter's state machine.
command uiCheckbox pName, pLabel, pRect
   uiButton pName, pLabel, pRect
   set the style of button pName to "checkbox"
   set the autoHilite of button pName to false
   -- its label sits on the adopter's card, which the kit paints white: the
   -- theme's text colour (white, under a dark theme) must not reach it
   set the foregroundColor of button pName to kUiInk
end uiCheckbox

-- Create-or-reuse a named graphic: the chrome layer (cards, pills,
-- dividers, drop targets). Created BEFORE the controls that sit on it, so
-- it stays behind them in z-order. roundRect + antialiased by default;
-- callers restyle.
command uiGfx pName, pRect
   if there is no graphic pName then
      create graphic
      set the name of the last graphic to pName
   end if
   set the rect of graphic pName to pRect
   set the style of graphic pName to "roundRect"
   set the antialiased of graphic pName to true
end uiGfx

-- A dashboard card: a rounded, hairline-bordered, softly shadowed panel
-- placed BEHIND a group of controls. It only groups visually; clicks on
-- it fall through to the adopter's `default: pass mouseUp`.
command uiPanel pName, pRect
   local tShadow, tErr
   uiGfx pName, pRect
   set the roundRadius of graphic pName to 14
   set the filled of graphic pName to true
   set the backgroundColor of graphic pName to kUiCard
   set the lineSize of graphic pName to 1
   -- a graphic strokes its outline in the foregroundColor; borderColor is
   -- set too so whichever the engine honours, the hairline lands
   set the foregroundColor of graphic pName to kUiCardLine
   set the borderColor of graphic pName to kUiCardLine
   -- soft drop shadow is an LC-9-era feature, so it is a PURE
   -- enhancement: an engine without it just skips it (the try) and the
   -- hairline still separates the card from the page
   try
      put "90,98,114" into tShadow["color"]
      put 30 into tShadow["opacity"]
      put 10 into tShadow["size"]
      put 0 into tShadow["spread"]
      put 2 into tShadow["distance"]
      put 90 into tShadow["angle"]
      set the dropShadow of graphic pName to tShadow
   catch tErr
   end try
end uiPanel

-- A status pill: rounded chip + centered label, colored by state kind -
-- "ok" green, "wait" amber, "bad" red, anything else the muted on-band
-- blue. The adopter repaints it from ONE place so its handlers cannot
-- disagree about the colors (the nocloud Tor-pill discipline).
command uiPill pName, pText, pRect, pKind
   local tOldDelim, tTop, tBot, tFH
   put the itemDelimiter into tOldDelim
   set the itemDelimiter to comma
   put item 2 of pRect into tTop
   put item 4 of pRect into tBot
   set the itemDelimiter to tOldDelim
   uiGfx (pName & "Bg"), pRect
   set the roundRadius of graphic (pName & "Bg") to (tBot - tTop)
   set the filled of graphic (pName & "Bg") to true
   set the lineSize of graphic (pName & "Bg") to 0
   if pKind is "ok" then
      set the backgroundColor of graphic (pName & "Bg") to "205,240,214"
   else if pKind is "wait" then
      set the backgroundColor of graphic (pName & "Bg") to "250,240,199"
   else if pKind is "bad" then
      set the backgroundColor of graphic (pName & "Bg") to "243,215,213"
   else
      set the backgroundColor of graphic (pName & "Bg") to "31,64,116"
   end if
   uiLabel pName, pText, pRect, 10
   set the textAlign of field pName to "center"
   if pKind is "ok" then
      set the foregroundColor of field pName to "22,101,52"
   else if pKind is "wait" then
      set the foregroundColor of field pName to "133,98,14"
   else if pKind is "bad" then
      set the foregroundColor of field pName to "135,44,38"
   else
      set the foregroundColor of field pName to kUiAccentSub
   end if
   -- center the label on the chip midline by measured height
   put the formattedHeight of field pName into tFH
   if tFH > 0 and tFH < (tBot - tTop) then
      set the height of field pName to tFH
      set the top of field pName to (tTop + ((tBot - tTop - tFH) div 2))
   end if
end uiPill

-- Click-to-copy feedback: flash the button's label to "Copied!" for
-- 1200 ms, then restore the real label (stashed in uRealLabel).
command uiCopyFlash pBtn
   if there is no button pBtn then
      exit uiCopyFlash
   end if
   if the uRealLabel of button pBtn is empty then
      set the uRealLabel of button pBtn to the label of button pBtn
   end if
   set the label of button pBtn to "Copied!"
   send ("uiCopyFlashReset" && quote & pBtn & quote) to me in 1200 milliseconds
end uiCopyFlash

command uiCopyFlashReset pBtn
   -- Pinned for the same reason uiStatus is: this one arrives 1200ms later by
   -- `send`, so the defaultStack is whatever is current THEN, not the stack
   -- that flashed the button. Its existence guard means the failure is silent
   -- rather than loud - the label just never comes back, or comes back on
   -- another stack's button - which is why it needed finding rather than
   -- reporting itself.
   set the defaultStack to the short name of this stack
   if there is no button pBtn then
      exit uiCopyFlashReset
   end if
   if the uRealLabel of button pBtn is not empty then
      set the label of button pBtn to the uRealLabel of button pBtn
   end if
end uiCopyFlashReset

-- The honesty/custody footer every demo carries: what the stack is, what
-- it is not, and its engine-evidence state.
command uiFooter pText, pRect
   uiWrap "uiFooter", pText, pRect, 11
   set the textStyle of field "uiFooter" to "italic"
   set the foregroundColor of field "uiFooter" to kUiMuted
end uiFooter
-- ---- contextual menus -------------------------------------------------------
--
-- A RIGHT-CLICK MENU, as one hidden popup button per menu.
--
-- The engine's contextual menu is a BUTTON whose style is "menu" and whose
-- menuMode is "popup": its text is the item list, one per line, `popup`
-- shows it at a point, and choosing an item sends `menuPick` with the item's
-- LABEL. The button needs no script - with no handler of its own the message
-- walks the hierarchy and arrives at the card and then the stack, which is
-- where an adopter's router already lives.
--
-- OPT-IN, AND THAT IS DELIBERATE. This block is carried byte-identical by
-- every demo in the suite, so a kit that BUILT a menu would change eighteen
-- stacks to serve one. Nothing here runs unless an adopter calls
-- uiContextMenu, and a demo that never does is unchanged in behaviour.
--
-- NONE OF THIS HAS RUN ON AN ENGINE. `popup`, `menuMode` and `menuPick` are
-- documented LiveCode and OpenXTalk is a fork of it, but this suite has never
-- exercised a menu and the headless runners model no mouse button at all - so
-- an adopter's right-click handler belongs in a `try`, and losing the menu
-- must never cost the ordinary click. uiPopupMenu answers whether it worked
-- rather than throwing, so the caller can decide.

command uiContextMenu pName, pItems
   -- One hidden popup button, created once and refilled on every call so a
   -- menu can change with the screen it belongs to. The rect is small and
   -- inside the window because a stack's controls are measured by
   -- tools/check-stack-size.py whether they are visible or not.
   if there is no button pName then
      -- THE KIT'S OWN IDIOM, and not `create button pName`. Every other
      -- builder in this block creates the control unnamed and then names the
      -- last one, which is the spelling the family's headless runners model
      -- and the one every adopter has already been through an engine with.
      create button
      set the name of the last button to pName
   end if
   set the style of button pName to "menu"
   set the menuMode of button pName to "popup"
   set the text of button pName to pItems
   set the rect of button pName to "2,2,18,18"
   set the visible of button pName to false
end uiContextMenu

function uiPopupMenu pName
   -- WHICH menu, recorded before it opens. menuPick carries the item's label
   -- and nothing else, so an adopter with two menus would otherwise have to
   -- keep every label in the stack globally unique - a constraint that is
   -- invisible until the day two screens both want "Copy".
   --
   -- Answers true or false rather than throwing: on an engine without popup
   -- menus the right thing is for the click to do nothing, not for the
   -- adopter's mouseDown to die.
   local tError
   if there is no button pName then
      return false
   end if
   set the uUiMenu of this stack to pName
   try
      popup button pName at the clickLoc
   catch tError
      set the uUiMenu of this stack to empty
      return false
   end try
   return true
end uiPopupMenu

function uiMenuSource
   -- The name of the menu the last menuPick came from.
   return the uUiMenu of this stack
end uiMenuSource

-- ==== SUITE UI KIT v2 END ====

-- ---- the stack's own messages --------------------------------------------------
on openStack
   mdBuild
   mdStart
   -- LAST, not first: the check reads the state mdStart establishes.
   mdScRun
end openStack

on closeStack
   -- quietly: the window is going away, and nothing may be sent to it
   put empty into sDesk
   put empty into sDevice
   mdStopClock
   mqttDisconnectAll
end closeStack

on mouseUp
   switch the short name of the target
      case "mdConnect"
         mdConnect
         break
      case "mdDisconnect"
         mdDisconnect
         break
      case "mdPlug"
         mdPlug
         break
      case "mdUnplug"
         mdUnplug
         break
      case "mdLamp"
         mdSwitchLamp
         break
      case "mdSubscribe"
         mdSubscribe
         break
      case "mdUnsubscribe"
         mdUnsubscribe
         break
      case "mdRetain"
         set the hilite of button "mdRetain" to not (the hilite of button "mdRetain")
         break
      case "mdPublish"
         mdPublish
         break
      default
         pass mouseUp
   end switch
end mouseUp

-- ---- self-building UI (idempotent; rebuilds on a version bump) -----------------
command mdBuild
   if the uMdUiVersion of this stack is kMdUiVersion and there is a field "mdLog" then
      exit mdBuild
   end if
   mdClearGeneratedUI
   lock screen
   uiChrome "MQTT Desk - mqttxt talking to a broker", 900, 600
   -- the cards first: they sit behind what is put on them
   uiPanel "mdPanelA", "16,112,440,412"
   uiPanel "mdPanelB", "456,112,884,412"
   uiPanel "mdPanelC", "16,424,884,520"

   uiInput "mdAddress", "16,58,520,84"
   uiButton "mdConnect", "Connect", "530,58,630,84"
   uiButton "mdDisconnect", "Disconnect", "640,58,740,84"
   uiPill "mdPill", "not connected", "752,60,884,82", empty
   uiCap "mdAddressCap", "A broker's address: mqtt://, mqtts://, ws:// or wss://, with user:password@ before the host when it asks for them.", "16,90,884,106"

   uiSection "mdHeadA", "1  A lamp and a thermometer", "30,122,426,142"
   uiCap "mdDeviceCap", "A pretend device lives in this stack, as a second client. Plug it in, and the desk reads it through the broker.", "30,150,426,180"
   uiButton "mdPlug", "Plug the device in", "30,186,190,212"
   uiButton "mdUnplug", "Pull its plug", "200,186,330,212"
   uiLabel "mdDeviceSays", "The device is not plugged in.", "30,222,426,240", 11
   uiLabel "mdTemp", "--.-", "30,250,240,306", 40
   set the textStyle of field "mdTemp" to "bold"
   uiCap "mdTempCap", "attic temperature, in degrees", "30,310,240,326"
   uiGfx "mdLampGfx", "296,246,360,310"
   set the style of graphic "mdLampGfx" to "oval"
   set the filled of graphic "mdLampGfx" to true
   set the lineSize of graphic "mdLampGfx" to 1
   set the foregroundColor of graphic "mdLampGfx" to kUiFieldLine
   set the backgroundColor of graphic "mdLampGfx" to kMdLampOff
   uiCap "mdLampCap", "desk lamp: no word yet", "256,314,400,330"
   set the textAlign of field "mdLampCap" to "center"
   uiButton "mdLamp", "Switch the lamp", "262,336,400,362"
   uiCap "mdTopicsCap", empty, "30,374,426,404"

   uiSection "mdHeadB", "2  Everything that arrives", "470,122,870,142"
   uiInput "mdFilter", "470,150,700,176"
   uiButton "mdSubscribe", "Subscribe", "708,150,790,176"
   uiButton "mdUnsubscribe", "Stop", "796,150,870,176"
   uiArea "mdLog", "470,184,870,400"

   uiSection "mdHeadC", "3  Say something", "30,434,870,454"
   uiInput "mdTopic", "30,462,330,488"
   uiInput "mdMessage", "338,462,650,488"
   uiCheckbox "mdRetain", "keep it (retained)", "658,462,790,488"
   uiButton "mdPublish", "Publish", "796,462,870,488"
   uiCap "mdPublishCap", "A topic, and what to say. Retained: the broker keeps it for whoever subscribes later.", "30,494,870,510"

   uiFooter \
         "This stack connects only to the address you type, when you press Connect, and says only what the three cards show." \
         & " The device is pretend; the MQTT is real. The library and this window have run on engines, and in the IDE on Linux;" \
         & " in the IDE on Windows and a Mac: verified statically; needs an OXT pass.", \
         "16,530,884,590"
   set the uMdUiVersion of this stack to kMdUiVersion
   unlock screen
end mdBuild

command mdClearGeneratedUI
   local tI, tName
   lock screen
   repeat with tI = the number of fields of this card down to 1
      put the short name of field tI of this card into tName
      if tName begins with "md" or tName begins with "ui" then
         delete field tI of this card
      end if
   end repeat
   repeat with tI = the number of buttons of this card down to 1
      put the short name of button tI of this card into tName
      if tName begins with "md" then
         delete button tI of this card
      end if
   end repeat
   repeat with tI = the number of graphics of this card down to 1
      put the short name of graphic tI of this card into tName
      if tName begins with "md" or tName begins with "ui" then
         delete graphic tI of this card
      end if
   end repeat
   unlock screen
end mdClearGeneratedUI

-- ---- starting ------------------------------------------------------------------
command mdStart
   local tHex
   put the short name of me into sMyStack
   mdForget
   put empty into sDevice
   put 0 into sDeviceGen
   put empty into sDeviceMsg
   put false into sLampIsOn
   -- six characters of this run's own, so that two desks on one broker
   -- have two lamps
   put toLower(format("%06x", random(16777215))) into tHex
   put "mqttxt-demo/" & tHex into sBase
   if field "mdAddress" is empty then put "mqtt://127.0.0.1:1883" into field "mdAddress"
   put sBase & "/#" into field "mdFilter"
   put sBase & "/hello" into field "mdTopic"
   put "hello from the desk" into field "mdMessage"
   put empty into field "mdLog"
   set the hilite of button "mdRetain" to false
   put "This run's topics: " & sBase & "/attic/temperature, /lamp/state, /lamp/set and /status." into field "mdTopicsCap"
   mdRender
   uiStatus "Ready. Type your broker's address and press Connect (" & mqttVersion() & ").", empty
end mdStart

-- ---- the desk ------------------------------------------------------------------
command mdConnect
   local tOpts, tRefusal, tInfo
   set the defaultStack to sMyStack
   -- A mistake in the address is said before anything is touched: a
   -- connection that is up stays up.
   put mqttAddressInfo(field "mdAddress") into tInfo
   if tInfo["error"] is not empty then
      uiStatus tInfo["error"], "bad"
      exit mdConnect
   end if
   if sDesk is not empty then
      -- starting over: what the client before this one still has to say
      -- (its goodbye) is not the desk's business any more
      mdDisconnect
      mdForget
   end if
   put "mqtt-desk-" & (char -6 to -1 of sBase) into tOpts["clientId"]
   put field "mdAddress" into sDeskAddress
   mqttConnect sDeskAddress, tOpts
   put the result into tRefusal
   if tRefusal is not empty then
      mdRender
      uiStatus tRefusal, "bad"
      exit mdConnect
   end if
   put it into sDesk
   -- Asked for before the connection is up: mqttxt keeps what is asked
   -- and sends it when the broker has said yes, and again after every
   -- reconnection. Each filter names the handler that gets its messages.
   mqttSubscribe sDesk, sBase & "/attic/temperature", 0, "mdTempArrived"
   mqttSubscribe sDesk, sBase & "/lamp/state", 1, "mdLampArrived"
   mqttSubscribe sDesk, sBase & "/status", 1, "mdStatusArrived"
   mdSubscribe
   mdRender
   uiStatus "Connecting to " & mdShownAddress(sDesk) & " ...", empty
end mdConnect

command mdDisconnect
   set the defaultStack to sMyStack
   if sDevice is not empty then mdUnplug
   if sDesk is not empty then
      -- mqttDisconnected follows, and tidies up there
      mqttDisconnect sDesk
   end if
end mdDisconnect

-- No broker, and none on its way: before Connect, and after a broker has
-- refused the desk, which mqttxt takes as its last word.
function mdNoBroker
   return sDesk is empty or mqttState(sDesk) is "closed"
end mdNoBroker

-- What the desk knew of its broker, its own number there included.
command mdForget
   put empty into sDesk
   put empty into sDeskAddress
   put empty into sFilter
   put empty into sDeskLamp
   put empty into sDeskTemp
   put empty into sDeskStatus
end mdForget

-- The log's own subscription: whatever the filter field says. It names no
-- handler, so its messages go to mqttMessage.
command mdSubscribe
   local tWanted, tRefusal
   set the defaultStack to sMyStack
   if mdNoBroker() then
      uiStatus "Connect first: a subscription is made at a broker.", "warn"
      exit mdSubscribe
   end if
   put word 1 to -1 of field "mdFilter" into tWanted
   if sFilter is not empty and sFilter is not tWanted then mqttUnsubscribe sDesk, sFilter
   mqttSubscribe sDesk, tWanted, 0
   put the result into tRefusal
   if tRefusal is not empty then
      put empty into sFilter
      uiStatus tRefusal, "bad"
      exit mdSubscribe
   end if
   put tWanted into sFilter
   uiStatus "The log lists what matches " & tWanted & ".", empty
end mdSubscribe

command mdUnsubscribe
   set the defaultStack to sMyStack
   if sDesk is empty or sFilter is empty then
      uiStatus "The log is not subscribed to anything.", empty
      exit mdUnsubscribe
   end if
   mqttUnsubscribe sDesk, sFilter
   uiStatus "The log no longer lists what matches " & sFilter & ".", empty
   put empty into sFilter
end mdUnsubscribe

command mdPublish
   local tTopic, tRefusal
   set the defaultStack to sMyStack
   if mdNoBroker() then
      uiStatus "Connect first: there is nobody to tell yet.", "warn"
      exit mdPublish
   end if
   put word 1 to -1 of field "mdTopic" into tTopic
   mqttPublish sDesk, tTopic, field "mdMessage", 1, the hilite of button "mdRetain"
   put the result into tRefusal
   if tRefusal is not empty then
      uiStatus tRefusal, "bad"
   else if mqttIsConnected(sDesk) then
      uiStatus "Published to " & tTopic & ".", "ok"
   else
      -- mqttxt keeps it, and sends it when the broker has said yes
      uiStatus "No connection just now. It goes to " & tTopic & " as soon as there is one.", "warn"
   end if
end mdPublish

-- The desk does not switch the lamp. It ASKS, on the lamp's set topic, and
-- paints the lamp only when the device has said what it did.
command mdSwitchLamp
   local tWanted, tRefusal
   set the defaultStack to sMyStack
   if mdNoBroker() then
      uiStatus "Connect first, then plug the device in.", "warn"
      exit mdSwitchLamp
   end if
   if sDeskLamp is "ON" then
      put "OFF" into tWanted
   else
      put "ON" into tWanted
   end if
   mqttPublish sDesk, sBase & "/lamp/set", tWanted, 1
   put the result into tRefusal
   if tRefusal is not empty then
      uiStatus tRefusal, "bad"
   else if not mqttIsConnected(sDesk) then
      uiStatus "No connection just now. The lamp is asked for " & tWanted & " as soon as there is one.", "warn"
   else if sDevice is empty then
      uiStatus "Asked for " & tWanted & " on " & sBase & "/lamp/set. No device is plugged in to hear it.", "warn"
   else
      uiStatus "Asked for " & tWanted & " on " & sBase & "/lamp/set.", empty
   end if
end mdSwitchLamp

-- ---- the pretend device ----------------------------------------------------------
command mdPlug
   local tOpts, tRefusal
   set the defaultStack to sMyStack
   if mdNoBroker() then
      uiStatus "Connect the desk first: the device uses the same address.", "warn"
      exit mdPlug
   end if
   if sDevice is not empty then
      uiStatus "The device is plugged in already.", empty
      exit mdPlug
   end if
   put "mqtt-desk-device-" & (char -6 to -1 of sBase) into tOpts["clientId"]
   -- THE LAST WILL: what the broker is to say for the device if it
   -- vanishes without a goodbye. Retained, so a desk that connects
   -- tomorrow still learns that the device is gone.
   put sBase & "/status" into tOpts["willTopic"]
   put "offline" into tOpts["willMessage"]
   put 1 into tOpts["willQos"]
   put true into tOpts["willRetain"]
   -- the desk's address, not the field: somebody may be typing there
   mqttConnect sDeskAddress, tOpts
   put the result into tRefusal
   if tRefusal is not empty then
      uiStatus tRefusal, "bad"
      exit mdPlug
   end if
   put it into sDevice
   mqttSubscribe sDevice, sBase & "/lamp/set", 1, "mdSetArrived"
   mdRender
   uiStatus "The device is plugged in. It connects as a client of its own.", empty
end mdPlug

-- Gone without a word: no DISCONNECT is sent, so the broker publishes the
-- will. (mqttDisconnect would say goodbye, and the will would be dropped.)
command mdUnplug
   set the defaultStack to sMyStack
   if sDevice is empty then
      uiStatus "No device is plugged in.", empty
      exit mdUnplug
   end if
   mdStopClock
   mqttDrop sDevice
   put empty into sDevice
   mdRender
   uiStatus "The plug is out, and the device said no goodbye. Now the broker speaks for it: its last will.", empty
end mdUnplug

-- The device's clock: a reading every two seconds while it is connected.
on mdDeviceTick pGen
   local tTemp
   set the defaultStack to sMyStack
   if pGen is not sDeviceGen or sDevice is empty then exit mdDeviceTick
   if mqttIsConnected(sDevice) then
      -- a slow wave round 21 degrees, with a little weather on it
      put 21 + 2.5 * sin(the seconds / 40) + (random(7) - 4) / 10 into tTemp
      mqttPublish sDevice, sBase & "/attic/temperature", format("%.1f", tTemp), 0
   end if
   send "mdDeviceTick" && sDeviceGen to me in kMdDeviceMs milliseconds
   put the result into sDeviceMsg
end mdDeviceTick

-- Stops the device's clock: the pending tick is cancelled, and one that
-- is already on its way finds another generation and dies.
command mdStopClock
   add 1 to sDeviceGen
   if sDeviceMsg is not empty then cancel sDeviceMsg
   put empty into sDeviceMsg
end mdStopClock

-- The device is told what to do with its lamp, and says what it did.
on mdSetArrived pClient, pTopic, pMessage
   if pClient is not sDevice then exit mdSetArrived
   if pMessage is "ON" then
      put true into sLampIsOn
   else if pMessage is "OFF" then
      put false into sLampIsOn
   else
      exit mdSetArrived
   end if
   mdDeviceReport
end mdSetArrived

command mdDeviceReport
   if sDevice is empty then exit mdDeviceReport
   if sLampIsOn then
      mqttPublish sDevice, sBase & "/lamp/state", "ON", 1, true
   else
      mqttPublish sDevice, sBase & "/lamp/state", "OFF", 1, true
   end if
end mdDeviceReport

-- ---- what mqttxt tells this stack ------------------------------------------------
-- Every one of these arrives later, from mqttxt's own timer, so each pins
-- the stack before it names a control (the suite's engine notes, 5.3).

on mqttConnected pClient, pSessionPresent
   set the defaultStack to sMyStack
   if pClient is sDesk then
      uiStatus "Connected to " & mdShownAddress(sDesk) & ".", "ok"
   else if pClient is sDevice then
      -- the device announces itself, says how its lamp is, and starts
      -- its clock
      mqttPublish sDevice, sBase & "/status", "online", 1, true
      mdDeviceReport
      mdStopClock
      send "mdDeviceTick" && sDeviceGen to me in 200 milliseconds
      put the result into sDeviceMsg
   end if
   mdRender
end mqttConnected

on mqttDisconnected pClient, pReason
   set the defaultStack to sMyStack
   if pClient is sDesk then
      if pReason is empty then
         -- asked for: the client is gone, and its number names nothing now
         mdForget
         uiStatus "Disconnected.", empty
      else
         uiStatus pReason & " Trying again by itself.", "warn"
      end if
   end if
   mdRender
end mqttDisconnected

on mqttError pClient, pError
   set the defaultStack to sMyStack
   if pClient is sDesk then
      uiStatus pError, "bad"
   else if pClient is sDevice then
      uiStatus "The device: " & pError, "bad"
   end if
   mdRender
end mqttError

on mdTempArrived pClient, pTopic, pMessage
   set the defaultStack to sMyStack
   put pMessage into sDeskTemp
   mdRender
end mdTempArrived

on mdLampArrived pClient, pTopic, pMessage
   set the defaultStack to sMyStack
   put pMessage into sDeskLamp
   mdRender
end mdLampArrived

on mdStatusArrived pClient, pTopic, pMessage
   set the defaultStack to sMyStack
   put pMessage into sDeskStatus
   mdRender
end mdStatusArrived

-- Whatever the log's filter matched: one line each, the newest last.
on mqttMessage pClient, pTopic, pMessage, pInfo
   local tLine, tShown
   set the defaultStack to sMyStack
   if pClient is not sDesk then exit mqttMessage
   put pMessage into tShown
   replace return with " " in tShown
   replace tab with " " in tShown
   if the number of chars of tShown > 60 then put (char 1 to 57 of tShown) & "..." into tShown
   put the long time && pTopic & "  " & tShown into tLine
   if pInfo["retained"] is true then put "  (retained)" after tLine
   mdLog tLine
end mqttMessage

command mdLog pLine
   local tText, tCount
   set the defaultStack to sMyStack
   if there is no field "mdLog" then exit mdLog
   put field "mdLog" into tText
   if tText is empty then
      put pLine into tText
   else
      put return & pLine after tText
   end if
   put the number of lines of tText into tCount
   if tCount > kMdLogLines then put line (tCount - kMdLogLines + 1) to tCount of tText into tText
   put tText into field "mdLog"
   set the vScroll of field "mdLog" to the formattedHeight of field "mdLog"
end mdLog

-- ---- the picture, painted from one place -------------------------------------------
command mdRender
   local tState
   set the defaultStack to sMyStack
   if there is no field "mdTemp" then exit mdRender
   lock screen
   if sDesk is empty then
      uiPill "mdPill", "not connected", "752,60,884,82", empty
   else
      put mqttState(sDesk) into tState
      if tState is "connected" then
         uiPill "mdPill", "connected", "752,60,884,82", "ok"
      else if tState is "closed" then
         uiPill "mdPill", "refused", "752,60,884,82", "bad"
      else
         uiPill "mdPill", "connecting", "752,60,884,82", "wait"
      end if
   end if
   if sDeskTemp is empty then
      put "--.-" into field "mdTemp"
   else
      put sDeskTemp into field "mdTemp"
   end if
   if sDeskLamp is "ON" then
      set the backgroundColor of graphic "mdLampGfx" to kMdLampOn
      put "desk lamp: ON" into field "mdLampCap"
   else if sDeskLamp is "OFF" then
      set the backgroundColor of graphic "mdLampGfx" to kMdLampOff
      put "desk lamp: OFF" into field "mdLampCap"
   else
      set the backgroundColor of graphic "mdLampGfx" to kMdLampOff
      put "desk lamp: no word yet" into field "mdLampCap"
   end if
   if sDevice is empty then
      if sDeskStatus is "offline" then
         put "The broker says the device is OFFLINE: that is its last will." into field "mdDeviceSays"
      else
         put "The device is not plugged in." into field "mdDeviceSays"
      end if
   else if sDeskStatus is "online" then
      put "The device says it is online." into field "mdDeviceSays"
   else
      put "The device is plugged in, and connecting." into field "mdDeviceSays"
   end if
   unlock screen
end mdRender

-- A client's address as mqttxt shows it: without a user name or password.
function mdShownAddress pClient
   local tInfo
   put mqttInfo(pClient) into tInfo
   return tInfo["address"]
end mdShownAddress

-- ==== DEMO SELF-CHECK v1 BEGIN (verbatim copy; master: tools/demo-selfcheck.livecodescript; gate: tools/check-demo-selfcheck-drift.py) ====
-- The sentinel is a CONSTANT so the probe compares against one spelling; a
-- literal repeated at the write and the read is a check that can pass while
-- disagreeing with itself.
constant kScProbe = "self-check: delayed write reached the status line"
local sScLines          -- the whole block, kept so a Copy button has something
local sScPassed, sScFailed, sScSkipped
local sScLogField       -- the adopting demo's own log field, set by scBegin

command scBegin pLogField
   put pLogField into sScLogField
   put empty into sScLines
   put 0 into sScPassed
   put 0 into sScFailed
   put 0 into sScSkipped
   scLine "== boot self-check (nothing is hosted, connected, or bound) =="
end scBegin

-- Each line is LOGGED as it is made, not accumulated and flushed at the end.
-- The first draft did both - a flush after the synchronous half and another
-- after the probe - which printed every synchronous line twice.
command scLine pText
   put pText & return after sScLines
   -- pin the stack: scFinish reaches here from a `send ... in` tick, and the
   -- field is named unqualified (OXT-ENGINE-NOTES 5.3)
   set the defaultStack to the short name of this stack
   if sScLogField is empty or there is no field sScLogField then
      exit scLine
   end if
   put pText & return after field sScLogField
   set the vscroll of field sScLogField to the formattedHeight of field sScLogField
end scLine

command scAssert pName, pOk
   if pOk then
      add 1 to sScPassed
      scLine "PASS  " & pName
   else
      add 1 to sScFailed
      scLine "FAIL  " & pName
   end if
end scAssert

-- SKIP, never FAIL, for an absent extension: a missing member is an
-- environment, and only a present-and-broken member is a defect.
command scSkip pName, pReason
   add 1 to sScSkipped
   scLine "SKIP  " & pName & " (" & pReason & ")"
end scSkip

-- An empty value prints as nothing, which reads as a missing check rather than
-- an answer of empty; every observed value in a self-check goes through here.
-- This is the playLoudness lesson (OXT-ENGINE-NOTES 5.4) as a helper: a check
-- that reports only its own name costs a whole engine pass to diagnose.
function scShow pValue
   if pValue is empty then
      return "empty"
   end if
   return pValue
end scShow

-- Returns the comma-list of control names in pList that do not exist, or empty.
-- The adopter passes EVERY control name its own script references, derived from
-- the source rather than hand-picked: a missing control is not cosmetic, it is
-- the "Chunk: error in object expression" class, and finding it at boot beats
-- finding it when somebody clicks.
function scMissing pList
   local tName, tMissing, tC, tFound
   set the defaultStack to the short name of this stack
   repeat for each item tName in pList
      -- ALL FOUR CONTROL TYPES. The kit builds fields (uiLabel/uiWrap/uiCap/
      -- uiSection/uiInput/uiArea/uiTable), buttons (uiButton/uiCheckbox) AND
      -- GRAPHICS (uiGfx/uiPanel/uiPill). The first version of this asked only
      -- about fields and buttons, so every uiPill a demo builds - the Tor
      -- pills in both Quick Shares, for one - reported as a missing control on
      -- a stack where it exists.
      --
      -- AND IMAGES (2026-08-31), for the same reason one step further out. A
      -- demo may build a control the KIT does not: coinxt's wallet paints a
      -- QR into an image, which is the only way a BMP this family builds
      -- becomes something a phone can read. Registered and built, it reported
      -- as missing - found by coinxt/tools/check-wallet-boot.py, which boots
      -- the stack headlessly, so this one cost no engine time. The lesson is
      -- the one this block already carries twice: the list of types a demo
      -- can build is not the list of types the KIT builds.
      --
      -- AND EVERY CARD (2026-08-29). Unqualified `there is a field X` answers
      -- for the CURRENT card only (engine notes 5.6) - OBSERVED when
      -- riptide's five-card boot reported all 63 off-card controls missing
      -- from a stack where every one existed. A single-card demo walks its
      -- one card here, exactly the old behaviour.
      put false into tFound
      repeat with tC = 1 to the number of cards of this stack
         if there is a field tName of card tC \
               or there is a button tName of card tC \
               or there is a graphic tName of card tC \
               or there is an image tName of card tC then
            put true into tFound
            exit repeat
         end if
      end repeat
      if not tFound then
         put tName & comma after tMissing
      end if
   end repeat
   if tMissing is empty then
      return empty
   end if
   return char 1 to -2 of tMissing
end scMissing

-- Call LAST in <pfx>ScRun. It arms the probe below; 400ms lands it before the
-- usual 800ms dashboard tick, so nothing races for the status line.
--
-- SAY THAT THE REPORT IS UNFINISHED, for the reason the suite harness carries a
-- RUN NOT FINISHED trailer: a report that simply stops reads exactly like a
-- report that ended, and the difference cost that harness a round trip on
-- 2026-08-19. One line is cheaper than the ambiguity.
command scArmProbe
   scLine "      ...one delayed-write check still to come; the count line " \
         & "below it is the end of the block"
   send "scTickProbe" to me in 400 milliseconds
end scArmProbe

-- THE ONE CHECK THAT NEEDS A TIMER.
--
-- OXT-ENGINE-NOTES 5.3 says an unqualified control reference inside a delayed
-- handler resolves against THE DEFAULTSTACK, not the stack whose script is
-- running - and that entry is classed DOCUMENTED, not OBSERVED, because this
-- tree has never actually watched the unpinned form fail. It also names the run
-- that would settle it: open a second stack in front and let a `send ... in`
-- handler write an unqualified field.
--
-- So this probe READS the defaultStack before pinning and PRINTS what it found.
-- On an ordinary run that line is context. On a run with another window in front
-- it is the measurement 5.3 is missing, taken for free and at no risk, because
-- the pin lands immediately afterwards and the write is verified.
command scTickProbe
   local tWas, tPrev, tPrevColor, tGot, tErr
   put the defaultStack into tWas
   set the defaultStack to the short name of this stack
   if there is no field "uiStatus" then
      scSkip "a delayed handler writes the status line", "the chrome is not built"
      scFinish
      exit scTickProbe
   end if
   -- RESTORE THE COLOUR TOO, not just the text. uiStatus takes a KIND, and
   -- handing it back "ok" would repaint a "bad" line green - so a stack whose
   -- extension is missing would end this probe claiming to be fine.
   put field "uiStatus" into tPrev
   put the foregroundColor of field "uiStatus" into tPrevColor
   try
      uiStatus kScProbe, empty
      put field "uiStatus" into tGot
   catch tErr
      put "THREW:" && tErr into tGot
   end try
   uiStatus tPrev, empty
   set the foregroundColor of field "uiStatus" to tPrevColor
   scAssert "a delayed handler writes the status line " \
         & "(defaultStack on entry: " & scShow(tWas) & ")", (tGot is kScProbe)
   scFinish
end scTickProbe

command scFinish
   scLine "      " & sScPassed & " passed, " & sScFailed & " failed, " \
         & sScSkipped & " skipped - select this block and copy it into the " \
         & "OXT pass record"
   if sScFailed is 0 then
      scLine "      boot self-check GREEN (this is the single-machine claim; " \
            & "the live legs are the runbook's)"
      exit scFinish
   end if
   scLine "      boot self-check has FAILURES above - report them before " \
         & "running any live leg"
   -- ONLY ON FAILURE does this touch the status line, and the asymmetry is
   -- deliberate. Green, the demo's own "Ready ..." line is the more useful
   -- thing to be reading and the detail is in the log a few lines up. Red, the
   -- log may be on a tab nobody has clicked - so the one surface a person is
   -- certainly looking at has to say so. Fail loud, pass quiet.
   uiStatus "Boot self-check: " & sScFailed & " FAILED (see the log)", "bad"
end scFinish
-- ==== DEMO SELF-CHECK v1 END ====

-- Every control name this script names OR builds, derived from the source
-- (tools/check-demo-control-lists.py --write), never hand-picked.
constant kMdScControls = "mdAddress,mdAddressCap,mdConnect,mdDeviceCap,mdDeviceSays,mdDisconnect,mdFilter,mdHeadA,mdHeadB,mdHeadC,mdLamp,mdLampCap,mdLampGfx,mdLog,mdMessage,mdPanelA,mdPanelB,mdPanelC,mdPill,mdPlug,mdPublish,mdPublishCap,mdRetain,mdSubscribe,mdTemp,mdTempCap,mdTopic,mdTopicsCap,mdUnplug,mdUnsubscribe,uiFooter,uiStatus,uiTitle"

command mdScRun
   local tMissing, tP, tBytes, tBack, tKind
   scBegin "mdLog"
   put scMissing(kMdScControls) into tMissing
   scAssert "every control this script names exists (missing: " \
         & scShow(tMissing) & ")", (tMissing is empty)
   -- Nothing below connects, listens or sends: a broker is the person's to
   -- name, and until Connect is pressed this stack knows of none.
   scAssert "no client exists at boot (mqttClients is " & scShow(mqttClients()) & ")", \
         (mqttClients() is empty)
   scAssert "the desk and the device are both absent", (sDesk is empty and sDevice is empty)
   scAssert "mqttVersion names mqttxt (" & scShow(mqttVersion()) & ")", \
         (mqttVersion() begins with "mqttxt ")
   scAssert "this run's topics begin mqttxt-demo/ (" & scShow(sBase) & ")", \
         (sBase begins with "mqttxt-demo/" and the number of chars of sBase is 18)
   scAssert "the run's own topics are topics", \
         (mqttTopicIsValid(sBase & "/lamp/set") and mqttFilterIsValid(sBase & "/#"))
   scAssert "a wildcard is a filter and not a topic", \
         (mqttFilterIsValid("home/+/temperature") and not mqttTopicIsValid("home/+/temperature"))
   scAssert "home/+/temperature matches home/attic/temperature and not home/attic/lamp/state", \
         (mqttTopicMatches("home/+/temperature", "home/attic/temperature") \
         and not mqttTopicMatches("home/+/temperature", "home/attic/lamp/state"))
   -- a packet built and read back, with no broker anywhere
   put "publish" into tP["type"]
   put sBase & "/lamp/set" into tP["topic"]
   put "ON" into tP["data"]
   put 1 into tP["qos"]
   put 7 into tP["id"]
   put mqttEncode(tP) into tBytes
   put mqttDecode(tBytes) into tBack
   put tBack["type"] into tKind
   scAssert "a PUBLISH packet is built and read back unchanged (" & scShow(tKind) & ")", \
         (tKind is "publish" and tBack["topic"] is (sBase & "/lamp/set") and tBack["data"] is "ON" \
         and tBack["qos"] is 1 and tBack["id"] is 7)
   scAssert "an address that is not one is refused before anything is opened", \
         (mdRefusal("http://127.0.0.1") begins with "mqttxt:" and mqttClients() is empty)
   scArmProbe
end mdScRun

-- What mqttConnect says to an address it will not take. Nothing is opened
-- for a refusal: the address is read before any socket is.
function mdRefusal pAddress
   local tRefusal
   mqttConnect pAddress
   put the result into tRefusal
   return tRefusal
end mdRefusal
