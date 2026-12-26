script "home-assistant-device"
-- home-assistant-device.livecodescript - a stack that Home Assistant finds
-- by itself: a thermometer and a switch, with nothing set up by hand there.
--
-- HOW IT WORKS. Home Assistant's MQTT integration listens under the topic
-- homeassistant/ for DISCOVERY messages: a few lines of JSON that say "here
-- is a sensor; its readings are on this topic". This script publishes two
-- (a temperature sensor and a switch), then the readings, and does what
-- Home Assistant tells the switch. It also leaves a LAST WILL with the
-- broker, so Home Assistant shows both as unavailable when the stack is
-- closed or its computer goes to sleep.
--
-- HOW TO USE IT. Paste this file into a stack's script and apply it, with
-- mqttxt in use (start using the library, or put mqttxt.livecodescript in
-- the same folder as the stack: this script starts it from there). In Home
-- Assistant turn on the Mosquitto broker add-on and the MQTT integration,
-- and make a user for this stack. Then, from the message box or a button:
--
--    haStart "mqtt://user:password@homeassistant.local:1883"
--    haReport 21.5          -- a new reading, as often as you like
--    haStop                 -- goodbye; Home Assistant shows "unavailable"
--
-- A new device named kHaDeviceName appears in Home Assistant under
-- Settings, Devices and services, MQTT. Flip its switch there and this
-- stack is sent haSwitchChanged with true or false: write that handler to
-- do something real. haForget removes the device from Home Assistant.
--
-- NOTHING here connects on its own, and the address is yours to give: no
-- broker is named in this file.

-- What Home Assistant shows, and the name its topics are built from: use
-- letters, digits, the hyphen and the underscore only.
constant kHaDeviceName = "OXT stack"
constant kHaNode = "oxt_stack_1"

local sHaClient      -- mqttxt's number for the connection, or empty
local sHaSwitchOn    -- the switch as this stack has it
local sHaReading     -- the last temperature reported, or empty

-- Connects, and from then on keeps Home Assistant told.
command haStart pAddress
   local tOpts, tRefusal
   if not __haLibraryReady() then
      answer error "mqttxt is not in use: put mqttxt.livecodescript beside this stack, or start using it."
      exit haStart
   end if
   if sHaClient is not empty then haStop
   put "oxt-" & kHaNode into tOpts["clientId"]
   -- the last will: what the broker says for this stack when it is gone
   put haBase() & "/availability" into tOpts["willTopic"]
   put "offline" into tOpts["willMessage"]
   put 1 into tOpts["willQos"]
   put true into tOpts["willRetain"]
   mqttConnect pAddress, tOpts
   put the result into tRefusal
   if tRefusal is not empty then
      answer error tRefusal
      exit haStart
   end if
   put it into sHaClient
   if sHaSwitchOn is empty then put false into sHaSwitchOn
   -- what Home Assistant tells the switch, and Home Assistant's own hello
   mqttSubscribe sHaClient, haBase() & "/switch/set", 1, "haSwitchSet"
   mqttSubscribe sHaClient, "homeassistant/status", 1, "haHomeAssistantSaid"
end haStart

-- A new reading. It is kept, so that Home Assistant can be told again
-- after a reconnection.
command haReport pTemperature
   if pTemperature is not a number then return "not a number:" && pTemperature for error
   put pTemperature into sHaReading
   if sHaClient is empty then return "not started: call haStart first" for error
   mqttPublish sHaClient, haBase() & "/temperature", format("%.1f", pTemperature), 0
   return the result
end haReport

-- Says goodbye. The will is not published for a client that leaves
-- politely, so the stack says "offline" itself first.
command haStop
   if sHaClient is empty then exit haStop
   mqttPublish sHaClient, haBase() & "/availability", "offline", 1, true
   mqttDisconnect sHaClient
   put empty into sHaClient
end haStop

-- Takes the device out of Home Assistant: an empty message on a discovery
-- topic removes what the topic announced.
command haForget
   if sHaClient is empty then return "not started: call haStart first" for error
   mqttPublish sHaClient, "homeassistant/sensor/" & kHaNode & "_temperature/config", empty, 1, true
   mqttPublish sHaClient, "homeassistant/switch/" & kHaNode & "_switch/config", empty, 1, true
   return empty
end haForget

-- The topics of this device all begin with this.
function haBase
   return "oxt/" & kHaNode
end haBase

-- ---- what mqttxt sends this stack --------------------------------------------

-- Connected, the first time and after every reconnection: announce, say
-- that the device is here, and say how things are.
on mqttConnected pClient
   if pClient is not sHaClient then pass mqttConnected
   haAnnounce
