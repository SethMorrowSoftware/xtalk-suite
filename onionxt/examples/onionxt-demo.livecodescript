-- onionxt-demo.livecodescript - an interactive, tabbed showcase of OnionXT.
--
-- Formatted like the sibling family's example stacks (SodiumXT's sodium-demo /
-- sodium-tests split, TorrentXT's examples/): a single stack, built entirely in
-- script on preOpenStack (no IDE design work needed), with a header bar, a tab
-- strip, a persistent status bar, and one content panel per feature. Controls use
-- a "prefix:role" naming scheme (the prefix is the owning tab, the role is the
-- control's job), so a single mouseUp router dispatches every click by parsing
-- the target's name, and each tab shows/hides its controls by name (no groups,
-- by design; `relayer` could move a control into one).
--
-- HOW TO RUN: make a new mainstack, set its stack script to this file, and open
-- it. That is the whole setup - this demo is SELF-CONTAINED: onionxt, the
-- onion-httpd oxh* HTTP layer, and the self-test harness the About tab runs are
-- all embedded below, so there is nothing to `start using`. Install sodiumxt as
-- an extension for the seed-derived service and SAFECOOKIE (SodiumXT ABI >= 6),
-- and have a tor daemon with its control port enabled. The About tab's
-- self-test. Everything here goes through the public ox* / oxh* surface (docs/05,
-- docs/10, examples/onion-httpd); nothing reaches into any private internals.
-- (The embedding is done by tools/sync-demo-embeds.py, which owns the region
-- between the sentinels below. Edit the sources under src/, never that region.)
--
-- WHY the flow differs from SodiumXT's demo: SodiumXT is synchronous pure compute
-- (a click calls sx* and the result is ready on the next line). OnionXT owns
-- long-lived network state and is asynchronous (CLAUDE.md), so a click KICKS OFF a
-- dial / publish / connect and the outcome arrives later through a callback. The
-- callbacks (onStatus, onDialStream) drive the UI: they update the status bar,
-- enable/disable buttons, and append to the logs. The Service tab delegates the
-- inbound-HTTP side (accept, parse, reply, close) to onion-httpd, so the demo only
-- supplies a route handler (demoServePage) for page mode and a folder for share
-- mode. Buttons are enabled only when their action is valid, so the flow guides you.
--
-- HONESTY (the suite convention): the library's engine evidence lives in
-- onionxt/CLAUDE.md (this tabbed demo has built, served, and swapped modes
-- on-engine against a live tor daemon; the ox* calls are the real feature
-- surface being demonstrated; the optional Mode B tor launch stays VERIFY in
-- the library). The demo UI was unified onto the suite kit 2026-08-14, so
-- the stack as a whole is verified statically and needs an OXT re-pass.
--
-- THE LOOK is the suite UI kit, carried verbatim between the marker lines
-- (master: tools/ui-kit.livecodescript; the drift gate holds every copy
-- byte-identical). Change the look in the master, never here.

-- ==========================================================================
-- Constants: window geometry, ports (docs/07: system tor 9050/9051, Tor Browser
-- 9150/9151), and defaults for the Dial / Address tabs.
-- ==========================================================================


-- >>> BEGIN EMBEDDED LIBRARIES (tools/sync-demo-embeds.py) >>>
-- Pasted from the sources below so this demo runs with NO `start
-- using` wiring. Do not edit inside these sentinels: run
-- `python3 tools/sync-demo-embeds.py` instead. The sources under
-- src/ stay the single source of truth for real projects.
--
-- Libraries come FIRST because OXT resolves script-level constants
-- and locals by lexical position.

