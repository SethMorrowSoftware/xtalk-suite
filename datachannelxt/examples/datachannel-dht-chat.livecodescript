script "DataChannelDhtChat"

-- datachannel-dht-chat.livecodescript - THE FLAGSHIP DEMO: serverless P2P chat
-- between two machines, anywhere on the internet, with NO infrastructure of
-- your own. The two halves of the family close a loop here:
--
--   TorrentXT's DHT (BEP44 mutable items)  = the rendezvous + signaling channel
--   DataChannelXT's WebRTC data channel    = the actual conversation
--
-- WebRTC needs the peers to exchange one SDP description each (plus ICE
-- candidates) over SOME existing channel before the direct link exists - and
-- the BitTorrent DHT is a channel every internet machine can reach without an
-- account, a server, or a port forward. So: the host publishes its offer as a
-- signed DHT item, the joiner reads it and publishes its answer the same way,
-- ICE punches the NATs, and from then on the chat rides a direct, encrypted
-- (DTLS) WebRTC channel - the DHT's job is over after the handshake.
--
-- THE ROOM CODE IS A KEYPAIR. "Host a room" asks TorrentXT for a fresh random
-- ed25519 keypair and hands you its 64-hex SEED as the room code. The joiner
-- derives the SAME keypair from the code (btDhtKeypair is deterministic on a
-- seed), so BOTH sides can sign+publish mutable items under one public key -
-- the code is a shared write-capability for one signaling mailbox, and it is
-- single-use by construction (every Host click mints a new one). Give it to
-- your friend over anything you trust; note that whoever knows it can read
-- the SDP blobs (which contain your IP addresses) and could squat the mailbox,
-- so treat a room code like a phone number you hand to one person.
--
-- THE WIRE FORMAT (a BEP44 value is capped at 1000 bytes; a non-trickle SDP
-- with candidates can exceed it, so blobs are compressed and chunked):
--
--   head item, mutable, salt "wx-o" (offer) / "wx-a" (answer):
--     "DXC1" & kind & rest
--       kind "D": rest = zlib(body)                     - it fit directly
--       kind "C": rest = comma-list of 40-hex targets   - fetch + concatenate
--                 the immutable chunk items, in order, to get zlib(body)
--   body (after decompress): nonce LF type LF sdp
--     nonce: 8 lowercase hex (wxRandomNonce); a body with any other nonce is
--     dropped at the split, before the nonce is stored or compared
--
-- The NONCE pairs an answer to the exact offer it answers: the answerer echoes
-- the offer's nonce, and the host ignores any answer that does not echo its
-- CURRENT nonce. That is what makes "Reconnect" safe under the same room code
-- even though stale items float around the DHT for a couple of hours - a new
-- offer carries a new nonce, so leftovers from the previous attempt cannot be
-- mistaken for fresh signaling (BEP44 seq also rises on every republish, but
-- the nonce check is the simpler, role-symmetric guard).
--
-- REQUIREMENTS: BOTH extensions installed - DataChannelXT
-- (org.openxtalk.library.datachannel) AND TorrentXT
-- (org.openxtalk.library.torrent). Nothing else to put in use: the dc event
-- dispatcher is carried in this file between the embed sentinels below, and
-- the TorrentXT poll loop is inlined (a dozen lines), so this demo depends on
-- neither member's example files, only on the two extensions. Each dependency
-- is probed once at startup and fails closed with a clear install message;
-- nothing crashes when one is missing.
--
-- HOW TO RUN IT (two machines, ideally on different networks):
--   1. Install both extensions on both machines. On each, paste THIS file
--      into a stack script and close and reopen the stack - opening the file
--      itself builds no window (the suite's engine note 5.5). The dc
--      dispatcher is embedded and the bt loop inlined, so there is nothing
--      else to load.
--   2. Machine A clicks "Host a room", waits for "offer published", and sends
--      the room code to machine B (chat, email, carrier pigeon).
--   3. Machine B pastes the code and clicks Join. Watch the status walk:
--      fetch offer -> publish answer -> connecting -> OPEN. Expect first
--      contact to take roughly 10-30 s (two DHT round-trips plus ICE).
--   4. Type. The messages now travel peer-to-peer over DTLS - close the DHT
--      out of your mind; it was only the introduction.
--   If both NATs are hostile (rare), add a TURN server line to the ICE field
--   on BOTH sides: turn:user:pass@host:port?transport=udp - the status line
--   shows whether the final path is direct or relayed.
--
-- HONESTY (the suite convention): every dc* and bt* handler used here is
-- individually engine-proven, but this two-machine walkthrough has no
-- recorded engine run and the UI was unified onto the suite kit 2026-08-14 -
-- the stack as a whole is verified statically; needs an OXT pass (the
-- closing pass's section E drives the same handshake shape).
--
-- THE LOOK is the suite UI kit, carried verbatim between the marker lines
-- (master: tools/ui-kit.livecodescript; the drift gate holds every copy
-- byte-identical). Change the look in the master, never here.

-- Bump when the generated UI changes so a saved stack rebuilds its controls.

-- >>> BEGIN EMBEDDED LIBRARIES (tools/sync-demo-embeds.py) >>>
-- Pasted from the sources below so this demo runs with NO `start
-- using` wiring. Do not edit inside these sentinels: run
-- `python3 tools/sync-demo-embeds.py` instead. The sources under
-- src/ stay the single source of truth for real projects.
--
-- Libraries come FIRST because OXT resolves script-level constants
-- and locals by lexical position.

-- ---- datachannelxt/examples/datachannel-helpers.livecodescript ----

-- datachannel-helpers.livecodescript - the script-side poll dispatcher and
-- sugar for DataChannelXT. Insert this script into the message path (e.g.
-- `start using stack "dataChannelHelpers"` or as a behavior) so any stack can
-- drive WebRTC data channels with plain event handlers instead of a manual
-- poll loop.
--
-- The model (carried from TorrentXT/ShowControl): the engine NEVER calls back
-- into script. libdatachannel fires its callbacks on its own threads; the
-- native shim queues every event; we drain that queue on a timer with ONE FFI
-- round-trip (dcPoll), then `send` one semantic message per event. Throughput
-- and event integrity are independent of the poll cadence - only worst-case
-- latency scales with it - so the interval is a documented latency/CPU knob.
-- Data channels are REAL-TIME transport: poll at 16-33 ms for a live feel
-- (games, cursors), 100+ ms for chat-grade traffic.
--
-- The messages dispatched to the target (each with the event array as its
-- parameter; keys per docs/api-reference.md):
--   dcLocalDescriptionReady  pEvent["peer"], ["sdp"], ["sdpType"] - SHIP
--   dcLocalCandidate    pEvent["candidate"], ["mid"]           the far peer
--   dcStateChange       pEvent["state"] (see dcStateName below)
--   dcGatheringStateChange  pEvent["state"]
--   dcChannelIncoming   pEvent["channel"], ["label"], ["protocol"]
--   dcChannelOpen       pEvent["channel"] - NOW you can send
--   dcChannelClosed     pEvent["channel"]
--   dcMessage           pEvent["text"] (a text send) OR ["payload"] (binary)
--   dcChannelError      pEvent["error"]
--   dcBufferedLow       pEvent["channel"] - resume sending (backpressure)
--   dcQueueOverflow     pEvent["dropped"] - the app stopped polling too long
-- plus a catch-all "dataChannelEvent" fired for EVERY event.

-- script-local poll state (declared at top; LiveCode Script script-locals)
local sDcPollTarget       -- object that receives the semantic event messages
local sDcPollInterval     -- milliseconds between drains (the latency/CPU knob)
local sDcPolling          -- "true" while the timer loop is armed
local sDcPollNote         -- the FIRST poll fault since the last clear - a bad
                        -- drain, a bad dispatch, or a target that stopped
                        -- resolving; "" while healthy
local sPollDrains       -- drains attempted, so a failure can name which

/**
Title: dataChannelXT Helpers
Author: xTalk Suite contributors
Description:
The poll dispatcher and small helpers for DataChannelXT. Put the
dataChannelHelpers stack in use (start using stack "dataChannelHelpers")
and call <dcStartPolling>: a timer drains the native event queue with
<dcPoll> and sends one message per event to your card or object, so an
app handles plain messages instead of running its own poll loop.

The messages are dcLocalDescriptionReady, dcLocalCandidate,
dcStateChange, dcGatheringStateChange, dcChannelIncoming, dcChannelOpen,
dcChannelClosed, dcMessage, dcChannelError, dcBufferedLow and
dcQueueOverflow, each with the event array as its parameter, plus a
catch-all dataChannelEvent for every event.

Tags: Networking, Library
*/
-- dcStartPolling TARGET, INTERVALMS
-- Begin draining events and dispatching them to TARGET. If TARGET is empty,
-- events go to the current card. INTERVALMS defaults to 33 (about 30 Hz -
-- real-time feel without measurable CPU cost). Calling it again while polling
-- re-points the target and the interval (last caller wins); it does NOT arm a
-- second chain.
/**
Summary: Start draining DataChannelXT events and dispatching them as messages.

pTarget: The object that receives the event messages; empty means the current card.

pIntervalMs: Milliseconds between drains; empty or less than 1 means 33.

Example:
start using stack "dataChannelHelpers"
dcStartPolling the long id of this card, 33

Description:
Use <dcStartPolling> once at startup. Every interval it calls <dcPoll>
and dispatches each event to the target by its name, such as dcMessage
or dcChannelOpen, followed by a catch-all dataChannelEvent message, each
with the event array as its parameter.

The interval is the latency knob: 16 to 33 milliseconds feels real-time,
100 or more is fine for chat. Calling it again while polling changes the
target and the interval without starting a second timer. A failed drain
or a failed dispatch does not stop the timer; it is recorded for
<dcPollLastError>. If the target no longer exists, events go to the
current card instead.

References: dcStopPolling (handler), dcPoll (handler), dcPollLastError (handler)
*/
command dcStartPolling pTarget, pIntervalMs
   if pTarget is empty then
      put the long id of this card into sDcPollTarget
   else
      put pTarget into sDcPollTarget
   end if
   if pIntervalMs is empty or pIntervalMs is not a number or pIntervalMs < 1 then
      put 33 into sDcPollInterval
   else
      put pIntervalMs into sDcPollInterval
   end if
   -- Arm the chain ONCE - the guard enet-helpers has carried since it was
   -- written, and the one this file lacked. A second chain does not duplicate
   -- EVENTS: each pass drains the whole queue in one dcPoll, so the second
   -- chain mostly finds it empty. What doubles, permanently, is the FFI drain
   -- RATE and the timer churn - and neither chain can be stood down on its
   -- own, because both read this one flag. Every in-tree caller
   -- (datachannel-loopback, datachannel-dht-chat) arms once at startup, so
   -- this is a trap laid for the NEXT caller rather than a live regression.
   if sDcPolling is not "true" then
      put "true" into sDcPolling
      if sPollDrains is not a number then
         put 0 into sPollDrains
      end if
      -- kick the loop immediately; it reschedules itself
      send "dcChannelPollOnce" to me in 0 milliseconds
   end if
end dcStartPolling

-- Stop the timer loop. Safe to call when not polling. (This stops DELIVERY
-- only - the native queue keeps buffering, bounded, until you poll again or
-- call dcCleanup.)
/**
Summary: Stop the poll timer.

Example:
dcStopPolling
dcCleanup

Description:
Use <dcStopPolling> before <dcCleanup> at quit, or whenever the app
should stop receiving event messages. It is safe to call when not
polling. It stops delivery only: the native queue keeps buffering,
bounded, until you poll again or clean up. It may be called from inside
an event handler the timer dispatched.

References: dcStartPolling (handler), dcCleanup (handler)
*/
command dcStopPolling
   put "false" into sDcPolling
end dcStopPolling

-- One drain pass: pull all pending events with a single dcPoll, dispatch
-- each, then reschedule.
--
-- WHY THIS IS WRAPPED, AND WHY THE WRAP IS NOT BELT-AND-BRACES.
-- The 2026-08-18 Linux pass reported, on hosting a chat:
--
--   execution error at line 178 (call: type conversion error), char 1
--
-- - line 178 of the merged demo being the `dispatch tName` below. That is the
-- whole product of an engine session: a statement, and a phrase. It does not
-- say which EVENT was in flight, whether the target still resolved, or
-- whether the throw came from the dispatch itself or from a handler it
-- reached, and those are three different bugs. Static reading could not tell
-- them apart either: `dispatch <name> to <obj> with <array>` is proven
-- on-engine elsewhere in this suite (onion-httpd routes an array of headers
-- that way and serves real pages), so the obvious suspect is already ruled
-- out. So this pass now records what it saw.
--
-- It also STOPS TAKING THE CHAIN DOWN. An uncaught throw here kills the timer
-- and the app goes quiet with no further symptom - the failure mode that makes
-- an intermittent event bug cost several passes instead of one. Each event is
-- isolated: one bad event is reported and skipped, the rest of the drain and
-- every later drain still run. The note is READ, not printed, because printing
-- from a library into an app it knows nothing about is how a diagnostic
-- becomes a nuisance: see dcPollLastError.
on dcChannelPollOnce
   local tEvents, tEvent, tName, tErr, tTarget, tProbe
   if sDcPolling is not "true" then
      exit dcChannelPollOnce
   end if
   -- Resolve the target ONCE per pass and prove it still RESOLVES. A long id
   -- whose object has gone (a closed stack, a rebuilt card) is the classic way
   -- a dispatch target goes stale.
   --
   -- The probe is a guarded property READ, not `there is an object tTarget`.
   -- That spelling reads better and nothing in this suite has ever compiled
   -- it, so putting it here would risk trading a reported error for an
   -- unreported one in three demo files at once. The try/catch shape below is
   -- the one box2dxt's harness uses to re-resolve a stale long id, and it has
   -- run green on an engine.
   put sDcPollTarget into tTarget
   put empty into tProbe
   if tTarget is not empty then
      try
         put the short name of tTarget into tProbe
      catch tErr
         put empty into tProbe
      end try
   end if
   if tProbe is empty then
      put the long id of this card into tTarget
      if sDcPollNote is empty then
         put "poll target no longer resolves; fell back to this card" into sDcPollNote
      end if
   end if
   -- THE DRAIN IS INSIDE THE TRY TOO, and the first version of this wrap got
   -- that wrong. It guarded the dispatch, because the engine had named the
   -- dispatch line - but the NEXT report named datachannel.lcb line 234, which
   -- is inside dcPoll's buffer helper, so the throw was read as happening HERE,
   -- on the way in. Guarding only the half you have already been shown is how a
   -- diagnostic costs two passes instead of one, and THAT lesson stands: an
   -- unguarded `put dcPoll() into tEvents` takes the timer chain down before any
   -- dispatch is attempted, so both halves are guarded and both stay guarded.
   --
   -- WHERE THE THROW ACTUALLY WAS (OXT-ENGINE-NOTES 6.7, 2026-08-18). Once this
   -- pump reported the two halves distinctly - "dcPoll failed on drain #N"
   -- versus "dispatch of <name> failed" - the run printed the DISPATCH form,
   -- naming dcLocalDescription: an event name colliding with a public library
   -- handler of the same name. The drain was clean. So line 234 was an
   -- INFERENCE from a line number, not a location, and why that number was
   -- reported at all is still unexplained. That is not a reason to drop this
   -- guard: it is here because a throw on the way in kills the timer chain,
   -- which is true whether or not it has happened yet.
   add 1 to sPollDrains
   put empty into tEvents
   try
      put dcPoll() into tEvents
   catch tErr
      if sDcPollNote is empty then
         -- NAME THE DRAIN NUMBER. _ensureDrain has exactly two callers and
         -- they are told apart by WHEN they run: the first drain passes the
         -- constant kDrainCap, and only a later one can reach the
         -- grow-and-retry path that computes its size from the shim's return.
         -- "cannot convert value" on drain 1 and on drain 400 are different
         -- bugs, and this counter is the whole difference between them - at
         -- no cost, and with no extension rebuild to find out.
         --
         -- NO `+ 1` HERE. The increment happens above, BEFORE the try, so
         -- sPollDrains already counts this drain: the first one is #1. The
         -- version that shipped added one anyway and reported the first drain
         -- as #2 - inverting the single discrimination the counter exists to
         -- make, in the same commit whose message argued for it. An off-by-one
         -- in a diagnostic is not cosmetic; it is a diagnostic that lies.
         put "dcPoll failed on drain #" & sPollDrains & ": " & \
               line 1 of tErr into sDcPollNote
      end if
      -- Do NOT stop polling: a transient drain failure must not silently end
      -- the app's event delivery. Reschedule below and try again.
      put empty into tEvents
   end try
   repeat for each element tEvent in tEvents
      put tEvent["name"] into tName
      -- TRANSITION SHIM, and it is what makes this work without reinstalling
      -- the extension. Before 2026-08-18 the shim emitted "dcLocalDescription"
      -- for this event - a name this library ALSO exports as a getter. xTalk
      -- has one message namespace, so dispatching it reached
      -- dcLocalDescription(in pPeer as Integer) with the event Array and threw
      -- "cannot convert value"; no app handler was ever reached. The .lcb now
      -- emits the ...Ready spelling, but an extension packaged before that
      -- still emits the old one, so map it here and apps work against either.
      -- REMOVE THIS when no supported build emits the old name.
      if tName is "dcLocalDescription" then
         put "dcLocalDescriptionReady" into tName
      end if
      try
         if tName is not empty then
            dispatch tName to tTarget with tEvent
         end if
         -- also fire a catch-all so one handler can observe the whole stream
         dispatch "dataChannelEvent" to tTarget with tEvent
      catch tErr
         -- Keep the FIRST failure: it is the one with a clean cause. Later
         -- ones are usually the same bug repeating at 10 Hz, and overwriting
         -- would leave whichever event happened to be last.
         if sDcPollNote is empty then
            put "dispatch of" && tName & " failed: " & line 1 of tErr into sDcPollNote
         end if
      end try
   end repeat
   -- Reschedule (the native queue keeps buffering between drains). The
   -- interval is guarded because `in () milliseconds` on an empty value is
   -- itself a type conversion error - and a poll loop that dies while
   -- reporting a poll error would be a poor diagnostic.
   if sDcPollInterval is not a number or sDcPollInterval < 1 then
      put 33 into sDcPollInterval
   end if
   -- DO NOT RE-ARM IF A DISPATCH STOPPED US. The pass above runs app code, and
   -- app code legitimately calls dcStopPolling from inside a handler this
   -- very loop dispatched - enet-lan-chat does exactly that in `on
   -- enetDisconnect`. Re-arming unconditionally leaves a tick in flight after
   -- the flag went false, and the arm-once guard in dcStartPolling tests that
   -- same flag: the next start sees "not polling", arms a SECOND chain, and
   -- the stale tick then re-arms the first. Two permanent chains, neither
   -- stoppable on its own because both read one flag - which is the trap the
   -- arm-once guard was added to prevent, reached from the other side.
   if sDcPolling is not "true" then
      exit dcChannelPollOnce
   end if
   send "dcChannelPollOnce" to me in (sDcPollInterval) milliseconds
end dcChannelPollOnce

-- dcPollLastError() -- empty while the dispatcher is healthy; otherwise the
-- FIRST fault since the last dcPollClearError: a drain failure (carrying a
-- drain counter, so an early one and a late one are distinguishable), a
-- dispatch failure (naming the event), or a poll target that stopped
-- resolving (saying it fell back to this card).
-- An app that shows this in its own log turns "the demo went quiet" into a
-- line a maintainer can act on.
/**
Summary: The first fault the poll timer recorded since the last clear.

Returns: Empty while the dispatcher is healthy; otherwise a one-line description of the first fault.

Example:
put dcPollLastError() into tNote
if tNote is not empty then put tNote & return after field "Log"
dcPollClearError

Description:
Use <dcPollLastError> to find out why events stopped arriving. The poll
timer never stops on a fault; it records the first one instead: a
failed drain (with the drain number), a failed dispatch (naming the
event), or a target that no longer exists (it then falls back to the
current card). The helpers never print it; your app decides where it
goes. It survives a stop and restart; only <dcPollClearError> clears it.

References: dcPollClearError (handler), dcStartPolling (handler)
*/
function dcPollLastError
   return sDcPollNote
end dcPollLastError

-- Clear it, so an app can report each distinct failure once rather than
-- repeating one line forever.
/**
Summary: Clear the poll timer's recorded fault.

Example:
dcPollClearError

Description:
Use <dcPollClearError> after reading <dcPollLastError>, so each distinct
failure is reported once.

References: dcPollLastError (handler)
*/
command dcPollClearError
   put empty into sDcPollNote
end dcPollClearError

-- dcStateName N -- map a kPeerState* int to a label for status displays.
/**
Summary: A label for a peer connection state number.

pState: A state number from <dcPeerState> or a dcStateChange event.

Returns: "new", "connecting", "connected", "disconnected", "failed", "closed", or "unknown".

Example:
put dcStateName(dcPeerState(sPeer)) into field "Status"

Description:
Use <dcStateName> for status displays.

References: dcPeerState (handler), dcGatheringName (handler)
*/
function dcStateName pState
   switch pState
      case 0
         return "new"
      case 1
         return "connecting"
      case 2
         return "connected"
      case 3
         return "disconnected"
      case 4
         return "failed"
      case 5
         return "closed"
      default
         return "unknown"
   end switch
end dcStateName

-- dcGatheringName N -- map a kGathering* int to a label.
/**
Summary: A label for an ICE gathering state number.

pState: A state number from <dcGatheringState> or a dcGatheringStateChange event.

Returns: "new", "gathering", "complete", or "unknown".

Example:
put dcGatheringName(dcGatheringState(sPeer)) into field "Gathering"

Description:
Use <dcGatheringName> for status displays.

References: dcGatheringState (handler), dcStateName (handler)
*/
function dcGatheringName pState
   switch pState
      case 0
         return "new"
      case 1
         return "gathering"
      case 2
         return "complete"
      default
         return "unknown"
   end switch
end dcGatheringName

-- dcFormatBytes N -- a small humaniser for buffered-amount displays.
/**
Summary: Format a byte count for display.

pBytes: A number of bytes.

Returns: A short string such as "512 B", "1.5 KiB" or "3.2 MiB"; "0 B" when the value is empty or not a number.

Example:
put dcFormatBytes(dcBufferedAmount(sChan)) into field "Queued"

Description:
Use <dcFormatBytes> to show sizes such as a channel's buffered amount.
It rounds to one decimal place and uses B, KiB, MiB and GiB.

References: dcBufferedAmount (handler)
*/
function dcFormatBytes pBytes
   local tUnits, tVal, tI, tSavedDelim, tOut
   if pBytes is empty or pBytes is not a number then
      return "0 B"
   end if
   put "B,KiB,MiB,GiB" into tUnits
   put pBytes into tVal
   put 1 into tI
   -- TWO reads need the comma, not one: the loop guard COUNTS the units and
   -- the return picks one. The `set` used to sit BETWEEN them, so the guard
   -- counted under whatever delimiter was in force rather than the one this
   -- data is written in - and under any delimiter but comma that string is a
   -- ONE-item list, so the loop never runs and a gigabyte reports itself in
   -- bytes. Set once before the FIRST read; restore before returning (the
   -- family's LCS gotcha: set it immediately before use, and put back what
   -- you found). This was written when the family took the itemDelimiter for
   -- global state that a caller could hand in and a humaniser could hand
   -- back, and holde-em's v0.15 audit fixed three handlers of this shape on
   -- that reading - heStackFolder returning with the delimiter left at a
   -- slash, heSwapExt at a dot. Engine note 2.3 has since OBSERVED it
   -- handler-LOCAL on Windows and Linux (both directions; no Mac run), so
   -- there a call starts at comma and cannot change its caller's. The rule
   -- still holds for the rest of THIS handler, and the restore costs nothing.
   put the itemDelimiter into tSavedDelim
   set the itemDelimiter to comma
   repeat while tVal >= 1024 and tI < the number of items of tUnits
      put tVal / 1024 into tVal
      add 1 to tI
   end repeat
   put (the round of (tVal * 10) / 10) && (item tI of tUnits) into tOut
   set the itemDelimiter to tSavedDelim
   return tOut
end dcFormatBytes

-- <<< END EMBEDDED LIBRARIES <<<

constant kWxUiVersion = "dhtchat-kit2-1"
-- Ticks (of kWxTickMs) before the joiner is TOLD the offer is not there yet,
-- and the gathering watchdog's own deadline. Neither aborts anything - the
-- retries are the design - they just stop a silent wait from reading as a
-- hang (the enet closing-pass lesson).
constant kWxOfferHintTicks = 25
constant kWxGatherMs = 20000

-- The wire format above, pinned. kWxMagic versions the blob; bump it (and both
-- sides) on ANY change to the framing. The chunk size stays comfortably under
-- the 1000-byte BEP44 value cap (bencoding overhead included); the head budget
-- decides direct-vs-chunked for the compressed body.
constant kWxMagic = "DXC1"
constant kWxSaltOffer = "wx-o"
constant kWxSaltAnswer = "wx-a"
constant kWxChunkBytes = 900
constant kWxHeadBudget = 950

-- Cadences. Signaling rides the DHT, so seconds are the natural unit: the
-- far-side lookup repeats every tick, and our own items are republished every
-- kWxRepubTicks ticks (a lookup misses now and then; republishing also resets
-- the ~2 h item lifetime). The dc poll below is 100 ms - chat-grade latency -
-- and the bt poll 300 ms; both are latency knobs, never correctness knobs.
constant kWxTickMs = 4000
constant kWxRepubTicks = 12
constant kWxFetchTriesMax = 25

-- One public STUN server resolves reflexive addresses for the common case.
-- TURN (for NAT pairs STUN cannot crack) is a paid/self-hosted resource, so it
-- ships empty - the field is editable and documented in the tooltip.
constant kWxDefaultIce = "stun:stun.l.google.com:19302"

-- ---- script-local state (declared at top) ------------------------------------
local sSession          -- TorrentXT session handle (0/empty = none)
local sHaveBt           -- "true" once the TorrentXT probe succeeds
local sHaveDc           -- "true" once the DataChannelXT probe succeeds
local sChatPolling      -- "true" while THIS DEMO's timer loops are armed.
                        -- Renamed from sPolling 2026-08-18: the embedded
                        -- dataChannelHelpers declares its own sPolling for the
                        -- dc poll chain, and two script-level locals of one name
                        -- in one script is a hard compile error - "name shadows
                        -- another variable or constant". They were always two
                        -- different flags; before the embed they lived in two
                        -- stacks, so nothing collided.
local sDhtReady         -- "true" once the DHT has nodes (gates a helpful log)
local sRole             -- "host" / "join" / empty
local sPhase            -- idle/gathering/waiting-answer/fetch-offer/connecting/open/lost
local sKeys             -- array publicKey/secretKey/seed for the room mailbox
local sCode             -- the 64-hex room code (the keypair seed)
local sPeer             -- our peer connection handle
local sChan             -- our data channel handle
local sNonce            -- host: the current offer's nonce; join: the echoed one
local sSeenOfferNonce   -- join: last offer nonce already answered (dedup guard)
local sSeenAnswerNonce  -- host: last answer nonce already applied (dedup guard)
local sTicks            -- signal-tick counter (drives the republish cadence)
local sLoggedPut        -- "true" after logging one put confirm per publish
local sPubHead          -- our last-published head value (Data) - for republish
local sPubChunks        -- array 1..N -> chunk bytes - republished with the head
local sPubCount         -- number of chunks in sPubChunks (0 = direct head)
local sFetchTargets     -- comma-list of 40-hex chunk targets being fetched
local sFetchHave        -- array target -> chunk bytes received so far
local sFetchTries       -- ticks spent fetching (bounded by kWxFetchTriesMax)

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

-- ---- lifecycle ---------------------------------------------------------------
on openStack
   wxBuild
   wxStart
   -- LAST, not first: the check reads the state wxStart establishes.
   wxScRun
end openStack

on closeStack
   wxStop
end closeStack

on mouseUp
   switch the short name of the target
      case "wxHost"
         wxHost
         break
      case "wxJoin"
         wxJoin
         break
      case "wxCopy"
         wxCopyCode
         break
      case "wxSend"
         wxSendMessage
         break
      case "wxDrop"
         wxDisconnect
         break
      case "wxAgain"
         wxReconnect
         break
      default
         pass mouseUp
   end switch
end mouseUp

-- Enter in the message box sends; Enter in the code box joins.
on returnInField
   switch the short name of the target
      case "wxMsg"
         wxSendMessage
         break
      case "wxCode"
         wxJoin
         break
      default
         pass returnInField
   end switch
end returnInField

-- ---- self-building UI (idempotent; rebuilds on a version bump) ----------------
command wxBuild
   if the uWxUiVersion of this stack is kWxUiVersion and there is a field "wxMsg" then
      exit wxBuild
   end if
   wxClearGeneratedUI
   lock screen
   uiChrome "P2P chat - WebRTC data channel, DHT-signalled, no server anywhere", 560, 640
   uiCap "wxTagline", "One side Hosts and sends the room code to the other, who Joins. The BitTorrent DHT carries the WebRTC handshake; the chat itself is a direct, DTLS-encrypted data channel between the two machines.", "16,56,544,102"
   -- host / join row
   uiButton "wxHost", "Host a room", "16,106,150,136"
   uiCap "wxCodeCap", "Room code (yours after Host; paste your friend's to Join):", "160,104,544,122"
   uiInput "wxCode", "160,124,470,148"
   uiButton "wxJoin", "Join", "476,122,544,152"
   uiButton "wxCopy", "Copy code", "16,142,150,168"
   -- ICE servers
   uiCap "wxIceCap", "ICE servers (one URI per line; add a turn: line if both NATs are hostile):", "16,176,544,194"
   uiInput "wxIce", "16,196,544,228"
   put kWxDefaultIce into field "wxIce"
   -- your name
   uiCap "wxNameCap", "Your name:", "16,236,100,254"
   uiInput "wxName", "100,234,280,258"
   uiButton "wxDrop", "Disconnect", "290,232,410,260"
   uiButton "wxAgain", "Reconnect", "416,232,544,260"
   -- combined event + chat log (the status line is the kit's, under the band)
   uiArea "wxLog", "16,268,544,540"
   -- message box + send
   uiInput "wxMsg", "16,548,420,574"
   uiButton "wxSend", "Send", "430,546,544,576"
   uiFooter \
         "The room code is a write-capability: anyone who has it can read the" \
         & " handshake blobs (they contain your addresses) until the chat" \
         & " opens. The chat itself is direct and DTLS-encrypted. Verified" \
         & " statically; needs an OXT pass.", \
         "16,582,544,634"
   wxAddTips
   set the uWxUiVersion of this stack to kWxUiVersion
   unlock screen
end wxBuild

command wxClearGeneratedUI
   local tI
   lock screen
   repeat with tI = the number of fields of this card down to 1
      if the short name of field tI of this card begins with "wx" then
         delete field tI of this card
      end if
   end repeat
   repeat with tI = the number of buttons of this card down to 1
      if the short name of button tI of this card begins with "wx" then
         delete button tI of this card
      end if
   end repeat
   unlock screen
end wxClearGeneratedUI

command wxAddTips
   set the tooltip of button "wxHost" to "Mint a fresh room code and publish a WebRTC offer under it on the DHT."
   set the tooltip of field "wxCode" to "The room code IS a 64-hex signing-key seed: both sides derive the same DHT mailbox from it. Single-use; treat it like a phone number."
   set the tooltip of button "wxJoin" to "Derive the mailbox from the pasted code, fetch the host's offer, and publish your answer."
   set the tooltip of field "wxIce" to "ICE server URIs, one per line. STUN discovers your public address; a turn:user:pass@host:port?transport=udp line relays when a direct path is impossible (credentials are secrets in ordinary memory)."
   set the tooltip of button "wxDrop" to "Tear down the peer connection (the session and room keys stay; Reconnect restarts the handshake)."
   set the tooltip of button "wxAgain" to "Redo the handshake under the SAME room code: the host publishes a fresh offer (new nonce), the joiner waits for it. Click on both sides."
   set the tooltip of field "wxMsg" to "Type and press Enter. Messages ride the direct WebRTC channel - up to 60000 bytes each (bulk belongs to TorrentXT)."
end wxAddTips

-- ---- startup: probes, session, loops -----------------------------------------
-- Each extension is probed with a cheap guarded call (the family's SodiumXT
-- probe pattern): when one is missing the demo fails CLOSED - buttons log a
-- clear install message and nothing else breaks.
command wxStart
   if sChatPolling is "true" then
      exit wxStart -- a re-fired openStack must not stack a second set of loops
   end if
   put wxProbeDc() into sHaveDc
   put wxProbeBt() into sHaveBt
   if sHaveDc is not "true" then
      wxLog "DataChannelXT is not installed (org.openxtalk.library.datachannel) - install it and reopen this stack."
   end if
   if sHaveBt is not "true" then
      wxLog "TorrentXT is not installed (org.openxtalk.library.torrent) - it provides the DHT that carries the signaling. Install it and reopen this stack."
   end if
   if sHaveDc is not "true" or sHaveBt is not "true" then
      wxSetStatus "Missing extension - see the log."
      exit wxStart
   end if
   -- the DTLS certificate is generated lazily on first use; warming it now
   -- shaves it off the first connect
   -- BARE: see the note on dcCleanup below. A zero-argument call written
   -- dcInit() in statement position does not compile.
   dcInit
   btStartSession
   put the result into sSession
   if sSession is 0 or sSession is empty then
      wxLog "Could not start a TorrentXT session (is another TorrentXT stack open?):" && btLastError()
      put 0 into sSession
      wxSetStatus "No session - see the log."
      exit wxStart
   end if
   btSetBool sSession, "enable_dht", true
   -- reload the saved DHT routing table (if any) for a faster bootstrap
   if the uWxDhtState of this stack is not empty then
      btDhtLoadState sSession, the uWxDhtState of this stack
   end if
   btDhtAddBootstrap sSession, "router.bittorrent.com", 6881
   btDhtAddBootstrap sSession, "router.utorrent.com", 6881
   btDhtAddBootstrap sSession, "dht.transmissionbt.com", 6881
   put "idle" into sPhase
   put "true" into sChatPolling
   put "false" into sDhtReady
   wxLog "Ready. DHT bootstrapping - Host (or Join) once the node count in the status line is above zero."
   -- dc events dispatch through the helpers (100 ms = chat-grade latency);
   -- the bt drain is the inline loop below (300 ms - DHT signaling is slow
   -- anyway). Both intervals are latency knobs, never correctness knobs. The
   -- helpers stack is a FILE dependency, so its absence is caught here, closed.
   try
      dcStartPolling the long id of this card, 100
   catch tErr
      put "false" into sChatPolling
      wxLog "The poll dispatcher is missing. It is EMBEDDED in this file, so this means the embedded copy is damaged - re-paste the whole file, or run tools/sync-demo-embeds.py."
      wxSetStatus "Helpers stack missing - see the log."
      exit wxStart
   end try
   -- ONE of each timer chain, armed once for the stack's life; every loop
   -- no-ops (but keeps rescheduling) when its phase has nothing to do. Arming
   -- per-action instead would stack chains on every Reconnect.
   send "wxBtPollOnce" to me in 0 milliseconds
   send "wxSignalTick" to me in kWxTickMs milliseconds
   send "wxDashOnce" to me in 800 milliseconds
end wxStart

command wxStop
   put "false" into sChatPolling
   try
      dcStopPolling
   catch tErr
      -- helpers stack already gone; nothing was polling
   end try
   -- keep the routing table warm for the next open (the channels precedent)
   if sSession is not empty and sSession is not 0 then
      set the uWxDhtState of this stack to btDhtSaveState(sSession)
   end if
   -- dcCleanup frees every peer/channel and joins the native threads - the one
   -- contract every DataChannelXT app must honour before quitting
   if sHaveDc is "true" then
      -- BARE, not dcCleanup(). `()` is not an expression, so a zero-argument
      -- call in statement position fails to compile; enetxt's shipped
      -- teardown (enDeinitialize) is the same idiom.
      dcCleanup
   end if
   if sSession is not empty and sSession is not 0 then
      btStopSession sSession
   end if
   put empty into sSession
   put empty into sPeer
   put empty into sChan
   put "idle" into sPhase
end wxStop

function wxProbeDc
   try
      get dcLibraryVersion()
      return "true"
   catch tErr
      return "false"
   end try
end wxProbeDc

function wxProbeBt
   try
      get btLastError()
      return "true"
   catch tErr
      return "false"
   end try
end wxProbeBt

-- ---- host / join -------------------------------------------------------------
command wxHost
   local tKp
   if not wxReadyCheck() then
      exit wxHost
   end if
   if sPeer is not empty and sPeer is not 0 then
      wxLog "Already in a room - Disconnect first (or Reconnect to redo the handshake)."
      exit wxHost
   end if
   -- a FRESH keypair per hosted room: the seed is the code, so codes are
   -- single-use and stale DHT leftovers can never belong to this room
   put btDhtKeypair("") into tKp
   if tKp["seed"] is empty then
      wxLog "Could not create a room keypair:" && btLastError()
      exit wxHost
   end if
   put tKp into sKeys
   put tKp["seed"] into sCode
   set the text of field "wxCode" to sCode
   put "host" into sRole
   wxLog "Room minted. Send the code to your friend (Copy code), then wait here."
   wxBeginOffer
end wxHost

command wxJoin
   local tCode, tKp
   if not wxReadyCheck() then
      exit wxJoin
   end if
   if sPeer is not empty and sPeer is not 0 then
      wxLog "Already in a room - Disconnect first."
      exit wxJoin
   end if
   put toLower(wxTrim(the text of field "wxCode")) into tCode
   if not matchText(tCode, "^[0-9a-f]{64}$") then
      wxLog "Paste a 64-hex room code first (the host's Copy code button provides it)."
      exit wxJoin
   end if
   -- deterministic: the same seed yields the same keypair on both machines
   put btDhtKeypair(tCode) into tKp
   if tKp["publicKey"] is empty then
      wxLog "Could not derive the room keypair:" && btLastError()
      exit wxJoin
   end if
   put tKp into sKeys
   put tCode into sCode
   put "join" into sRole
   put "fetch-offer" into sPhase
   put empty into sSeenOfferNonce
   put 0 into sTicks
   wxClearFetch
   wxLog "Looking for the host's offer on the DHT (a lookup takes a few seconds; retrying every" && (kWxTickMs div 1000) && "s)..."
   -- fire the first lookup now; the standing signal tick carries the retries
   get btDhtGetMutable(sSession, sKeys["publicKey"], kWxSaltOffer)
end wxJoin

command wxCopyCode
   if sCode is empty then
      wxLog "Host a room first - the code appears after Host."
      exit wxCopyCode
   end if
   set the clipboardData["text"] to sCode
   wxLog "Room code copied to the clipboard."
end wxCopyCode

-- Everything both buttons need before any DHT/WebRTC work can start.
function wxReadyCheck
   if sHaveDc is not "true" or sHaveBt is not "true" then
      wxLog "Both extensions are required - see the startup message above."
      return false
   end if
   if sSession is 0 or sSession is empty then
      wxLog "No TorrentXT session - reopen the stack."
      return false
   end if
   return true
end wxReadyCheck

-- Create our peer + channel and start gathering. Host-side: this triggers the
-- offer. The nonce minted here is the offer's identity - the answer must echo
-- it, and Reconnect mints a new one, which is what invalidates stale items.
command wxBeginOffer
   put dcCreatePeer(wxIceServers()) into sPeer
   if sPeer is 0 or sPeer is empty then
      wxLog "Could not create a peer connection:" && dcLastError()
      put empty into sPeer
      exit wxBeginOffer
   end if
   put dcCreateChannel(sPeer, "chat") into sChan
   if sChan is 0 or sChan is empty then
      wxLog "Could not create the data channel:" && dcLastError()
      dcFreePeer(sPeer)
      put empty into sPeer
      exit wxBeginOffer
   end if
   put wxRandomNonce() into sNonce
   put empty into sSeenAnswerNonce
   put "gathering" into sPhase
   send "wxGatherWatch" to me in kWxGatherMs milliseconds
   put 0 into sTicks
   wxClearFetch
   wxClearPublished
   wxLog "Gathering network candidates (STUN)..."
end wxBeginOffer

command wxDisconnect
   if sPeer is not empty and sPeer is not 0 then
      dcFreePeer(sPeer)
   end if
   put empty into sPeer
   put empty into sChan
   put "idle" into sPhase
   wxClearFetch
   wxLog "Disconnected. The room keys are kept - Reconnect redoes the handshake under the same code."
end wxDisconnect

-- Redo the handshake under the SAME room code. The host publishes a fresh
-- offer (fresh nonce -> the old answer is unmistakably stale); the joiner
-- goes back to polling for an offer whose nonce it has not answered yet.
-- Click it on BOTH sides; order does not matter.
command wxReconnect
   if sRole is empty or sKeys["publicKey"] is empty then
      wxLog "Nothing to reconnect - Host or Join first."
      exit wxReconnect
   end if
   if sPeer is not empty and sPeer is not 0 then
      dcFreePeer(sPeer)
      put empty into sPeer
      put empty into sChan
   end if
   if sRole is "host" then
      wxLog "Reissuing the invitation under the same room code..."
      wxBeginOffer
   else
      put "fetch-offer" into sPhase
      put 0 into sTicks
      wxClearFetch
      wxLog "Waiting for the host to reissue the offer (the host must click Reconnect too)..."
   end if
end wxReconnect

-- The ICE list crosses as one newline-separated string; the field is already
-- in that shape. Empty is legal (host candidates only - LAN peers still work).
function wxIceServers
   return wxTrim(the text of field "wxIce")
end wxIceServers

-- ---- publish: our description -> the DHT mailbox -----------------------------
-- Called when OUR gathering completes: the local description now CONTAINS the
-- candidates (the non-trickle one-blob shape - the only sane one over a
-- transport with multi-second latency; trickling candidates through the DHT
-- would race the ~2 h it takes them to matter).
command wxPublishLocal
   local tSdp, tKind, tBody, tZip, tSalt, tHead, tChunk, tTarget, tTargets, tI, tR
   put dcLocalDescription(sPeer) into tSdp
   if tSdp is empty then
      wxLog "Gathering finished but no local description exists - " & dcLastError()
      exit wxPublishLocal
   end if
   if sRole is "host" then
      put kWxSaltOffer into tSalt
   else
      put kWxSaltAnswer into tSalt
   end if
   -- body: nonce LF type LF sdp (the joiner echoes the offer's nonce)
   put sNonce & numToChar(10) & dcLocalDescriptionType(sPeer) & numToChar(10) & tSdp into tBody
   put compress(textEncode(tBody, "UTF-8")) into tZip
   put empty into sPubChunks
   put 0 into sPubCount
   if the number of bytes in tZip <= kWxHeadBudget then
      -- it fits in the head item directly
      put kWxMagic & "D" & tZip into tHead
   else
      -- chunk the compressed body into immutable items; the head carries the
      -- ordered target list. Immutable items are content-addressed (the
      -- target IS the sha1 of the value), so integrity is free and a
      -- republish lands on the same targets.
      put "" into tTargets
      put 0 into tI
      repeat while the number of bytes in tZip > 0
         add 1 to tI
         put byte 1 to kWxChunkBytes of tZip into tChunk
         delete byte 1 to kWxChunkBytes of tZip
         put tChunk into sPubChunks[tI]
         put btDhtPutImmutable(sSession, tChunk) into tTarget
         if tTarget is empty then
            wxLog "Chunk publish failed:" && btLastError()
            exit wxPublishLocal
         end if
         if tTargets is not "" then
            put "," after tTargets
         end if
         put tTarget after tTargets
      end repeat
      put tI into sPubCount
      put kWxMagic & "C" & tTargets into tHead
   end if
   put tHead into sPubHead
   put "false" into sLoggedPut
   put btDhtPutMutable(sSession, sKeys["publicKey"], sKeys["secretKey"], tSalt, tHead) into tR
   if tR is not 0 then
      wxLog "Publish failed:" && btLastError()
      exit wxPublishLocal
   end if
   if sRole is "host" then
      put "waiting-answer" into sPhase
      wxLog "Offer published" & wxChunkNote() & ". Waiting for someone to Join with the code..."
   else
      put "connecting" into sPhase
      wxLog "Answer published" & wxChunkNote() & ". Connecting..."
   end if
end wxPublishLocal

function wxChunkNote
   if sPubCount > 0 then
      return " (" & sPubCount && "chunks)"
   end if
   return ""
end wxChunkNote

-- Republish our head + chunks verbatim (BEP44 seq rises automatically in the
-- native layer). Cheap insurance against a lookup that raced the first put
-- and against item expiry while a room sits open waiting.
command wxRepublish
   local tI, tR
   if sPubHead is empty then
      exit wxRepublish
   end if
   repeat with tI = 1 to sPubCount
      put btDhtPutImmutable(sSession, sPubChunks[tI]) into tR
      if tR < 0 then
         wxLog "* chunk republish" && tI && "FAILED (" & tR & "):" && btLastError()
      end if
   end repeat
   if sRole is "host" then
      put btDhtPutMutable(sSession, sKeys["publicKey"], sKeys["secretKey"], kWxSaltOffer, sPubHead) into tR
   else
      put btDhtPutMutable(sSession, sKeys["publicKey"], sKeys["secretKey"], kWxSaltAnswer, sPubHead) into tR
   end if
   -- the old version put this into tR and never read it - a dead session
   -- would have stopped every republish silently, which is the one failure
   -- the republish cadence exists to defend against
   if tR < 0 then
      wxLog "* head republish FAILED (" & tR & "):" && btLastError()
      wxSetStatus "Republish failing - the session may be gone. See the log.", "bad"
   end if
end wxRepublish

-- The gathering watchdog: non-trickle signaling publishes ONLY when ICE
-- gathering completes, so a machine whose STUN is blocked sits in
-- "gathering" forever with nothing on the wire and nothing on screen. Name
-- it; the phase machine is untouched (gathering may still complete late).
command wxGatherWatch
   -- pin the stack: a `send ... in` tick has no defaultStack guarantee, and every
   -- control this reaches is named unqualified (OXT-ENGINE-NOTES 5.3)
   set the defaultStack to the short name of this stack
   if sPhase is not "gathering" then
      exit wxGatherWatch
   end if
   wxLog "* still gathering candidates after" && (kWxGatherMs div 1000) && "s: STUN may be blocked on this network. Chat may still work LAN-only; a turn: line in the ICE field is the fix for the general case."
   wxSetStatus "ICE gathering is slow - STUN blocked? See the log.", "warn"
end wxGatherWatch

-- ---- the signal tick: poll the far side, retry chunks, republish -------------
-- ONE standing chain (armed in wxStart). Reschedules FIRST so no body path can
-- kill the loop, then no-ops unless a handshake is actually in flight.
command wxSignalTick
   local tWant
   -- pin the stack: a `send ... in` tick has no defaultStack guarantee, and every
   -- control this reaches is named unqualified (OXT-ENGINE-NOTES 5.3)
   set the defaultStack to the short name of this stack
   if sChatPolling is not "true" then
      exit wxSignalTick -- the chain ends with the stack
   end if
   send "wxSignalTick" to me in kWxTickMs milliseconds
   if sRole is empty then
      exit wxSignalTick
   end if
   -- phases that are DONE with the DHT do not tick
   if sPhase is "open" or sPhase is "idle" or sPhase is "lost" then
      exit wxSignalTick
   end if
   add 1 to sTicks
   -- a joiner still offer-less after the hint window is TOLD so, once - a
   -- wrong or stale code otherwise reads as an indefinite silent hang
   if sRole is "join" and sPhase is "fetch-offer" and sTicks is kWxOfferHintTicks then
      wxLog "* still no offer after" && ((kWxOfferHintTicks * kWxTickMs) div 1000) && "s. Is the host online with THIS exact code? Codes are single-use: Reconnect on both sides mints a fresh handshake."
      wxSetStatus "Still looking for the host's offer - see the log.", "warn"
   end if
   -- what is the far side's mailbox slot for my role?
   if sRole is "host" and sPhase is "waiting-answer" then
      put kWxSaltAnswer into tWant
   else if sRole is "join" and sPhase is "fetch-offer" then
      put kWxSaltOffer into tWant
   else
      put "" into tWant
   end if
   if tWant is not "" then
      get btDhtGetMutable(sSession, sKeys["publicKey"], tWant)
   end if
   -- chunk fetches outstanding? re-request the missing ones (a DHT lookup is
   -- best-effort; retries are the norm, not the exception)
   wxRetryFetch
   -- keep our own items alive/fresh while the handshake is in flight
   if sTicks mod kWxRepubTicks is 0 then
      wxRepublish
   end if
end wxSignalTick

-- ---- the inline TorrentXT drain ----------------------------------------------
-- The one FFI round-trip per pass rule. Only the four DHT event kinds this
-- demo cares about are handled; everything else is ignored. (Inlined instead
-- of using TorrentXT's torrent-helpers stack so this folder stays standalone -
-- the demo needs TorrentXT's EXTENSION, not its example files.)
command wxBtPollOnce
   local tEvents, tEvent
   -- pin the stack: a `send ... in` tick has no defaultStack guarantee, and every
   -- control this reaches is named unqualified (OXT-ENGINE-NOTES 5.3)
   set the defaultStack to the short name of this stack
   if sChatPolling is not "true" then
      exit wxBtPollOnce
   end if
   if sSession is not empty and sSession is not 0 then
      put btPoll(sSession) into tEvents
      repeat for each element tEvent in tEvents
         switch tEvent["name"]
            case "dhtBootstrap"
               wxLog "DHT is up."
               break
            case "dhtPut"
               -- one confirm per publish is plenty; republishes stay quiet
               if sLoggedPut is not "true" then
                  put "true" into sLoggedPut
                  wxLog "Signaling stored on the DHT (" & tEvent["numSuccess"] && "nodes)."
               end if
               break
            case "dhtMutableItem"
               wxOnMutableItem tEvent
               break
            case "dhtImmutableItem"
               wxOnImmutableItem tEvent
               break
         end switch
      end repeat
   end if
   send "wxBtPollOnce" to me in 300 milliseconds
end wxBtPollOnce

-- A mutable-item lookup came back. Route by salt + role/phase; anything that
-- does not parse as a current blob is quietly ignored (stale runs, other
-- people's noise, an empty not-found result).
command wxOnMutableItem pEvent
   -- The keys are 64-hex TEXT, compared with a letter on each side: bare `is`
   -- compares two number-like operands as NUMBERS (suite engine note 2.11),
   -- so a key shaped digits-e-digits could match a different one. Found by
   -- the family checker's check 23 (2026-09-25); verified statically.
   if ("k" & pEvent["publicKey"]) is not ("k" & sKeys["publicKey"]) then
      exit wxOnMutableItem
   end if
   if sRole is "join" and pEvent["salt"] is kWxSaltOffer and sPhase is "fetch-offer" then
      wxTryHead pEvent["value"]
   else if sRole is "host" and pEvent["salt"] is kWxSaltAnswer and sPhase is "waiting-answer" then
      wxTryHead pEvent["value"]
   end if
end wxOnMutableItem

-- A head item: direct body, or a chunk list to fetch.
command wxTryHead pValue
   local tKind, tRest, tTarget
   if the number of bytes in pValue < 6 then
      exit wxTryHead -- not found yet / not ours
   end if
   if byte 1 to 4 of pValue is not kWxMagic then
      exit wxTryHead -- some other (or older-format) tenant; ignore
   end if
   put byte 5 of pValue into tKind
   put byte 6 to -1 of pValue into tRest
   if tKind is "D" then
      wxApplyRemote tRest
   else if tKind is "C" then
      put textDecode(tRest, "UTF-8") into tRest
      -- same list as before? the fetch is already running - let it retry.
      -- As TEXT, a letter on each side (2026-09-27): a one-chunk list is one
      -- 40-hex target, and bare `is` compares two number-like operands as
      -- NUMBERS (the suite's engine note 2.11), so two different targets
      -- shaped digits-e-digits both overflow to +inf and compare equal - the
      -- new list would be taken for the running fetch and never fetched. "t"
      -- starts no number the engine reads, whatever follows it.
      if ("t" & tRest) is ("t" & sFetchTargets) then
         exit wxTryHead
      end if
      put tRest into sFetchTargets
      put empty into sFetchHave
      put 0 into sFetchTries
      wxLog "Fetching" && (the number of items of sFetchTargets) && "signaling chunks..."
      repeat for each item tTarget in sFetchTargets
         get btDhtGetImmutable(sSession, tTarget)
      end repeat
   end if
end wxTryHead

-- A chunk arrived. Immutable items are content-addressed, so matching the
-- 40-hex target against our want-list is both the routing AND the integrity
-- check. When the set completes, concatenate in HEAD order (identical chunks
-- would share a target; the per-position copy below handles even that).
command wxOnImmutableItem pEvent
   local tTarget, tZip, tOne
   put pEvent["target"] into tTarget
   if sFetchTargets is "" or sFetchTargets is empty then
      exit wxOnImmutableItem
   end if
   if tTarget is not among the items of sFetchTargets then
      exit wxOnImmutableItem
   end if
   if the number of bytes in pEvent["value"] is 0 then
      exit wxOnImmutableItem -- not-found result; the tick will retry
   end if
   put pEvent["value"] into sFetchHave[tTarget]
   -- complete?
   repeat for each item tOne in sFetchTargets
      if sFetchHave[tOne] is empty then
         exit wxOnImmutableItem
      end if
   end repeat
   put "" into tZip
   repeat for each item tOne in sFetchTargets
      put sFetchHave[tOne] after tZip
   end repeat
   wxClearFetch
   wxApplyRemote tZip
end wxOnImmutableItem

command wxRetryFetch
   local tTarget
   if sFetchTargets is "" or sFetchTargets is empty then
      exit wxRetryFetch
   end if
   add 1 to sFetchTries
   if sFetchTries > kWxFetchTriesMax then
      wxLog "Could not fetch every signaling chunk (the publisher may have left). Reconnect on both sides to retry."
      wxClearFetch
      exit wxRetryFetch
   end if
   repeat for each item tTarget in sFetchTargets
      if sFetchHave[tTarget] is empty then
         get btDhtGetImmutable(sSession, tTarget)
      end if
   end repeat
end wxRetryFetch

command wxClearFetch
   put "" into sFetchTargets
   put empty into sFetchHave
   put 0 into sFetchTries
end wxClearFetch

-- Forget what we last published, so a new handshake's republish cadence can
-- never resurrect the previous attempt's blob (the nonce guard would reject
-- it anyway; this just stops the noise at the source).
command wxClearPublished
   put empty into sPubHead
   put empty into sPubChunks
   put 0 into sPubCount
end wxClearPublished

-- ---- apply the far side's blob -----------------------------------------------
-- pZip is the compressed body. Anything malformed is logged once and dropped -
-- the DHT is a public place and this parse is the boundary.
command wxApplyRemote pZip
   local tBody, tNonce, tKind, tSdp, tCut, tRestOffset
   try
      put textDecode(decompress(pZip), "UTF-8") into tBody
   catch tErr
      wxLog "Ignored a signaling blob that would not decompress (stale or foreign)."
      exit wxApplyRemote
   end try
   -- body = nonce LF type LF sdp; split on the first two LFs only (the SDP
   -- itself is full of line breaks, so a lineDelimiter walk would mangle it)
   put offset(numToChar(10), tBody) into tCut
   if tCut is 0 then
      exit wxApplyRemote
   end if
   put char 1 to (tCut - 1) of tBody into tNonce
   -- THE NONCE IS A FIXED SHAPE, checked HERE, before anything stores or compares
   -- it (2026-09-27): 8 lowercase hex, what wxRandomNonce mints on both sides.
   -- Until then this took whatever preceded the first LF, and wxApplyOffer's
   -- dedup compares ("n" & nonce): a nonce "an" spells "nan", which C's strtod
   -- reads as a NaN, equal to nothing, itself included (a Linux engine read two
   -- "nan" texts built that way unequal on 2026-09-26, OBSERVED; the NaN
   -- reading INFERRED; Windows unread: the suite's engine note 2.11) - so one
   -- offer was re-answered, and the peer rebuilt, on every delivery. The
   -- letter prefix is sound only for hex, so hex is what crosses this line.
   -- Dropped quietly, like a blob missing an LF above: the DHT hands back the
   -- same item on every poll, and a line per poll is noise.
   -- Pinned headlessly by tools/check-script-vectors.py against
   -- tests/dht_signal_golden.py; verified statically; needs an OXT pass.
   if not wxNonceValid(tNonce) then
      exit wxApplyRemote
   end if
   delete char 1 to tCut of tBody
   put offset(numToChar(10), tBody) into tCut
   if tCut is 0 then
      exit wxApplyRemote
   end if
   put char 1 to (tCut - 1) of tBody into tKind
   delete char 1 to tCut of tBody
   put tBody into tSdp
   if sRole is "join" then
      wxApplyOffer tNonce, tKind, tSdp
   else
      wxApplyAnswer tNonce, tKind, tSdp
   end if
end wxApplyRemote

-- Join side: a (possibly re-issued) offer. The nonce dedup means the same
-- offer delivered twice - normal, DHT lookups return whatever nodes still
-- hold - is answered exactly once.
command wxApplyOffer pNonce, pKind, pSdp
   local tR
   if pKind is not "offer" then
      exit wxApplyOffer
   end if
   -- Nonces are compared as TEXT, a letter on each side: bare `is` compares
   -- two number-like operands as NUMBERS (suite engine note 2.11, from the
   -- engine source; not yet observed), and an 8-hex nonce that reads as
   -- digits-e-digits overflows to +inf, so two DIFFERENT such nonces (about
   -- 1 in 120 each) compared equal: a fresh offer dropped as answered, a
   -- stale answer applied (2026-09-25). The wire format is unchanged. The
   -- prefix is sound because only 8-hex nonces get here (wxApplyRemote
   -- refuses the rest, 2026-09-27): no hex value supplies the "an" of a NaN.
   if ("n" & pNonce) is ("n" & sSeenOfferNonce) then
      exit wxApplyOffer -- already answered this exact offer
   end if
   -- a NEW offer while an old peer lingers = the host reconnected; follow it
   if sPeer is not empty and sPeer is not 0 then
      dcFreePeer(sPeer)
      put empty into sPeer
      put empty into sChan
   end if
   put dcCreatePeer(wxIceServers()) into sPeer
   if sPeer is 0 or sPeer is empty then
      wxLog "Could not create a peer connection:" && dcLastError()
      put empty into sPeer
      exit wxApplyOffer
   end if
   put pNonce into sSeenOfferNonce
   put pNonce into sNonce -- echoed into our answer blob
   put "gathering" into sPhase
   send "wxGatherWatch" to me in kWxGatherMs milliseconds
   wxClearPublished
   wxLog "Offer received. Building the answer (STUN)..."
   -- applying a remote OFFER makes libdatachannel produce the answer and start
   -- gathering; our own dcGatheringStateChange==complete publishes it. The
   -- channel itself arrives from the far side via dcChannelIncoming.
   put dcSetRemoteDescription(sPeer, pSdp, "offer") into tR
   if tR is not 0 then
      wxLog "Could not apply the offer:" && dcLastError()
   end if
end wxApplyOffer

-- Host side: an answer. Only the answer to the CURRENT offer counts.
command wxApplyAnswer pNonce, pKind, pSdp
   local tR
   if pKind is not "answer" then
      exit wxApplyAnswer
   end if
   -- as TEXT, a letter on each side (wxApplyOffer has why)
   if ("n" & pNonce) is not ("n" & sNonce) then
      exit wxApplyAnswer -- an answer to a previous offer (stale run); ignore
   end if
   if ("n" & pNonce) is ("n" & sSeenAnswerNonce) then
      exit wxApplyAnswer -- already applied
   end if
   put pNonce into sSeenAnswerNonce
   put "connecting" into sPhase
   wxLog "Answer received. Connecting..."
   put dcSetRemoteDescription(sPeer, pSdp, "answer") into tR
   if tR is not 0 then
      wxLog "Could not apply the answer:" && dcLastError()
   end if
end wxApplyAnswer

-- ---- DataChannelXT events (dispatched by dataChannelHelpers) -----------------

on dcGatheringStateChange pEvent
   -- 2 == complete -> the local description now contains every candidate;
   -- publish the one blob (the non-trickle shape; see wxPublishLocal)
   if pEvent["peer"] is sPeer and pEvent["state"] is 2 and sPhase is "gathering" then
      wxPublishLocal
   end if
end dcGatheringStateChange

on dcStateChange pEvent
   local tPair, tPath
   if pEvent["peer"] is not sPeer then
      exit dcStateChange
   end if
   switch pEvent["state"]
      case 2 -- connected
         put dcSelectedCandidatePair(sPeer) into tPair
         put wxPathLabel(tPair) into tPath
         wxLog "Peer connected -" && tPath
         break
      case 3 -- disconnected
      case 4 -- failed
         put "lost" into sPhase
         wxLog "Connection" && dcStateName(pEvent["state"]) & ". Reconnect (both sides) redoes the handshake; add a TURN line first if this keeps happening."
         break
      case 5 -- closed
         if sPhase is not "idle" then
            put "lost" into sPhase
            wxLog "Peer closed."
         end if
         break
   end switch
end dcStateChange

on dcChannelIncoming pEvent
   -- the joiner learns its channel here (the host made its own in wxBeginOffer)
   if pEvent["peer"] is sPeer then
      put pEvent["channel"] into sChan
   end if
end dcChannelIncoming

on dcChannelOpen pEvent
   if pEvent["channel"] is sChan then
      put "open" into sPhase
      wxLog "--- Channel open. The DHT's work is done; everything below is a direct DTLS link. Say something! ---"
   end if
end dcChannelOpen

on dcChannelClosed pEvent
   if pEvent["channel"] is sChan and sPhase is "open" then
      put "lost" into sPhase
      wxLog "Channel closed."
   end if
end dcChannelClosed

on dcMessage pEvent
   if pEvent["channel"] is not sChan then
      exit dcMessage
   end if
   if pEvent["text"] is not empty then
      wxLog pEvent["text"]
   else
      wxLog "(received" && the number of bytes in pEvent["payload"] && "binary bytes)"
   end if
end dcMessage

on dcChannelError pEvent
   wxLog "Channel error:" && pEvent["error"]
end dcChannelError

on dcQueueOverflow pEvent
   -- only possible if the poll loop stalls for a long time (a modal dialog
   -- left open); the native queue sheds newest-first and reports honestly
   wxLog "Warning:" && pEvent["dropped"] && "events were shed while the app was not polling."
end dcQueueOverflow

-- ---- chat --------------------------------------------------------------------
command wxSendMessage
   local tBody, tName, tLine, tR
   put wxTrim(the text of field "wxMsg") into tBody
   if tBody is empty then
      exit wxSendMessage
   end if
   if sChan is empty or sChan is 0 or not dcChannelIsOpen(sChan) then
      wxLog "The channel is not open yet - wait for the open line (or Reconnect)."
      exit wxSendMessage
   end if
   put wxTrim(the text of field "wxName") into tName
   if tName is empty then
      put "me" into tName
   end if
   put tName & ": " & tBody into tLine
   put dcSendText(sChan, tLine) into tR
   if tR is not 0 then
      wxLog "Send failed (" & tR & "):" && dcLastError()
      exit wxSendMessage
   end if
   wxLog "You: " & tBody
   set the text of field "wxMsg" to ""
end wxSendMessage

-- ---- the 1 Hz dashboard ------------------------------------------------------
command wxDashOnce
   local tDht, tState, tLine, tPollErr
   -- pin the stack: a `send ... in` tick has no defaultStack guarantee, and every
   -- control this reaches is named unqualified (OXT-ENGINE-NOTES 5.3)
   set the defaultStack to the short name of this stack
   if sChatPolling is not "true" then
      exit wxDashOnce
   end if
   -- Surface a dispatcher failure ONCE, in the demo's own log, and clear it.
   -- The helpers keep the note rather than printing it, because a library
   -- that writes into an app it knows nothing about is a nuisance; this is
   -- the app choosing to show it. Without this, a throw inside the poll
   -- dispatch is invisible: the events simply stop arriving and the window
   -- looks idle, which is how the 2026-08-18 hosting failure presented.
   put dcPollLastError() into tPollErr
   if tPollErr is not empty then
      dcPollClearError
      wxLog "Event dispatch problem:" && tPollErr
      wxLog "(The chat keeps polling. Please report this line - it names the event the engine refused.)"
   end if
   put btDhtState(sSession) into tDht
   if sDhtReady is not "true" and tDht["nodes"] is a number and tDht["nodes"] > 0 then
      put "true" into sDhtReady
   end if
   put "DHT nodes:" && tDht["nodes"] into tLine
   if sRole is not empty then
      put tLine && "| role:" && sRole && "| step:" && sPhase into tLine
   end if
   if sPeer is not empty and sPeer is not 0 then
      put dcPeerState(sPeer) into tState
      put tLine && "| peer:" && dcStateName(tState) into tLine
   end if
   wxSetStatus tLine
   send "wxDashOnce" to me in 1000 milliseconds
end wxDashOnce

-- ---- small helpers -----------------------------------------------------------
command wxSetStatus pText, pKind
   -- the kit's status line under the title band; pKind (ok/warn/bad/empty)
   -- colors it semantically, and the one-argument call sites stay muted
   if there is a field "uiStatus" then
      uiStatus pText, pKind
   end if
end wxSetStatus

command wxLog pMsg
   if there is no field "wxLog" then
      exit wxLog
   end if
   put pMsg & return after field "wxLog"
   set the vscroll of field "wxLog" to the formattedHeight of field "wxLog"
end wxLog

-- Direct or relayed? "typ relay" in either selected candidate means the
-- traffic rides a TURN server; anything else is a genuine direct path.
function wxPathLabel pPair
   if pPair["remoteCandidate"] is empty and pPair["localCandidate"] is empty then
      return "path not reported yet"
   end if
   if pPair["localCandidate"] contains "typ relay" or pPair["remoteCandidate"] contains "typ relay" then
      return "RELAYED through TURN (no direct path was possible)"
   end if
   return "DIRECT path (NAT traversal succeeded)"
end wxPathLabel

-- Is pNonce a nonce this wire format carries: exactly 8 characters, each a
-- LOWERCASE hex digit (the shape wxRandomNonce mints)? wxApplyRemote refuses
-- anything else at the parse boundary. Judged by code point, not with `is in`
-- or `contains`: those fold case while the caseSensitive is false (its
-- default), and "0123ABCD" is not a nonce this demo mints. Pure; mirrored by
-- nonce_valid() in tests/dht_signal_golden.py.
function wxNonceValid pNonce
   local tCh, tN
   if the number of chars of pNonce is not 8 then
      return false
   end if
   repeat for each char tCh in pNonce
      put charToNum(tCh) into tN
      if not ((tN >= 48 and tN <= 57) or (tN >= 97 and tN <= 102)) then
         return false
      end if
   end repeat
   return true
end wxNonceValid

-- 8 hex chars; a disambiguator, not a secret (the room code is the secret).
function wxRandomNonce
   local tHex, tI
   put "" into tHex
   repeat with tI = 1 to 8
      put char (random(16)) of "0123456789abcdef" after tHex
   end repeat
   return tHex
end wxRandomNonce

function wxTrim pText
   return word 1 to -1 of pText
end wxTrim

-- ---- the boot self-check ------------------------------------------------------
-- The plumbing is CARRIED (master: tools/demo-selfcheck.livecodescript; gate:
-- tools/check-demo-selfcheck-drift.py). What this file owns is the list of
-- assertions below - what is true about THIS demo at boot.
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

-- Every control name this script references, derived from the source rather
-- than hand-picked: a subset would go stale the first time somebody renames
-- one, and a missing control is not cosmetic - it is the "Chunk: error in
-- object expression" class, found at boot instead of when somebody clicks.
constant kWxScControls = "uiFooter,uiStatus,uiTitle,wxAgain,wxCode,wxCodeCap,wxCopy,wxDrop,wxHost,wxIce,wxIceCap,wxJoin,wxLog,wxMsg,wxName,wxNameCap,wxSend,wxTagline"

command wxScRun
   local tMissing, tVer, tState, tGather, tBytes, tPollErr, tErr, tPort
   scBegin "wxLog"
   put scMissing(kWxScControls) into tMissing
   scAssert "all 18 controls this script names exist (missing: " \
         & scShow(tMissing) & ")", (tMissing is empty)

   -- Nothing may be live at boot. A surviving peer or channel would hold a UDP
   -- port and its threads while the UI claims to be idle.
   scAssert "no peer connection at boot (sPeer is " & scShow(sPeer) & ")", \
         (sPeer is empty or sPeer is 0)
   scAssert "no data channel at boot (sChan is " & scShow(sChan) & ")", \
         (sChan is empty or sChan is 0)
   scAssert "the phase machine starts idle (got " & scShow(sPhase) & ")", \
         (sPhase is "idle")

   if sHaveDc is not "true" then
      scSkip "the datachannelxt surface and the carried helpers layer", \
            "the extension is not installed"
   else
      put dcLibraryVersion() into tVer
      scAssert "dcLibraryVersion names libdatachannel (" & tVer & ")", \
            (tVer contains "libdatachannel")
      put dcPeerState(0) into tState
      scAssert "dcPeerState(0) is -1 for a stale handle (got " & tState & ")", \
            (tState is -1)
      put dcLastError() into tErr
      scAssert "dcLastError is empty after a clean boot (" & scShow(tErr) & ")", \
            (tErr is empty)
      -- The helpers layer this file CARRIES: a demo running a stale copy of the
      -- library its own poll pump depends on is what the embedding prevents.
      put dcStateName(0) into tState
      scAssert "dcStateName(0) is new (got " & scShow(tState) & ")", (tState is "new")
      put dcGatheringName(0) into tGather
      scAssert "dcGatheringName(0) answers (got " & scShow(tGather) & ")", \
            (tGather is not empty)
      put dcFormatBytes(0) into tBytes
      scAssert "dcFormatBytes(0) answers (got " & scShow(tBytes) & ")", \
            (tBytes is not empty)
      put dcPollLastError() into tPollErr
      scAssert "the dc poll pump reports no error (" & scShow(tPollErr) & ")", \
            (tPollErr is empty)
   end if

   -- The DHT half. This demo needs BOTH members: datachannelxt carries the
   -- media, torrentxt carries the signaling that introduces the two peers.
   if sHaveBt is not "true" or sSession is empty or sSession is 0 then
      scSkip "the torrentxt DHT that carries the signaling", \
            "no session - the extension is absent, or another TorrentXT stack " \
            & "holds THE session (runbook trap 5.1)"
   else
      put btListenPort(sSession) into tPort
      scAssert "the session is listening (handle " & scShow(sSession) \
            & ", port " & scShow(tPort) & ")", (tPort > 0)
      put btLastError() into tErr
      scAssert "btLastError is empty after a clean boot (" & scShow(tErr) & ")", \
            (tErr is empty)
      scAssert "the demo's own poll loops are armed", (sChatPolling is "true")
   end if
   scArmProbe
end wxScRun