end mqttConnected

on mqttError pClient, pError
   if pClient is not sHaClient then pass mqttError
   -- a refused password ends the client (its state is then "closed");
   -- anything else it tries again by itself
   if mqttState(pClient) is "closed" then answer error pError
end mqttError

-- Home Assistant says "online" on homeassistant/status when it starts: it
-- has forgotten what it was told, so it is told again.
on haHomeAssistantSaid pClient, pTopic, pMessage
   if pMessage is "online" then haAnnounce
end haHomeAssistantSaid

-- Home Assistant flipped the switch. The stack does it, says so on the
-- state topic (which is what moves the switch on Home Assistant's screen),
-- and tells the app.
on haSwitchSet pClient, pTopic, pMessage
   if pMessage is "ON" then
      put true into sHaSwitchOn
   else if pMessage is "OFF" then
      put false into sHaSwitchOn
   else
      exit haSwitchSet
   end if
   haSayState
   dispatch "haSwitchChanged" to me with sHaSwitchOn
end haSwitchSet

-- ---- the messages ----------------------------------------------------------------

command haAnnounce
   local tDevice, tSensor, tSwitch
   if sHaClient is empty then exit haAnnounce
   -- the device both belong to; "identifiers" is what makes them one device
   put "{" & haPair("identifiers", "[" & quote & kHaNode & quote & "]", true) & "," \
         & haPair("name", kHaDeviceName) & "," & haPair("manufacturer", "OpenXTalk") & "," \
         & haPair("model", "mqttxt example") & "}" into tDevice
   -- \u00b0 is the degree sign, written the way JSON writes it
   put "{" & haPair("name", "Temperature") & "," & haPair("unique_id", kHaNode & "_temperature") & "," \
         & haPair("state_topic", haBase() & "/temperature") & "," \
         & haPair("unit_of_measurement", "\u00b0C", true, true) & "," \
         & haPair("device_class", "temperature") & "," & haPair("state_class", "measurement") & "," \
         & haPair("availability_topic", haBase() & "/availability") & "," \
         & haPair("device", tDevice, true) & "}" into tSensor
   put "{" & haPair("name", "Switch") & "," & haPair("unique_id", kHaNode & "_switch") & "," \
         & haPair("command_topic", haBase() & "/switch/set") & "," \
         & haPair("state_topic", haBase() & "/switch/state") & "," \
         & haPair("payload_on", "ON") & "," & haPair("payload_off", "OFF") & "," \
         & haPair("availability_topic", haBase() & "/availability") & "," \
         & haPair("device", tDevice, true) & "}" into tSwitch
   mqttPublish sHaClient, "homeassistant/sensor/" & kHaNode & "_temperature/config", tSensor, 1
   mqttPublish sHaClient, "homeassistant/switch/" & kHaNode & "_switch/config", tSwitch, 1
   mqttPublish sHaClient, haBase() & "/availability", "online", 1, true
   haSayState
end haAnnounce

command haSayState
   if sHaClient is empty then exit haSayState
   if sHaSwitchOn is true then
      mqttPublish sHaClient, haBase() & "/switch/state", "ON", 1, true
   else
      mqttPublish sHaClient, haBase() & "/switch/state", "OFF", 1, true
   end if
   if sHaReading is not empty then
      mqttPublish sHaClient, haBase() & "/temperature", format("%.1f", sHaReading), 0
   end if
end haSayState

-- One "name": value pair of JSON. pRaw: the value is JSON already (a
-- list, an object). pQuoted: it is JSON already and still wants quotes.
function haPair pName, pValue, pRaw, pQuoted
   if pRaw is true and pQuoted is true then return quote & pName & quote & ":" & quote & pValue & quote
   if pRaw is true then return quote & pName & quote & ":" & pValue
   return quote & pName & quote & ":" & quote & haEscaped(pValue) & quote
end haPair

-- Text as JSON wants it between quotes.
function haEscaped pText
   replace "\" with "\\" in pText
   replace quote with ("\" & quote) in pText
   replace return with "\n" in pText
   replace tab with "\t" in pText
   return pText
end haEscaped

private function __haLibraryReady
   local tPath, tErr
   try
      get mqttVersion()
      return true
   catch tErr
   end try
   put the effective filename of this stack into tPath
   set the itemDelimiter to "/"
   put "mqttxt.livecodescript" into the last item of tPath
   if there is a file tPath then
      try
         start using stack tPath
         return true
      catch tErr
      end try
   end if
   return false
end __haLibraryReady