-- ---- onionxt/src/onionxt.livecodescript ----
-- onionxt.livecodescript - the OnionXT library.
--
-- OnionXT is a Tor transport and rendezvous layer for OpenXTalk / the xTalk
-- family. It speaks SOCKS5 (RFC 1928 + Tor extensions) and the Tor control
-- protocol to a LOCALLY-RUNNING tor daemon; it does not embed or ship Tor. It
-- adds no cryptography (SodiumXT does that) and, in this form, no native code:
-- the SOCKS5 and control clients are engine socket I/O, and base32 / the
-- ed25519 scalar clamp are pure byte manipulation.
--
-- STATUS: implemented AND run on a real OXT engine against a live tor daemon.
-- The core paths are confirmed on-engine (onionxt/CLAUDE.md, the evidence
-- ledger): dialing through the SOCKS proxy, the control-port connect +
-- SAFECOOKIE auth, GETINFO / SETEVENTS, publishing a v3 onion service,
-- accepting an inbound (Tor-forwarded) connection, streaming data both ways,
-- and bootstrap/HS_DESC events. The offline surface runs inside every dated
-- suite paste from 2026-08-10 (oxSelfTest), and the pure-compute paths are
-- pinned by tools/onion-kat.py.
--
-- NOT yet exercised on an engine, each "verified statically; needs an OXT
-- pass + a live-Tor pass" (the still-VERIFY list in onionxt/CLAUDE.md, which
-- is the authority; this is its index): the optional Mode B launch
-- (oxLaunchTor / oxStopTor over `open process`, including the 2026-09-24
-- result checks); an OnionXT-to-OnionXT onion dial and the two-instance round
-- trip; the raw socket id a live accept hands oxPeerAccepted; the 2026-08-23
-- foreign-socket `pass` lines and the 2026-08-24 socket-message split on a
-- live socket; the 2026-09-09 oxWrite result capture and callback pins; the
-- four inline hypotheses (runbook B.12); and the live negative paths (a wrong
-- cookie, a stalled daemon, a peer vanishing mid-handshake, and which of the
-- two SOCKS timeout paths fires - distinguishable since 2026-09-24).
-- Until 2026-09-24 this header said "the only path NOT yet exercised is the
-- optional Mode B", which was true at bring-up and understated everything
-- added since; a carried header is read in every stack that embeds this file
-- and in the suite paste, so it lists rather than summarises.
--
-- Conventions (see CLAUDE.md): public API oxPascalCase; locals t..., params
-- p..., script-locals s..., constants k...; SOCKS5 is BINARY (byte / numToByte /
-- byteToNum), the control protocol is CRLF text; every socket op is async
-- (open / read / accept with message) so the one interpreter thread never blocks
-- on the network; loopback (127.0.0.1) only; every open has an idempotent close;
-- every wire error fails closed and tears the resource down.
--
-- The async model (CLAUDE.md): oxDial and oxCreateService return a HANDLE
-- immediately and complete later; the app learns the outcome through the
-- callbacks below, never by a blocking return. The callback contracts are:
--   status callback  <handler> pKind, pInfo
--       pKind = "control"   pInfo = "connected"|"authenticated"|"disconnected"
--                                   |"authfailed: <reason>"|"error: <reason>"
--       pKind = "bootstrap" pInfo = 0..100          (coalesced to <= ~4 Hz)
--       pKind = "ready"     pInfo = empty           (bootstrap reached 100)
--       pKind = "service"   pInfo = <address>.onion (ADD_ONION returned it)
--       pKind = "serviceReady" pInfo = <address>    (descriptor uploaded)
--       pKind = "notice"    pInfo = <diagnostic>    (e.g. an accepted peer's raw id)
--       pKind = "event"     pInfo = <raw 650 line>  (advanced; opt-in noise)
--   stream callback  <handler> pStream, pEvent, pData
--       pEvent = "open"   the SOCKS tunnel (or inbound peer) is live
--       pEvent = "data"   pData is an inbound Data chunk (app frames its own)
--       pEvent = "closed" the peer closed the stream
--       pEvent = "error"  pData is the error; the stream has been torn down
--   peer callback    <handler> pStream, pService, pPeerAddr
--       a remote peer reached a published service; pStream is a fresh inbound
--       stream handle (register a stream callback on it), pService its service
--       handle, pPeerAddr the (loopback) peer address Tor forwarded from.
--
-- Callbacks are delivered with `dispatch` to the callback owner (oxSetCallbackOwner,
-- default the topStack); a missing handler is a clean no-op, so an app wires only
-- the callbacks it needs.

-- ==========================================================================
-- Constants. Loopback host is fixed; only the ports are configurable (and
-- loopback-locked). Declared before first use (OXT resolves a constant by
-- lexical position; a forward reference silently evaluates to nothing).
-- ==========================================================================

constant kOxHost = "127.0.0.1"
constant kOxSocksPortDefault = 9050
constant kOxControlPortDefault = 9051
constant kOxVersion = "1.0.0"

-- A bootstrapping daemon accepts the TCP connection then stalls; bound every
-- handshake so a silent stall becomes a clean error (docs/02 state machine).
constant kOxHandshakeTimeout = 20000     -- milliseconds
-- Coalesce bootstrap/status updates so a flood of 650 lines cannot thrash a
-- field (CLAUDE.md: <= ~4 Hz). 250 ms = 4 Hz.
constant kOxStatusThrottle = 250         -- milliseconds
-- RFC 4648 base32, lowercase, no padding (docs/04). Pure bytes, no crypto.
constant kOxBase32Alphabet = "abcdefghijklmnopqrstuvwxyz234567"
-- The v3 address checksum preimage prefix and version byte (docs/04). SHA3-256
-- of (kOxChecksumPrefix & pubkey & version) gives the 2-byte checksum; the hash
-- itself is a SodiumXT call, never hand-rolled here.
constant kOxChecksumPrefix = ".onion checksum"
-- The two SAFECOOKIE HMAC key strings, verbatim from the Tor control-spec.
constant kOxSafeCookieServerKey = "Tor safe cookie authentication server-to-controller hash"
constant kOxSafeCookieClientKey = "Tor safe cookie authentication controller-to-server hash"

-- ==========================================================================
-- Script-local state. Handle tables are LiveCode associative arrays keyed by a
-- small integer handle or by the engine's socket id; a stale or closed id must
-- be a clean no-op / error, never a crash.
-- ==========================================================================

-- Configurable ports (default to a system tor; Tor Browser uses 9150 / 9151).
local sSocksPort
local sControlPort

-- Control connection and bootstrap state (see docs/03-control-port.md).
local sControlSocket        -- engine id of the open control socket, or empty
local sControlState         -- disconnected|connecting|protocolinfo|authenticating|authenticated|failed
local sControlMethods       -- offered auth methods (comma list) from PROTOCOLINFO
local sControlCookieFile     -- cookie-file path from PROTOCOLINFO (unescaped)
local sControlPassword       -- app-set password for HASHEDPASSWORD auth
local sControlCookieBytes    -- the 32 raw cookie bytes (SAFECOOKIE flow)
local sControlClientNonce    -- our SAFECOOKIE client nonce (raw bytes)
local sControlTorVersion     -- tor version string from GETINFO version
local sBootstrap             -- 0..100 bootstrap percent from STATUS_CLIENT

-- Control command pipeline. One command in flight at a time so replies match
-- commands (docs/03); further commands queue. Reply lines accumulate until the
-- space-separated final line terminates the reply.
local sCtlInFlight           -- label of the in-flight command, or empty
local sCtlReplyLines         -- accumulated reply text (newline-joined)
local sCtlInData             -- true while inside a 250+ CmdData block
local sCtlData               -- accumulated CmdData block text
local sCtlQueue              -- pending commands: lines of "label" & TAB & "command"

-- App-registered callback handler names and the object they dispatch to.
local sStatusCallback
local sPeerCallback
local sCallbackOwner         -- long id of the object whose script has the callbacks
local sLastStatusTick        -- `the milliseconds` of the last coalesced update

-- Handle tables.
local sStreams               -- keyed by integer stream handle (nested array)
local sSockToStream          -- keyed by socket id string -> stream handle
local sServices              -- keyed by integer service handle (nested array)
local sLocalToService        -- keyed by local port -> service handle
local sNextHandle            -- monotonic handle allocator (0 is never valid)

-- ==========================================================================
-- Configuration.
-- ==========================================================================

/**
Title: OnionXT

Author: xTalk Suite contributors

Description:
A Tor transport and rendezvous layer for OpenXTalk. OnionXT dials any TCP
endpoint through Tor's SOCKS5 proxy and creates and reaches v3 onion
services, whose address is an ed25519 public key. It talks to a tor daemon
that is already running on this machine (SOCKS 127.0.0.1:9050, control
127.0.0.1:9051 by default); it does not embed or ship Tor.

Everything is asynchronous. Commands that open something (<oxDial>,
<oxCreateService>) report a handle in the result at once, and the outcome
arrives later through the callbacks you register: a status callback, a
per-stream callback and a peer callback. Commands report empty or a
handle on success and an "OnionXT: ..." string on failure; every wire
error fails closed and tears the resource down.

OnionXT adds no cryptography. The payload is yours to seal (with SodiumXT),
and the deterministic-address, SAFECOOKIE and offline-checksum features
compose SodiumXT handlers (ABI 6 or later; ABI 7 for the checksum). Free
what you open with <oxShutdown>, for example on closeStack.

Tags: Networking, Tor
*/
/**
Summary: Set the local port of Tor's SOCKS proxy.

pPort: the SOCKS port on 127.0.0.1 (default 9050; Tor Browser uses 9150).

Example:
oxSetSocksPort 9150

Description:
Use <oxSetSocksPort> when tor listens somewhere other than 9050. Only the
port can be set; the host is always 127.0.0.1. It takes effect on the next
<oxDial>.

References: oxSetControlPort (handler), oxDial (handler)
*/
command oxSetSocksPort pPort
   -- Loopback-locked: only the port is settable, never the host (CLAUDE.md
   -- socket gotcha 6). Take effect on the next oxDial.
   put pPort into sSocksPort
end oxSetSocksPort

/**
Summary: Set the local port of tor's control connection.

pPort: the control port on 127.0.0.1 (default 9051; Tor Browser uses 9151).

Example:
oxSetControlPort 9151

Description:
Use <oxSetControlPort> before <oxConnectControl> when tor's control port is
not 9051. Only the port can be set; the host is always 127.0.0.1.

References: oxSetSocksPort (handler), oxConnectControl (handler)
*/
command oxSetControlPort pPort
   put pPort into sControlPort
end oxSetControlPort

/**
Summary: Store the password for tor's HASHEDPASSWORD control authentication.

pPassword: the control password configured for the tor daemon.

Example:
oxSetControlPassword "my control password"
oxConnectControl

Description:
Only needed when the daemon offers HASHEDPASSWORD authentication. Cookie
and SAFECOOKIE authentication need no password. Set it before
<oxConnectControl>.

References: oxConnectControl (handler)
*/
command oxSetControlPassword pPassword
   -- Only used if the daemon offers HASHEDPASSWORD auth (docs/03 step 2).
   put pPassword into sControlPassword
end oxSetControlPassword

/**
Summary: Name the object whose script holds your OnionXT callbacks.

pObjectLongId: the long id of the object that holds the callback handlers.

Example:
oxSetCallbackOwner the long id of me

Description:
Status, stream and peer callbacks are sent with dispatch to this object.
If you never set it they go to the topStack, which is usually but not
always your app's stack, so set it explicitly. A callback handler the
object does not define is a clean no-op, and an error thrown inside one is
caught so the transport keeps running.

References: oxSetStatusCallback (handler), oxSetPeerCallback (handler), oxSetStreamCallback (handler)
*/
command oxSetCallbackOwner pObjectLongId
   -- The object whose script holds the app callbacks. If unset, callbacks
   -- dispatch to the topStack; setting this explicitly (as the demo does) removes
   -- any ambiguity about which stack. Confirmed on-engine: with an explicit owner,
   -- onStatus / onPeer / onStreamData all resolve and fire.
   put pObjectLongId into sCallbackOwner
end oxSetCallbackOwner

/**
Summary: Register the handler that receives OnionXT status updates.

pHandlerName: the name of a handler in the callback owner's script, called with a kind and an info value.

Example:
oxSetStatusCallback "onTorStatus"

Description:
The handler receives two parameters, a kind and an info value. The kinds
are "control" (connected, authenticated, disconnected, or an "authfailed:"
or "error:" reason), "bootstrap" (0 to 100), "ready", "service" (a new
address), "serviceReady" (its descriptor is uploaded), "notice" and
"event" (a raw 650 line). Bootstrap updates are coalesced to about four
per second.

References: oxSetCallbackOwner (handler), oxConnectControl (handler), oxBootstrapProgress (handler)
*/
command oxSetStatusCallback pHandlerName
   put pHandlerName into sStatusCallback
end oxSetStatusCallback

/**
Summary: Register the handler called when a peer connects to one of your onion services.

pHandlerName: the name of a handler in the callback owner's script, called with a stream, a service and a peer address.

Example:
oxSetPeerCallback "onPeer"

Description:
The handler receives the new inbound stream handle, the service handle (or
empty when more than one service is live and OnionXT cannot tell which was
reached) and the loopback address Tor forwarded from. Register a stream
callback on the new stream inside this handler: reading starts only after
it returns.

References: oxCreateService (handler), oxSetStreamCallback (handler)
*/
command oxSetPeerCallback pHandlerName
   put pHandlerName into sPeerCallback
end oxSetPeerCallback

/**
Summary: Return the OnionXT version, and tor's version once it is known.

Returns: The library version, followed by the tor version in parentheses once the control connection has read it.

Example:
put oxVersion() into field "Version"

Description:
Before the control connection has answered, only the OnionXT version comes
back.

References: oxConnectControl (handler)
*/
function oxVersion
   -- The library version, plus the tor version once the control connection has
   -- answered GETINFO version (docs/05).
   if sControlTorVersion is empty then
      return kOxVersion
   end if
   return kOxVersion & " (tor " & sControlTorVersion & ")"
end oxVersion

-- ==========================================================================
-- Control connection, authentication, and the command pipeline
-- (docs/03-control-port.md). The connection is opened and authenticated
-- asynchronously; the app learns the outcome through the status callback.
-- ==========================================================================

/**
Summary: Open and authenticate the control connection to the tor daemon.

Example:
oxSetStatusCallback "onTorStatus"
oxConnectControl
if the result is not empty then answer the result

Description:
Use <oxConnectControl> before creating onion services or reading bootstrap
progress. It works asynchronously: it asks tor which authentication methods
it offers and uses the best one it can (SAFECOOKIE, cookie, none, then a
password). The
outcome arrives as a "control" status: "authenticated", or an "authfailed:"
or "error:" reason. A handshake that does not finish within 20 seconds is
torn down.

The result is an error at once only when a control connection is already
open; call <oxDisconnectControl> first to reconnect.

References: oxDisconnectControl (handler), oxIsControlAuthenticated (handler), oxSetStatusCallback (handler), oxIsReady (handler)
*/
command oxConnectControl
   -- Idempotent-ish: refuse a second concurrent connect rather than leak a
   -- socket. Disconnect first to reconnect.
   if sControlSocket is not empty then
      return "OnionXT: control connection already open (oxDisconnectControl first)"
   end if
   local tSocketID
   -- A named connection (|oxctl) so the id is stable and distinct from streams.
   put kOxHost & ":" & effectiveControlPort() & "|oxctl" into tSocketID
   put tSocketID into sControlSocket
   put "connecting" into sControlState
   put empty into sCtlInFlight
   put empty into sCtlReplyLines
   put false into sCtlInData
   put empty into sCtlQueue
   -- Bound the connect/handshake so a stalled daemon fails cleanly.
   set the socketTimeoutInterval to kOxHandshakeTimeout
   open socket to tSocketID with message "oxCtlOpened"
   -- A watchdog independent of the (repeating) socketTimeout: if we are not
   -- authenticated within the deadline, tear the connection down.
   send ("oxCtlDeadline " & quote & tSocketID & quote) to me in kOxHandshakeTimeout milliseconds
   return empty
end oxConnectControl

/**
Summary: Close the control connection.

Example:
oxDisconnectControl

Description:
Closes the control socket and resets the control state. It is safe to call
when nothing is open. Services created with Flags=Detach stay published;
remove them with <oxRemoveService> first if they should go.

References: oxConnectControl (handler), oxShutdown (handler)
*/
command oxDisconnectControl
   -- Idempotent close of the control socket and reset of all control state.
   if sControlSocket is not empty then
      oxSafeCloseSocket sControlSocket
   end if
   put empty into sControlSocket
   put "disconnected" into sControlState
   put empty into sCtlInFlight
   put empty into sCtlReplyLines
   put false into sCtlInData
   put empty into sCtlQueue
   put empty into sControlCookieBytes
   put empty into sControlClientNonce
end oxDisconnectControl

/**
Summary: Tell whether the control connection has authenticated.

Returns: true once the control connection is authenticated, otherwise false.

Example:
if oxIsControlAuthenticated() then oxCreateService 80, 8080

Description:
Service creation needs an authenticated control connection.

References: oxConnectControl (handler), oxIsReady (handler)
*/
function oxIsControlAuthenticated
   return (sControlState is "authenticated")
end oxIsControlAuthenticated

/**
Summary: Return tor's bootstrap progress.

Returns: A number from 0 to 100; 0 until tor has reported any progress.

Example:
put oxBootstrapProgress() & "%" into field "Progress"

Description:
The value comes from tor's bootstrap status over the control connection, so
it stays 0 until <oxConnectControl> has authenticated. A cold tor can take
tens of seconds to reach 100.

References: oxIsReady (handler), oxSetStatusCallback (handler)
*/
function oxBootstrapProgress
   if sBootstrap is empty then
      return 0
   end if
   return sBootstrap
end oxBootstrapProgress

/**
Summary: Tell whether tor is fully bootstrapped and the control connection is authenticated.

Returns: true when bootstrap is at 100 and the control connection is authenticated, otherwise false.

Example:
if oxIsReady() then enable button "Publish"

Description:
This is daemon readiness only. Whether a particular published service can
be reached yet is <oxServiceIsReady>.

References: oxBootstrapProgress (handler), oxIsControlAuthenticated (handler), oxServiceIsReady (handler)
*/
function oxIsReady
   -- Ready to carry traffic once bootstrapped to 100 and the control port is
   -- authenticated. A published service's own reachability is reported
   -- separately via the "serviceReady" status (HS_DESC UPLOADED).
   return (sBootstrap is 100) and (sControlState is "authenticated")
end oxIsReady

on oxCtlOpened pSocketID
   -- The control TCP connection is up. Start the single persistent line reader
   -- and kick the auth dance with PROTOCOLINFO (allowed pre-auth).
   if pSocketID is not sControlSocket then
      exit oxCtlOpened          -- a stale socket; ignore
   end if
   put "protocolinfo" into sControlState
   oxStatusUpdate "control", "connected"
   -- One outstanding CRLF read at a time; re-armed at the end of oxCtlLine.
   read from socket pSocketID until crlf with message "oxCtlLine"
   oxCtlSend "PROTOCOLINFO 1", "protocolinfo"
end oxCtlOpened

private command oxCtlSend pCommand, pLabel
   -- Send a control command, or queue it if one is already in flight so replies
   -- always match commands (docs/03: keep a single in-flight command queue).
   if sControlSocket is empty then
      exit oxCtlSend
   end if
   if sCtlInFlight is not empty then
      put pLabel & tab & pCommand & return after sCtlQueue
      exit oxCtlSend
   end if
   put pLabel into sCtlInFlight
   put empty into sCtlReplyLines
   put false into sCtlInData
   put empty into sCtlData
   -- Commands are ASCII text; textEncode gives the exact wire bytes, then the
   -- CRLF terminator (docs/03 line framing).
   write textEncode(pCommand & oxCrlf(), "UTF-8") to socket sControlSocket
end oxCtlSend

private command oxCtlDrainQueue
   -- Send the next queued command, if any. Called when a reply completes.
   if sCtlQueue is empty then
      exit oxCtlDrainQueue
   end if
   local tLine, tLabel, tCommand, tSaved
   put line 1 of sCtlQueue into tLine
   delete line 1 of sCtlQueue
   put the itemDelimiter into tSaved
   set the itemDelimiter to tab
   put item 1 of tLine into tLabel
   put item 2 to -1 of tLine into tCommand
   set the itemDelimiter to tSaved
   oxCtlSend tCommand, tLabel
end oxCtlDrainQueue

on oxCtlLine pSocketID, pData
   -- The persistent control-port line reader. Demultiplexes unsolicited 650
   -- events from command replies, reassembles multi-line replies, and honours
   -- the 250-/250+/'.'/250 space framing (docs/03).
   if pSocketID is not sControlSocket then
      exit oxCtlLine            -- a stale socket; ignore
   end if
   local tLine
   -- Control replies are ASCII; decode as text, then strip the line terminator.
   -- Confirmed on-engine: `read until crlf` returns the trailing CRLF and
   -- oxStripLineEnd removes it, so auth / GETINFO / events all parse correctly.
   put textDecode(pData, "UTF-8") into tLine
   put oxStripLineEnd(tLine) into tLine

   if sCtlInData then
      -- Inside a 250+ CmdData block: a lone "." ends it; other lines are data
      -- with any doubled leading dot un-stuffed (docs/03, RFC 2821 dot-stuffing).
      if tLine is "." then
         put false into sCtlInData
      else
         if char 1 to 2 of tLine is ".." then
            delete char 1 of tLine
         end if
         put tLine & return after sCtlData
      end if
      oxCtlRearm pSocketID
      exit oxCtlLine
   end if

   if the length of tLine < 3 then
      oxCtlRearm pSocketID      -- malformed / empty; skip
      exit oxCtlLine
   end if

   local tCode, tSep
   put char 1 to 3 of tLine into tCode
   put char 4 of tLine into tSep

   if tCode is "650" then
      -- An asynchronous event. Route it to the event handler, never to the
      -- pending-command continuation.
      oxHandleEvent tLine
      oxCtlRearm pSocketID
      exit oxCtlLine
   end if

   -- A command-reply line. Accumulate it and act on the frame control byte.
   put tLine & return after sCtlReplyLines
   if tSep is "+" then
      put true into sCtlInData
   else if tSep is space or tSep is empty then
      -- Space (or a 3-char line) terminates the reply.
      oxCtlReplyComplete
      put empty into sCtlInFlight
      put empty into sCtlReplyLines
      oxCtlDrainQueue
   end if
   -- "-" continuation: just keep reading.
   oxCtlRearm pSocketID
end oxCtlLine

private command oxCtlRearm pSocketID
   -- Keep exactly one read outstanding, but only while the socket is still ours.
   if pSocketID is sControlSocket then
      read from socket pSocketID until crlf with message "oxCtlLine"
   end if
end oxCtlRearm

private command oxCtlReplyComplete
   -- Dispatch the just-completed reply to the continuation for the in-flight
   -- command. if/else-if, not switch (the static gate rejects `end switch`).
   -- tReplyOp, NOT tOp: a t-prefixed "tOp" lowercases to `top`, a reserved OXT
   -- property, and the engine would parse it as the keyword, not this variable
   -- (the prefixed-token-shadow trap, CLAUDE.md gotcha 2).
   local tLabel, tReplyOp, tArg, tSaved
   put sCtlInFlight into tLabel
   put the itemDelimiter into tSaved
   set the itemDelimiter to ":"
   put item 1 of tLabel into tReplyOp
   put item 2 to -1 of tLabel into tArg
   set the itemDelimiter to tSaved

   if tReplyOp is "protocolinfo" then
      oxParseProtocolInfo sCtlReplyLines
      oxChooseAuthAndStart
   else if tReplyOp is "authchallenge" then
      oxHandleAuthChallenge sCtlReplyLines
   else if tReplyOp is "authenticate" then
      oxHandleAuthResult sCtlReplyLines
   else if tReplyOp is "setevents" then
      -- 250 OK expected; nothing to do on success.
   else if tReplyOp is "getinfo-version" then
      oxParseTorVersion sCtlReplyLines
   else if tReplyOp is "getinfo-bootstrap" then
      oxParseBootstrapPhase sCtlReplyLines
   else if tReplyOp is "add_onion" then
      oxHandleAddOnionReply tArg, sCtlReplyLines
   else if tReplyOp is "del_onion" then
      -- 250 OK on success, 552 if unknown; the removal already forgot local
      -- state, so nothing further is required here.
   end if
end oxCtlReplyComplete

private command oxParseProtocolInfo pReply
   -- Extract the offered auth methods and (for cookie auth) the cookie-file path
   -- from the PROTOCOLINFO reply (docs/03 step 1).
   put empty into sControlMethods
   put empty into sControlCookieFile
   local tLine
   repeat for each line tLine in pReply
      if "AUTH METHODS=" is in tLine then
         -- METHODS=<comma list> [COOKIEFILE="<quoted, C-escaped path>"]
         put oxFieldAfter(tLine, "METHODS=") into sControlMethods
         if "COOKIEFILE=" is in tLine then
            put oxCUnescape(oxQuotedValueAfter(tLine, "COOKIEFILE=")) into sControlCookieFile
         end if
      end if
   end repeat
end oxParseProtocolInfo

private command oxChooseAuthAndStart
   -- Priority SAFECOOKIE > COOKIE > NULL > HASHEDPASSWORD (docs/03), but degrade
   -- past any method whose prerequisite is missing rather than fail: SAFECOOKIE
   -- needs SodiumXT HMAC-SHA256 and randomness (docs/08), COOKIE needs the
   -- readable cookie file, HASHEDPASSWORD needs an app-set password.
   put "authenticating" into sControlState

   if oxMethodOffered("SAFECOOKIE") and oxSodiumHasHmac() and oxSodiumHasRandom() then
      if oxLoadCookie() then
         oxStartSafeCookie
         exit oxChooseAuthAndStart
      end if
   end if
   if oxMethodOffered("COOKIE") then
      if oxLoadCookie() then
         local tHex
         put oxBytesToHex(sControlCookieBytes) into tHex
         oxCtlSend "AUTHENTICATE " & tHex, "authenticate"
         exit oxChooseAuthAndStart
      end if
   end if
   if oxMethodOffered("NULL") then
      oxCtlSend "AUTHENTICATE", "authenticate"
      exit oxChooseAuthAndStart
   end if
   if oxMethodOffered("HASHEDPASSWORD") and sControlPassword is not empty then
      -- Quote the password; escape backslash and double-quote (docs/03).
      oxCtlSend "AUTHENTICATE " & quote & oxQuoteEscape(sControlPassword) & quote, "authenticate"
      exit oxChooseAuthAndStart
   end if

   put "failed" into sControlState
   oxStatusUpdate "control", "authfailed: no usable auth method (offered " & sControlMethods & ")"
   oxDisconnectControl
end oxChooseAuthAndStart

private command oxStartSafeCookie
   -- SAFECOOKIE step A: send a 32-byte client nonce as hex (docs/03 step 2).
   put oxRandomBytes(32) into sControlClientNonce
   oxCtlSend "AUTHCHALLENGE SAFECOOKIE " & oxBytesToHex(sControlClientNonce), "authchallenge"
end oxStartSafeCookie

private command oxHandleAuthChallenge pReply
   -- SAFECOOKIE step B/C/D. The reply is a SINGLE final line:
   -- 250 AUTHCHALLENGE SERVERHASH=<hex> SERVERNONCE=<hex> (docs/03; the reply is
   -- space-separated, not a 250- continuation).
   local tLine, tServerHashHex, tServerNonceHex
   put line 1 of pReply into tLine
   if char 1 to 3 of tLine is not "250" then
      put "failed" into sControlState
      oxStatusUpdate "control", "authfailed: AUTHCHALLENGE rejected (" & tLine & ")"
      oxDisconnectControl
      exit oxHandleAuthChallenge
   end if
   put oxFieldAfter(tLine, "SERVERHASH=") into tServerHashHex
   put oxFieldAfter(tLine, "SERVERNONCE=") into tServerNonceHex

   local tServerNonce, tMessage, tExpected, tOk
   put oxHexToBytes(tServerNonceHex) into tServerNonce
   -- HMAC message = CookieBytes || ClientNonce || ServerNonce (docs/03).
   put sControlCookieBytes & sControlClientNonce & tServerNonce into tMessage
   put oxHmac(kOxSafeCookieServerKey, tMessage) into tExpected
   -- Verify the server hash in constant time; a mismatch means the far end does
   -- not hold the cookie (not the real Tor), so abort and do NOT authenticate.
   put oxConstantTimeEqual(tExpected, oxHexToBytes(tServerHashHex)) into tOk
   if not tOk then
      put "failed" into sControlState
      oxStatusUpdate "control", "authfailed: SAFECOOKIE server hash mismatch (not the real Tor?)"
      oxDisconnectControl
      exit oxHandleAuthChallenge
   end if
   -- Step D: authenticate with the controller-to-server hash.
   local tClientHash
   put oxHmac(kOxSafeCookieClientKey, tMessage) into tClientHash
   oxCtlSend "AUTHENTICATE " & oxBytesToHex(tClientHash), "authenticate"
end oxHandleAuthChallenge

private command oxHandleAuthResult pReply
   -- 250 OK => authenticated; anything else (515 bad auth, 514 required) fails
   -- closed (docs/03; there is no unauthenticated fallback, CLAUDE.md rule 4).
   local tLine
   put line 1 of pReply into tLine
   if char 1 to 3 of tLine is "250" then
      put "authenticated" into sControlState
      oxStatusUpdate "control", "authenticated"
      -- Subscribe to the events we care about and learn the tor version.
      oxCtlSend "SETEVENTS STATUS_CLIENT HS_DESC CIRC STREAM", "setevents"
      oxCtlSend "GETINFO version", "getinfo-version"
      -- Query the CURRENT bootstrap phase once. STATUS_CLIENT BOOTSTRAP events
      -- only fire WHILE tor is bootstrapping, so a daemon already at 100% when we
      -- connect emits none and the UI would sit at 0. This one GETINFO seeds it.
      oxCtlSend "GETINFO status/bootstrap-phase", "getinfo-bootstrap"
   else
      put "failed" into sControlState
      oxStatusUpdate "control", "authfailed: " & tLine
      oxDisconnectControl
   end if
end oxHandleAuthResult

private command oxParseTorVersion pReply
   -- 250-version=<x> then 250 OK (docs/03). Pull the version value.
   local tLine
   repeat for each line tLine in pReply
      if "version=" is in tLine then
         put oxFieldAfter(tLine, "version=") into sControlTorVersion
      end if
   end repeat
end oxParseTorVersion

private command oxParseBootstrapPhase pReply
   -- Reply to GETINFO status/bootstrap-phase, carrying the CURRENT bootstrap state
   -- (unlike the STATUS_CLIENT event, which only fires while bootstrapping). Line:
   --   250-status/bootstrap-phase=NOTICE BOOTSTRAP PROGRESS=100 TAG=done SUMMARY="..."
   -- Parse PROGRESS= the same way as the live event so the UI is seeded on connect.
   local tLine, tProgress
   repeat for each line tLine in pReply
      if "PROGRESS=" is in tLine then
         put oxFieldAfter(tLine, "PROGRESS=") into tProgress
         if tProgress is not empty and tProgress is an integer then
            put tProgress into sBootstrap
            oxStatusUpdate "bootstrap", tProgress
            if tProgress is 100 then
               oxStatusUpdate "ready", empty
            end if
         end if
      end if
   end repeat
end oxParseBootstrapPhase

on oxCtlDeadline pSocketID
   -- Handshake watchdog: if this control socket never reached authenticated,
   -- tear it down with a clean error (docs/07: a stalled bootstrap must not hang).
   if pSocketID is not sControlSocket then
      exit oxCtlDeadline
   end if
   if sControlState is not "authenticated" then
      oxStatusUpdate "control", "error: control authentication timed out"
      oxDisconnectControl
   end if
end oxCtlDeadline

-- ==========================================================================
-- Event handling: bootstrap progress and onion-descriptor readiness
-- (docs/03 step 5). 650 lines are tolerant-parsed; never hard-fail on an
-- unrecognized token (the control-spec requires controllers to tolerate them).
-- ==========================================================================

private command oxHandleEvent pLine
   local tType
   put word 2 of pLine into tType
   if tType is "STATUS_CLIENT" then
      if "BOOTSTRAP" is in pLine then
         local tProgress
         put oxFieldAfter(pLine, "PROGRESS=") into tProgress
         if tProgress is not empty and tProgress is an integer then
            put tProgress into sBootstrap
            oxStatusUpdate "bootstrap", tProgress
            if tProgress is 100 then
               oxStatusUpdate "ready", empty
            end if
         end if
      end if
   else if tType is "HS_DESC" then
      -- Positional: HS_DESC <Action> <HSAddress> ... . Our service is reachable
      -- once we see UPLOADED for its address (docs/03 step 5).
      local tAction, tAddress
      put word 3 of pLine into tAction
      put word 4 of pLine into tAddress
      if tAction is "UPLOADED" then
         oxMarkServiceReady tAddress
         oxStatusUpdate "serviceReady", tAddress
      end if
   else
      -- CIRC / STREAM and anything else are diagnostic; surface raw for advanced
      -- apps that opted into an "event" status, otherwise ignored.
      oxStatusUpdate "event", pLine
   end if
end oxHandleEvent

private command oxMarkServiceReady pAddress
   local tKey, tCore
   -- The event carries the ServiceID (no ".onion"); match either spelling.
   put pAddress into tCore
   if tCore ends with ".onion" then
      put char 1 to -7 of tCore into tCore
   end if
   repeat for each key tKey in sServices
      if sServices[tKey]["serviceID"] is tCore then
         put true into sServices[tKey]["ready"]
      end if
   end repeat
end oxMarkServiceReady

private command oxStatusUpdate pKind, pInfo
   -- Deliver a status update to the app, coalescing the high-frequency bootstrap
   -- stream to <= ~4 Hz (CLAUDE.md). Terminal/rare kinds are always delivered.
   if pKind is "bootstrap" and pInfo is not 100 then
      local tNow
      put the milliseconds into tNow
      if sLastStatusTick is not empty and (tNow - sLastStatusTick) < kOxStatusThrottle then
         exit oxStatusUpdate   -- coalesce: drop this intermediate tick
      end if
      put tNow into sLastStatusTick
   end if
   oxDispatch sStatusCallback, pKind, pInfo, empty
end oxStatusUpdate

-- ==========================================================================
-- Outbound: dialing through SOCKS5 (docs/02-socks5-client.md). A callback-driven
-- state machine: greet, CONNECT with ATYP=3 (Tor resolves the name; never a
-- local DNS lookup), parse the reply, hand up a raw byte-stream tunnel.
-- ==========================================================================

/**
Summary: Open a stream to a host and port through Tor.

pHost: a .onion address or a host name; Tor resolves it, never the local machine.

pPort: the port to connect to, 1 to 65535.

Example:
oxDial "example.onion", 80
put the result into tStream
if tStream is an integer then oxSetStreamCallback tStream, "onStream"

Description:
Use <oxDial> to reach any TCP endpoint anonymously. The result is a stream
handle at once, or an "OnionXT: ..." error for an empty host or a bad
port. The SOCKS5 handshake then runs asynchronously: the stream callback
receives "open" when the tunnel is live or "error" with a reason (a SOCKS
failure, a refused connection, or a handshake that took longer than 20
seconds), after which the stream is already closed.

Register the stream callback straight after dialing. The tor daemon must be
running; the control connection is not needed for dialing.

References: oxSetStreamCallback (handler), oxWrite (handler), oxCloseStream (handler), oxTransportDial (handler)
*/
command oxDial pHost, pPort
   -- Reports a stream handle through `the result` immediately; the SOCKS
   -- handshake completes asynchronously and the stream's callback receives
   -- "open" or "error" (CLAUDE.md async model).
   if pHost is empty then
      return "OnionXT: oxDial needs a host (a .onion or clearnet name)"
   end if
   if pPort is not an integer or pPort < 1 or pPort > 65535 then
      return "OnionXT: oxDial needs a port in 1..65535"
   end if
   local tHandle, tConnName, tSocketID
   put oxAllocHandle() into tHandle
   -- A NON-numeric connection name so several streams to 127.0.0.1:9050 get
   -- distinct socket ids, and so they never collide with the numeric names the
   -- accept loop assigns (the id separator is a vertical bar, docs LiveCode ref).
   put "oxs" & tHandle into tConnName
   put kOxHost & ":" & effectiveSocksPort() & "|" & tConnName into tSocketID
   put tSocketID into sStreams[tHandle]["socketID"]
   put "connecting" into sStreams[tHandle]["state"]
   put pHost into sStreams[tHandle]["host"]
   put pPort into sStreams[tHandle]["port"]
   put "dial" into sStreams[tHandle]["kind"]
   put empty into sStreams[tHandle]["callback"]
   put tHandle into sSockToStream[tSocketID]
   set the socketTimeoutInterval to kOxHandshakeTimeout
   open socket to tSocketID with message "oxSocksOpened"
   send ("oxStreamDeadline " & tHandle) to me in kOxHandshakeTimeout milliseconds
   return tHandle
end oxDial

/**
Summary: Register the handler that receives a stream's events and data.

pStream: a stream handle from oxDial or from the peer callback.

pHandlerName: the name of a handler in the callback owner's script, called with a stream, an event and data.

Example:
oxSetStreamCallback tStream, "onStream"

Description:
The handler receives the stream handle, an event and data. The events are
"open" (the tunnel or inbound peer is live), "data" (the third parameter
is an inbound chunk of binary data), "closed" (the far side closed) and
"error" (the third parameter is the reason; the stream is already torn
down). Chunks arrive as the network delivers them; your app reassembles its
own messages.

The result is an error for an unknown stream handle, otherwise empty.

References: oxDial (handler), oxSetPeerCallback (handler), oxWrite (handler)
*/
command oxSetStreamCallback pStream, pHandlerName
   if sStreams[pStream]["socketID"] is empty then
      return "OnionXT: unknown stream handle " & pStream
   end if
   put pHandlerName into sStreams[pStream]["callback"]
   return empty
end oxSetStreamCallback

/**
Summary: Write bytes to an open stream.

pStream: a stream handle whose state is connected.

pData: the binary data to send, already encrypted by your app if it needs to be.

Example:
oxWrite tStream, textEncode("hello", "UTF-8")
if the result is not empty then answer the result

Description:
OnionXT does not encrypt or frame what you send. The result is empty on
success, or an "OnionXT: ..." error when the stream is not open or the
engine reports that the write failed.

References: oxDial (handler), oxStreamState (handler), oxTransportSend (handler)
*/
command oxWrite pStream, pData
   -- Write app bytes (already sealed by the app via SodiumXT) to the
   -- tunnel. OnionXT does not encrypt (docs/02).
   --
   -- THE WRITE RESULT IS READ, AND IT DID NOT USED TO BE (2026-09-09). The
   -- engine reports a socket write failure in `the result`, and the bare
   -- `return empty` that stood here overwrote it unconditionally - so a
   -- broken tunnel was reported to every caller as a successful send. That is
   -- the opposite of this module's documented contract (docs/05: "Commands set
   -- `the result` to empty on success, or to a clear, human-readable error
   -- string on failure ... Every wire error fails closed and tears the
   -- resource down"), and 93 call sites across the suite branch on it, so all
   -- of them were dead code on the failure path.
   --
   -- The most reachable consequence is the onion send pump, which paces
   -- ENTIRELY on this return: nocloud's own comment says "We pace with the
   -- kOnionPumpTick timer + oxWrite's error return instead", so a receiver
   -- that aborts mid-transfer left the sender writing into a dead socket
   -- forever instead of aborting the serve.
   --
   -- `the result` must be captured into a local on the very next line: any
   -- intervening statement can clear it, which is the same one-statement
   -- discipline this file already uses around `open socket`.
   local tWriteErr
   if sStreams[pStream]["state"] is not "connected" then
      return "OnionXT: stream " & pStream & " is not open"
   end if
   write pData to socket sStreams[pStream]["socketID"]
   put the result into tWriteErr
   if tWriteErr is not empty then
      return "OnionXT: write to stream " & pStream & " failed:" && tWriteErr
   end if
   return empty
end oxWrite

/**
Summary: Close a stream and forget its handle.

pStream: a stream handle.

Example:
oxCloseStream tStream

Description:
Safe to call more than once; an unknown or stale handle is a no-op. No
"closed" event is delivered for a stream you close yourself.

References: oxDial (handler), oxShutdown (handler)
*/
command oxCloseStream pStream
   -- Idempotent close of the stream socket; forget the handle. A stale handle is
   -- a clean no-op.
   if sStreams[pStream]["socketID"] is empty then
      exit oxCloseStream
   end if
   oxSafeCloseSocket sStreams[pStream]["socketID"]
   delete variable sSockToStream[sStreams[pStream]["socketID"]]
   delete variable sStreams[pStream]
end oxCloseStream

/**
Summary: Return the current state of a stream.

pStream: a stream handle.

Returns: The stream's state, such as "connecting" or "connected", or "unknown" for a stale or never-opened handle.

Example:
if oxStreamState(tStream) is "connected" then oxWrite tStream, tData

Description:
Use it to check a stream before writing; <oxWrite> refuses any stream that
is not "connected".

References: oxDial (handler), oxWrite (handler)
*/
function oxStreamState pStream
   if sStreams[pStream]["socketID"] is empty then
      return "unknown"
   end if
   return sStreams[pStream]["state"]
end oxStreamState

on oxSocksOpened pSocketID
   -- TCP up: send the method-negotiation greeting 05 01 00 (VER=5, 1 method,
   -- method 00 = no auth) and read the 2-byte method selection (docs/02 step 1).
   local tHandle
   put sSockToStream[pSocketID] into tHandle
   if tHandle is empty then
      exit oxSocksOpened        -- stale
   end if
   put "greeting" into sStreams[tHandle]["state"]
   write numToByte(5) & numToByte(1) & numToByte(0) to socket pSocketID
   read from socket pSocketID for 2 with message "oxSocksMethod"
end oxSocksOpened

on oxSocksMethod pSocketID, pData
   local tHandle
   put sSockToStream[pSocketID] into tHandle
   if tHandle is empty then
      exit oxSocksMethod
   end if
   if the number of bytes of pData < 2 then
      oxStreamFail tHandle, "SOCKS greeting reply truncated"
      exit oxSocksMethod
   end if
   local tVer, tMethod
   put byteToNum(byte 1 of pData) into tVer
   put byteToNum(byte 2 of pData) into tMethod
   if tVer is not 5 then
      oxStreamFail tHandle, "SOCKS server is not version 5"
      exit oxSocksMethod
   end if
   if tMethod is not 0 then
      -- 0xFF = no acceptable methods; anything non-zero we do not offer. Fail
      -- closed; on loopback no auth is needed and its absence is a misconfig to
      -- surface, not paper over (docs/02).
      oxStreamFail tHandle, "SOCKS server demands an auth method OnionXT does not offer (0x" & oxByteHex(tMethod) & ")"
      exit oxSocksMethod
   end if
   -- Method OK: send the CONNECT request with ATYP=3 (domain name) so TOR
   -- resolves pHost. This is the anonymity-critical choice (docs/02 step 2).
   put "connect" into sStreams[tHandle]["state"]
   local tHost, tHostBytes, tPort, tRequest
   put sStreams[tHandle]["host"] into tHost
   put textEncode(tHost, "UTF-8") into tHostBytes
   if the number of bytes of tHostBytes > 255 then
      oxStreamFail tHandle, "SOCKS host name exceeds 255 bytes"
      exit oxSocksMethod
   end if
   put sStreams[tHandle]["port"] into tPort
   -- 05 01 00 03 <len> <host bytes> <port-hi> <port-lo>. The port is 2 bytes
   -- big-endian; build it by hand so the wire bytes are self-evident (do not use
   -- binaryEncode "S", which is host order, docs LiveCode ref).
   put numToByte(5) & numToByte(1) & numToByte(0) & numToByte(3) into tRequest
   put numToByte(the number of bytes of tHostBytes) after tRequest
   put tHostBytes after tRequest
   put numToByte(tPort div 256) & numToByte(tPort mod 256) after tRequest
   write tRequest to socket pSocketID
   -- Read the fixed 4-byte reply head (VER REP RSV ATYP); the BND.ADDR that
   -- follows is variable and framed by ATYP (docs/02 step 3).
   put "replyhead" into sStreams[tHandle]["state"]
   read from socket pSocketID for 4 with message "oxSocksReplyHead"
end oxSocksMethod

on oxSocksReplyHead pSocketID, pData
   local tHandle
   put sSockToStream[pSocketID] into tHandle
   if tHandle is empty then
      exit oxSocksReplyHead
   end if
   if the number of bytes of pData < 4 then
      oxStreamFail tHandle, "SOCKS reply head truncated"
      exit oxSocksReplyHead
   end if
   local tVer, tRep, tAtyp
   put byteToNum(byte 1 of pData) into tVer
   put byteToNum(byte 2 of pData) into tRep
   put byteToNum(byte 4 of pData) into tAtyp
   if tRep is not 0 then
      -- Any non-zero REP is failure. Map it (incl. Tor's onion 0xF0..0xF7) to a
      -- human message and tear down (docs/02 REP table; CLAUDE.md rule 4).
      oxStreamFail tHandle, oxSocksRepMessage(tRep)
      exit oxSocksReplyHead
   end if
   put tAtyp into sStreams[tHandle]["atyp"]
   -- Consume BND.ADDR + 2-byte BND.PORT. Length depends on ATYP: 01 -> 4, 04 ->
   -- 16, 03 -> one length byte then that many. We do not use BND.ADDR; we just
   -- frame past it so the socket is left at the start of the tunnel payload.
   if tAtyp is 1 then
      put "replyrest" into sStreams[tHandle]["state"]
      read from socket pSocketID for 6 with message "oxSocksReplyDone"     -- 4 + 2
   else if tAtyp is 4 then
      put "replyrest" into sStreams[tHandle]["state"]
      read from socket pSocketID for 18 with message "oxSocksReplyDone"    -- 16 + 2
   else if tAtyp is 3 then
      put "replylen" into sStreams[tHandle]["state"]
      read from socket pSocketID for 1 with message "oxSocksReplyLen"
   else
      oxStreamFail tHandle, "SOCKS reply has an unknown address type (" & tAtyp & ")"
   end if
end oxSocksReplyHead

on oxSocksReplyLen pSocketID, pData
   -- ATYP=3 domain BND.ADDR: one length byte, then that many, then 2 port bytes.
   local tHandle
   put sSockToStream[pSocketID] into tHandle
   if tHandle is empty then
      exit oxSocksReplyLen
   end if
   if the number of bytes of pData < 1 then
      oxStreamFail tHandle, "SOCKS reply address length truncated"
      exit oxSocksReplyLen
   end if
   local tLen
   put byteToNum(byte 1 of pData) + 2 into tLen     -- address bytes + 2 port bytes
   put "replyrest" into sStreams[tHandle]["state"]
   read from socket pSocketID for tLen with message "oxSocksReplyDone"
end oxSocksReplyLen

on oxSocksReplyDone pSocketID, pData
   -- The SOCKS reply is fully consumed and REP was 0: the socket is now a
   -- transparent tunnel. Hand it up and start the streaming inbound reader.
   local tHandle
   put sSockToStream[pSocketID] into tHandle
   if tHandle is empty then
      exit oxSocksReplyDone
   end if
   put "connected" into sStreams[tHandle]["state"]
   oxInvokeStreamCallback tHandle, "open", empty
   -- Begin the persistent read; each inbound chunk is delivered as "data".
   -- Confirmed on-engine: the no-quantifier `read ... with message` streams
   -- available bytes as they arrive (a dialed SOCKS tunnel and an inbound onion
   -- HTTP request both deliver chunk by chunk); it does not block to EOF.
   read from socket pSocketID with message "oxStreamData"
end oxSocksReplyDone

on oxStreamData pSocketID, pData
   -- Inbound bytes on a live stream (dialed OR inbound-accepted; both are unified
   -- through the stream tables). Deliver the chunk and re-arm the read.
   local tHandle
   put sSockToStream[pSocketID] into tHandle
   if tHandle is empty then
      exit oxStreamData          -- stale / already torn down
   end if
   if the number of bytes of pData > 0 then
      oxInvokeStreamCallback tHandle, "data", pData
   end if
   -- Re-arm only if the stream is still live (the callback may have closed it).
   if sSockToStream[pSocketID] is not empty then
      read from socket pSocketID with message "oxStreamData"
   end if
end oxStreamData

on oxStreamDeadline pStream
   -- Handshake watchdog for a dialed stream: if it never reached "connected",
   -- tear it down (docs/02: a silent stall is the worst failure).
   if sStreams[pStream]["socketID"] is empty then
      exit oxStreamDeadline
   end if
   local tState
   put sStreams[pStream]["state"] into tState
   if tState is not "connected" and tState is not "closed" then
      oxStreamFail pStream, oxSocksTimeoutReason("deadline", tState)
   end if
end oxStreamDeadline

private function oxSocksTimeoutReason pWhich, pStage
   -- TWO PATHS TIME A HANDSHAKE OUT, AND UNTIL 2026-09-24 THEY SAID THE SAME
   -- WORDS. oxStreamDeadline above is OnionXT's own watchdog, armed by oxDial
   -- for exactly kOxHandshakeTimeout ms; oxSocketTimeout below is the ENGINE's
   -- socketTimeout message, which fires on the engine-global
   -- socketTimeoutInterval (oxDial sets it, but so may any co-loaded library
   -- that opens a socket after it). Both reported "SOCKS handshake timed out",
   -- so the one real stall on record - the 2026-09-02 coin-wallet log, which
   -- failed closed and retried - cannot say which of them fired, and engine
   -- note 6.1 (socketTimeout REPEATS while a read is pending) stays
   -- DOCUMENTED for want of exactly that observation.
   --
   -- So the reason now names the PATH and the STAGE the stream stalled in.
   -- The stage is worth more than it looks: "connecting" means the TCP connect
   -- to the SOCKS port never completed, "greeting" that the port accepted but
   -- never answered the method negotiation (a stalled or not-yet-bootstrapped
   -- tor), and "replyhead" that tor took the CONNECT and never reported back
   -- (the circuit or the onion rendezvous is what stalled).
   --
   -- THE PREFIX IS KEPT VERBATIM. Every reason still begins with "SOCKS
   -- handshake timed out", so a log search or an app that matched the old
   -- words still matches; only the parenthesis is new. Verified statically;
   -- needs an OXT pass + a live-Tor pass (a forced stall, runbook row 44).
   if pWhich is "deadline" then
      return "SOCKS handshake timed out (OnionXT deadline of " & kOxHandshakeTimeout & \
            " ms passed, stalled at stage " & pStage & ")"
   end if
   return "SOCKS handshake timed out (engine socketTimeout fired, stalled at stage " & \
         pStage & ")"
end oxSocksTimeoutReason

private command oxStreamFail pStream, pError
   -- Fail closed: report the error to the app, then close and forget the stream.
   if sStreams[pStream]["socketID"] is empty then
      exit oxStreamFail
   end if
   put "failed" into sStreams[pStream]["state"]
   oxInvokeStreamCallback pStream, "error", pError
   oxSafeCloseSocket sStreams[pStream]["socketID"]
   delete variable sSockToStream[sStreams[pStream]["socketID"]]
   delete variable sStreams[pStream]
end oxStreamFail

private function oxSocksRepMessage pRep
   -- Map a SOCKS REP code to a clear message. Standard RFC 1928 0x00..0x08 plus
   -- Tor's onion extensions 0xF0..0xF7 (docs/02; the extended band only appears
   -- when the SocksPort has ExtendedErrors set, so 0x01/0x04 must map sensibly
   -- too, since without that flag Tor collapses onion failures onto them).
   if pRep is 1 then
      return "general SOCKS server failure"
   else if pRep is 2 then
      return "connection not allowed by ruleset"
   else if pRep is 3 then
      return "network unreachable"
   else if pRep is 4 then
      return "host unreachable"
   else if pRep is 5 then
      return "connection refused"
   else if pRep is 6 then
      return "TTL expired"
   else if pRep is 7 then
      return "command not supported"
   else if pRep is 8 then
      return "address type not supported"
   else if pRep is 240 then
      return "onion service not found (wrong or offline .onion address)"
   else if pRep is 241 then
      return "onion service descriptor is invalid"
   else if pRep is 242 then
      return "onion service introduction failed"
   else if pRep is 243 then
      return "onion service rendezvous failed"
   else if pRep is 244 then
      return "onion service missing client authorization"
   else if pRep is 245 then
      return "onion service wrong client authorization"
   else if pRep is 246 then
      return "onion service invalid address (malformed .onion)"
   else if pRep is 247 then
      return "onion service introduction timed out"
   end if
   return "SOCKS request failed (REP 0x" & oxByteHex(pRep) & ")"
end oxSocksRepMessage

-- ==========================================================================
-- Inbound: onion services (docs/03 step 3-4, docs/04). Listen on loopback
-- FIRST, then ADD_ONION, so a peer that connects the moment the descriptor
-- publishes is answered (CLAUDE.md socket gotcha 5).
-- ==========================================================================

/**
Summary: Publish a new onion service with a key that tor generates.

pVirtualPort: the port visitors connect to on the .onion address, 1 to 65535.

pLocalPort: the loopback port OnionXT listens on and tor forwards to, 1 to 65535.

Example:
oxCreateService 80, 8080
put the result into tService

Description:
Needs an authenticated control connection. OnionXT starts listening on
127.0.0.1 at pLocalPort first, then asks tor to publish the service. The
result is a service handle at once, or an "OnionXT: ..." error (control not
authenticated, a bad port, or a local port that cannot be bound or is
already used by another service).

The address arrives later as a "service" status and from
<oxServiceAddress>; "serviceReady" follows when its descriptor is uploaded.
Each visitor arrives through the peer callback. The address is new each
time; use <oxCreateServiceFromSeed> for a stable one.

References: oxRemoveService (handler), oxServiceAddress (handler), oxSetPeerCallback (handler), oxCreateServiceFromSeed (handler)
*/
command oxCreateService pVirtualPort, pLocalPort
   -- Ephemeral service, Tor generates the key. Reports a service handle through
   -- `the result`; the .onion address arrives asynchronously (status "service"
   -- and oxServiceAddress) once ADD_ONION replies.
   local tError
   put oxCheckServiceArgs(pVirtualPort, pLocalPort) into tError
   if tError is not empty then
      return tError
   end if
   local tHandle
   put oxStartService(pVirtualPort, pLocalPort) into tHandle
   if tHandle is not an integer then
      return tHandle          -- listener did not bind; surfaced verbatim
   end if
   -- Flags=Detach keeps the service published even if the control connection
   -- drops (a transient socketClosed/socketError, or a reconnect): without it, an
   -- ADD_ONION service dies with its control connection while its descriptor
   -- lingers in the DHT for ~3h, so a later visit hits "unable to find hidden
   -- service identity key" at rendezvous. oxRemoveService / oxShutdown DEL_ONION
   -- it explicitly; a hard crash leaves it until DEL_ONION or a tor restart.
   oxCtlSend "ADD_ONION NEW:ED25519-V3 Flags=Detach Port=" & pVirtualPort & ",127.0.0.1:" & pLocalPort, "add_onion:" & tHandle
   return tHandle
end oxCreateService

/**
Summary: Publish an onion service whose address is derived from a seed.

pSeed: 32 bytes of secret binary data; the same seed always gives the same address.

pVirtualPort: the port visitors connect to on the .onion address, 1 to 65535.

pLocalPort: the loopback port OnionXT listens on and tor forwards to, 1 to 65535.

Example:
oxCreateServiceFromSeed tSeed, 80, 8080
put the result into tService

Description:
Works like <oxCreateService>, but the service key is the ed25519 key from
pSeed, so the address survives restarts and can serve as a published
identity. It needs SodiumXT (ABI 6 or later) for the key expansion and
reports an "OnionXT: ..." error if it is missing or the seed is not 32
bytes. Keep the seed secret: anyone holding it can run your address.

References: oxCreateService (handler), oxAddressFromPublicKey (handler), oxTransportListen (handler)
*/
command oxCreateServiceFromSeed pSeed, pVirtualPort, pLocalPort
   -- Deterministic, reproducible address: derive the ed25519 identity from pSeed
   -- and pass Tor the 64-byte ED25519-V3 expanded key (docs/04). The expansion is
   -- SodiumXT's sxSignSeedToExpandedKey (docs/08 gap #1, SHIPPED in ABI 6); we
   -- compose it and fail with a clear message if it is absent, never hand-roll
   -- SHA-512. Same seed -> same .onion on every run.
   local tError
   put oxCheckServiceArgs(pVirtualPort, pLocalPort) into tError
   if tError is not empty then
      return tError
   end if
   if the number of bytes of pSeed is not 32 then
      return "OnionXT: oxCreateServiceFromSeed needs a 32-byte seed"
   end if
   local tExpanded
   put oxExpandedKeyFromSeed(pSeed) into tExpanded
   if the number of bytes of tExpanded is not 64 then
      return tExpanded          -- a capability error, surfaced verbatim
   end if
   -- Tor's ADD_ONION ED25519-V3: wants STANDARD RFC 4648 base64 (the +/ alphabet
   -- with = padding). The engine's base64Encode emits exactly that; do NOT use
   -- SodiumXT's sxBin2Base64, which is url-safe and unpadded and tor rejects.
   -- Strip any line-wrap whitespace the encoder may insert (docs/04 base64 note).
   local tBlob
   put oxStripWhitespace(base64Encode(tExpanded)) into tBlob
   local tHandle
   put oxStartService(pVirtualPort, pLocalPort) into tHandle
   if tHandle is not an integer then
      return tHandle          -- listener did not bind; surfaced verbatim
   end if
   -- Flags=Detach: keep the service alive across a control-connection drop (see
   -- oxCreateService); DEL_ONION on teardown still removes it.
   oxCtlSend "ADD_ONION ED25519-V3:" & tBlob & " Flags=Detach Port=" & pVirtualPort & ",127.0.0.1:" & pLocalPort, "add_onion:" & tHandle
   return tHandle
end oxCreateServiceFromSeed

/**
Summary: Publish an onion service that forwards to a local server you run yourself.

pVirtualPort: the port visitors connect to on the .onion address, 1 to 65535.

pLocalPort: the loopback port your own server already accepts connections on, 1 to 65535.

Example:
oxPublishService 80, 8090
put the result into tService

Description:
Unlike <oxCreateService>, OnionXT starts no listener and no peer
callback fires: the external server owns the port. The result is a
service handle, and the address arrives as for <oxCreateService>.
<oxRemoveService> unpublishes it and leaves your server's socket alone.

Your server must refuse any peer that is not 127.0.0.1 itself, because a
listening port may be reachable from the local network, bypassing Tor.

References: oxCreateService (handler), oxRemoveService (handler), oxServiceAddress (handler)
*/
command oxPublishService pVirtualPort, pLocalPort
   -- Publish an onion whose virtual port Tor forwards to a loopback port that
   -- SOMETHING ELSE is already accepting on (LiveCode's built-in HTTPD Library, or
   -- any local server). Unlike oxCreateService, OnionXT does NOT start its own
   -- accept loop: the external server owns the socket, parses the request, and
   -- replies. Teardown DEL_ONIONs the service but leaves that socket alone. Reports
   -- a service handle through `the result`; the .onion address arrives
   -- asynchronously (status "service", oxServiceAddress) once ADD_ONION replies.
   --
   -- SECURITY (the caller's responsibility): `accept connections on port` usually
   -- binds ALL interfaces, so the external server's local port may be reachable
   -- from the LAN, bypassing Tor. The external server MUST enforce loopback itself
   -- (reject any non-127.0.0.1 peer before responding), exactly as OnionXT's own
   -- oxPeerAccepted does. Bind the server to loopback if it supports it.
   local tError
   put oxCheckServiceArgs(pVirtualPort, pLocalPort) into tError
   if tError is not empty then
      return tError
   end if
   local tHandle
   put oxAllocHandle() into tHandle
   put pVirtualPort into sServices[tHandle]["virtualPort"]
   put pLocalPort into sServices[tHandle]["localPort"]
   put empty into sServices[tHandle]["serviceID"]
   put empty into sServices[tHandle]["address"]
   put empty into sServices[tHandle]["privateKey"]
   put false into sServices[tHandle]["ready"]
   -- Mark it external so oxRemoveService DEL_ONIONs it but does not close the
   -- socket (which OnionXT never opened; the external server owns it).
   put true into sServices[tHandle]["external"]
   -- No accept loop here (contrast oxStartService). Flags=Detach as in
   -- oxCreateService, so a control-connection blip does not un-publish it.
   oxCtlSend "ADD_ONION NEW:ED25519-V3 Flags=Detach Port=" & pVirtualPort & ",127.0.0.1:" & pLocalPort, "add_onion:" & tHandle
   return tHandle
end oxPublishService

private function oxCheckServiceArgs pVirtualPort, pLocalPort
   if sControlState is not "authenticated" then
      return "OnionXT: connect and authenticate the control port first (oxConnectControl)"
   end if
   if pVirtualPort is not an integer or pVirtualPort < 1 or pVirtualPort > 65535 then
      return "OnionXT: virtual port must be 1..65535"
   end if
   if pLocalPort is not an integer or pLocalPort < 1 or pLocalPort > 65535 then
      return "OnionXT: local port must be 1..65535"
   end if
   return empty
end oxCheckServiceArgs

private function oxStartService pVirtualPort, pLocalPort
   -- Allocate the handle and START the loopback listener before ADD_ONION so a
   -- forwarded connection is never refused (docs/03 step 4, ordering gotcha).
   local tHandle, tPrior
   put sLocalToService[pLocalPort] into tPrior
   if tPrior is not empty and sServices[tPrior]["localPort"] is not empty then
      -- Fail closed: a second service on an in-use local port would overwrite
      -- the port-to-service mapping, and removing either service would then
      -- close (or orphan) the shared listener out from under the other, so Tor
      -- keeps forwarding to a dead port - which looks exactly like a broken
      -- onion. One local port, one service; pick another local port.
      -- (Verified statically; needs an OXT pass.)
      return "OnionXT: local port " & pLocalPort & " already forwards for another service (one service per local port; pick another local port)"
   end if
   if tPrior is not empty then
      -- The mapping is stale (its service is gone); reclaim it and rebind below.
      delete variable sLocalToService[pLocalPort]
   end if
   put oxAllocHandle() into tHandle
   put pVirtualPort into sServices[tHandle]["virtualPort"]
   put pLocalPort into sServices[tHandle]["localPort"]
   put empty into sServices[tHandle]["serviceID"]
   put empty into sServices[tHandle]["address"]
   put empty into sServices[tHandle]["privateKey"]
   put false into sServices[tHandle]["ready"]
   if sLocalToService[pLocalPort] is empty then
      -- Bind loopback only. The classic `accept connections on port` has no
      -- bind-address argument (may listen on all interfaces), so oxPeerAccepted
      -- enforces loopback by rejecting any non-loopback peer before reading.
      -- Confirmed on-engine: Tor-forwarded onion connections are accepted here.
      accept connections on port pLocalPort with message "oxPeerAccepted"
      if the result is not empty then
         -- The listener did not bind (most often the local port is already in use
         -- by a prior run or another app). Fail closed: with no listener, Tor
         -- forwards inbound onion traffic to a dead port and the visitor gets an
         -- empty response, which looks exactly like a broken onion.
         delete variable sServices[tHandle]
         return "OnionXT: cannot listen on 127.0.0.1:" & pLocalPort & " (" & the result & ")"
      end if
      put true into sServices[tHandle]["listening"]
   end if
   put tHandle into sLocalToService[pLocalPort]
   return tHandle
end oxStartService

private command oxHandleAddOnionReply pHandle, pReply
   -- Parse ServiceID (and PrivateKey unless discarded) from the ADD_ONION reply
   -- (docs/03 step 3). On failure, fail closed and tear the half-built service.
   local tLine
   if char 1 to 3 of (line 1 of pReply) is not "250" and "ServiceID=" is not in pReply then
      oxRemoveService pHandle
      oxStatusUpdate "control", "error: ADD_ONION failed (" & (line 1 of pReply) & ")"
      exit oxHandleAddOnionReply
   end if
   repeat for each line tLine in pReply
      if "ServiceID=" is in tLine then
         put oxFieldAfter(tLine, "ServiceID=") into sServices[pHandle]["serviceID"]
      else if "PrivateKey=" is in tLine then
         put oxFieldAfter(tLine, "PrivateKey=") into sServices[pHandle]["privateKey"]
      end if
   end repeat
   if sServices[pHandle]["serviceID"] is not empty then
      put sServices[pHandle]["serviceID"] & ".onion" into sServices[pHandle]["address"]
      oxStatusUpdate "service", sServices[pHandle]["address"]
   end if
end oxHandleAddOnionReply

/**
Summary: Unpublish an onion service and stop its listener.

pService: a service handle.

Example:
oxRemoveService tService

Description:
Asks tor to remove the service (when the control connection is
authenticated) and closes the local listener if OnionXT owns it. Safe to
call more than once; a stale handle is a no-op.

References: oxCreateService (handler), oxPublishService (handler), oxShutdown (handler)
*/
command oxRemoveService pService
   -- DEL_ONION and stop the listener. Idempotent: a stale handle is a no-op.
   if sServices[pService]["localPort"] is empty then
      exit oxRemoveService
   end if
   local tServiceID, tLocalPort
   put sServices[pService]["serviceID"] into tServiceID
   put sServices[pService]["localPort"] into tLocalPort
   if tServiceID is not empty and sControlState is "authenticated" then
      oxCtlSend "DEL_ONION " & tServiceID, "del_onion:" & pService
   end if
   -- Stop accepting on the loopback port, but ONLY if WE own the listener
   -- (oxCreateService / oxCreateServiceFromSeed). A publish-only service
   -- (oxPublishService) forwards to a socket an external server owns; leave it
   -- alone, or we would close it out from under that server.
   if sServices[pService]["external"] is not true then
      if sLocalToService[tLocalPort] is pService then
         oxSafeCloseSocket tLocalPort
         delete variable sLocalToService[tLocalPort]
      end if
   end if
   delete variable sServices[pService]
end oxRemoveService

/**
Summary: Return the .onion address of a service.

pService: a service handle.

Returns: The full address ending in .onion, or empty until tor has assigned it.

Example:
put oxServiceAddress(tService) into field "Address"

Description:
The address is known shortly after the service is created, when the
"service" status arrives.

References: oxCreateService (handler), oxServiceIsReady (handler)
*/
function oxServiceAddress pService
   return sServices[pService]["address"]
end oxServiceAddress

/**
Summary: Tell whether a service's descriptor has been uploaded.

pService: a service handle.

Returns: true once the "serviceReady" status has fired for this service, otherwise false.

Example:
if oxServiceIsReady(tService) then answer "Reachable at" && oxServiceAddress(tService)

Description:
Until the descriptor is uploaded, visitors cannot find the service.

References: oxServiceAddress (handler), oxIsReady (handler)
*/
function oxServiceIsReady pService
   return (sServices[pService]["ready"] is true)
end oxServiceIsReady

on oxPeerAccepted pSocketID
   -- Tor forwarded an inbound onion connection to our loopback listener. Enforce
   -- loopback (security-critical: reject any non-loopback peer before reading a
   -- byte), wrap the accepted socket as an inbound stream, and hand it to the app.
   -- Emit a diagnostic notice with the RAW accepted id so a misparse is visible.
   oxStatusUpdate "notice", "accepted connection id=[" & pSocketID & "]"
   local tPeerHost
   put oxHostOfSocket(pSocketID) into tPeerHost
   if not oxHostIsLoopback(tPeerHost) then
      -- Not a Tor-forwarded loopback connection: refuse it (docs LiveCode ref;
      -- the listener may be bound to all interfaces). Print the RAW id next to
      -- the parsed host, because since oxHostIsLoopback stopped treating an
      -- unparseable id as loopback this notice is also how a socket-id spelling
      -- oxHostOfSocket does not know announces itself (it arrives here with an
      -- empty host); one self-contained line is what a tester can act on.
      oxStatusUpdate "notice", "rejected non-loopback peer host [" & tPeerHost & \
         "] from id [" & pSocketID & "]"
      oxSafeCloseSocket pSocketID
      exit oxPeerAccepted
   end if
   local tHandle
   put oxAllocHandle() into tHandle
   put pSocketID into sStreams[tHandle]["socketID"]
   put "connected" into sStreams[tHandle]["state"]
   put "inbound" into sStreams[tHandle]["kind"]
   put empty into sStreams[tHandle]["callback"]
   put tHandle into sSockToStream[pSocketID]
   -- Hand the stream to the app FIRST so it can register a stream callback (the
   -- dispatch is synchronous), THEN arm the read so no inbound chunk is delivered
   -- before there is a callback to receive it.
   oxDispatch sPeerCallback, tHandle, oxGuessService(pSocketID), tPeerHost
   if sSockToStream[pSocketID] is not empty then
      read from socket pSocketID with message "oxStreamData"
   end if
end oxPeerAccepted

private function oxGuessService pSocketID
   -- Best-effort service association for the peer callback. The accept callback
   -- carries the PEER address, not our local port, so we cannot always know which
   -- service was reached (VERIFY the accepted-socket id format on-engine). If a
   -- single service is live, return it; otherwise return empty and let the app
   -- key on distinct local ports.
   local tKeys, tCount, tKey
   put the keys of sServices into tKeys
   put the number of lines of tKeys into tCount
   if tCount is 1 then
      return line 1 of tKeys
   end if
   return empty
end oxGuessService

private function oxHostIsLoopback pHost
   -- Accept a Tor-forwarded peer no matter how the engine spells the local
   -- address in the accepted-socket id, and NOTHING else: `accept connections on
   -- port` takes no bind address (see oxStartService), so the listener may be
   -- reachable from the network and this is the only thing standing between a
   -- routable peer and our stream tables. Takes the host oxHostOfSocket parsed,
   -- so the brackets of "[::1]" are already gone and there is exactly one
   -- spelling of each address to test. Comparisons are case-insensitive by
   -- default, so "::FFFF:" matches "::ffff:" without folding anything.
   --
   -- EMPTY IS A REFUSAL NOW, and that is the point of this change rather than a
   -- side effect. It used to return true, with "some engines report no host for
   -- a local accept" as the reason - but the old parser handed this guard an
   -- empty string for EVERY IPv6-shaped id, so "the engine reported no host" and
   -- "we could not parse this id" were indistinguishable, and the permissive
   -- branch let "::ffff:203.0.113.9:1234" - a routable peer wearing an
   -- IPv4-mapped hat - in as loopback. A guard whose default is accept is a
   -- fail-open guard; CLAUDE.md rule 4 says fail closed on anything we do not
   -- understand. So an unrecognized spelling is refused and oxPeerAccepted
   -- prints the RAW id alongside the parsed host: if a real engine is ever seen
   -- spelling an accepted id with no host at all (or with the fully expanded
   -- "0:0:0:0:0:0:0:1"), the fix is to teach oxHostOfSocket that spelling, never
   -- to re-open this branch.
   local tHost
   put pHost into tHost
   if tHost is empty then
      return false
   end if
   if tHost is kOxHost then
      return true
   end if
   if tHost begins with "127." then
      return true
   end if
   if tHost is "::1" then
      return true
   end if
   if tHost begins with "::ffff:" then
      -- The IPv4-mapped form a dual-stack listener can report. It is the SAME
      -- address with a prefix, so strip it and re-test the v4 rules: that admits
      -- "::ffff:127.0.0.1" (genuinely loopback, and unroutable) and refuses
      -- "::ffff:203.0.113.9" (genuinely routable), which the old empty-item-1
      -- parse could not tell apart.
      delete char 1 to 7 of tHost
      if tHost is kOxHost or tHost begins with "127." then
         return true
      end if
      return false
   end if
   if tHost is "localhost" then
      return true
   end if
   return false
end oxHostIsLoopback

-- ==========================================================================
-- Address helpers: a v3 .onion address IS an ed25519 public key
-- (docs/04-onion-rendezvous.md). base32 and the layout are pure byte work; only
-- the checksum needs SHA3-256, which is composed from SodiumXT (docs/08).
-- ==========================================================================

/**
Summary: Return the ed25519 public key inside a v3 .onion address.

pOnionAddress: a 56-character v3 address, with or without ".onion".

Returns: The 32-byte public key, or empty if the address is not a well-formed v3 address.

Example:
put oxPublicKeyFromAddress(tAddress) into tPubKey

Description:
Pure decoding, with no network and no SodiumXT. It does not verify the
checksum; use <oxIsValidAddress> for that.

References: oxAddressFromPublicKey (handler), oxIsValidAddress (handler)
*/
function oxPublicKeyFromAddress pOnionAddress
   -- Strip ".onion", base32-decode 56 chars -> 35 bytes, return the first 32 (the
   -- ed25519 public key). No crypto needed. Empty on a structural error.
   local tCore, tRaw
   put oxNormalizeAddress(pOnionAddress) into tCore
   if the number of chars of tCore is not 56 then
      return empty
   end if
   put oxBase32Decode(tCore) into tRaw
   if the number of bytes of tRaw is not 35 then
      return empty
   end if
   if byteToNum(byte 35 of tRaw) is not 3 then
      return empty            -- not a version-3 address
   end if
   return byte 1 to 32 of tRaw
end oxPublicKeyFromAddress

/**
Summary: Return the v3 .onion address for an ed25519 public key.

pEd25519Pub: a 32-byte ed25519 public key.

Returns: The address ending in .onion, or an "OnionXT: ..." error string.

Example:
put oxAddressFromPublicKey(tPubKey) into tAddress

Description:
The checksum uses SodiumXT's SHA3-256 (ABI 7 or later). Without it, or for
a key that is not 32 bytes, the result is an "OnionXT: ..." error rather
than a wrong address.

References: oxPublicKeyFromAddress (handler), oxIsValidAddress (handler)
*/
function oxAddressFromPublicKey pEd25519Pub
   -- base32( pubkey || checksum || 0x03 ) & ".onion" (docs/04). The checksum is
   -- SHA3-256(".onion checksum" || pubkey || 0x03)[:2], composed from SodiumXT;
   -- absent that primitive, return a clear error rather than a wrong address.
   if the number of bytes of pEd25519Pub is not 32 then
      return "OnionXT: oxAddressFromPublicKey needs a 32-byte ed25519 public key"
   end if
   local tChecksum
   put oxOnionChecksum(pEd25519Pub) into tChecksum
   if the number of bytes of tChecksum is not 2 then
      return tChecksum         -- capability error, surfaced verbatim
   end if
   return oxBase32Encode(pEd25519Pub & tChecksum & numToByte(3)) & ".onion"
end oxAddressFromPublicKey

/**
Summary: Check that text is a well-formed v3 .onion address.

pOnionAddress: the address to check, with or without ".onion".

Returns: true or false.

Example:
if not oxIsValidAddress(field "Address") then answer "That is not a v3 onion address."

Description:
Always checks the length, alphabet and version. It also verifies the
checksum when SodiumXT's SHA3-256 is available; without it a structurally
valid address passes. Tor still authenticates the service when you connect.

References: oxPublicKeyFromAddress (handler), oxAddressFromPublicKey (handler)
*/
function oxIsValidAddress pOnionAddress
   -- Structural checks always (length, alphabet, version byte); checksum
   -- verification too when SodiumXT SHA3-256 is available (docs/04, docs/08).
   local tCore, tRaw
   put oxNormalizeAddress(pOnionAddress) into tCore
   if the number of chars of tCore is not 56 then
      return false
   end if
   local tI, tCh
   repeat with tI = 1 to 56
      put char tI of tCore into tCh
      if offset(tCh, kOxBase32Alphabet) is 0 then
         return false
      end if
   end repeat
   put oxBase32Decode(tCore) into tRaw
   if the number of bytes of tRaw is not 35 then
      return false
   end if
   if byteToNum(byte 35 of tRaw) is not 3 then
      return false
   end if
   -- Checksum verification when we can compute it; otherwise structural-only
   -- (the real authentication is Tor's connect-time descriptor-signature check).
   local tChecksum
   put oxOnionChecksum(byte 1 to 32 of tRaw) into tChecksum
   if the number of bytes of tChecksum is not 2 then
      return true             -- no SHA3-256 available; accept the structure
   end if
   return oxConstantTimeEqual(tChecksum, byte 33 to 34 of tRaw)
end oxIsValidAddress

private function oxNormalizeAddress pOnionAddress
   -- Trim, lowercase, and strip a trailing ".onion".
   local tCore
   put oxTrim(pOnionAddress) into tCore
   put toLower(tCore) into tCore
   if tCore ends with ".onion" then
      put char 1 to -7 of tCore into tCore
   end if
   return tCore
end oxNormalizeAddress

private function oxPow2 pN
   -- 2 to the pN, as an exact integer, WITHOUT the ^ operator (some xTalk
   -- parsers reject `^` in a div/mod expression). pN is small in base32 (0..12),
   -- so this is a few multiplies and stays well within exact-integer range.
   local tR, tI
   put 1 into tR
   repeat with tI = 1 to pN
      multiply tR by 2
   end repeat
   return tR
end oxPow2

private function oxIntDiv pA, pB
   -- Integer division (floor, for the non-negative operands base32 uses) WITHOUT
   -- the `div` operator, to sidestep any xTalk parser that mishandles div/mod/^
   -- inside a compound expression. Operands here are small (base32 bit math).
   return trunc(pA / pB)
end oxIntDiv

private function oxIntMod pA, pB
   -- pA modulo pB WITHOUT the `mod` operator (see oxIntDiv).
   return pA - pB * oxIntDiv(pA, pB)
end oxIntMod

private function oxBase32Encode pData
   -- RFC 4648 base32, lowercase, no padding. Pure bit-packing: accumulate input
   -- bytes MSB-first into a small buffer and emit 5-bit groups. The buffer is
   -- masked to its pending bits each iteration so it never grows past ~13 bits
   -- (staying in exact-integer range; a 280-bit accumulator would lose precision).
   local tOut, tBits, tValue, tI, tN, tIndex
   put "" into tOut
   put 0 into tBits
   put 0 into tValue
   put the number of bytes of pData into tN
   repeat with tI = 1 to tN
      put tValue * 256 + byteToNum(byte tI of pData) into tValue
      add 8 to tBits
      repeat while tBits >= 5
         subtract 5 from tBits
         put oxIntMod(oxIntDiv(tValue, oxPow2(tBits)), 32) into tIndex
         put char (tIndex + 1) of kOxBase32Alphabet after tOut
      end repeat
      put oxIntMod(tValue, oxPow2(tBits)) into tValue        -- keep only the pending bits
   end repeat
   if tBits > 0 then
      -- Left-align the final partial group and emit it (canonical no-pad tail).
      put oxIntMod(tValue * oxPow2(5 - tBits), 32) into tIndex
      put char (tIndex + 1) of kOxBase32Alphabet after tOut
   end if
   return tOut
end oxBase32Encode

private function oxBase32Decode pText
   -- Inverse of oxBase32Encode. Accumulate 5 bits per input char and emit a byte
   -- whenever 8 bits are available; leftover (< 5) bits of the final group are
   -- discarded (canonical). Returns empty on any character outside the alphabet.
   local tOut, tBits, tValue, tI, tN, tCh, tIndex, tByteOut
   put "" into tOut
   put 0 into tBits
   put 0 into tValue
   put the number of chars of pText into tN
   repeat with tI = 1 to tN
      put char tI of pText into tCh
      put offset(tCh, kOxBase32Alphabet) into tIndex     -- 1..32, or 0 if absent
      if tIndex is 0 then
         return empty
      end if
      put tValue * 32 + (tIndex - 1) into tValue
      add 5 to tBits
      if tBits >= 8 then
         subtract 8 from tBits
         put oxIntMod(oxIntDiv(tValue, oxPow2(tBits)), 256) into tByteOut
         put numToByte(tByteOut) after tOut
         put oxIntMod(tValue, oxPow2(tBits)) into tValue
      end if
   end repeat
   return tOut
end oxBase32Decode

private function oxOnionChecksum pEd25519Pub
   -- SHA3-256(".onion checksum" || pubkey || 0x03)[:2] (docs/04). H = SHA3-256 is
   -- a SodiumXT primitive (docs/08); compose it and report a capability error if
   -- it is absent, never hand-roll a hash (CLAUDE.md rule 1).
   local tPreimage, tHash
   put textEncode(kOxChecksumPrefix, "UTF-8") & pEd25519Pub & numToByte(3) into tPreimage
   put oxSha3_256(tPreimage) into tHash
   -- A valid SHA3-256 is exactly 32 bytes; any other length is the capability
   -- error string from oxSha3_256, surfaced verbatim (robust against comparing a
   -- string prefix against binary data).
   if the number of bytes of tHash is not 32 then
      return tHash
   end if
   return byte 1 to 2 of tHash
end oxOnionChecksum

private function oxExpandedKeyFromSeed pSeed
   -- Compose SodiumXT's ABI-6 helper (docs/08 gap #1, now SHIPPED): a 32-byte seed
   -- becomes the 64-byte Tor ED25519-V3 expanded secret key (SHA-512(seed) with the
   -- ed25519 scalar clamp, all done inside SodiumXT so OnionXT hand-rolls nothing).
   -- This is exactly the key ADD_ONION ED25519-V3:<key> wants (docs/04), and its
   -- public key equals sxSignKeypairFromSeed(pSeed)'s, so the .onion address and the
   -- app's signing identity stay consistent. Requires SodiumXT ABI >= 6.
   local tExpanded
   try
      put sxSignSeedToExpandedKey(pSeed) into tExpanded
   catch tError
      return "OnionXT: oxCreateServiceFromSeed needs SodiumXT sxSignSeedToExpandedKey (requires SodiumXT ABI >= 6; see docs/08)"
   end try
   if the number of bytes of tExpanded is not 64 then
      return "OnionXT: sxSignSeedToExpandedKey returned " & the number of bytes of tExpanded & " bytes, expected 64"
   end if
   return tExpanded
end oxExpandedKeyFromSeed

-- ==========================================================================
-- Pluggable transport seam (docs/06). Thin wrappers so any higher-layer protocol
-- can treat OnionXT as a transport: dial by rendezvous address, listen at a
-- seed-derived address, send/recv bytes. OnionXT stays a transport: no crypto,
-- no framing opinion; the payload is sealed by the app via SodiumXT.
-- ==========================================================================

/**
Summary: Describe the OnionXT transport and which optional features are available.

Returns: An array with the keys transport ("ox"), version, safeCookieAuth, deterministicOnion and offlineAddress.

Example:
put oxTransportInfo() into tInfo
if not tInfo["deterministicOnion"] then answer "Stable addresses need SodiumXT."

Description:
The three flags are true when the SodiumXT handlers that feature needs are
loaded, so a protocol layer can choose a transport and fall back visibly.

References: oxTransportDial (handler), oxTransportListen (handler)
*/
function oxTransportInfo
   -- Advertise the transport and which optional SodiumXT-backed capabilities are
   -- available, so a caller can negotiate transports and fall back visibly
   -- rather than silently (docs/06). Returns a LiveCode array.
   local tInfo
   put "ox" into tInfo["transport"]
   put kOxVersion into tInfo["version"]
   put (oxSodiumHasHmac() and oxSodiumHasRandom()) into tInfo["safeCookieAuth"]
   put oxSodiumHasExpansion() into tInfo["deterministicOnion"]
   put oxSodiumHasSha3() into tInfo["offlineAddress"]
   return tInfo
end oxTransportInfo

/**
Summary: Dial a rendezvous address through the transport seam.

pAddress: a .onion address, a 32-byte ed25519 public key, or that key as 64 hex characters.

pPort: the port to connect to; empty means 80.

Example:
oxTransportDial tPeerKey, 80
put the result into tStream

Description:
A key is turned into its .onion address first (which needs SodiumXT's
SHA3-256), then this works exactly like <oxDial> and reports the same way.

References: oxDial (handler), oxTransportSend (handler), oxTransportRecv (handler)
*/
command oxTransportDial pAddress, pPort
   -- Dial a rendezvous address. Accepts a full <56>.onion, or a 32-byte ed25519
   -- public key / 64-hex string, which it maps to an address first (docs/06).
   local tPort, tHost
   if pPort is empty then
      put 80 into tPort
   else
      put pPort into tPort
   end if
   put pAddress into tHost
   if not (tHost ends with ".onion") then
      local tPub
      if the number of chars of tHost is 64 then
         put oxHexToBytes(tHost) into tPub
      else
         put tHost into tPub
      end if
      if the number of bytes of tPub is 32 then
         put oxAddressFromPublicKey(tPub) into tHost
         if tHost begins with "OnionXT:" then
            return tHost
         end if
      end if
   end if
   oxDial tHost, tPort
   return the result
end oxTransportDial

/**
Summary: Listen at a seed-derived address through the transport seam.

pSeed: 32 bytes of secret binary data that fix the address.

pVirtualPort: the port visitors connect to on the .onion address.

pLocalPort: the loopback port OnionXT listens on.

Example:
oxTransportListen tSeed, 80, 8080

Description:
A wrapper for <oxCreateServiceFromSeed>; the result is the same.

References: oxCreateServiceFromSeed (handler), oxTransportDial (handler)
*/
command oxTransportListen pSeed, pVirtualPort, pLocalPort
   -- Publish a reproducible rendezvous point from a seed (docs/06).
   oxCreateServiceFromSeed pSeed, pVirtualPort, pLocalPort
   return the result
end oxTransportListen

/**
Summary: Send bytes on a transport stream.

pStream: a stream handle.

pData: the binary data to send.

Example:
oxTransportSend tStream, tSealed

Description:
A wrapper for <oxWrite>; the result is the same.

References: oxWrite (handler), oxTransportRecv (handler)
*/
command oxTransportSend pStream, pData
   oxWrite pStream, pData
   return the result
end oxTransportSend

/**
Summary: Register where a transport stream's inbound bytes are delivered.

pStream: a stream handle.

pHandlerName: the name of the stream callback handler.

Example:
oxTransportRecv tStream, "onStream"

Description:
A wrapper for <oxSetStreamCallback>; the result is the same.

References: oxSetStreamCallback (handler), oxTransportSend (handler)
*/
command oxTransportRecv pStream, pHandlerName
   -- Register where inbound bytes are delivered (the stream callback).
   oxSetStreamCallback pStream, pHandlerName
   return the result
end oxTransportRecv

-- ==========================================================================
-- Lifecycle and teardown. Central socket-message handlers and a master
-- oxShutdown so an app can free everything it opened, e.g. on closeStack (there
-- is no deterministic unload hook in OXT; CLAUDE.md handles-and-state).
-- ==========================================================================

/**
Summary: Close every stream, remove every service and disconnect control.

Example:
oxShutdown

Description:
Call it when your app closes, for example in closeStack: OpenXTalk has no
unload hook, so OnionXT cannot free its sockets and services on its own.
Safe to call more than once.

References: oxCloseStream (handler), oxRemoveService (handler), oxDisconnectControl (handler)
*/
command oxShutdown
   -- Idempotent: close every stream, remove every service, disconnect control.
   -- Safe to call twice.
   local tKey, tKeys
   put the keys of sStreams into tKeys
   repeat for each line tKey in tKeys
      oxCloseStream tKey
   end repeat
   put the keys of sServices into tKeys
   repeat for each line tKey in tKeys
      oxRemoveService tKey
   end repeat
   oxDisconnectControl
end oxShutdown

-- THE ENGINE'S THREE SOCKET MESSAGES, SPLIT IN TWO (2026-08-24).
--
-- The LOGIC lives in oxSocketError / oxSocketClosed / oxSocketTimeout, which
-- are ordinary ox*-prefixed functions answering ONE question: was that socket
-- MINE, and did I handle it? The `on socketError` / `on socketClosed` /
-- `on socketTimeout` handlers below are now pure dispatch - call the named
-- one, exit if it consumed the event, otherwise pass.
--
-- WHY, because the split looks like ceremony until you need it: these three
-- names are the ENGINE's, so every socket library in the message path
-- declares the same three, and two scripts cannot define one name in ONE
-- script - which is exactly what embedding a library into an app's stack
-- script does (tools/sync-demo-embeds.py). That is what kept OnionXT out of
-- nocloud's paste and left its users a manual `start using` step. With the
-- logic behind a name of its OWN, an embedder drops these three thin
-- wrappers and calls oxSocketError(...) from its own handler instead of
-- passing - no copy of this logic anywhere, so nothing can go stale.
--
-- The own-socket branches are UNCHANGED and stay the engine-proven ones; the
-- split itself is verified statically and needs a live-Tor re-pass.

-- Was pSocketID one of OUR sockets, and did we handle the error? "true" when
-- consumed, "false" when it belongs to somebody else.
/**
Summary: Handle a socketError message if the socket belongs to OnionXT.

pSocketID: the socket id from the engine's socketError message.

pError: the error text from that message.

Returns: "true" if the socket was OnionXT's and the error was handled, "false" otherwise.

Example:
if oxSocketError(pSocketID, pError) then exit socketError

Description:
For apps that embed OnionXT's script into their own: call it from your own
socketError handler where you would otherwise pass the message. For an
OnionXT stream it fails the stream with an "error" event; for the control
socket it reports the error and disconnects.

When OnionXT is loaded as a library instead, it handles the message itself,
and your own socketError handler must pass any socket that is not yours,
or OnionXT never sees it and the app hangs.

References: oxSocketClosed (handler), oxSocketTimeout (handler)
*/
function oxSocketError pSocketID, pError
   -- The engine's socket-failure message. If the socket closes because of an
   -- error, this arrives instead of socketClosed. Look up the owner and fail
   -- closed (docs LiveCode ref). A message for an unknown id is a clean no-op.
   local tHandle
   put sSockToStream[pSocketID] into tHandle
   if tHandle is not empty then
      oxStreamFail tHandle, "socket error: " & pError
      return "true"
   end if
   if pSocketID is sControlSocket then
      oxStatusUpdate "control", "error: " & pError
      oxDisconnectControl
      return "true"
   end if
   return "false"
end oxSocketError

on socketError pSocketID, pError
   if oxSocketError(pSocketID, pError) then
      exit socketError
   end if
   -- NOT OURS: pass it on (2026-08-23). The family rule this file itself
   -- documents for apps (docs/05, docs/10) applies to the library too:
   -- swallowing another library's socket event is a silent HANG there. Found
   -- by the suite's cross-library name gate when nostrxt's relay layer became
   -- the second library defining these.
   pass socketError
end socketError

-- Was pSocketID one of OUR sockets, and did we handle the close?
/**
Summary: Handle a socketClosed message if the socket belongs to OnionXT.

pSocketID: the socket id from the engine's socketClosed message.

Returns: "true" if the socket was OnionXT's and the close was handled, "false" otherwise.

Example:
if oxSocketClosed(pSocketID) then exit socketClosed

Description:
For apps that embed OnionXT's script into their own: call it from your own
socketClosed handler where you would otherwise pass the message. For an
OnionXT stream it delivers "closed" to the stream callback and forgets the
stream; for the control socket it reports "disconnected".

References: oxSocketError (handler), oxSocketTimeout (handler)
*/
function oxSocketClosed pSocketID
   -- The remote side closed cleanly. Deliver "closed" to a stream's app callback
   -- and forget it; for the control socket, mark disconnected.
   local tHandle
   put sSockToStream[pSocketID] into tHandle
   if tHandle is not empty then
      oxInvokeStreamCallback tHandle, "closed", empty
      delete variable sSockToStream[pSocketID]
      delete variable sStreams[tHandle]
      return "true"
   end if
   if pSocketID is sControlSocket then
      oxStatusUpdate "control", "disconnected"
      oxDisconnectControl
      return "true"
   end if
   return "false"
end oxSocketClosed

on socketClosed pSocketID
   if oxSocketClosed(pSocketID) then
      exit socketClosed
   end if
   -- NOT OURS: pass it on (see socketError above).
   pass socketClosed
end socketClosed

-- Was pSocketID one of OUR sockets, and did we handle the timeout?
/**
Summary: Handle a socketTimeout message if the socket belongs to OnionXT.

pSocketID: the socket id from the engine's socketTimeout message.

Returns: "true" if the socket was OnionXT's, "false" otherwise.

Example:
if oxSocketTimeout(pSocketID) then exit socketTimeout

Description:
For apps that embed OnionXT's script into their own: call it from your own
socketTimeout handler where you would otherwise pass the message. The
engine repeats socketTimeout while a read is pending, so OnionXT treats it
as fatal only during a handshake; an idle connected stream ignores it but
still answers "true".

References: oxSocketError (handler), oxSocketClosed (handler)
*/
function oxSocketTimeout pSocketID
   -- socketTimeout REPEATS every interval while a read/write is pending (docs
   -- LiveCode ref), so it is only fatal during a handshake; on a connected stream
   -- it is just an idle read and must be ignored. Tear down only handshakes.
   local tHandle, tState
   put sSockToStream[pSocketID] into tHandle
   if tHandle is not empty then
      put sStreams[tHandle]["state"] into tState
      if tState is not "connected" then
         -- A different reason from oxStreamDeadline's on purpose: see
         -- oxSocksTimeoutReason for why the two paths must be told apart.
         oxStreamFail tHandle, oxSocksTimeoutReason("socketTimeout", tState)
      end if
      return "true"
   end if
   -- Control socket (ours even when authenticated - an idle timeout there
   -- is normal): only fatal before authentication completes.
   if pSocketID is sControlSocket then
      if sControlState is not "authenticated" then
         oxStatusUpdate "control", "error: control handshake timed out"
         oxDisconnectControl
      end if
      return "true"
   end if
   return "false"
end oxSocketTimeout

on socketTimeout pSocketID
   if oxSocketTimeout(pSocketID) then
      exit socketTimeout
   end if
   -- NOT OURS: pass it on (see socketError above).
   pass socketTimeout
end socketTimeout

-- ==========================================================================
-- Optional Mode B: launch and supervise a bundled tor (docs/07). This is a
-- CONVENIENCE layer, NOT the default and NOT the tested path; the assume-running
-- daemon (Mode A) is the trusted, recommended base. VERIFY every step on-engine.
-- ==========================================================================

/**
Summary: Write a torrc and start a tor process for this app (optional Mode B).

pTorPath: the full path to the tor executable.

pDataDir: an existing folder for tor's data, its torrc and its log.

pSocksPort: the SOCKS port to configure; empty means 9050.

pControlPort: the control port to configure; empty means 9051.

Example:
oxLaunchTor tTorPath, tDataDir, 9250, 9251
if the result is not empty then answer the result

Description:
The recommended setup is a tor daemon that is already running; this is an
optional convenience that has not yet been run on an engine. It writes
onionxt-torrc into pDataDir (cookie authentication, tor's log to
onionxt-tor.log there, tied to this process) and starts tor with it. Only
after the launch is accepted are the SOCKS and control ports pointed at it.

The result is empty or an "OnionXT: ..." reason. Empty does not mean tor
is up: it does not wait for bootstrap, so connect with <oxConnectControl>
and watch <oxBootstrapProgress>.

References: oxStopTor (handler), oxConnectControl (handler)
*/
command oxLaunchTor pTorPath, pDataDir, pSocksPort, pControlPort
   -- Write a minimal torrc into pDataDir and launch pTorPath against it, so tor
   -- exits with the app (__OwningControllerProcess) and uses cookie auth. Returns
   -- empty once the torrc is written AND `open process` has accepted the command
   -- line, or an "OnionXT: ..." error string (docs/05's command contract). The
   -- caller then polls oxConnectControl / oxBootstrapProgress; this does not wait
   -- for bootstrap, and an empty result does NOT mean tor is up - only that the
   -- engine started what it was given (tor can still exit on a bad torrc or a
   -- port already in use: runbook trap 5.3.1).
   --
   -- BOTH RESULTS ARE READ, AND UNTIL 2026-09-24 NEITHER WAS. The torrc write
   -- and `open process` report a failure through `the result` (the engine's
   -- command convention; not yet observed for these two on OXT), and this
   -- handler ignored both and returned empty unconditionally - so a data
   -- directory that did not exist, or a read-only one, came back as a clean
   -- launch, and so did any launch failure the engine reported; closing-pass
   -- leg F's first PASS line ("torrc written, process started") claimed more
   -- than the code had checked. Each is now captured on the very next line
   -- (any intervening statement can clear `the result`: the oxWrite
   -- discipline) and fails closed with a reason that names what failed. Both
   -- sit inside try/catch as well, because a platform with no process support
   -- may THROW rather than set the result, and a library command must answer
   -- with a string either way. What this cannot promise: that a WRONG tor path
   -- is reported here at all - an engine that forks and then execs may learn
   -- of it only when the child dies, after this has returned. Leg F records
   -- what OXT does. Verified statically; needs an OXT pass + a live-Tor pass.
   --
   -- The two empty-argument refusals come FIRST, before anything touches disk
   -- or changes state, which is what lets the offline harness call
   -- `oxLaunchTor empty, empty, empty, empty` by name (onionxt-tests section 3)
   -- instead of carrying a coverage exemption for it.
   if pTorPath is empty or pDataDir is empty then
      return "OnionXT: oxLaunchTor needs a tor binary path and a data directory"
   end if
   local tSocks, tControl, tTorrc, tRcPath, tLogPath, tWriteErr, tLaunchErr, tError
   if pSocksPort is empty then
      put kOxSocksPortDefault into tSocks
   else
      put pSocksPort into tSocks
   end if
   if pControlPort is empty then
      put kOxControlPortDefault into tControl
   else
      put pControlPort into tControl
   end if
   put "SocksPort " & tSocks & oxCrlf() after tTorrc
   put "ControlPort " & tControl & oxCrlf() after tTorrc
   put "CookieAuthentication 1" & oxCrlf() after tTorrc
   put "DataDirectory " & pDataDir & oxCrlf() after tTorrc
   -- Tie tor's lifetime to this process where the platform supports it.
   put "__OwningControllerProcess " & oxProcessId() & oxCrlf() after tTorrc
   -- TOR'S LOG GOES TO A FILE, NOT TO THE PIPE (2026-09-24). The process is
   -- opened `for read` and nothing ever reads it, and tor's default is notice
   -- logging to stdout - so a long-running child writing into a pipe nobody
   -- drains could fill the pipe buffer and block inside its next log write
   -- (inferred from how pipes behave, not observed here). tor's own manual
   -- (tor(1), under --hush) documents that console logging stops once the
   -- torrc says to log somewhere else, so this line moves the steady stream to
   -- a file; only the few lines tor prints before it has read this torrc
   -- still reach the pipe.
   -- The side benefit is the one leg F wanted: tor's own "Bootstrapped 100%"
   -- line is now readable in <pDataDir>/onionxt-tor.log, which OnionXT still
   -- does not read for you. Unquoted, like DataDirectory above, so a path with
   -- a space rides the same assumption that line always has (inferred from
   -- tor's config parser taking the rest of the line; needs the leg F run).
   put pDataDir & "/onionxt-tor.log" into tLogPath
   put "Log notice file " & tLogPath & oxCrlf() after tTorrc
   put pDataDir & "/onionxt-torrc" into tRcPath
   try
      put tTorrc into url ("binfile:" & tRcPath)
      put the result into tWriteErr
   catch tError
      put "the write threw:" && tError into tWriteErr
   end try
   if tWriteErr is not empty then
      -- Nothing has changed yet: the ports are still the caller's, no process
      -- exists. A missing or read-only data directory lands here.
      return "OnionXT: oxLaunchTor could not write the torrc" && tRcPath & ":" && tWriteErr
   end if
   -- open process is platform-specific; launch tor detached with -f <torrc>.
   -- QUOTE BOTH PATHS. The command line is split on whitespace, so an unquoted
   -- "C:/Program Files/Tor/tor.exe" arrives as the two arguments "C:/Program"
   -- and "Files/Tor/tor.exe" and the launch fails - and a data directory under
   -- "Application Support" or a user folder with a space in the name is the
   -- normal case on Windows and macOS, not an edge case. The same applies to
   -- the torrc path, which is derived from pDataDir.
   -- VERIFY: process launch and teardown on your target OXT build.
   try
      open process (quote & pTorPath & quote & " -f " & quote & tRcPath & quote) for read
      put the result into tLaunchErr
   catch tError
      put "open process threw:" && tError into tLaunchErr
   end try
   if tLaunchErr is not empty then
      -- The torrc stays on disk (Mode B cleans up nothing yet: docs/07), but
      -- the library's ports are NOT re-pointed at a tor that never started.
      return "OnionXT: oxLaunchTor could not start" && pTorPath & ":" && tLaunchErr
   end if
   -- Re-point the rest of the API at the launched tor only now that a launch
   -- was accepted. Until 2026-09-24 these two ran BEFORE `open process`, so a
   -- failed launch still left every later oxDial / oxConnectControl aimed at
   -- ports nothing was listening on.
   oxSetSocksPort tSocks
   oxSetControlPort tControl
   return empty
end oxLaunchTor

/**
Summary: Ask tor to shut down, then disconnect the control connection.

Example:
oxStopTor

Description:
Sends tor a shutdown signal when the control connection is authenticated,
then disconnects. Without an authenticated connection it only disconnects.
Safe to call more than once. Not yet run on an engine.

References: oxLaunchTor (handler), oxDisconnectControl (handler)
*/
command oxStopTor
   -- Ask tor to shut down over the control port, then disconnect. If Mode B was
   -- not used this simply disconnects control (idempotent).
   if sControlState is "authenticated" then
      oxCtlSend "SIGNAL SHUTDOWN", "signal"
   end if
   oxDisconnectControl
end oxStopTor

-- ==========================================================================
-- SodiumXT composition helpers (requires SodiumXT ABI >= 6 for the deterministic
-- onion and SAFECOOKIE paths). Each sx* primitive is called DIRECTLY and wrapped
-- in try/catch: an absent handler raises a catchable execution error, so a missing
-- primitive degrades to a clear capability error rather than crashing, and the
-- function's return value comes back unambiguously (CLAUDE.md rule 1; no crypto is
-- hand-rolled here). base32 and the base64 encode are pure byte ops, NOT here.
-- ==========================================================================

private function oxSha3_256 pData
   -- Composed since SodiumXT ABI 7 (docs/08 gap #2, closed 2026-08-11):
   -- sxSha3_256 is the vendored FIPS-202 primitive SodiumXT ships precisely
   -- for this checksum. Against an older installed SodiumXT the absent handler
   -- still raises here and degrades to the clear capability error below. The
   -- checksum is a nicety, not a security dependency (tor authenticates the
   -- onion at connect time), so callers degrade to structural-only checks.
   local tOut
   try
      put sxSha3_256(pData) into tOut
   catch tError
      return "OnionXT: the offline .onion checksum needs SodiumXT SHA3-256 (sxSha3_256, ABI 7+; this SodiumXT predates it - docs/08 #2)"
   end try
   return tOut
end oxSha3_256

private function oxHmac pKeyString, pMessage
   -- HMAC-SHA256 (SodiumXT ABI >= 6). The ASCII key string crosses as its bytes.
   local tOut
   try
      put sxHmacSha256(textEncode(pKeyString, "UTF-8"), pMessage) into tOut
   catch tError
      return "OnionXT: SAFECOOKIE auth needs SodiumXT HMAC-SHA256 (sxHmacSha256, SodiumXT ABI >= 6, docs/08)"
   end try
   return tOut
end oxHmac

private function oxRandomBytes pCount
   local tOut
   try
      put sxRandomBytes(pCount) into tOut
   catch tError
      return empty
   end try
   return tOut
end oxRandomBytes

private function oxConstantTimeEqual pA, pB
   -- Prefer SodiumXT's constant-time compare; fall back to a plain compare only
   -- when it is unavailable (acceptable on a loopback control port).
   local tOut
   try
      put sxMemEqual(pA, pB) into tOut
      return (tOut is true)
   catch tError
      return (pA is pB)
   end try
end oxConstantTimeEqual

private function oxSodiumHasHmac
   -- True if SodiumXT (ABI >= 6) provides HMAC-SHA256. A benign 1-byte probe.
   local tOut
   try
      put sxHmacSha256(numToByte(0), numToByte(0)) into tOut
      return (the number of bytes of tOut is 32)
   catch tError
      return false
   end try
end oxSodiumHasHmac

private function oxSodiumHasRandom
   local tOut
   try
      put sxRandomBytes(1) into tOut
      return (the number of bytes of tOut is 1)
   catch tError
      return false
   end try
end oxSodiumHasRandom

private function oxSodiumHasSha3
   -- Capability probe: true on SodiumXT ABI 7+ (sxSha3_256 shipped 2026-08-11,
   -- docs/08 #2 CLOSED); false only against an older installed SodiumXT.
   try
      get sxSha3_256(empty)
      return true
   catch tError
      return false
   end try
end oxSodiumHasSha3

private function oxSodiumHasExpansion
   -- True if SodiumXT (ABI >= 6) provides the seed -> expanded-key helper.
   local tOut
   try
      put sxSignSeedToExpandedKey(oxZeroBytes(32)) into tOut
      return (the number of bytes of tOut is 64)
   catch tError
      return false
   end try
end oxSodiumHasExpansion

private function oxLoadCookie
   -- Read the 32 raw cookie bytes from the authoritative PROTOCOLINFO path
   -- (docs/03). binfile is binary-safe. Returns true on a plausible 32-byte read.
   if sControlCookieFile is empty then
      return false
   end if
   local tBytes
   put url ("binfile:" & sControlCookieFile) into tBytes
   if the number of bytes of tBytes is not 32 then
      return false
   end if
   put tBytes into sControlCookieBytes
   return true
end oxLoadCookie

-- ==========================================================================
-- Small pure helpers.
-- ==========================================================================

private function effectiveSocksPort
   if sSocksPort is empty then
      return kOxSocksPortDefault
   end if
   return sSocksPort
end effectiveSocksPort

private function effectiveControlPort
   if sControlPort is empty then
      return kOxControlPortDefault
   end if
   return sControlPort
end effectiveControlPort

private function oxAllocHandle
   -- Monotonic; 0 is never a valid handle so a zero/empty is always a clean miss.
   if sNextHandle is empty then
      put 0 into sNextHandle
   end if
   add 1 to sNextHandle
   return sNextHandle
end oxAllocHandle

private command oxSafeCloseSocket pSocketID
   -- Idempotent close: only close ids the engine still lists as open, so closing
   -- a stale/unknown id is a clean no-op (VERIFY the engine tolerates it anyway).
   if pSocketID is empty then
      exit oxSafeCloseSocket
   end if
   if pSocketID is among the lines of the openSockets then
      close socket pSocketID
   end if
end oxSafeCloseSocket

private command oxInvokeStreamCallback pStream, pEvent, pData
   oxDispatch sStreams[pStream]["callback"], pStream, pEvent, pData
end oxInvokeStreamCallback

private command oxDispatch pHandlerName, pArg1, pArg2, pArg3
   -- Deliver to the app; a missing handler is a clean no-op so an app wires only
   -- the callbacks it uses. Guard the call so a throwing app handler cannot break
   -- the state machine.
   if pHandlerName is empty then
      exit oxDispatch
   end if
   local tTarget
   put oxCallbackTarget() into tTarget      -- a local, not a function call inline
   try
      dispatch pHandlerName to tTarget with pArg1, pArg2, pArg3
   catch tIgnore
      -- Swallow app-side callback errors; the transport must keep running.
   end try
end oxDispatch

private function oxCallbackTarget
   -- The object the app callbacks live in. Explicitly set is authoritative;
   -- otherwise the topStack is the best default (VERIFY it is the app's stack).
   if sCallbackOwner is not empty then
      return sCallbackOwner
   end if
   return the topStack
end oxCallbackTarget

private function oxCrlf
   -- The wire line terminator as explicit bytes-to-be (U+000D U+000A), so the
   -- byte value never depends on how the engine defines the `crlf` constant.
   return numToChar(13) & numToChar(10)
end oxCrlf

private function oxStripLineEnd pLine
   -- Strip a trailing LF and/or CR from a decoded reply line, in either order.
   -- A plain function (returns the trimmed line) rather than a @-by-reference
   -- command, to avoid the less-common reference-parameter construct.
   repeat while pLine is not empty and (the last char of pLine is numToChar(10) or the last char of pLine is numToChar(13))
      delete the last char of pLine
   end repeat
   return pLine
end oxStripLineEnd

private function oxFieldAfter pText, pMarker
   -- The whitespace-delimited token immediately following pMarker in pText, or
   -- empty. Used for METHODS=, PROGRESS=, ServiceID=, version=, SERVERHASH=, etc.
   -- Save and restore the itemDelimiter (gotcha 7). It is handler-local on
   -- Windows and Linux (engine note 2.3), so this cannot reach a caller
   -- there; the restore is the family's rule, costs nothing, and holds on
   -- macOS, which has not run the probe.
   local tPos, tRest, tSaved, tOut
   put offset(pMarker, pText) into tPos
   if tPos is 0 then
      return empty
   end if
   put char (tPos + the number of chars of pMarker) to -1 of pText into tRest
   -- Stop at the first space (values here are single tokens; quoted values use
   -- oxQuotedValueAfter instead).
   put the itemDelimiter into tSaved
   set the itemDelimiter to space
   put item 1 of tRest into tOut
   set the itemDelimiter to tSaved
   return tOut
end oxFieldAfter

private function oxQuotedValueAfter pText, pMarker
   -- The C-quoted string value following pMarker (e.g. COOKIEFILE="..."). Returns
   -- the raw (still-escaped) inside of the quotes; the caller un-escapes.
   local tPos, tRest, tOut, tI, tCh, tEsc
   put offset(pMarker, pText) into tPos
   if tPos is 0 then
      return empty
   end if
   put char (tPos + the number of chars of pMarker) to -1 of pText into tRest
   if char 1 of tRest is not quote then
      -- Unquoted value: take up to the next space (save/restore itemDelimiter).
      -- tOut is already declared at the handler top; only tSaved is new here.
      local tSaved
      put the itemDelimiter into tSaved
      set the itemDelimiter to space
      put item 1 of tRest into tOut
      set the itemDelimiter to tSaved
      return tOut
   end if
   -- Walk from just after the opening quote to the matching unescaped quote.
   put empty into tOut
   put false into tEsc
   repeat with tI = 2 to the number of chars of tRest
      put char tI of tRest into tCh
      if tEsc then
         put tCh after tOut
         put false into tEsc
      else if tCh is "\" then
         put tCh after tOut
         put true into tEsc
      else if tCh is quote then
         exit repeat
      else
         put tCh after tOut
      end if
   end repeat
   return tOut
end oxQuotedValueAfter

private function oxCUnescape pStr
   -- Undo Tor's C-style string escapes (docs/03): \n \t \r, octal \0..\377, and
   -- backslash-before-any-other-char is that literal char.
   local tOut, tI, tN, tCh, tNext, tOct
   put empty into tOut
   put the number of chars of pStr into tN
   put 1 into tI
   repeat while tI <= tN
      put char tI of pStr into tCh
      if tCh is "\" and tI < tN then
         put char (tI + 1) of pStr into tNext
         if tNext is "n" then
            put numToChar(10) after tOut
            add 2 to tI
         else if tNext is "t" then
            put numToChar(9) after tOut
            add 2 to tI
         else if tNext is "r" then
            put numToChar(13) after tOut
            add 2 to tI
         else if tNext is in "01234567" then
            -- Up to 3 octal digits.
            put empty into tOct
            add 1 to tI
            repeat while tI <= tN and (the number of chars of tOct) < 3 and (char tI of pStr) is in "01234567"
               put char tI of pStr after tOct
               add 1 to tI
            end repeat
            put numToChar(oxOctalToNum(tOct)) after tOut
         else
            put tNext after tOut
            add 2 to tI
         end if
      else
         put tCh after tOut
         add 1 to tI
      end if
   end repeat
   return tOut
end oxCUnescape

private function oxOctalToNum pOct
   local tVal, tI
   put 0 into tVal
   repeat with tI = 1 to the number of chars of pOct
      put tVal * 8 + (charToNum(char tI of pOct) - 48) into tVal
   end repeat
   return tVal
end oxOctalToNum

private function oxQuoteEscape pStr
   -- Escape backslash and double-quote for a control-port QuotedString.
   local tOut
   put pStr into tOut
   replace "\" with "\\" in tOut
   replace quote with ("\" & quote) in tOut
   return tOut
end oxQuoteEscape

private function oxBytesToHex pData
   -- Lowercase hex (high nibble first). H* unpacks the whole run. binaryDecode is
   -- a FUNCTION (it returns the count decoded and fills the output variable, which
   -- must already exist), so it must be called as a function; `get` discards the
   -- count into `it` while tHex is filled.
   local tHex
   get binaryDecode("H*", pData, tHex)
   return tHex
end oxBytesToHex

private function oxHexToBytes pHex
   return binaryEncode("H*", pHex)
end oxHexToBytes

private function oxByteHex pNum
   -- Two-digit hex for one byte value (for error messages).
   return oxBytesToHex(numToByte(pNum))
end oxByteHex

private function oxHostOfSocket pSocketID
   -- The HOST part of an engine socket id: "host:port", optionally with a
   -- "|name" suffix (we mint "127.0.0.1:9050|oxs3" ourselves; an ACCEPTED id is
   -- whatever the engine spells the PEER address as, so its shape is the
   -- engine's choice, not ours).
   --
   -- This is security-critical input, not a display helper: oxPeerAccepted feeds
   -- the result straight to oxHostIsLoopback, which decides whether an inbound
   -- peer is let in. The obvious "item 1 with the itemDelimiter set to colon"
   -- was wrong in BOTH directions on an IPv6 id, and one of those directions
   -- FAILED OPEN:
   --   "::1:54321"                -> item 1 is EMPTY, and the guard's old
   --                                 empty-is-loopback branch accepted it;
   --   "::ffff:203.0.113.9:1234"  -> item 1 is EMPTY too, so a ROUTABLE peer in
   --                                 IPv4-mapped form was accepted as loopback;
   --   "[::1]:54321"              -> item 1 is "[", so a real loopback peer was
   --                                 refused (the harmless direction).
   -- Parse by SHAPE instead, which also makes the guard's "::1" branch reachable
   -- for the first time (it never could be: item 1 of anything containing a
   -- colon cannot itself contain one):
   --   1. drop any "|name" suffix - the name half is ours and never part of the
   --      host, and it can carry digits that would otherwise look like a port;
   --   2. a bracketed group IS the host, verbatim and unbracketed - the brackets
   --      exist precisely to separate an IPv6 host's colons from the port colon,
   --      and stripping them here means the guard sees ONE spelling of ::1;
   --   3. otherwise the host is everything up to the LAST colon, which is right
   --      for "127.0.0.1:9050" and for a bare "::1:54321" alike;
   --   4. a colon-less id has no port to strip, so it is all host.
   -- Anything this cannot make sense of comes back EMPTY, which oxHostIsLoopback
   -- now REFUSES (it used to accept it); that is the fail-closed direction.
   local tSaved, tRaw, tCut, tOut
   put pSocketID into tRaw
   put offset("|", tRaw) into tCut
   if tCut > 0 then
      delete char tCut to -1 of tRaw
   end if
   if char 1 of tRaw is "[" then
      put offset("]", tRaw) into tCut
      if tCut < 3 then
         return empty              -- unclosed or empty brackets: not a host
      end if
      return char 2 to (tCut - 1) of tRaw
   end if
   if ":" is not in tRaw then
      return tRaw
   end if
   put the itemDelimiter into tSaved
   set the itemDelimiter to ":"
   -- `item 1 to -2` REJOINS its items with the delimiter, which is exactly what
   -- a bare IPv6 host needs: the three empty/short items of "::1:54321" come
   -- back as "::1", while "127.0.0.1:9050" comes back unchanged.
   put item 1 to -2 of tRaw into tOut
   set the itemDelimiter to tSaved
   return tOut
end oxHostOfSocket

private function oxMethodOffered pMethod
   -- sControlMethods is a comma list; force comma before testing membership.
   local tSaved, tResult
   put the itemDelimiter into tSaved
   set the itemDelimiter to comma
   put (pMethod is among the items of sControlMethods) into tResult
   set the itemDelimiter to tSaved
   return tResult
end oxMethodOffered

private function oxStripWhitespace pStr
   local tOut
   put pStr into tOut
   replace numToChar(10) with empty in tOut
   replace numToChar(13) with empty in tOut
   replace space with empty in tOut
   replace tab with empty in tOut
   return tOut
end oxStripWhitespace

private function oxTrim pStr
   -- The `tOut is not empty` guard is essential: the empty string is "in" every
   -- string, so without it an all-whitespace or empty input would loop forever
   -- (the first/last char of empty is empty, which `is in` any charset).
   local tOut, tWhite
   put pStr into tOut
   put space & tab & numToChar(10) & numToChar(13) into tWhite
   repeat while tOut is not empty and (the first char of tOut) is in tWhite
      delete the first char of tOut
   end repeat
   repeat while tOut is not empty and (the last char of tOut) is in tWhite
      delete the last char of tOut
   end repeat
   return tOut
end oxTrim

private function oxZeroBytes pCount
   local tOut, tI
   put empty into tOut
   repeat with tI = 1 to pCount
      put numToByte(0) after tOut
   end repeat
   return tOut
end oxZeroBytes

private function oxProcessId
   -- Best-effort current process id for __OwningControllerProcess (Mode B).
   -- VERIFY the available accessor on your OXT build; empty is tolerated by tor.
   return the processId
end oxProcessId

-- ---- onionxt/src/onion-httpd.livecodescript ----
-- onion-httpd.livecodescript - a small, self-contained HTTP/1.1 server for Tor
-- onion services, built ENTIRELY on OnionXT's accept loop (oxCreateService).
--
-- WHY this instead of the engine's HTTPD Library: LiveCode's built-in HTTPD
-- Library is not present on every OpenXTalk engine (httpdStart raised "handler
-- not found" on-engine). This module needs nothing but OnionXT, which already
-- owns the socket, enforces loopback, and streams inbound bytes - the path the
-- main demo proved works. So it runs wherever OnionXT runs.
--
-- USAGE (in an app that has `start using` onionxt.livecodescript AND this file):
--   oxSetCallbackOwner the long id of me     -- your stack owns onStatus + routes
--   oxSetStatusCallback "onStatus"
--   oxhInit the long id of me                -- where your route handlers live
--   oxhSetRoot "/path/to/site"               -- optional: serve static files
--   oxhRoute "GET", "/hello", "myHello"      -- optional: a dynamic route
--   ... oxConnectControl, and when authenticated:
--   oxhServe 80, 8090                         -- publish an onion + serve HTTP on it
-- A route handler:  command myHello pStream, pRequest ; oxhReply pStream, 200, "hi",
--   "Content-Type: text/plain" ; end myHello
--
-- Public API: oxhInit / oxhServe / oxhSetRoot / oxhServeFiles / oxhRoute /
-- oxhUnroute / oxhReply / oxhStop.
-- It composes OnionXT (ox*); it adds no cryptography and owns no long-lived socket
-- of its own (OnionXT does). Public API `oxhCamelCase`, matching the family style.

constant kOxhCloseDelay = 500     -- ms to let the response flush before closing
constant kOxhMaxRequest = 262144  -- refuse a request head bigger than 256 KB (abuse guard)

local sOxhRoot        -- static-file root folder, or empty
local sOxhAutoIndex   -- true: auto-generate a directory-listing page for folders
local sOxhRoutes      -- array: (METHOD & space & path) -> handler name
local sOxhReq         -- array: stream handle -> accumulated request bytes
local sOxhServed      -- array: stream handle -> true once answered
local sOxhOwner       -- object whose script holds the route handlers

-- ==========================================================================
-- Public API
-- ==========================================================================

/**
Title: OnionXT HTTP Server

Author: xTalk Suite contributors

Description:
A small HTTP/1.1 server for Tor onion services, built entirely on OnionXT's
accept loop, so it runs wherever OnionXT runs and needs no other HTTP
library. Load OnionXT too, connect and authenticate its control port, then
call <oxhServe> to publish an onion that answers HTTP.

Requests go to a registered route (<oxhRoute>) first, then to static files
under a folder (<oxhSetRoot> or <oxhServeFiles>), and otherwise get a 404.
Each connection serves one request and is closed after the response
(Connection: close). OnionXT has already refused non-loopback peers before
a request reaches this module.

Tags: Networking, Tor
*/
/**
Summary: Name the object whose script holds your HTTP route handlers.

pOwner: the long id of the object that holds the route handlers.

Example:
oxhInit the long id of me

Description:
Route handlers are sent with dispatch to this object. If you never set it
they go to the topStack.

References: oxhRoute (handler), oxhServe (handler)
*/
command oxhInit pOwner
   -- Remember where the app's route handlers live (default: the topStack).
   put pOwner into sOxhOwner
end oxhInit

/**
Summary: Publish an onion service that answers HTTP.

pVirtualPort: the port visitors connect to on the .onion address, usually 80.

pLocalPort: the loopback port OnionXT listens on.

Example:
oxhServe 80, 8090
put the result into tService

Description:
Needs an authenticated OnionXT control connection. It points OnionXT's peer
callback at this module, replacing any peer callback you set, then calls
<oxCreateService>. The result is the service handle, or the error
<oxCreateService> reported; the address arrives through OnionXT's status
callback and <oxServiceAddress>.

References: oxhStop (handler), oxhRoute (handler), oxhSetRoot (handler), oxCreateService (handler)
*/
command oxhServe pVirtualPort, pLocalPort
   -- Publish an onion and serve HTTP on it via OnionXT's accept loop (OnionXT owns
   -- the socket and rejects non-loopback peers - the proven path). Point OnionXT's
   -- peer callback at this module first, then create the service. Reports the
   -- service handle through `the result` (an integer on success).
   oxSetPeerCallback "oxhPeer"
   oxCreateService pVirtualPort, pLocalPort
   return the result
end oxhServe

/**
Summary: Serve static files from a folder, without directory listings.

pFolder: the folder to serve; empty turns static serving off.

Example:
oxhSetRoot specialFolderPath("documents") & "/site"

Description:
A GET request maps its path onto pFolder, and "/" maps to index.html. A
folder with no index.html is a 404. Paths containing ".." are refused with
a 403. Registered routes are checked first.

References: oxhServeFiles (handler), oxhRoute (handler)
*/
command oxhSetRoot pFolder
   -- Static-site mode: serve files from pFolder ("/" maps to /index.html); a folder
   -- with no index.html is a 404 (no directory listing - the safe default for a
   -- site). Empty disables static serving.
   put oxhStripTrailingSlash(pFolder) into sOxhRoot
   put false into sOxhAutoIndex
end oxhSetRoot

/**
Summary: Share a folder, with generated directory listings.

pFolder: the folder to share; empty turns static serving off.

Example:
oxhServeFiles specialFolderPath("documents") & "/shared"

Description:
Like <oxhSetRoot>, but a folder without its own index.html gets a page
listing its files and subfolders with links, so visitors can browse and
download.

References: oxhSetRoot (handler), oxhUnroute (handler)
*/
command oxhServeFiles pFolder
   -- File-sharing mode: serve every file under pFolder by path AND auto-generate a
   -- directory-listing page (names and download links; no sizes: it lists with
   -- `the files`, not `the detailed files`; engine note 1.8) for "/" and each
   -- subfolder, so a visitor can browse and download without you writing an index.
   -- A folder's own index.html, if present, still takes precedence over the listing.
   put oxhStripTrailingSlash(pFolder) into sOxhRoot
   put true into sOxhAutoIndex
end oxhServeFiles

/**
Summary: Register a handler for one HTTP method and exact path.

pMethod: the HTTP method, such as GET or POST (case does not matter).

pPath: the exact request path, such as /hello, without the query string.

pHandler: the name of a command in the route owner's script.

Example:
oxhRoute "GET", "/hello", "myHello"

Description:
The handler is called with two parameters: the stream handle and an array
describing the request. The array holds the request headers under
lowercase names, plus "__method", "__path", "__query", "__resource" and
"__body" (the raw body bytes, limited to Content-Length). Answer with
<oxhReply>. Registering the same method and path again replaces the
handler.

References: oxhReply (handler), oxhUnroute (handler), oxhInit (handler)
*/
command oxhRoute pMethod, pPath, pHandler
   -- Register a dynamic route (exact path match in v1). pHandler is a command in
   -- the owner's script, called as: pHandler pStream, pRequest.
   put pHandler into sOxhRoutes[toUpper(pMethod) & space & pPath]
end oxhRoute

/**
Summary: Remove a route registered with oxhRoute.

pMethod: the HTTP method of the route.

pPath: the exact path of the route.

Example:
oxhUnroute "GET", "/"

Description:
Removing a route that is not registered is a no-op. Once removed, that path
falls through to static files, if any, or a 404.

References: oxhRoute (handler)
*/
command oxhUnroute pMethod, pPath
   -- Remove a route registered with oxhRoute. Lets an app switch what a path serves
   -- at runtime (e.g. drop the "/" route so a shared folder's listing shows there
   -- instead). Removing an unregistered route is a harmless no-op.
   delete variable sOxhRoutes[toUpper(pMethod) & space & pPath]
end oxhUnroute

/**
Summary: Stop serving one onion.

pService: the service handle that oxhServe reported.

Example:
oxhStop tService

Description:
Calls <oxRemoveService>: the service is unpublished and its listener
closed. Routes and the file root stay registered.

References: oxhServe (handler), oxRemoveService (handler)
*/
command oxhStop pService
   -- Tear down one served onion (DEL_ONION + stop OnionXT's listener).
   oxRemoveService pService
end oxhStop

/**
Summary: Send a text response from a route handler.

pStream: the stream handle the route handler received.

pCode: the HTTP status code, such as 200 or 404.

pBodyText: the response body as text; it is sent UTF-8 encoded.

pHeaders: extra header lines such as "Content-Type: text/html", or empty.

Example:
oxhReply pStream, 200, "hello", "Content-Type: text/plain"

Description:
Content-Length and Connection: close are set for you, and any copies of
them in the headers you pass are dropped. The connection closes shortly
after the response is written, so answer each request once.

References: oxhRoute (handler)
*/
command oxhReply pStream, pCode, pBodyText, pHeaders
   -- Send a text response (HTML, JSON, plain) from a route handler. pBodyText is
   -- TEXT; it is UTF-8 encoded and its exact byte length becomes Content-Length.
   oxhSendBytes pStream, pCode, textEncode(pBodyText, "UTF-8"), pHeaders
end oxhReply

-- ==========================================================================
-- OnionXT callbacks (public: reached through the message path). OnionXT has
-- already enforced loopback before oxhPeer fires.
-- ==========================================================================

on oxhPeer pStream, pService, pPeerAddr
   oxSetStreamCallback pStream, "oxhStream"
   put empty into sOxhReq[pStream]
   put false into sOxhServed[pStream]
end oxhPeer

on oxhStream pStream, pEvent, pData
   if pEvent is "data" then
      if sOxhServed[pStream] is true then
         exit oxhStream           -- already answered; ignore the rest of the request
      end if
      put pData after sOxhReq[pStream]
      if the number of bytes of sOxhReq[pStream] > kOxhMaxRequest then
         put true into sOxhServed[pStream]
         delete variable sOxhReq[pStream]     -- free the buffer now; do not hold it
         oxhSendBytes pStream, 413, textEncode("Request too large", "UTF-8"), "Content-Type: text/plain"
         exit oxhStream
      end if
      if oxhRequestComplete(sOxhReq[pStream]) then
         put true into sOxhServed[pStream]
         oxhHandle pStream, sOxhReq[pStream]
         delete variable sOxhReq[pStream]
      end if
   else if pEvent is "closed" or pEvent is "error" then
      delete variable sOxhReq[pStream]
      delete variable sOxhServed[pStream]
   end if
end oxhStream

-- ==========================================================================
-- Request framing and parsing. Byte discipline on the raw request; text ops only
-- on the decoded (ASCII) header block.
-- ==========================================================================

private function oxhHeaderEnd pData
   -- 1-indexed byte position of the first CR of the CRLFCRLF that ends the header
   -- block, or 0 if not present yet. No char/line on binary (gotcha): scan bytes.
   -- Bytes go into locals so the match is a single-line `if` (the static gate does
   -- not join `\` continuations, and a long condition would look unbalanced).
   local tN, tI, tB1, tB2, tB3, tB4
   put the number of bytes of pData into tN
   if tN < 4 then
      return 0
   end if
   repeat with tI = 1 to tN - 3
      put byteToNum(byte tI of pData) into tB1
      if tB1 is 13 then
         put byteToNum(byte (tI + 1) of pData) into tB2
         put byteToNum(byte (tI + 2) of pData) into tB3
         put byteToNum(byte (tI + 3) of pData) into tB4
         if tB2 is 10 and tB3 is 13 and tB4 is 10 then
            return tI
         end if
      end if
   end repeat
   return 0
end oxhHeaderEnd

private function oxhRequestComplete pData
   local tHeadEnd, tHeaders, tContentLen, tBodyStart, tHave
   put oxhHeaderEnd(pData) into tHeadEnd
   if tHeadEnd is 0 then
      return false             -- headers not fully received yet
   end if
   put oxhParseHeaders(byte 1 to (tHeadEnd - 1) of pData) into tHeaders
   put tHeaders["content-length"] into tContentLen
   if tContentLen is empty or tContentLen is not an integer then
      return true              -- no declared body (typical GET)
   end if
   put tHeadEnd + 4 into tBodyStart
   put (the number of bytes of pData) - tBodyStart + 1 into tHave
   return (tHave >= tContentLen)
end oxhRequestComplete

private function oxhParseHeaders pHeaderBytes
   -- pHeaderBytes is the ASCII header block (request line + header lines, no body).
   -- Returns an array: lowercased header names -> values, plus __method / __path /
   -- __query / __resource from the request line. Save and restore the delimiters.
   local tText, tSavedLD, tSavedID, tReqLine, tRes, tI, tLine, tColon, tName, tValue, tOut
   put textDecode(pHeaderBytes, "UTF-8") into tText     -- headers are ASCII
   put the lineDelimiter into tSavedLD
   put the itemDelimiter into tSavedID
   set the lineDelimiter to (numToChar(13) & numToChar(10))
   put line 1 of tText into tReqLine
   put word 1 of tReqLine into tOut["__method"]
   put word 2 of tReqLine into tOut["__resource"]
   set the itemDelimiter to "?"
   put item 1 of tOut["__resource"] into tOut["__path"]
   if the number of items of tOut["__resource"] > 1 then
      put item 2 to -1 of tOut["__resource"] into tOut["__query"]
   end if
   repeat with tI = 2 to the number of lines of tText
      put line tI of tText into tLine
      if tLine is empty then
         next repeat
      end if
      put offset(":", tLine) into tColon
      if tColon > 1 then
         put toLower(oxhTrim(char 1 to (tColon - 1) of tLine)) into tName
         put oxhTrim(char (tColon + 1) to -1 of tLine) into tValue
         -- "__" IS OUR RESERVED PSEUDO-FIELD NAMESPACE, and until 2026-08-19
         -- a client could write into it. The request line is parsed ABOVE, so
         -- __method / __path / __query / __resource are already in this array
         -- when the header loop starts - and this line put an attacker-chosen
         -- name straight into the same array. A request carrying a header
         -- literally named `__path` therefore REPLACED the parsed path, which
         -- oxhHandle then uses both to select a route and as the argument to
         -- oxhServeStatic. On an inbound path reachable by anyone who has the
         -- onion address. (__body was never exposed: oxhHandle writes it after
         -- this parse returns, so it overwrote the client's value rather than
         -- the other way round - which is luck, not design.)
         --
         -- nocloud's qsHttpParseHead has carried this exact guard since it was
         -- written, in the same words. Real HTTP header names never begin
         -- "__", so refusing them costs nothing.
         if tName begins with "__" then
            next repeat
         end if
         put tValue into tOut[tName]
      end if
   end repeat
   set the lineDelimiter to tSavedLD
   set the itemDelimiter to tSavedID
   return tOut
end oxhParseHeaders

-- ==========================================================================
-- Routing: a registered route, else a static file, else 404.
-- ==========================================================================

private command oxhHandle pStream, pData
   local tHeadEnd, tHeaders, tKey, tBodyStart, tContentLen, tBodyEnd
   put oxhHeaderEnd(pData) into tHeadEnd
   put oxhParseHeaders(byte 1 to (tHeadEnd - 1) of pData) into tHeaders
   -- Attach the raw body bytes for a POST handler, CAPPED to the declared
   -- Content-Length. Without the cap, trailing or pipelined bytes in the same read
   -- would bleed into __body and a form/upload route would parse the next request
   -- as part of this body.
   put tHeadEnd + 4 into tBodyStart
   put tHeaders["content-length"] into tContentLen
   if tContentLen is an integer and tContentLen > 0 and (the number of bytes of pData) >= tBodyStart then
      put tBodyStart + tContentLen - 1 into tBodyEnd
      if tBodyEnd > the number of bytes of pData then
         put the number of bytes of pData into tBodyEnd   -- defensive clamp
      end if
      put byte tBodyStart to tBodyEnd of pData into tHeaders["__body"]
   else
      put empty into tHeaders["__body"]
   end if
   put toUpper(tHeaders["__method"]) & space & tHeaders["__path"] into tKey
   if sOxhRoutes[tKey] is not empty then
      dispatch sOxhRoutes[tKey] to oxhOwnerObject() with pStream, tHeaders
      exit oxhHandle
   end if
   if sOxhRoot is not empty and tHeaders["__method"] is "GET" then
      oxhServeStatic pStream, tHeaders["__path"]
      exit oxhHandle
   end if
   oxhSendBytes pStream, 404, textEncode("Not found", "UTF-8"), "Content-Type: text/plain; charset=utf-8"
end oxhHandle

private command oxhServeStatic pStream, pRawPath
   local tPath, tFile, tIndex
   put urlDecode(pRawPath) into tPath        -- %20 etc. -> real chars for disk mapping
   if tPath is empty then
      put "/" into tPath
   end if
   -- Path-traversal guard AFTER decoding (catches %2e%2e), before touching disk.
   if ".." is in tPath then
      oxhSendBytes pStream, 403, textEncode("Forbidden", "UTF-8"), "Content-Type: text/plain; charset=utf-8"
      exit oxhServeStatic
   end if
   put sOxhRoot & tPath into tFile
   if there is a folder tFile then
      -- A folder URL must end in "/" so relative links in the listing resolve;
      -- redirect if it does not (send the browser back with the slash added).
      if the last char of tPath is not "/" then
         oxhSendBytes pStream, 301, empty, "Location: " & pRawPath & "/"
         exit oxhServeStatic
      end if
      put tFile & "index.html" into tIndex    -- tFile ends with "/" here
      if there is a file tIndex then
         oxhSendFile pStream, tIndex, "index.html"
      else if sOxhAutoIndex is true then
         oxhSendBytes pStream, 200, textEncode(oxhListingHtml(tFile, tPath), "UTF-8"), "Content-Type: text/html; charset=utf-8"
      else
         oxhSendBytes pStream, 404, textEncode("Not found", "UTF-8"), "Content-Type: text/plain; charset=utf-8"
      end if
      exit oxhServeStatic
   end if
   if there is a file tFile then
      oxhSendFile pStream, tFile, tPath
      exit oxhServeStatic
   end if
   oxhSendBytes pStream, 404, textEncode("Not found", "UTF-8"), "Content-Type: text/plain; charset=utf-8"
end oxhServeStatic

private command oxhSendFile pStream, pDiskPath, pForMime
   -- Read a file as bytes and serve it with a MIME type from pForMime's extension.
   local tContent
   put url ("binfile:" & pDiskPath) into tContent
   if the result is not empty then
      oxhSendBytes pStream, 404, textEncode("Not found", "UTF-8"), "Content-Type: text/plain; charset=utf-8"
      exit oxhSendFile
   end if
   oxhSendBytes pStream, 200, tContent, "Content-Type: " & oxhMimeType(pForMime)
end oxhSendFile

private function oxhListingHtml pDiskFolder, pUrlPath
   -- Build a directory-listing page for pDiskFolder (a disk path ending in "/"),
   -- served at pUrlPath (a URL path ending in "/"). Uses `the files` / `the folders`
   -- (the one-word `the detailedFiles` is a "bad factor" everywhere, a misspelling
   -- of `the detailed files`: engine note 1.8). Names are HTML-escaped (a file named
   -- "<script>" cannot inject) and path-encoded for the hrefs; links are relative
   -- to pUrlPath, so a subfolder link browses in and ".." goes up.
   local tSaved, tFiles, tFolders, tName, tOut
   put the defaultFolder into tSaved
   set the defaultFolder to pDiskFolder
   put the files into tFiles
   put the folders into tFolders
   set the defaultFolder to tSaved
   put "<!doctype html><html><head><meta charset='utf-8'><title>Shared files</title>" into tOut
   put "<style>body{font-family:system-ui,sans-serif;max-width:44em;margin:2em auto;padding:0 1em}h1{font-size:1.2em}ul{list-style:none;padding:0}li{padding:.3em 0;border-bottom:1px solid #eee}a{text-decoration:none}</style>" after tOut
   put "</head><body><h1>Shared files: " & oxhHtmlEscape(pUrlPath) & "</h1><ul>" after tOut
   if pUrlPath is not "/" then
      put "<li><a href='../'>.. (up)</a></li>" after tOut
   end if
   repeat for each line tName in tFolders
      if tName is "." or tName is ".." then
         next repeat
      end if
      put "<li><a href='" & oxhPathEncode(tName) & "/'>" & oxhHtmlEscape(tName) & "/</a></li>" after tOut
   end repeat
   repeat for each line tName in tFiles
      if tName is empty then
         next repeat
      end if
      put "<li><a href='" & oxhPathEncode(tName) & "'>" & oxhHtmlEscape(tName) & "</a></li>" after tOut
   end repeat
   put "</ul></body></html>" after tOut
   return tOut
end oxhListingHtml

-- ==========================================================================
-- Response building. The proven demo pattern: exact BYTE Content-Length,
-- Connection: close, then a delayed close so the write flushes cleanly.
-- ==========================================================================

private command oxhSendBytes pStream, pCode, pBodyBytes, pHeaders
   local tCrlf, tResp
   put (numToChar(13) & numToChar(10)) into tCrlf
   put "HTTP/1.1 " & pCode & space & oxhReason(pCode) & tCrlf into tResp
   if pHeaders is not empty then
      put oxhNormalizeHeaders(pHeaders) after tResp
   end if
   put "Content-Length: " & (the number of bytes of pBodyBytes) & tCrlf after tResp
   put "Connection: close" & tCrlf after tResp
   put tCrlf after tResp
   oxWrite pStream, (textEncode(tResp, "UTF-8") & pBodyBytes)
   send ("oxhClose " & pStream) to me in kOxhCloseDelay milliseconds
end oxhSendBytes

on oxhClose pStream
   -- Deferred, idempotent close of a served connection (public: reached via send).
   -- Clear BOTH per-stream tables here as the catch-all: oxCloseStream removes the
   -- OnionXT stream, so no later socketClosed/"closed" event will arrive to clean
   -- the HTTP state, and every response path (200/404/413/301/...) routes through
   -- oxhSendBytes which schedules this. A double-delete on the normal path is a
   -- harmless no-op.
   oxCloseStream pStream
   delete variable sOxhReq[pStream]
   delete variable sOxhServed[pStream]
end oxhClose

private function oxhNormalizeHeaders pHeaders
   -- Turn caller headers ("Name: value", LF- or CRLF-separated) into CRLF lines,
   -- dropping any Content-Length / Connection (this module sets those).
   local tCrlf, tSaved, tI, tLine, tOut, tLow
   put (numToChar(13) & numToChar(10)) into tCrlf
   put the lineDelimiter into tSaved
   set the lineDelimiter to lf
   put empty into tOut
   repeat with tI = 1 to the number of lines of pHeaders
      put line tI of pHeaders into tLine
      if the last char of tLine is (numToChar(13)) then
         delete the last char of tLine   -- tolerate CRLF-separated input
      end if
      if tLine is empty then
         next repeat
      end if
      put toLower(tLine) into tLow
      if tLow begins with "content-length" or tLow begins with "connection" then
         next repeat
      end if
      put tLine & tCrlf after tOut
   end repeat
   set the lineDelimiter to tSaved
   return tOut
end oxhNormalizeHeaders

-- ==========================================================================
-- Small helpers.
-- ==========================================================================

private function oxhMimeType pPath
   local tSaved, tExtn
   put the itemDelimiter into tSaved
   set the itemDelimiter to "."
   put toLower(the last item of pPath) into tExtn
   set the itemDelimiter to tSaved
   if tExtn is "html" or tExtn is "htm" then
      return "text/html; charset=utf-8"
   else if tExtn is "css" then
      return "text/css; charset=utf-8"
   else if tExtn is "js" then
      return "application/javascript; charset=utf-8"
   else if tExtn is "json" then
      return "application/json; charset=utf-8"
   else if tExtn is "txt" then
      return "text/plain; charset=utf-8"
   else if tExtn is "png" then
      return "image/png"
   else if tExtn is "jpg" or tExtn is "jpeg" then
      return "image/jpeg"
   else if tExtn is "gif" then
      return "image/gif"
   else if tExtn is "svg" then
      return "image/svg+xml"
   else if tExtn is "ico" then
      return "image/x-icon"
   else if tExtn is "wasm" then
      return "application/wasm"
   else if tExtn is "pdf" then
      return "application/pdf"
   end if
   return "application/octet-stream"
end oxhMimeType

private function oxhReason pCode
   if pCode is 200 then
      return "OK"
   else if pCode is 204 then
      return "No Content"
   else if pCode is 301 then
      return "Moved Permanently"
   else if pCode is 302 then
      return "Found"
   else if pCode is 400 then
      return "Bad Request"
   else if pCode is 403 then
      return "Forbidden"
   else if pCode is 404 then
      return "Not Found"
   else if pCode is 405 then
      return "Method Not Allowed"
   else if pCode is 413 then
      return "Payload Too Large"
   else if pCode is 500 then
      return "Internal Server Error"
   end if
   return "OK"
end oxhReason

private function oxhTrim pText
   -- Strip leading/trailing spaces and tabs. Guard the empty-string-is-in trap.
   local tOut, tTab
   put pText into tOut
   put numToChar(9) into tTab
   repeat while tOut is not empty and (the first char of tOut is space or the first char of tOut is tTab)
      delete the first char of tOut
   end repeat
   repeat while tOut is not empty and (the last char of tOut is space or the last char of tOut is tTab)
      delete the last char of tOut
   end repeat
   return tOut
end oxhTrim

private function oxhOwnerObject
   if sOxhOwner is not empty then
      return sOxhOwner
   end if
   return the topStack
end oxhOwnerObject

private function oxhStripTrailingSlash pFolder
   local tOut
   put pFolder into tOut
   if tOut is not empty and (the last char of tOut is "/" or the last char of tOut is "\") then
      delete the last char of tOut
   end if
   return tOut
end oxhStripTrailingSlash

private function oxhPathEncode pName
   -- Encode a name for a URL PATH segment. urlEncode uses "+" for space (form
   -- style); a path wants "%20", so fix that up.
   local tEnc
   put urlEncode(pName) into tEnc
   replace "+" with "%20" in tEnc
   return tEnc
end oxhPathEncode

private function oxhHtmlEscape pText
   -- Escape a value for HTML text/attribute context so a crafted file name cannot
   -- inject markup. `&` first, then the rest.
   local tOut
   put pText into tOut
   replace "&" with "&amp;" in tOut
   replace "<" with "&lt;" in tOut
   replace ">" with "&gt;" in tOut
   replace quote with "&quot;" in tOut
   return tOut
end oxhHtmlEscape

-- ---- onionxt/examples/onionxt-tests.livecodescript ----
-- onionxt-tests.livecodescript - OnionXT's self-test harness.
--
-- Formatted like the sibling family's test harnesses (SodiumXT's
-- sodium-tests.livecodescript: module-level sLog/sPass/sFail, an sxCheck
-- assertion helper, sxSection headers, known-answer vectors, and negative-path
-- checks under try/catch). Start using this stack alongside onionxt.livecodescript
-- and call oxSelfTest() (from a message box, a button, or the "Run self-test"
-- button on examples/onionxt-demo.livecodescript's About tab).
--
-- WHY this suite is PURE and OFFLINE, unlike SodiumXT's (read this before you
-- extend it): SodiumXT is stateless compute with zero I/O, so its self-test can
-- exercise every primitive end-to-end with no external process. OnionXT's whole
-- job is long-lived network I/O against a real tor daemon (CLAUDE.md: "OnionXT
-- owns long-lived network state... is asynchronous and event-driven"), and a
-- synchronous test function fundamentally cannot wait for an async callback
-- without blocking the one interpreter thread, which the library forbids
-- (CLAUDE.md: "never block the interpreter thread on the network"). So this
-- harness deliberately tests only what is reachable WITHOUT a daemon:
--   1. the pure address / base32 logic (docs/04), cross-checked against the
--      same known-answer vectors pinned in tools/onion-kat.py;
--   2. the fail-closed contract on every public command (CLAUDE.md rule 4:
--      argument validation, "not authenticated yet", unknown-handle misses);
--   3. idempotent teardown (duplicate close/remove/disconnect/shutdown);
--   4. the two SodiumXT ABI-6 primitives OnionXT composes (sxSignSeedToExpandedKey,
--      sxHmacSha256) against their pinned vectors - gated on SodiumXT being loaded,
--      skipped (not failed) otherwise. Needs SodiumXT ABI >= 6, not a tor daemon;
--   5. the inbound loopback guard's socket-id parse and verdict (section 10),
--      which is pure string work on the ids the engine hands oxPeerAccepted, so
--      it is testable offline even though the accept path itself is not;
--   6. the oxh* HTTP layer's pure helpers (section 11, where onion-httpd is in
--      the same script) and the two SOCKS timeout reasons (section 12, where
--      the library is), both private, both probed and skipped elsewhere.
-- The actual wire handshakes (SOCKS5 dial, control auth, ADD_ONION) are an
-- on-engine / integration concern: run examples/onionxt-demo.livecodescript or
-- examples/onion-roundtrip against a real tor daemon for those (the still-VERIFY
-- list in onionxt/CLAUDE.md's engine evidence ledger names each one, and the
-- suite's docs/WORK-PLAN.md schedules them). This file used to point at an
-- IMPLEMENTATION-PLAN.md phase 4 and "CLAUDE.md's on-engine VERIFY checklist";
-- the first was deleted in the 2026-09-24 docs consolidation and the second
-- is that still-VERIFY list.
--
-- THE THREE LIVE-DAEMON NAMES ARE CALLED HERE TOO (2026-09-24), each on its
-- fail-closed path and never on the path that talks to tor: oxLaunchTor with
-- empty arguments (refused before anything touches disk), oxTransportDial with
-- an empty address (refused inside oxDial before `open socket`), and oxStopTor
-- while unauthenticated (the idempotent disconnect; it sends SIGNAL SHUTDOWN
-- only to an AUTHENTICATED control connection, which is why that check is
-- guarded, see section 5). They were the suite coverage ratchet's last three
-- "live-daemon" exemptions, and an exemption describes what the handler's LIVE
-- leg needs, not whether its refusal can be reached by name.
--
-- HOW MUCH OF IT ACTUALLY RAN IS PART OF THE REPORT (2026-08-17). Several of
-- the sections above can bail out when the environment cannot support them
-- (the suite core's floor arithmetic lists which, section by section), and
-- every one of those bail-outs is now a COUNTED skip (oxSkip below), reported
-- as a third number on the summary line: "n passed, m failed, k skipped". It
-- used to be a line in the log and nothing else, which meant the one line a
-- reader actually reads could not tell 61 checks from 33 checks and 8 skips -
-- both printed as green with zero failures. The suite core reads that third
-- count now, and it also applies a FLOOR to what this harness attempts; the
-- arithmetic behind that number, section by section, is beside the OnionXT
-- call site in tests/suite-selftest.core.livecodescript's stRunMemberHarnesses.
-- Add or remove a check here and that floor moves: it is a ratchet, and it is
-- meant to be re-derived in the same change, not quietly lowered.
--
-- CAUTION - side effects on shared state: OnionXT's connection/service/stream
-- state is a script-local singleton shared by the whole message path (not
-- per-object), so the idempotent-teardown section below really does call
-- oxDisconnectControl / oxShutdown. If a live demo session (or any other code
-- using this same OnionXT instance) currently has an open control connection,
-- streams, or published services, running oxSelfTest CLOSES THEM as part of
-- proving teardown is idempotent. Run this in a fresh session, or expect it to
-- tear down whatever is currently open.
--
-- STATUS: confirmed on-engine: the About-tab self-test run (via the bundled
-- standalone) executes this harness on a real engine (onionxt/CLAUDE.md's
-- evidence ledger, the bring-up row). Everything here is pure script with no
-- socket I/O of its own, so the risk surface is much smaller than the library
-- itself. The 2026-08-17 skip counting - sSkip, oxSkip, and the third number
-- on the summary line - RAN on 2026-08-20 (Windows, the whole suite paste at
-- 1981/0/1: 61 passed, and its one skip printed inline and merged by the core;
-- the same ledger), which settled the one thing this repo cannot check
-- headlessly: that the summary line still reads as a summary to the suite
-- core. The parse rule stays quoted in full beside the line that builds it,
-- because that record holds only while the line keeps its shape. The folded
-- harness ran green again on 2026-08-27 (two-machine session; onionxt's own
-- count not recorded) and on 2026-09-24 (Windows, the suite paste: 74 passed,
-- 0 failed, 1 skipped, the skip being section 11), the first recorded engine
-- run of the checks added 2026-09-24 - the three live-daemon names on their
-- refusal paths and section 12 - and on 2026-09-25 (the suite paste on Linux
-- and on Windows: the same 74 passed, 0 failed, 1 skipped each). What those
-- stop short of (a launched tor, a real stall) is still onionxt/CLAUDE.md's
-- VERIFY items 8 and 13.

-- Two real, published v3 onion addresses, the same vectors pinned in
-- tools/onion-kat.py, so the Python KAT and this livecodescript suite agree.
constant kTestAddrTorProject = "2gzyxa5ihm7nsggfxnu52rck2vv4rvmdlkiu3zzui5du4xyclen53wid.onion"
constant kTestAddrDuckDuckGo = "duckduckgogg42xjoc72x3sjasowoarfbgcmvfimaftt6twagswzczad.onion"

local sLog
local sPass
local sFail
local sSkip      -- a skipped check COUNTS (see oxSkip); it is not just a log line

-- ==========================================================================
-- Entry point.
-- ==========================================================================

function oxSelfTest
   put empty into sLog
   put 0 into sPass
   put 0 into sFail
   put 0 into sSkip

   testVersionAndCapabilities
   testInitialState
   testFailClosedArguments
   testUnknownHandlesAreCleanMisses
   testIdempotentTeardown
   testAddressRoundTrip
   testAddressNegativePaths
   testSodiumComposition
   testConfigurationSetters
   testLoopbackGuard
   testHttpdHelpers
   testSocksTimeoutReasons

   local tSummary
   -- THE SHAPE OF THIS LINE IS A CONTRACT with the suite core's
   -- stSummaryCounts: a line counts as the summary only if every word on it is
   -- a number or the word passed/failed/skipped, in that order, and EXACTLY
   -- ONE line in the whole report may qualify - zero matches and two matches
   -- are both reported failures there rather than a silent zero folded into
   -- the suite totals. The skip count is the third number as of 2026-08-17;
   -- the two-number spelling still parses, so a member that has no skips to
   -- report is not forced to grow one.
   put sPass & " passed, " & sFail & " failed, " & sSkip & " skipped" into tSummary
   return tSummary & return & "----------------------------------------" & return & sLog
end oxSelfTest

-- ==========================================================================
-- Assertion helpers (SodiumXT's sxCheck / sxSection convention).
-- ==========================================================================

private command oxCheck pCondition, pLabel
   if pCondition then
      add 1 to sPass
      put sLog & "  ok   " & pLabel & return into sLog
   else
      add 1 to sFail
      put sLog & "  FAIL " & pLabel & return into sLog
   end if
end oxCheck

private command oxSection pTitle
   put sLog & return & "-- " & pTitle & " --" & return into sLog
end oxSection

-- A SKIP IS A COUNTED OUTCOME, not a line in the log (2026-08-17).
--
-- WHY THIS EXISTS. Seven sites in this file bail out when the environment
-- cannot support a check - a session that is already control-authenticated, a
-- SodiumXT without sxSha3_256 or older than ABI 6, a run where oxHostOfSocket
-- is not in this script - and every one of them used to append to sLog and
-- touch NO counter. The suite core folds this harness in through
-- stMergeReturned, which reads the counts back out of the SUMMARY LINE, so a
-- skipped section was invisible in the one line an engine session actually
-- reads: 33 checks and 8 skips printed "33 passed, 0 failed", the same green
-- as all 61. Now the summary carries the skips, the core adds them to the
-- suite's own sSkipped, and its floor refuses a run that attempted fewer items
-- than this harness can attempt in its worst environment.
--
-- The LOG line keeps its exact old shape on purpose. The report is read by eye
-- on an engine pass and nothing about a skip's prose changed - only whether
-- anything counted it. pReason is the sentence that used to sit inside the
-- parentheses, so a site converts by deleting its wrapper, not by rewording.
private command oxSkip pReason
   add 1 to sSkip
   put sLog & "  --   (skipped: " & pReason & ")" & return into sLog
end oxSkip

-- ==========================================================================
-- Section 1: version string and the transport capability probe.
-- ==========================================================================

private command testVersionAndCapabilities
   oxSection "version and capabilities"
   oxCheck (oxVersion() is not empty), "oxVersion reports a non-empty string"

   local tInfo
   put oxTransportInfo() into tInfo
   oxCheck (tInfo["transport"] is "ox"), "oxTransportInfo advertises the ox transport"
   oxCheck (tInfo["version"] is oxVersion()), "oxTransportInfo version matches oxVersion"
   -- The three capability flags are always present, true or false, whether or
   -- not SodiumXT is loaded (CLAUDE.md rule 1: a missing primitive degrades to
   -- a clear flag/error, never a crash).
   oxCheck (tInfo["safeCookieAuth"] is true or tInfo["safeCookieAuth"] is false), \
      "safeCookieAuth capability flag is a boolean"
   oxCheck (tInfo["deterministicOnion"] is true or tInfo["deterministicOnion"] is false), \
      "deterministicOnion capability flag is a boolean"
   oxCheck (tInfo["offlineAddress"] is true or tInfo["offlineAddress"] is false), \
      "offlineAddress capability flag is a boolean"
end testVersionAndCapabilities

-- ==========================================================================
-- Section 2: state before any connection has ever been made. Control state is
-- a script-local singleton shared by the whole message path (CLAUDE.md: state
-- is script-local, not per-object), so if this session already called
-- oxConnectControl (for example via examples/onionxt-demo.livecodescript's
-- Status tab) these checks would otherwise be a false failure, not a real bug.
-- Skip them with a clear note rather than asserting something session order
-- can make untrue; run oxSelfTest first, before connecting, for full coverage.
-- ==========================================================================

private command testInitialState
   oxSection "initial state (before oxConnectControl)"
   if oxIsControlAuthenticated() then
      oxSkip "this session is already control-authenticated; " & \
         "run oxSelfTest before oxConnectControl for this section"
      exit testInitialState
   end if
   oxCheck (oxBootstrapProgress() is 0), "bootstrap progress starts at 0"
   oxCheck (not oxIsReady()), "oxIsReady is false before connecting"
   oxCheck (not oxIsControlAuthenticated()), "control is not authenticated before connecting"
end testInitialState

-- ==========================================================================
-- Section 3: fail-closed argument validation (CLAUDE.md rule 4). Every one of
-- these needs no network access; the library rejects the request before it
-- ever opens a socket or sends a command.
-- ==========================================================================

private command testFailClosedArguments
   oxSection "fail-closed argument validation"

   -- oxDial / oxCreateService* are COMMANDS: invoke them as statements and read
   -- their handle-or-error from `the result` (you cannot call a command with
   -- function-call parentheses; that syntax needs a `function` handler). Only
   -- oxAddressFromPublicKey below is a function, so it takes parentheses.
   local tResult
   oxDial empty, 80
   put the result into tResult
   oxCheck (tResult begins with "OnionXT:"), "oxDial rejects an empty host"

   oxDial "example.onion", 99999
   put the result into tResult
   oxCheck (tResult begins with "OnionXT:"), "oxDial rejects a port outside 1..65535"

   -- THE TWO LIVE-DAEMON NAMES WHOSE REFUSAL NEEDS NO DAEMON (2026-09-24).
   -- Both were exempted from the suite coverage ratchet as "live-daemon",
   -- which described their LIVE leg; each has a refusal that comes before any
   -- I/O, and that is what these reach.
   --
   -- oxTransportDial with an EMPTY address: it is not a .onion and not a
   -- 32-byte key or 64 hex chars, so it falls through to oxDial, whose
   -- empty-host check refuses before a handle is allocated or `open socket`
   -- runs. NEVER pass a non-empty non-onion host here - that is a clearnet
   -- name oxDial would really dial through whatever SOCKS port is configured.
   oxTransportDial empty
   put the result into tResult
   oxCheck (tResult begins with "OnionXT:"), \
      "oxTransportDial refuses an empty address before dialing (it wraps oxDial) [" & tResult & "]"

   -- oxLaunchTor with no tor path and no data directory: refused on its first
   -- line, before the torrc is written, before `open process`, and before the
   -- configured ports are touched - so this is safe inside the running demo
   -- too. Empty on purpose for BOTH: given a real tor path, a regression past
   -- the guard would write a torrc and START that binary from a test run.
   oxLaunchTor empty, empty, empty, empty
   put the result into tResult
   oxCheck (tResult begins with "OnionXT:"), \
      "oxLaunchTor refuses empty arguments before touching disk [" & tResult & "]"

   -- These two prove the pre-auth fail-closed guard specifically, so they are
   -- only meaningful while nothing has authenticated yet in this session (see
   -- the note on testInitialState above); skip rather than false-fail if a
   -- prior oxConnectControl in this session already succeeded.
   if oxIsControlAuthenticated() then
      oxSkip "pre-auth guard on oxCreateService* needs a " & \
         "session that has not authenticated yet"
   else
      oxCreateService 80, 8080
      put the result into tResult
      oxCheck (tResult begins with "OnionXT:"), \
         "oxCreateService fails closed without an authenticated control connection"

      oxCreateServiceFromSeed testZeroSeed(), 80, 8080
      put the result into tResult
      oxCheck (tResult begins with "OnionXT:"), \
         "oxCreateServiceFromSeed also fails closed without an authenticated control connection"

      -- THE SAME GUARD, REACHED BY THE PUBLISH AND TRANSPORT NAMES. Both were
      -- exempted from the suite coverage ratchet as "live-daemon", and both
      -- reasons were wrong on the code: oxPublishService opens no socket and
      -- starts no process - it validates its arguments, fills sServices, and
      -- calls oxCtlSend, which exits while sControlSocket is empty. What it
      -- needs is an authenticated STATE, not a daemon. oxTransportListen is a
      -- one-line wrapper over oxCreateServiceFromSeed, tested two lines above
      -- under its own name and by nothing under this one.
      oxPublishService 80, 8080
      put the result into tResult
      oxCheck (tResult begins with "OnionXT:"), \
         "oxPublishService fails closed without an authenticated control connection"

      oxTransportListen testZeroSeed(), 80, 8080
      put the result into tResult
      oxCheck (tResult begins with "OnionXT:"), \
         "oxTransportListen fails closed too (it wraps oxCreateServiceFromSeed)"
   end if

   put oxAddressFromPublicKey("short") into tResult
   oxCheck (tResult begins with "OnionXT:"), \
      "oxAddressFromPublicKey rejects a public key that is not 32 bytes"
end testFailClosedArguments

-- ==========================================================================
-- Section 4: an unknown / stale handle is a clean miss, never a crash
-- (CLAUDE.md handles-and-state: "a stale or closed id must be a clean no-op /
-- error, never a crash").
-- ==========================================================================

private command testUnknownHandlesAreCleanMisses
   oxSection "unknown handles are clean misses"
   local tUnknown, tResult
   put 999999 into tUnknown

   -- oxStreamState / oxServiceAddress / oxServiceIsReady are functions (parens);
   -- oxSetStreamCallback / oxWrite are commands (statement + `the result`).
   oxCheck (oxStreamState(tUnknown) is "unknown"), "an unknown stream handle reports state unknown"
   oxCheck (oxServiceAddress(tUnknown) is empty), "an unknown service handle has no address"
   oxCheck (not oxServiceIsReady(tUnknown)), "an unknown service handle is not ready"

   oxSetStreamCallback tUnknown, "someHandler"
   put the result into tResult
   oxCheck (tResult begins with "OnionXT:"), "oxSetStreamCallback on an unknown handle fails closed"

   oxWrite tUnknown, "x"
   put the result into tResult
   oxCheck (tResult begins with "OnionXT:"), "oxWrite to an unknown/unconnected stream fails closed"

   -- THE EMBEDDABLE SOCKET SPLIT (2026-08-24). oxSocketError / oxSocketClosed
   -- / oxSocketTimeout carry what the three engine socket messages used to do
   -- inline, and answer one question: was that socket MINE, and did I handle
   -- it? An embedding app calls them where it would otherwise `pass`, so
   -- "false for a socket that is not ours" is not a detail - it IS the
   -- contract that keeps a co-embedded library's events flowing. A wrong
   -- answer here is a SILENT HANG in the app, never an error, so it is pinned
   -- offline where it costs nothing. (The true legs need a live stream and
   -- ride the live-Tor pass with everything else in this file's Mode A.)
   oxCheck (oxSocketError(tUnknown, "boom") is false), \
         "oxSocketError disowns a socket that is not ours"
   oxCheck (oxSocketClosed(tUnknown) is false), \
         "oxSocketClosed disowns a socket that is not ours"
   oxCheck (oxSocketTimeout(tUnknown) is false), \
         "oxSocketTimeout disowns a socket that is not ours"

   -- The transport names reach the two guards above and nothing else: they are
   -- one-line wrappers (oxTransportSend -> oxWrite, oxTransportRecv ->
   -- oxSetStreamCallback). Both were exempted from the coverage ratchet as
   -- "live-daemon: writes to / reads from a live Tor stream", which is what the
   -- WRAPPED handler does with a real stream - not what the wrapper needs to be
   -- exercised. A stale handle stops at the same state guard under either name.
   oxTransportSend tUnknown, "x"
   put the result into tResult
   oxCheck (tResult begins with "OnionXT:"), \
      "oxTransportSend on an unknown stream fails closed (it wraps oxWrite)"

   oxTransportRecv tUnknown, "someHandler"
   put the result into tResult
   oxCheck (tResult begins with "OnionXT:"), \
      "oxTransportRecv on an unknown stream fails closed (it wraps oxSetStreamCallback)"
end testUnknownHandlesAreCleanMisses

-- ==========================================================================
-- Section 5: idempotent teardown. Every close/remove/disconnect is safe to
-- call twice, and safe to call on something that was never opened.
-- ==========================================================================

private command testIdempotentTeardown
   oxSection "idempotent teardown (duplicate close is a no-op)"
   local tOk
   put true into tOk
   try
      oxCloseStream 999999
      oxCloseStream 999999
      oxRemoveService 999999
      oxRemoveService 999999
      oxDisconnectControl
      oxDisconnectControl
      oxShutdown
      oxShutdown
   catch tError
      put false into tOk
   end try
   oxCheck tOk, "double close / remove / disconnect / shutdown never throws"
   oxCheck (not oxIsControlAuthenticated()), "control is disconnected after teardown"

   -- oxStopTor WHILE UNAUTHENTICATED IS THE SAME IDEMPOTENT DISCONNECT
   -- (2026-09-24). It was a coverage exemption ("live-daemon: stops a real tor
   -- process"), which is its AUTHENTICATED leg: that one sends SIGNAL SHUTDOWN
   -- down the control connection, and a harness that reached it inside the
   -- running demo would shut down the user's own tor. So the call sits HERE,
   -- after the teardown above has already disconnected control, and it is
   -- guarded anyway: nothing can authenticate between those lines (no message
   -- is delivered mid-handler), but a guard costs one line and a future edit
   -- that moves this check above the teardown must meet a skip, not a
   -- shutdown. One item either way, so the core's floor arithmetic is fixed.
   if oxIsControlAuthenticated() then
      oxSkip "oxStopTor is only called unauthenticated here; this session " & \
         "is authenticated, and the authenticated leg shuts tor down"
   else
      put true into tOk
      try
         oxStopTor
         oxStopTor
      catch tError
         put false into tOk
      end try
      oxCheck (tOk and not oxIsControlAuthenticated()), \
         "oxStopTor while unauthenticated is the idempotent disconnect (twice, no throw)"
   end if
end testIdempotentTeardown

-- ==========================================================================
-- Section 6: the v3 address <-> public key mapping, cross-checked against two
-- REAL, published onion addresses (the same vectors tools/onion-kat.py pins).
-- No crypto here except the optional SHA3-256 checksum re-encode, which is
-- skipped (not failed) when SodiumXT does not provide it.
-- ==========================================================================

private command testAddressRoundTrip
   oxSection "v3 address <-> public key (docs/04), against real onions"
   testOneKnownAddress kTestAddrTorProject, "torproject.org's onion"
   testOneKnownAddress kTestAddrDuckDuckGo, "DuckDuckGo's onion"
end testAddressRoundTrip

private command testOneKnownAddress pAddress, pLabel
   local tPub, tInfo
   put oxPublicKeyFromAddress(pAddress) into tPub
   oxCheck (the number of bytes of tPub is 32), \
      pLabel & ": oxPublicKeyFromAddress returns a 32-byte public key"
   oxCheck oxIsValidAddress(pAddress), pLabel & ": oxIsValidAddress accepts it"

   put oxTransportInfo() into tInfo
   if tInfo["offlineAddress"] is true then
      oxCheck (oxAddressFromPublicKey(tPub) is pAddress), \
         pLabel & ": oxAddressFromPublicKey re-encodes the exact same address"
   else
      oxSkip pLabel & " re-encode needs SodiumXT sxSha3_256, docs/08"
   end if
end testOneKnownAddress

-- ==========================================================================
-- Section 7: structural negative paths. A malformed address must not crash
-- and must be rejected, never silently accepted (CLAUDE.md rule 4).
-- ==========================================================================

private command testAddressNegativePaths
   oxSection "address negative paths"
   oxCheck (not oxIsValidAddress("tooshort.onion")), "a too-short address is rejected"
   oxCheck (not oxIsValidAddress("not a valid onion address at all")), "garbage input is rejected"
   oxCheck (oxPublicKeyFromAddress("short.onion") is empty), \
      "a malformed address yields an empty key, not a crash"

   -- Flip the first character of a known-good address (to something else in
   -- the base32 alphabet); it must no longer validate, either structurally (if
   -- the flip breaks the version byte) or by checksum when SHA3-256 is
   -- available.
   local tTampered, tInfo
   put kTestAddrTorProject into tTampered
   if char 1 of tTampered is "2" then
      put "3" into char 1 of tTampered
   else
      put "2" into char 1 of tTampered
   end if
   put oxTransportInfo() into tInfo
   if tInfo["offlineAddress"] is true then
      oxCheck (not oxIsValidAddress(tTampered)), "a tampered address fails checksum validation"
   else
      oxSkip "tamper-detection needs SodiumXT sxSha3_256, docs/08"
   end if
end testAddressNegativePaths

-- ==========================================================================
-- Section 8: the two SodiumXT ABI-6 primitives OnionXT composes, against the
-- known-answer vectors pinned in tools/onion-kat.py. Gated on availability
-- (oxTransportInfo): skipped, not failed, when SodiumXT (ABI >= 6) is not loaded.
-- These call the sx* public handlers directly, confirming the deterministic-onion
-- (gap #1) and SAFECOOKIE (gap #3) compositions produce the right bytes.
-- ==========================================================================

private command testSodiumComposition
   oxSection "SodiumXT ABI-6 composition (docs/08 gaps #1, #3)"
   local tInfo
   put oxTransportInfo() into tInfo

   -- Gap #1 (SHIPPED): sxSignSeedToExpandedKey(seed = 0x42 x 32), 64-byte result.
   if tInfo["deterministicOnion"] is true then
      local tExpanded, tExpectExp
      put "90e7595fc89e52fdfddce9c6a43d74dbf6047025ee0462d2d172e8b6a2841d6ee" & \
          "da66ce2983f7ff7e47c49615220e78c25c775a040957316b7bafd5985450f90" into tExpectExp
      put sxSignSeedToExpandedKey(testRepeatByte(66, 32)) into tExpanded
      -- hex against hex compares as TEXT, a letter on each side (suite engine
      -- note 2.11: bare `is` reads two number-like texts as numbers)
      oxCheck (("h" & testHex(tExpanded)) is ("h" & tExpectExp)), \
         "sxSignSeedToExpandedKey(seed 0x42 x 32) matches the pinned expanded-key vector"
   else
      oxSkip "sxSignSeedToExpandedKey needs SodiumXT ABI >= 6"
   end if

   -- Gap #3 (SHIPPED): sxHmacSha256("Jefe","what do ya want for nothing?") RFC 4231 TC2.
   if tInfo["safeCookieAuth"] is true then
      local tMac, tExpectMac
      put "5bdcc146bf60754e6a042426089575c75a003f089d2739839dec58b964ec3843" into tExpectMac
      put sxHmacSha256(textEncode("Jefe", "UTF-8"), textEncode("what do ya want for nothing?", "UTF-8")) into tMac
      oxCheck (("h" & testHex(tMac)) is ("h" & tExpectMac)), \
         "sxHmacSha256 (RFC 4231 Test Case 2) matches the pinned HMAC vector"
   else
      oxSkip "sxHmacSha256 needs SodiumXT ABI >= 6"
   end if
end testSodiumComposition

-- ==========================================================================
-- Section 9: the configuration setters.
--
-- WHAT THIS PROVES, AND WHAT IT DOES NOT. Each of these is a one-line
-- assignment into a script local, and every reader of those locals
-- (effectiveSocksPort, effectiveControlPort, the AUTHENTICATE path, oxDispatch)
-- is private and needs a live daemon to reach. So this section cannot show that
-- a set port is the port Tor is dialled on - that is a live-Tor claim and it
-- stays one.
--
-- What it CAN show, offline, is the part that actually breaks: that the handler
-- is there under the name the docs give, that it accepts its argument without
-- throwing, that setting configuration does not disturb the connection state
-- machine, and that empty restores the built-in default. Before this section
-- existed, a setter could have been renamed or deleted and every gate in the
-- repo would still have been green.
--
-- The restore at the end is not tidiness. Control state is a script-local
-- singleton shared by the whole message path (see section 2), so a harness that
-- left sSocksPort pointing at a junk port would break the NEXT thing this
-- session did - including the live-Tor pass this file is meant to precede.
-- ==========================================================================

private command testConfigurationSetters
   oxSection "configuration setters (offline: callable and inert)"
   local tWasReady, tWasAuthed, tProgress
   put oxIsReady() into tWasReady
   put oxIsControlAuthenticated() into tWasAuthed
   put oxBootstrapProgress() into tProgress

   -- Loopback-locked by design: the PORT is settable, the host never is.
   oxSetSocksPort 19050
   oxSetControlPort 19051
   oxCheck true, "oxSetSocksPort and oxSetControlPort accept a port"
   oxSetControlPassword "not-a-real-password"
   oxCheck true, "oxSetControlPassword accepts a password"
   oxSetStatusCallback "onStatus"
   oxSetPeerCallback "onPeer"
   oxCheck true, "the status and peer callback names are settable"
   oxSetCallbackOwner the long id of me
   oxCheck true, "oxSetCallbackOwner accepts an object long id"

   -- Configuration must not touch the connection state machine. If any of
   -- these moved, a setter is writing over more than its own local.
   oxCheck (oxIsReady() is tWasReady), "setting configuration does not change oxIsReady"
   oxCheck (oxIsControlAuthenticated() is tWasAuthed), \
      "setting configuration does not authenticate anything"
   oxCheck (oxBootstrapProgress() is tProgress), \
      "setting configuration does not move bootstrap progress"

   -- Idempotent, like every other entry point here.
   oxSetSocksPort 19050
   oxCheck (oxIsReady() is tWasReady), "setting the same port twice is harmless"

   -- Hand the session back. Empty restores the documented default for the two
   -- ports and the password, so those simply clear.
   oxSetSocksPort empty
   oxSetControlPort empty
   oxSetControlPassword empty
   oxCheck (oxIsReady() is tWasReady), "clearing the ports and password is harmless too"

   -- The three DISPATCH setters do not clear, and the reason is a real bug this
   -- section would otherwise have introduced. tools/sync-demo-embeds.py bundles
   -- this file into examples/onionxt-demo.livecodescript, where the
   -- About tab runs oxSelfTest inside the running demo - and that demo sets its
   -- callback owner and status handler ONCE, in preOpenStack. Clearing them here
   -- would leave a demo that had already opened with no status dispatch at all,
   -- silently, until it was reopened: a test that breaks the app it is bundled
   -- into. So restore the exact configuration the demo establishes - owner is
   -- this stack, status is onStatus, and NO peer callback, because oxhServe
   -- installs oxhPeer itself when it publishes and a stale "onPeer" here would
   -- shadow it until then.
   oxSetCallbackOwner the long id of me
   oxSetStatusCallback "onStatus"
   oxSetPeerCallback empty
   oxCheck (oxIsReady() is tWasReady), "restoring the dispatch configuration is harmless too"
end testConfigurationSetters

-- ==========================================================================
-- Section 10: the inbound loopback guard - the socket-id parse plus the
-- accept/refuse verdict oxPeerAccepted makes on it.
--
-- WHY THIS IS WORTH A SECTION even though it is two private helpers: it is the
-- only security DECISION in this library that runs on attacker-reachable input.
-- `accept connections on port` takes no bind address (oxStartService says so),
-- so the listener Tor forwards to may also be reachable from the network, and
-- oxHostIsLoopback is what stands between a routable peer and the stream tables.
-- Until 2026-08-17 the parse in front of it took item 1 with the itemDelimiter
-- set to colon, which on an IPv6-shaped id yields an EMPTY host - and the guard
-- accepted empty. "::ffff:203.0.113.9:1234" therefore came in as loopback: a
-- fail-open on the one guard that must fail closed. Nothing on-engine would have
-- shown it (an accepted connection looks the same either way), and no gate in
-- the repo could see it, which is exactly the kind of hole a fixture table is
-- for. The five ids the fix was written against are pinned below, plus a second
-- 127.0.0.0/8 address, the IPv4-mapped loopback that must still be let IN, and
-- the unparseable id that must now be refused.
--
-- HOW IT REACHES A PRIVATE HANDLER. oxHostOfSocket / oxHostIsLoopback are
-- private to src/onionxt.livecodescript, so they resolve only where this harness
-- and that library share one script - which is how it actually runs on an
-- engine: tools/sync-demo-embeds.py concatenates them into the demo itself
-- (whose About tab runs oxSelfTest), and the suite generator does the same for
-- tests/suite-selftest.livecodescript. Run instead as two library stacks, the
-- call raises a catchable "no such handler" execution error - the same mechanism
-- the sx* probes in section 8 rely on - so probe once and SKIP with a note
-- rather than reporting a phantom failure in a configuration where the check
-- simply cannot see the code. Making them public just to test them would be the
-- worse trade: it would put two internals in the published ABI (docs/05) and in
-- the suite coverage denominator forever.
-- ==========================================================================

-- ==========================================================================
-- The oxh* HTTP layer: 11 public handlers and a dozen private helpers that,
-- until 2026-08-19, no test in this tree named even once. It is PURE COMPUTE -
-- header parsing, framing, escaping, MIME - and it is the layer riptide's anon
-- persona and nocloud's Tor path both serve through, reachable by anyone who
-- has the onion address. That combination is the argument for testing it.
--
-- SAME PRIVATE-HANDLER PROBLEM as the loopback guard above, and the same
-- answer: these helpers are private to onion-httpd.livecodescript, so they
-- resolve only where the harness and that file are ONE script. That is the
-- onionxt DEMO (sync-demo-embeds carries onionxt + onion-httpd + this harness
-- into it). It is deliberately NOT the suite paste, which carries the ox*
-- surface but not the httpd app on top of it - so this section SKIPs there,
-- honestly, rather than reporting a phantom failure.
-- ==========================================================================

private command testHttpdHelpers
   oxSection "oxh* HTTP layer (pure compute: parse, frame, escape, MIME)"
   local tProbe, tError, tCRLF, tReq, tH, tBody

   try
      put oxhTrim("  x  ") into tProbe
   catch tError
      oxSkip "the oxh* helpers are private to onion-httpd.livecodescript; " & \
         "run the onionxt demo, where sync-demo-embeds makes the harness " & \
         "and that layer one script"
      exit testHttpdHelpers
   end try
   oxCheck (tProbe is "x"), "oxhTrim strips surrounding whitespace"

   put numToChar(13) & numToChar(10) into tCRLF

   -- ---- the request line ------------------------------------------------
   put "GET /a/b?x=1&y=2 HTTP/1.1" & tCRLF & "Host: example.onion" & tCRLF into tReq
   put oxhParseHeaders(textEncode(tReq, "UTF-8")) into tH
   oxCheck (tH["__method"] is "GET"), "oxhParseHeaders reads the method"
   oxCheck (tH["__path"] is "/a/b"), "oxhParseHeaders splits the path from the query"
   oxCheck (tH["__query"] is "x=1&y=2"), "oxhParseHeaders keeps the whole query"
   oxCheck (tH["__resource"] is "/a/b?x=1&y=2"), "oxhParseHeaders keeps the raw resource"
   oxCheck (tH["host"] is "example.onion"), "a header name is lowercased and its value trimmed"

   -- ---- THE REGRESSION THIS SECTION EXISTS FOR --------------------------
   -- A client header named __path used to be written into the SAME array the
   -- request line had already populated, so it replaced the parsed path -
   -- which oxhHandle uses to pick a route and to call oxhServeStatic. Fixed
   -- 2026-08-19 by refusing any header name in the "__" namespace, the guard
   -- nocloud's qsHttpParseHead has always carried.
   put "GET /safe HTTP/1.1" & tCRLF & "__path: /../../etc/passwd" & tCRLF & \
       "__method: DELETE" & tCRLF & "__query: evil=1" & tCRLF & \
       "Host: example.onion" & tCRLF into tReq
   put oxhParseHeaders(textEncode(tReq, "UTF-8")) into tH
   oxCheck (tH["__path"] is "/safe"), \
         "a client header named __path CANNOT replace the parsed path"
   oxCheck (tH["__method"] is "GET"), \
         "a client header named __method CANNOT replace the parsed method"
   oxCheck (tH["__query"] is empty), \
         "a client header named __query CANNOT invent a query string"
   oxCheck (tH["host"] is "example.onion"), \
         "refusing the __ namespace does not disturb ordinary headers"

   -- ---- framing ---------------------------------------------------------
   put "GET / HTTP/1.1" & tCRLF & "Host: h" & tCRLF & tCRLF into tReq
   oxCheck (oxhHeaderEnd(textEncode(tReq, "UTF-8")) > 0), \
         "oxhHeaderEnd finds the blank line that ends the head"
   oxCheck (oxhHeaderEnd(textEncode("GET / HTTP/1.1" & tCRLF, "UTF-8")) is 0), \
         "oxhHeaderEnd answers 0 while the head is still incomplete"
   oxCheck (oxhRequestComplete(textEncode(tReq, "UTF-8")) is true), \
         "a bodyless GET is complete once its head is"

   -- a declared Content-Length is not satisfied until the body arrives
   put "POST /x HTTP/1.1" & tCRLF & "Content-Length: 5" & tCRLF & tCRLF into tReq
   oxCheck (oxhRequestComplete(textEncode(tReq, "UTF-8")) is false), \
         "a POST is incomplete while its declared body is missing"
   oxCheck (oxhRequestComplete(textEncode(tReq & "hello", "UTF-8")) is true), \
         "...and complete once the declared bytes are all there"

   -- ---- escaping and encoding -------------------------------------------
   put oxhHtmlEscape("<a href=" & quote & "x" & quote & ">&</a>") into tBody
   oxCheck (tBody contains "&lt;"), "oxhHtmlEscape escapes <"
   oxCheck (tBody contains "&gt;"), "oxhHtmlEscape escapes >"
   oxCheck (tBody contains "&amp;"), "oxhHtmlEscape escapes &"
   oxCheck (not (tBody contains "<a href")), \
         "oxhHtmlEscape leaves no raw markup (the directory listing's whole defence)"

   oxCheck (oxhPathEncode("a b") contains "%20"), "oxhPathEncode encodes a space"
   oxCheck (oxhStripTrailingSlash("/x/y/") is "/x/y"), "oxhStripTrailingSlash trims one slash"
   oxCheck (oxhStripTrailingSlash("/x/y") is "/x/y"), "...and leaves a bare path alone"

   -- ---- MIME and status reasons -----------------------------------------
   oxCheck (oxhMimeType("/a/b.html") contains "text/html"), "oxhMimeType maps .html"
   oxCheck (oxhMimeType("/a/b.png") contains "image/png"), "oxhMimeType maps .png"
   oxCheck (oxhMimeType("/a/b.unknownext") is not empty), \
         "oxhMimeType falls back rather than answering empty"
   oxCheck (oxhReason(200) is not empty), "oxhReason names 200"
   oxCheck (oxhReason(404) is not empty), "oxhReason names 404"
end testHttpdHelpers

private command testLoopbackGuard
   oxSection "inbound loopback guard (socket id parse + verdict)"
   local tProbe, tError
   try
      put oxHostOfSocket("127.0.0.1:9050") into tProbe
   catch tError
      oxSkip "oxHostOfSocket / oxHostIsLoopback are private to " & \
         "onionxt.livecodescript; run the demo standalone or the suite paste, where " & \
         "the harness and the library are one script"
      exit testLoopbackGuard
   end try

   -- The shape we mint ourselves, and a second address from 127.0.0.0/8. The
   -- old parse handled both correctly; they are here so the rewrite cannot fix
   -- IPv6 by breaking IPv4.
   testOneSocketID "127.0.0.1:9050|oxs3", "127.0.0.1", true, "dialed SOCKS id with a |name suffix"
   testOneSocketID "127.9.9.9:1024", "127.9.9.9", true, "another 127.0.0.0/8 address"
   testOneSocketID "192.0.2.5:1234", "192.0.2.5", false, "routable IPv4 peer (TEST-NET-1) is refused"

   -- The one the old parse got wrong in the HARMLESS direction: item 1 was "[",
   -- so a genuine loopback peer was refused.
   testOneSocketID "[::1]:54321|3", "::1", true, "bracketed IPv6 loopback with a |name suffix"

   -- And the three whose item 1 was EMPTY, which the guard accepted. Two of them
   -- got the right answer with no reasoning behind it; the third is the fail-open
   -- itself, a routable address let in as loopback.
   testOneSocketID "::1:54321", "::1", true, "bare IPv6 loopback"
   testOneSocketID "::ffff:127.0.0.1:1234", "::ffff:127.0.0.1", true, \
      "IPv4-mapped loopback is still let in"
   testOneSocketID "::ffff:203.0.113.9:1234", "::ffff:203.0.113.9", false, \
      "IPv4-mapped ROUTABLE peer (TEST-NET-3) is refused"

   -- The new default. An id whose shape we do not understand parses to no host,
   -- and no host is a REFUSAL now; oxPeerAccepted prints the raw id beside it so
   -- an unknown spelling announces itself instead of being waved through.
   testOneSocketID ":54321", empty, false, "an id with no host parses empty and is refused"
   oxCheck (not oxHostIsLoopback(empty)), "the guard refuses an empty host (it used to accept one)"
   oxCheck oxHostIsLoopback("localhost"), "the name localhost is still loopback"
end testLoopbackGuard

private command testOneSocketID pSocketID, pExpectHost, pExpectLoopback, pLabel
   -- Both halves are asserted separately on purpose: a parse that returns the
   -- right verdict for the wrong reason is the bug this section exists to catch
   -- (empty-host-means-loopback gave the RIGHT answer for "::1:54321" and the
   -- wrong one for "::ffff:203.0.113.9:1234", from the identical parse result).
   local tHost
   put oxHostOfSocket(pSocketID) into tHost
   oxCheck (tHost is pExpectHost), \
      pLabel & ": [" & pSocketID & "] parses to host [" & pExpectHost & "]"
   oxCheck (oxHostIsLoopback(tHost) is pExpectLoopback), \
      pLabel & ": loopback verdict is " & pExpectLoopback
end testOneSocketID

-- ==========================================================================
-- Section 12: the two SOCKS handshake timeouts say which one fired
-- (2026-09-24).
--
-- A dialed stream can time out two ways: OnionXT's own watchdog
-- (oxStreamDeadline, kOxHandshakeTimeout after oxDial) or the engine's
-- socketTimeout message (oxSocketTimeout). Both used to report the identical
-- "SOCKS handshake timed out", so the one real stall on record (the
-- 2026-09-02 coin-wallet log) cannot say which path caught it, and engine
-- note 6.1 stays DOCUMENTED for want of that observation. Both now build their
-- reason through oxSocksTimeoutReason, which names the path and the stage.
--
-- Neither path is reachable offline - each needs a stream whose socket only
-- oxDial's `open socket` creates - so this pins the REASON, which is where the
-- distinction lives: different for the two paths, the old prefix kept for any
-- log search that matched it, the stage named. oxSocksTimeoutReason is private
-- to onionxt.livecodescript, so it resolves only where the harness and the
-- library are one script (the demo and the suite paste), exactly like section
-- 10's probe; elsewhere this is one counted skip.
-- ==========================================================================

private command testSocksTimeoutReasons
   oxSection "SOCKS handshake timeouts: two paths, two reasons"
   local tDeadline, tEngine, tError
   try
      put oxSocksTimeoutReason("deadline", "replyhead") into tDeadline
      put oxSocksTimeoutReason("socketTimeout", "replyhead") into tEngine
   catch tError
      oxSkip "oxSocksTimeoutReason is private to onionxt.livecodescript; " & \
         "run the demo standalone or the suite paste, where the harness and " & \
         "the library are one script"
      exit testSocksTimeoutReasons
   end try
   oxCheck (tDeadline is not tEngine), \
      "the watchdog and socketTimeout reasons differ: [" & tDeadline & "] vs [" & tEngine & "]"
   oxCheck ((tDeadline begins with "SOCKS handshake timed out") and \
         (tEngine begins with "SOCKS handshake timed out")), \
      "both keep the old SOCKS handshake timed out prefix"
   oxCheck ((tDeadline contains "replyhead") and (tEngine contains "replyhead")), \
      "both name the stage the stream stalled in"
end testSocksTimeoutReasons

-- ==========================================================================
-- Small local helpers (test glue only).
-- ==========================================================================

private function testHex pData
   -- binaryDecode is a function that fills its output var; `get` discards the count.
   local tHex
   get binaryDecode("H*", pData, tHex)
   return tHex
end testHex

private function testRepeatByte pByteVal, pCount
   local tOut, tI
   put empty into tOut
   repeat with tI = 1 to pCount
      put numToByte(pByteVal) after tOut
   end repeat
   return tOut
end testRepeatByte

private function testZeroSeed
   return testRepeatByte(0, 32)
end testZeroSeed

-- <<< END EMBEDDED LIBRARIES <<<

constant kWinWidth = 820
constant kWinHeight = 560
constant kMargin = 24
constant kContentRight = 796      -- kWinWidth - kMargin
constant kDemoDefaultSocksPort = 9050
constant kDemoDefaultControlPort = 9051
constant kDemoDefaultDialHost = "duckduckgogg42xjoc72x3sjasowoarfbgcmvfimaftt6twagswzczad.onion"
constant kDemoDefaultDialPort = 80
constant kDemoKnownAddress = "2gzyxa5ihm7nsggfxnu52rck2vv4rvmdlkiu3zzui5du4xyclen53wid.onion"
-- A SINGLE font name: LiveCode's textFont reads a comma as "fontname,language"
-- (a Unicode language tag), NOT a CSS-style fallback list, so a list would be
-- misparsed. The kit's uiMonoFont owns the mono face now (one per-platform
-- name, honoring the same lesson); this constant stays as the lesson's record.
constant kMono = "Courier"
constant kDemoTabs = "stat,dial,svc,addr,about"
-- Bump when the generated UI changes so a saved stack rebuilds its controls.
constant kOdUiVersion = "onionxt-kit2-1"

-- ==========================================================================
-- Script-local state. The demo tracks just enough state to drive the status bar
-- and the button enable/disable logic; the authoritative state lives in OnionXT.
-- ==========================================================================

local sTab                  -- the currently visible tab key
local sTabControls          -- array: tab key -> comma list of that tab's control names
local sConnState            -- control-connection state, mirrored from onStatus
local sBootPct              -- last bootstrap percent seen (0..100)
local sDialStream           -- the Dial tab's stream handle, or empty
local sDialOpen             -- true once the dial stream's "open" event arrived
local sSvcHandle            -- the Service tab's published service handle, or empty
local sSvcMode              -- "page" (serve the editor HTML) or "folder" (share a folder)
local sSvcReady             -- true once HS_DESC UPLOADED arrived (gates the watchdog)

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

on preOpenStack
   -- Size the window (explicit sets so tools/check-stack-size.py can read
   -- the constants), then build the whole UI in script (no IDE design
   -- work). Point OnionXT's callbacks at this stack's script.
   set the width of this stack to kWinWidth
   set the height of this stack to kWinHeight
   set the backgroundColor of this stack to demoColor("bg")
   -- The wiring is guarded so a MISSING library still yields a built stack
   -- whose status line says what to load (the Status tab's probe paints
   -- it); unguarded, the throw here killed preOpenStack before any control
   -- existed.
   try
      oxSetCallbackOwner the long id of me
      oxSetStatusCallback "onStatus"
      -- The Service tab hosts via onion-httpd; oxhServe sets OnionXT's peer callback
      -- to oxhPeer when it publishes, so the demo does not set one here. oxhInit tells
      -- onion-httpd this stack's script holds the route handlers (demoServePage).
      oxhInit the long id of me
   catch tErr
      -- reported in red by the Status tab's guarded probe during the build
   end try
   put "stat" into sTab
   put "disconnected" into sConnState
   put 0 into sBootPct
   -- THE REBUILD FIX: every factory used to do a BARE create, so reopening
   -- a saved stack duplicated every control. The factories are
   -- create-if-missing now, and the build re-runs on EVERY open - it must,
   -- because demoRegisterTab re-records sTabControls, which is a script
   -- local and does not survive a stack reload. The version guard decides
   -- only whether the CLEAR pass runs first, deleting every stale
   -- generated control before a changed script rebuilds.
   if the uOdUiVersion of this stack is not kOdUiVersion then
      demoClearGeneratedUI
   end if
   lock screen
   demoBuildChrome
   demoBuildStatusTab
   demoBuildDialTab
   demoBuildServiceTab
   demoBuildAddressTab
   demoBuildAboutTab
   -- LAST: the check reads the state the handlers above establish.
   demoScRun
   set the uOdUiVersion of this stack to kOdUiVersion
   unlock screen
   demoShowTab "stat"
   demoUpdateStatusBar
   demoUpdateButtons
   pass preOpenStack
end preOpenStack

-- The rebuild's clear pass: every generated control's short name carries a
-- ":" (the "prefix:role" / "chrome:" / "tabbtn:" schemes), while the kit's
-- own chrome (uiTitle, uiStatus, uiBand) has none - so the colon IS the
-- ownership tag, and the kit controls survive to be restyled in place.
private command demoClearGeneratedUI
   local tI
   lock screen
   repeat with tI = the number of fields of this card down to 1
      if the short name of field tI of this card contains ":" then
         delete field tI of this card
      end if
   end repeat
   repeat with tI = the number of buttons of this card down to 1
      if the short name of button tI of this card contains ":" then
         delete button tI of this card
      end if
   end repeat
   repeat with tI = the number of graphics of this card down to 1
      if the short name of graphic tI of this card contains ":" then
         delete graphic tI of this card
      end if
   end repeat
   unlock screen
end demoClearGeneratedUI

-- ==========================================================================
-- Palette: one function, literal RGB triples, so every control is consistent.
-- ==========================================================================

private function demoColor pName
   -- Multi-line block form (the return on its own line), matching the library's
   -- own chained-if idiom; the single-line "then return" chain confuses the
   -- static gate and is less certain on-engine. Every name now maps onto the
   -- kit's tokens, so the whole stack recolors from the ONE carried palette.
   if pName is "header" then
      return kUiAccent
   else if pName is "headerText" then
      return kUiAccentText
   else if pName is "bg" then
      return kUiBg
   else if pName is "panel" then
      return kUiCard
   else if pName is "border" then
      return kUiCardLine
   else if pName is "accent" then
      return kUiAccent
   else if pName is "tabIdle" then
      return kUiCardLine
   else if pName is "statusbar" then
      return kUiInk
   else if pName is "statusText" then
      return kUiCardLine
   else if pName is "text" then
      return kUiInk
   else if pName is "muted" then
      return kUiMuted
   else if pName is "ok" then
      return kUiOk
   else if pName is "warn" then
      return kUiWarn
   else if pName is "fail" then
      return kUiBad
   end if
   return "0,0,0"
end demoColor

-- ==========================================================================
-- Control factory: thin restyled wrappers over the kit builders. Each keeps
-- only the semantics the kit lacks (the title/hint/value/log/editor variants,
-- the demoColor names); creation, IDEMPOTENCE (create-if-missing - the fix
-- for the reopen-duplicates defect), and the base look all come from the
-- carried block above.
-- ==========================================================================

private command demoMakeRect pName, pRect, pColorName
   uiGfx pName, pRect
   set the style of graphic pName to "rectangle"
   set the filled of graphic pName to true
   set the lineSize of graphic pName to 0
   set the backgroundColor of graphic pName to demoColor(pColorName)
end demoMakeRect

private command demoMakeLabel pName, pRect, pText
   -- A muted caption at a fixed rect; no border, transparent over the bg.
   uiLabel pName, pText, pRect, 12
   set the foregroundColor of field pName to demoColor("muted")
end demoMakeLabel

private command demoMakeTitle pName, pRect, pText
   -- A bold section title, fit to its measured text height (kit-style).
   uiWrap pName, pText, pRect, 13
   set the textStyle of field pName to "bold"
   set the foregroundColor of field pName to demoColor("text")
end demoMakeTitle

private command demoMakeHint pName, pRect, pText
   -- A muted, wrapping, multi-line caption (torrc reference, blurb, etc.).
   uiCap pName, pText, pRect
end demoMakeHint

private command demoMakeInput pName, pRect, pDefaultText, pMono
   -- pMono is ABSORBED: kit inputs are always mono (ports, hosts and onion
   -- addresses are what this demo edits); the parameter stays so the call
   -- sites survive unchanged.
   uiInput pName, pRect
   put pDefaultText into field pName
end demoMakeInput

private command demoMakeValue pName, pRect
   -- A locked, monospace, single-line display of one value (address, pubkey).
   uiInput pName, pRect
   set the lockText of field pName to true
   set the traversalOn of field pName to false
   set the dontWrap of field pName to true
   put empty into field pName
end demoMakeValue

private command demoMakeLog pName, pRect
   -- A locked, monospace, scrolling, append-only log / output box.
   uiArea pName, pRect
   put empty into field pName
end demoMakeLog

private command demoMakeEditor pName, pRect
   -- An EDITABLE, monospace, wrapping, scrolling multi-line input (the page HTML).
   uiArea pName, pRect
   set the lockText of field pName to false
   set the traversalOn of field pName to true
end demoMakeEditor

private command demoMakeButton pName, pRect, pLabel
   uiButton pName, pLabel, pRect
   -- rectangle style so the tab strip's script-set colors actually paint
   set the style of button pName to "rectangle"
end demoMakeButton

-- ==========================================================================
-- Chrome: header bar, tab strip, and the persistent bottom status bar.
-- ==========================================================================

private command demoBuildChrome
   local tNames, tI, tKey, tX, tSaved
   -- The band, title, ground and top status line are the kit's; the tab
   -- strip and the persistent bottom status bar stay adopter-owned chrome
   -- (the kit has no second, always-visible bar, and every tab relies on
   -- this one for the live tor connection state).
   uiChrome "OnionXT - Tor from xTalk", kWinWidth, kWinHeight

   put "Status,Dial,Service,Address,About" into tNames
   put 24 into tX
   put the itemDelimiter into tSaved
   set the itemDelimiter to comma
   repeat with tI = 1 to the number of items of kDemoTabs
      put item tI of kDemoTabs into tKey
      demoMakeButton "tabbtn:" & tKey, tX & ",54," & (tX + 112) & ",84", item tI of tNames
      add 118 to tX
   end repeat
   set the itemDelimiter to tSaved

   -- The bottom status bar is chrome (never in a tab list), so it stays visible
   -- on every tab and gives constant feedback about the tor connection. The
   -- label rides transparently on the dark statusrect graphic.
   demoMakeRect "chrome:statusrect", "0," & (kWinHeight - 44) & "," & kWinWidth & "," & kWinHeight, "statusbar"
   demoMakeLabel "chrome:statusbar", "24," & (kWinHeight - 34) & ",796," & (kWinHeight - 10), ""
   set the foregroundColor of field "chrome:statusbar" to demoColor("statusText")

   demoRestyleTabs
end demoBuildChrome

private command demoShowTab pKey
   -- Show the chosen tab's controls, hide every other tab's, by name (no groups).
   local tI, tCandidate, tSaved, tJ, tCtrl
   put the itemDelimiter into tSaved
   set the itemDelimiter to comma
   repeat with tI = 1 to the number of items of kDemoTabs
      put item tI of kDemoTabs into tCandidate
      repeat with tJ = 1 to the number of items of sTabControls[tCandidate]
         put item tJ of sTabControls[tCandidate] into tCtrl
         set the visible of control tCtrl to (tCandidate is pKey)
      end repeat
   end repeat
   set the itemDelimiter to tSaved
   put pKey into sTab
   demoRestyleTabs
end demoShowTab

private command demoRestyleTabs
   local tI, tKey, tSaved
   put the itemDelimiter into tSaved
   set the itemDelimiter to comma
   repeat with tI = 1 to the number of items of kDemoTabs
      put item tI of kDemoTabs into tKey
      if tKey is sTab then
         set the backgroundColor of button ("tabbtn:" & tKey) to demoColor("accent")
         set the foregroundColor of button ("tabbtn:" & tKey) to "255,255,255"
      else
         set the backgroundColor of button ("tabbtn:" & tKey) to demoColor("tabIdle")
         set the foregroundColor of button ("tabbtn:" & tKey) to demoColor("text")
      end if
   end repeat
   set the itemDelimiter to tSaved
end demoRestyleTabs

-- ==========================================================================
-- The status bar and button-enable logic: the flow's feedback, updated from the
-- callbacks so the UI always reflects the real connection state.
-- ==========================================================================

private command demoUpdateStatusBar
   local tState, tColor
   put sConnState into tState
   if tState is empty then
      put "disconnected" into tState
   end if
   if tState is "authenticated" then
      put "ok" into tColor
   else if tState is "failed" then
      put "fail" into tColor
   else
      put "statusText" into tColor
   end if
   put "Tor control: " & tState & "     Bootstrap: " & sBootPct & "%" into field "chrome:statusbar"
   set the foregroundColor of field "chrome:statusbar" to demoColor(tColor)
end demoUpdateStatusBar

private command demoUpdateButtons
   -- Enable each action only when it is currently valid, so a disabled button
   -- (which cannot be clicked) tells the user what to do next.
   local tConnected, tAuthed
   put (sConnState is not "disconnected" and sConnState is not "failed" and sConnState is not empty) into tConnected
   -- Guarded (fleet audit): this runs at the end of the build too, and with
   -- the library missing the probe call would be the next throw after the
   -- guarded ones - a missing library just reads as "not authenticated".
   put false into tAuthed
   try
      put oxIsControlAuthenticated() into tAuthed
   catch tErr
      put false into tAuthed
   end try
   set the enabled of button "stat:connect" to (not tConnected)
   set the enabled of button "stat:disconnect" to tConnected
   set the enabled of button "svc:page" to tAuthed
   set the enabled of button "svc:folder" to tAuthed
   set the enabled of button "svc:remove" to (sSvcHandle is not empty)
   set the enabled of button "dial:send" to (sDialOpen is true)
end demoUpdateButtons

private command demoSetStatus pField, pText, pColorName
   set the foregroundColor of field pField to demoColor(pColorName)
   put pText into field pField
end demoSetStatus

private function demoConnectHint pMsg
   -- A raw socket-connect failure is cryptic (Windows reports WSAECONNREFUSED as
   -- "Error 10061"; other platforms say "connection refused"). All of them mean
   -- the same thing: nothing is listening on that port. Add one actionable line
   -- pointing at the always-visible torrc reference so the demo guides the fix.
   if "10061" is in pMsg or "refused" is in pMsg or "connection" is in pMsg then
      return pMsg & return & \
         "Connection refused: no tor daemon on that port. Start tor and enable the control port (torrc reference below); Tor Browser uses 9151."
   end if
   return pMsg
end demoConnectHint

private function demoListenHint pMsg
   -- A failed local listen is cryptic too. Error 10013 (Windows WSAEACCES) on a
   -- listen almost always means the local port is RESERVED or blocked by the OS
   -- (Hyper-V / WSL2 / Docker reserve whole port ranges), NOT that another app has
   -- it (that is 10048). Either way, the fix is a different local port.
   if "10013" is in pMsg or "cannot listen" is in pMsg or "10048" is in pMsg then
      return pMsg & return & \
         "The local port is reserved or blocked by the OS (common on Windows with Hyper-V/WSL/Docker). Change 'Local port' to another value (e.g. 8090) and Publish again; leave Virtual port at 80."
   end if
   return pMsg
end demoListenHint

private command demoAppendLog pField, pText
   -- Append a line and scroll to the bottom (formattedHeight is the full content
   -- height; setting scroll past the max clamps to the bottom).
   put pText & return after field pField
   set the scroll of field pField to the formattedHeight of field pField
end demoAppendLog

-- ==========================================================================
-- Tab: Status. Connects the ONE shared control connection every other tab relies
-- on (docs/03, 07). The bottom status bar shows live bootstrap / control state.
-- ==========================================================================

private command demoBuildStatusTab
   local tVer
   demoMakeTitle "stat:title", "24,100,796,124", "1. Connect to the tor control port"
   demoMakeHint "stat:hint", "24,128,796,150", \
      "Start here. Publishing an onion service and reading bootstrap progress need this connection."
   demoMakeLabel "stat:socksLbl", "24,166,124,188", "SOCKS port:"
   demoMakeInput "stat:socks", "128,163,220,189", kDemoDefaultSocksPort, ""
   demoMakeLabel "stat:ctlLbl", "240,166,344,188", "Control port:"
   demoMakeInput "stat:ctl", "348,163,440,189", kDemoDefaultControlPort, ""
   demoMakeButton "stat:connect", "468,161,588,191", "Connect"
   demoMakeButton "stat:disconnect", "596,161,716,191", "Disconnect"
   demoMakeLabel "stat:detail", "24,206,796,262", "not connected"
   -- The version line doubles as the LIBRARY PROBE, reporting through the
   -- kit status line: a stack opened without its libraries says so in red
   -- at the top instead of dying mid-build on this call (fleet audit).
   try
      put "version: " & oxVersion() into tVer
      uiStatus "OnionXT loaded (" & oxVersion() & "). Connect on the Status tab.", "ok"
   catch tErr
      put "version: (not loaded)" into tVer
      uiStatus "OnionXT missing. It is EMBEDDED in this demo, so this means the" \
            && "embedded copy is damaged - re-paste the whole file, or run" \
            && "tools/sync-demo-embeds.py.", "bad"
   end try
   demoMakeLabel "stat:version", "24,268,796,290", tVer
   demoMakeHint "stat:torrc", "24,300,796,408", \
      "Needs a tor daemon reachable on loopback. Reference torrc:" & return & \
      "    SocksPort 9050" & return & "    ControlPort 9051" & return & \
      "    CookieAuthentication 1" & return & \
      "(Tor Browser uses SOCKS 9150, control 9151, and needs the control port enabled.)"

   demoRegisterTab "stat", \
      "title,hint,socksLbl,socks,ctlLbl,ctl,connect,disconnect,detail,version,torrc"
end demoBuildStatusTab

private command handleStat pRole
   if pRole is "connect" then
      local tError
      oxSetSocksPort field "stat:socks"
      oxSetControlPort field "stat:ctl"
      put "connecting" into sConnState
      demoSetStatus "stat:detail", "connecting to 127.0.0.1:" & (field "stat:ctl") & " ...", "muted"
      demoUpdateStatusBar
      demoUpdateButtons
      oxConnectControl
      put the result into tError
      if tError is not empty then
         put "failed" into sConnState
         demoSetStatus "stat:detail", demoConnectHint(tError), "fail"
         demoUpdateStatusBar
         demoUpdateButtons
      end if
   else if pRole is "disconnect" then
      oxDisconnectControl
      put "disconnected" into sConnState
      put 0 into sBootPct
      demoSetStatus "stat:detail", "disconnected", "muted"
      demoUpdateStatusBar
      demoUpdateButtons
   end if
end handleStat

-- ==========================================================================
-- Tab: Dial. Outbound SOCKS5 through Tor (docs/02): dial, then send/receive once
-- the "open" stream event arrives. Needs a running tor SOCKS proxy, not control.
-- ==========================================================================

private command demoBuildDialTab
   demoMakeTitle "dial:title", "24,100,796,124", "Dial a host through Tor (SOCKS5)"
   demoMakeHint "dial:hint", "24,128,796,150", \
      "The far end never sees your IP. The name is resolved inside Tor (ATYP=3), never locally."
   demoMakeLabel "dial:hostLbl", "24,166,74,188", "Host:"
   demoMakeInput "dial:host", "80,163,600,189", kDemoDefaultDialHost, "mono"
   demoMakeLabel "dial:portLbl", "616,166,658,188", "Port:"
   demoMakeInput "dial:port", "662,163,748,189", kDemoDefaultDialPort, ""
   demoMakeButton "dial:go", "24,199,148,229", "Dial"
   demoMakeLabel "dial:status", "160,203,796,227", "not dialed"
   demoMakeLabel "dial:msgLbl", "24,241,120,263", "Request:"
   demoMakeInput "dial:msg", "124,238,648,300", "GET / HTTP/1.0" & return & return, "mono"
   demoMakeButton "dial:send", "664,238,784,268", "Send"
   demoMakeLog "dial:log", "24,312,796,500"

   demoRegisterTab "dial", \
      "title,hint,hostLbl,host,portLbl,port,go,status,msgLbl,msg,send,log"
end demoBuildDialTab

private command handleDial pRole
   if pRole is "go" then
      demoStartDial
   else if pRole is "send" then
      demoSendDial
   end if
end handleDial

private command demoStartDial
   local tHandle
   put false into sDialOpen
   put empty into field "dial:log"
   demoSetStatus "dial:status", "dialing " & (field "dial:host") & " ...", "muted"
   demoUpdateButtons
   oxDial field "dial:host", (field "dial:port")
   put the result into tHandle
   if tHandle is an integer then
      put tHandle into sDialStream
      oxSetStreamCallback sDialStream, "onDialStream"
   else
      put empty into sDialStream
      demoSetStatus "dial:status", tHandle, "fail"
   end if
end demoStartDial

private command demoSendDial
   local tRequest, tError
   if not sDialOpen then
      demoSetStatus "dial:status", "the tunnel is not open yet", "warn"
      exit demoSendDial
   end if
   -- Convert the request's line endings to CRLF (what HTTP wants) and send it as
   -- bytes. OnionXT does not encrypt; a real protocol would seal with SodiumXT.
   put field "dial:msg" into tRequest
   replace return with (numToChar(13) & numToChar(10)) in tRequest
   oxWrite sDialStream, textEncode(tRequest, "UTF-8")
   -- oxWrite reports an error string through the result (a stale or
   -- not-open stream); a failed write must not log as "sent N bytes".
   put the result into tError
   if tError is not empty then
      demoSetStatus "dial:status", tError, "fail"
      demoAppendLog "dial:log", "! write failed: " & tError
      exit demoSendDial
   end if
   demoAppendLog "dial:log", "> sent " & (the number of bytes of textEncode(tRequest, "UTF-8")) & " bytes"
end demoSendDial

-- The Dial tab's stream callback. Stale-guard against a handle that has already
-- moved on (the app may have redialed since this event was queued).
on onDialStream pStream, pEvent, pData
   -- PIN (2026-09-09): this handler is registered as a library callback, so the defaultStack is
   -- whatever stack is in front when it runs, not this one. Every
   -- unqualified control reference below, and in everything it calls,
   -- resolves against that stack instead. Engine notes 5.3.
   set the defaultStack to the short name of this stack
   if pStream is not sDialStream then
      exit onDialStream
   end if
   if pEvent is "open" then
      put true into sDialOpen
      demoSetStatus "dial:status", "tunnel open - send your request", "ok"
      demoUpdateButtons
   else if pEvent is "data" then
      demoAppendLog "dial:log", textDecode(pData, "UTF-8")
   else if pEvent is "closed" then
      put false into sDialOpen
      put empty into sDialStream
      demoSetStatus "dial:status", "connection closed", "muted"
      demoAppendLog "dial:log", "-- closed --"
      demoUpdateButtons
   else if pEvent is "error" then
      put false into sDialOpen
      put empty into sDialStream
      demoSetStatus "dial:status", pData, "fail"
      demoUpdateButtons
   end if
end onDialStream

-- ==========================================================================
-- Tab: Service. HOST over Tor via onion-httpd (oxh*): publish a v3 onion (docs/03/
-- 04) and either serve the editable HTML page (page mode) or share a folder as a
-- browsable, auto-listed file share (folder mode). onion-httpd owns the inbound
-- accept / parse / reply / close; the demo only supplies the page route and the
-- folder. Both modes live at the SAME .onion and switch without republishing.
-- Requires the Status tab's control connection to be authenticated.
-- ==========================================================================

private command demoBuildServiceTab
   demoMakeTitle "svc:title", "24,100,796,124", "Host over Tor: serve a page or share a folder (view in Tor Browser)"
   demoMakeHint "svc:hint", "24,128,796,158", \
      "Needs an authenticated control connection (Status tab). 'Serve page' hosts the HTML below; 'Share folder' shares a folder as a browsable file list. Both answer at http://<address>.onion/ (leave the virtual port at 80)."
   demoMakeLabel "svc:vLbl", "24,170,116,192", "Virtual port:"
   demoMakeInput "svc:vport", "120,167,200,193", 80, ""
   demoMakeLabel "svc:lLbl", "216,170,304,192", "Local port:"
   demoMakeInput "svc:lport", "308,167,390,193", 8090, ""
   demoMakeButton "svc:page", "400,165,520,195", "Serve page"
   demoMakeButton "svc:folder", "528,165,660,195", "Share folder"
   demoMakeButton "svc:remove", "668,165,786,195", "Remove"
   demoMakeLabel "svc:status", "24,206,796,228", "not published"
   demoMakeLabel "svc:addrLbl", "24,236,116,258", "Address:"
   demoMakeValue "svc:address", "120,233,796,259"
   demoMakeLabel "svc:htmlLbl", "24,266,796,286", "Page for 'Serve page' mode ({{ADDRESS}} becomes the live address). 'Share folder' serves a file list instead."
   demoMakeEditor "svc:html", "24,288,796,398"
   put demoDefaultHtml() into field "svc:html"
   demoMakeLog "svc:log", "24,408,796,500"

   demoRegisterTab "svc", \
      "title,hint,vLbl,vport,lLbl,lport,page,folder,remove,status,addrLbl,address,htmlLbl,html,log"
end demoBuildServiceTab

private command handleSvc pRole
   if pRole is "page" then
      demoServePageMode
   else if pRole is "folder" then
      demoShareFolderMode
   else if pRole is "remove" then
      demoRemoveService
   end if
end handleSvc

private command demoServePageMode
   if not oxIsControlAuthenticated() then
      demoSetStatus "svc:status", "connect and authenticate on the Status tab first", "warn"
      exit demoServePageMode
   end if
   -- Page mode: demoServePage answers "/" with the editable HTML (so {{ADDRESS}} is
   -- substituted live at request time). Clear any static-folder root so the route
   -- wins, and register the route.
   put "page" into sSvcMode
   oxhSetRoot empty
   oxhRoute "GET", "/", "demoServePage"
   demoPublishOrSwitch "serving the edited page"
end demoServePageMode

private command demoShareFolderMode
   local tFolder
   if not oxIsControlAuthenticated() then
      demoSetStatus "svc:status", "connect and authenticate on the Status tab first", "warn"
      exit demoShareFolderMode
   end if
   answer folder "Choose a folder to share over Tor"
   put it into tFolder
   if tFolder is empty then
      exit demoShareFolderMode      -- cancelled
   end if
   -- Folder mode: onion-httpd serves every file plus an auto directory listing.
   -- Drop the page route so "/" shows the listing, not the page.
   put "folder" into sSvcMode
   oxhUnroute "GET", "/"
   oxhServeFiles tFolder
   demoAppendLog "svc:log", "sharing folder: " & tFolder
   demoPublishOrSwitch "sharing that folder"
end demoShareFolderMode

private command demoPublishOrSwitch pWhat
   -- Publish the onion the FIRST time; after that a mode/root change is live at the
   -- SAME .onion (onion-httpd just serves differently), so there is no republish and
   -- the address does not change. Reports the handle through `the result` (oxhServe).
   local tHandle
   if sSvcHandle is an integer then
      demoAppendLog "svc:log", "now " & pWhat & " (live at the same .onion)"
      demoSetStatus "svc:status", "reachable - " & pWhat, "ok"
      exit demoPublishOrSwitch
   end if
   demoSetStatus "svc:status", "publishing ...", "muted"
   put empty into field "svc:address"
   oxhServe (field "svc:vport"), (field "svc:lport")
   put the result into tHandle
   if tHandle is an integer then
      put tHandle into sSvcHandle
      demoAppendLog "svc:log", "service handle " & tHandle & " requested; awaiting ADD_ONION reply ..."
      demoUpdateButtons
   else
      demoSetStatus "svc:status", "publish failed (see log)", "fail"
      demoAppendLog "svc:log", demoListenHint(tHandle)
   end if
end demoPublishOrSwitch

private command demoRemoveService
   if sSvcHandle is not empty then
      oxhStop sSvcHandle      -- onion-httpd: DEL_ONION + stop OnionXT's listener
      demoAppendLog "svc:log", "removed service " & sSvcHandle
   end if
   put empty into sSvcHandle
   put empty into sSvcMode
   put false into sSvcReady
   put empty into field "svc:address"
   demoSetStatus "svc:status", "not published", "muted"
   demoUpdateButtons
end demoRemoveService

-- The "/" route handler for page mode. onion-httpd dispatches it through the
-- message path (oxhInit named this stack the owner), so it is a PUBLIC command,
-- not private. onion-httpd owns the request framing and the clean, delayed close;
-- the demo only builds the body, substituting the live address for {{ADDRESS}}.
command demoServePage pStream, pRequest
   local tBody
   -- PIN (2026-09-09): this handler is registered as a library callback, so the defaultStack is
   -- whatever stack is in front when it runs, not this one. Every
   -- unqualified control reference below, and in everything it calls,
   -- resolves against that stack instead. Engine notes 5.3.
   set the defaultStack to the short name of this stack
   put field "svc:html" into tBody
   if tBody is empty then
      put demoDefaultHtml() into tBody
   end if
   replace "{{ADDRESS}}" with (field "svc:address") in tBody
   demoAppendLog "svc:log", "served the page to a visitor"
   oxhReply pStream, 200, tBody, "Content-Type: text/html; charset=utf-8"
end demoServePage

private function demoDefaultHtml
   -- A small self-contained page. HTML attributes use SINGLE quotes on purpose:
   -- livecodescript string literals are double-quote-delimited with no escape, so a
   -- double quote cannot appear inside one; HTML accepts single-quoted attributes.
   local tH
   put "<!doctype html>" & return into tH
   put "<html>" & return after tH
   put "<head><meta charset='utf-8'><title>OnionXT onion service</title></head>" & return after tH
   put "<body style='font-family:system-ui,sans-serif;max-width:38em;margin:3em auto;padding:0 1em;line-height:1.5'>" & return after tH
   put "<h1>It works.</h1>" & return after tH
   put "<p>This page is served by an <strong>OnionXT</strong> demo onion service running inside an OpenXTalk / LiveCode app - no web server, no port forwarding, and no DNS.</p>" & return after tH
   put "<p>You reached it at its self-authenticating v3 address:</p>" & return after tH
   put "<pre style='white-space:pre-wrap;word-break:break-all;background:#f4f6fa;padding:.6em;border-radius:.4em'>{{ADDRESS}}</pre>" & return after tH
   put "<p>That address is an ed25519 public key, so reaching it proved you connected to the holder of that key - no certificate authority involved.</p>" & return after tH
   put "</body></html>" & return after tH
   return tH
end demoDefaultHtml

-- ==========================================================================
-- Tab: Address. Pure, offline helpers (docs/04): base32 + the address<->key
-- mapping. No network, no tor daemon needed.
-- ==========================================================================

private command demoBuildAddressTab
   demoMakeTitle "addr:title", "24,100,796,124", "Address tools (pure, no network)"
   demoMakeHint "addr:hint", "24,128,796,150", \
      "A v3 .onion address IS an ed25519 public key. Decoding needs no crypto; re-encoding uses SodiumXT SHA3-256 (sxSha3_256, ABI 7+)."
   demoMakeLabel "addr:pasteLbl", "24,166,150,188", "Onion address:"
   demoMakeInput "addr:paste", "158,163,636,189", kDemoKnownAddress, "mono"
   demoMakeButton "addr:decode", "652,161,772,191", "Decode"
   demoMakeLabel "addr:pubLbl", "24,206,150,228", "Public key:"
   demoMakeValue "addr:pubkey", "158,203,796,229"
   demoMakeButton "addr:encode", "24,239,224,269", "Re-encode from key"
   demoMakeValue "addr:reencoded", "236,240,796,266"
   demoMakeLabel "addr:valid", "24,284,796,322", ""

   demoRegisterTab "addr", \
      "title,hint,pasteLbl,paste,decode,pubLbl,pubkey,encode,reencoded,valid"
end demoBuildAddressTab

private command handleAddr pRole
   if pRole is "decode" then
      demoDecodeAddress
   else if pRole is "encode" then
      demoEncodeAddress
   end if
end handleAddr

private command demoDecodeAddress
   local tAddress, tPub
   put field "addr:paste" into tAddress
   put oxPublicKeyFromAddress(tAddress) into tPub
   if the number of bytes of tPub is 32 then
      put demoBytesToHex(tPub) into field "addr:pubkey"
   else
      put "(not a structurally valid v3 address)" into field "addr:pubkey"
   end if
   if oxIsValidAddress(tAddress) then
      demoSetStatus "addr:valid", "structurally valid (checksum also verified when SodiumXT SHA3-256 is available)", "ok"
   else
      demoSetStatus "addr:valid", "not a valid v3 onion address", "fail"
   end if
end demoDecodeAddress

private command demoEncodeAddress
   local tPubHex, tAddr
   put field "addr:pubkey" into tPubHex
   if the number of chars of tPubHex is not 64 then
      put empty into field "addr:reencoded"
      demoSetStatus "addr:valid", "decode an address above first, or paste a 64-hex-char public key", "warn"
      exit demoEncodeAddress
   end if
   -- Re-encode needs the SHA3-256 checksum (SodiumXT sxSha3_256, shipped at
   -- ABI 7 - docs/08 gap #2 CLOSED), so on an older SodiumXT a capability error
   -- comes back as an "OnionXT:" string, not an address. Route it to the
   -- wrapping status line instead of the cramped single-line field.
   put oxAddressFromPublicKey(binaryEncode("H*", tPubHex)) into tAddr
   if tAddr begins with "OnionXT:" then
      put empty into field "addr:reencoded"
      demoSetStatus "addr:valid", tAddr, "warn"
   else
      put tAddr into field "addr:reencoded"
      demoSetStatus "addr:valid", "re-encoded; matches the pasted address when the key is unchanged", "ok"
   end if
end demoEncodeAddress

-- ==========================================================================
-- Tab: About. Version, the composition story, capability flags, and the
-- self-test entry point.
-- ==========================================================================

private command demoBuildAboutTab
   local tVer
   -- Guarded like the Status tab's probe (fleet audit): with the library
   -- missing, oxVersion here killed the whole build.
   try
      put "OnionXT " & oxVersion() into tVer
   catch tErr
      put "OnionXT (library not loaded)" into tVer
   end try
   demoMakeTitle "about:title", "24,100,796,124", tVer
   demoMakeHint "about:blurb", "24,130,796,224", \
      "A Tor transport and self-authenticating rendezvous layer for OXT / LiveCode." & return & \
      "Adds no cryptography of its own: it composes SodiumXT (ABI >= 6) for the" & return & \
      "seed-derived onion key and SAFECOOKIE HMAC, and assumes a locally-running tor" & return & \
      "daemon. Status: core paths confirmed on-engine against a live tor daemon."
   demoMakeLabel "about:capsLbl", "24,232,796,254", "Capabilities (oxTransportInfo):"
   demoMakeLog "about:caps", "24,258,796,352"
   demoMakeButton "about:runTests", "24,362,224,392", "Run self-test"
   demoMakeLog "about:testlog", "24,400,796,500"

   demoRegisterTab "about", "title,blurb,capsLbl,caps,runTests,testlog"
   demoShowCapabilities
end demoBuildAboutTab

private command demoShowCapabilities
   local tInfo, tOut
   -- Guarded (fleet audit): this runs during the build, and with the
   -- library missing the oxTransportInfo throw killed preOpenStack.
   try
      put oxTransportInfo() into tInfo
   catch tErr
      put "(onionxt missing - it is EMBEDDED here, so the copy is damaged)" into field "about:caps"
      exit demoShowCapabilities
   end try
   put "transport           : " & tInfo["transport"] & return into tOut
   put "version             : " & tInfo["version"] & return after tOut
   put "safeCookieAuth      : " & tInfo["safeCookieAuth"] & "   (SodiumXT sxHmacSha256 + sxRandomBytes)" & return after tOut
   put "deterministicOnion  : " & tInfo["deterministicOnion"] & "   (SodiumXT sxSignSeedToExpandedKey)" & return after tOut
   put "offlineAddress      : " & tInfo["offlineAddress"] & "   (SodiumXT sxSha3_256, ABI 7+; false means an older SodiumXT)" after tOut
   put tOut into field "about:caps"
end demoShowCapabilities

private command handleAbout pRole
   if pRole is "runTests" then
      demoRunSelfTest
   end if
end handleAbout

private command demoRunSelfTest
   -- The full suite lives in the sibling onionxt-tests.livecodescript, started
   -- using as a library so oxSelfTest resolves through the normal message path.
   -- Detect it missing the same way the library capability-gates SodiumXT.
   local tReport
   dispatch function "oxSelfTest"
   if it is "unhandled" then
      put "The self-test harness is EMBEDDED in this demo; if this shows, the embedded copy is damaged - re-paste the whole file." into field "about:testlog"
      exit demoRunSelfTest
   end if
   put the result into tReport
   put tReport into field "about:testlog"
   set the scroll of field "about:testlog" to 0
end demoRunSelfTest

-- ==========================================================================
-- Shared status callback: control state, bootstrap, and service readiness. Drives
-- the always-visible status bar and the button-enable logic, so background events
-- (which may arrive while you are on another tab) always update the UI.
-- ==========================================================================

on onStatus pKind, pInfo
   -- PIN (2026-09-09): this handler is registered as a library callback, so the defaultStack is
   -- whatever stack is in front when it runs, not this one. Every
   -- unqualified control reference below, and in everything it calls,
   -- resolves against that stack instead. Engine notes 5.3.
   set the defaultStack to the short name of this stack
   if pKind is "control" then
      if pInfo is "authenticated" then
         put "authenticated" into sConnState
         demoSetStatus "stat:detail", "authenticated - ready", "ok"
         -- Guarded (fleet audit): the event proves the library is loaded
         -- NOW, but a callback must never be the handler that throws.
         try
            put "version: " & oxVersion() into field "stat:version"
         catch tErr
            -- the detail line above already reports the state
         end try
      else if pInfo begins with "authfailed" or pInfo begins with "error" then
         put "failed" into sConnState
         demoSetStatus "stat:detail", demoConnectHint(pInfo), "fail"
      else if pInfo is "disconnected" then
         put "disconnected" into sConnState
         demoSetStatus "stat:detail", "disconnected", "muted"
      else
         put pInfo into sConnState
         demoSetStatus "stat:detail", pInfo, "muted"
      end if
      demoUpdateStatusBar
      demoUpdateButtons
   else if pKind is "bootstrap" then
      put pInfo into sBootPct
      demoUpdateStatusBar
   else if pKind is "ready" then
      put 100 into sBootPct
      demoUpdateStatusBar
   else if pKind is "service" then
      put pInfo into field "svc:address"
      put false into sSvcReady
      demoSetStatus "svc:status", "published, awaiting descriptor upload ...", "warn"
      demoAppendLog "svc:log", "address: " & pInfo
      -- PUBLISH WATCHDOG: readiness only ever arrives from HS_DESC UPLOADED
      -- (the serviceReady branch below), so a wedged upload otherwise reads
      -- as an eternal amber "awaiting". demoPublishWatch names it after 90 s.
      send "demoPublishWatch" to me in 90000 milliseconds
   else if pKind is "serviceReady" then
      put true into sSvcReady
      demoSetStatus "svc:status", "reachable - open it in Tor Browser now", "ok"
      demoAppendLog "svc:log", "descriptor uploaded; the onion is reachable"
      demoAppendLog "svc:log", "open  http://" & (field "svc:address") & "/  in Tor Browser (keep this demo running)"
   else if pKind is "event" then
      -- The library surfaces non-UPLOADED HS_DESC outcomes only as raw 650
      -- lines under the "event" kind (there is no serviceFailed status), so
      -- a failed descriptor upload is caught here by SHAPE: the line reads
      -- "650 HS_DESC FAILED <address> ..." (tor appends a REASON= field).
      if word 2 of pInfo is "HS_DESC" and word 3 of pInfo is "FAILED" then
         demoSetStatus "svc:status", "descriptor upload FAILED - see the log; Remove and retry", "fail"
         demoAppendLog "svc:log", "! " & pInfo
      end if
   else if pKind is "notice" then
      -- Library diagnostics (e.g. every accepted connection's raw socket id, so a
      -- misparse or a rejected loopback peer is visible in the Service log).
      demoAppendLog "svc:log", pInfo
   end if
end onStatus

-- The publish watchdog (armed by onStatus's "service" branch). REPORT ONLY:
-- the upload may still land late and Remove stays the user's call, so
-- nothing is torn down here - the amber wait just stops masquerading as
-- progress after 90 s.
command demoPublishWatch
   -- pin the stack: a `send ... in` tick has no defaultStack guarantee, and every
   -- control this reaches is named unqualified (OXT-ENGINE-NOTES 5.3)
   set the defaultStack to the short name of this stack
   if sSvcReady is true then
      exit demoPublishWatch
   end if
   if sSvcHandle is empty then
      exit demoPublishWatch
   end if
   demoSetStatus "svc:status", "descriptor upload has not confirmed in 90 s - check the tor daemon's log; Remove and retry", "fail"
   demoAppendLog "svc:log", "! no HS_DESC UPLOADED confirmation after 90 s"
end demoPublishWatch

-- ==========================================================================
-- Central click router: parse "prefix:role" from the clicked control's short name
-- and dispatch to that tab's handler. Disabled buttons never reach here.
-- ==========================================================================

on mouseUp
   local tName, tPrefix, tRole, tSaved
   put the short name of the target into tName
   if tName begins with "tabbtn:" then
      demoShowTab (char 8 to -1 of tName)
      exit mouseUp
   end if
   if "chrome:" is in tName then
      exit mouseUp
   end if
   put the itemDelimiter into tSaved
   set the itemDelimiter to ":"
   put item 1 of tName into tPrefix
   put item 2 to -1 of tName into tRole
   set the itemDelimiter to tSaved

   if tPrefix is "stat" then
      handleStat tRole
   else if tPrefix is "dial" then
      handleDial tRole
   else if tPrefix is "svc" then
      handleSvc tRole
   else if tPrefix is "addr" then
      handleAddr tRole
   else if tPrefix is "about" then
      handleAbout tRole
   end if
end mouseUp

-- Free everything OnionXT opened when the demo closes (there is no deterministic
-- unload hook; the app frees what it opened, CLAUDE.md). Guarded: with the
-- library missing there is nothing to shut down, and closing the stack must
-- not throw out of closeStack.
on closeStack
   try
      oxShutdown
   catch tErr
      -- not loaded; nothing to release
   end try
   pass closeStack
end closeStack

-- An app quit does not always route through closeStack first; same teardown,
-- same guard, then let the quit continue.
on shutdownRequest
   try
      oxShutdown
   catch tErr
      -- not loaded; nothing to release
   end try
   pass shutdownRequest
end shutdownRequest

-- ==========================================================================
-- Small local helpers (demo glue only, not part of the ox* surface).
-- ==========================================================================

private command demoRegisterTab pTabKey, pRoleList
   -- Record this tab's full control names ("prefix:role") in sTabControls and hide
   -- them; demoShowTab toggles their visibility. No groups.
   local tI, tRole, tSaved, tNames, tCtrl
   put the itemDelimiter into tSaved
   set the itemDelimiter to comma
   put empty into tNames
   repeat with tI = 1 to the number of items of pRoleList
      put item tI of pRoleList into tRole
      put pTabKey & ":" & tRole into tCtrl
      if tNames is empty then
         put tCtrl into tNames
      else
         put comma & tCtrl after tNames
      end if
      set the visible of control tCtrl to false
   end repeat
   put tNames into sTabControls[pTabKey]
   set the itemDelimiter to tSaved
end demoRegisterTab

private function demoBytesToHex pData
   -- binaryDecode is a function that fills its output var; `get` discards the
   -- count (this is how the library's own oxBytesToHex works).
   local tHex
   get binaryDecode("H*", pData, tHex)
   return tHex
end demoBytesToHex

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

-- torproject.org's real v3 onion, and the same address with ONE character
-- changed so its checksum fails. Both are pure compute: no daemon is touched.
constant kScRealOnion = "2gzyxa5ihm7nsggfxnu52rck2vv4rvmdlkiu3zzui5du4xyclen53wid.onion"
constant kScBadOnion = "3gzyxa5ihm7nsggfxnu52rck2vv4rvmdlkiu3zzui5du4xyclen53wid.onion"

-- Every control name this script names OR builds, derived from the source with
-- comments cut and string literals kept.
constant kDemoScControls = "about:caps,about:testlog,addr:paste,addr:pubkey,addr:reencoded,chrome:statusbar,dial:host,dial:log,dial:msg,dial:port,dial:send,stat:connect,stat:ctl,stat:disconnect,stat:socks,stat:version,svc:address,svc:folder,svc:html,svc:lport,svc:page,svc:remove,svc:vport,uiStatus,uiTitle"

command demoScRun
   local tMissing, tVer, tInfo, tErr
   scBegin "about:testlog"
   put scMissing(kDemoScControls) into tMissing
   scAssert "all 25 controls this script names exist (missing: " \
         & scShow(tMissing) & ")", (tMissing is empty)

   -- OnionXT is a PURE-SCRIPT layer this file carries between its sentinels,
   -- so "is it installed?" is not the question - "is the carried copy the one
   -- the demo was written against?" is. These four are pure compute and touch
   -- no daemon: a tor that is not running changes none of them.
   try
      put oxVersion() into tVer
   catch tErr
      put empty into tVer
   end try
   if tVer is empty then
      scSkip "the carried onionxt layer", \
            "oxVersion did not answer - the embedded copy is damaged; " \
            & "re-paste the file, or run tools/sync-demo-embeds.py"
   else
      scAssert "oxVersion answers (" & tVer & ")", (tVer is not empty)
      put oxTransportInfo() into tInfo
      scAssert "oxTransportInfo names its transport (got " \
            & scShow(tInfo["transport"]) & ")", (tInfo["transport"] is not empty)
      scAssert "oxTransportInfo's version agrees with oxVersion", \
            (tInfo["version"] is tVer)
      -- Nothing is connected at boot, and a true here would mean the demo
      -- inherited a control connection from a previous run in this process.
      scAssert "oxIsReady is false before anything connects", (oxIsReady() is false)
      -- Pure address compute, both legs: a real v3 onion and a refusal.
      scAssert "oxIsValidAddress accepts a real v3 address", \
            (oxIsValidAddress(kScRealOnion) is true)
      scAssert "oxIsValidAddress refuses a tampered one", \
            (oxIsValidAddress(kScBadOnion) is false)
   end if
   scArmProbe
end demoScRun
