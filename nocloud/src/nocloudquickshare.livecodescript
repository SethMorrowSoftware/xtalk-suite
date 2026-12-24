script "No Cloud Quick Share"

-- nocloudquickshare.livecodescript - No Cloud Quick Share: files straight from one
-- computer to another, with no account and no size limit, in one OpenXTalk stack.
-- The same script is the desktop app and, saved as a web standalone, the page at
-- the other end of its links (web/).
--
-- FOUR WAYS TO SEND, one window (qsMethodWords says each in a sentence):
--   Link      https://<a site>/<a folder>/#q1-...  Whoever opens it needs nothing
--             but a browser. The file goes straight between the two computers over a
--             WebRTC data channel (DataChannelXT), sealed with a key that is made
--             from the part after the "#" and never leaves the two ends. They meet
--             at one PHP file on that site (web/share.php). See THE LINK.
--   Code      BitTorrent (TorrentXT): the code is the torrent's info-hash, the DHT
--             introduces the two copies of this app. Best for very big files. With
--             a passphrase only ciphertext, under a neutral .enc name, is shared,
--             and the code (BTXQS1:) carries the real name and the salt.
--   Private   an onion stream through the Tor network (OnionXT, which is carried in
--             this script): neither side learns the other's address.
--   Web page  this computer becomes a small web server for people on its network.
-- docs/what-it-hides.md says what each of them shows to whom.
--
-- HOW TO USE: open OXT, make a one-card stack, paste THIS into the STACK script
-- (Object > Stack Script), save, then close and reopen. It builds its own window.
-- OXT-Beyond 0.2.9 and newer has every extension it uses built in: SodiumXT
-- (links, passphrases, Tor), DataChannelXT (the direct way of a link), TorrentXT
-- (codes), BarcodeXT (the square for a phone's camera). Each is optional: what is
-- missing is named in the window, and the rest goes on working.
--
-- SAVING AS A STANDALONE: every handler declares its variables, the window builds
-- itself in preOpenStack, and quitting is caught by shutdownRequest. Tick the four
-- extensions above; docs/building-a-standalone.md has the rest, web/ the page for
-- browsers. What Private needs at run time is a Tor on the user's machine (the tor
-- daemon, or Tor Browser running). Received files land in Documents/No Cloud Quick
-- Share unless the settings say otherwise.
--
-- PASSPHRASES: the key is made with Argon2id (sxPwHash) from the passphrase and a
-- salt. It is checked against a small sealed text before anything is downloaded, so
-- a wrong one is caught at once.
--
-- ONE THREAD: script only ever runs in ticks. A 250 ms poll drains TorrentXT, a
-- tick of 4 to 250 ms runs the links while there are any, a 1 s tick repaints the
-- transfers. Codes move on libtorrent's own threads and never through script; a link's
-- bytes do go through it, 48 KB at a time.
--
-- HONESTY (the suite convention): what has run on an engine, when and where, is the
-- ledger in CLAUDE.md section 4. The VERIFY markers through this file are the
-- per-site record of what has not.

-- ---- stack-local state -------------------------------------------------------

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

Author: Seth Morrow Software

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

-- <<< END EMBEDDED LIBRARIES <<<

local sSession          -- the live session handle (0/empty = none)
local sPolling          -- "true" while the poll/repaint loops are armed
local sShareCode        -- the most recent file's share code (plain hash or BTXQS1:)
local sCanEncrypt       -- "true" if SodiumXT (libsodium) is installed + working
local sEncryptWhy       -- why the probe said no (empty while healthy); an ABI
                        -- skew reads differently from an absent extension
local sHasJson          -- "true" if the engine can parse JSON (JSONToArray probed once; fail-closed)
-- Both keyed CASE-EXACTLY (2026-09-25): the engine folds array keys (suite engine note
-- 2.7), so the outer key is qsRootKey(root) and the inner one qsRouteKey(method, path),
-- hex that no fold can merge, and each descriptor carries its readable method + path.
local sUserRoutes       -- array: qsRootKey(root) -> (qsRouteKey -> descriptor), from each folder's .qsroutes.json
local sUserRoutesLoaded -- array: qsRootKey(root) -> "true" once that folder's .qsroutes.json has been read (or skipped)
local sPendingKey       -- array: info-hash -> 32-byte file key, for a download to decrypt
local sPendingName      -- array: info-hash -> original filename, for that download
local sXferName         -- array: info-hash -> real name to SHOW locally (swarm sees .enc)
local sTempEnc          -- array: info-hash -> temp .enc path we made (cleaned on close)
-- "My Shares" management: the swarm already holds ANY number of concurrent code
-- shares (each btAddTorrentFile lands in the session table); the only limit was the
-- single code on screen, so an older share's code was lost the moment a newer one
-- replaced it. sShareCodeByHandle keeps every live code share's code against its
-- torrent handle, so the Transfers list can re-copy or stop each one individually.
local sShareCodeByHandle -- array: torrent handle -> the share code we minted for it
-- The Transfers list shows everything that is live: a row (a link, a download, a code
-- seed, a Tor stream, a web page) has a stable identity, "type|key", so that its
-- buttons act on the right thing however the list moves.
local sRows             -- array: 1..n, newest first -> what a row shows (see qsRow)
local sRowSeen          -- array: identity -> when it was first seen, as a count
local sRowSerial
local sMade             -- array: identity -> what the page of a share says (qsMade)
-- The window: which page, which sheet, what is being typed about (qsStartUi)
local sUi
-- A download by code: the folder it arrives in, and where it ended up.
local sCodeStage, sCodeSaved
local sUpAt             -- array: handle -> what it had sent, and when that last grew
-- What this copy remembers (qsLoadPrefs): "look", "folder", "home", "relay".
local sPref
-- The web link: its ends (this copy's half of each link), the people at the other
-- end of each, the request that is out (see THE LINK).
local sQl, sQp, sQn, sQlDc, sQlBuf, sQlByes, sQlSerial, sQlRun, sQlOn, sQlClockMs, sQlDirect, sQlWhy
-- The drawing (see THE LOOK).
local sQuC, sQuFace, sQuMono, sQuNarrow, sQuRole, sQuKind, sQuAll, sQuOn, sQuVis
local sQuWas, sQuH, sQuW, sQuBtn, sQuPts, sQuHot, sQuDown, sQuFocus, sQuList, sQuDrag
-- Clipboard auto-detect: when the window opens or comes to the front and the
-- clipboard holds something code-shaped, the Receive box is pre-filled (never
-- overwriting user input). Each clipboard value is offered exactly ONCE, so a
-- declined suggestion never nags on every focus change.
local sClipSuggested    -- the last clipboard text already offered (or dismissed)
-- Stall coaching (round 4): a download sitting at ZERO peers is the worst
-- novice moment - it reads as "broken" when it usually means "the sender
-- closed their window". Track when each torrent was first seen peerless so
-- 45s of that flips its row to plain English and logs the explanation ONCE.
local sStallSince       -- array: torrent handle -> the milliseconds 0 peers was first seen
local sStallWarned      -- array: torrent handle -> "true" once the one-time log ran

-- OnionXT (optional Tor anonymity, Model C). When the Tor toggle is on, a file's
-- bytes travel over an OnionXT onion stream (both IPs hidden) and NO torrent is
-- created. All of this is inert unless sHasOnion. See the ox* wiring below.
local sHasOnion         -- "true" if the embedded OnionXT answers AND SodiumXT works (probed once)
local sTorReady         -- "true" if Tor is bootstrapped + ready (LIVE cache; re-checked at use)
local sTorSend          -- "true" while the "Send privately over Tor" toggle is armed
local sWebServe         -- "true" while the "Also offer a Tor Browser download link" checkbox is on
local sOnionTB          -- "true" while the ports in use are those of Tor Browser
local sOnionTryMs       -- when Tor was last looked for
local sOnionTries       -- how often to look before somebody asks for it
local sActiveShare      -- array: the one live anon share (service, path, name, enc, salt, verify, ...)
local sOnionXfers       -- array: stream handle -> {name,dir,enc,total,got,state} for the transfers view
-- per send-stream state (keyed by the stream handle)
local sTxPath           -- array: stream -> path of the file we are streaming out
local sTxOffset         -- array: stream -> bytes sent so far (progress)
local sTxTotal          -- array: stream -> total bytes to send
local sTxDeadline       -- array: stream -> the milliseconds of the last send (idle watchdog)
local sTxReq            -- array: stream -> inbound request bytes accumulated before we start
local sTxMode           -- array: stream -> "btxo" (app protocol) or "http" (browser)
local sTxRaw            -- array: stream -> "true" for an HTTP body (raw bytes, no framing)
-- per receive-stream state (keyed by the stream handle)
local sRxBuf            -- array: stream -> reassembly buffer (drained + compacted each call)
local sRxState          -- array: stream -> "header" / "body" / "done"
local sRxTmp            -- array: stream -> temp output path we are writing into
local sRxName           -- array: stream -> real (sanitized) filename to save as
local sRxEnc            -- array: stream -> nonzero if the payload is a SodiumXT .enc
local sRxTotal          -- array: stream -> total payload bytes expected
local sRxGot            -- array: stream -> payload bytes written so far
local sRxKey            -- array: stream -> 32-byte file key (encrypted receive), else empty
local sRxSave           -- array: stream -> save folder for this receive
local sRxDeadline       -- array: stream -> the milliseconds of the last data (idle watchdog)
-- Folder web-server state (Model C, but for a whole FOLDER). When a FOLDER is
-- dropped with Tor on, we do not create a torrent and do not use the single-file
-- BTXO transfer; instead we serve the folder as a browsable web page over the onion
-- (an auto directory listing + streamed, Range-capable file downloads), so a visitor
-- just opens http://<onion>/ in Tor Browser. A folder web server needs CONCURRENT
-- connections (page, icons, downloads), so this path keeps per-stream state and does
-- NOT use the single-file busy gate. Keyed by the OnionXT stream handle.
local sFsReq            -- array: stream -> accumulated inbound HTTP request bytes
local sFsServed         -- array: stream -> "true" once we have begun answering it
local sFsTxPath         -- array: stream -> disk path of the file being streamed out
local sFsTxPos          -- array: stream -> next byte offset to read (0-based; honours a Range)
local sFsTxRemaining    -- array: stream -> bytes still to send (respects a Range)
local sFsTxName         -- array: stream -> the file's leaf name (for the log)
local sFsTxDeadline     -- array: stream -> the milliseconds of the last activity (watchdog)
local sFsMethod         -- array: stream -> the current request's method (HEAD must send no body)
-- Dynamic routes (the light xTalk backend). A hosted web app can call back into
-- this stack: sHttpRoutes maps METHOD + path to the name of an xTalk handler that
-- answers the request (see qsHttpRoute / qsHttpReply below). Works over BOTH
-- transports; on the direct web link a route sits under the token, e.g.
-- http://<ip>:<port>/<token>/_qs/info. Keyed by qsRouteKey, case-exact: a path is
-- case-sensitive, and a table keyed by the path text answered GET /API/x out of the
-- /api/x route on the engine (qsRouteKey says why).
local sHttpRoutes       -- array: qsRouteKey(method, path) -> {handler, method, path}
-- qsHttpHeaderEnd's scanner choice, probed ONCE on first use: "fast" when the
-- engine's byteOffset proves it handles a multi-byte needle on a known vector,
-- else "loop" (the original interpreted scan). See qsHttpHeaderEnd.
local sHdrScanMode
-- The optional live WEB EDITOR (Phase C). Turns the served folder read-WRITE from a
-- browser, so it is deliberately locked down: OFF by default; a SodiumXT (Argon2id)
-- edit password; a random per-login session token; and - the hard rule - editing is
-- LAN-ONLY (a request from a non-local peer, or any Tor request, is refused), while
-- the site itself stays publicly shareable. Every write path is confined to the
-- served root by qsEditSafePath (the security linchpin, adversarially golden-tested).
local sEditOn           -- "true" when the editor is enabled for this session
local sEditSalt         -- Argon2id salt for the edit password
local sEditVerify       -- sxSecretBox verifier: proves a login password is correct
local sEditSession      -- the current valid edit-session token (random hex), or empty
local sEditFails        -- array: peer ip -> consecutive failed edit-login count (brute-force throttle)
local sEditLastMs       -- array: peer ip -> the milliseconds of that peer's last login attempt
local sEditGen          -- monotonic edit generation: bumped on every editor write, folded into
                        -- the weak ETag so a live edit invalidates the browser's cached copy
local sHttpEtagSeed     -- per-session nonce in the weak ETag: it changes every launch, so a
                        -- restart never lets a stale same-size cached copy revalidate (304) wrongly
-- Clearweb (direct, non-Tor) web sharing. A plain LiveCode socket HTTP server serves
-- a file/folder to any browser at http://<ip>:<port>/<token>/... . No Cloud Quick Share's
-- libtorrent opens the router port automatically (btMapPort / UPnP-NAT-PMP) and
-- discovers the public IP (the externalIp event), so no manual port forwarding is
-- needed when the router cooperates; the LAN link always works. The <token> (a random
-- capability string) means an open port is not an open directory to port-scanners.
-- Uses LiveCode's own sockets (accept/read/write/close), mirroring OnionXT's proven
-- on-engine idiom. NEEDS AN ON-ENGINE PASS - the socket + UPnP + local-IP layers are
-- the most engine-dependent code here (flagged VERIFY at each site).
local sWebShare         -- "true" while the "Share via web link" toggle is armed
local sCwActive         -- "true" while a clearweb share is live
local sCwKind           -- "file" or "folder"
local sCwRoot           -- the shared folder (no trailing slash), for a folder share
local sCwFilePath       -- the shared file's full path, for a file share
local sCwFileName       -- the shared file's leaf name, for a file share
local sCwName           -- display name (file leaf or folder leaf)
local sCwToken          -- the random capability token that gates every request
local sCwPort           -- the TCP port the listener + the port-map use
local sCwMapId          -- the btMapPort mapping id (0 = none/no UPnP)
local sCwMapped         -- "true" once a portMapped event confirms the router opened it
local sCwExtIp          -- the discovered public IP (from the externalIp event), or empty
local sCwLanIp          -- the best-effort LAN IP for the local link
local sCwLink           -- the primary browser link (for per-row Copy in My Shares)
-- per-connection state, keyed by the LiveCode socket id
local sCwReq            -- array: socket -> accumulated inbound HTTP request bytes
local sCwServed         -- array: socket -> "true" once we have begun answering it
local sCwTxPath         -- array: socket -> disk path of the file being streamed out
local sCwTxPos          -- array: socket -> next byte offset to read (0-based; honours a Range)
local sCwTxRemaining    -- array: socket -> bytes still to send (respects a Range)
local sCwTxName         -- array: socket -> the file's leaf name (for the log)
-- HTTP keep-alive (persistent connections) for the small buffered TEXT responses only;
-- a streamed file still closes its connection (bounding the risk to the framed path).
local sCwKeep           -- array: socket -> "true" if THIS response may keep the connection open
local sCwReqCount       -- array: socket -> requests already served on this connection (cap)
local sCwDeadline       -- array: socket -> the milliseconds of the last activity (idle watchdog)
local sCwMethod         -- array: socket -> the current request's method (HEAD must send no body)
local sCwWriting        -- array: socket -> "true" while a buffered response write is in flight

-- Optional end-to-end encryption (mirrors the channels demo), via SodiumXT
-- (libsodium). A passphrase turns a share into ciphertext under a NEUTRAL name:
-- the swarm only ever sees the .enc blob, the real filename and the Argon2id salt
-- ride inside the share code, and the passphrase (shared separately) is what
-- actually unlocks the bytes. Requires the org.openxtalk.library.sodium extension.
constant kCodePrefix = "BTXQS1:" -- marks an encrypted share code (vs a bare hash)
-- a fixed token sealed with the file key and carried in the share code, so the
-- receiver can verify the passphrase LOCALLY before downloading anything (a wrong
-- passphrase never pulls a useless .enc to disk).
constant kQsVerify = "BTXQSVERIFY"

-- ---- OnionXT (optional Tor anonymity) constants ------------------------------
-- Model C: with the Tor toggle on, the file's bytes ride an OnionXT onion stream
-- (both IPs hidden) and NO torrent is created. Requires SodiumXT + a LOCAL Tor
-- daemon; OnionXT itself is carried in this script (the embed above, since
-- 2026-08-24), so it is never the missing piece. Every ox* call is against
-- OnionXT's public API; verified statically here, needs an on-engine OXT pass
-- with a running Tor daemon (the project convention - see CLAUDE.md and
-- docs/what-it-hides.md).
constant kTorCodePrefix = "BTXTOR1:"   -- marks an anonymous (Tor) share code
constant kOnionMagic = "BTXO"          -- 4 ASCII bytes: file-stream frame sync + go request
constant kOnionVer = 1                 -- stream protocol version
constant kOnionVPort = 80              -- the onion service's advertised virtual port
constant kOnionChunk = 65536           -- 64 KiB: max payload bytes in one data frame
constant kFlagEnc = 1                  -- header flags bit0: payload is a SodiumXT .enc
constant kOnionPumpTick = 15           -- ms between send-pump frames (never a tight loop)
-- Tor-side idle watchdogs. Generous on purpose: circuit rebuilds and relay
-- congestion routinely stall a healthy Tor stream for 30-60+ seconds, and an
-- abort on the anon path is EXPENSIVE - a BTXO transfer has no resume, so a
-- watchdog that fires during an ordinary stall restarts the whole file. These
-- also pace the folder-server reap of dead/silent connections (qsFsWatchdog),
-- so raising them holds junk connections a little longer - the right trade
-- for an onion service, where the user-visible cost of a false abort is far
-- higher than the cost of a parked stream. (The clearweb kCwIdleTimeout below
-- stays short: closing an idle keep-alive is a normal HTTP event a browser
-- recovers from transparently.)
constant kOnionSendTimeout = 90000     -- ms idle watchdog, sender + folder server
constant kOnionRecvTimeout = 120000    -- ms idle watchdog, receiver (waits on the whole Tor path)
constant kOnionPublishTimeout = 90000  -- ms to wait for the onion descriptor to upload
constant kOnionMaxName = 1024          -- reject a header nameLen beyond this (anti-DoS)
constant kOnionMaxTotal = 8589934592   -- 8 GiB payload ceiling; reject a larger header
constant kFsMaxReq = 262144            -- web server: refuse an HTTP request (head + body) > 256 KB
constant kCwTokenBytes = 16            -- clearweb capability token: 16 random bytes (128 bits)
constant kCwMaxKeepAlive = 100         -- max requests served on one kept-alive connection
constant kCwIdleTimeout = 30000        -- ms an idle kept-alive connection is held open, then closed
                                       -- (kept SHORT deliberately, unlike the Tor watchdogs above:
                                       -- a browser reopens a closed keep-alive transparently, and
                                       -- an in-flight stream/write is never reaped - see qsCwWatchdog)
constant kCwMaxConns = 32              -- concurrent clearweb connections (state + a watchdog
                                       -- timer are per-socket, and UPnP exposes the port to the
                                       -- internet - a connect flood must not grow them unboundedly;
                                       -- a browser uses ~6 connections, so 32 is generous)
constant kCwChunk = 262144             -- 256 KiB clearweb file slice: the socket pump is paced by
                                       -- write-completions through the message queue, so bigger
                                       -- slices = fewer round-trips = faster LAN transfers, at a
                                       -- bounded 256 KiB per-connection buffer (Tor keeps the
                                       -- smaller kOnionChunk - its bottleneck is the network)
constant kEditTokenBytes = 24          -- live-editor session token: 24 random bytes (192 bits)
constant kEditVerify = "BTXEDIT1"      -- plaintext sealed under the edit key to prove a login
constant kEditMaxDepth = 32            -- editor file listing: recursion depth ceiling (anti-loop)
constant kEditMaxFileBytes = 262144    -- editor: biggest file it will read/save (256 KB; a save
                                       -- is additionally bounded by kFsMaxReq at the transport)
constant kEditMaxUploadBytes = 1073741824  -- editor: total-size ceiling for a CHUNKED upload
                                       -- (write + appends; 1 GiB - a footgun guard, not a quota)
constant kEditFreeTries = 4            -- editor login: failed attempts allowed before throttling
constant kEditLockBaseMs = 1000        -- editor login: base backoff after the free tries (doubles/fail)
constant kEditLockCapMs = 30000        -- editor login: backoff ceiling (30 s)
constant kEditFailWindowMs = 900000    -- editor login: forget a fail streak after 15 min of quiet
constant kUserRoutesFile = ".qsroutes.json"  -- per-folder API route config (a dotfile: never served)
constant kUserRoutesMax = 100          -- cap on user-declared routes from one config (anti-abuse)
constant kUserRoutesFileMax = 262144   -- cap on the config file we will read (256 KB)
constant kUserBodyMax = 65536          -- cap on one inline route body (64 KB)
constant kRenderMax = 524288           -- cap on one templated body's RENDERED size (512 KB):
                                       -- a token-heavy body x a huge reflected value must not
                                       -- build an unbounded string (memory-amplification guard)
constant kAnonSizeWarn = 268435456     -- 256 MiB: ask (never block) above this, anon path
constant kTorSocksPort = "9050"        -- system/standalone tor
constant kTorControlPort = "9051"
constant kTorSocksPortTB = "9150"      -- Tor Browser
constant kTorControlPortTB = "9151"

-- The user-facing release version: shown in the OS title bar and the startup
-- log line, so a bug report always says which build it came from.
constant kQsAppVersion = "2.0.0"

-- Bump when the set of controls changes; qsBuild makes them afresh on a mismatch, so
-- updating the script in a SAVED stack picks up the new window instead of keeping
-- the old controls around.
constant kQsUiVersion = "ncqs-3"
constant kQsWinWidth = 1040
constant kQsWinHeight = 640
constant kQsRows = 8           -- the most rows of transfers that are drawn at once

-- The web link (qlShare and what follows it).
constant kQlHome = "https://openxtalk.org/quickshare/"
constant kQlMark = "#q1-"
constant kQlLetters = "0123456789abcdefghjkmnpqrstvwxyz"
-- Who is asked "what is my address, seen from outside?" when a direct
-- connection is made. They see that a connection is being set up, not to whom.
constant kQlIce1 = "stun:stun.l.google.com:19302"
constant kQlIce2 = "stun:stun.cloudflare.com:3478"
constant kQlMaxFiles = 5000
constant kQlMaxList = 45000
constant kQlChunk = 49152      -- a piece on the direct way; a message holds 60000 at most
constant kQlBlock = 983040     -- 20 of them: a read, a write, and a piece at the server
constant kQlWindow = 7864320   -- 8 blocks: what may be on its way at once
constant kQlBuffer = 2097152
constant kQlGatherMs = 2500
constant kQlDialMs = 20000
constant kQlNetMs = 45000
constant kQlTries = 2
-- in a browser: where bytes change hands with the page's own script
constant kQlPageUp = "/tmp/nc-up"
constant kQlPageDown = "/tmp/nc-down"
constant kQlPageList = "/tmp/nc-list"

-- ==== THE LOOK ================================================================
-- This app draws its own window instead of wearing the suite's UI kit, because it
-- has to fit a phone held upright as well as a desk, in light and in dark, and the
-- kit is a fixed desktop card (tools/check-ui-kit-drift.py carries the exemption).
--
-- HOW IT WORKS. Every control is made once, by name, in qsBuild (quText, quButton,
-- quField, quShape). After that a PAINT (qsPaint) says for each control it needs
-- what it shows and where (quPut...); whatever a paint does not mention is hidden.
-- So there is one description of each page, it is right at any window size, and
-- nothing has to remember what was on screen before. A control whose description
-- did not change since the last paint is not touched, which keeps a paint cheap.

-- The colours, light and dark, by what they are for.
command quTheme pDark
   if pDark then
      put "17,20,27" into sQuC["page"]
      put "27,31,40" into sQuC["card"]
      put "45,51,64" into sQuC["line"]
      put "237,240,246" into sQuC["ink"]
      put "170,179,196" into sQuC["soft"]
      put "124,134,153" into sQuC["faint"]
      put "64,124,255" into sQuC["accent"]
      put "92,144,255" into sQuC["accentHot"]
      put "46,102,224" into sQuC["accentDown"]
      put "132,172,255" into sQuC["accentInk"]
      put "32,43,71" into sQuC["accentSoft"]
      put "21,24,32" into sQuC["well"]
      put "37,42,53" into sQuC["hot"]
      put "48,54,67" into sQuC["down"]
      put "58,66,82" into sQuC["edge"]
      put "84,205,142" into sQuC["ok"]
      put "24,51,41" into sQuC["okSoft"]
      put "242,184,86" into sQuC["warn"]
      put "56,45,24" into sQuC["warnSoft"]
      put "255,122,122" into sQuC["bad"]
      put "62,33,37" into sQuC["badSoft"]
      put "78,92,124" into sQuC["dash"]
      put "240,243,250" into sQuC["toast"]
      put "24,28,38" into sQuC["toastInk"]
      put "0,0,0" into sQuC["scrim"]
   else
      put "243,245,250" into sQuC["page"]
      put "255,255,255" into sQuC["card"]
      put "226,231,240" into sQuC["line"]
      put "22,28,41" into sQuC["ink"]
      put "84,95,114" into sQuC["soft"]
      put "126,137,156" into sQuC["faint"]
      put "36,99,235" into sQuC["accent"]
      put "58,117,245" into sQuC["accentHot"]
      put "27,82,205" into sQuC["accentDown"]
      put "30,86,214" into sQuC["accentInk"]
      put "233,240,255" into sQuC["accentSoft"]
      put "247,249,252" into sQuC["well"]
      put "240,243,249" into sQuC["hot"]
      put "228,233,243" into sQuC["down"]
      put "210,218,231" into sQuC["edge"]
      put "17,128,74" into sQuC["ok"]
      put "228,246,237" into sQuC["okSoft"]
      put "156,94,0" into sQuC["warn"]
      put "255,244,221" into sQuC["warnSoft"]
      put "200,42,42" into sQuC["bad"]
      put "253,235,235" into sQuC["badSoft"]
      put "170,186,214" into sQuC["dash"]
      put "30,36,50" into sQuC["toast"]
      put "255,255,255" into sQuC["toastInk"]
      put "20,26,40" into sQuC["scrim"]
   end if
   put "255,255,255" into sQuC["white"]
   put empty into sQuWas          -- every colour is new, so every control is
end quTheme

-- The first of these that this computer has. In the browser the page brings
-- Arimo with it, and a name the engine does not know would fall back to a font
-- it draws badly.
function quFaceOf pNames
   local tHave, tName
   put fontNames() into tHave
   set the caseSensitive to false
   repeat for each item tName in pNames
      if tName is among the lines of tHave then
         return tName
      end if
   end repeat
   return empty
end quFaceOf

command quFonts
   set the itemDelimiter to comma
   if qsInBrowser() then
      put "Arimo" into sQuFace
      put "Arimo" into sQuMono
      exit quFonts
   end if
   put quFaceOf("Segoe UI,Helvetica Neue,Inter,Noto Sans,Open Sans,Ubuntu,Cantarell,DejaVu Sans,Liberation Sans,Arial,Helvetica") into sQuFace
   put quFaceOf("Consolas,Menlo,DejaVu Sans Mono,Noto Sans Mono,Liberation Mono,Ubuntu Mono,Courier New,Courier") into sQuMono
end quFonts

-- Sizes by what the text is; a phone's are a little bigger, for a thumb's distance.
function quSize pRole
   local tMore
   put 0 into tMore
   if sQuNarrow then
      put 1 into tMore
   end if
   switch pRole
      case "title"
         return 20 + tMore
      case "head"
         return 15 + tMore
      case "small"
         return 11 + tMore
      case "tiny"
         return 10 + tMore
      case "mono"
         return 12 + tMore
      default
         return 13 + tMore
   end switch
end quSize

-- ---- making controls ------------------------------------------------------------
command quText pName, pRole
   if there is not a field pName then
      create invisible field pName
      set the lockText of field pName to true
      set the traversalOn of field pName to false
      set the opaque of field pName to false
      set the borderWidth of field pName to 0
      set the threeD of field pName to false
      set the showFocusBorder of field pName to false
      set the margins of field pName to "4,7,4,7"
      set the fixedLineHeight of field pName to false
      set the autoHilite of field pName to false
      set the dontWrap of field pName to false
   end if
   put pRole into sQuRole[pName]
   put "x" into sQuAll["field" && pName]
end quText

-- A shape: a rounded box, a line of text's underline, an icon.
command quShape pName
   if there is not a graphic pName then
      create invisible graphic pName
      set the style of graphic pName to "roundRect"
      set the filled of graphic pName to true
      set the lineSize of graphic pName to 0
      set the traversalOn of graphic pName to false
      set the showFocusBorder of graphic pName to false
   end if
   put "x" into sQuAll["graphic" && pName]
end quShape

command quIcon pName
   local tErr
   if there is not a graphic pName then
      create invisible graphic pName
      set the style of graphic pName to "polygon"
      set the filled of graphic pName to false
      set the lineSize of graphic pName to 2
      set the antialiased of graphic pName to true
      set the traversalOn of graphic pName to false
      set the showFocusBorder of graphic pName to false
      try
         set the capStyle of graphic pName to "round"
         set the joinStyle of graphic pName to "round"
      catch tErr
      end try
   end if
   put "x" into sQuAll["graphic" && pName]
end quIcon

command quImage pName
   if there is not an image pName then
      create invisible image pName
      set the borderWidth of image pName to 0
      set the traversalOn of image pName to false
      set the showFocusBorder of image pName to false
   end if
   put "x" into sQuAll["image" && pName]
end quImage

-- A button is four things: its box, its icon, its words, and, on top of all of
-- them and never drawn, the graphic with the button's own name, which is what the
-- mouse finds. pKind: main, plain, quiet, bad, tab, tile, row, scrim, or switch: on
-- or off, a track with a knob in it.
command quButton pName, pKind
   quShape pName & "B"
   if pKind is "switch" then
      quShape pName & "K"
   end if
   quIcon pName & "I"
   quText pName & "T", "body"
   if there is not a graphic pName then
      create invisible graphic pName
      set the style of graphic pName to "rectangle"
      set the filled of graphic pName to true
      set the lineSize of graphic pName to 0
      set the traversalOn of graphic pName to false
      set the showFocusBorder of graphic pName to false
      set the blendLevel of graphic pName to 100
   end if
   put pKind into sQuKind[pName]
   put "x" into sQuAll["graphic" && pName]
end quButton

-- Somewhere to type: a box that lights up when it has the keyboard, the field, and
-- under it the words that show while it is empty.
command quField pName, pRole
   quShape pName & "B"
   quText pName & "H", "body"
   if there is not a field pName then
      create invisible field pName
      set the opaque of field pName to false
      set the borderWidth of field pName to 0
      set the threeD of field pName to false
      set the showFocusBorder of field pName to false
      set the margins of field pName to "4,7,4,7"
      set the fixedLineHeight of field pName to false
      set the traversalOn of field pName to true
      set the dontWrap of field pName to true
   end if
   put pRole into sQuRole[pName]
   put "x" into sQuAll["field" && pName]
end quField

-- More text than fits: the wheel, a finger, or the thin mark at its right edge
-- moves it (quRoll).
command quList pName
   if there is not a field pName then
      create invisible field pName
      set the lockText of field pName to true
      set the traversalOn of field pName to true
      set the opaque of field pName to false
      set the borderWidth of field pName to 0
      set the threeD of field pName to false
      set the showFocusBorder of field pName to false
      set the margins of field pName to "4,7,4,7"
      set the fixedLineHeight of field pName to false
      set the dontWrap of field pName to false
      set the vScrollbar of field pName to false
   end if
   quShape pName & "S"
   put "small" into sQuRole[pName]
   put "x" into sQuAll["field" && pName]
end quList

-- ---- painting ----------------------------------------------------------------------
command quBegin
   put empty into sQuOn
end quBegin

-- Everything this paint did not mention goes away.
command quEnd
   local tWhat
   repeat for each key tWhat in sQuAll
      if sQuOn[tWhat] is empty and sQuVis[tWhat] is not "no" then
         quHide tWhat
      end if
   end repeat
end quEnd

command quHide pWhat
   put "no" into sQuVis[pWhat]
   if word 1 of pWhat is "field" then
      if word 2 of pWhat is word 2 of the focusedObject then
         focus on nothing
      end if
      set the visible of field (word 2 of pWhat) to false
   else if word 1 of pWhat is "image" then
      set the visible of image (word 2 of pWhat) to false
   else
      set the visible of graphic (word 2 of pWhat) to false
   end if
end quHide

command quShow pWhat
   put "x" into sQuOn[pWhat]
   if sQuVis[pWhat] is "yes" then
      exit quShow
   end if
   put "yes" into sQuVis[pWhat]
   if word 1 of pWhat is "field" then
      set the visible of field (word 2 of pWhat) to true
   else if word 1 of pWhat is "image" then
      set the visible of image (word 2 of pWhat) to true
   else
      set the visible of graphic (word 2 of pWhat) to true
   end if
end quShow

-- Words, wrapped to a width. pInk is a colour's name; pHow may hold "bold",
-- "center", "right", "one" (one line, cut short with three dots).
command quPutText pName, pWords, pInk, pHow, pL, pT, pW
   local tSig, tH, tRole, tFont
   put sQuRole[pName] into tRole
   put pWords & numToChar(1) & pInk & "|" & pHow & "|" & pW & "|" & sQuNarrow into tSig
   if sQuWas[pName] is not tSig then
      put tSig into sQuWas[pName]
      put sQuFace into tFont
      if tRole is "mono" then
         put sQuMono into tFont
      end if
      set the textFont of field pName to tFont
      set the textSize of field pName to quSize(tRole)
      if pHow contains "bold" or tRole is "title" or tRole is "head" then
         set the textStyle of field pName to "bold"
      else
         set the textStyle of field pName to "plain"
      end if
      set the foregroundColor of field pName to sQuC[pInk]
      if pHow contains "center" then
         set the textAlign of field pName to "center"
      else if pHow contains "right" then
         set the textAlign of field pName to "right"
      else
         set the textAlign of field pName to "left"
      end if
      set the width of field pName to pW + 4
      if pHow contains "one" then
         set the dontWrap of field pName to true
         quCut pName, pWords, pW + 4
      else
         set the dontWrap of field pName to false
         set the text of field pName to pWords
      end if
      put the formattedHeight of field pName into tH
      put tH into sQuH[pName]
      set the height of field pName to tH
   end if
   set the topLeft of field pName to (pL - 2) & comma & pT
   quShow "field" && pName
end quPutText

-- The same, for whoever puts something under it: the height the words took.
function quTextIn pName, pWords, pInk, pHow, pL, pT, pW
   quPutText pName, pWords, pInk, pHow, pL, pT, pW
   return sQuH[pName]
end quTextIn

-- As much of the words as fits one line, and three dots for the rest.
command quCut pName, pWords, pW
   local tLo, tHi, tMid
   set the text of field pName to pWords
   if the formattedWidth of field pName <= pW then
      exit quCut
   end if
   put 0 into tLo
   put the number of chars of pWords into tHi
   repeat while tLo < tHi
      put (tLo + tHi + 1) div 2 into tMid
      set the text of field pName to char 1 to tMid of pWords & "..."
      if the formattedWidth of field pName <= pW then
         put tMid into tLo
      else
         put tMid - 1 into tHi
      end if
   end repeat
   set the text of field pName to char 1 to tLo of pWords & "..."
end quCut

-- How wide some words are in that control's type.
function quWide pName, pWords, pBold
   local tSize, tKey
   put quSize(sQuRole[pName]) into tSize
   put qsHexKey(pWords) & tSize & pBold into tKey
   if sQuW[tKey] is empty then
      set the textFont of field pName to sQuFace
      set the textSize of field pName to tSize
      if pBold then
         set the textStyle of field pName to "bold"
      else
         set the textStyle of field pName to "plain"
      end if
      set the dontWrap of field pName to true
      set the text of field pName to pWords
      put the formattedWidth of field pName into sQuW[tKey]
      put empty into sQuWas[pName]
   end if
   return sQuW[tKey]
end quWide

-- A box. pFill and pEdge are colours' names, or empty for none.
command quPutBox pName, pFill, pEdge, pRound, pL, pT, pR, pB
   local tSig
   put pFill & "|" & pEdge & "|" & pRound into tSig
   if sQuWas[pName] is not tSig then
      put tSig into sQuWas[pName]
      set the roundRadius of graphic pName to pRound
      if pFill is empty then
         set the filled of graphic pName to false
      else
         set the filled of graphic pName to true
         set the backgroundColor of graphic pName to sQuC[pFill]
      end if
      if pEdge is empty then
         set the lineSize of graphic pName to 0
      else
         set the lineSize of graphic pName to 1
         set the foregroundColor of graphic pName to sQuC[pEdge]
      end if
   end if
   set the rect of graphic pName to round(pL) & comma & round(pT) & comma & round(pR) & comma & round(pB)
   quShow "graphic" && pName
end quPutBox

command quPutIcon pName, pIcon, pInk, pSize, pL, pT
   local tSig, tPoints
   put pIcon & "|" & pInk & "|" & pSize & "|" & round(pL) & "|" & round(pT) into tSig
   if sQuWas[pName] is not tSig then
      put tSig into sQuWas[pName]
      set the foregroundColor of graphic pName to sQuC[pInk]
      set the points of graphic pName to quPoints(pIcon, pSize, round(pL), round(pT))
   end if
   quShow "graphic" && pName
end quPutIcon

-- The state of a button ("on": this tab, this choice; "off": it cannot be pressed
-- now) and where it goes. Everything about it is kept, so that the mouse passing
-- over can paint it again alone.
command quPutButton pName, pWords, pIcon, pState, pL, pT, pR, pB
   local tA
   put pWords into tA["words"]
   put pIcon into tA["icon"]
   put pState into tA["state"]
   put round(pL) into tA["l"]
   put round(pT) into tA["t"]
   put round(pR) into tA["r"]
   put round(pB) into tA["b"]
   put tA into sQuBtn[pName]
   quDrawButton pName
   quShow "graphic" && pName & "B"
   quShow "graphic" && pName
end quPutButton

command quDrawButton pName
   local tA, tFill, tEdge, tInk, tRound, tKind, tW, tX, tY, tH, tIcon, tBold, tSize, tSig
   put sQuBtn[pName] into tA
   put sQuKind[pName] into tKind
   if tKind is "switch" then
      exit quDrawButton              -- its look is its state, whatever the mouse does
   end if
   if tKind is "scrim" then
      quPutBox pName & "B", "scrim", empty, 0, tA["l"], tA["t"], tA["r"], tA["b"]
      set the blendLevel of graphic (pName & "B") to 55
      set the rect of graphic pName to tA["l"] & comma & tA["t"] & comma & tA["r"] & comma & tA["b"]
      exit quDrawButton
   end if
   put empty into tEdge
   put 9 into tRound
   put 18 into tSize
   put "bold" into tBold
   switch tKind
      case "main"
         put "accent" into tFill
         put "white" into tInk
         if sQuHot is pName then
            put "accentHot" into tFill
         end if
         if sQuDown is pName then
            put "accentDown" into tFill
         end if
         if tA["state"] is "off" then
            put "down" into tFill
            put "faint" into tInk
         end if
         break
      case "plain"
         put "card" into tFill
         put "edge" into tEdge
         put "ink" into tInk
         if sQuHot is pName then
            put "hot" into tFill
         end if
         if sQuDown is pName then
            put "down" into tFill
         end if
         if tA["state"] is "off" then
            put "faint" into tInk
         end if
         break
      case "bad"
         put "card" into tFill
         put "edge" into tEdge
         put "bad" into tInk
         if sQuHot is pName then
            put "badSoft" into tFill
         end if
         break
      case "tab"
         put empty into tFill
         put "soft" into tInk
         if sQuHot is pName then
            put "ink" into tInk
         end if
         if tA["state"] is "on" then
            put "card" into tFill
            put "line" into tEdge
            put "ink" into tInk
         end if
         break
      case "tile"
         put "card" into tFill
         put "edge" into tEdge
         put "soft" into tInk
         if sQuHot is pName then
            put "hot" into tFill
         end if
         if tA["state"] is "on" then
            put "accentSoft" into tFill
            put "accent" into tEdge
            put "accentInk" into tInk
         end if
         if tA["state"] is "off" then
            put "faint" into tInk
         end if
         break
      case "row"
         put empty into tFill
         put "ink" into tInk
         put 12 into tRound
         if sQuHot is pName then
            put "hot" into tFill
         end if
         break
      default
         -- quiet: no box until the mouse is over it
         put empty into tFill
         put "soft" into tInk
         if sQuHot is pName then
            put "hot" into tFill
            put "ink" into tInk
         end if
         if sQuDown is pName then
            put "down" into tFill
         end if
         if tA["state"] is "on" then
            put "accentInk" into tInk
         end if
         if tA["state"] is "off" then
            put "faint" into tInk
            put empty into tFill
         end if
   end switch
   quPutBox pName & "B", tFill, tEdge, tRound, tA["l"], tA["t"], tA["r"], tA["b"]
   put "white" into tIcon
   if tInk is not "white" then
      put tInk into tIcon
   end if
   put tA["b"] - tA["t"] into tH
   if tA["words"] is empty and tA["icon"] is empty then
      get empty
   else if tA["words"] is empty then
      quPutIcon pName & "I", tA["icon"], tIcon, tSize, tA["l"] + (tA["r"] - tA["l"] - tSize) / 2, tA["t"] + (tH - tSize) / 2
   else
      put quWide(pName & "T", tA["words"], true) into tW
      if tA["icon"] is empty then
         put tA["l"] + max(4, (tA["r"] - tA["l"] - tW) / 2) into tX
      else
         put tA["l"] + max(4, (tA["r"] - tA["l"] - tW - tSize - 8) / 2) into tX
         quPutIcon pName & "I", tA["icon"], tIcon, tSize, tX, tA["t"] + (tH - tSize) / 2
         add tSize + 8 to tX
      end if
      quPutText pName & "T", tA["words"], tInk, "bold one", round(tX), -200, min(tW - 4, tA["r"] - tX - 2)
      set the top of field (pName & "T") to round(tA["t"] + (tH - sQuH[pName & "T"]) / 2)
   end if
   set the rect of graphic pName to tA["l"] & comma & tA["t"] & comma & tA["r"] & comma & tA["b"]
end quDrawButton

-- A box to type in. pHint shows while it is empty.
command quPutField pName, pHint, pInk, pL, pT, pR, pB
   local tSig, tH, tEdge, tTop, tFont
   put "edge" into tEdge
   if sQuFocus is pName then
      put "accent" into tEdge
   end if
   quPutBox pName & "B", "well", tEdge, 9, pL, pT, pR, pB
   put pInk & "|" & sQuNarrow & "|" & (pR - pL) into tSig
   if sQuWas[pName] is not tSig then
      put tSig into sQuWas[pName]
      put sQuFace into tFont
      if sQuRole[pName] is "mono" then
         put sQuMono into tFont
      end if
      set the textFont of field pName to tFont
      set the textSize of field pName to quSize(sQuRole[pName])
      set the foregroundColor of field pName to sQuC[pInk]
      set the hiliteColor of field pName to sQuC["accent"]
   end if
   set the width of field pName to pR - pL - 24
   quPutText pName & "H", pHint, "faint", "one", pL + 14, -200, pR - pL - 28
   put sQuH[pName & "H"] into tH
   put round((pT + pB - tH) / 2) into tTop
   set the rect of field pName to (pL + 12) & comma & tTop & comma & (pR - 12) & comma & (tTop + tH)
   if field pName is empty then
      set the top of field (pName & "H") to tTop
   end if
   quShow "field" && pName
end quPutField

command quPutSwitch pName, pWords, pOn, pL, pT, pR
   local tTrack, tH
   put "edge" into tTrack
   if pOn then
      put "accent" into tTrack
   end if
   quPutBox pName & "B", tTrack, empty, 22, pL, pT + 5, pL + 40, pT + 27
   if pOn then
      quPutBox pName & "K", "white", empty, 18, pL + 20, pT + 7, pL + 38, pT + 25
   else
      quPutBox pName & "K", "white", empty, 18, pL + 2, pT + 7, pL + 20, pT + 25
   end if
   put quTextIn(pName & "T", pWords, "ink", "one", pL + 52, -200, pR - pL - 54) into tH
   set the top of field (pName & "T") to round(pT + 16 - tH / 2)
   put "x" into sQuBtn[pName]["state"]
   set the rect of graphic pName to round(pL) & comma & round(pT) & comma & round(min(pR, pL + 60 + the formattedWidth of field (pName & "T"))) & comma & round(pT + 32)
   quShow "graphic" && pName
end quPutSwitch

-- A bar that fills up. pPart in percent; empty for "going, but nobody knows how far".
command quPutBar pTrack, pFill, pPart, pL, pT, pR
   local tPart
   put pPart into tPart
   if tPart is not a number then
      put 0 into tPart
   end if
   quPutBox pTrack, "down", empty, 6, pL, pT, pR, pT + 6
   if tPart > 0 then
      quPutBox pFill, "accent", empty, 6, pL, pT, pL + max(6, (pR - pL) * min(100, tPart) / 100), pT + 6
   end if
end quPutBar

-- pText empty: the field keeps what it holds. pTab: where a second column starts.
command quPutList pName, pText, pL, pT, pR, pB, pTab
   local tSig
   put sQuNarrow & "|" & pTab into tSig
   if sQuWas[pName] is not tSig then
      put tSig into sQuWas[pName]
      set the textFont of field pName to sQuFace
      set the textSize of field pName to quSize("small")
      set the foregroundColor of field pName to sQuC["soft"]
      set the hiliteColor of field pName to sQuC["accent"]
      if pTab is not empty then
         set the tabStops of field pName to round(pTab)
         set the dontWrap of field pName to true
      end if
   end if
   if pText is not empty and field pName is not pText then
      put pText into field pName
   end if
   set the rect of field pName to round(pL) & comma & round(pT) & comma & round(pR - 10) & comma & round(pB)
   quShow "field" && pName
   put round(pL) & comma & round(pT) & comma & round(pR) & comma & round(pB) into sQuList[pName]
   quListMark pName
end quPutList

-- The mark that shows where in the list one is; there is none when all of it fits.
command quListMark pName
   local tAll, tSee, tLong, tAt, tWas, tR, tT
   put the formattedHeight of field pName into tAll
   put the height of field pName into tSee
   if tAll <= tSee + 2 then
      set the vScroll of field pName to 0
      quHide "graphic" && pName & "S"
      put empty into sQuOn["graphic" && pName & "S"]
      exit quListMark
   end if
   put max(28, tSee * tSee / tAll) into tLong
   put (tSee - tLong) * min(1, the vScroll of field pName / (tAll - tSee)) into tAt
   put the itemDelimiter into tWas
   set the itemDelimiter to comma
   put item 3 of sQuList[pName] into tR
   put item 2 of sQuList[pName] into tT
   set the itemDelimiter to tWas
   quPutBox pName & "S", "dash", empty, 6, tR - 8, tT + tAt, tR - 2, tT + tAt + tLong
end quListMark

command quRoll pName, pTo
   set the vScroll of field pName to round(max(0, min(pTo, the formattedHeight of field pName - the height of field pName)))
   quListMark pName
end quRoll

-- The list that is on screen under a point, or empty.
function quListAt pLoc
   local tName
   repeat for each key tName in sQuList
      if sQuVis["field" && tName] is "yes" and pLoc is within sQuList[tName] then
         return tName
      end if
   end repeat
   return empty
end quListAt

-- A list is being moved: by its mark, or by a finger on its text.
command quDragStart pName, pMark
   put pName into sQuDrag["list"]
   put pMark into sQuDrag["mark"]
   put the mouseV into sQuDrag["y"]
   put the vScroll of field pName into sQuDrag["at"]
end quDragStart

command quDragMove
   local tName, tAll, tSee, tBy
   put sQuDrag["list"] into tName
   if tName is empty then
      exit quDragMove
   end if
   put the mouseV - sQuDrag["y"] into tBy
   if sQuDrag["mark"] is true then
      put the formattedHeight of field tName into tAll
      put the height of field tName into tSee
      put tBy * (tAll - tSee) / max(1, tSee - max(28, tSee * tSee / tAll)) into tBy
   else
      put 0 - tBy into tBy
   end if
   quRoll tName, sQuDrag["at"] + tBy
end quDragMove

-- ---- the icons ---------------------------------------------------------------------
-- Drawn on a square of 20 by 20: lines ("x,y x,y ..."), circles ("o x,y,r") and
-- parts of circles ("a x,y,r,from,to", in degrees from the right, the way a clock
-- runs), one shape to a semicolon.
function quIconPath pIcon
   switch pIcon
      case "up"
         return "10,16 10,4;4,10 10,4 16,10"
      case "down"
         return "10,4 10,16;4,10 10,16 16,10"
      case "upload"
         return "10,13 10,3;6,7 10,3 14,7;3,12 3,17 17,17 17,12"
      case "download"
         return "10,3 10,13;6,9 10,13 14,9;3,12 3,17 17,17 17,12"
      case "link"
         return "8,12 12,8;9,6 11,4 13,3 15,3 17,5 17,7 16,9 14,11;11,14 9,16 7,17 5,17 3,15 3,13 4,11 6,9"
      case "code"
         return "3,7 17,7;3,13 17,13;8,3 6,17;14,3 12,17"
      case "shield"
         return "10,2 16,5 16,10 14,14 10,18 6,14 4,10 4,5 10,2;7,10 9,12 13,8"
      case "screen"
         return "2,4 18,4 18,14 2,14 2,4;7,18 13,18;10,14 10,18"
      case "copy"
         return "7,7 17,7 17,17 7,17 7,7;4,13 3,13 3,3 13,3 13,4"
      case "folder"
         return "2,16 2,4 8,4 10,7 18,7 18,16 2,16"
      case "file"
         return "4,2 12,2 16,6 16,18 4,18 4,2;12,2 12,6 16,6"
      case "files"
         return "7,2 13,2 17,6 17,14 7,14 7,2;13,2 13,6 17,6;4,6 4,18 13,18"
      case "close"
         return "5,5 15,15;15,5 5,15"
      case "check"
         return "4,10 8,14 16,6"
      case "lock"
         return "4,9 16,9 16,17 4,17 4,9;7,9 7,6;a 10,6,3,180,360;13,6 13,9"
      case "settings"
         return "3,6 5,6;o 7,6,2;9,6 17,6;3,14 11,14;o 13,14,2;15,14 17,14"
      case "help"
         return "o 10,10,8;a 10,8,2,180,390;12,9 10,11 10,12;10,14 10,15"
      case "log"
         return "3,5 17,5;3,10 17,10;3,15 11,15"
      case "share"
         return "o 15,5,2;o 5,10,2;o 15,15,2;7,9 13,6;7,11 13,14"
      case "paste"
         return "6,4 4,4 4,18 16,18 16,4 14,4;7,2 13,2 13,6 7,6 7,2"
      case "again"
         return "a 10,10,7,300,600;17,3 17,8 12,8"
      case "back"
         return "12,4 6,10 12,16"
      case "plane"
         return "2,10 18,2 14,18 9,12 2,10;9,12 18,2"
      case "dot"
         return "o 10,10,3"
      case "edit"
         return "3,17 4,13 13,4 16,7 7,16 3,17"
      case "globe"
         return "o 10,10,8;2,10 18,10;10,2 7,6 7,14 10,18 13,14 13,6 10,2"
      case "wait"
         return "o 10,10,8;10,5 10,10 13,12"
      default
         return "5,10 15,10"
   end switch
end quIconPath

function quPoints pIcon, pSize, pL, pT
   local tOut, tPart, tPair, tX, tY, tR, tA, tB, tStep, tScale, tKey, tAng, tPts
   put pIcon & "|" & pSize into tKey
   if sQuPts[tKey] is empty then
      put pSize / 20 into tScale
      put empty into tOut
      set the itemDelimiter to ";"
      repeat for each item tPart in quIconPath(pIcon)
         set the itemDelimiter to comma
         if word 1 of tPart is "o" or word 1 of tPart is "a" then
            put word 2 of tPart into tPair
            put item 1 of tPair into tX
            put item 2 of tPair into tY
            put item 3 of tPair into tR
            put 0 into tA
            put 360 into tB
            if word 1 of tPart is "a" then
               put item 4 of tPair into tA
               put item 5 of tPair into tB
            end if
            put max(6, round((tB - tA) / 15)) into tStep
            repeat with tAng = 0 to tStep
               put (tA + (tB - tA) * tAng / tStep) * pi / 180 into tPts
               put round((tX + tR * cos(tPts)) * tScale) & comma & round((tY + tR * sin(tPts)) * tScale) & return after tOut
            end repeat
         else
            repeat for each word tPair in tPart
               put round((item 1 of tPair) * tScale) & comma & round((item 2 of tPair) * tScale) & return after tOut
            end repeat
         end if
         put return after tOut
         set the itemDelimiter to ";"
      end repeat
      delete char -2 to -1 of tOut
      put tOut into sQuPts[tKey]
   end if
   put empty into tOut
   set the itemDelimiter to comma
   repeat for each line tPair in sQuPts[tKey]
      if tPair is empty then
         put return after tOut
      else
         put (item 1 of tPair + pL) & comma & (item 2 of tPair + pT) & return after tOut
      end if
   end repeat
   delete char -1 of tOut
   return tOut
end quPoints
-- ==== end of THE LOOK ============================================================

-- ---- lifecycle ---------------------------------------------------------------
-- Build in preOpenStack, BEFORE the window is shown, so a first open (or a
-- kQsUiVersion rebuild) never flashes an unstyled or mis-sized window; the
-- session then starts in openStack once the window is up. qsBuild is ALSO the
-- first thing qsStart does (belt and suspenders): OXT sends openStack - but NOT
-- preOpenStack - when the stack SCRIPT is (re)compiled (the paste-into-stack-
-- script flow in HOW TO USE), so building only in preOpenStack would start the
-- poll/refresh loops against a UI that was never built. qsBuild is idempotent,
-- so preOpenStack builds it flash-free and qsStart's call is then a no-op.
on preOpenStack
   qsWebFonts
   qsBuild
end preOpenStack

on openStack
   qsWebWindow
   qsStart
   -- LAST, not first: the check reads the state qsStart establishes.
   qsScRun
end openStack

on closeStack
   qsStop
end closeStack

-- A standalone quits via shutdownRequest (Cmd-Q / Alt-F4 / Dock quit) WITHOUT
-- a guaranteed closeStack first - and the session MUST be stopped cleanly
-- either way (pause -> flush resume data -> join the engine threads; tear down
-- Tor and the web listener; delete temp .enc files). qsStop is idempotent, so
-- arriving here after closeStack already ran is a safe no-op.
on shutdownRequest
   qsStop
   pass shutdownRequest
end shutdownRequest

on resumeStack
   -- the window came back to the front: a link or a code may be waiting on the
   -- clipboard (the classic receive flow is copy in chat -> switch to the app)
   qsClipboardSuggest
   pass resumeStack
end resumeStack

on resizeStack
   qsPaint
   pass resizeStack
end resizeStack

-- The system changed between light and dark.
on systemAppearanceChanged
   qsLook
   qsPaint
   pass systemAppearanceChanged
end systemAppearanceChanged

-- ---- OS file drag-and-drop ---------------------------------------------------
-- These bubble up from whatever control is under the pointer to this stack
-- script, so a drop anywhere on the window works. The two Choose buttons are the
-- guaranteed way if a platform does not deliver OS file drops. (In a browser the
-- page takes the drop itself: web/index.html.)
on dragEnter
   set the acceptDrop to true
   qsDragPaint true
end dragEnter

on dragMove
   set the acceptDrop to true
end dragMove

on dragLeave
   qsDragPaint false
end dragLeave

on dragDrop
   local tFiles
   put the dragData["files"] into tFiles
   if tFiles is empty then
      -- some platforms/drops deliver a lone path as "text" rather than "files"
      put the dragData["text"] into tFiles
   end if
   put false into sUi["drag"]
   if tFiles is empty then
      -- NEVER swallow a drop silently: OS file-drop delivery is occasionally flaky,
      -- so say so and point at the way that always works.
      qsSay "That drop did not come through. Use the Choose buttons instead.", "bad"
      exit dragDrop
   end if
   if qsLooksLikeLink(tFiles) or qsLooksLikeCode(tFiles) then
      qsTakeText tFiles          -- a link dragged in from somewhere
      exit dragDrop
   end if
   qsShareFiles tFiles
end dragDrop

command qsDragPaint pOn
   if sUi["drag"] is not pOn then
      put pOn into sUi["drag"]
      if pOn then
         put "send" into sUi["page"]
         put empty into sUi["made"]
         put empty into sUi["sheet"]
      end if
      qsPaint
   end if
end qsDragPaint

-- ---- the mouse ------------------------------------------------------------------
-- Everything that can be pressed is a graphic nobody sees with the button's own
-- name (quButton), so these see one name whatever part of it the mouse is on.
on mouseEnter
   local tName
   put the short name of the target into tName
   if sQuBtn[tName] is an array and not sUi["touch"] then
      put tName into sQuHot
      quDrawButton tName
      if sQuBtn[tName]["state"] is not "off" then
         set the lockCursor to true
         set the cursor to hand
      end if
   end if
   pass mouseEnter
end mouseEnter

on mouseLeave
   qsCoolDown
   pass mouseLeave
end mouseLeave

command qsCoolDown
   local tWas
   put sQuHot into tWas
   put empty into sQuHot
   put empty into sQuDown
   set the lockCursor to false
   if tWas is not empty and sQuBtn[tWas] is an array and sQuVis["graphic" && tWas] is "yes" then
      quDrawButton tWas
   end if
end qsCoolDown

on mouseDown pButton
   local tName
   put the short name of the target into tName
   if sQuBtn[tName] is an array and pButton is not 3 then
      put tName into sQuDown
      quDrawButton tName
      exit mouseDown
   end if
   if quListAt(the mouseLoc) is not empty and (sUi["touch"] or tName is (quListAt(the mouseLoc) & "S")) then
      quDragStart quListAt(the mouseLoc), (tName is (quListAt(the mouseLoc) & "S"))
      exit mouseDown
   end if
   if sUi["sheet"] is empty and sQuFocus is not empty and there is not a field sQuFocus then
      put empty into sQuFocus
   end if
   if word 1 of the target is not "field" then
      focus on nothing
   end if
   pass mouseDown
end mouseDown

on mouseMove pX, pY
   if sQuDrag["list"] is not empty then
      quDragMove
   end if
   pass mouseMove
end mouseMove

on mouseUp pButton
   local tName, tWas
   put empty into sQuDrag
   put the short name of the target into tName
   put sQuDown into tWas
   put empty into sQuDown
   if sQuBtn[tName] is not an array or pButton is 3 then
      pass mouseUp
   end if
   if tName is not tWas then
      exit mouseUp
   end if
   if sQuBtn[tName]["state"] is "off" then
      quDrawButton tName
      exit mouseUp
   end if
   if sUi["touch"] then
      put empty into sQuHot
   end if
   quDrawButton tName
   qsPress tName
end mouseUp

on mouseRelease
   local tWas
   put empty into sQuDrag
   put sQuDown into tWas
   put empty into sQuDown
   if tWas is not empty and sQuBtn[tWas] is an array then
      quDrawButton tWas
   end if
   pass mouseRelease
end mouseRelease

on mouseDoubleUp
   mouseUp 1
end mouseDoubleUp

-- ---- the keyboard ------------------------------------------------------------------
on focusIn
   qsFocusPaint the short name of the target
   pass focusIn
end focusIn

on openField
   qsFocusPaint the short name of the target
   pass openField
end openField

on closeField
   qsFocusPaint empty
   pass closeField
end closeField

on exitField
   qsFocusPaint empty
   pass exitField
end exitField

on focusOut
   qsFocusPaint empty
   pass focusOut
end focusOut

command qsFocusPaint pName
   local tWas
   put sQuFocus into tWas
   put pName into sQuFocus
   if tWas is not empty and there is a graphic (tWas & "B") then
      set the foregroundColor of graphic (tWas & "B") to sQuC["edge"]
      put empty into sQuWas[tWas & "B"]
   end if
   if pName is not empty and there is a graphic (pName & "B") then
      set the foregroundColor of graphic (pName & "B") to sQuC["accent"]
      put empty into sQuWas[pName & "B"]
   end if
end qsFocusPaint

-- Typing changes what a page shows: a code that is locked asks for its passphrase.
on textChanged
   if the short name of the target is "qsRecvCode" then
      put empty into sUi["why"]
   end if
   qsPaint
   pass textChanged
end textChanged

-- Return ACTS instead of putting a new line into a one-line field (a stray new
-- line would silently become part of a passphrase, and its key would never match).
on returnInField
   qsEnterKey the short name of the target
end returnInField

on enterInField
   qsEnterKey the short name of the target
end enterInField

command qsEnterKey pName
   switch pName
      case "qsRecvCode"
         qsPress "qsGet"
         break
      case "qsRecvPass"
         if sUi["got"] is not empty then
            qsPress "qsUnlock"
         else
            qsPress "qsGet"
         end if
         break
      case "qsHomeField"
         qsPress "qsHomeCheck"
         break
   end switch
end qsEnterKey

on tabKey
   local tErr
   try
      if the shiftKey is down then
         focus on nothing
      else
         pass tabKey
      end if
   catch tErr
   end try
end tabKey

on returnKey
   if sUi["sheet"] is "ask" then
      qsPress "qsAskYes"
   else
      pass returnKey
   end if
end returnKey

on escapeKey
   if sUi["sheet"] is not empty then
      qsSheet empty
   else
      focus on nothing
   end if
end escapeKey

-- Paste with nothing chosen to paste into: a link, most likely.
on pasteKey
   local tText, tErr
   if word 1 of the focusedObject is "field" and word 2 of the focusedObject is not empty and sQuFocus is not empty then
      pass pasteKey
   end if
   try
      put qsTrim(the clipboardData["text"]) into tText
   catch tErr
      put empty into tText
   end try
   if tText is not empty then
      qsTakeText tText
   end if
end pasteKey

-- The wheel, over whatever can be moved.
on rawKeyDown pCode
   local tList, tBy
   if pCode is 65308 or pCode is 65309 then
      put 1 into tBy
      if pCode is 65308 then
         put -1 into tBy
      end if
      put quListAt(the mouseLoc) into tList
      if tList is not empty then
         quRoll tList, the vScroll of field tList + 42 * tBy
         exit rawKeyDown
      end if
      if sUi["sheet"] is empty and qsOverRows() then
         qsScrollRows tBy
         exit rawKeyDown
      end if
   end if
   pass rawKeyDown
end rawKeyDown

function qsOverRows
   if sUi["rowsRect"] is empty then
      return false
   end if
   return (the mouseLoc is within sUi["rowsRect"])
end qsOverRows

command qsScrollRows pBy
   local tWas
   put sUi["rowTop"] into tWas
   put max(1, min(sUi["rowTop"] + pBy, max(1, sUi["rowN"] - sUi["rowFit"] + 1))) into sUi["rowTop"]
   if sUi["rowTop"] is not tWas then
      qsPaint
   end if
end qsScrollRows

-- ---- what each button does ---------------------------------------------------------
command qsPress pName
   local tRow, tAct
   if char 1 to 3 of pName is "qsR" and char 4 of pName is an integer then
      put sRows[sUi["rowTop"] + char 4 of pName - 1]["id"] into tRow
      put char 5 to -1 of pName into tAct
      if tRow is not empty then
         qsRowDo tRow, tAct
      end if
      exit qsPress
   end if
   switch pName
      case "qsTabSend"
         qsGoPage "send"
         break
      case "qsTabGet"
         qsGoPage "get"
         break
      case "qsTabMoves"
         qsGoPage "moves"
         break
      case "qsMethodLink"
         qsSetMethod "link"
         break
      case "qsMethodCode"
         qsSetMethod "code"
         break
      case "qsMethodTor"
         qsSetMethod "tor"
         break
      case "qsMethodWeb"
         qsSetMethod "web"
         break
      case "qsChooseFile"
         qsChooseFile
         break
      case "qsChooseFolder"
         qsChooseFolder
         break
      case "qsLockSwitch"
         put (not (sUi["lock"] is true)) into sUi["lock"]
         if sUi["lock"] and field "qsSendPass" is empty then
            qsSuggestPass
         end if
         qsPaint
         break
      case "qsPassSuggest"
         qsSuggestPass
         break
      case "qsWebCheck"
         qsToggleWeb
         break
      case "qsEditToggle"
         qsToggleEdit
         break
      case "qsCopy"
         qsCopyMade "code", "qsCopy"
         break
      case "qsShareOut"
         qsShareOut
         break
      case "qsCopyAlt"
         qsCopyMade "alt", "qsCopyAlt"
         break
      case "qsCopyPass"
         qsCopyMade "pass", "qsCopyPass"
         break
      case "qsMore"
         put empty into sUi["made"]
         qsPaint
         break
      case "qsMadeStop"
         qsRowDo sUi["made"], "Stop"
         break
      case "qsGet"
         qsGetFile
         break
      case "qsPaste"
         qsPasteIn
         break
      case "qsUnlock"
         qsUnlockOffer
         break
      case "qsTake"
         qlWant sUi["got"]
         qsPaint
         break
      case "qsLeave"
         qsLeaveOffer
         break
      case "qsShow"
         qsShowFile sQl[sUi["got"]]["saved"]
         break
      case "qsSaveAgain"
         get qsJs("window.nc.again('" & sUi["got"] & "');''")
         break
      case "qsRowsFolder"
      case "qsFolderOpen"
         qsOpenSaveFolder
         break
      case "qsRowsUp"
         qsScrollRows -1
         break
      case "qsRowsDown"
         qsScrollRows 1
         break
      case "qsSettings"
         qsSheet "settings"
         break
      case "qsHelp"
         qsSheet "help"
         break
      case "qsActivity"
      case "qsActivity2"
         qsSheet "log"
         break
      case "qsScrim"
      case "qsSheetX"
         qsSheet empty
         break
      case "qsFolderSet"
      case "qsFolderSet2"
         qsChooseSaveFolder
         break
      case "qsLookAuto"
         qsSetLook "auto"
         break
      case "qsLookLight"
         qsSetLook "light"
         break
      case "qsLookDark"
         qsSetLook "dark"
         break
      case "qsRelaySwitch"
         if sPref["relay"] is "false" then
            put "true" into sPref["relay"]
         else
            put "false" into sPref["relay"]
         end if
         qsSavePrefs
         qsPaint
         break
      case "qsHomeCheck"
         qsCheckHome
         break
      case "qsLogCopy"
         set the clipboardData["text"] to field "qsLog"
         qsSay "The activity log is on the clipboard.", "ok"
         break
      case "qsAskYes"
         qsAskDone
         break
      case "qsAskNo"
         qsSheet empty
         break
   end switch
end qsPress

command qsGoPage pPage
   put pPage into sUi["page"]
   qsPaint
end qsGoPage

-- ---- building it (once; again when kQsUiVersion moved on) ----------------------------
command qsBuild
   local tI
   -- the look and its bookkeeping are this session's, the controls the stack's
   if sQuFace is empty then
      quFonts
      qsLoadPrefs
      qsStartUi
      qsLook
   end if
   if sUi["built"] is kQsUiVersion then
      exit qsBuild
   end if
   lock screen
   -- (making a control tells every script about it, which takes far longer than
   -- making it)
   lock messages
   if the uUiVersion of this stack is not kQsUiVersion then
      qsClearGeneratedUI
      set the title of this stack to "No Cloud Quick Share"
      set the resizable of this stack to true
      set the minWidth of this stack to 360
      set the minHeight of this stack to 540
      if not qsInBrowser() then
         set the width of this stack to kQsWinWidth
         set the height of this stack to kQsWinHeight
         set the loc of this stack to the screenLoc
      end if
   end if
   -- the header
   quShape "qsLogoB"
   quIcon "qsLogo"
   quText "qsName", "head"
   quShape "qsChipB"
   quShape "qsChipI"
   quText "qsChipT", "small"
   quButton "qsActivity", "quiet"
   quButton "qsHelp", "quiet"
   quButton "qsSettings", "quiet"
   -- the two cards, and the tabs
   quShape "qsCard"
   quShape "qsTabsB"
   quButton "qsTabSend", "tab"
   quButton "qsTabGet", "tab"
   quButton "qsTabMoves", "tab"
   -- SEND: how, and what
   quButton "qsMethodLink", "tile"
   quButton "qsMethodCode", "tile"
   quButton "qsMethodTor", "tile"
   quButton "qsMethodWeb", "tile"
   quText "qsMethodSay", "small"
   quShape "qsDrop"
   quShape "qsDropRing"
   quIcon "qsDropIcon"
   quText "qsDropHead", "head"
   quText "qsDropSay", "small"
   quButton "qsChooseFile", "main"
   quButton "qsChooseFolder", "plain"
   quButton "qsLockSwitch", "switch"
   quField "qsSendPass", "body"
   quButton "qsPassSuggest", "plain"
   quText "qsLockSay", "small"
   quButton "qsWebCheck", "switch"
   quButton "qsEditToggle", "switch"
   quField "qsEditPass", "body"
   -- SEND: it is ready
   quShape "qsMadeTile"
   quIcon "qsMadeIcon"
   quText "qsMadeName", "strong"
   quText "qsMadeSize", "small"
   quText "qsMadeHead", "title"
   quShape "qsCodeB"
   quText "qsCode", "mono"
   quButton "qsCopy", "main"
   quButton "qsShareOut", "plain"
   quShape "qsQrB"
   quImage "qsQr"
   quText "qsMadeSay", "body"
   quShape "qsMadeDot"
   quText "qsMadeWho", "strong"
   quShape "qsMadeBar"
   quShape "qsMadeFill"
   quText "qsMadeNote", "small"
   quShape "qsMadePassB"
   quIcon "qsMadePassI"
   quText "qsMadePass", "small"
   quButton "qsCopyPass", "plain"
   quText "qsMadeAlt", "small"
   quButton "qsCopyAlt", "plain"
   quButton "qsMore", "plain"
   quButton "qsMadeStop", "bad"
   -- RECEIVE: what
   quText "qsGetHead", "title"
   quText "qsGetSay", "body"
   quField "qsRecvCode", "body"
   quButton "qsPaste", "plain"
   quButton "qsGet", "main"
   quText "qsGetWhy", "small"
   quIcon "qsSaveIcon"
   quText "qsSaveSay", "small"
   quButton "qsFolderSet", "plain"
   -- RECEIVE: this
   quShape "qsOfferTile"
   quIcon "qsOfferIcon"
   quText "qsOfferHead", "title"
   quText "qsOfferName", "strong"
   quText "qsOfferSay", "body"
   quShape "qsOfferBar"
   quShape "qsOfferFill"
   quText "qsOfferNote", "small"
   quShape "qsOfferListB"
   quList "qsOfferList"
   quField "qsRecvPass", "body"
   quButton "qsUnlock", "main"
   quButton "qsTake", "main"
   quButton "qsShow", "main"
   quButton "qsSaveAgain", "main"
   quButton "qsLeave", "plain"
   -- the transfers
   quShape "qsRowsCard"
   quText "qsRowsHead", "head"
   quButton "qsRowsFolder", "quiet"
   quText "qsRowsMore", "small"
   quButton "qsRowsUp", "quiet"
   quButton "qsRowsDown", "quiet"
   quShape "qsNoneRing"
   quIcon "qsNoneIcon"
   quText "qsNoneHead", "strong"
   quText "qsNoneSay", "small"
   repeat with tI = 1 to kQsRows
      quButton "qsR" & tI & "Go", "row"
      quShape "qsR" & tI & "C"
      quIcon "qsR" & tI & "A"
      quText "qsR" & tI & "N", "strong"
      quText "qsR" & tI & "S", "small"
      quShape "qsR" & tI & "P"
      quShape "qsR" & tI & "F"
      quButton "qsR" & tI & "Copy", "quiet"
      quButton "qsR" & tI & "Show", "quiet"
      quButton "qsR" & tI & "Stop", "quiet"
   end repeat
   -- the foot
   quText "uiStatus", "small"
   quText "qsRates", "small"
   -- over everything: the sheets, and the word of the moment
   quButton "qsScrim", "scrim"
   quShape "qsSheetB"
   quText "qsSheetTitle", "title"
   quButton "qsSheetX", "quiet"
   quText "qsSetA", "strong"
   quText "qsSetA2", "small"
   quButton "qsFolderOpen", "plain"
   quButton "qsFolderSet2", "plain"
   quText "qsSetB", "strong"
   quShape "qsLookB"
   quButton "qsLookAuto", "tab"
   quButton "qsLookLight", "tab"
   quButton "qsLookDark", "tab"
   quText "qsSetC", "strong"
   quText "qsSetC2", "small"
   quField "qsHomeField", "body"
   quButton "qsHomeCheck", "plain"
   quButton "qsRelaySwitch", "switch"
   quButton "qsActivity2", "plain"
   quText "qsVersion", "small"
   repeat with tI = 1 to 5
      quText "qsHelpH" & tI, "strong"
      quText "qsHelpT" & tI, "small"
   end repeat
   quShape "qsLogB"
   quList "qsLog"
   quButton "qsLogCopy", "plain"
   quText "qsAskSay", "body"
   quButton "qsAskYes", "main"
   quButton "qsAskNo", "plain"
   quShape "qsToastB"
   quIcon "qsToastI"
   quText "qsToast", "body"
   qsAddTips
   put kQsUiVersion into sUi["built"]
   set the uUiVersion of this stack to kQsUiVersion
   -- the page colour, and the controls a saved stack kept from last time
   set the backgroundColor of this stack to sQuC["page"]
   repeat for each key tI in sQuAll
      quHide tI
   end repeat
   qsPaint
   unlock messages
   unlock screen
end qsBuild

command qsStartUi
   put "send" into sUi["page"]
   put "link" into sUi["method"]
   put empty into sUi["sheet"]
   put empty into sUi["made"]
   put empty into sUi["got"]
   put false into sUi["lock"]
   put false into sUi["drag"]
   put 1 into sUi["rowTop"]
   put 0 into sUi["rowN"]
   put 1 into sUi["rowFit"]
   put (qsInBrowser() and qsJs("(navigator.maxTouchPoints>0&&matchMedia('(hover: none)').matches)?'yes':'no'") is "yes") into sUi["touch"]
end qsStartUi

-- Delete every generated control (named "qs...", and the status line) top-down so
-- a kQsUiVersion bump can rebuild the UI from scratch in a saved stack without
-- leaving stale controls behind. Controls the user added are left untouched.
command qsClearGeneratedUI
   local tI, tName
   repeat with tI = the number of controls of this card down to 1
      put the short name of control tI of this card into tName
      if tName begins with "qs" or tName begins with "ui" then
         delete control tI of this card
      end if
   end repeat
end qsClearGeneratedUI

-- What a hovering mouse is told, for the buttons whose words are not enough.
command qsAddTips
   local tI
   set the tooltip of graphic "qsActivity" to "What has happened so far"
   set the tooltip of graphic "qsHelp" to "How it works"
   set the tooltip of graphic "qsSettings" to "Settings"
   set the tooltip of graphic "qsPassSuggest" to "Make up a strong passphrase"
   set the tooltip of graphic "qsRowsFolder" to "Open the folder your received files are in"
   set the tooltip of graphic "qsMethodLink" to "Anyone with a web browser can open it"
   set the tooltip of graphic "qsMethodCode" to "Straight to another copy of this app, over BitTorrent"
   set the tooltip of graphic "qsMethodTor" to "Over Tor: neither side sees the other's address"
   set the tooltip of graphic "qsMethodWeb" to "This computer serves the files to a browser itself"
   set the tooltip of graphic "qsEditToggle" to "Anyone on your own network who knows the password can then change the files, at the link with /_edit behind it"
   repeat with tI = 1 to kQsRows
      set the tooltip of graphic ("qsR" & tI & "Copy") to "Copy its link or code"
      set the tooltip of graphic ("qsR" & tI & "Show") to "Show it in its folder"
      set the tooltip of graphic ("qsR" & tI & "Stop") to "Stop it, or take it off the list"
   end repeat
end qsAddTips

-- ---- the paint -------------------------------------------------------------------------
-- Something changed: paint soon, once, however many things changed.
command qsTouched
   if sUi["due"] is not true then
      put true into sUi["due"]
      send "qsPaintDue" to me in 30 milliseconds
   end if
end qsTouched

on qsPaintDue
   -- pin the stack: a `send ... in` tick has no defaultStack guarantee, and every
   -- control this reaches is named unqualified (OXT-ENGINE-NOTES 5.3)
   set the defaultStack to the short name of this stack
   put false into sUi["due"]
   qsRefreshXfers
end qsPaintDue

command qsPaint
   local tW, tH, tL, tB, tMid, tFoot, tWide, tErr, tWas, tBad
   if sUi["built"] is not kQsUiVersion or sUi["painting"] is true then
      exit qsPaint
   end if
   put the itemDelimiter into tWas
   set the itemDelimiter to comma
   put true into sUi["painting"]
   put the width of this stack into tW
   put the height of this stack into tH
   put (tW < 600) into sQuNarrow
   put (tW >= 840) into tWide
   lock screen
   try
      quBegin
      qsPaintHeader tW, tWide
      if tWide then
         put max(24, (tW - 1180) div 2) into tL
         put 42 into tFoot
         put tH - tFoot into tB
         if tH > 860 then
            put 860 - tFoot into tB
         end if
         put tL + round((tW - 2 * tL) * 0.57) into tMid
         qsPaintMain tL, 72, tMid - 10, tB, true
         qsPaintRows tMid + 10, 72, tW - tL, tB, true
         qsPaintFoot tL, tH - tFoot + 9, tW - tL
      else
         put 12 into tL
         if not sQuNarrow then
            put max(16, (tW - 640) div 2) into tL
         end if
         put tH - 12 into tB
         if tH > 900 then
            put 888 into tB
         end if
         qsPaintMain tL, 60, tW - tL, tB, false
      end if
      if sUi["sheet"] is not empty then
         qsPaintSheet tW, tH
      end if
      qsPaintToast tW, tH
      quEnd
   catch tErr
      put tErr into tBad
   end try
   put false into sUi["painting"]
   unlock screen
   set the itemDelimiter to tWas
   if tBad is not empty and tBad is not sUi["bad"] then
      put tBad into sUi["bad"]        -- said once, however often it is painted
      qsLog "The window could not be drawn:" && tBad
   end if
end qsPaint

command qsPaintHeader pW, pWide
   local tL, tR, tT, tName, tState, tInk, tH, tTextW
   if pWide then
      put max(24, (pW - 1180) div 2) into tL
      put 20 into tT
   else
      put 14 into tL
      if not sQuNarrow then
         put max(18, (pW - 640) div 2 + 2) into tL
      end if
      put 13 into tT
   end if
   put pW - tL into tR
   quPutBox "qsLogoB", "accent", empty, 10, tL, tT, tL + 34, tT + 34
   quPutIcon "qsLogo", "plane", "white", 20, tL + 6, tT + 7
   put "No Cloud Quick Share" into tName
   if pW < 350 then
      put "Quick Share" into tName
   end if
   put quTextIn("qsName", tName, "ink", "one", tL + 46, -200, 230) into tH
   set the top of field "qsName" to tT + (34 - tH) div 2
   quPutButton "qsSettings", empty, "settings", empty, tR - 34, tT, tR, tT + 34
   quPutButton "qsHelp", empty, "help", empty, tR - 72, tT, tR - 38, tT + 34
   if pWide then
      quPutButton "qsActivity", empty, "log", empty, tR - 110, tT, tR - 76, tT + 34
      -- the one thing that may need the user's attention: what is switched off
      qsHealth tState, tInk
      if tState is not empty then
         put quWide("qsChipT", tState, false) into tTextW
         quPutBox "qsChipB", tInk & "Soft", empty, 26, tR - 122 - tTextW - 34, tT + 4, tR - 122, tT + 30
         quPutBox "qsChipI", tInk, empty, 8, tR - 122 - tTextW - 24, tT + 13, tR - 122 - tTextW - 16, tT + 21
         put quTextIn("qsChipT", tState, tInk, "one", tR - 122 - tTextW - 11, -200, tTextW) into tH
         set the top of field "qsChipT" to tT + 17 - tH div 2
      end if
   end if
end qsPaintHeader

-- What is missing, in a few words, or empty when nothing is.
command qsHealth @pWords, @pInk
   put empty into pWords
   put "warn" into pInk
   if sCanEncrypt is "false" then
      put "SodiumXT is missing" into pWords
   else if not qsInBrowser() and sSession is 0 then
      put "TorrentXT is missing" into pWords
   end if
end qsHealth

command qsPaintMain pL, pT, pR, pB, pWide
   local tTop, tN, tX, tStep, tCount
   quPutBox "qsCard", "card", "line", 16, pL, pT, pR, pB
   -- the tabs
   put 2 into tN
   if not pWide then
      put 3 into tN
   end if
   put pT + 14 into tTop
   quPutBox "qsTabsB", "page", empty, 11, pL + 14, tTop, pR - 14, tTop + 42
   put (pR - pL - 34) / tN into tStep
   put pL + 17 into tX
   qsTab "qsTabSend", "Send", "up", "send", tX, tTop + 3, tX + tStep, tTop + 39
   qsTab "qsTabGet", "Receive", "down", "get", tX + tStep, tTop + 3, tX + 2 * tStep, tTop + 39
   if not pWide then
      put empty into tCount
      if sUi["rowN"] > 0 then
         put " (" & sUi["rowN"] & ")" into tCount
      end if
      if sQuNarrow and pR - pL < 400 then
         qsTab "qsTabMoves", "Files" & tCount, "log", "moves", tX + 2 * tStep, tTop + 3, pR - 17, tTop + 39
      else
         qsTab "qsTabMoves", "Transfers" & tCount, "log", "moves", tX + 2 * tStep, tTop + 3, pR - 17, tTop + 39
      end if
   end if
   put pT + 72 into tTop
   if sUi["page"] is "moves" and not pWide then
      qsPaintRows pL, tTop - 6, pR, pB, false
   else if sUi["page"] is "get" then
      if sUi["got"] is not empty and sQl[sUi["got"]] is an array then
         qsPaintOffer pL + 22, tTop, pR - 22, pB - 20
      else
         put empty into sUi["got"]
         qsPaintGet pL + 22, tTop, pR - 22, pB - 20
      end if
   else
      if sUi["made"] is not empty and sMade[sUi["made"]] is an array then
         qsPaintMade pL + 22, tTop, pR - 22, pB - 20
      else
         put empty into sUi["made"]
         qsPaintSend pL + 22, tTop, pR - 22, pB - 20
      end if
   end if
end qsPaintMain

command qsTab pName, pWords, pIcon, pPage, pL, pT, pR, pB
   local tState
   put empty into tState
   if sUi["page"] is pPage or (pPage is "send" and sUi["page"] is "moves" and the width of this stack >= 840) then
      put "on" into tState
   end if
   if sQuNarrow and pR - pL < 130 then
      put empty into pIcon
   end if
   quPutButton pName, pWords, pIcon, tState, pL, pT, pR, pB
end qsTab

-- ---- the page that sends ------------------------------------------------------------------
command qsPaintSend pL, pT, pR, pB
   local tY, tW, tStep, tX, tHow, tH, tBottom, tMid, tName, tFold, tDrop, tNeed, tRound, tSay
   put pT into tY
   put pR - pL into tW
   put sUi["method"] into tHow
   -- in a browser there is one way, so there is nothing to choose
   if not qsInBrowser() then
      put (tW - 24) / 4 into tStep
      if tStep >= 92 then
         put pL into tX
         repeat for each item tName in "Link,Code,Tor,Web"
            qsMethodTile tName, tHow, tX, tY, tX + tStep, tY + 42
            add tStep + 8 to tX
         end repeat
         add 42 to tY
      else
         put (tW - 8) / 2 into tStep
         qsMethodTile "Link", tHow, pL, tY, pL + tStep, tY + 38
         qsMethodTile "Code", tHow, pR - tStep, tY, pR, tY + 38
         qsMethodTile "Tor", tHow, pL, tY + 46, pL + tStep, tY + 84
         qsMethodTile "Web", tHow, pR - tStep, tY + 46, pR, tY + 84
         add 84 to tY
      end if
      add 10 to tY
      add quTextIn("qsMethodSay", qsMethodWords(tHow), "soft", empty, pL, tY, tW) + 12 to tY
   end if
   -- from the bottom up: what can be asked for with this way of sending
   put pB into tBottom
   if tHow is "web" and not qsInBrowser() then
      qsPaintEdit pL, tBottom, pR
      subtract the result from tBottom
   else
      if tHow is "tor" then
         quPutSwitch "qsWebCheck", "Also make a link for people with Tor Browser", (sWebServe is "true"), pL, tBottom - 32, pR
         subtract 40 from tBottom
      end if
      qsPaintLock pL, tBottom, pR
      subtract the result from tBottom
   end if
   -- what is left is for dropping things on
   put "well" into tDrop
   put "dash" into tRound
   if sUi["drag"] then
      put "accentSoft" into tDrop
      put "accent" into tRound
   end if
   quPutBox "qsDrop", tDrop, empty, 14, pL, tY, pR, tBottom
   set the lineSize of graphic "qsDrop" to 2
   set the dashes of graphic "qsDrop" to "7,6"
   set the foregroundColor of graphic "qsDrop" to sQuC[tRound]
   put (pL + pR) / 2 into tMid
   put true into tFold
   if qsInBrowser() then
      put (sUi["pageFolders"] is "yes") into tFold
   end if
   put 38 + 14 + 24 into tNeed
   if tBottom - tY > 215 then
      add 72 to tNeed
   end if
   if tBottom - tY > 165 then
      add 22 to tNeed
   end if
   if tFold and tW < 330 then
      add 46 to tNeed
   end if
   put round((tY + tBottom - tNeed) / 2) into tY
   if tBottom - pT > 0 and tNeed > 130 then
      quPutBox "qsDropRing", "accentSoft", empty, 56, tMid - 28, tY, tMid + 28, tY + 56
      quPutIcon "qsDropIcon", "upload", "accentInk", 28, tMid - 14, tY + 13
      add 68 to tY
   end if
   put "Drop files or folders here" into tHow
   if sUi["drag"] then
      put "Let go to send" into tHow
   else if sUi["touch"] then
      put "Send photos, videos, anything" into tHow
   end if
   add quTextIn("qsDropHead", tHow, "ink", "center", pL + 8, tY, tW - 16) + 2 to tY
   if tNeed > 90 then
      put "Any size, any number. No copy stays on a server." into tSay
      if sUi["method"] is not "link" and not qsInBrowser() then
         put "One file or one folder at a time, of any size." into tSay
      end if
      quPutText "qsDropSay", tSay, "faint", "center one", pL + 8, tY, tW - 16
      add 20 to tY
   end if
   add 10 to tY
   if not tFold then
      quPutButton "qsChooseFile", "Choose files", "files", empty, tMid - 90, tY, tMid + 90, tY + 42
   else if tW < 330 then
      quPutButton "qsChooseFile", "Choose files", "files", empty, tMid - 95, tY, tMid + 95, tY + 38
      quPutButton "qsChooseFolder", "Choose a folder", "folder", empty, tMid - 95, tY + 46, tMid + 95, tY + 84
   else
      quPutButton "qsChooseFile", "Choose files", "files", empty, tMid - 156, tY, tMid - 5, tY + 38
      quPutButton "qsChooseFolder", "Choose a folder", "folder", empty, tMid + 5, tY, tMid + 156, tY + 38
   end if
end qsPaintSend

command qsMethodTile pName, pHow, pL, pT, pR, pB
   local tIcon, tWords, tState, tKey
   switch pName
      case "Link"
         put "link" into tIcon
         put "Link" into tWords
         put "link" into tKey
         break
      case "Code"
         put "code" into tIcon
         put "Code" into tWords
         put "code" into tKey
         break
      case "Tor"
         put "shield" into tIcon
         put "Private" into tWords
         put "tor" into tKey
         break
      default
         put "screen" into tIcon
         put "Web page" into tWords
         put "web" into tKey
   end switch
   put empty into tState
   if pHow is tKey then
      put "on" into tState
   end if
   quPutButton "qsMethod" & pName, tWords, tIcon, tState, pL, pT, pR, pB
end qsMethodTile

function qsMethodWords pHow
   switch pHow
      case "code"
         if sSession is 0 or sSession is empty then
            return "This needs TorrentXT, which did not start. See Activity for the reason."
         end if
         return "For someone who has this app too. Best for very big files: it carries on where it stopped, even days later. It uses the BitTorrent network."
      case "tor"
         return "Neither of you sees the other's address: the file goes through the Tor network, slowly. You both need this app, and Tor running." && qsTorWords()
      case "web"
         if sSession is 0 or sSession is empty then
            return "This needs TorrentXT, which did not start. See Activity for the reason."
         end if
         return "This computer turns into a small web page with your files on it. Best for people on the same network. It is not encrypted."
      default
         return "Anyone can open the link in a web browser, with nothing to install. The files go straight from you to them, encrypted."
   end switch
end qsMethodWords

-- The passphrase row. Returns its height.
command qsPaintLock pL, pB, pR
   local tY, tOn
   if sCanEncrypt is "false" then
      put pB - 34 into tY
      quPutText "qsLockSay", "To send links and locked files, install SodiumXT. " & qsEncryptAdvice(), "warn", empty, pL, tY, pR - pL
      return 44
   end if
   put (sUi["lock"] is true) into tOn
   if tOn and pR - pL >= 480 then
      quPutSwitch "qsLockSwitch", "Lock with a passphrase", tOn, pL, pB - 37, pL + 230
      quPutField "qsSendPass", "Passphrase", "ink", pL + 234, pB - 40, pR - 46, pB
      quPutButton "qsPassSuggest", empty, "again", empty, pR - 40, pB - 40, pR, pB
      return 54
   end if
   if tOn then
      quPutSwitch "qsLockSwitch", "Lock with a passphrase", tOn, pL, pB - 82, pR
      quPutField "qsSendPass", "Passphrase", "ink", pL, pB - 42, pR - 48, pB
      quPutButton "qsPassSuggest", empty, "again", empty, pR - 42, pB - 42, pR, pB
      return 94
   end if
   quPutSwitch "qsLockSwitch", "Lock with a passphrase", tOn, pL, pB - 32, pR
   return 44
end qsPaintLock

-- The web page's own row: letting people on this network change the files.
command qsPaintEdit pL, pB, pR
   local tX
   if sCanEncrypt is "false" then
      return 0
   end if
   if pR - pL >= 480 then
      quPutSwitch "qsEditToggle", "People on my network may edit it", (sEditOn is "true"), pL, pB - 37, pL + 280
      quPutField "qsEditPass", "Password to edit", "ink", pL + 290, pB - 40, pR, pB
      return 54
   end if
   quPutSwitch "qsEditToggle", "People on my network may edit it", (sEditOn is "true"), pL, pB - 82, pR
   quPutField "qsEditPass", "Password to edit", "ink", pL, pB - 42, pR, pB
   return 94
end qsPaintEdit

-- ---- the page for something that is being shared ---------------------------------------------
command qsPaintMade pL, pT, pR, pB
   local tA, tY, tW, tH, tX, tQr, tRow, tInk, tSay, tEnd, tCopy, tBottom, tTextL
   put sMade[sUi["made"]] into tA
   put qsRowOf(sUi["made"]) into tRow
   put pT into tY
   put pR - pL into tW
   -- what it is
   quPutBox "qsMadeTile", "accentSoft", empty, 11, pL, tY, pL + 42, tY + 42
   quPutIcon "qsMadeIcon", tA["icon"], "accentInk", 22, pL + 10, tY + 10
   quPutText "qsMadeName", tA["name"], "ink", "bold one", pL + 54, tY + 1, tW - 54
   quPutText "qsMadeSize", tA["what"], "soft", "one", pL + 54, tY + 22, tW - 54
   add 56 to tY
   add quTextIn("qsMadeHead", tA["head"], "ink", empty, pL, tY, tW) + 8 to tY
   put pB - 40 into tBottom
   if tA["code"] is not empty then
      put "Copy " & tA["word"] into tCopy
      -- the code, and the button that is the point of this page
      if tW >= 440 then
         quPutBox "qsCodeB", "well", "edge", 9, pL, tY, pR - 138, tY + 44
         put quTextIn("qsCode", tA["code"], "accentInk", "one", pL + 12, -200, tW - 162) into tH
         set the top of field "qsCode" to tY + 22 - tH div 2
         quPutButton "qsCopy", qsFlash("qsCopy", tCopy), qsFlashIcon("qsCopy", "copy"), empty, pR - 130, tY, pR, tY + 44
         add 58 to tY
      else
         quPutBox "qsCodeB", "well", "edge", 9, pL, tY, pR, tY + 40
         put quTextIn("qsCode", tA["code"], "accentInk", "one", pL + 10, -200, tW - 20) into tH
         set the top of field "qsCode" to tY + 20 - tH div 2
         add 50 to tY
         if sUi["pageShare"] is "yes" then
            quPutButton "qsShareOut", "Send it", "share", empty, pL, tY, pL + tW / 2 - 4, tY + 44
            quPutButton "qsCopy", qsFlash("qsCopy", tCopy), qsFlashIcon("qsCopy", "copy"), empty, pL + tW / 2 + 4, tY, pR, tY + 44
         else
            quPutButton "qsCopy", qsFlash("qsCopy", tCopy), qsFlashIcon("qsCopy", "copy"), empty, pL, tY, pR, tY + 44
         end if
         add 56 to tY
      end if
   end if
   -- its passphrase, when it has one
   if tA["pass"] is not empty and tBottom - tY > 60 then
      quPutBox "qsMadePassB", "warnSoft", empty, 9, pL, tY, pR, tY + 40
      quPutIcon "qsMadePassI", "lock", "warn", 18, pL + 10, tY + 11
      put "Passphrase: " & tA["pass"] into tSay
      if tW < 440 then
         put tA["pass"] into tSay
      end if
      put quTextIn("qsMadePass", tSay, "warn", "bold one", pL + 36, -200, tW - 122) into tH
      set the top of field "qsMadePass" to tY + 20 - tH div 2
      quPutButton "qsCopyPass", qsFlash("qsCopyPass", "Copy"), empty, empty, pR - 76, tY + 5, pR - 5, tY + 35
      add 50 to tY
   end if
   -- another way to the same thing (a web page's address on this network)
   if tA["alt"] is not empty and tBottom - tY > 60 then
      put quTextIn("qsMadeAlt", tA["altSay"] && tA["alt"], "soft", "one", pL, -200, tW - 90) into tH
      set the top of field "qsMadeAlt" to tY + 16 - tH div 2
      quPutButton "qsCopyAlt", qsFlash("qsCopyAlt", "Copy"), empty, empty, pR - 76, tY + 1, pR, tY + 31
      add 40 to tY
   end if
   -- a square for a phone's camera, where there is room for one
   put 0 into tQr
   put pL into tTextL
   if tA["qr"] is not empty and tBottom - tY >= 170 then
      put min(164, tBottom - tY - 14) into tQr
      if tW < 440 and tBottom - tY < 300 then
         put 0 into tQr
      end if
   end if
   if tQr > 0 then
      put tQr into tQr
      if tW >= 440 then
         quPutBox "qsQrB", "white", "edge", 12, pL, tY, pL + tQr, tY + tQr
         qsPutQr tA["qr"], pL, tY, tQr
         put pL + tQr + 20 into tTextL
      else
         put pL + (tW - tQr) div 2 into tX
         quPutBox "qsQrB", "white", "edge", 12, tX, tY, tX + tQr, tY + tQr
         qsPutQr tA["qr"], tX, tY, tQr
         add tQr + 12 to tY
      end if
   end if
   -- who has it
   put "faint" into tInk
   if tRow["ink"] is not empty then
      put tRow["ink"] into tInk
   end if
   quPutBox "qsMadeDot", tInk, empty, 10, tTextL + 1, tY + 4, tTextL + 11, tY + 14
   put quTextIn("qsMadeWho", tRow["status"], "ink", "bold", tTextL + 18, tY, pR - tTextL - 18) into tH
   add tH + 6 to tY
   if tRow["pct"] is not empty and tRow["pct"] < 100 then
      quPutBar "qsMadeBar", "qsMadeFill", tRow["pct"], tTextL, tY, pR
      add 16 to tY
   end if
   if tBottom - tY > 40 then
      put tA["note"] into tSay
      if tQr > 0 then
         put " A phone's camera can read the square." after tSay
      end if
      quPutText "qsMadeNote", tSay, "soft", empty, tTextL, tY, pR - tTextL
   end if
   if tW < 440 then
      quPutButton "qsMore", "Send more", "up", empty, pL, pB - 40, pL + 136, pB
   else
      quPutButton "qsMore", "Send something else", "up", empty, pL, pB - 40, pL + 210, pB
   end if
   if tW < 380 then
      quPutButton "qsMadeStop", "Stop", "close", empty, pR - 96, pB - 40, pR, pB
   else
      quPutButton "qsMadeStop", "Stop sharing", "close", empty, pR - 142, pB - 40, pR, pB
   end if
end qsPaintMade

-- "Copied" on the button itself for a moment, where the eye is.
function qsFlash pName, pWords
   if sUi["flash"] is pName and the milliseconds < sUi["flashMs"] then
      return "Copied"
   end if
   return pWords
end qsFlash

function qsFlashIcon pName, pIcon
   if sUi["flash"] is pName and the milliseconds < sUi["flashMs"] then
      return "check"
   end if
   return pIcon
end qsFlashIcon

-- ---- the page that receives ---------------------------------------------------------------------
command qsPaintGet pL, pT, pR, pB
   local tY, tW, tCode, tH, tLocked
   put pT + 6 into tY
   put pR - pL into tW
   put qsTrim(field "qsRecvCode") into tCode
   add quTextIn("qsGetHead", "Receive files", "ink", empty, pL, tY, tW) + 4 to tY
   if qsInBrowser() then
      add quTextIn("qsGetSay", "Paste the link you were sent.", "soft", empty, pL, tY, tW) + 14 to tY
   else
      add quTextIn("qsGetSay", "Paste the link or the code you were sent.", "soft", empty, pL, tY, tW) + 14 to tY
   end if
   quPutField "qsRecvCode", qsGetHint(), "ink", pL, tY, pR - 100, tY + 46
   quPutButton "qsPaste", "Paste", empty, empty, pR - 92, tY, pR, tY + 46
   add 58 to tY
   put qsCodeLocked(tCode) into tLocked
   if tLocked then
      quPutField "qsRecvPass", "The passphrase you were given", "ink", pL, tY, pR, tY + 46
      add 58 to tY
   end if
   if sUi["why"] is not empty then
      add quTextIn("qsGetWhy", sUi["why"], "bad", empty, pL, tY - 2, tW) + 8 to tY
   end if
   if tCode is empty then
      quPutButton "qsGet", "Continue", empty, "off", pL, tY, pL + min(tW, 170), tY + 44
   else
      quPutButton "qsGet", "Continue", "down", empty, pL, tY, pL + min(tW, 170), tY + 44
   end if
   if not qsInBrowser() then
      quPutIcon "qsSaveIcon", "folder", "faint", 18, pL, pB - 28
      quPutText "qsSaveSay", "Files are saved in " & qsShortPath(qsSaveFolder()), "soft", "one", pL + 26, pB - 28, tW - 120
      quPutButton "qsFolderSet", "Change", empty, empty, pR - 84, pB - 36, pR, pB - 2
   end if
end qsPaintGet

function qsGetHint
   if qsInBrowser() then
      return "https://..."
   end if
   return "Link or code"
end qsGetHint

-- What came of a link: who is there, what they offer, how it goes.
command qsPaintOffer pL, pT, pR, pB
   local tE, tA, tY, tW, tState, tHead, tSay, tIcon, tInk, tRow, tH, tBottom, tList, tLine
   put sUi["got"] into tE
   put sQl[tE] into tA
   put tA["state"] into tState
   put pT + 4 into tY
   put pR - pL into tW
   put pB - 44 into tBottom
   put "accent" into tInk
   put "wait" into tIcon
   put empty into tSay
   switch tState
      case "reach"
         put "Looking for the sender" into tHead
         put "This takes a second or two." into tSay
         break
      case "absent"
         put "The sender is not there yet" into tHead
         put "They have to keep their window open while you download. Leave this open: it goes on by itself when they are back." into tSay
         put "warn" into tInk
         break
      case "unmet"
         put "Cannot reach " & qsHost(tA["url"]) into tHead
         put "Check your internet connection. This keeps trying." into tSay
         put "warn" into tInk
         break
      case "locked"
         put "This is locked" into tHead
         put "Type the passphrase the sender gave you." into tSay
         put "lock" into tIcon
         break
      case "ready"
         put tA["title"] into tHead
         put qsWhatOf(tA) into tSay
         put qsKindIcon(tA["count"]) into tIcon
         break
      case "run"
         put tA["title"] into tHead
         put "download" into tIcon
         break
      case "done"
         put "You have it" into tHead
         put qsWhat(tA["count"], tA["total"]) into tSay
         put "check" into tIcon
         put "ok" into tInk
         break
      default
         put "That did not work" into tHead
         put qsWhyWords(tE) into tSay
         put "close" into tIcon
         put "bad" into tInk
   end switch
   put qsRowOf("link|" & tE) into tRow
   quPutBox "qsOfferTile", tInk & "Soft", empty, 12, pL, tY, pL + 52, tY + 52
   if tInk is "accent" then
      quPutIcon "qsOfferIcon", tIcon, "accentInk", 26, pL + 13, tY + 13
   else
      quPutIcon "qsOfferIcon", tIcon, tInk, 26, pL + 13, tY + 13
   end if
   if tState is "ready" or tState is "run" or tState is "locked" then
      put quTextIn("qsOfferHead", tHead, "ink", "one", pL + 66, tY, tW - 66) into tH
      if tState is "run" then
         put qsWhatOf(tA) into tSay
      end if
      add 2 + quTextIn("qsOfferSay", tSay, "soft", empty, pL + 66, tY + tH + 2, tW - 66) to tH
      add max(72, tH + 16) to tY
   else
      add 66 to tY
      add quTextIn("qsOfferHead", tHead, "ink", empty, pL, tY, tW) + 4 to tY
      if tSay is not empty then
         add quTextIn("qsOfferSay", tSay, "soft", empty, pL, tY, tW) + 14 to tY
      end if
   end if
   if tState is "run" then
      add quTextIn("qsOfferName", tRow["status"], "ink", "bold", pL, tY, tW) + 8 to tY
      quPutBar "qsOfferBar", "qsOfferFill", tRow["pct"], pL, tY, pR
      add 18 to tY
      add quTextIn("qsOfferNote", qsRouteWords(tE), "soft", empty, pL, tY, tW) + 10 to tY
   end if
   if tState is "locked" then
      quPutField "qsRecvPass", "Passphrase", "ink", pL, tY, pR, tY + 46
      add 56 to tY
      if sUi["why"] is not empty then
         add quTextIn("qsGetWhy", sUi["why"], "bad", empty, pL, tY - 2, tW) + 6 to tY
      end if
      quPutButton "qsUnlock", "Unlock", "lock", empty, pL, tY, pL + 150, tY + 44
   end if
   if tState is "done" and tA["saved"] is not empty then
      add quTextIn("qsOfferNote", "Saved as " & qsShortPath(tA["saved"]), "soft", empty, pL, tY - 8, tW) + 6 to tY
   end if
   if tState is "done" and qsInBrowser() then
      if tA["count"] > 1 then
         add quTextIn("qsOfferNote", "They are in your browser's downloads, together in one zip file.", "soft", empty, pL, tY - 8, tW) + 6 to tY
      else
         add quTextIn("qsOfferNote", "It is in your browser's downloads.", "soft", empty, pL, tY - 8, tW) + 6 to tY
      end if
   end if
   if tState is "ready" then
      quPutButton "qsTake", "Download", "download", empty, pL, tY, pL + min(tW, 180), tY + 46
      add 60 to tY
   end if
   -- the files, by name, when there is more than one
   if (tState is "ready" or tState is "run") and tA["count"] > 1 and tBottom - tY > 60 then
      quPutBox "qsOfferListB", "well", "line", 10, pL, tY, pR, min(tBottom - 8, tY + 18 + tA["count"] * 15)
      if sUi["listed"] is not tE then
         put tE into sUi["listed"]
         put empty into tList
         repeat for each line tLine in line 1 to 500 of tA["lines"]
            set the itemDelimiter to tab
            put item 2 of tLine & tab & qsSize(item 1 of tLine) & return after tList
         end repeat
         if tA["count"] > 500 then
            put "... and " & (tA["count"] - 500) & " more" & return after tList
         end if
         set the itemDelimiter to comma
         put char 1 to -2 of tList into sUi["listText"]
      end if
      quPutList "qsOfferList", sUi["listText"], pL + 10, tY + 4, pR - 3, min(tBottom - 12, tY + 14 + tA["count"] * 15), pR - pL - 100
   end if
   -- the last row
   if tState is "done" then
      if qsInBrowser() then
         quPutButton "qsSaveAgain", "Save it again", "download", empty, pL, tY + 4, pL + 170, tY + 48
      else
         quPutButton "qsShow", "Show it", "folder", empty, pL, tY + 4, pL + 140, tY + 48
      end if
      quPutButton "qsLeave", "Receive something else", empty, empty, pL, pB - 40, pL + min(tW, 210), pB
   else if tState is "run" then
      quPutButton "qsLeave", "Stop", "close", empty, pL, pB - 40, pL + 110, pB
   else if tState is "fail" then
      if tA["lines"] is not empty and (tA["why"] is "noway" or tA["why"] is "disk" or tA["why"] is "quiet") then
         quPutButton "qsTake", "Try again", "again", empty, pL, tY, pL + 150, tY + 44
      end if
      quPutButton "qsLeave", "Back", "back", empty, pL, pB - 40, pL + 110, pB
   else
      quPutButton "qsLeave", "Cancel", empty, empty, pL, pB - 40, pL + 110, pB
   end if
end qsPaintOffer

-- ---- the transfers ---------------------------------------------------------------------------------
command qsPaintRows pL, pT, pR, pB, pWide
   local tY, tN, tFit, tI, tTop, tH, tMid, tRowH, tFoot, tX
   put sUi["rowN"] into tN
   put 64 into tRowH
   if pWide then
      quPutBox "qsRowsCard", "card", "line", 16, pL, pT, pR, pB
      put quTextIn("qsRowsHead", "Transfers", "ink", empty, pL + 20, pT + 19, 160) into tH
      if not qsInBrowser() then
         quPutButton "qsRowsFolder", empty, "folder", empty, pR - 48, pT + 12, pR - 14, pT + 46
      end if
      put pT + 58 into tY
   else
      put pT into tY
   end if
   if tN is 0 then
      put (pL + pR) / 2 into tMid
      put (tY + pB) / 2 - 80 into tTop
      quPutBox "qsNoneRing", "page", empty, 56, tMid - 28, tTop, tMid + 28, tTop + 56
      quPutIcon "qsNoneIcon", "files", "faint", 26, tMid - 13, tTop + 15
      quPutText "qsNoneHead", "Nothing yet", "ink", "bold center", pL + 20, tTop + 70, pR - pL - 40
      quPutText "qsNoneSay", "What you send and receive shows up here.", "faint", "center", pL + 24, tTop + 92, pR - pL - 48
      put empty into sUi["rowsRect"]
      exit qsPaintRows
   end if
   put max(1, min(kQsRows, (pB - 12 - tY) div tRowH)) into tFit
   put empty into tFoot
   if tFit < tN then
      put max(1, min(kQsRows, (pB - 44 - tY) div tRowH)) into tFit
      put pB - 40 into tFoot
   end if
   put tFit into sUi["rowFit"]
   put max(1, min(sUi["rowTop"], tN - tFit + 1)) into sUi["rowTop"]
   put round(pL) & comma & round(tY) & comma & round(pR) & comma & round(pB) into sUi["rowsRect"]
   repeat with tI = 1 to min(tFit, tN)
      qsPaintRow tI, sRows[sUi["rowTop"] + tI - 1], pL + 10, tY + (tI - 1) * tRowH, pR - 10
   end repeat
   if tFoot is not empty then
      put quTextIn("qsRowsMore", sUi["rowTop"] & " to " & (sUi["rowTop"] + tFit - 1) & " of " & tN, "faint", empty, pL + 22, tFoot + 8, 160) into tH
      quPutButton "qsRowsUp", empty, "up", qsOffIf(sUi["rowTop"] <= 1), pR - 84, tFoot, pR - 50, tFoot + 32
      quPutButton "qsRowsDown", empty, "down", qsOffIf(sUi["rowTop"] + tFit > tN), pR - 48, tFoot, pR - 14, tFoot + 32
   end if
end qsPaintRows

function qsOffIf pYes
   if pYes then
      return "off"
   end if
   return empty
end qsOffIf

command qsPaintRow pItem, pRow, pL, pT, pR
   local tName, tX, tInk
   put "qsR" & pItem into tName
   quPutButton tName & "Go", empty, empty, empty, pL, pT + 2, pR, pT + 62
   put pRow["ink"] into tInk
   if tInk is "faint" or tInk is "accent" then
      quPutBox tName & "C", "accentSoft", empty, 10, pL + 10, pT + 13, pL + 48, pT + 51
      quPutIcon tName & "A", pRow["icon"], "accentInk", 20, pL + 19, pT + 22
   else
      quPutBox tName & "C", tInk & "Soft", empty, 10, pL + 10, pT + 13, pL + 48, pT + 51
      quPutIcon tName & "A", pRow["icon"], tInk, 20, pL + 19, pT + 22
   end if
   put pR - 6 into tX
   quPutButton tName & "Stop", empty, "close", empty, tX - 32, pT + 16, tX, pT + 48
   subtract 34 from tX
   if pRow["show"] is not empty then
      quPutButton tName & "Show", empty, "folder", empty, tX - 32, pT + 16, tX, pT + 48
      subtract 34 from tX
   end if
   if pRow["copy"] is not empty then
      if sUi["flash"] is (tName & "Copy") and the milliseconds < sUi["flashMs"] then
         quPutButton tName & "Copy", empty, "check", "on", tX - 32, pT + 16, tX, pT + 48
      else
         quPutButton tName & "Copy", empty, "copy", empty, tX - 32, pT + 16, tX, pT + 48
      end if
      subtract 34 from tX
   end if
   if pRow["pct"] is empty or pRow["pct"] >= 100 then
      quPutText tName & "N", pRow["name"], "ink", "bold one", pL + 60, pT + 13, tX - pL - 64
      quPutText tName & "S", pRow["status"], "soft", "one", pL + 60, pT + 33, tX - pL - 64
   else
      quPutText tName & "N", pRow["name"], "ink", "bold one", pL + 60, pT + 8, tX - pL - 64
      quPutText tName & "S", pRow["status"], "soft", "one", pL + 60, pT + 27, tX - pL - 64
      quPutBar tName & "P", tName & "F", pRow["pct"], pL + 60, pT + 49, tX - 4
   end if
end qsPaintRow

command qsPaintFoot pL, pT, pR
   quPutText "uiStatus", sUi["status"], sUi["statusInk"], "one", pL + 4, pT, (pR - pL) * 0.6
   quPutText "qsRates", sUi["rates"], "faint", "right one", pL + (pR - pL) * 0.62, pT, (pR - pL) * 0.38 - 4
end qsPaintFoot

-- The one line at the foot. (The self-check writes it and reads it back.)
command uiStatus pText, pKind
   put pText into sUi["status"]
   switch pKind
      case "bad"
         put "bad" into sUi["statusInk"]
         break
      case "ok"
         put "ok" into sUi["statusInk"]
         break
      default
         put "faint" into sUi["statusInk"]
   end switch
   if there is a field "uiStatus" then
      put pText into field "uiStatus"
      put empty into sQuWas["uiStatus"]
   end if
end uiStatus

-- ---- the sheets ----------------------------------------------------------------------------------------
command qsSheet pName
   put pName into sUi["sheet"]
   if pName is "settings" then
      put qlHome() into field "qsHomeField"
      put empty into sUi["homeSay"]
   end if
   if pName is empty then
      put empty into sUi["askDo"]
   end if
   focus on nothing
   qsPaint
   if pName is "log" then
      quRoll "qsLog", the formattedHeight of field "qsLog"
   end if
end qsSheet

command qsPaintSheet pW, pH
   local tW, tH, tL, tT, tR, tB, tY, tTitle, tI, tName, tIn, tHow, tX, tAt, tHead
   put min(pW - 24, 560) into tW
   put min(pH - 24, 600) into tH
   put sUi["sheet"] into tName
   if tName is "ask" then
      put min(pW - 24, 440) into tW
      put 210 into tH
   else if tName is "settings" then
      put min(tH, 500) into tH
      if qsInBrowser() then
         put min(tH, 250) into tH
      end if
   end if
   if tName is "help" then
      put 76 into tHead
      repeat with tI = 1 to 5
         add quTextIn("qsHelpH" & tI, qsHelpHead(tI), "ink", "bold", 0, -400, tW - 44) + 10 to tHead
         add quTextIn("qsHelpT" & tI, qsHelpText(tI), "soft", empty, 0, -400, tW - 44) to tHead
      end repeat
      put min(tH, tHead + 14) into tH
   end if
   put (pW - tW) div 2 into tL
   put (pH - tH) div 2 into tT
   put tL + tW into tR
   put tT + tH into tB
   quPutButton "qsScrim", empty, empty, empty, 0, 0, pW, pH
   quPutBox "qsSheetB", "card", "line", 18, tL, tT, tR, tB
   switch tName
      case "settings"
         put "Settings" into tTitle
         break
      case "help"
         put "How it works" into tTitle
         break
      case "log"
         put "Activity" into tTitle
         break
      default
         put sUi["askTitle"] into tTitle
   end switch
   put quTextIn("qsSheetTitle", tTitle, "ink", empty, tL + 22, tT + 18, tW - 90) into tHead
   put tT + 28 + tHead into tY
   if tName is not "ask" then
      quPutButton "qsSheetX", empty, "close", empty, tR - 50, tT + 14, tR - 16, tT + 48
   end if
   add 22 to tL
   subtract 22 from tR
   put tR - tL into tIn
   switch tName
      case "settings"
         qsPaintSettings tL, tY, tR, tB
         break
      case "help"
         repeat with tI = 1 to 5
            if tB - tY < 44 then
               exit repeat
            end if
            add quTextIn("qsHelpH" & tI, qsHelpHead(tI), "ink", "bold", tL, tY, tIn) + 1 to tY
            add quTextIn("qsHelpT" & tI, qsHelpText(tI), "soft", empty, tL, tY, tIn) + 9 to tY
         end repeat
         break
      case "log"
         quPutBox "qsLogB", "well", "line", 10, tL, tY, tR, tB - 66
         quPutList "qsLog", empty, tL + 10, tY + 8, tR - 4, tB - 74, empty
         quPutButton "qsLogCopy", "Copy all", "copy", empty, tL, tB - 54, tL + 130, tB - 16
         quPutText "qsVersion", "Version " & kQsAppVersion, "faint", "right", tR - 160, tB - 44, 160
         break
      default
         quPutText "qsAskSay", sUi["askSay"], "soft", empty, tL, tY + 2, tIn
         put quWide("qsAskYesT", sUi["askYes"], true) + 44 into tX
         quPutButton "qsAskYes", sUi["askYes"], empty, empty, tR - tX, tB - 58, tR, tB - 18
         quPutButton "qsAskNo", "Cancel", empty, empty, tR - tX - 108, tB - 58, tR - tX - 10, tB - 18
   end switch
end qsPaintSheet

command qsPaintSettings pL, pT, pR, pB
   local tY, tW, tThird, tH, tSay
   put pT + 4 into tY
   put pR - pL into tW
   if not qsInBrowser() then
      add quTextIn("qsSetA", "Received files go to", "ink", "bold", pL, tY, tW) + 6 to tY
      put quTextIn("qsSetA2", qsShortPath(qsSaveFolder()), "soft", "one", pL, -200, tW - 170) into tH
      set the top of field "qsSetA2" to tY + 17 - tH div 2
      quPutButton "qsFolderOpen", "Open", empty, empty, pR - 160, tY, pR - 90, tY + 34
      quPutButton "qsFolderSet2", "Change", empty, empty, pR - 82, tY, pR, tY + 34
      add 50 to tY
   end if
   add quTextIn("qsSetB", "Colours", "ink", "bold", pL, tY, tW) + 6 to tY
   quPutBox "qsLookB", "page", empty, 10, pL, tY, pR, tY + 40
   put (tW - 6) / 3 into tThird
   qsLookTab "qsLookAuto", "System", "auto", pL + 3, tY + 3, pL + 3 + tThird, tY + 37
   qsLookTab "qsLookLight", "Light", "light", pL + 3 + tThird, tY + 3, pL + 3 + 2 * tThird, tY + 37
   qsLookTab "qsLookDark", "Dark", "dark", pL + 3 + 2 * tThird, tY + 3, pR - 3, tY + 37
   add 56 to tY
   if not qsInBrowser() then
      add quTextIn("qsSetC", "The site your links are on", "ink", "bold", pL, tY, tW) + 6 to tY
      quPutField "qsHomeField", kQlHome, "ink", pL, tY, pR - 92, tY + 40
      quPutButton "qsHomeCheck", "Check", empty, empty, pR - 84, tY, pR, tY + 40
      add 46 to tY
      if sUi["homeSay"] is empty then
         add quTextIn("qsSetC2", "The two sides find each other there. You can put the page on a site of your own: see the folder web in this project.", "faint", empty, pL, tY, tW) + 10 to tY
      else
         add quTextIn("qsSetC2", sUi["homeSay"], sUi["homeInk"], empty, pL, tY, tW) + 10 to tY
      end if
   end if
   put "Small files may go through it, sealed" into tSay
   if qsInBrowser() then
      put "Small files may go through this site, sealed" into tSay
      if sQuNarrow then
         put "Allow small files through this site" into tSay
      end if
   end if
   quPutSwitch "qsRelaySwitch", tSay, (sPref["relay"] is not "false"), pL, tY, pR
   add 34 to tY
   quPutButton "qsActivity2", "Activity", "log", empty, pL, pB - 56, pL + 130, pB - 18
   quPutText "qsVersion", "Version " & kQsAppVersion, "faint", "right", pR - 160, pB - 46, 160
end qsPaintSettings

command qsLookTab pName, pWords, pKey, pL, pT, pR, pB
   local tState
   put empty into tState
   if sPref["look"] is pKey or (pKey is "auto" and sPref["look"] is empty) then
      put "on" into tState
   end if
   quPutButton pName, pWords, empty, tState, pL, pT, pR, pB
end qsLookTab

function qsHelpHead pItem
   return item pItem of "Sending,Receiving,Is it private?,What does the web site do?,When it does not work"
end qsHelpHead

function qsHelpText pItem
   switch pItem
      case 1
         return "Choose files and send the link to somebody. Keep this window open until they have them: the files are on your computer, nowhere else."
      case 2
         return "Open the link in a browser, or paste it here. The sender has to have their window open."
      case 3
         return "Everything is encrypted between the two of you. Whoever has the link can get the files, so send it only to people you mean. With a passphrase, the link alone is not enough. The other side can see your internet address, unless you use Private."
      case 4
         return "It helps the two sides find each other, and never sees a name or a file. Where a network allows no direct connection, a small file goes through it in sealed pieces, which are deleted at once."
      default
         return "Some office and hotel networks block direct connections. Try another network, or a phone's. If a transfer breaks off, it goes on by itself when both sides are back."
   end switch
end qsHelpText

-- A question in the window instead of a dialog that stops everything. pDo is the
-- command to send when the answer is yes.
command qsAsk pTitle, pSay, pYes, pDo
   put pTitle into sUi["askTitle"]
   put pSay into sUi["askSay"]
   put pYes into sUi["askYes"]
   qsSheet "ask"
   put pDo into sUi["askDo"]
end qsAsk

command qsAskDone
   local tDo
   put sUi["askDo"] into tDo
   qsSheet empty
   if tDo is not empty then
      send tDo to me in 0 milliseconds
   end if
end qsAskDone

-- ---- a word of the moment ------------------------------------------------------------------------------------
-- For what somebody is waiting to hear; it goes into the activity log as well.
command qsSay pText, pKind
   qsLog pText
   put pText into sUi["toast"]
   put pKind into sUi["toastKind"]
   put the milliseconds + max(3500, the number of chars of pText * 70) into sUi["toastMs"]
   qsPaint
   send "qsToastOver" to me in (max(3500, the number of chars of pText * 70) + 50) milliseconds
end qsSay

on qsToastOver
   set the defaultStack to the short name of this stack
   if sUi["toast"] is not empty and the milliseconds >= sUi["toastMs"] then
      put empty into sUi["toast"]
      qsPaint
   end if
end qsToastOver

command qsPaintToast pW, pH
   local tW, tH, tL, tT, tIcon, tInk
   if sUi["toast"] is empty then
      exit qsPaintToast
   end if
   put min(pW - 32, quWide("qsToast", sUi["toast"], false) + 62, 560) into tW
   put (pW - tW) div 2 into tL
   put quTextIn("qsToast", sUi["toast"], "toastInk", empty, tL + 42, -400, tW - 58) into tH
   -- over the header, where it covers nothing that can be wanted right now
   put 10 into tT
   if pW >= 840 then
      put max(8, 37 - (tH + 22) div 2) into tT
   end if
   put "check" into tIcon
   if sUi["toastKind"] is "bad" then
      put "help" into tIcon
   end if
   quPutBox "qsToastB", "toast", empty, 12, tL, tT, tL + tW, tT + tH + 22
   quPutIcon "qsToastI", tIcon, "toastInk", 20, tL + 13, tT + 11 + (tH - 20) div 2
   quPutText "qsToast", sUi["toast"], "toastInk", empty, tL + 42, tT + 11, tW - 58
end qsPaintToast

-- ---- session + loops ---------------------------------------------------------
command qsStart
   local tStartErr
   -- guarantee the UI exists before the loops touch it. On a real open
   -- preOpenStack already built it (this no-ops); on a stack-script recompile
   -- (openStack fires, preOpenStack does not) THIS is what builds it, so the
   -- poll/refresh loops never run against missing fields.
   qsBuild
   -- THE CAPABILITY PROBES RUN FIRST, BEFORE THE TORRENT SESSION, and the
   -- ordering is a FIX (2026-08-24), not a tidy-up: libsodium, the engine's JSON
   -- decoder and OnionXT have nothing to do with libtorrent, so a session that
   -- would not start must not leave them unprobed (sCanEncrypt stayed EMPTY, and
   -- every caption then blamed SodiumXT on a machine that had it). Probe order
   -- still matters: qsHasOnion() reads sCanEncrypt, so the crypto probe leads.
   put qsCanEncrypt() into sCanEncrypt
   put "false" into sTorSend
   put "false" into sWebServe
   put "false" into sWebShare
   put "true" into sPolling
   qsLog "No Cloud Quick Share " & kQsAppVersion & " started."
   if sCanEncrypt is not "true" then
      qsLog "Links and passphrases are off." && qsEncryptAdvice()
   end if
   if qsInBrowser() then
      -- links only: a page can neither join a swarm, nor reach Tor, nor be a server
      put 0 into sSession
      put false into sHasOnion
      put qsJs("window.nc.can('folders')") into sUi["pageFolders"]
      put qsJs("window.nc.can('share')") into sUi["pageShare"]
      qsRefreshXfers
      send "qsPageUp 6" to me in 50 milliseconds
      send "qsPageNews" to me in 0 milliseconds
      send "qsDashOnce" to me in 500 milliseconds
      exit qsStart
   end if
   put qsHasOnion() into sHasOnion
   put qsCanJson() into sHasJson
   -- GUARDED (2026-09-09). btStartSession is a TorrentXT handler, not an engine
   -- command, so with org.openxtalk.library.torrent absent - or an ABI-skewed build -
   -- the engine raises, and outside any try that unwound straight out of openStack.
   -- THE CATCH MUST NOT FALL THROUGH to btLastError(), which is itself a bt* handler
   -- and would throw a SECOND time on the absent-extension path.
   --
   -- The likeliest reason a session fails is worth knowing here: libtorrent is ONE
   -- SESSION PER PROCESS, so a second copy of this stack (or the torrent-quickshare
   -- demo) open in the same engine takes the session. Links do not need it.
   put 0 into sSession
   try
      btStartSession
      put the result into sSession
      if sSession is 0 or sSession is empty then
         put 0 into sSession
         qsLog "TorrentXT would not start a session (is another file-sharing stack open?):" && btLastError()
      end if
   catch tStartErr
      put 0 into sSession
      qsLog "TorrentXT did not load, so sharing by code is off:" && line 1 of tStartErr
   end try
   if sSession is 0 then
      qsLog "What this copy has:" && qsCapabilityLine()
   else
      btSetBool sSession, "enable_dht", true
      btSetBool sSession, "enable_lsd", true
      -- UPnP + NAT-PMP: let libtorrent open a router port automatically for the web
      -- page's internet link (btMapPort). On by default in libtorrent, but set
      -- explicitly so the port mappers are certainly active.
      btSetBool sSession, "enable_upnp", true
      btSetBool sSession, "enable_natpmp", true
      btDhtAddBootstrap sSession, "router.bittorrent.com", 6881
      btDhtAddBootstrap sSession, "router.utorrent.com", 6881
      btDhtAddBootstrap sSession, "dht.transmissionbt.com", 6881
   end if
   -- the built-in demo route: a hosted app (or curl) can GET /_qs/info for live
   -- share metadata as JSON - the pattern to copy for your own routes. Register
   -- more with qsHttpRoute "POST", "/api/thing", "myHandler" (handler in this
   -- script: on myHandler pConn, pRequest ... qsHttpReply pConn, 200, ...).
   put empty into sHttpRoutes
   qsHttpRoute "GET", "/_qs/info", "qsInfoRoute"
   qsHttpRoute "GET", "/_qs/transparency", "qsTransparencyRoute"
   qsHttpRoute "GET", "/_qs/routes", "qsRoutesRoute"
   -- the live web editor (Phase C). Always registered, but every handler refuses unless
   -- the editor is enabled AND the caller is LAN-local (see qsEditReachable), so these
   -- routes are invisible (404) to Tor and to public clearweb visitors.
   put "false" into sEditOn
   put empty into sEditSalt
   put empty into sEditVerify
   put empty into sEditSession
   put 0 into sEditGen
   put the milliseconds into sHttpEtagSeed  -- fresh each launch: a restart never 304s a stale copy
   qsHttpRoute "GET", "/_edit", "qsEditPageRoute"
   qsHttpRoute "POST", "/_edit/login", "qsEditLoginRoute"
   qsHttpRoute "GET", "/_edit/api/list", "qsEditListRoute"
   qsHttpRoute "GET", "/_edit/api/read", "qsEditReadRoute"
   qsHttpRoute "PUT", "/_edit/api/write", "qsEditWriteRoute"
   qsHttpRoute "PUT", "/_edit/api/append", "qsEditAppendRoute"
   qsHttpRoute "POST", "/_edit/api/delete", "qsEditDeleteRoute"
   if sHasOnion then
      qsOnionStart
   else if sCanEncrypt is "true" then
      qsLog "Private sending is off:" && qsOnionOffReason()
   end if
   qsSweep
   -- drop keyboard focus: without this the engine focuses the first traversal
   -- control and draws a caret in it at open
   focus on nothing
   qsRefreshXfers
   -- a link or a code may already be on the clipboard (copy in chat -> open the app)
   qsClipboardSuggest
   send "qsPollOnce" to me in 0 milliseconds
   send "qsDashOnce" to me in 800 milliseconds
end qsStart

command qsStop
   local tKey, tErr
   put "false" into sPolling
   qlQuit
   if qsInBrowser() then
      exit qsStop
   end if
   qsOnionStop
   qsStopClearweb
   if sSession is not empty and sSession is not 0 then
      btStopSession sSession
   end if
   put empty into sSession
   -- the session is stopped (so we are no longer seeding them); remove any temp
   -- .enc files we created for encrypted shares so they do not pile up.
   repeat for each key tKey in sTempEnc
      try
         if there is a file sTempEnc[tKey] then
            delete file sTempEnc[tKey]
         end if
      catch tErr
      end try
   end repeat
   put empty into sTempEnc
   put empty into sOnionXfers
   put empty into sUserRoutes          -- forget custom routes; a re-share reloads .qsroutes.json
   put empty into sUserRoutesLoaded
   -- reset the bookkeeping of the rows too: torrent handle values restart at a fixed
   -- number for a fresh session, so a stale handle->code entry left here would make a
   -- reopened session's first download look like a seed with someone else's code.
   put empty into sShareCodeByHandle
   put empty into sRows
   put empty into sRowSeen
   put empty into sMade
   put empty into sStallSince
   put empty into sStallWarned
   put empty into sUi["made"]
   put empty into sUi["got"]
   put 0 into sUi["rowN"]
end qsStop

command qsPollOnce
   local tEvents, tEvent
   -- pin the stack: a `send ... in` tick has no defaultStack guarantee, and every
   -- control this reaches is named unqualified (OXT-ENGINE-NOTES 5.3)
   set the defaultStack to the short name of this stack
   if sPolling is not "true" then
      exit qsPollOnce
   end if
   if sSession is 0 or sSession is empty then
      exit qsPollOnce
   end if
   put btPoll(sSession) into tEvents
   repeat for each element tEvent in tEvents
      qsHandleEvent tEvent
   end repeat
   send "qsPollOnce" to me in 250 milliseconds
end qsPollOnce

command qsDashOnce
   local tKey, tMs, tErr
   -- pin the stack: a `send ... in` tick has no defaultStack guarantee, and every
   -- control this reaches is named unqualified (OXT-ENGINE-NOTES 5.3)
   set the defaultStack to the short name of this stack
   if sPolling is not "true" then
      exit qsDashOnce
   end if
   put 1000 into tMs
   if sTorSend is "true" or sUi["torWanted"] is true then
      qsOnionSeek true
   end if
   repeat for each key tKey in sQp
      if sQp[tKey]["moving"] is true then
         put 400 into tMs
      end if
   end repeat
   try
      qsRefreshXfers
   catch tErr
      qsLog "The window could not be drawn:" && line 1 of tErr
   end try
   send "qsDashOnce" to me in tMs milliseconds
end qsDashOnce

-- ---- sending -----------------------------------------------------------------------
-- Whatever was dropped or chosen (a path a line), by the way of sending chosen above.
command qsShareFiles pPaths
   local tPaths, tLine, tPass
   put empty into tPaths
   repeat for each line tLine in pPaths
      if tLine is not empty then
         put tLine & return after tPaths
      end if
   end repeat
   delete char -1 of tPaths
   if tPaths is empty then
      exit qsShareFiles
   end if
   put "send" into sUi["page"]
   put empty into tPass
   if sUi["lock"] is true and sUi["method"] is not "web" then
      put qsTrim(field "qsSendPass") into tPass
      if tPass is empty then
         qsSay "Type a passphrase first, or switch the lock off.", "bad"
         exit qsShareFiles
      end if
   end if
   if sUi["method"] is "link" then
      qsShareLink tPaths, tPass
      exit qsShareFiles
   end if
   if the number of lines of tPaths > 1 then
      put tPaths into sUi["pending"]
      qsAsk "One at a time, this way", "This way of sending takes one file or one folder at a time. A link takes as many as you like.", "Use a link", "qsLinkInstead"
      exit qsShareFiles
   end if
   qsShareFile tPaths, tPass
end qsShareFiles

on qsLinkInstead
   set the defaultStack to the short name of this stack
   put "link" into sUi["method"]
   qsShareFiles sUi["pending"]
   put empty into sUi["pending"]
end qsLinkInstead

command qsShareLink pPaths, pPass
   qsShareGathered qlGather(pPaths), pPass
end qsShareLink

command qsShareGathered pA, pPass
   local tE, tM
   if pA["err"] is not empty then
      qsSay pA["err"], "bad"
      exit qsShareGathered
   end if
   put qlShare(pA, pPass) into tE
   if tE is empty then
      qsSay sQlWhy, "bad"
      exit qsShareGathered
   end if
   put pA["title"] into tM["name"]
   put qsWhatOf(pA) into tM["what"]
   put qsKindIcon(pA["count"]) into tM["icon"]
   put "Your link is ready" into tM["head"]
   put sQl[tE]["link"] into tM["code"]
   put "link" into tM["word"]
   put sQl[tE]["link"] into tM["qr"]
   put pPass into tM["pass"]
   put "Send it to them, and keep this window open until they have the files." into tM["note"]
   if sUi["touch"] then
      put "Send it to them. Keep this page open and in front until they have the files." into tM["note"]
   end if
   if pPass is not empty then
      put "Tell them the passphrase in another way than the link." && tM["note"] into tM["note"]
   end if
   qsMade "link|" & tE, tM
   qsLog "Sharing " & quote & pA["title"] & quote & " by link (" & tM["what"] & ")."
   if sQuNarrow and not sUi["touch"] then
      focus on nothing
   end if
end qsShareGathered

-- Something is being shared: this is its page from now on.
command qsMade pId, pA
   put pA into sMade[pId]
   put pId into sUi["made"]
   put "send" into sUi["page"]
   put empty into sUi["sheet"]
   qsRefreshXfers
end qsMade

-- "12 files, 34 MB". PURE; pinned in the golden (say_what).
function qsWhat pCount, pBytes
   if pCount is 1 or pCount is empty then
      return qsSize(pBytes)
   end if
   return pCount & " files, " & qsSize(pBytes)
end qsWhat

-- The same under a title that may say the count already.
function qsWhatOf pA
   if pA["title"] is (pA["count"] & " files") then
      return qsSize(pA["total"])
   end if
   return qsWhat(pA["count"], pA["total"])
end qsWhatOf

function qsKindIcon pCount
   if pCount is 1 then
      return "file"
   end if
   return "files"
end qsKindIcon

-- A size in the units a file window shows: 1 MB is a million bytes. PURE; pinned
-- in the golden (say_size).
function qsSize pBytes
   local tV, tI, tWas, tOut
   if pBytes is not a number or pBytes < 1 then
      return "0 bytes"
   end if
   if pBytes < 1000 then
      if pBytes is 1 then
         return "1 byte"
      end if
      return round(pBytes) & " bytes"
   end if
   put pBytes into tV
   put 0 into tI
   repeat while tV >= 999.5 and tI < 4
      put tV / 1000 into tV
      add 1 to tI
   end repeat
   put the itemDelimiter into tWas
   set the itemDelimiter to comma
   if tV < 9.95 then
      put round(tV * 10) / 10 into tOut
   else
      put round(tV) into tOut
   end if
   put tOut && item tI of "KB,MB,GB,TB" into tOut
   set the itemDelimiter to tWas
   return tOut
end qsSize

-- How long still, in words. PURE; pinned in the golden (say_left).
function qsLeft pSecs
   if pSecs is not a number or pSecs < 0 or pSecs > 172800 then
      return empty
   end if
   if pSecs < 5 then
      return "a few seconds left"
   end if
   if pSecs < 90 then
      return round(pSecs) & " s left"
   end if
   if pSecs < 5400 then
      return round(pSecs / 60) & " min left"
   end if
   return round(pSecs / 3600) & " h left"
end qsLeft

-- "43%, 12 MB a second, 40 s left": what every moving row says. PURE; pinned.
function qsMoving pDone, pTotal, pRate
   local tOut
   if pTotal is not a number or pTotal <= 0 then
      return "Starting..."
   end if
   put trunc(pDone * 100 / pTotal) & "%" into tOut
   if pRate is a number and pRate >= 1000 then
      put ", " & qsSize(pRate) & " a second" after tOut
      if qsLeft((pTotal - pDone) / pRate) is not empty then
         put ", " & qsLeft((pTotal - pDone) / pRate) after tOut
      end if
   end if
   return tOut
end qsMoving

-- "/home/me/Documents/No Cloud Quick Share" as "Documents/No Cloud Quick Share".
function qsShortPath pPath
   local tHome, tErr
   try
      put specialFolderPath("home") into tHome
   catch tErr
      put empty into tHome
   end try
   if tHome is not empty and pPath begins with (tHome & "/") then
      return char (the number of chars of tHome + 2) to -1 of pPath
   end if
   return pPath
end qsShortPath

function qsHost pUrl
   local tWas, tOut
   put the itemDelimiter into tWas
   set the itemDelimiter to "/"
   put item 3 of pUrl into tOut
   set the itemDelimiter to tWas
   return tOut
end qsHost

-- The two buttons that always work. In a browser the page opens its own chooser,
-- because it keeps the files (qlPageBlock); what was chosen comes back as news.
command qsChooseFile
   local tErr
   if qsInBrowser() then
      get qsJs("window.nc.pick(false);''")
      exit qsChooseFile
   end if
   answer files "Choose the files to send:"
   if it is not empty then
      qsShareFiles it
   end if
end qsChooseFile

command qsChooseFolder
   if qsInBrowser() then
      get qsJs("window.nc.pick(true);''")
      exit qsChooseFolder
   end if
   answer folder "Choose the folder to send:"
   if it is not empty then
      qsShareFiles it
   end if
end qsChooseFolder

-- ---- one file or folder, without a link --------------------------------------
-- Without a passphrase this is the original flow: package the file and seed it,
-- the code IS its info-hash. With a passphrase we encrypt the file to a temp .enc
-- first and seed THAT (a neutral name, ciphertext bytes); the code then carries
-- the hash plus the real filename so the receiver can name + unlock it.
command qsShareFile pPath, pPass
   local tData, tH, tHash, tParent, tName, tPass, tM
   local tEncPath, tEncParent, tErr, tSalt, tKey, tVerifier
   put pPass into tPass
   if (sSession is 0 or sSession is empty) and sUi["method"] is not "tor" then
      qsSay "This way of sending needs TorrentXT, which did not start. Use a link.", "bad"
      exit qsShareFile
   end if
   if pPath is empty then
      exit qsShareFile
   end if
   -- separator-agnostic: normalise to "/" so the parent split works on Windows too
   replace "\" with "/" in pPath
   if the last char of pPath is "/" then
      delete the last char of pPath
   end if
   if there is no file pPath and there is no folder pPath then
      qsSay "That file is not there any more.", "bad"
      exit qsShareFile
   end if
   set the itemDelimiter to "/"
   put the last item of pPath into tName
   put item 1 to -2 of pPath into tParent
   if tParent is empty then
      put "/" into tParent
   end if
   put qsSharedRecord(pPath, tName) into tM
   -- say so AT ONCE: packaging or encrypting a big file holds everything up. Drawn
   -- before the work (VERIFY on-engine that a zero wait flushes the screen)
   qsSay "Getting " & tName & " ready...", "ok"
   wait 0 milliseconds
   -- starting any NON-web share replaces a running clearweb server (so switching
   -- transports does not leave its listener + port mapping orphaned)
   if sCwActive is "true" and sWebShare is not "true" then
      qsStopClearweb
   end if
   -- Direct web link (clearweb) branch: serve the file/folder over a plain LiveCode
   -- socket HTTP server the recipient opens in any browser. No torrent, no Tor. A
   -- passphrase does not apply (a browser cannot decrypt); the unguessable link
   -- token is the access control.
   if sWebShare is "true" then
      if sCwActive is "true" then
         qsStopClearweb                    -- one page at a time; it takes its record along
      end if
      put tM into sMade["web|"]
      qsStartClearweb pPath, tName
      exit qsShareFile
   end if
   -- FIRST-PRIORITY anonymous branch: with the Tor way chosen, the bytes ride an
   -- onion stream and NO torrent is created (mutual-exclusion invariant, section 3).
   if sTorSend is "true" then
      if not sHasOnion then
         qsSay "Private sending is off:" && qsOnionOffReason(), "bad"
         exit qsShareFile
      end if
      if not qsOnionReadyNow() then
         qsSay qsTorWords(), "bad"
         exit qsShareFile
      end if
      put tPass into tM["pass"]
      put tM into sMade["tor|"]
      if there is a folder pPath then
         -- a FOLDER over Tor is served as a browsable web page (no encryption: a
         -- browser cannot decrypt, so this is cleartext over the onion). A
         -- passphrase does not apply to a folder share.
         if tPass is not empty then
            put empty into sMade["tor|"]["pass"]
            qsLog "A folder is shared as a browsable Tor web page, which a browser cannot decrypt - sharing it UNENCRYPTED (both IPs still hidden). Send a single file to encrypt."
         end if
         qsStartOnionFolder pPath, tName
         exit qsShareFile
      end if
      qsStartOnionShare pPath, tName, tPass
      exit qsShareFile
   end if
   if tPass is not empty and not sCanEncrypt then
      qsSay "A passphrase needs SodiumXT. Nothing was shared.", "bad"
      exit qsShareFile
   end if
   put "Your code is ready" into tM["head"]
   put "code" into tM["word"]
   if tPass is empty then
      -- plaintext share (original behaviour): seed the file as-is
      put btCreateTorrent(pPath, 0, 0, qsTracker()) into tData
      if tData is empty then
         qsSay "That could not be packed:" && btLastError(), "bad"
         exit qsShareFile
      end if
      put btAddTorrentFile(sSession, tData, tParent) into tH
      if tH is 0 then
         qsSay "Sharing could not start:" && btLastError(), "bad"
         exit qsShareFile
      end if
      put btInfoHash(tH) into tHash
      if tHash is empty then
         qsSay "Almost: the code is not ready yet. Try again in a moment.", "bad"
         exit qsShareFile
      end if
      put tHash into sShareCode
      put tHash into sShareCodeByHandle[tH]   -- retain THIS share's code (My Shares)
      put tHash into tM["code"]
      put "They paste it into their copy of this app. Keep this window open until they have it. A code without a passphrase is not encrypted." into tM["note"]
      qsLog "Got a code for" && quote & tName & quote & "."
   else
      -- encrypted share: derive a key from the passphrase + a fresh random salt
      -- (the salt rides in the share code), encrypt to a temp .enc with SodiumXT,
      -- then seed the ciphertext.
      if there is a folder pPath then
         qsSay "A code can lock one file, not a folder. Use a link for that.", "bad"
         exit qsShareFile
      end if
      put qsTempEncPath() into tEncPath
      try
         put sxRandomBytes(16) into tSalt
         put sxPwHash(textEncode(tPass, "UTF-8"), tSalt, 32, "2", sxPwMemInteractive()) into tKey
         -- a small authenticator so the receiver can check the passphrase up front
         put sxSecretBox(textEncode(kQsVerify, "ASCII"), tKey) into tVerifier
      catch tErr
         qsSay "The file could not be locked:" && line 1 of tErr, "bad"
         exit qsShareFile
      end try
      put qsEncryptFile(pPath, tEncPath, tKey) into tErr
      if tErr is not empty then
         qsSay "The file could not be locked:" && line 1 of tErr, "bad"
         exit qsShareFile
      end if
      set the itemDelimiter to "/"
      put item 1 to -2 of tEncPath into tEncParent
      if tEncParent is empty then
         put "/" into tEncParent
      end if
      put btCreateTorrent(tEncPath, 0, 0, qsTracker()) into tData
      if tData is empty then
         qsSay "The locked file could not be packed:" && btLastError(), "bad"
         exit qsShareFile
      end if
      put btAddTorrentFile(sSession, tData, tEncParent) into tH
      if tH is 0 then
         qsSay "Sharing could not start:" && btLastError(), "bad"
         exit qsShareFile
      end if
      put btInfoHash(tH) into tHash
      if tHash is empty then
         qsSay "Almost: the code is not ready yet. Try again in a moment.", "bad"
         exit qsShareFile
      end if
      put tName into sXferName[toLower(tHash)]    -- show the REAL name locally
      put tEncPath into sTempEnc[toLower(tHash)]  -- clean up on close
      put qsMakeCode(tHash, tName, tSalt, tVerifier) into sShareCode
      put sShareCode into sShareCodeByHandle[tH]   -- retain THIS share's code (My Shares)
      put sShareCode into tM["code"]
      put tPass into tM["pass"]
      put "They paste it into their copy of this app. Tell them the passphrase in another way than the code. Keep this window open until they have it." into tM["note"]
      qsLog "Encrypted" && quote & tName & quote & " and got a code for it."
   end if
   put empty into sUi["toast"]
   qsMade "torrent|" & tH, tM
end qsShareFile

-- What the page of a share says about the file itself.
function qsSharedRecord pPath, pName
   local tM, tSize
   put pName into tM["name"]
   if there is a folder pPath then
      put "files" into tM["icon"]
      put "A folder" into tM["what"]
   else
      put "file" into tM["icon"]
      put qsFileSize(pPath) into tSize
      put qsSize(tSize) into tM["what"]
   end if
   return tM
end qsSharedRecord

-- ---- copying -----------------------------------------------------------------------
-- Puts text on the clipboard, and says so on the button that was pressed.
command qsCopyText pText, pButton
   local tErr
   if qsInBrowser() then
      get qsJs("window.nc.copy('" & qlWrap(textEncode(pText, "UTF-8")) & "');''")
   else
      try
         set the clipboardData["text"] to pText
      catch tErr
         qsSay "The clipboard is in use by another app. Try again.", "bad"
         exit qsCopyText
      end try
   end if
   put pText into sClipSuggested          -- never offered back to be received
   put pButton into sUi["flash"]
   put the milliseconds + 1600 into sUi["flashMs"]
   qsPaint
   send "qsPaintDue" to me in 1650 milliseconds
end qsCopyText

command qsCopyMade pWhat, pButton
   local tText
   put sMade[sUi["made"]][pWhat] into tText
   if tText is not empty then
      qsCopyText tText, pButton
   end if
end qsCopyMade

-- A phone's own "send this to" list.
command qsShareOut
   get qsJs("window.nc.share('" & qlWrap(textEncode(sMade[sUi["made"]]["code"], "UTF-8")) & "','" \
         & qlWrap(textEncode(sMade[sUi["made"]]["name"], "UTF-8")) & "');''")
end qsShareOut

-- The square for a phone's camera (BarcodeXT, where this engine has it). Drawn
-- once for each link and size.
command qsPutQr pText, pL, pT, pSize
   local tA, tErr, tScale, tKey, tSide
   put pText & "|" & pSize into tKey
   if sUi["qrKey"] is not tKey then
      put tKey into sUi["qrKey"]
      put empty into sUi["qrSide"]
      try
         put bcCreate(pText, "QR Code", 1) into tA
         put max(1, (pSize - 8) div tA["width"]) into tScale
         if tScale > 1 then
            put bcCreate(pText, "QR Code", tScale) into tA
         end if
         put tA["width"] into tSide
         set the lockLoc of image "qsQr" to false
         set the width of image "qsQr" to tSide
         set the height of image "qsQr" to tA["height"]
         set the imageData of image "qsQr" to tA["imageData"]
         set the lockLoc of image "qsQr" to true
         put tSide into sUi["qrSide"]
      catch tErr
         put 0 into sUi["qrSide"]
      end try
   end if
   if sUi["qrSide"] is a number and sUi["qrSide"] > 0 then
      put sUi["qrSide"] into tSide
      set the topLeft of image "qsQr" to round(pL + (pSize - tSide) / 2) & comma & round(pT + (pSize - tSide) / 2)
      quShow "image qsQr"
   end if
end qsPutQr

-- Fill the passphrase field with a strong, phone-typeable passphrase: 4 groups of
-- 4 from an unambiguous alphabet (no 0/O, 1/l/i, or 8/B look-alikes), bytes
-- from libsodium's CSPRNG. ~78 bits before the tiny mod-30 bias - far beyond
-- what an offline Argon2id guess could ever chew through for a file share.
command qsSuggestPass
   local tBytes, tOut, tI, tN
   if not sCanEncrypt then
      exit qsSuggestPass
   end if
   put sxRandomBytes(16) into tBytes
   put "" into tOut
   repeat with tI = 1 to 16
      put byteToNum(byte tI of tBytes) into tN
      put char ((tN mod 30) + 1) of "abcdefghjkmnpqrstuvwxyz2345679" after tOut
      if tI mod 4 is 0 and tI < 16 then
         put "-" after tOut
      end if
   end repeat
   put tOut into field "qsSendPass"
   qsPaint
end qsSuggestPass

-- ---- receiving ------------------------------------------------------------------
-- A link or a code from anywhere: dropped, pasted, on the clipboard, or in the
-- address the page was opened with.
command qsTakeText pText
   put "get" into sUi["page"]
   put empty into sUi["sheet"]
   put empty into sUi["why"]
   put qsTrim(line 1 of qsTrim(pText)) into field "qsRecvCode"
   if qlLooksLikeLink(field "qsRecvCode") then
      qsGetFile
   else
      qsPaint
   end if
end qsTakeText

command qsPasteIn
   local tText, tErr
   if qsInBrowser() then
      get qsJs("window.nc.paste();''")
      exit qsPasteIn
   end if
   try
      put qsTrim(the clipboardData["text"]) into tText
   catch tErr
      put empty into tText
   end try
   if tText is empty then
      qsSay "There is no text on the clipboard.", "bad"
   else
      qsTakeText tText
   end if
end qsPasteIn

-- Whether a code says it needs a passphrase (a link says so when it is looked up).
function qsCodeLocked pCode
   local tWas, tYes
   if pCode begins with kCodePrefix then
      return true
   end if
   if pCode begins with kTorCodePrefix then
      put the itemDelimiter into tWas
      set the itemDelimiter to ":"
      put (item 5 of pCode is not empty) into tYes
      set the itemDelimiter to tWas
      return tYes
   end if
   return false
end qsCodeLocked

-- The receive page says what is wrong where the user is looking.
command qsGetWrong pWhy
   put pWhy into sUi["why"]
   qsLog pWhy
   qsPaint
end qsGetWrong

-- A plain code is a magnet or a bare info-hash (the original flow). A code that
-- begins with the BTXQS1: prefix is a LOCKED share: it carries the info-hash and
-- the real filename, and needs the passphrase. We stash the passphrase + name
-- against the hash so qsMaybeDecryptFinished can unlock the .enc when it lands.
command qsGetFile
   local tCode, tMag, tH, tHash, tName, tPass, tRest, tB64, tB64Salt, tB64Verify, tSalt, tKey, tP, tStage
   put empty into sUi["why"]
   put qsTrim(field "qsRecvCode") into tCode
   if tCode is empty then
      exit qsGetFile
   end if
   if qlLooksLikeLink(tCode) then
      put qlLinkParse(tCode, qlHome()) into tP
      if tP["err"] is not empty then
         qsGetWrong tP["err"]
         exit qsGetFile
      end if
      put qlLookFor(tP) into tH
      if tH is empty then
         qsGetWrong sQlWhy
         exit qsGetFile
      end if
      put empty into field "qsRecvCode"
      put empty into field "qsRecvPass"
      put tH into sUi["got"]
      put "get" into sUi["page"]
      qsRefreshXfers
      exit qsGetFile
   end if
   if qsInBrowser() then
      if qsLooksLikeCode(tCode) then
         qsGetWrong "That is a code for the desktop app. Ask for a link instead."
      else
         qsGetWrong "That is not a link from No Cloud Quick Share."
      end if
      exit qsGetFile
   end if
   put qsTrim(field "qsRecvPass") into tPass
   -- an anonymous (Tor) share code routes through the onion path, checked first
   if tCode begins with kTorCodePrefix then
      qsReceiveOnion tCode
      exit qsGetFile
   end if
   if sSession is 0 or sSession is empty then
      qsGetWrong "A code needs TorrentXT, which did not start. Ask for a link instead."
      exit qsGetFile
   end if
   if tCode begins with kCodePrefix then
      -- locked share code: BTXQS1:<hash>:<base64 name>:<base64 salt>:<base64 verifier>
      if not sCanEncrypt then
         qsGetWrong "This code is locked, and unlocking needs SodiumXT." && qsEncryptAdvice()
         exit qsGetFile
      end if
      if tPass is empty then
         qsGetWrong "This code is locked. Type the passphrase you were given."
         exit qsGetFile
      end if
      put char ((the number of chars of kCodePrefix) + 1) to -1 of tCode into tRest
      set the itemDelimiter to ":"
      put item 1 of tRest into tHash
      put item 2 of tRest into tB64
      put item 3 of tRest into tB64Salt
      put item 4 of tRest into tB64Verify
      put toLower(tHash) into tHash
      if (the number of chars of tHash is not 40 and the number of chars of tHash is not 64) or not qsIsHex(tHash) then
         qsGetWrong "That code is damaged. Ask for it again, and copy all of it."
         exit qsGetFile
      end if
      if tB64Salt is empty then
         qsGetWrong "That code is not whole. Ask for it again, and copy all of it."
         exit qsGetFile
      end if
      -- a name from somebody else never steers where the file goes
      put qsSafeLeaf(textDecode(base64Decode(tB64), "UTF-8")) into tName
      if tName is empty then
         put ("shared-file-" & tHash) into tName
      end if
      -- derive the same key the sender used (passphrase + the salt from the code)
      put base64Decode(tB64Salt) into tSalt
      try
         put sxPwHash(textEncode(tPass, "UTF-8"), tSalt, 32, "2", sxPwMemInteractive()) into tKey
      catch tH
         qsGetWrong "That code is damaged. Ask for it again, and copy all of it."
         exit qsGetFile
      end try
      -- CHECK THE PASSPHRASE NOW, before downloading anything: if the verifier in
      -- the code does not open with this key, the passphrase is wrong, so we ask
      -- again and never pull the .enc to disk. (Older codes have no verifier; those
      -- fall back to verify-on-finish.)
      if tB64Verify is not empty and not qsKeyOpensVerifier(tKey, tB64Verify) then
         qsGetWrong "That is not the passphrase for this file."
         select text of field "qsRecvPass"
         exit qsGetFile
      end if
      put tKey into sPendingKey[tHash]
      put tName into sPendingName[tHash]
      put tName into sXferName[tHash]            -- show the real name while it downloads
      put "magnet:?xt=urn:btih:" & tHash & "&tr=" & qsTracker() into tMag
   else
      -- accept a full magnet link, or a bare 40-hex (v1) / 64-hex (v2) info-hash
      if tCode begins with "magnet:" then
         put tCode into tMag
      else
         put toLower(tCode) into tCode
         if (the number of chars of tCode is not 40 and the number of chars of tCode is not 64) or not qsIsHex(tCode) then
            qsGetWrong "That is neither a link nor a code. Copy all of what you were sent."
            exit qsGetFile
         end if
         put "magnet:?xt=urn:btih:" & tCode & "&tr=" & qsTracker() into tMag
      end if
   end if
   -- It arrives in a folder of its own and moves into place when it is whole: what
   -- it is called is not known yet, and libtorrent writes over a file of the same
   -- name. The folder's name comes from the code, so the same code pasted again
   -- goes on where it stopped.
   put qsCodeStage(tMag) into tStage
   create folder tStage
   put btAddMagnet(sSession, tMag, tStage) into tH
   if tH is 0 then
      qsGetWrong "The download could not start:" && btLastError()
      delete folder tStage
      exit qsGetFile
   end if
   put tStage into sCodeStage[tH]
   put empty into field "qsRecvCode"
   put empty into field "qsRecvPass"
   qsLog "Downloading to" && qsSaveFolder() & "."
   if the width of this stack < 840 then
      put "moves" into sUi["page"]
   end if
   qsSay "It is on its way. The sender has to have their window open.", "ok"
   qsRefreshXfers
end qsGetFile

function qsCodeStage pMagnet
   local tSum, tHex
   put sha1Digest(textEncode(pMagnet, "UTF-8")) into tSum
   get binaryDecode("H16", tSum, tHex)
   return qsSaveFolder() & "/.code-" & tHex
end qsCodeStage

-- A download by code is whole: into its place, under a name that is free. (Moving
-- it is libtorrent's to do, because it goes on passing it on; qsCodeMoved hears
-- when that is done.)
command qsCodePlace pTorrent, pName
   local tSave, tTo, tErr
   put qsSaveFolder() into tSave
   put tSave into tTo
   if there is a file (tSave & "/" & pName) or there is a folder (tSave & "/" & pName) then
      -- the name is taken by something else, so it gets a folder of its own
      put qlFreePath(tSave, pName & " (from a code)") into tTo
      create folder tTo
   end if
   try
      get btMoveStorage(pTorrent, tTo)
   catch tErr
      qsLog "It could not be moved into place:" && line 1 of tErr
      put sCodeStage[pTorrent] into tTo
   end try
   put tTo & "/" & pName into sCodeSaved[pTorrent]
end qsCodePlace

command qsCodeMoved pTorrent
   local tErr
   if sCodeStage[pTorrent] is empty then
      exit qsCodeMoved
   end if
   try
      delete folder sCodeStage[pTorrent]     -- only ever an empty one
   catch tErr
   end try
   delete variable sCodeStage[pTorrent]
end qsCodeMoved

-- ---- the offer behind a link ------------------------------------------------------
-- The link's own words for what is going on (the transport calls these).
command qsCardCame pE
   if sQl[pE]["state"] is "locked" then
      qsLog "Found the sender. The files are locked with a passphrase."
   else
      qsLog "Found the sender of " & quote & sQl[pE]["title"] & quote & " (" & qsWhat(sQl[pE]["count"], sQl[pE]["total"]) & ")."
   end if
   qsRefreshXfers
end qsCardCame

command qsUnlockOffer
   local tPhrase
   put qsTrim(field "qsRecvPass") into tPhrase
   if tPhrase is empty then
      exit qsUnlockOffer
   end if
   if qlUnlock(sUi["got"], tPhrase) then
      put empty into sUi["why"]
      put empty into field "qsRecvPass"
   else
      put "That is not the passphrase for these files." into sUi["why"]
   end if
   qsPaint
end qsUnlockOffer

command qsLeaveOffer
   local tE
   put sUi["got"] into tE
   put empty into sUi["got"]
   put empty into sUi["why"]
   if sQl[tE] is an array and sQl[tE]["state"] is not "done" then
      qlClose tE
   end if
   qsRefreshXfers
end qsLeaveOffer

command qsReceived pE
   qsLog "Received " & quote & sQl[pE]["title"] & quote && qsShortPath(sQl[pE]["saved"])
   qsRefreshXfers
   if sUi["got"] is not pE or sUi["page"] is not "get" then
      qsSay sQl[pE]["title"] & " has arrived.", "ok"
   end if
end qsReceived

command qsDelivered pE
   qsLog quote & sQl[pE]["title"] & quote && "was downloaded (" & sQl[pE]["given"] & " so far)."
   qsRefreshXfers
   if sUi["made"] is not ("link|" & pE) or sUi["page"] is not "send" then
      qsSay sQl[pE]["title"] & " was downloaded.", "ok"
   end if
end qsDelivered

command qsFailed pE
   qsLog quote & sQl[pE]["title"] & quote & ":" && qsWhyWords(pE)
   qsRefreshXfers
   if sUi["got"] is not pE or sUi["page"] is not "get" then
      qsSay sQl[pE]["title"] & " did not arrive." && qsWhyWords(pE), "bad"
   end if
end qsFailed

-- One of the files being shared is not what it was.
command qsBroken pE
   qsSay sQl[pE]["title"] & " has changed or gone since you shared it. Share it again.", "bad"
   qsTouched
end qsBroken

-- Why something did not arrive, in words somebody can act on.
function qsWhyWords pE
   local tA
   put sQl[pE] into tA
   switch tA["why"]
      case "over"
         return "The sender has closed the link. Ask them to share the files again."
      case "gone"
         return "The sender did not come back. Ask them for a new link."
      case "changed"
         return "One of the files changed while it was being sent. Ask the sender to share it again."
      case "noway"
         if tA["relayMax"] is a number and tA["cardRelay"] is "1" then
            return "Your two networks allow no direct connection, and only files up to " & qsSize(tA["relayMax"]) & " can go through " & qsHost(tA["url"]) & ". Try from another network, or a phone's."
         end if
         return "Your two networks allow no direct connection. Try from another network, or a phone's."
      case "norelay"
         return "Your two networks allow no direct connection, and the sender allows no other way."
      case "spent"
         return qsHost(tA["url"]) & " has passed on as much as it can for now. Try again tomorrow, or from another network."
      case "quiet"
         return "Nothing came any more. Check both internet connections."
      case "disk"
         return tA["whyText"]
      case "list"
         return "What came could not be read. Ask the sender to share it again."
      default
         return "The connection broke."
   end switch
end qsWhyWords

function qsRouteWords pE
   switch sQl[pE]["route"]
      case "direct"
         return "Straight from the sender, encrypted."
      case "relay"
         return "Through " & qsHost(sQl[pE]["url"]) & ", in sealed pieces, because your networks allow no direct connection."
      default
         return "Finding the way to the sender..."
   end switch
end qsRouteWords

-- ---- clipboard auto-detect (the copy -> open -> Enter receive flow) ----------
-- Does this text LOOK like something the Receive box accepts? A link, a bare
-- 40/64-hex info-hash, a locked (BTXQS1:) or Tor (BTXTOR1:) code, or a magnet link.
function qsLooksLikeCode pText
   local tHex, tI
   if pText begins with kCodePrefix or pText begins with kTorCodePrefix then
      return true
   end if
   if pText begins with "magnet:" then
      return true
   end if
   if the number of chars of pText is not 40 and the number of chars of pText is not 64 then
      return false
   end if
   put toLower(pText) into tHex
   repeat with tI = 1 to the number of chars of tHex
      if char tI of tHex is not in "0123456789abcdef" then
         return false
      end if
   end repeat
   return true
end qsLooksLikeCode

-- Is this a link or a code WE made (and is still live)? Offering the user a download
-- of their own outbound share - fresh on the clipboard from the Copy button -
-- would be nonsense, so those never pre-fill the Receive box.
-- A code can be a bare 40-hex info-hash (qsShareFile's plain path), and
-- two all-digit hashes with one "e" compare as NUMBERS under a bare `is`
-- (suite engine note 2.11), so each side carries a letter: text, case-folded
-- as before (a hash is the same hash in either case).
function qsIsOwnCode pCode
   local tK
   if pCode is not empty and ("c" & pCode) is ("c" & sShareCode) then
      return true
   end if
   repeat for each key tK in sShareCodeByHandle
      if ("c" & sShareCodeByHandle[tK]) is ("c" & pCode) then
         return true
      end if
   end repeat
   if ("c" & sActiveShare["code"]) is ("c" & pCode) then
      return true
   end if
   repeat for each key tK in sQl
      if sQl[tK]["role"] is "host" and ("c" & sQl[tK]["link"]) is ("c" & pCode) then
         return true
      end if
   end repeat
   return false
end qsIsOwnCode

-- If the clipboard holds something code-shaped and the Receive box is empty,
-- pre-fill it so receiving collapses to copy -> open -> Enter. Runs at start
-- and whenever the window comes back to the front (resumeStack). Polite by
-- construction: never overwrites user input, offers each clipboard value only
-- once, and ignores our own outbound codes. The try guards the clipboard read
-- (it can fail transiently when another app holds the clipboard on Windows).
command qsClipboardSuggest
   local tClip, tErr
   if sUi["built"] is not kQsUiVersion or qsInBrowser() then
      exit qsClipboardSuggest
   end if
   put "" into tClip
   try
      put qsTrim(the clipboardData["text"]) into tClip
   catch tErr
      exit qsClipboardSuggest
   end try
   if tClip is empty or ("c" & tClip) is ("c" & sClipSuggested) then
      exit qsClipboardSuggest
   end if
   put tClip into sClipSuggested   -- one offer per value, even if it is declined
   if not (qsLooksLikeCode(tClip) or qlLooksLikeLink(tClip)) then
      exit qsClipboardSuggest
   end if
   if qsIsOwnCode(tClip) or the number of lines of tClip > 1 then
      exit qsClipboardSuggest
   end if
   if qsTrim(field "qsRecvCode") is not empty or sUi["got"] is not empty then
      exit qsClipboardSuggest
   end if
   put tClip into field "qsRecvCode"
   put "get" into sUi["page"]
   qsPaint
   qsSay "Found this on your clipboard. Press Continue to receive it.", "ok"
end qsClipboardSuggest

-- True when pText is non-empty and every char is 0-9 or a-f (callers lowercase
-- first). A share code used to be checked for LENGTH only, and libtorrent 2.0.x's
-- magnet parser ignores from_hex's failure (2.1.1 checks it), so on the Linux and mac
-- builds a 40-character non-hex code made btAddMagnet join a garbage swarm instead of
-- refusing (found 2026-09-24 while pinning register #17). Verified statically; needs
-- an OXT pass.
function qsIsHex pText
   local tI
   if pText is empty then
      return false
   end if
   repeat with tI = 1 to the number of chars of pText
      if offset(char tI of pText, "0123456789abcdef") is 0 then
         return false
      end if
   end repeat
   return true
end qsIsHex

-- ---- the transfers: one row for everything that is live -----------------------
-- sRows is what the list shows, newest first: "id" (a stable "type|key"), "name",
-- "status" (one line in words), "pct" (or empty), "icon", "ink", and whether it has
-- something to "copy" or to "show".
command qsRow @pRows, pId, pName, pStatus, pPct, pIcon, pInk, pCopy, pShow
   local tN
   add 1 to pRows["n"]
   put pRows["n"] into tN
   if sRowSeen[pId] is empty then
      add 1 to sRowSerial
      put sRowSerial into sRowSeen[pId]
   end if
   put pId into pRows[tN]["id"]
   put pName into pRows[tN]["name"]
   put pStatus into pRows[tN]["status"]
   put pPct into pRows[tN]["pct"]
   put pIcon into pRows[tN]["icon"]
   put pInk into pRows[tN]["ink"]
   put pCopy into pRows[tN]["copy"]
   put pShow into pRows[tN]["show"]
   put sRowSeen[pId] into pRows[tN]["seen"]
end qsRow

function qsRowOf pId
   local tI
   repeat with tI = 1 to sUi["rowN"]
      if sRows[tI]["id"] is pId then
         return sRows[tI]
      end if
   end repeat
   return empty
end qsRowOf

command qsRefreshXfers
   local tRows, tDown, tUp, tI, tJ, tOrder, tNew, tWas
   if sUi["built"] is not kQsUiVersion then
      exit qsRefreshXfers
   end if
   put 0 into tRows["n"]
   put 0 into tDown
   put 0 into tUp
   qsRowsTorrent tRows, tDown, tUp
   qsRowsTor tRows
   qsRowsLink tRows, tDown, tUp
   -- the newest first
   put empty into tOrder
   repeat with tI = 1 to tRows["n"]
      put tRows[tI]["seen"] & comma & tI & return after tOrder
   end repeat
   set the itemDelimiter to comma
   sort lines of tOrder descending numeric by item 1 of each
   put 0 into tJ
   put empty into tNew
   repeat for each line tI in tOrder
      add 1 to tJ
      put tRows[item 2 of tI] into tNew[tJ]
   end repeat
   put tNew into sRows
   put tJ into sUi["rowN"]
   qsFootWords tDown, tUp
   if qsInBrowser() then
      qsPageTitle
   end if
   qsPaint
end qsRefreshXfers

command qsRowsTorrent @pRows, @pDown, @pUp
   local tCount, tI, tH, tS, tName, tNow, tLive, tHash, tMine, tPct, tSay, tIcon, tInk, tShow, tPeers, tK, tMoving
   if sSession is 0 or sSession is empty then
      exit qsRowsTorrent
   end if
   put the milliseconds into tNow   -- one clock read per pass (the perf playbook)
   put btTorrentCount(sSession) into tCount
   repeat with tI = 0 to (tCount - 1)
      put btTorrentHandleAt(sSession, tI) into tH
      if tH is 0 then
         next repeat
      end if
      put btTorrentStatus(tH) into tS
      put 1 into tLive[tH]
      put (sShareCodeByHandle[tH] is not empty) into tMine
      -- show the REAL name for an encrypted transfer (the swarm sees the .enc name)
      put toLower(tS["infoHashV1"]) into tHash
      put tS["name"] into tName
      if tHash is not empty and sXferName[tHash] is not empty then
         put sXferName[tHash] into tName
      end if
      if tName is empty then
         put "A file sent by code" into tName
      end if
      put tS["numPeers"] into tPeers
      put empty into tPct
      put empty into tShow
      put false into tMoving
      put "accent" into tInk
      if tS["error"] is not empty then
         put "Stopped:" && tS["error"] into tSay
         put "bad" into tInk
         put "down" into tIcon
      else if tMine then
         put "up" into tIcon
         -- (libtorrent's rate runs down over a minute after the last byte went)
         if tS["allTimeUpload"] is not sUpAt[tH]["sum"] then
            put tS["allTimeUpload"] into sUpAt[tH]["sum"]
            put tNow into sUpAt[tH]["ms"]
         end if
         put (sUpAt[tH]["sum"] > 0 and tNow - sUpAt[tH]["ms"] < 3000) into tMoving
         if tMoving and tS["uploadRate"] is a number and tS["uploadRate"] >= 1000 then
            put "Sending, " & qsSize(tS["uploadRate"]) & " a second" into tSay
         else if tS["allTimeUpload"] is a number and tS["allTimeUpload"] > 0 then
            put "Sent " & qsSize(tS["allTimeUpload"]) & " so far" into tSay
            put "ok" into tInk
         else if tS["state"] is 1 or tS["state"] is 2 or tS["state"] is 7 then
            put "Checking the files..." into tSay
         else
            put "Waiting for somebody to use the code" into tSay
         end if
      else if tS["progress"] is a number and tS["progress"] >= 1 then
         put "Done. Still passing it on" into tSay
         put "check" into tIcon
         put "ok" into tInk
         put "yes" into tShow
      else
         put "down" into tIcon
         -- stall coaching: a download at ZERO peers for 45 s reads as "broken" when
         -- it usually means "the sender closed their window"
         if tPeers is 0 and sStallSince[tH] is empty then
            put tNow into sStallSince[tH]
         else if tPeers is a number and tPeers > 0 then
            delete variable sStallSince[tH]
         end if
         if sStallSince[tH] is not empty and tNow - sStallSince[tH] > 45000 then
            put "Waiting for the sender to open their window" into tSay
            put "warn" into tInk
            if sStallWarned[tH] is not "true" then
               put "true" into sStallWarned[tH]
               qsLog "No peers for" && quote & tName & quote && "yet. It starts by itself when the sender's window is open."
            end if
         else if tS["totalWanted"] is a number and tS["totalWanted"] > 0 and tS["name"] is not empty then
            put tS["progress"] * 100 into tPct
            put qsMoving(tS["totalDone"], tS["totalWanted"], tS["downloadRate"]) into tSay
         else
            put 0 into tPct
            put "Looking for the sender..." into tSay
         end if
      end if
      qsRow pRows, "torrent|" & tH, tName, tSay, tPct, tIcon, tInk, "yes", tShow
      -- (a finished one's rate takes a while to run down to nothing)
      if tS["downloadRate"] is a number and not tMine and tPct is not empty then
         add tS["downloadRate"] to pDown
      end if
      if tMoving is true and tS["uploadRate"] is a number then
         add tS["uploadRate"] to pUp
      end if
   end repeat
   -- prune stall bookkeeping for torrents that no longer exist (the keys list
   -- is snapshotted once, so deleting inside the loop is safe)
   repeat for each line tK in the keys of sStallSince
      if tLive[tK] is empty then
         delete variable sStallSince[tK]
         delete variable sStallWarned[tK]
      end if
   end repeat
end qsRowsTorrent

-- Tor, and the web page this computer serves: neither has a torrent handle.
command qsRowsTor @pRows
   local tK, tE, tSay, tPct, tIcon, tInk, tBusy, tShow
   put false into tBusy
   repeat for each key tK in sOnionXfers
      put sOnionXfers[tK] into tE
      put empty into tPct
      put empty into tShow
      put "accent" into tInk
      put "up" into tIcon
      if tE["dir"] is "receiving" then
         put "down" into tIcon
      end if
      if tE["state"] is "done" then
         put "ok" into tInk
         if tE["dir"] is "receiving" then
            put "check" into tIcon
            put "Done, over Tor" into tSay
            put "yes" into tShow
         else
            put "Sent, over Tor" into tSay
         end if
      else if tE["state"] is "error" then
         put "bad" into tInk
         put "Stopped before the end" into tSay
      else if tE["state"] is "connecting" or tE["total"] is 0 then
         put 0 into tPct
         put "Connecting over Tor..." into tSay
      else
         put tE["got"] * 100 / tE["total"] into tPct
         put trunc(tPct) & "%, " & qsSize(tE["got"]) & " of " & qsSize(tE["total"]) & ", over Tor" into tSay
      end if
      if tE["dir"] is not "receiving" then
         put true into tBusy
      end if
      qsRow pRows, "onion|" & tK, tE["name"], tSay, tPct, tIcon, tInk, empty, tShow
   end repeat
   if sActiveShare["service"] is not empty then
      if sActiveShare["revealed"] is not "true" then
         put "Getting a private address. This can take a minute..." into tSay
         put "accent" into tInk
      else if sActiveShare["kind"] is "folder" then
         put "Open in Tor Browser while this window is open" into tSay
         put "ok" into tInk
      else
         put "Waiting for somebody to use the code" into tSay
         put "accent" into tInk
      end if
      qsRow pRows, "tor|", sActiveShare["name"], tSay, empty, "shield", tInk, sActiveShare["code"], empty
   end if
   if sCwActive is "true" then
      qsRow pRows, "web|", sCwName, qsCwWords(), empty, "screen", "ok", "yes", empty
   end if
end qsRowsTor

command qsRowsLink @pRows, @pDown, @pUp
   local tE, tA, tK, tP, tGoing, tBest, tRate, tDial, tSay, tPct, tInk, tIcon, tShow
   repeat for each key tE in sQl
      put sQl[tE] into tA
      put empty into tPct
      put empty into tShow
      put "accent" into tInk
      if tA["role"] is "host" then
         put "up" into tIcon
         put 0 into tGoing
         put 0 into tDial
         put 0 into tRate
         put empty into tBest
         repeat for each key tK in sQp
            put sQp[tK]["e"] into tP
            if tP is not tE then
               next repeat
            end if
            if sQp[tK]["state"] is "going" then
               add 1 to tGoing
               if sQp[tK]["rate"] is a number then
                  add sQp[tK]["rate"] to tRate
               end if
               if tBest is empty or sQp[tK]["got"] > tBest then
                  put sQp[tK]["got"] into tBest
               end if
            else if sQp[tK]["state"] is "hello" and the milliseconds - sQp[tK]["seenMs"] < 60000 then
               add 1 to tDial
            end if
         end repeat
         add tRate to pUp
         if tGoing > 0 then
            if tA["total"] > 0 then
               put tBest * 100 / tA["total"] into tPct
            end if
            if tGoing is 1 then
               put qsMoving(tBest, tA["total"], tRate) into tSay
            else
               put "Sending to " & tGoing & " people, " & qsSize(tRate) & " a second" into tSay
            end if
         else if tA["state"] is "opening" then
            put "Getting the link ready..." into tSay
         else if tA["state"] is "unmet" then
            put "Cannot reach " & qsHost(tA["url"]) & ". Trying again..." into tSay
            put "bad" into tInk
         else if tA["state"] is "over" then
            put "This link was closed. Share the files again" into tSay
            put "bad" into tInk
         else if tDial > 0 then
            put "Somebody has opened it" into tSay
         else if tA["given"] > 0 then
            put "ok" into tInk
            switch tA["given"]
               case 1
                  put "Downloaded once. Still open" into tSay
                  break
               case 2
                  put "Downloaded twice. Still open" into tSay
                  break
               default
                  put "Downloaded " & tA["given"] & " times. Still open" into tSay
            end switch
         else
            put "Waiting for somebody to open it" into tSay
         end if
         qsRow pRows, "link|" & tE, tA["title"], tSay, tPct, tIcon, tInk, "yes", empty
      else
         put "down" into tIcon
         switch tA["state"]
            case "run"
               put 0 into tRate
               if sQp[tE & "|host"]["rate"] is a number then
                  put sQp[tE & "|host"]["rate"] into tRate
               end if
               add tRate to pDown
               put 0 into tPct
               if tA["total"] > 0 then
                  put tA["got"] * 100 / tA["total"] into tPct
               end if
               if tA["got"] is 0 then
                  put "Finding the way to the sender..." into tSay
               else
                  put qsMoving(tA["got"], tA["total"], tRate) into tSay
               end if
               break
            case "done"
               put "Done, " & qsWhat(tA["count"], tA["total"]) into tSay
               put "ok" into tInk
               put "check" into tIcon
               put "yes" into tShow
               break
            case "ready"
               put "Waiting for you to say yes" into tSay
               break
            case "locked"
               put "Locked with a passphrase" into tSay
               put "lock" into tIcon
               break
            case "fail"
               put "Did not arrive" into tSay
               put "bad" into tInk
               break
            case "absent"
               put "Waiting for the sender to open their window" into tSay
               put "warn" into tInk
               break
            case "unmet"
               put "Cannot reach " & qsHost(tA["url"]) & ". Trying again..." into tSay
               put "bad" into tInk
               break
            default
               put "Looking for the sender..." into tSay
         end switch
         if tA["title"] is empty then
            put "Files from a link" into tA["title"]
         end if
         if qsInBrowser() then
            put empty into tShow
         end if
         qsRow pRows, "link|" & tE, tA["title"], tSay, tPct, tIcon, tInk, empty, tShow
      end if
   end repeat
end qsRowsLink

-- The foot: whether this copy is connected, and how fast things go.
command qsFootWords pDown, pUp
   local tD, tErr, tNodes
   put empty into sUi["rates"]
   if pUp >= 1000 then
      put "Sending " & qsSize(pUp) & " a second" into sUi["rates"]
   end if
   if pDown >= 1000 then
      if sUi["rates"] is not empty then
         put "    " after sUi["rates"]
      end if
      put "Receiving " & qsSize(pDown) & " a second" after sUi["rates"]
   end if
   if sUi["statusInk"] is "bad" then
      exit qsFootWords           -- something is wrong, and stays said
   end if
   if qsInBrowser() then
      put "Your files go straight to the other side, encrypted." into sUi["status"]
      exit qsFootWords
   end if
   if sSession is 0 or sSession is empty then
      if qlCanLink() then
         put "Ready. Links work; codes and web pages are off (see Activity)." into sUi["status"]
      else
         put "Nothing can be sent yet: see Activity for what is missing." into sUi["status"]
      end if
      exit qsFootWords
   end if
   try
      put btDhtState(sSession) into tD
      put tD["nodes"] into tNodes
   catch tErr
      put 0 into tNodes
   end try
   if tNodes is a number and tNodes > 0 then
      put "Ready" into sUi["status"]
   else
      if qlCanLink() then
         put "Ready. Links work now; codes need a moment longer" into sUi["status"]
      else
         put "Codes need a moment longer. Links are off (see Activity)." into sUi["status"]
      end if
   end if
end qsFootWords

-- ---- a row's own buttons --------------------------------------------------------
command qsRowDo pId, pAct
   local tType, tKey, tWas
   put the itemDelimiter into tWas
   set the itemDelimiter to "|"
   put item 1 of pId into tType
   put item 2 of pId into tKey
   set the itemDelimiter to tWas
   switch pAct
      case "Go"
         if sMade[pId] is an array then
            put pId into sUi["made"]
            qsGoPage "send"
         else if tType is "link" and sQl[tKey] is an array then
            put tKey into sUi["got"]
            put empty into sUi["why"]
            qsGoPage "get"
         end if
         break
      case "Copy"
         qsCopyRow pId, tType, tKey
         break
      case "Show"
         qsShowRow tType, tKey
         break
      case "Stop"
         qsStopRow pId, tType, tKey
         break
   end switch
end qsRowDo

command qsCopyRow pId, pType, pKey
   local tText, tI, tButton
   repeat with tI = 1 to sUi["rowN"]
      if sRows[tI]["id"] is pId then
         put "qsR" & (tI - sUi["rowTop"] + 1) & "Copy" into tButton
      end if
   end repeat
   put sMade[pId]["code"] into tText
   if tText is empty and pType is "torrent" then
      -- a download has no code of ours, but its info-hash IS the share: hand out a
      -- magnet link, which pastes into ANY torrent client and into this app
      put btInfoHash(pKey) into tText
      if tText is not empty then
         put "magnet:?xt=urn:btih:" & tText & "&tr=" & qsTracker() into tText
      end if
   end if
   if tText is empty then
      qsSay "There is nothing to copy yet.", "bad"
      exit qsCopyRow
   end if
   qsCopyText tText, tButton
end qsCopyRow

command qsShowRow pType, pKey
   local tS, tHash, tPath
   if pType is "link" then
      qsShowFile sQl[pKey]["saved"]
      exit qsShowRow
   end if
   if pType is "torrent" and sCodeSaved[pKey] is not empty then
      qsShowFile sCodeSaved[pKey]
      exit qsShowRow
   end if
   qsOpenSaveFolder
end qsShowRow

-- Opens the folder something is in (a folder: that folder itself).
command qsShowFile pPath
   local tFolder
   put pPath into tFolder
   if there is not a folder tFolder then
      set the itemDelimiter to "/"
      delete the last item of tFolder
   end if
   qsOpenFolder tFolder
end qsShowFile

command qsOpenSaveFolder
   qsOpenFolder qsSaveFolder()
end qsOpenSaveFolder

-- `launch url` on a file: URL hands the folder to the system (VERIFY on-engine per
-- platform); a failure still says the exact path, so the button never dead-ends.
command qsOpenFolder pPath
   local tErr, tBad
   put empty into tBad
   try
      if char 1 of pPath is "/" then
         launch url ("file://" & qsFsPathEncodeAll(pPath))
      else
         launch url ("file:///" & pPath)   -- Windows drive paths lack the leading /
      end if
      put the result into tBad
   catch tErr
      put tErr into tBad
   end try
   if tBad is not empty then
      qsSay "The folder could not be opened. It is " & pPath, "bad"
   end if
end qsOpenFolder

-- A path with every part of it safe in a URL.
function qsFsPathEncodeAll pPath
   local tPart, tOut, tWas
   put the itemDelimiter into tWas
   set the itemDelimiter to "/"
   put empty into tOut
   repeat for each item tPart in pPath
      put qsFsPathEncode(tPart) & "/" after tOut
   end repeat
   set the itemDelimiter to tWas
   delete char -1 of tOut
   return tOut
end qsFsPathEncodeAll

-- Stopping asks first only where something is lost by it: somebody is downloading,
-- or an address that was handed out stops working.
command qsStopRow pId, pType, pKey
   local tS, tDone, tRow
   put qsRowOf(pId) into tRow
   put "qsStopNow " & quote & pId & quote into tDone
   switch pType
      case "link"
         if sQl[pKey]["role"] is "host" and sQl[pKey]["state"] is not "over" then
            if tRow["pct"] is not empty then
               qsAsk "Stop sending?", "Somebody is downloading this right now, and would be cut off.", "Stop", tDone
            else
               qsAsk "Close this link?", "It stops working for everybody. Your own files stay where they are.", "Close it", tDone
            end if
            exit qsStopRow
         end if
         if sQl[pKey]["state"] is "run" then
            qsAsk "Stop the download?", "What has arrived so far is thrown away.", "Stop", tDone
            exit qsStopRow
         end if
         break
      case "torrent"
         if sShareCodeByHandle[pKey] is not empty then
            qsAsk "Stop sharing?", "The code stops working. Your own files stay where they are.", "Stop", tDone
            exit qsStopRow
         end if
         put btTorrentStatus(pKey) into tS
         if tS["progress"] is a number and tS["progress"] < 1 then
            qsAsk "Stop the download?", "What has arrived so far stays in your download folder.", "Stop", tDone
            exit qsStopRow
         end if
         break
      case "tor"
         qsAsk "Stop sharing?", "The private address stops working, and anybody downloading is cut off.", "Stop", tDone
         exit qsStopRow
      case "web"
         qsAsk "Take the web page down?", "Its link stops working at once.", "Take it down", tDone
         exit qsStopRow
   end switch
   qsStopNow pId
end qsStopRow

command qsStopNow pId
   local tType, tKey, tWas
   set the defaultStack to the short name of this stack
   put the itemDelimiter into tWas
   set the itemDelimiter to "|"
   put item 1 of pId into tType
   put item 2 of pId into tKey
   set the itemDelimiter to tWas
   switch tType
      case "link"
         if sUi["got"] is tKey then
            put empty into sUi["got"]
         end if
         qlClose tKey
         break
      case "torrent"
         qsStopTorrent tKey
         break
      case "onion"
         -- an onion row is EITHER an incoming download (cancel just that stream) or the
         -- outgoing share's live send (stop only the send; the share has its own row)
         if sOnionXfers[tKey]["state"] is "done" or sOnionXfers[tKey]["state"] is "error" then
            delete variable sOnionXfers[tKey]
         else if sOnionXfers[tKey]["dir"] is "receiving" then
            qsOnionRecvAbort tKey, "Tor download cancelled."
            delete variable sOnionXfers[tKey]
         else
            qsOnionServeAbort tKey
         end if
         break
      case "tor"
         qsOnionStopShare
         break
      case "web"
         qsStopClearweb
         break
   end switch
   delete variable sMade[pId]
   if sUi["made"] is pId then
      put empty into sUi["made"]
   end if
   qsRefreshXfers
end qsStopNow

-- Stop ONE torrent: a code seed (peers can no longer fetch it) or a download in
-- progress (cancel it). Never deletes the user's own files. Cleans the per-hash and
-- per-handle bookkeeping so nothing leaks.
command qsStopTorrent pHandle
   local tS, tHash, tEnc, tErr, tRc
   put btTorrentStatus(pHandle) into tS
   if tS is empty then
      exit qsStopTorrent
   end if
   put toLower(tS["infoHashV1"]) into tHash
   -- keep files: pDeleteFiles is false so a seed never deletes the user's original and
   -- a cancelled download leaves its partial for the user to decide on
   put btRemoveTorrent(sSession, pHandle, false) into tRc
   delete variable sShareCodeByHandle[pHandle]
   delete variable sCodeStage[pHandle]
   delete variable sCodeSaved[pHandle]
   delete variable sUpAt[pHandle]
   if tHash is not empty then
      put sTempEnc[tHash] into tEnc
      if tEnc is not empty then
         try
            if there is a file tEnc then
               delete file tEnc          -- our own ciphertext temp, safe to remove
            end if
         catch tErr
         end try
      end if
      delete variable sTempEnc[tHash]
      delete variable sXferName[tHash]
      delete variable sPendingKey[tHash]
      delete variable sPendingName[tHash]
   end if
   qsLog "Stopped " & quote & tS["name"] & quote & "."
end qsStopTorrent

-- Stop the single live Tor share (file OR folder web page): abort any live transfer
-- first (so the file handle is closed before we delete the .enc), remove the service,
-- delete our temp, reset state.
command qsOnionStopShare
   local tErr, tRootKey
   if sActiveShare["service"] is empty then
      exit qsOnionStopShare
   end if
   if sActiveShare["stream"] is not empty then
      qsOnionServeAbort sActiveShare["stream"]
   end if
   try
      oxRemoveService sActiveShare["service"]   -- also closes any folder-server streams
   catch tErr
   end try
   if sActiveShare["encTmp"] is not empty then
      try
         if there is a file sActiveShare["encTmp"] then
            delete file sActiveShare["encTmp"]
         end if
      catch tErr
      end try
   end if
   put qsRootKey(sActiveShare["root"]) into tRootKey
   delete variable sUserRoutes[tRootKey]           -- custom routes reload if re-shared
   delete variable sUserRoutesLoaded[tRootKey]
   put empty into sActiveShare
   qsLog "Tor share stopped."
end qsOnionStopShare

command qsHandleEvent pEvent
   local tHash, tName
   switch pEvent["name"]
      case "torrentAdded"
         qsTouched
         break
      case "metadataReceived"
         qsLog "Got the details for" && pEvent["torrentName"] & "."
         break
      case "torrentFinished"
         -- (a seed we created "finishes" too, as soon as it is checked)
         if sShareCodeByHandle[pEvent["torrent"]] is not empty then
            break
         end if
         -- a locked download decrypts itself here (a no-op for a plain download)
         qsMaybeDecryptFinished pEvent["torrent"]
         if the result is empty then
            put btTorrentStatus(pEvent["torrent"]) into tHash
            put tHash["name"] into tName
            if sCodeStage[pEvent["torrent"]] is not empty and tName is not empty then
               qsCodePlace pEvent["torrent"], tName
            end if
            if tName is empty then
               put "A download" into tName
            end if
            qsSay tName & " has arrived. It is in " & qsShortPath(qsSaveFolder()) & ".", "ok"
         end if
         qsRefreshXfers
         break
      case "storageMoved"
         qsCodeMoved pEvent["torrent"]
         break
      case "externalIp"
         -- libtorrent discovered our public IP (from UPnP, the DHT, or a tracker). Use
         -- it to build the internet link even if the router did not open the port - the
         -- user can forward it manually; the page explains the state (qsCwShowLinks).
         put pEvent["externalIp"] into sCwExtIp
         if sCwActive is "true" then
            qsCwShowLinks
         end if
         break
      case "portMapped"
         -- the router confirmed the mapping: the internet link is now live.
         if sCwActive is "true" then
            put "true" into sCwMapped
            qsLog "Router opened port " & pEvent["externalPort"] & " via " & pEvent["transport"] & " - the internet link is live."
            qsCwShowLinks
         end if
         break
      case "portMapError"
         if sCwActive is "true" then
            qsLog "The router did not open port " & sCwPort & " by itself. To let people in from the internet, forward that port (TCP) to " & sCwLanIp & " in the router's settings."
            qsCwShowLinks
         end if
         break
      default
         break
   end switch
end qsHandleEvent

-- ---- small helpers -----------------------------------------------------------
function qsTracker
   return "udp://tracker.opentrackr.org:1337/announce"
end qsTracker

-- Where received files go: the folder chosen in Settings while it is still there,
-- else "No Cloud Quick Share" in the user's documents.
function qsSaveFolder
   local tBase, tErr
   if sPref["folder"] is not empty and there is a folder sPref["folder"] then
      return sPref["folder"]
   end if
   put specialFolderPath("documents") into tBase
   if tBase is empty then
      put specialFolderPath("desktop") into tBase
   end if
   put tBase & "/No Cloud Quick Share" into tBase
   if there is no folder tBase then
      try
         create folder tBase
      catch tErr
      end try
   end if
   return tBase
end qsSaveFolder

command qsChooseSaveFolder
   answer folder "Where should received files go?" with qsSaveFolder()
   if it is not empty then
      put it into sPref["folder"]
      qsSavePrefs
      qsPaint
   end if
end qsChooseSaveFolder

-- A folder that a transfer was cut off in (the app or the computer went down) is
-- still hidden in the download folder. Not while it may be in use: another copy of
-- this app can be receiving into one, so only what nobody touched for a day.
command qsSweep
   local tBase, tName, tList, tErr
   try
      put qsSaveFolder() into tBase
      put folders(tBase, "detailed") into tList
      repeat for each line tName in tList
         set the itemDelimiter to comma
         if item 1 of tName begins with ".receiving-" and matchText(item 1 of tName, "^\.receiving-[0-9a-f]{16}$") \
               and item 5 of tName is a number and the seconds - item 5 of tName > 86400 then
            qsSweepFolder tBase & "/" & item 1 of tName, 0
         end if
         -- (one by code can go on for days, and can be taken up again)
         if item 1 of tName begins with ".code-" and matchText(item 1 of tName, "^\.code-[0-9a-f]{16}$") \
               and item 5 of tName is a number and the seconds - item 5 of tName > 2592000 then
            qsSweepFolder tBase & "/" & item 1 of tName, 0
         end if
      end repeat
   catch tErr
      qsLog "An unfinished download could not be cleared away:" && line 1 of tErr
   end try
end qsSweep

command qsSweepFolder pPath, pDepth
   local tName, tList
   if pDepth > 34 then
      exit qsSweepFolder
   end if
   put folders(pPath) into tList
   repeat for each line tName in tList
      if tName is not "." and tName is not ".." then
         qsSweepFolder pPath & "/" & tName, pDepth + 1
      end if
   end repeat
   put files(pPath) into tList
   repeat for each line tName in tList
      delete file (pPath & "/" & tName)
   end repeat
   delete folder pPath
end qsSweepFolder

-- ---- what this copy remembers --------------------------------------------------
-- The look, the folder, the link server: a small text file, or, in a browser, the
-- page's own storage. "name <tab> value" a line.
function qsPrefsPath
   local tBase, tErr
   try
      put specialFolderPath("preferences") into tBase
   catch tErr
      put empty into tBase
   end try
   if tBase is empty or there is not a folder tBase then
      put specialFolderPath("home") into tBase
      if there is a folder (tBase & "/.config") then
         put "/.config" after tBase
      end if
   end if
   return tBase & "/No Cloud Quick Share.txt"
end qsPrefsPath

command qsLoadPrefs
   local tText, tLine, tErr
   put empty into sPref
   try
      if qsInBrowser() then
         put textDecode(qlUnwrap(qsJs("localStorage.getItem('nc-prefs')||''")), "UTF-8") into tText
      else if there is a file qsPrefsPath() then
         put textDecode(url ("binfile:" & qsPrefsPath()), "UTF-8") into tText
      end if
   catch tErr
      put empty into tText
   end try
   set the itemDelimiter to tab
   repeat for each line tLine in tText
      if item 1 of tLine is among the items of ("look" & tab & "folder" & tab & "home" & tab & "relay" & tab & "direct") then
         put item 2 to -1 of tLine into sPref[item 1 of tLine]
      end if
   end repeat
end qsLoadPrefs

command qsSavePrefs
   local tText, tKey, tErr
   put empty into tText
   repeat for each key tKey in sPref
      if sPref[tKey] is not empty then
         put tKey & tab & sPref[tKey] & return after tText
      end if
   end repeat
   try
      if qsInBrowser() then
         get qsJs("try{localStorage.setItem('nc-prefs','" & qlWrap(textEncode(tText, "UTF-8")) & "')}catch(e){};''")
      else
         put textEncode(tText, "UTF-8") into url ("binfile:" & qsPrefsPath())
      end if
   catch tErr
      qsLog "The settings could not be saved:" && line 1 of tErr
   end try
end qsSavePrefs

-- Light or dark, by the setting or by the system.
command qsLook
   local tDark, tErr, tSystem
   put sPref["look"] into tDark
   if tDark is not "dark" and tDark is not "light" then
      put "light" into tSystem
      if qsInBrowser() then
         put qsJs("matchMedia('(prefers-color-scheme: dark)').matches?'dark':'light'") into tSystem
      else
         try
            put the systemAppearance into tSystem
         catch tErr
            put "light" into tSystem
         end try
      end if
      put tSystem into tDark
   end if
   quTheme (tDark is "dark")
   set the backgroundColor of this stack to sQuC["page"]
   if qsInBrowser() then
      get qsJs("window.nc.look('" & sQuC["page"] & "');''")
   end if
end qsLook

command qsSetLook pLook
   put pLook into sPref["look"]
   qsSavePrefs
   qsLook
   qsPaint
end qsSetLook

-- Is there a page like ours at that address? Asked before it is taken, so that a
-- mistyped address does not turn up later as links that open nothing.
command qsCheckHome
   local tUrl, tAnswer, tErr, tWhy
   put qsTrim(field "qsHomeField") into tUrl
   if tUrl is empty then
      put kQlHome into tUrl
   end if
   if not (tUrl contains "://") then
      put "https://" before tUrl
   end if
   repeat while tUrl ends with "/share.php" or tUrl ends with "/index.html"
      set the itemDelimiter to "/"
      delete the last item of tUrl
      put "/" after tUrl
   end repeat
   if char -1 of tUrl is not "/" then
      put "/" after tUrl
   end if
   put tUrl into field "qsHomeField"
   if not qlHomeOk(tUrl) then
      put "That is not a web address this can use. It starts with https:// and is the folder the page is in." into sUi["homeSay"]
      put "bad" into sUi["homeInk"]
      qsPaint
      exit qsCheckHome
   end if
   put empty into tWhy
   try
      post "m=" & qlWrap("NQ1") to url (tUrl & "share.php")
      put the result into tWhy
      put it into tAnswer
   catch tErr
      put line 1 of tErr into tWhy
   end try
   set the itemDelimiter to tab
   if tWhy is empty and item 1 of tAnswer is "ok" and item 2 of tAnswer is "NQ1" then
      if tUrl is kQlHome then
         put empty into sPref["home"]
      else
         put tUrl into sPref["home"]
      end if
      qsSavePrefs
      put "It answers. New links are made there." into sUi["homeSay"]
      put "ok" into sUi["homeInk"]
   else
      put "Nothing there answers for links yet, so this was not changed. The page and share.php have to be in that folder." into sUi["homeSay"]
      put "bad" into sUi["homeInk"]
   end if
   qsPaint
end qsCheckHome

function qsBytes pBytes
   local tUnits, tVal, tI
   if pBytes is empty or pBytes is not a number then
      return "0 B"
   end if
   put "B,KiB,MiB,GiB,TiB" into tUnits
   set the itemDelimiter to comma
   put pBytes into tVal
   put 1 into tI
   repeat while tVal >= 1024 and tI < the number of items of tUnits
      put tVal / 1024 into tVal
      add 1 to tI
   end repeat
   return (the round of (tVal * 10) / 10) && (item tI of tUnits)
end qsBytes

function qsTrim pText
   local tT
   put pText into tT
   repeat while tT begins with space or tT begins with tab or tT begins with return
      delete char 1 of tT
   end repeat
   repeat while tT ends with space or tT ends with tab or tT ends with return
      delete the last char of tT
   end repeat
   return tT
end qsTrim

-- ---- optional end-to-end encryption (SodiumXT / libsodium) -------------------
-- Is SodiumXT installed and working? A real secretbox round-trip with a random
-- key (fast - no Argon2id), wrapped in a try so a missing org.openxtalk.library.
-- sodium is a clean "no". Probed once at start so the passphrase fields can fail
-- closed rather than erroring.
function qsCanEncrypt
   local tKey, tBox, tOut, tErr
   put empty into sEncryptWhy
   try
      put sxRandomBytes(32) into tKey
      put sxSecretBox(textEncode("probe", "ASCII"), tKey) into tBox
      put sxSecretBoxOpen(tBox, tKey) into tOut
   catch tErr
      -- WHY IT FAILED IS NOT ALWAYS "NOT INSTALLED", and telling a user who
      -- HAS installed it to install it is the worst answer available. The
      -- `.lcb` compares _sxt_abi_version() against kSXTABIVersion on EVERY
      -- sx* call and throws "SodiumXT ABI mismatch ... Reinstall the packaged
      -- extension." from the FIRST one, so a MIXED package (a .lcb at one ABI
      -- beside a binary at another - sodiumxt/CLAUDE.md's documented footgun,
      -- and the likeliest state after an ABI bump) lands in this same catch as
      -- a plain missing extension. Keep the text: the caller decides what to
      -- advise, and "reinstall" is a different instruction from "install".
      put line 1 of tErr into sEncryptWhy
      return "false"
   end try
   if textDecode(tOut, "ASCII") is not "probe" then
      put "the secretbox round trip did not return its plaintext" into sEncryptWhy
      return "false"
   end if
   return "true"
end qsCanEncrypt

-- What the three capability probes actually found, in one line. Used wherever
-- something ELSE has failed (a torrent session, say) and the log would
-- otherwise leave a reader to infer the extension state from a caption - the
-- inference that made a TorrentXT failure read as a missing SodiumXT twice.
function qsCapabilityLine
   local tOut
   if sCanEncrypt then
      put "SodiumXT OK" into tOut
   else
      put "SodiumXT NO (" & qsEncryptAdvice() & ")" into tOut
   end if
   -- OnionXT is CARRIED in this script since 2026-08-24, so "not in the
   -- message path" (this line's old wording) can no longer be the reason:
   -- the Tor path is off because SodiumXT is, or because the carried copy
   -- did not answer (qsOnionOffReason's two cases, shortened for one line;
   -- the SodiumXT half above uses the same truthiness, so the two agree).
   if sHasOnion then
      put tOut & ", OnionXT OK (carried in this script)" into tOut
   else if sCanEncrypt then
      put tOut & ", OnionXT carried but did not answer (re-paste the whole script)" into tOut
   else
      put tOut & ", Tor path off (needs SodiumXT; OnionXT is carried in this script)" into tOut
   end if
   if sHasJson then
      return tOut & ", JSON OK"
   end if
   return tOut & ", JSON not available"
end qsCapabilityLine

-- Did the probe fail because the extension is MISSING, or because it is
-- installed and mismatched? A skew names itself in the throw; anything else
-- (including a plain `handler not found`) reads as absent.
function qsEncryptSkewed
   return (sEncryptWhy contains "ABI" or sEncryptWhy contains "Reinstall")
end qsEncryptSkewed

-- The one sentence every "cannot encrypt" site should use, so the advice can
-- never contradict itself across the log, the captions and the pills.
function qsEncryptAdvice
   if qsEncryptSkewed() then
      return "SodiumXT is installed but its ABI does not match this package - REINSTALL the packaged extension (" & sEncryptWhy & ")."
   end if
   return "SodiumXT (org.openxtalk.library.sodium) is not installed."
end qsEncryptAdvice

-- A small helper: base64 with the line breaks stripped so a code stays one line.
function qsB64 pData
   local tB64
   put base64Encode(pData) into tB64
   replace numToChar(13) with "" in tB64
   replace numToChar(10) with "" in tB64
   return tB64
end qsB64

-- Build the locked share code: a prefix, the .enc info-hash, the original filename,
-- the Argon2id salt, and a passphrase verifier (all base64'd). The colon is a safe
-- delimiter because neither a hex hash nor base64 ever contains one.
function qsMakeCode pHash, pName, pSalt, pVerifier
   return kCodePrefix & pHash & ":" & qsB64(textEncode(pName, "UTF-8")) & ":" & \
      qsB64(pSalt) & ":" & qsB64(pVerifier)
end qsMakeCode

-- Does pKey open the passphrase verifier carried in a share code? Used to check
-- the passphrase BEFORE downloading, so a wrong one never fetches a .enc.
function qsKeyOpensVerifier pKey, pB64Verify
   local tOut, tErr
   try
      put sxSecretBoxOpen(base64Decode(pB64Verify), pKey) into tOut
   catch tErr
      return false
   end try
   return (textDecode(tOut, "ASCII") is kQsVerify)
end qsKeyOpensVerifier

-- a unique temp path with a NEUTRAL name (the torrent name leaks nothing)
function qsTempEncPath
   local tBase
   put specialFolderPath("temporary") into tBase
   if tBase is empty then
      put specialFolderPath("documents") into tBase
   end if
   return tBase & "/btxshare-" & the milliseconds & "-" & random(999999) & ".enc"
end qsTempEncPath

-- Encrypt/decrypt a file with the 32-byte key pKey via SodiumXT (libsodium
-- secretstream, streamed entirely C-side so the bytes never enter a Data, with
-- per-chunk authentication). Returns "" on success, else an error string.
function qsEncryptFile pSrc, pDst, pKey
   local tErr
   try
      if there is a file pDst then
         delete file pDst
      end if
      sxEncryptFile pSrc, pDst, pKey
   catch tErr
      return tErr
   end try
   return ""
end qsEncryptFile

function qsDecryptFile pSrc, pDst, pKey
   local tErr
   try
      sxDecryptFile pSrc, pDst, pKey
   catch tErr
      return tErr
   end try
   return ""
end qsDecryptFile

-- When a LOCKED download finishes, decrypt the .enc to its real name beside it.
-- A no-op for a plain download (nothing stashed against its info-hash). The .enc
-- is left in place so the receiver keeps seeding it to the swarm.
command qsMaybeDecryptFinished pTorrent
   local tS, tHash, tSave, tEncName, tEncPath, tOut, tErr, tName
   put btTorrentStatus(pTorrent) into tS
   put toLower(tS["infoHashV1"]) into tHash
   if tHash is empty or sPendingKey[tHash] is empty then
      return empty
   end if
   put tS["savePath"] into tSave
   put tS["name"] into tEncName            -- the neutral .enc filename
   put tSave & "/" & tEncName into tEncPath
   put sPendingName[tHash] into tName
   -- a name that is free: a file that is already there is somebody's
   put qlFreePath(qsSaveFolder(), tName) into tOut
   put qsDecryptFile(tEncPath, tOut, sPendingKey[tHash]) into tErr
   -- drop the torrent and DELETE the .enc so no encrypted blob is left in the
   -- user's folder. btRemoveTorrent (deleteFiles = true) removes the .enc; the
   -- decrypted real file is not part of the torrent, so it stays.
   btRemoveTorrent sSession, pTorrent, true
   if sCodeStage[pTorrent] is not empty then
      -- (it deletes on its own thread, so its folder is empty a little later)
      send "qsCodeMoved" && pTorrent to me in 3 seconds
   end if
   put empty into sPendingKey[tHash]
   put empty into sPendingName[tHash]
   if tErr is not empty then
      qsSay tName & " could not be unlocked:" && line 1 of tErr, "bad"
   else
      set the itemDelimiter to "/"
      put the last item of tOut into tName
      qsSay tName & " has arrived, unlocked. It is in " & qsShortPath(qsSaveFolder()) & ".", "ok"
   end if
   return "said"
end qsMaybeDecryptFinished

-- ==== OnionXT: optional Tor anonymity (Model C) ==============================
-- The whole block below is inert unless sHasOnion. It NEVER touches libtorrent:
-- an anonymous transfer creates no torrent and makes no DHT call (the mutual-
-- exclusion invariant). Every ox* handler is the public API of the OnionXT
-- copy embedded above (pure script since 2026-08-24, so there is no extension
-- to load and no ABI to match); this is verified statically
-- (tools/check-livecodescript.py) and NEEDS an on-engine OXT pass with a
-- running Tor daemon before any runtime claim (see CLAUDE.md, the "VERIFY on
-- the OXT pass" discipline).

-- Does the embedded OnionXT answer, AND is SodiumXT working? OnionXT depends on
-- SodiumXT, so both must hold for any anonymous transfer (even a plaintext one).
-- A guarded oxVersion() probe, mirroring qsCanEncrypt. oxVersion is defined in
-- this very script, so the try can only fire on a copy of the script that lost
-- its embed (a hand-trimmed paste, say) - which is what the probe is still
-- for: that case must fail closed with a re-paste message (qsOnionOffReason),
-- not throw from the first ox* call. A running tor daemon is NOT probed here;
-- the pill and qsOnionReadyNow re-check that live, at the moment of use.
function qsHasOnion
   local tV, tErr
   if not sCanEncrypt then
      return false
   end if
   try
      put oxVersion() into tV
   catch tErr
      return false
   end try
   return (tV is not empty)
end qsHasOnion

-- WHY the Tor path is off, as the one sentence every site uses (the
-- qsEncryptAdvice discipline: advice that cannot contradict itself across the
-- log lines). Since 2026-08-24 OnionXT is CARRIED in this script, so "install
-- OnionXT" - what two log lines here said until 2026-09-24, beside a Tor chip
-- reading "extension not installed" - is never the answer, and telling a user
-- to install something they already have is the failure qsEncryptAdvice was
-- written to stop. With sHasOnion false the path is off
-- because SodiumXT is (qsEncryptAdvice names missing versus ABI-skewed), or
-- because the carried copy did not answer. The tor DAEMON is not this
-- function's case: it is a separate, live condition (the pill's "Tor: not
-- running"), though the SodiumXT sentence names it so a user fixes both in
-- one go. Only meaningful after the startup probes; before them it says so.
-- Verified statically; needs an OXT pass (checklist section 8's "Without
-- SodiumXT" line is where it shows).
function qsOnionOffReason
   if sCanEncrypt is "false" then
      return "the Tor path needs SodiumXT and a running local Tor daemon (OnionXT itself is carried in this script)." && qsEncryptAdvice()
   end if
   if sCanEncrypt is "true" then
      return "the OnionXT copy carried in this script did not answer - re-paste the WHOLE script into the stack script, then close and reopen."
   end if
   return "startup has not finished its capability probes yet."
end qsOnionOffReason

-- Live, authoritative Tor readiness, re-read at the moment of use (never trust the
-- cached sTorReady for a go/no-go). oxIsReady() is true only at 100% bootstrap.
function qsOnionReadyNow
   if not sHasOnion then
      return false
   end if
   return oxIsReady()
end qsOnionReadyNow

-- Get ready to talk to Tor, at the end of qsStart (only when sHasOnion). The talking
-- itself never waits: qsOnionSeek dials, the status callback hears what became of it.
command qsOnionStart
   if not sHasOnion then
      exit qsOnionStart
   end if
   oxSetCallbackOwner the long id of me
   oxSetStatusCallback "qsOnionStatus"
   oxSetPeerCallback "qsOnionPeer"
   put "true" into sOnionTB
   put 0 into sOnionTryMs
   put 2 into sOnionTries        -- both, once: a Tor that runs already is found at once
   qsOnionSeek
end qsOnionStart

-- Look for a Tor on this computer, on its own ports and on Tor Browser's by turns.
-- With pWanted it goes on looking for as long as somebody wants one (the Private way
-- is chosen: qsDashOnce), so Tor can be started after this app.
command qsOnionSeek pWanted
   local tErr
   set the defaultStack to the short name of this stack
   if not sHasOnion then
      exit qsOnionSeek
   end if
   if oxIsControlAuthenticated() then
      exit qsOnionSeek
   end if
   if (pWanted is not true and sOnionTries < 1) or the milliseconds - sOnionTryMs < 4000 then
      exit qsOnionSeek
   end if
   put the milliseconds into sOnionTryMs
   subtract 1 from sOnionTries
   try
      oxDisconnectControl
      if sOnionTB is "true" then
         put "false" into sOnionTB
         oxSetControlPort kTorControlPort
         oxSetSocksPort kTorSocksPort
      else
         put "true" into sOnionTB
         oxSetControlPort kTorControlPortTB
         oxSetSocksPort kTorSocksPortTB
      end if
      oxConnectControl
   catch tErr
      qsLog "Tor:" && line 1 of tErr
   end try
end qsOnionSeek

-- OnionXT status callback (dispatched with pKind, pInfo). Coalesced bootstrap and
-- event updates on the main thread. Keep it short - it runs on the shared thread.
command qsOnionStatus pKind, pInfo
   -- PIN (2026-09-09): this handler is registered as a library callback, so the defaultStack is
   -- whatever stack is in front when it runs, not this one. Every
   -- unqualified control reference below, and in everything it calls,
   -- resolves against that stack instead. Engine notes 5.3.
   set the defaultStack to the short name of this stack
   if pKind is "control" then
      if pInfo is "authenticated" then
         qsLog "Tor answers. It can take a minute until it is ready."
      else if pInfo begins with "error: ADD_ONION" then
         qsSay "Tor could not open a private address." && pInfo, "bad"
      else if pInfo begins with "authfailed" then
         qsLog "Tor is running but does not let this app in:" && pInfo
      else if pInfo begins with "error" and sOnionTries > 0 and oxIsControlAuthenticated() is not true then
         -- nobody there: the other pair of ports, once this connection is put away
         put 0 into sOnionTryMs
         send "qsOnionSeek" to me in 200 milliseconds
      end if
   else if pKind is "serviceReady" then
      qsOnionServicePublished pInfo
   end if
   put qsOnionReadyNow() into sTorReady
   if sTorReady and sUi["why"] begins with "Tor is" then
      put "Tor is ready now. Press Continue." into sUi["why"]
   end if
   qsTouched
end qsOnionStatus

-- Our onion service descriptor uploaded: build and reveal the share code now (an
-- address handed out earlier would just fail to resolve). One active share, so the
-- serviceReady event is unambiguous. VERIFY: pInfo semantics for serviceReady.
command qsOnionServicePublished pInfo
   local tOnion, tCode, tM
   if sActiveShare["service"] is empty then
      exit qsOnionServicePublished
   end if
   if sActiveShare["revealed"] is "true" then
      exit qsOnionServicePublished
   end if
   put oxServiceAddress(sActiveShare["service"]) into tOnion
   if tOnion is empty then
      exit qsOnionServicePublished
   end if
   put sMade["tor|"] into tM
   put tOnion into sActiveShare["onion"]
   put "true" into sActiveShare["revealed"]
   if sActiveShare["kind"] is "folder" then
      -- a folder is browser-only: the onion URL is all there is
      put ("http://" & tOnion & "/") into tCode
      put "Your private link is ready" into tM["head"]
      put "link" into tM["word"]
      put "It opens in Tor Browser, and neither side sees the other's address. The page is not locked: whoever has the link can read it. Keep this window open." into tM["note"]
      qsLog "Tor web page published for " & quote & sActiveShare["name"] & quote & "."
   else
      put qsMakeTorCode(tOnion, sActiveShare["name"], sActiveShare["salt"], sActiveShare["verify"]) into tCode
      put "Your private code is ready" into tM["head"]
      put "code" into tM["word"]
      if sActiveShare["enc"] is kFlagEnc then
         put "They paste it into their copy of this app, with Tor running. Tell them the passphrase in another way. Keep this window open; a transfer that breaks off starts again." into tM["note"]
      else
         put "They paste it into their copy of this app, with Tor running. Without a passphrase they cannot check who it came from. Keep this window open; a transfer that breaks off starts again." into tM["note"]
         if sActiveShare["web"] is "true" then
            put "http://" & tOnion & "/" into tM["alt"]
            put "For Tor Browser:" into tM["altSay"]
         end if
      end if
      qsLog "Private Tor address published for " & quote & sActiveShare["name"] & quote & "."
   end if
   put tCode into sShareCode
   put tCode into sActiveShare["code"]
   put tCode into tM["code"]
   put tM into sMade["tor|"]
   qsRefreshXfers
end qsOnionServicePublished

-- The way of sending: "link", "code", "tor" or "web". The two older switches the
-- Tor and the web paths read (sTorSend, sWebShare) follow it.
command qsSetMethod pMethod
   put pMethod into sUi["method"]
   if (pMethod is "tor") then
      put "true" into sTorSend
   else
      put "false" into sTorSend
      -- never leave an advanced mode silently armed once its context is gone
      put "false" into sWebServe
   end if
   if (pMethod is "web") then
      put "true" into sWebShare
   else
      put "false" into sWebShare
      if sEditOn is "true" and sCwActive is not "true" then
         qsEditDisable
      end if
   end if
   qsPaint
end qsSetMethod

command qsToggleWeb
   if sWebServe is "true" then
      put "false" into sWebServe
   else
      put "true" into sWebServe
   end if
   qsPaint
end qsToggleWeb

-- Where Tor stands just now, in one sentence. ORDER MATTERS: sCanEncrypt is EMPTY
-- (not "false") when the probe never ran, and that is not a missing extension.
function qsTorWords
   if not sHasOnion then
      return "It is off:" && qsOnionOffReason()
   end if
   if not oxIsControlAuthenticated() then
      return "Tor is not running. Start Tor, or Tor Browser, on this computer."
   end if
   if not oxIsReady() then
      return "Tor is connecting (" & oxBootstrapProgress() & "%)."
   end if
   return "Tor is ready."
end qsTorWords

-- Tear down the onion subsystem on close, BEFORE btStopSession. All idempotent.
command qsOnionStop
   local tK, tErr
   if not sHasOnion then
      exit qsOnionStop
   end if
   repeat for each key tK in sOnionXfers
      try
         oxCloseStream tK
      catch tErr
      end try
   end repeat
   -- close any live folder-server connections too (they are not in sOnionXfers)
   repeat for each key tK in sFsReq
      try
         oxCloseStream tK
      catch tErr
      end try
   end repeat
   if sActiveShare["service"] is not empty then
      try
         oxRemoveService sActiveShare["service"]
      catch tErr
      end try
   end if
   try
      oxDisconnectControl
   catch tErr
   end try
   repeat for each key tK in sRxTmp
      try
         if sRxTmp[tK] is not empty and there is a file sRxTmp[tK] then
            delete file sRxTmp[tK]
         end if
      catch tErr
      end try
   end repeat
end qsOnionStop

-- Reduce an attacker-chosen name (share code OR stream header) to a safe filename
-- LEAF: basename only, no drive/colon, no leading dots, no separators or controls
-- surviving. Empty result becomes "shared-file". Applied before opening any temp
-- and before the final move - closes path traversal / arbitrary write.
function qsSafeLeaf pName
   local tN, tCh, tOut
   put pName into tN
   replace "\" with "/" in tN
   set the itemDelimiter to "/"
   put the last item of tN into tN
   if tN contains ":" then
      set the itemDelimiter to ":"
      put the last item of tN into tN
   end if
   repeat while tN begins with "."
      delete char 1 of tN
   end repeat
   put "" into tOut
   repeat for each char tCh in tN
      if charToNum(tCh) >= 32 and tCh is not "/" and tCh is not "\" then
         put tCh after tOut
      end if
   end repeat
   put tOut into tN
   if tN is empty or tN is ".." or tN is "." then
      return "shared-file"
   end if
   return tN
end qsSafeLeaf

-- Build a BTXTOR1 anonymous share code: prefix, onion, then base64 name/salt/verify
-- (empty salt/verify for a plaintext share). Colons are safe delimiters: neither a
-- v3 .onion nor base64 ever contains ':'.
function qsMakeTorCode pOnion, pName, pSalt, pVerifier
   return kTorCodePrefix & pOnion & ":" & qsB64(textEncode(qsSafeLeaf(pName), "UTF-8")) & ":" & \
      qsB64(pSalt) & ":" & qsB64(pVerifier)
end qsMakeTorCode

-- Byte size of a file WITHOUT loading it whole into memory. 'the detailedFiles' was thought
-- unsupported (it is a misspelling of 'the detailed files', which works: engine note 1.8),
-- so historically we read the whole file to count it - O(file size)
-- I/O that also FROZE the UI thread and DOUBLED the disk reads for every download (size
-- pass + send pass). Now we find the size with an O(log n) SEEK PROBE (a handful of
-- single-byte reads), and only fall back to the old linear count if the probe cannot
-- determine it. Empty return = unreadable. Pinned by file_size_probe() in the golden.
function qsFileSize pPath
   local tSize
   put qsFileSizeSeek(pPath) into tSize
   if tSize is not empty then
      return tSize
   end if
   return qsFileSizeRead(pPath)
end qsFileSize

-- The fast path: locate EOF by exponential-then-binary search over `seek to N; read 1`.
-- readable(N) = a byte exists at 0-based offset N (i.e. N < size); the file size is the
-- smallest N that is NOT readable. Returns the size, or empty to signal "fall back" (a
-- read/seek error, or a size beyond the 8 GiB ceiling we serve - a runaway guard against
-- an engine that never reports EOF). All seek/read work is wrapped so a misbehaving
-- engine degrades to the always-correct linear count rather than a wrong Content-Length.
function qsFileSizeSeek pPath
   local tLo, tHi, tMid, tErr, tCap
   put 8589934592 into tCap                 -- kOnionMaxTotal: 8 GiB serve ceiling
   open file pPath for binary read
   if the result is not empty then
      return empty
   end if
   try
      seek to 0 in file pPath
      read from file pPath for 1
      if it is empty then                   -- empty file
         close file pPath
         return 0
      end if
      put 0 into tLo                         -- offset tLo is readable
      put 1 into tHi
      repeat
         if tHi > tCap then                  -- too big / no EOF reported: give up, fall back
            close file pPath
            return empty
         end if
         seek to tHi in file pPath
         read from file pPath for 1
         if it is empty then
            exit repeat                      -- tHi is NOT readable: an upper bound
         end if
         put tHi into tLo
         put (tHi * 2) into tHi
      end repeat
      repeat while (tHi - tLo) > 1           -- narrow to size = smallest non-readable offset
         put (tLo + tHi) div 2 into tMid
         seek to tMid in file pPath
         read from file pPath for 1
         if it is empty then
            put tMid into tHi
         else
            put tMid into tLo
         end if
      end repeat
      close file pPath
      return tHi
   catch tErr
      try
         close file pPath
      catch tErr
      end try
      return empty
   end try
end qsFileSizeSeek

-- The fallback: read the whole file in bounded 4 MiB chunks (O(file size) I/O, O(1)
-- memory). Always correct; used only when the seek probe bows out. Hardened with an
-- 8 GiB ceiling so an engine whose read never signals EOF can NEVER spin this loop
-- forever and freeze the single UI thread (which would look like "the shared page never
-- loads" - every served file's size passes through here).
function qsFileSizeRead pPath
   local tSize, tErr
   put 0 into tSize
   open file pPath for binary read
   if the result is not empty then
      return empty
   end if
   repeat
      read from file pPath for 4194304
      if it is empty then
         exit repeat                        -- EOF (or a read error): done
      end if
      add the number of bytes in it to tSize
      if tSize > 8589934592 then            -- 8 GiB serve ceiling: bail rather than spin
         try
            close file pPath
         catch tErr
         end try
         return empty                       -- an engine that never signals EOF: give up
      end if
   end repeat
   close file pPath
   return tSize
end qsFileSizeRead

-- A pseudo-random high loopback port for OnionXT to bind its internal listener to.
-- A collision surfaces as an oxCreateService error string, and the caller reports it.
function qsPickPort
   return (20000 + random(40000))
end qsPickPort

-- Build the stream header: magic(4) ver(1) flags(1) nameLen(u16 BE) name(UTF-8)
-- totalLen(u64 BE as hi:u32 then lo:u32). Binary discipline throughout.
function qsOnionHeader pName, pEnc, pTotal
   local tNameB, tFlags, tHi, tLo, tOut
   put textEncode(qsSafeLeaf(pName), "UTF-8") into tNameB
   put 0 into tFlags
   if pEnc is kFlagEnc then
      put kFlagEnc into tFlags
   end if
   put (pTotal div 4294967296) into tHi
   put (pTotal mod 4294967296) into tLo
   put kOnionMagic into tOut
   put numToByte(kOnionVer) after tOut
   put numToByte(tFlags) after tOut
   put binaryEncode("n", the number of bytes in tNameB) after tOut
   put tNameB after tOut
   put binaryEncode("NN", tHi, tLo) after tOut
   return tOut
end qsOnionHeader

-- Decode a big-endian unsigned u16 / u32 from raw bytes (matches the golden test).
function qsBEu16 pBytes
   return (byteToNum(byte 1 of pBytes) * 256 + byteToNum(byte 2 of pBytes))
end qsBEu16

function qsBEu32 pBytes
   local tA, tB, tC, tD
   put byteToNum(byte 1 of pBytes) into tA
   put byteToNum(byte 2 of pBytes) into tB
   put byteToNum(byte 3 of pBytes) into tC
   put byteToNum(byte 4 of pBytes) into tD
   return (((tA * 256 + tB) * 256 + tC) * 256 + tD)
end qsBEu32

-- SEND entry: turn a dropped file into a fresh, unlinkable onion service and (once
-- the descriptor uploads) reveal a BTXTOR1 code. Reuses the existing SodiumXT path
-- when a passphrase is set. NO torrent is created.
command qsStartOnionShare pPath, pName, pPass
   local tTotal, tSalt, tKey, tVerifier, tEncPath, tEncFlag, tStreamFile
   local tSvc, tPort, tSafe, tErr
   put qsFileSize(pPath) into tTotal
   if tTotal is empty or tTotal < 0 then
      qsSay "That file cannot be read.", "bad"
      exit qsStartOnionShare
   end if
   if tTotal > kAnonSizeWarn and sUi["bigOk"] is not pPath then
      put pPath into sUi["pending"]
      qsAsk "This will be slow", qsSize(tTotal) & " takes hours over Tor, and starts again if it breaks off. A link is much faster, but shows your address to the other side.", "Send it anyway", "qsTorAnyway"
      exit qsStartOnionShare
   end if
   put empty into sUi["bigOk"]
   put qsSafeLeaf(pName) into tSafe
   put "" into tSalt
   put "" into tVerifier
   put 0 into tEncFlag
   put pPath into tStreamFile
   if pPass is not empty and sCanEncrypt then
      try
         put sxRandomBytes(16) into tSalt
         put sxPwHash(textEncode(pPass, "UTF-8"), tSalt, 32, "2", sxPwMemInteractive()) into tKey
         put sxSecretBox(textEncode(kQsVerify, "ASCII"), tKey) into tVerifier
      catch tErr
         qsSay "The file could not be locked:" && line 1 of tErr, "bad"
         exit qsStartOnionShare
      end try
      put qsTempEncPath() into tEncPath
      put tEncPath into sTempEnc[tEncPath]
      put qsEncryptFile(pPath, tEncPath, tKey) into tErr
      if tErr is not empty then
         qsSay "The file could not be locked:" && line 1 of tErr, "bad"
         try
            if there is a file tEncPath then
               delete file tEncPath
            end if
         catch tErr
         end try
         exit qsStartOnionShare
      end if
      put tEncPath into tStreamFile
      put kFlagEnc into tEncFlag
   else if pPass is not empty then
      qsSay "A passphrase needs SodiumXT. Nothing was shared.", "bad"
      exit qsStartOnionShare
   end if
   -- one active anon share at a time: tear down any previous service + temp
   if sActiveShare["service"] is not empty then
      -- if a receiver is mid-transfer, abort it FIRST so the file handle is closed
      -- before we delete the .enc it is reading (defined cleanup ordering)
      if sActiveShare["stream"] is not empty then
         qsOnionServeAbort sActiveShare["stream"]
      end if
      try
         oxRemoveService sActiveShare["service"]
      catch tErr
      end try
      if sActiveShare["encTmp"] is not empty then
         try
            if there is a file sActiveShare["encTmp"] then
               delete file sActiveShare["encTmp"]
            end if
         catch tErr
         end try
      end if
   end if
   put empty into sActiveShare
   put qsPickPort() into tPort
   oxCreateServiceFromSeed sxRandomBytes(32), kOnionVPort, tPort
   put the result into tSvc
   if tSvc is not an integer then
      qsSay "Tor gave no private address:" && tSvc, "bad"
      if tEncFlag is kFlagEnc then
         try
            if there is a file tEncPath then
               delete file tEncPath
            end if
         catch tErr
         end try
      end if
      exit qsStartOnionShare
   end if
   put "file" into sActiveShare["kind"]
   put tStreamFile into sActiveShare["path"]
   put tSafe into sActiveShare["name"]
   put tEncFlag into sActiveShare["enc"]
   put tSalt into sActiveShare["salt"]
   put tVerifier into sActiveShare["verify"]
   put tPort into sActiveShare["port"]
   put tSvc into sActiveShare["service"]
   put sWebServe into sActiveShare["web"]
   put "false" into sActiveShare["revealed"]
   put "false" into sActiveShare["busy"]
   if tEncFlag is kFlagEnc then
      put tEncPath into sActiveShare["encTmp"]
      put qsFileSize(tEncPath) into sActiveShare["total"]
   else
      put tTotal into sActiveShare["total"]
   end if
   qsLog "Publishing a private Tor service for " & quote & tSafe & quote & "..."
   -- arm the publish watchdog against THIS service handle, so a later share's
   -- watchdog (a rapid second drop) never tears down this one by mistake
   send ("qsOnionPublishWatchdog " & tSvc) to me in kOnionPublishTimeout milliseconds
   qsTorMaking
end qsStartOnionShare

on qsTorAnyway
   local tPath, tPass
   set the defaultStack to the short name of this stack
   put sUi["pending"] into tPath
   put tPath into sUi["bigOk"]
   put empty into tPass
   if sUi["lock"] is true then
      put qsTrim(field "qsSendPass") into tPass
   end if
   qsShareFile tPath, tPass
end qsTorAnyway

-- The page of a private share, while Tor is still publishing its address.
command qsTorMaking
   local tM
   put sMade["tor|"] into tM
   put "Getting a private address..." into tM["head"]
   put "This can take a minute. The code shows up here." into tM["note"]
   put empty into sUi["toast"]
   qsMade "tor|", tM
end qsTorMaking

-- SEND entry for a FOLDER: publish an onion and serve the folder as a browsable web
-- page (auto directory listing + streamed, Range-capable downloads). NO torrent, NO
-- encryption (a browser cannot decrypt), NO single-file BTXO transfer - a visitor
-- just opens the printed http://<onion>/ in Tor Browser. One active share at a time.
command qsStartOnionFolder pPath, pName
   local tSvc, tPort, tSafe, tRoot, tErr
   put qsSafeLeaf(pName) into tSafe
   put pPath into tRoot
   replace "\" with "/" in tRoot
   if the last char of tRoot is "/" then
      delete the last char of tRoot
   end if
   -- one active anon share at a time: tear down any previous service + temp. Removing
   -- the service also closes any live folder-server streams (their closed event
   -- cleans the per-stream state).
   if sActiveShare["service"] is not empty then
      if sActiveShare["stream"] is not empty then
         qsOnionServeAbort sActiveShare["stream"]
      end if
      try
         oxRemoveService sActiveShare["service"]
      catch tErr
      end try
      if sActiveShare["encTmp"] is not empty then
         try
            if there is a file sActiveShare["encTmp"] then
               delete file sActiveShare["encTmp"]
            end if
         catch tErr
         end try
      end if
   end if
   put empty into sActiveShare
   put qsPickPort() into tPort
   oxCreateServiceFromSeed sxRandomBytes(32), kOnionVPort, tPort
   put the result into tSvc
   if tSvc is not an integer then
      qsSay "Tor gave no private address:" && tSvc, "bad"
      exit qsStartOnionFolder
   end if
   put "folder" into sActiveShare["kind"]
   put tRoot into sActiveShare["root"]
   put tSafe into sActiveShare["name"]
   put 0 into sActiveShare["enc"]
   put tPort into sActiveShare["port"]
   put tSvc into sActiveShare["service"]
   put "true" into sActiveShare["web"]
   put "false" into sActiveShare["revealed"]
   qsLog "Publishing a private Tor web page for the folder " & quote & tSafe & quote & "..."
   send ("qsOnionPublishWatchdog " & tSvc) to me in kOnionPublishTimeout milliseconds
   qsTorMaking
end qsStartOnionFolder

-- If the descriptor never uploads in time, tear the half-built service down.
command qsOnionPublishWatchdog pService
   local tErr
   -- pin the stack: a `send ... in` tick has no defaultStack guarantee, and every
   -- control this reaches is named unqualified (OXT-ENGINE-NOTES 5.3)
   set the defaultStack to the short name of this stack
   if sActiveShare["service"] is empty then
      exit qsOnionPublishWatchdog
   end if
   if sActiveShare["service"] is not pService then
      exit qsOnionPublishWatchdog   -- superseded by a newer share; clean no-op
   end if
   if sActiveShare["revealed"] is "true" then
      exit qsOnionPublishWatchdog
   end if
   try
      oxRemoveService sActiveShare["service"]
   catch tErr
   end try
   if sActiveShare["encTmp"] is not empty then
      try
         if there is a file sActiveShare["encTmp"] then
            delete file sActiveShare["encTmp"]
         end if
      catch tErr
      end try
   end if
   put empty into sActiveShare
   delete variable sMade["tor|"]
   if sUi["made"] is "tor|" then
      put empty into sUi["made"]
   end if
   qsSay "Tor could not publish the private address in time. Check that Tor is running, then try again.", "bad"
   qsRefreshXfers
end qsOnionPublishWatchdog

-- A receiver dialed our service: OnionXT hands us a fresh inbound stream. Register
-- its stream callback and wait for the 4-byte magic request before we push. One
-- active receiver at a time for QuickShare (a sequential retry reuses the code).
command qsOnionPeer pStream, pService, pPeerAddr
   if sActiveShare["service"] is empty then
      oxCloseStream pStream
      exit qsOnionPeer
   end if
   -- a FOLDER share is a concurrent browsable web server: each connection is its own
   -- per-stream state (no single-file busy gate), so a page + its icons + downloads
   -- are all served at once.
   if sActiveShare["kind"] is "folder" then
      qsFsPeer pStream
      exit qsOnionPeer
   end if
   if sActiveShare["busy"] is "true" then
      oxCloseStream pStream
      exit qsOnionPeer
   end if
   put "true" into sActiveShare["busy"]
   put pStream into sActiveShare["stream"]
   -- do not seed a transfers row yet: only a real file transfer (the BTXO app
   -- protocol, or an HTTP GET /download) gets a row, so a browser's index or
   -- favicon hit leaves no noise in the Transfers list.
   put "" into sTxReq[pStream]
   put "" into sTxMode[pStream]
   put "" into sTxRaw[pStream]
   put the milliseconds into sTxDeadline[pStream]
   oxSetStreamCallback pStream, "qsOnionServeStream"
   send ("qsOnionSendWatchdog " & pStream) to me in kOnionSendTimeout milliseconds
end qsOnionPeer

-- Sender's per-stream handler. Auto-detects the caller from the first byte: the
-- app sends the "BTXO" magic (framed protocol); a browser sends "GET "/"HEAD "
-- (HTTP). Anything else is junk from a local process and is dropped.
command qsOnionServeStream pStream, pEvent, pData
   local tFirst, tCrlf2
   -- PIN (2026-09-09): this handler is registered as a library callback, so the defaultStack is
   -- whatever stack is in front when it runs, not this one. Every
   -- unqualified control reference below, and in everything it calls,
   -- resolves against that stack instead. Engine notes 5.3.
   set the defaultStack to the short name of this stack
   if pEvent is "data" then
      if sActiveShare["stream"] is not pStream then
         exit qsOnionServeStream
      end if
      if sOnionXfers[pStream]["state"] is "active" then
         exit qsOnionServeStream   -- a transfer is already running; ignore extra inbound
      end if
      put pData after sTxReq[pStream]
      put the milliseconds into sTxDeadline[pStream]
      if the number of bytes in sTxReq[pStream] < 1 then
         exit qsOnionServeStream
      end if
      if sTxMode[pStream] is empty then
         put byte 1 of sTxReq[pStream] into tFirst
         if tFirst is "G" or tFirst is "H" then
            put "http" into sTxMode[pStream]
         else if tFirst is "B" then
            if the number of bytes in sTxReq[pStream] < 4 then
               exit qsOnionServeStream
            end if
            if (byte 1 to 4 of sTxReq[pStream]) is not kOnionMagic then
               oxCloseStream pStream
               qsOnionServeAbort pStream
               exit qsOnionServeStream
            end if
            put "btxo" into sTxMode[pStream]
         else
            oxCloseStream pStream
            qsOnionServeAbort pStream
            exit qsOnionServeStream
         end if
      end if
      if sTxMode[pStream] is "btxo" then
         qsOnionBeginSend pStream
      else
         -- HTTP: serve once the whole request header block (CRLF CRLF) has arrived
         put (numToByte(13) & numToByte(10) & numToByte(13) & numToByte(10)) into tCrlf2
         if sTxReq[pStream] contains tCrlf2 then
            qsOnionServeHttp pStream
         else if the number of bytes in sTxReq[pStream] > 16384 then
            oxCloseStream pStream
            qsOnionServeAbort pStream
         end if
      end if
   else if pEvent is "closed" or pEvent is "error" then
      if sOnionXfers[pStream]["state"] is "active" then
         qsOnionServeAbort pStream   -- peer dropped mid-transfer
      end if
   end if
end qsOnionServeStream

-- Open the file, send the header, and arm the frame pump.
command qsOnionBeginSend pStream
   local tHeader
   put sActiveShare["name"] into sOnionXfers[pStream]["name"]
   put "sending" into sOnionXfers[pStream]["dir"]
   if sActiveShare["enc"] is kFlagEnc then
      put "true" into sOnionXfers[pStream]["enc"]
   else
      put "" into sOnionXfers[pStream]["enc"]
   end if
   put sActiveShare["total"] into sOnionXfers[pStream]["total"]
   put 0 into sOnionXfers[pStream]["got"]
   put "active" into sOnionXfers[pStream]["state"]
   open file sActiveShare["path"] for binary read
   if the result is not empty then
      qsLog "Could not open the file to send:" && the result
      qsOnionServeAbort pStream
      exit qsOnionBeginSend
   end if
   put sActiveShare["path"] into sTxPath[pStream]
   put 0 into sTxOffset[pStream]
   put sActiveShare["total"] into sTxTotal[pStream]
   put the milliseconds into sTxDeadline[pStream]
   put qsOnionHeader(sActiveShare["name"], sActiveShare["enc"], sActiveShare["total"]) into tHeader
   oxWrite pStream, tHeader
   if the result is not empty then
      qsLog "Private send failed (header):" && the result
      qsOnionServeAbort pStream
      exit qsOnionBeginSend
   end if
   send ("qsOnionSendPump " & pStream) to me in kOnionPumpTick milliseconds
end qsOnionBeginSend

-- One frame per tick (never a tight loop). Sequential reads advance the file.
command qsOnionSendPump pStream
   local tSlice
   if sTxPath[pStream] is empty then
      exit qsOnionSendPump
   end if
   -- NOTE: no writability gate here. An earlier oxStreamState-based backpressure
   -- gate could misread a live stream (a "connected" state contains "connect") and
   -- STALL forever, so the send watchdog then falsely closed the connection and the
   -- file body never arrived (the browser saw "connection lost"). We pace with the
   -- kOnionPumpTick timer + oxWrite's error return instead; a real backpressure gate
   -- needs the on-engine oxStreamState VERIFY (what does an open stream report?).
   read from file sTxPath[pStream] for kOnionChunk
   put it into tSlice
   if tSlice is empty then
      -- BTXO ends with a zero-length terminator; HTTP relies on Content-Length
      if sTxRaw[pStream] is not "true" then
         oxWrite pStream, binaryEncode("N", 0)
      end if
      close file sTxPath[pStream]
      put "done" into sOnionXfers[pStream]["state"]
      qsLog "Sent " & quote & sActiveShare["name"] & quote & " over Tor."
      oxCloseStream pStream
      qsOnionServeCleanup pStream
      exit qsOnionSendPump
   end if
   if sTxRaw[pStream] is "true" then
      oxWrite pStream, tSlice
   else
      oxWrite pStream, (binaryEncode("N", the number of bytes in tSlice) & tSlice)
   end if
   if the result is not empty then
      qsLog "Private send failed:" && the result
      qsOnionServeAbort pStream
      exit qsOnionSendPump
   end if
   add (the number of bytes in tSlice) to sTxOffset[pStream]
   put sTxOffset[pStream] into sOnionXfers[pStream]["got"]
   put the milliseconds into sTxDeadline[pStream]
   send ("qsOnionSendPump " & pStream) to me in kOnionPumpTick milliseconds
end qsOnionSendPump

-- Clear per-stream send state and free the share for the next sequential receiver.
command qsOnionServeCleanup pStream
   local tErr
   try
      close file sTxPath[pStream]
   catch tErr
   end try
   put empty into sTxPath[pStream]
   put empty into sTxOffset[pStream]
   put empty into sTxTotal[pStream]
   put empty into sTxDeadline[pStream]
   put empty into sTxReq[pStream]
   put empty into sTxMode[pStream]
   put empty into sTxRaw[pStream]
   if sActiveShare["stream"] is pStream then
      put "false" into sActiveShare["busy"]
      put empty into sActiveShare["stream"]
   end if
end qsOnionServeCleanup

command qsOnionServeAbort pStream
   if sOnionXfers[pStream] is not empty then
      put "error" into sOnionXfers[pStream]["state"]
   end if
   oxCloseStream pStream
   qsOnionServeCleanup pStream
end qsOnionServeAbort

-- Idle watchdog for a serve stream, armed at accept. Keyed off sActiveShare's
-- current stream (which cleanup clears) so it works before a transfer row exists
-- and no-ops once the stream is done/superseded.
command qsOnionSendWatchdog pStream
   if sActiveShare["stream"] is not pStream then
      exit qsOnionSendWatchdog
   end if
   if (the milliseconds - sTxDeadline[pStream]) > kOnionSendTimeout then
      qsLog "The private transfer stalled - closing it."
      qsOnionServeAbort pStream
      exit qsOnionSendWatchdog
   end if
   send ("qsOnionSendWatchdog " & pStream) to me in kOnionSendTimeout milliseconds
end qsOnionSendWatchdog

-- ---- serve a browser over HTTP (plaintext shares only) ----------------------
-- A plaintext Tor share ALSO answers a plain browser: open http://<onion>/ in Tor
-- Browser and download it, no app needed. IP-anonymous (Tor), but NOT encrypted
-- and the sender is not verified - only plaintext shares are ever served this way
-- (a browser cannot decrypt a SodiumXT .enc). Routes: "/" = an index page with a
-- Download link; "/download" = the file bytes; anything else (favicon, ...) = 404.
command qsOnionServeHttp pStream
   local tReq, tMethod, tPath, tHead, tFn, tCrlf
   put (numToChar(13) & numToChar(10)) into tCrlf
   put textDecode(sTxReq[pStream], "UTF-8") into tReq
   put word 1 of tReq into tMethod
   put word 2 of tReq into tPath
   if sActiveShare["enc"] is kFlagEnc then
      qsOnionHttpText pStream, "200 OK", "text/html; charset=utf-8", qsHtmlEncrypted(), tMethod
      exit qsOnionServeHttp
   end if
   if sActiveShare["web"] is not "true" then
      qsOnionHttpText pStream, "403 Forbidden", "text/html; charset=utf-8", qsHtmlDisabled(), tMethod
      exit qsOnionServeHttp
   end if
   if tPath is "/download" then
      put qsSafeLeaf(sActiveShare["name"]) into tFn
      replace quote with "" in tFn
      replace ";" with "" in tFn
      put ("HTTP/1.1 200 OK" & tCrlf & "Content-Type: application/octet-stream" & tCrlf & \
         "Content-Length: " & sActiveShare["total"] & tCrlf & \
         "Content-Disposition: attachment; filename=" & quote & tFn & quote & tCrlf & \
         "Connection: close" & tCrlf & tCrlf) into tHead
      -- seed a real transfer row (only /download counts as a transfer)
      put tFn into sOnionXfers[pStream]["name"]
      put "sending" into sOnionXfers[pStream]["dir"]
      put "" into sOnionXfers[pStream]["enc"]
      put sActiveShare["total"] into sOnionXfers[pStream]["total"]
      put 0 into sOnionXfers[pStream]["got"]
      put "active" into sOnionXfers[pStream]["state"]
      oxWrite pStream, textEncode(tHead, "UTF-8")
      if the result is not empty then
         qsOnionServeAbort pStream
         exit qsOnionServeHttp
      end if
      if tMethod is "HEAD" then
         put "done" into sOnionXfers[pStream]["state"]
         oxCloseStream pStream
         qsOnionServeCleanup pStream
         exit qsOnionServeHttp
      end if
      open file sActiveShare["path"] for binary read
      if the result is not empty then
         qsOnionServeAbort pStream
         exit qsOnionServeHttp
      end if
      put sActiveShare["path"] into sTxPath[pStream]
      put "true" into sTxRaw[pStream]
      put the milliseconds into sTxDeadline[pStream]
      send ("qsOnionSendPump " & pStream) to me in kOnionPumpTick milliseconds
      exit qsOnionServeHttp
   end if
   if tPath is "/" then
      qsOnionHttpText pStream, "200 OK", "text/html; charset=utf-8", qsHtmlIndex(), tMethod
      exit qsOnionServeHttp
   end if
   qsOnionHttpText pStream, "404 Not Found", "text/plain; charset=utf-8", "Not found.", tMethod
end qsOnionServeHttp

-- Send a small text/html HTTP response and close (used for the index, the
-- encrypted notice, and 404s - never for the file body).
command qsOnionHttpText pStream, pStatus, pType, pBody, pMethod
   local tData, tHead, tCrlf, tBody
   put (numToChar(13) & numToChar(10)) into tCrlf
   put textEncode(pBody, "UTF-8") into tData
   put ("HTTP/1.1 " & pStatus & tCrlf & "Content-Type: " & pType & tCrlf & \
      "Content-Length: " & (the number of bytes in tData) & tCrlf) into tHead
   put qsHttpExtraHeaders() after tHead
   put ("Connection: close" & tCrlf & tCrlf) after tHead
   -- A HEAD gets the head only (2026-09-24). The 2026-08-17 HEAD fixes reached the
   -- file-server routes but not this single-file Tor page path: the index, the
   -- encrypted notice, the web-download-off page and the 404 all sent their body to
   -- a HEAD. Content-Length still states the GET body's size, as RFC 9110 allows.
   -- pMethod is the request line's first word, passed by qsOnionServeHttp; the
   -- same fix landed in torrentxt's torrent-quickshare copy the same day.
   -- Verified statically; needs an OXT + live-Tor pass.
   if pMethod is "HEAD" then
      put empty into tBody
   else
      put tData into tBody
   end if
   oxWrite pStream, (textEncode(tHead, "UTF-8") & tBody)
   oxCloseStream pStream
   qsOnionServeCleanup pStream
end qsOnionHttpText

-- The download landing page (single-quoted HTML attributes so the LiveCode string
-- literals never contain a double quote). Shows the name, size, a Download button,
-- and the honest "anonymous but not encrypted" notice.
function qsHtmlIndex
   local tName, tSize
   put qsSafeLeaf(sActiveShare["name"]) into tName
   replace "&" with "&amp;" in tName
   replace "<" with "&lt;" in tName
   replace ">" with "&gt;" in tName
   put qsBytes(sActiveShare["total"]) into tSize
   return ("<!doctype html><html><head><meta charset='utf-8'>" & \
      "<meta name='viewport' content='width=device-width,initial-scale=1'>" & \
      "<title>Download</title></head>" & \
      "<body style='font-family:system-ui,sans-serif;max-width:34em;margin:3em auto;padding:0 1em'>" & \
      "<h2>" & tName & "</h2><p>" & tSize & " - shared privately over Tor.</p>" & \
      "<p><a href='/download' download style='display:inline-block;padding:.6em 1.2em;" & \
      "background:#2c5aa0;color:#fff;text-decoration:none;border-radius:6px'>Download</a></p>" & \
      "<p style='color:#888;font-size:.9em'>This transfer is anonymous - both IP addresses are hidden by " & \
      "Tor - but it is NOT encrypted, and the sender is not cryptographically verified.</p></body></html>")
end qsHtmlIndex

function qsHtmlEncrypted
   return ("<!doctype html><html><head><meta charset='utf-8'><title>Encrypted</title></head>" & \
      "<body style='font-family:system-ui,sans-serif;max-width:34em;margin:3em auto;padding:0 1em'>" & \
      "<h2>This file is encrypted</h2><p>It cannot be downloaded in a browser. Ask the sender for the " & \
      "app share code and the passphrase.</p></body></html>")
end qsHtmlEncrypted

-- ==== the FOLDER web server (Model C, a browsable page over the onion) ========
-- When the active share is a FOLDER, serve sActiveShare["root"] as a browsable web
-- page over the onion: an auto directory listing, index.html precedence, a
-- trailing-slash redirect, MIME by extension, and STREAMED, Range-capable downloads
-- (resumable + seekable). Concurrency-safe: every browser connection is its own
-- per-stream state, and the pump opens/seeks/reads/closes the file within a single
-- tick (no yield between), so two browsers can pull the SAME file without sharing a
-- cursor (LiveCode keys a file handle by path and no-ops a second open). Read-only
-- (GET/HEAD); ".." is refused after URL-decoding; file names are HTML-escaped. This
-- is the standalone Onion File Server folded into Quick Share. Verified STATICALLY +
-- by tests/fileserver_golden.py; the one unproven primitive is `seek to N in file`
-- in qsFsPump (flagged VERIFY), used for every download so any base error is a loud,
-- first-test-obvious failure, not silent corruption.

command qsFsPeer pStream
   put "" into sFsReq[pStream]
   put "false" into sFsServed[pStream]
   put "" into sFsMethod[pStream]          -- no method parsed yet (qsFsServePath sets it)
   put the milliseconds into sFsTxDeadline[pStream]
   oxSetStreamCallback pStream, "qsFsStream"
   send ("qsFsWatchdog " & pStream) to me in kOnionSendTimeout milliseconds
end qsFsPeer

-- Accumulate the request until it is COMPLETE: the CRLFCRLF header terminator has
-- arrived AND, if the head declares a Content-Length (a POST to a route), the whole
-- body too. The kFsMaxReq cap bounds head + body together (abuse guard).
command qsFsStream pStream, pEvent, pData
   -- PIN (2026-09-09): this handler is registered as a library callback, so the defaultStack is
   -- whatever stack is in front when it runs, not this one. Every
   -- unqualified control reference below, and in everything it calls,
   -- resolves against that stack instead. Engine notes 5.3.
   set the defaultStack to the short name of this stack
   if pEvent is "data" then
      if sFsServed[pStream] is "true" then
         exit qsFsStream
      end if
      put pData after sFsReq[pStream]
      put the milliseconds into sFsTxDeadline[pStream]
      if the number of bytes in sFsReq[pStream] > kFsMaxReq then
         put "true" into sFsServed[pStream]
         qsFsSendText pStream, "413 Payload Too Large", "text/plain; charset=utf-8", "Request too large."
         exit qsFsStream
      end if
      if qsHttpReqComplete(sFsReq[pStream]) then
         put "true" into sFsServed[pStream]
         qsFsHandle pStream
      end if
   else if pEvent is "closed" or pEvent is "error" then
      qsFsCleanup pStream
   end if
end qsFsStream

command qsFsHandle pStream
   local tHeaders
   put qsHttpParse(sFsReq[pStream]) into tHeaders
   qsFsServePath pStream, tHeaders
end qsFsHandle

-- ==== the light HTTP backend (request framing, routes, replies) ==============
-- Shared by BOTH transports (onion + clearweb). A request is parsed into an array
-- (__method / __path / __query / __body + lowercased headers); a registered dynamic
-- route (qsHttpRoute) is answered by an xTalk handler in this script via qsHttpReply.
-- The connection is an opaque token "ox:<stream>" or "cw:<socket>" so a route handler
-- and qsHttpReply stay transport-neutral.

-- 1-based byte index of the first CR of the CRLFCRLF that ends the header block, or 0
-- if the head is not fully received yet. Byte discipline (no char/line on binary),
-- mirroring OnionXT's proven onion-httpd.
function qsHttpHeaderEnd pData
   local tN, tI, tB1, tB2, tB3, tB4, tTerm, tProbe, tErr
   put the number of bytes in pData into tN
   if tN < 4 then
      return 0
   end if
   put (numToByte(13) & numToByte(10) & numToByte(13) & numToByte(10)) into tTerm
   -- FAST PATH. This function re-runs on EVERY arriving chunk of a request (the
   -- completeness check), so the interpreted per-byte scan below is O(n^2) per
   -- connection - against the 256 KB request cap that is an engine-thread stall
   -- any uploader (or abuser) can trigger. byteOffset is an engine-NATIVE scan.
   -- It is probed ONCE against a known vector rather than trusted blindly: an
   -- engine whose byteOffset mishandled a multi-byte needle would silently
   -- break request framing, which is far worse than being slow.
   if sHdrScanMode is empty then
      put "loop" into sHdrScanMode
      try
         put byteOffset(tTerm, (numToByte(65) & tTerm & numToByte(66))) into tProbe
         if tProbe is 2 then
            put "fast" into sHdrScanMode
         end if
      catch tErr
      end try
   end if
   if sHdrScanMode is "fast" then
      -- same contract as the loop: 1-based index of the first CR, 0 if absent
      -- (pinned by http_header_end() in the golden)
      return byteOffset(tTerm, pData)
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
end qsHttpHeaderEnd

-- Is the request fully received? The head must have arrived, and if it declares a
-- Content-Length (a POST to a route) the whole body too. GET/HEAD have no body.
function qsHttpReqComplete pData
   local tHeadEnd, tHeaders, tContentLen, tBodyStart, tHave
   put qsHttpHeaderEnd(pData) into tHeadEnd
   if tHeadEnd is 0 then
      return false
   end if
   put qsHttpParseHead(byte 1 to (tHeadEnd - 1) of pData) into tHeaders
   put tHeaders["content-length"] into tContentLen
   if tContentLen is empty or tContentLen is not an integer then
      return true
   end if
   put tHeadEnd + 4 into tBodyStart
   put (the number of bytes in pData) - tBodyStart + 1 into tHave
   return (tHave >= tContentLen)
end qsHttpReqComplete

-- The exact byte length of ONE complete request at the front of pData: the head (up to
-- and including the terminating CRLFCRLF, i.e. tHeadEnd + 3 bytes) plus its
-- Content-Length body. Used by keep-alive to trim the request just served and leave any
-- pipelined bytes intact for the next one. Returns 0 if the head is not yet complete (a
-- caller must never trim on 0). Pinned by keepalive_req_length() in the golden.
function qsHttpReqLength pData
   local tHeadEnd, tHeaders, tLen
   put qsHttpHeaderEnd(pData) into tHeadEnd
   if tHeadEnd is 0 then
      return 0
   end if
   put qsHttpParseHead(byte 1 to (tHeadEnd - 1) of pData) into tHeaders
   put tHeaders["content-length"] into tLen
   -- NESTED, not `is not an integer or tLen < 0`: LiveCodeScript evaluates
   -- BOTH operands of `or`, so the comparison also runs on a value that is
   -- not a number - which the engine answers by comparing as text (harmless
   -- here, the `or` is already true) and the family's interpreter REFUSES,
   -- so the guard could not be driven headlessly until it was written this
   -- way. Same answer on both; found by tools/check-script-vectors.py.
   if tLen is not an integer then
      put 0 into tLen
   else if tLen < 0 then
      put 0 into tLen
   end if
   return tHeadEnd + 3 + tLen
end qsHttpReqLength

-- Parse the head block (request line + header lines, ASCII) into an array: __method /
-- __path / __query, plus lowercased header names -> values. Save/restore delimiters.
function qsHttpParseHead pHeadBytes
   local tText, tSaved, tSavedID, tReqLine, tResource, tI, tLine, tColon, tName, tValue, tOut
   put textDecode(pHeadBytes, "UTF-8") into tText
   put the lineDelimiter into tSaved
   put the itemDelimiter into tSavedID
   set the lineDelimiter to (numToChar(13) & numToChar(10))
   put line 1 of tText into tReqLine
   put toUpper(word 1 of tReqLine) into tOut["__method"]
   put word 3 of tReqLine into tOut["__version"]   -- e.g. HTTP/1.1 (keep-alive default)
   put word 2 of tReqLine into tResource
   set the itemDelimiter to "?"
   put item 1 of tResource into tOut["__path"]
   if the number of items of tResource > 1 then
      put item 2 to -1 of tResource into tOut["__query"]
   end if
   repeat with tI = 2 to the number of lines of tText
      put line tI of tText into tLine
      if tLine is empty then
         next repeat
      end if
      put offset(":", tLine) into tColon
      if tColon > 1 then
         put toLower(qsTrim(char 1 to (tColon - 1) of tLine)) into tName
         put qsTrim(char (tColon + 1) to -1 of tLine) into tValue
         -- "__" is our reserved pseudo-field namespace (__method/__path/__query/__body);
         -- never let a client header shadow one. (Real HTTP header names never start "__".)
         if tName begins with "__" then
            next repeat
         end if
         -- conflicting duplicate Content-Length headers make the framing
         -- ambiguous (smuggling's classic lever). We are the only parser here,
         -- so nothing downstream can disagree with us - but flag it anyway and
         -- let the serve handlers refuse with a 400 (belt-and-braces).
         if tName is "content-length" and tOut[tName] is not empty \
               and tOut[tName] is not tValue then
            put "true" into tOut["__dupcl"]
         end if
         put tValue into tOut[tName]
      end if
   end repeat
   set the lineDelimiter to tSaved
   set the itemDelimiter to tSavedID
   return tOut
end qsHttpParseHead

-- Full parse: the head plus the raw body bytes, CAPPED to the declared Content-Length
-- (so trailing/pipelined bytes never bleed into __body). __body is RAW bytes (a POST
-- body may be binary), the head is text.
function qsHttpParse pData
   local tHeadEnd, tOut, tContentLen, tBodyStart, tBodyEnd
   put qsHttpHeaderEnd(pData) into tHeadEnd
   if tHeadEnd is 0 then
      put qsHttpParseHead(pData) into tOut     -- defensive: no terminator seen
      put "" into tOut["__body"]
      return tOut
   end if
   put qsHttpParseHead(byte 1 to (tHeadEnd - 1) of pData) into tOut
   put "" into tOut["__body"]
   put tOut["content-length"] into tContentLen
   if tContentLen is an integer and tContentLen > 0 then
      put tHeadEnd + 4 into tBodyStart
      if tBodyStart <= the number of bytes in pData then
         put tBodyStart + tContentLen - 1 into tBodyEnd
         if tBodyEnd > the number of bytes in pData then
            put the number of bytes in pData into tBodyEnd
         end if
         put byte tBodyStart to tBodyEnd of pData into tOut["__body"]
      end if
   end if
   return tOut
end qsHttpParse

-- Round-5 hardening: does any "/"-separated SEGMENT of a decoded path start
-- with a dot? The static pipelines (listing + serving, BOTH transports) treat
-- such paths as nonexistent - sharing a website folder must never leak .git,
-- .env, editor droppings and friends over an anonymous link (the classic
-- static-host mistake). 404, never 403: hidden means "does not exist". The
-- LAN-gated, password-gated editor keeps its own rules (qsEditSafePath) and
-- may legitimately touch dotfiles; this guard is only for the read paths.
-- Mirrored by has_dot_segment() in tests/fileserver_golden.py.
function qsHasDotSegment pPath
   local tSeg, tSavedID
   put the itemDelimiter into tSavedID
   set the itemDelimiter to "/"
   repeat for each item tSeg in pPath
      if tSeg is not empty and char 1 of tSeg is "." then
         set the itemDelimiter to tSavedID
         return true
      end if
   end repeat
   set the itemDelimiter to tSavedID
   return false
end qsHasDotSegment

-- Control bytes (<32) in a DECODED path could smuggle CR/LF/NUL toward the OS
-- or the log. qsEditSafePath already refuses them on the editor's write path;
-- this brings the static READ path up to the same bar (round-5 symmetry).
function qsPathHasControl pPath
   local tCh
   repeat for each char tCh in pPath
      if charToNum(tCh) < 32 then
         return true
      end if
   end repeat
   return false
end qsPathHasControl

-- Register a dynamic route: pHandler is a command in THIS script, called as
-- pHandler pConn, pRequest (pRequest is the parsed array; reply with qsHttpReply).
-- Keyed by qsRouteKey (case-exact); the entry keeps its readable method and path
-- because a hex key cannot be read back cheaply, and qsHttpAllow walks them.
command qsHttpRoute pMethod, pPath, pHandler
   local tDesc
   put pHandler into tDesc["handler"]
   put toUpper(pMethod) into tDesc["method"]
   put pPath into tDesc["path"]
   put tDesc into sHttpRoutes[qsRouteKey(pMethod, pPath)]
end qsHttpRoute

-- Call a route handler; a throw or a missing handler becomes a clean 500 (so a buggy
-- route never crashes the poll loop or leaves the connection hung).
command qsHttpDispatch pConn, pHandler, pRequest
   local tErr
   try
      dispatch pHandler to me with pConn, pRequest
      if the result is "unhandled" then
         qsHttpReply pConn, 500, "text/plain; charset=utf-8", ("Route handler not found: " & pHandler)
      end if
   catch tErr
      qsHttpReply pConn, 500, "text/plain; charset=utf-8", ("Route handler error: " & tErr)
   end try
end qsHttpDispatch

-- Reply from a route handler, transport-neutral. pConn is "ox:<stream>" (onion) or
-- "cw:<socket>" (clearweb); we route to the matching one-shot text sender, which sets
-- Content-Length, closes, and cleans up.
-- pExtra (optional): additional CRLF-terminated response header lines (e.g. "Retry-After: ...").
-- Existing callers pass four arguments, so pExtra is empty and the output is unchanged.
command qsHttpReply pConn, pCode, pType, pBody, pExtra
   local tKind, tId, tStatus
   put char 1 to 3 of pConn into tKind
   put char 4 to -1 of pConn into tId
   put pCode & space & qsHttpReason(pCode) into tStatus
   if tKind is "ox:" then
      qsFsSendText tId, tStatus, pType, pBody, pExtra
   else
      qsCwSendText tId, tStatus, pType, pBody, pExtra
   end if
end qsHttpReply

-- Transport-neutral streaming file server: dispatch to the onion or clearweb server by the
-- connection tag, exactly as qsHttpReply does for text. Lets the shared serve pipeline
-- (qsHttpServeStatic) stay transport-blind.
command qsServeFile pConn, pDisk, pForMime, pHeaders
   local tKind, tId
   put char 1 to 3 of pConn into tKind
   put char 4 to -1 of pConn into tId
   if tKind is "ox:" then
      qsFsServeFile tId, pDisk, pForMime, pHeaders
   else
      qsCwServeFile tId, pDisk, pForMime, pHeaders
   end if
end qsServeFile

-- Transport-neutral 301-ish directory redirect (append the missing trailing slash), by tag.
command qsSendRedirect pConn, pLocation
   local tKind, tId
   put char 1 to 3 of pConn into tKind
   put char 4 to -1 of pConn into tId
   if tKind is "ox:" then
      qsFsSendRedirect tId, pLocation
   else
      qsCwSendRedirect tId, pLocation
   end if
end qsSendRedirect

-- Shared route layer for BOTH transports: a registered dynamic route answers first (any method),
-- then a .qsroutes.json route, then an OPTIONS preflight/Allow, then a 405 for an unsupported
-- method. Reports (via `the result`) "true" when it answered - the caller then stops - or "false"
-- to fall through to the static pipeline. pConn is "ox:<id>"/"cw:<id>"; pAppPath is the decoded,
-- app-relative path; pRoot is THIS share's folder (for its user routes). A HEAD is looked up
-- as its own method first and then as the GET it is defined to be (qsRouteLookupKey, and the
-- explicit retry on the pattern finder), so every route this server ADVERTISES HEAD on is
-- actually reachable by one. Every lookup here is CASE-EXACT on the path (qsRouteKey,
-- qsSameText; 2026-09-25): GET /API/x is not the /api/x route. This is the block that used
-- to be copied verbatim into qsFsServePath AND qsCwServe.
command qsHttpTryRoutes pConn, pAppPath, pRoot, pHeaders
   local tMethod, tRouteKey, tAllow, tCrlf, tPatternKey, tParams, tRootKey
   put (numToChar(13) & numToChar(10)) into tCrlf
   put pHeaders["__method"] into tMethod
   -- the key is per-TABLE, not per-request: qsRouteLookupKey answers a HEAD out of the GET
   -- route unless THIS table declares a HEAD one, and the two tables are declared
   -- independently, so it is asked once for each. It answers the key that HITS, or empty.
   put qsRouteLookupKey(tMethod, pAppPath, sHttpRoutes) into tRouteKey
   if tRouteKey is not empty then
      put pAppPath into pHeaders["__path"]              -- hand the handler the decoded path
      qsHttpDispatch pConn, sHttpRoutes[tRouteKey]["handler"], pHeaders
      return "true"
   end if
   qsEnsureUserRoutes pRoot                             -- lazy-load this folder's .qsroutes.json
   put qsRootKey(pRoot) into tRootKey
   -- exact user routes hit the table directly. A PATTERN descriptor is deliberately NOT
   -- served off this fast path: a request whose literal path IS the pattern text would
   -- exact-hit the key and dispatch with no captures, so patterns always go through the
   -- matcher below - one code path, captures always set.
   put qsRouteLookupKey(tMethod, pAppPath, sUserRoutes[tRootKey]) into tRouteKey
   if tRouteKey is not empty then
      if sUserRoutes[tRootKey][tRouteKey]["pattern"] is not "true" then
         qsUserRouteDispatch pConn, sUserRoutes[tRootKey][tRouteKey], pHeaders, pRoot
         return "true"
      end if
   end if
   -- parameterised user routes (an exact miss only): deterministic pick, then the
   -- captures ride the request array under the server-owned "__" namespace
   -- (qsHttpParseHead refuses client headers starting "__", so __params is unforgeable)
   -- and reach a route body ONLY through qsTemplateEscape - a param value is hostile
   -- input, escaped exactly like a query value.
   put qsUserRouteFind(pRoot, toUpper(tMethod), pAppPath) into tPatternKey
   -- the same HEAD-is-GET rule the exact tables get from qsRouteLookupKey, spelled out here
   -- because the pattern finder arbitrates by METHOD over the whole table rather than by
   -- key: ask for a HEAD pattern first (an explicit one still wins), then for the GET one.
   -- Without it a HEAD to a :param path fell through to the static pipeline and, for the
   -- extensionless leaf a param route usually has, came back as the SPA's index.html.
   if tPatternKey is empty and toUpper(tMethod) is "HEAD" then
      put qsUserRouteFind(pRoot, "GET", pAppPath) into tPatternKey
   end if
   if tPatternKey is not empty then
      put qsRouteMatch(sUserRoutes[tRootKey][tPatternKey]["path"], pAppPath) into tParams
      put tParams into pHeaders["__params"]
      qsUserRouteDispatch pConn, sUserRoutes[tRootKey][tPatternKey], pHeaders, pRoot
      return "true"
   end if
   if tMethod is "OPTIONS" then
      put qsHttpAllow(pAppPath, pRoot) into tAllow
      qsHttpReply pConn, 200, "text/plain; charset=utf-8", "", \
         ("Allow: " & tAllow & tCrlf & qsCorsPreflight(pRoot, pAppPath, tAllow))
      return "true"
   end if
   if tMethod is not "GET" and tMethod is not "HEAD" then
      qsHttpReply pConn, 405, "text/plain; charset=utf-8", "Method not allowed.", \
         ("Allow: " & qsHttpAllow(pAppPath, pRoot) & tCrlf)
      return "true"
   end if
   return "false"
end qsHttpTryRoutes

-- Shared static GET/HEAD pipeline for BOTH transports (used once the route layer declined): a
-- 404 for anything in the reserved namespaces (they are the route layer's, and never disk), a
-- 503 if no folder is shared, then dotfiles are invisible, then a directory serves its
-- index.html (or a listing) with a trailing-slash redirect, then a plain file, then an SPA
-- fallback to index.html, else a 404. pRawPath is the still-%xx-encoded path (for the redirect
-- Location). Every reply goes through a transport-neutral sender. This is the other block that
-- used to be duplicated across qsFsServePath and qsCwServe.
command qsHttpServeStatic pConn, pAppPath, pRawPath, pRoot, pHeaders
   local tDisk, tIndex, tSpa
   -- FIRST, before the share is even consulted: the reserved namespaces are the route
   -- layer's alone. A /_qs or /_edit request that reaches here named no route (a method the
   -- table does not declare, a typo, the editor switched off), and the static pipeline must
   -- not try to answer it - it would look for a real "_qs" folder inside somebody's shared
   -- directory, and failing that hand the SPA fallback an extensionless leaf and reply
   -- index.html at 200 for a URL this server reserves. A real 404 is the honest answer and
   -- keeps a reserved prefix looking exactly like "nothing here" to a prober. It sits above
   -- the 503 so the answer does not change with whether a folder happens to be shared.
   if qsHttpReservedPath(pAppPath) then
      qsHttpReply pConn, 404, "text/html; charset=utf-8", qsFsNotFound(pAppPath)
      exit qsHttpServeStatic
   end if
   if pRoot is empty then
      qsHttpReply pConn, 503, "text/plain; charset=utf-8", "No folder is being shared."
      exit qsHttpServeStatic
   end if
   if qsHasDotSegment(pAppPath) then
      qsHttpReply pConn, 404, "text/html; charset=utf-8", qsFsNotFound(pAppPath)
      exit qsHttpServeStatic
   end if
   put pRoot & pAppPath into tDisk
   if there is a folder tDisk then
      if the last char of pAppPath is not "/" then
         qsSendRedirect pConn, (pRawPath & "/")
         exit qsHttpServeStatic
      end if
      put tDisk & "index.html" into tIndex             -- tDisk ends with "/" here
      if there is a file tIndex then
         qsServeFile pConn, tIndex, "index.html", pHeaders
      else
         qsHttpReply pConn, 200, "text/html; charset=utf-8", qsFsListing(tDisk, pAppPath)
      end if
      exit qsHttpServeStatic
   end if
   if there is a file tDisk then
      qsServeFile pConn, tDisk, pAppPath, pHeaders
      exit qsHttpServeStatic
   end if
   put qsSiteSpaTarget(pRoot, pAppPath) into tSpa       -- unresolved -> SPA fallback, else 404
   if tSpa is not empty then
      qsServeFile pConn, tSpa, "index.html", pHeaders
   else
      qsHttpReply pConn, 404, "text/html; charset=utf-8", qsFsNotFound(pAppPath)
   end if
end qsHttpServeStatic

function qsHttpReason pCode
   if pCode is 200 then
      return "OK"
   else if pCode is 201 then
      return "Created"
   else if pCode is 204 then
      return "No Content"
   else if pCode is 301 then
      return "Moved Permanently"
   else if pCode is 302 then
      return "Found"
   else if pCode is 303 then
      return "See Other"
   else if pCode is 307 then
      return "Temporary Redirect"
   else if pCode is 308 then
      return "Permanent Redirect"
   else if pCode is 400 then
      return "Bad Request"
   else if pCode is 401 then
      return "Unauthorized"
   else if pCode is 403 then
      return "Forbidden"
   else if pCode is 404 then
      return "Not Found"
   else if pCode is 405 then
      return "Method Not Allowed"
   else if pCode is 409 then
      return "Conflict"
   else if pCode is 413 then
      return "Payload Too Large"
   else if pCode is 429 then
      return "Too Many Requests"
   else if pCode is 500 then
      return "Internal Server Error"
   else if pCode is 503 then
      return "Service Unavailable"
   end if
   return "OK"
end qsHttpReason

-- Format an epoch (UTC seconds, as `the seconds` returns) as an HTTP-date / IMF-fixdate,
-- e.g. "Sun, 06 Jul 2025 14:46:00 GMT". Pure integer math on the UTC day count, so it is
-- correct regardless of the machine's local timezone (no `convert`, which is local). Empty
-- for a negative/non-integer input. Mirrored by http_date() in the golden.
function qsHttpDate pEpoch
   local tDays, tRem, tHour, tMin, tSec, tDow, tYear, tYlen, tLeap, tMon, tMlen, tDay
   local tWdays, tMons, tI
   -- nested, not `or`: both operands of `or` are evaluated, and the
   -- comparison on a non-number is refused by the family's interpreter (the
   -- engine compares as text, same answer) - see qsHttpReqLength
   if pEpoch is not an integer then
      return ""
   end if
   if pEpoch < 0 then
      return ""
   end if
   put pEpoch div 86400 into tDays         -- whole days since 1970-01-01 (a Thursday)
   put pEpoch mod 86400 into tRem
   put tRem div 3600 into tHour
   put (tRem mod 3600) div 60 into tMin
   put tRem mod 60 into tSec
   put (tDays + 4) mod 7 into tDow          -- 0=Sun ... 6=Sat (1970-01-01 = Thursday = 4)
   put "Sun,Mon,Tue,Wed,Thu,Fri,Sat" into tWdays
   put "Jan,Feb,Mar,Apr,May,Jun,Jul,Aug,Sep,Oct,Nov,Dec" into tMons
   put 1970 into tYear
   repeat
      put qsIsLeapYear(tYear) into tLeap
      if tLeap then
         put 366 into tYlen
      else
         put 365 into tYlen
      end if
      if tDays < tYlen then
         exit repeat
      end if
      subtract tYlen from tDays
      add 1 to tYear
   end repeat                                -- tDays is now the 0-based day-of-year
   put 1 into tMon
   repeat with tI = 1 to 12
      put qsMonthLength(tI, tLeap) into tMlen
      if tDays < tMlen then
         put tI into tMon
         exit repeat
      end if
      subtract tMlen from tDays
   end repeat
   put tDays + 1 into tDay                   -- 1-based day of month
   return (qsCommaItem(tWdays, tDow + 1) & ", " & qsPad2(tDay) & " " & \
      qsCommaItem(tMons, tMon) & " " & tYear & " " & \
      qsPad2(tHour) & ":" & qsPad2(tMin) & ":" & qsPad2(tSec) & " GMT")
end qsHttpDate

-- Gregorian leap year. Mirrored by is_leap_year() in the golden.
function qsIsLeapYear pYear
   if (pYear mod 4) is not 0 then
      return false
   end if
   if (pYear mod 100) is 0 and (pYear mod 400) is not 0 then
      return false
   end if
   return true
end qsIsLeapYear

-- Days in month pMon (1-12); pLeap true adds a day to February. Golden: month_length().
function qsMonthLength pMon, pLeap
   local tLens
   put "31,28,31,30,31,30,31,31,30,31,30,31" into tLens
   if pMon is 2 and pLeap then
      return 29
   end if
   return qsCommaItem(tLens, pMon)
end qsMonthLength

-- The pIndex-th comma item of pList, without disturbing the caller's itemDelimiter.
function qsCommaItem pList, pIndex
   local tSavedID, tOut
   put the itemDelimiter into tSavedID
   set the itemDelimiter to ","
   put item pIndex of pList into tOut
   set the itemDelimiter to tSavedID
   return tOut
end qsCommaItem

-- Two-digit zero-padded number (00..99+). Golden: pad2().
function qsPad2 pN
   return (char -2 to -1 of ("0" & pN))
end qsPad2

-- The Allow header value for pPath: the static verbs (GET, HEAD, OPTIONS) plus any method
-- registered as a dynamic route CLAIMING this path - both built-in routes (sHttpRoutes, always
-- exact) and, when pRoot is given, the shared folder's user-declared .qsroutes.json routes,
-- where "claiming" means an exact path match OR a :param pattern that MATCHES pPath (so a param
-- route's methods never silently fall out of the OPTIONS/405 derivation - the request would
-- dispatch there, so Allow must say so) - in a deterministic (sorted) order, de-duplicated.
-- "Exact" is qsSameText, the route table's own rule (case-exact, never a number compare):
-- until 2026-09-25 this compared with bare `is`, which folds case on the engine, so once the
-- table stopped folding it would have advertised POST on /API/x for a route only /api/x
-- has - a guard looser than its table. Each entry carries its readable method and path (the
-- table keys are hex). Pure over those tables; mirrored by http_allow() in the golden.
function qsHttpAllow pPath, pRoot
   local tKey, tMethod, tRoutePath, tExtras, tOut, tRootKey
   put "" into tExtras
   repeat for each key tKey in sHttpRoutes
      put sHttpRoutes[tKey]["method"] into tMethod
      if tMethod is not "GET" and tMethod is not "HEAD" \
            and tMethod is not "OPTIONS" and tMethod is not among the lines of tExtras then
         if qsSameText(sHttpRoutes[tKey]["path"], pPath) then
            put tMethod & return after tExtras
         end if
      end if
   end repeat
   if pRoot is not empty then
      put qsRootKey(pRoot) into tRootKey
      repeat for each key tKey in sUserRoutes[tRootKey]
         put sUserRoutes[tRootKey][tKey]["method"] into tMethod
         put sUserRoutes[tRootKey][tKey]["path"] into tRoutePath
         if tMethod is not "GET" and tMethod is not "HEAD" \
               and tMethod is not "OPTIONS" and tMethod is not among the lines of tExtras then
            if qsSameText(tRoutePath, pPath) then
               put tMethod & return after tExtras
            else if qsRouteHasParams(tRoutePath) then
               if qsRouteMatch(tRoutePath, pPath) is an array then
                  put tMethod & return after tExtras
               end if
            end if
         end if
      end repeat
   end if
   put "GET, HEAD, OPTIONS" into tOut
   if tExtras is not empty then
      delete char -1 of tExtras          -- drop the trailing return
      sort lines of tExtras              -- deterministic regardless of array iteration order
      replace return with ", " in tExtras
      put ", " & tExtras after tOut
   end if
   return tOut
end qsHttpAllow

-- The CORS preflight header block for an OPTIONS to pPath, or empty if no user route claiming
-- pPath opted into `cors` - where "claiming" means an exact key match OR a :param pattern that
-- MATCHES pPath, the same rule as qsHttpAllow, so the preflight promise holds identically for
-- param routes (a preflighted cross-origin call to /api/thing/42 must get its Allow-* block
-- from the route that will actually serve it). A route with "cors": true already stamps
-- Access-Control-Allow-Origin: * on its OWN response (a simple cross-origin GET just works);
-- this closes the gap for a PREFLIGHTED request (POST+JSON, PUT/DELETE, custom headers), where
-- the browser sends OPTIONS first and expects the Allow-* headers back or it aborts the real
-- request. pAllow is the already-computed Allow value (the methods this path accepts), reused
-- verbatim for Allow-Methods. Origin is "*" (never credentialed here), so Allow-Headers: * is
-- valid. "Exact" is qsSameText, as in qsHttpAllow and the table itself (2026-09-25). Pure
-- over sUserRoutes; golden: cors_*.
function qsCorsPreflight pRoot, pPath, pAllow
   local tKey, tRoutePath, tCrlf, tRootKey, tClaims
   if pRoot is empty then
      return ""
   end if
   put (numToChar(13) & numToChar(10)) into tCrlf
   put qsRootKey(pRoot) into tRootKey
   repeat for each key tKey in sUserRoutes[tRootKey]
      if sUserRoutes[tRootKey][tKey]["cors"] is "true" then
         put sUserRoutes[tRootKey][tKey]["path"] into tRoutePath
         put qsSameText(tRoutePath, pPath) into tClaims
         if tClaims is not "true" and qsRouteHasParams(tRoutePath) then
            put (qsRouteMatch(tRoutePath, pPath) is an array) into tClaims
         end if
         if tClaims is "true" then
            return "Access-Control-Allow-Origin: *" & tCrlf & \
               "Access-Control-Allow-Methods: " & pAllow & tCrlf & \
               "Access-Control-Allow-Headers: *" & tCrlf & \
               "Access-Control-Max-Age: 600" & tCrlf
         end if
      end if
   end repeat
   return ""
end qsCorsPreflight

-- Escape a string for a JSON value (backslash FIRST, then the rest).
function qsJsonEscape pText
   local tOut, tBack
   put numToChar(92) into tBack           -- a single backslash
   put pText into tOut
   replace tBack with (tBack & tBack) in tOut
   replace quote with (tBack & quote) in tOut
   replace numToChar(13) with (tBack & "r") in tOut
   replace numToChar(10) with (tBack & "n") in tOut
   replace numToChar(9) with (tBack & "t") in tOut
   return tOut
end qsJsonEscape

-- Which transport is live: "clearweb", "tor", or "none". Used by the /_qs/* endpoints so
-- they describe the share the same way. Reads session state only (nothing to leak).
function qsShareMode
   if sCwActive is "true" then
      return "clearweb"
   else if sActiveShare["kind"] is "folder" then
      return "tor"
   end if
   return "none"
end qsShareMode

-- The disk root of the served folder (no trailing slash), or empty for a single-file
-- share / nothing shared. NEVER put this in a response - it is a local absolute path.
function qsShareRoot
   if sCwActive is "true" then
      return sCwRoot
   else if sActiveShare["kind"] is "folder" then
      return sActiveShare["root"]
   end if
   return ""
end qsShareRoot

-- The built-in demo route (registered in qsStart): GET /_qs/info returns a little live
-- share metadata as JSON. Copy this shape for your own routes. Every field here is safe to
-- expose to an anonymous visitor (no IP, no path, no token, no editor state).
command qsInfoRoute pConn, pRequest
   local tJson, tName, tMode, tQ, tRoot, tSpa
   put qsShareMode() into tMode
   put "" into tName
   if tMode is "clearweb" then
      put sCwName into tName
   else if tMode is "tor" then
      put sActiveShare["name"] into tName
   end if
   put "false" into tSpa                    -- does the served folder have an index.html?
   put qsShareRoot() into tRoot
   if tRoot is not empty and there is a file (tRoot & "/index.html") then
      put "true" into tSpa
   end if
   put quote into tQ
   put "{" & tQ & "app" & tQ & ":" & tQ & "No Cloud Quick Share" & tQ & "," & \
      tQ & "version" & tQ & ":" & tQ & qsJsonEscape(kQsAppVersion) & tQ & "," & \
      tQ & "mode" & tQ & ":" & tQ & qsJsonEscape(tMode) & tQ & "," & \
      tQ & "share" & tQ & ":" & tQ & qsJsonEscape(tName) & tQ & "," & \
      tQ & "spa" & tQ & ":" & tSpa & "," & \
      tQ & "method" & tQ & ":" & tQ & qsJsonEscape(pRequest["__method"]) & tQ & "}" into tJson
   qsHttpReply pConn, 200, "application/json; charset=utf-8", tJson
end qsInfoRoute

-- GET /_qs/transparency : a machine-readable version of docs/what-it-hides.md, so a client
-- can SHOW the honest privacy posture of the current transport. States the model; leaks
-- nothing. The web host itself serves plain bytes, so files_encrypted is always false here
-- (the optional passphrase encryption is a separate share-CODE feature, not the web path).
command qsTransparencyRoute pConn, pRequest
   local tJson, tQ, tMode, tIpVis, tHidden, tTransEnc
   put qsShareMode() into tMode
   if tMode is "tor" then
      put "false" into tIpVis                -- over Tor your IP is hidden from visitors
      put "true" into tHidden                -- and neither end learns the other's location
      put "true" into tTransEnc              -- the onion stream is encrypted in transit
   else
      put "true" into tIpVis                 -- a web link exposes your IP to visitors
      put "false" into tHidden
      put "false" into tTransEnc              -- plain HTTP
   end if
   put quote into tQ
   put "{" & tQ & "transport" & tQ & ":" & tQ & qsJsonEscape(tMode) & tQ & "," & \
      tQ & "ip_visible_to_peers" & tQ & ":" & tIpVis & "," & \
      tQ & "both_ends_hidden" & tQ & ":" & tHidden & "," & \
      tQ & "transport_encrypted" & tQ & ":" & tTransEnc & "," & \
      tQ & "files_encrypted" & tQ & ":false," & \
      tQ & "logging" & tQ & ":" & tQ & "none" & tQ & "," & \
      tQ & "ephemeral" & tQ & ":true}" into tJson
   qsHttpReply pConn, 200, "application/json; charset=utf-8", tJson
end qsTransparencyRoute

-- GET /_qs/routes : a read-only listing of the custom routes the served folder declared in its
-- .qsroutes.json (method + path + kind only - never the file target, the redirect Location, or
-- the disk root), so a client/demo can SHOW what a dropped-in config produced. Transport-correct
-- by design: it reads the connection tag (ox:/cw:) to pick THIS share's root, so a Tor visitor
-- and a concurrent clearweb share never see each other's routes. Loads lazily (qsEnsureUserRoutes)
-- exactly like the serve paths, so it reflects what a real request would match.
command qsRoutesRoute pConn, pRequest
   local tKind, tRoot, tKey, tDesc, tQ, tItems, tCount, tMethod, tPath, tJson, tRootKey
   put char 1 to 2 of pConn into tKind          -- "ox" (Tor) or "cw" (clearweb)
   if tKind is "ox" then
      put sActiveShare["root"] into tRoot
   else
      put sCwRoot into tRoot
   end if
   put quote into tQ
   put "" into tItems
   put 0 into tCount
   if tRoot is not empty then
      qsEnsureUserRoutes tRoot                   -- same lazy load the serve paths use
      put qsRootKey(tRoot) into tRootKey
      repeat for each key tKey in sUserRoutes[tRootKey]
         put sUserRoutes[tRootKey][tKey] into tDesc
         put tDesc["method"] into tMethod        -- the key is hex (qsRouteKey); the entry
         put tDesc["path"] into tPath            -- carries its method and path verbatim
         if tItems is not empty then
            put "," after tItems
         end if
         put "{" & tQ & "method" & tQ & ":" & tQ & qsJsonEscape(tMethod) & tQ & "," & \
            tQ & "path" & tQ & ":" & tQ & qsJsonEscape(tPath) & tQ & "," & \
            tQ & "kind" & tQ & ":" & tQ & qsJsonEscape(tDesc["kind"]) & tQ & "}" after tItems
         add 1 to tCount
      end repeat
   end if
   put "{" & tQ & "count" & tQ & ":" & tCount & "," & \
      tQ & "routes" & tQ & ":[" & tItems & "]}" into tJson
   qsHttpReply pConn, 200, "application/json; charset=utf-8", tJson
end qsRoutesRoute

-- ============================================================================
-- USER-DEFINED API ROUTES (.qsroutes.json). Let someone who never opens the stack add
-- endpoints by dropping a JSON file in the shared folder. Declarative + SAFE: a route can
-- only return a canned body or a redirect (NO code execution), never under the reserved
-- /_qs/ or /_edit/ namespaces, headers are CR/LF-sanitised, and the config is a dotfile so
-- it is never served or listed. Gated by sHasJson (fail-closed: no JSON decoder -> off).
-- A path may carry :param segments (Phase 3, 2026-08-16): the first segment must be
-- STATIC (so no pattern can reach the reserved namespaces - see qsUserPatternValid), the
-- captures reach ONLY a templated body as {{param.NAME}} (escaped like every reflected
-- value; never a file target, redirect Location, or header), and Allow/405 + the CORS
-- preflight account for pattern matches exactly as for exact routes. "Streaming" for a
-- route stays the file kind: a body is capped at kUserBodyMax, and anything larger points
-- at a folder file (`file`) and rides the existing bounded pump with per-route headers.
-- ----------------------------------------------------------------------------

-- Fail-closed probe: can the engine decode JSON? Mirrors qsCanEncrypt (probe once into
-- sHasJson). Uses JSONToArray, LiveCode/OXT's built-in decoder; a build without it (or a
-- standalone that did not include the JSON library) just leaves user routes off.
function qsCanJson
   local tArr, tErr
   try
      put JSONToArray("{" & quote & "k" & quote & ":1}") into tArr
   catch tErr
      return false
   end try
   return (tArr["k"] is 1)
end qsCanJson

-- Is pPath inside a RESERVED server namespace? /_qs (the observability endpoints) and
-- /_edit (the LAN editor) belong to the ROUTE layer alone: no user route may declare a path
-- there (qsUserPathValid), no :param pattern may match one (qsRouteMatch's backstop), and
-- the static pipeline must never resolve one off disk or through the SPA fallback
-- (qsHttpServeStatic). That was the same three-line literal test written out at each of
-- those places; the static one was added 2026-08-17 and a FOURTH copy of a security rule is
-- exactly the drift this repo keeps checkers for, so the predicate is one handler now.
-- Prefix-exact on purpose: "/_qsx" and "/_editor" are ordinary paths, not reserved ones.
-- CASE-FOLDED on purpose, and said so (2026-09-25): "/_QS/info" and "/_Edit" are reserved
-- too. The engine's `is` and `begins with` folded here all along (the caseSensitive
-- defaults to false); the golden and the execution gate's interpreter compare exactly, so
-- to them "/_QS/x" was an ordinary path - a user route they would accept, served through
-- the model's FOLDED route keys at /_qs/x. toLower makes the fold the same in all three.
-- The route table is case-exact (qsRouteKey), so this guard is STRICTER than the table:
-- it refuses a mixed-case prefix no route answers, which is the safe side.
-- Pure; golden: reserved_path().
function qsHttpReservedPath pPath
   local tLow
   put toLower(pPath) into tLow
   if tLow is "/_qs" or tLow begins with "/_qs/" then
      return true
   end if
   if tLow is "/_edit" or tLow begins with "/_edit/" then
      return true
   end if
   return false
end qsHttpReservedPath

-- Is a user-declared route path acceptable? Absolute, no traversal, no control bytes, and
-- NEVER colliding with the reserved server namespaces. Pure; golden: user_path_valid().
function qsUserPathValid pPath
   if pPath is empty or char 1 of pPath is not "/" then
      return false
   end if
   if pPath contains ".." then
      return false
   end if
   if qsPathHasControl(pPath) then
      return false
   end if
   if qsHttpReservedPath(pPath) then
      return false
   end if
   return true
end qsUserPathValid

-- Is pMethod a method a user route may declare? Non-empty, and nothing but the token
-- characters qsSanitizeHeaderName keeps (letters, digits, "-"), which every real method
-- fits (GET, PATCH, PROPFIND, M-SEARCH). qsLoadUserRoutes skips a route whose method is
-- not (2026-09-25). Until then any text was stored, and qsHttpAllow copies a route's
-- method into the Allow header: a method carrying CR LF put a bare CR into every OPTIONS
-- and 405 reply on that path (the LF became a list separator, the CR stayed). Since the
-- same day's case-exact tables, where Allow reads each entry's own method instead of
-- splitting the key at its first space, a method carrying a space showed up in Allow for
-- the wrong path too ("GET /a" declared on "/b"), and its key aliased another route's
-- ("GET /a" + "/b" is "GET" + "/a /b"). The request parser takes the method as word 1 of
-- the request line, so no request carries a space: the refused routes were unreachable,
-- and dropping them changes only the Allow header and the /_qs/routes listing. Compared
-- by LENGTH, not `is` (a folded, number-parsing compare: suite engine note 2.11):
-- qsSanitizeHeaderName only ever deletes. Pure; golden: http_method_valid().
function qsHttpMethodValid pMethod
   local tKept
   if pMethod is empty then
      return false
   end if
   put the number of chars of qsSanitizeHeaderName(pMethod) into tKept
   return (tKept is the number of chars of pMethod)
end qsHttpMethodValid

-- ---- route-table keys: CASE-EXACT, on purpose (2026-09-25) --------------------------
-- HTTP paths are case-sensitive (RFC 3986 6.2.2.1: only the scheme and host fold), and
-- until 2026-09-25 this server's were not. Both route tables were keyed by the TEXT
-- "METHOD /path", and the engine folds array KEYS unless the caseSensitive (a
-- handler-local property) is true - tA["A"] and tA["a"] are ONE element (suite engine
-- note 2.7, OBSERVED 2026-09-15) - so GET /API/x reached the /api/x route and a HEAD
-- to /API/X fell back to it too. The guards around the table folded as well (`is`,
-- `begins with`, `contains` all fold by default), so nothing failed OPEN on the engine;
-- but the golden and the family interpreter compare case-exactly while the model's keys
-- fold, so the headless world held a reserved guard LOOSER than its table: "/_QS/x" was a
-- legal user route there, and the folded lookup served it at /_qs/x. The fix
-- keys both tables by the hex of the key text (qsRouteKey), which no fold can merge, and
-- compares every route PATH through qsSameText. The guards may be STRICTER than the
-- table (qsHttpReservedPath folds on purpose), never looser. Found 2026-09-24 by reading,
-- fixed and pinned headlessly 2026-09-25 (the golden's route_* rows and
-- tools/check-script-vectors.py); verified statically; needs an OXT pass.

-- The lowercase hex of pText's UTF-8 bytes: an array key no case fold can merge with
-- another, because its only letters are a-f and always lower case. UTF-8 first, so a
-- non-ASCII path keys by its real bytes. A pure-script loop rather than binaryDecode("H*"):
-- the execution gate's interpreter models no binaryDecode, and a route key is a few dozen
-- bytes. Pure; golden: hex_key().
function qsHexKey pText
   local tBytes, tDigits, tHex, tI, tN
   put "0123456789abcdef" into tDigits
   put textEncode(pText, "UTF-8") into tBytes
   put empty into tHex
   repeat with tI = 1 to the number of bytes of tBytes
      put byteToNum(byte tI of tBytes) into tN
      put (char (tN div 16 + 1) of tDigits) & (char (tN mod 16 + 1) of tDigits) after tHex
   end repeat
   return tHex
end qsHexKey

-- The route-table key for pMethod + pPath: the hex (qsHexKey) of "METHOD /path", the method
-- upper-cased first. Methods fold ON PURPOSE (this server has always matched "get" as GET,
-- and qsHttpTryRoutes' method tests fold too); paths do not. Every writer and every lookup
-- of sHttpRoutes and sUserRoutes goes through here, so no path text is ever an array key.
-- Pure; golden: route_key().
function qsRouteKey pMethod, pPath
   return qsHexKey(toUpper(pMethod) & space & pPath)
end qsRouteKey

-- The key a share ROOT (a disk folder) is filed under in sUserRoutes / sUserRoutesLoaded.
-- The same fold: on a case-sensitive filesystem /home/u/Site and /home/u/site are two
-- folders, and keyed by the path text a Tor share of one and a web share of the other
-- would share one route table (the second never reading its own .qsroutes.json) and one
-- teardown. Exact keys are never wrong where the filesystem folds: one folder under two
-- spellings loads its one file twice. Pure; golden: root_key().
function qsRootKey pRoot
   return qsHexKey(pRoot)
end qsRootKey

-- Are pA and pB the same text, byte for byte? The route layer's ONE path comparison. Bare
-- `is` is wrong twice for a path: it folds case (the caseSensitive defaults to false) and it
-- compares two number-like texts AS NUMBERS (suite engine note 2.11), so "01" is "1" and
-- "1e2" is "100". The first test is the cheap common answer: texts that differ even under
-- the fold differ in bytes (a letter on each side keeps `is` on its text path). Only texts
-- that the fold calls equal pay for the exact test, which compares hex, where there is no
-- case left to fold and a letter again keeps the number parse away. Pure; golden:
-- same_text().
function qsSameText pA, pB
   if ("s" & pA) is not ("s" & pB) then
      return false
   end if
   return (("h" & qsHexKey(pA)) is ("h" & qsHexKey(pB)))
end qsSameText

-- The route-table key a request DISPATCHES to, or empty when pTable has no route for it -
-- the one place HEAD is turned back into GET. Every method looks up its own key; a HEAD
-- that finds no HEAD route of its own (an explicit one wins - it may want to answer
-- differently) falls back to the GET key, because HEAD is defined as GET-without-a-body
-- and this server ADVERTISES it on every path (qsHttpAllow unconditionally answers "GET,
-- HEAD, OPTIONS"). Until 2026-08-17 the key was built from the literal method, so a HEAD
-- missed BOTH route tables and fell through to the static pipeline - where a reserved or
-- app path has no file, its leaf has no ".", and qsSiteSpaTarget therefore handed back
-- index.html: HEAD /_qs/info answered 200 text/html with the SPA while GET /_qs/info
-- answered JSON. pTable is the route array being consulted (both tables key by
-- qsRouteKey, so one lookup serves sHttpRoutes and sUserRoutes[root]); the body is
-- suppressed downstream by qsCwSendText / qsFsSendText, so the fallback reply carries the
-- GET's headers and Content-Length and no bytes. It READS the table itself (since
-- 2026-09-25; before, it answered a key and each caller read it) so the execution gate
-- drives the read the engine folds, not a Python dictionary's. Pure over pTable; golden:
-- route_lookup_key().
function qsRouteLookupKey pMethod, pPath, pTable
   local tMethod, tKey
   -- pTable can legitimately arrive unset (sUserRoutes[root] before any .qsroutes.json is
   -- loaded, or with no folder shared at all), which is a table declaring no route at all.
   if pTable is not an array then
      return empty
   end if
   put toUpper(pMethod) into tMethod
   put qsRouteKey(tMethod, pPath) into tKey
   if pTable[tKey] is not empty then
      return tKey
   end if
   if tMethod is "HEAD" then
      put qsRouteKey("GET", pPath) into tKey
      if pTable[tKey] is not empty then
         return tKey
      end if
   end if
   return empty
end qsRouteLookupKey

-- Does a route path carry a PARAM segment (a "/"-separated segment starting ":")? This is
-- the one test that decides exact-vs-pattern for a STORED route: qsLoadUserRoutes only
-- stores a param-shaped path after qsUserPatternValid accepts it (and qsUserRouteStore marks
-- the descriptor "pattern"), so within the table "has a param segment" and "is a pattern
-- route" are the same predicate - which lets qsHttpAllow/qsCorsPreflight stay pure over
-- each entry's path.
-- Pure; golden: route_has_params().
function qsRouteHasParams pPath
   local tSavedID, tSeg
   put the itemDelimiter into tSavedID
   set the itemDelimiter to "/"
   repeat for each item tSeg in pPath
      if char 1 of tSeg is ":" then
         set the itemDelimiter to tSavedID
         return true
      end if
   end repeat
   set the itemDelimiter to tSavedID
   return false
end qsRouteHasParams

-- How many param segments a pattern carries - the specificity rank qsUserRouteFind sorts
-- by (fewest params = most literal = most specific). Pure; golden: route_param_count().
function qsRouteParamCount pPath
   local tSavedID, tSeg, tCount
   put 0 into tCount
   put the itemDelimiter into tSavedID
   set the itemDelimiter to "/"
   repeat for each item tSeg in pPath
      if char 1 of tSeg is ":" then
         add 1 to tCount
      end if
   end repeat
   set the itemDelimiter to tSavedID
   return tCount
end qsRouteParamCount

-- Declaration gate for a user route path that MAY carry :param segments. A plain path
-- defers entirely to qsUserPathValid (nothing changes for existing configs). A
-- parameterised path must ALSO satisfy the rules that keep patterns safe by construction:
--   * the FIRST segment is STATIC - "/:x" would match "/_qs" and "/_edit", so refusing a
--     leading param (on top of qsUserPathValid's literal reserved-prefix refusal) makes
--     the reserved namespaces unreachable by any stored pattern BY CONSTRUCTION, not by a
--     runtime check somebody could forget;
--   * every param has a name, [A-Za-z0-9_] only - the name becomes a {{param.NAME}}
--     template token, so it must never carry template/markup metacharacters;
--   * no name repeats - a duplicate would silently shadow the first capture.
-- Pure; golden: user_pattern_valid().
function qsUserPatternValid pPath
   local tSavedID, tSeg, tIdx, tName, tSeen, tCh, tN
   if not qsUserPathValid(pPath) then
      return false
   end if
   if not qsRouteHasParams(pPath) then
      return true                              -- a plain exact path: already fully vetted
   end if
   put "" into tSeen
   put 0 into tIdx
   put the itemDelimiter into tSavedID
   set the itemDelimiter to "/"
   repeat for each item tSeg in pPath
      add 1 to tIdx
      if char 1 of tSeg is not ":" then
         next repeat
      end if
      -- item 1 is the empty text before the leading "/" (qsUserPathValid guarantees the
      -- path is absolute), so item 2 is the FIRST real segment - the one that must stay
      -- static for the reserved namespaces to be unreachable
      if tIdx is 2 then
         set the itemDelimiter to tSavedID
         return false
      end if
      put char 2 to -1 of tSeg into tName
      if tName is empty then
         set the itemDelimiter to tSavedID
         return false                          -- ":" alone names nothing
      end if
      repeat for each char tCh in tName
         put charToNum(tCh) into tN
         if not ((tN >= 48 and tN <= 57) or (tN >= 65 and tN <= 90) \
               or (tN >= 97 and tN <= 122) or tCh is "_") then
            set the itemDelimiter to tSavedID
            return false
         end if
      end repeat
      -- duplicate capture name, compared FOLDED on purpose: qsRouteMatch files each
      -- capture under its name as an ARRAY KEY, which folds (engine note 2.7), so :id and
      -- :ID are one capture and the second would silently shadow the first. The engine's
      -- `among` folded here already; toLower makes the golden and the interpreter agree.
      if toLower(tName) is among the lines of tSeen then
         set the itemDelimiter to tSavedID
         return false
      end if
      put toLower(tName) & return after tSeen
   end repeat
   set the itemDelimiter to tSavedID
   return true
end qsUserPatternValid

-- Match one STORED pattern against a decoded request path. Split both on "/" and compare
-- pairwise: a static segment must equal the request's; a :param segment captures any ONE
-- nonempty segment (a param can never span a "/" - the request path was urlDecoded before
-- routing, so an encoded %2F is already a real separator and splits). A trailing slash is
-- significant on both sides (checked up front, which also keeps the engine's
-- trailing-delimiter item counting and the golden's split() in agreement). Returns the
-- captured name -> value array on a match, or "no" - callers test `is an array`, and only
-- ever call this on paths qsRouteHasParams accepted (>= 1 param, so a match array is
-- never empty). BACKSTOP: refuses to match ANY pattern against a reserved (/_qs, /_edit)
-- request path. qsUserPatternValid already makes such a pattern unstorable (static first
-- segment + the literal reserved-prefix refusal), so this line should be unreachable -
-- it is defense in depth, and the golden pins it against a hostile pattern injected past
-- declaration. Pure; golden: route_match().
function qsRouteMatch pPattern, pPath
   local tSavedID, tPatSlash, tPathSlash, tCount, tI, tPatSeg, tPathSeg, tParams
   if qsHttpReservedPath(pPath) then
      return "no"
   end if
   put (the last char of pPattern is "/") into tPatSlash
   put (the last char of pPath is "/") into tPathSlash
   if tPatSlash is not tPathSlash then
      return "no"
   end if
   put the itemDelimiter into tSavedID
   set the itemDelimiter to "/"
   put the number of items of pPattern into tCount
   if the number of items of pPath is not tCount then
      set the itemDelimiter to tSavedID
      return "no"
   end if
   repeat with tI = 1 to tCount
      put item tI of pPattern into tPatSeg
      put item tI of pPath into tPathSeg
      if char 1 of tPatSeg is ":" then
         if tPathSeg is empty then
            set the itemDelimiter to tSavedID
            return "no"                        -- a param never matches an empty segment
         end if
         put tPathSeg into tParams[char 2 to -1 of tPatSeg]
      else
         -- a static segment matches EXACTLY (qsSameText): bare `is` folded case and read
         -- "01" as "1", so /api/files/:n answered /API/FILES/x and /v/1/:x answered /v/01/x
         if not qsSameText(tPatSeg, tPathSeg) then
            set the itemDelimiter to tSavedID
            return "no"
         end if
      end if
   end repeat
   set the itemDelimiter to tSavedID
   return tParams
end qsRouteMatch

-- The stored PATTERN key that should serve pMethod + pPath, or empty. Exact keys are the
-- caller's fast path (a straight table hit); this arbitrates only the parameterised
-- routes. Deterministic when several patterns match one path: fewest params wins (most
-- literal = most specific), ties broken by the smallest key - array key iteration order
-- is not a contract, so the winner must never depend on it. The keys are qsRouteKey hex,
-- whose order is the byte order of "METHOD /path" (two hex digits per byte, 0-9 before
-- a-f), compared with a letter prefixed so `<` never reads a key as a number; the method
-- and path come from the entry, the method compared exactly (both sides upper case).
-- Pure over the route table; golden: user_route_find() (the same walk, over the keys as
-- a list).
function qsUserRouteFind pRoot, pMethod, pPath
   local tRootKey, tKey, tRoutePath, tBestKey, tBestCount, tCount
   put "" into tBestKey
   put -1 into tBestCount
   put qsRootKey(pRoot) into tRootKey
   repeat for each key tKey in sUserRoutes[tRootKey]
      if not qsSameText(sUserRoutes[tRootKey][tKey]["method"], pMethod) then
         next repeat
      end if
      put sUserRoutes[tRootKey][tKey]["path"] into tRoutePath
      if not qsRouteHasParams(tRoutePath) then
         next repeat                           -- exact routes are the caller's fast path
      end if
      if qsRouteMatch(tRoutePath, pPath) is not an array then
         next repeat
      end if
      put qsRouteParamCount(tRoutePath) into tCount
      if tBestKey is empty or tCount < tBestCount \
            or (tCount is tBestCount and ("k" & tKey) < ("k" & tBestKey)) then
         put tKey into tBestKey
         put tCount into tBestCount
      end if
   end repeat
   return tBestKey
end qsUserRouteFind

-- Drop bytes that could break out of one response-header line (CR/LF/NUL/other controls)
-- from a user-supplied header VALUE. Pure; golden: sanitize_header_value().
function qsSanitizeHeaderValue pVal
   local tOut, tCh
   put "" into tOut
   repeat for each char tCh in pVal
      if charToNum(tCh) >= 32 then
         put tCh after tOut
      end if
   end repeat
   return tOut
end qsSanitizeHeaderValue

-- Keep only RFC token chars in a user-supplied header NAME (letters, digits, "-"). Pure;
-- golden: sanitize_header_name().
function qsSanitizeHeaderName pName
   local tOut, tCh, tN
   put "" into tOut
   repeat for each char tCh in pName
      put charToNum(tCh) into tN
      if (tN >= 48 and tN <= 57) or (tN >= 65 and tN <= 90) \
            or (tN >= 97 and tN <= 122) or tCh is "-" then
         put tCh after tOut
      end if
   end repeat
   return tOut
end qsSanitizeHeaderName

-- Load a folder's routes exactly once (per-root cache), so a Tor folder share and a
-- clearweb share that are up at the same time never see each other's routes and neither
-- reparses on every request. A no-op unless JSON decoding is available.
command qsEnsureUserRoutes pRoot
   local tRootKey
   if pRoot is empty then
      exit qsEnsureUserRoutes
   end if
   put qsRootKey(pRoot) into tRootKey
   if sUserRoutesLoaded[tRootKey] is "true" then
      exit qsEnsureUserRoutes
   end if
   put "true" into sUserRoutesLoaded[tRootKey]
   if not sHasJson then
      exit qsEnsureUserRoutes
   end if
   qsLoadUserRoutes pRoot
end qsEnsureUserRoutes

-- Read + parse + validate <root>/.qsroutes.json into sUserRoutes (through qsUserRouteStore).
-- EVERY step is guarded (read/decode, the JSON parse, and each route) so a malformed config
-- disables just this feature - never the server, never the request that triggered the load.
-- Each route becomes a descriptor: kind ("body"/"file"/"redirect"), status, ctype,
-- body|file|location, an optional template flag, and a newline-separated block of
-- already-sanitised header lines.
command qsLoadUserRoutes pRoot
   local tFile, tText, tData, tList, tI, tRoute, tCount, tErr
   local tMethod, tPath, tDesc, tHkey, tHval, tHname, tHlow, tStat, tHdrs, tRootKey
   put pRoot & "/" & kUserRoutesFile into tFile
   if there is no file tFile then
      exit qsLoadUserRoutes
   end if
   put "" into tText
   try
      open file tFile for binary read
      if the result is not empty then
         exit qsLoadUserRoutes
      end if
      read from file tFile for kUserRoutesFileMax  -- bounded: this is config, not payload
      put textDecode(it, "UTF-8") into tText
      close file tFile
   catch tErr
      try
         close file tFile
      catch tErr
      end try
      exit qsLoadUserRoutes
   end try
   try
      put JSONToArray(tText) into tData
   catch tErr
      qsLog ("Ignoring " & kUserRoutesFile & ": not valid JSON.")
      exit qsLoadUserRoutes
   end try
   if tData["routes"] is not an array then
      exit qsLoadUserRoutes
   end if
   put tData["routes"] into tList
   put the number of elements of tList into tCount
   if tCount > kUserRoutesMax then
      put kUserRoutesMax into tCount
   end if
   repeat with tI = 1 to tCount
      try
         put tList[tI] into tRoute
         if tRoute is not an array then
            next repeat
         end if
         if tRoute["method"] is an array or tRoute["path"] is an array then
            next repeat
         end if
         put toUpper(qsTrim(tRoute["method"])) into tMethod
         if tMethod is empty then
            put "GET" into tMethod
         end if
         if not qsHttpMethodValid(tMethod) then
            next repeat                       -- a method is a token: no space, CR or LF
         end if
         put tRoute["path"] into tPath
         if not qsUserPatternValid(tPath) then
            next repeat                       -- exact rules AND the :param pattern rules
         end if
         put empty into tDesc
         if tRoute["redirect"] is not empty and tRoute["redirect"] is not an array then
            put "redirect" into tDesc["kind"]
            put qsSanitizeHeaderValue(tRoute["redirect"]) into tDesc["location"]
            if tDesc["location"] is empty then
               next repeat                       -- a redirect with no Location is meaningless
            end if
            put tRoute["status"] into tStat
            if not (tStat is 301 or tStat is 302 or tStat is 303 or tStat is 307 or tStat is 308) then
               put 302 into tStat
            end if
            put tStat into tDesc["status"]
         else if tRoute["file"] is not empty and tRoute["file"] is not an array then
            if qsHasDotSegment(tRoute["file"]) then
               next repeat                          -- a file route must not reach a hidden dotfile
            end if                                  -- (.qsroutes.json/.git/.env stay invisible, as
                                                    --  they are to the static pipeline)
            put "file" into tDesc["kind"]
            put tRoute["file"] into tDesc["file"]   -- confined to pRoot at serve time (qsEditSafePath)
            if tRoute["type"] is not empty and tRoute["type"] is not an array then
               put qsSanitizeHeaderValue(tRoute["type"]) into tDesc["ctype"]
            end if                                  -- empty ctype -> derive from the file extension
         else
            put "body" into tDesc["kind"]
            if tRoute["body"] is an array then
               next repeat                          -- a non-scalar body is malformed: skip
            end if
            put tRoute["body"] into tDesc["body"]
            if the number of bytes in tDesc["body"] > kUserBodyMax then
               next repeat                          -- oversized inline body: skip
            end if
            if tRoute["type"] is not empty and tRoute["type"] is not an array then
               put qsSanitizeHeaderValue(tRoute["type"]) into tDesc["ctype"]
            else
               put "text/plain; charset=utf-8" into tDesc["ctype"]
            end if
            put tRoute["status"] into tStat
            if tStat is not an integer or tStat < 100 or tStat > 599 then
               put 200 into tStat
            end if
            put tStat into tDesc["status"]
            if tRoute["template"] is "true" then
               put "true" into tDesc["template"]    -- opt-in {{...}} substitution on the body
            end if
         end if
         put "" into tHdrs
         if tRoute["cors"] is "true" then
            put "Access-Control-Allow-Origin: *" & return after tHdrs
            put "true" into tDesc["cors"]        -- also answer the CORS preflight (OPTIONS)
         end if
         if tRoute["headers"] is an array then
            repeat for each key tHkey in tRoute["headers"]
               if tRoute["headers"][tHkey] is an array then
                  next repeat
               end if
               put qsSanitizeHeaderName(tHkey) into tHname
               put toLower(tHname) into tHlow
               -- deny framing / hop-by-hop / server-owned headers so a route can never
               -- desync keep-alive or split a response (request-smuggling class)
               if tHname is empty or tHlow is "content-length" or tHlow is "transfer-encoding" \
                     or tHlow is "connection" or tHlow is "content-type" or tHlow is "content-range" \
                     or tHlow is "location" or tHlow is "host" or tHlow is "date" then
                  next repeat
               end if
               put qsSanitizeHeaderValue(tRoute["headers"][tHkey]) into tHval
               if tHval is not empty then
                  put tHname & ": " & tHval & return after tHdrs
               end if
            end repeat
         end if
         put tHdrs into tDesc["headers"]
         qsUserRouteStore pRoot, tMethod, tPath, tDesc   -- last write wins on a duplicate key
      catch tErr
         -- a malformed route is skipped, never fatal to the load or the request
      end try
   end repeat
   put qsRootKey(pRoot) into tRootKey
   if the number of elements of sUserRoutes[tRootKey] > 0 then
      qsLog ("Loaded " & the number of elements of sUserRoutes[tRootKey] & " custom API route(s) from " & kUserRoutesFile & ".")
   end if
end qsLoadUserRoutes

-- File one VALIDATED user route (qsLoadUserRoutes did the vetting) into sUserRoutes under
-- its case-exact keys: qsRootKey(pRoot), then qsRouteKey(pMethod, pPath). The descriptor
-- takes its readable method and path along (the keys are hex) and, for a :param pattern,
-- the "pattern" flag that keeps it OFF the exact-key fast path: a request whose literal
-- path IS the pattern text still goes through the matcher and gets its captures. A
-- duplicate key replaces the earlier route (last write wins); two paths that differ only
-- in case are two routes now, where the folded key merged them and kept the FIRST
-- spelling with the LAST descriptor. The one writer of the table, so the execution gate
-- fills it through here rather than guessing its shape.
command qsUserRouteStore pRoot, pMethod, pPath, pDesc
   put toUpper(pMethod) into pDesc["method"]
   put pPath into pDesc["path"]
   if qsRouteHasParams(pPath) then
      put "true" into pDesc["pattern"]
   end if
   put pDesc into sUserRoutes[qsRootKey(pRoot)][qsRouteKey(pMethod, pPath)]
end qsUserRouteStore

-- The CRLF-terminated extra-header block for a user route (its stored newline-separated,
-- already-sanitised header lines).
function qsUserRouteExtra pDesc
   local tCrlf, tLine, tOut
   put (numToChar(13) & numToChar(10)) into tCrlf
   put "" into tOut
   repeat for each line tLine in pDesc["headers"]
      if tLine is not empty then
         put tLine & tCrlf after tOut
      end if
   end repeat
   return tOut
end qsUserRouteExtra

-- Guarded entry point (mirrors qsHttpDispatch): a throw inside a user route becomes a clean
-- 500 rather than a hung stream / aborted keep-alive connection.
command qsUserRouteDispatch pConn, pDesc, pRequest, pRoot
   local tErr
   try
      qsUserRouteServe pConn, pDesc, pRequest, pRoot
   catch tErr
      qsHttpReply pConn, 500, "text/plain; charset=utf-8", "Route error."
   end try
end qsUserRouteDispatch

-- Serve a matched user route, transport-neutral: a redirect, a file from the folder
-- (Range-aware, confined by qsEditSafePath), or a canned body (optionally templated). Body
-- and redirect go through the keep-alive-aware text sender with the route's sanitised
-- extra headers; a file goes through the streaming file server with a type override.
command qsUserRouteServe pConn, pDesc, pRequest, pRoot
   local tKind, tId, tExtra, tStatus, tCrlf, tBody, tDisk
   put (numToChar(13) & numToChar(10)) into tCrlf
   put char 1 to 2 of pConn into tKind         -- "ox" or "cw"
   put char 4 to -1 of pConn into tId
   put qsUserRouteExtra(pDesc) into tExtra
   if pDesc["kind"] is "redirect" then
      -- re-base a folder-absolute Location onto the mount this request rode in under
      -- (the /<token>/ capability prefix over a web link; empty at the Tor root, where
      -- the path is already right). Emitting it verbatim was the token-mount redirect
      -- hole: /go/gallery -> "/gallery" escaped the mount and the token gate refused
      -- the redirected request. The static trailing-slash redirect already got this
      -- right by reusing the raw tokened path; user routes only know app-relative
      -- paths, hence the explicit re-prefix.
      put ("Location: " & qsMountLocation(pDesc["location"], pRequest["__mount"]) & tCrlf) & tExtra into tExtra
      put pDesc["status"] & space & qsHttpReason(pDesc["status"]) into tStatus
      if tKind is "ox" then
         qsFsSendText tId, tStatus, "text/plain; charset=utf-8", "", tExtra
      else
         qsCwSendText tId, tStatus, "text/plain; charset=utf-8", "", tExtra
      end if
      exit qsUserRouteServe
   end if
   if pDesc["kind"] is "file" then
      put qsEditSafePath(pRoot, pDesc["file"]) into tDisk    -- confine to the shared folder
      if tDisk is empty or there is no file tDisk then
         qsHttpReply pConn, 404, "text/plain; charset=utf-8", "Not found."
         exit qsUserRouteServe
      end if
      if tKind is "ox" then
         qsFsServeFile tId, tDisk, tDisk, pRequest, pDesc["ctype"], tExtra
      else
         qsCwServeFile tId, tDisk, tDisk, pRequest, pDesc["ctype"], tExtra
      end if
      exit qsUserRouteServe
   end if
   put pDesc["body"] into tBody
   if pDesc["template"] is "true" then
      put qsRenderTemplate(tBody, pRequest, pDesc["ctype"]) into tBody
   end if
   put pDesc["status"] & space & qsHttpReason(pDesc["status"]) into tStatus
   if tKind is "ox" then
      qsFsSendText tId, tStatus, pDesc["ctype"], tBody, tExtra
   else
      qsCwSendText tId, tStatus, pDesc["ctype"], tBody, tExtra
   end if
end qsUserRouteServe

-- Re-base a user-route redirect Location onto the mount the request was served under.
-- Only a FOLDER-ABSOLUTE path ("/gallery") is rewritten, and only when a mount exists:
-- an external URL ("http://...", "https://...", or the scheme-relative "//host/...")
-- points off-host on purpose, and a relative path already resolves against the tokened
-- request URL in the browser, so both pass through verbatim. The "//" test must come
-- before the "/" prefixing or a scheme-relative URL would be corrupted into
-- "/<token>//host/...". Pure; golden: mount_location().
function qsMountLocation pLocation, pMount
   if pMount is empty then
      return pLocation                    -- Tor root (or no mount): nothing to re-base
   end if
   if char 1 of pLocation is not "/" then
      return pLocation                    -- relative path or scheme URL: leave verbatim
   end if
   if char 1 to 2 of pLocation is "//" then
      return pLocation                    -- scheme-relative external URL, not a folder path
   end if
   return pMount & pLocation
end qsMountLocation

-- Substitute {{...}} tokens in a route body with request context, ESCAPED for the response
-- content-type (JSON-escape for a json type, HTML-escape for html, else control-stripped) so
-- a reflected value can never break the response. No code runs. The method/path/query/param
-- tokens are pure and mirrored by render_template() in the golden; {{now}}/{{date}} read the
-- clock.
function qsRenderTemplate pText, pRequest, pCtype
   local tOut, tRest, tOpen, tClose, tTok
   put "" into tOut
   put pText into tRest
   repeat
      put offset("{{", tRest) into tOpen
      if tOpen is 0 then
         put tRest after tOut
         exit repeat
      end if
      put char 1 to (tOpen - 1) of tRest after tOut       -- literal text before the token
      put char (tOpen + 2) to -1 of tRest into tRest
      put offset("}}", tRest) into tClose
      if tClose is 0 then
         put "{{" & tRest after tOut                       -- unterminated: emit literally
         exit repeat
      end if
      put char 1 to (tClose - 1) of tRest into tTok
      put char (tClose + 2) to -1 of tRest into tRest
      put qsTemplateEscape(qsTemplateValue(qsTrim(tTok), pRequest), pCtype) after tOut
      if the number of bytes in tOut > kRenderMax then
         return char 1 to kRenderMax of tOut     -- bounded: never build an unbounded string
      end if
   end repeat
   return tOut
end qsRenderTemplate

-- Resolve one template token to its (unescaped) value. Unknown tokens resolve to empty.
-- {{param.NAME}} reads the :param captures qsHttpTryRoutes stashed in __params (the
-- server-owned pseudo-field namespace a client can never set); a missing capture is empty,
-- exactly like an absent query value. The value is escaped by qsTemplateEscape at the
-- substitution site, same as every other token - a param is hostile input.
function qsTemplateValue pTok, pRequest
   if pTok is "method" then
      return pRequest["__method"]
   else if pTok is "path" then
      return pRequest["__path"]
   else if pTok is "now" then
      return the seconds
   else if pTok is "date" then
      return qsHttpDate(the seconds)
   else if pTok begins with "query." then
      return qsQueryParam(pRequest["__query"], char 7 to -1 of pTok)
   else if pTok begins with "param." then
      return pRequest["__params"][char 7 to -1 of pTok]
   end if
   return ""
end qsTemplateValue

-- Escape a substituted value for the response body's content-type. Pure; golden: it is the
-- security core of templating (a reflected query value must never inject JSON/HTML/controls).
-- DEFAULT-DENY: only a json type gets JSON-escaping; EVERY other type is HTML-escaped. That is
-- deliberate - a markup / active type the author might pick (image/svg+xml, text/xml,
-- application/javascript) that got only control-stripping would still execute a reflected
-- <script>. HTML-escaping neutralises < > & " ' for every text type; on an inert text/plain
-- body it is merely cosmetic (a literal "<" shows as "&lt;"), never a correctness hazard. A
-- value in a URL/JS-code position is still an author footgun escaping cannot fix (see the docs).
function qsTemplateEscape pVal, pCtype
   if pCtype contains "json" then
      return qsJsonEscape(pVal)
   end if
   return qsFsHtmlEscape(pVal)                  -- html/xml/svg/js/plain/unknown: escape markup
end qsTemplateEscape

-- ============================================================================
-- THE LIVE WEB EDITOR (Phase C). LAN-ONLY, password-gated, OFF by default. See the
-- editor state locals up top for the trust model. Its routes are registered once in
-- qsStart and are always present; every one gates on qsEditReachable first, so a Tor
-- visitor or a public clearweb peer just gets a 404 and never learns an editor exists.
-- SodiumXT (sx*) is required for the password - without it the editor cannot be enabled
-- (it fails closed). Writes are confined to the served folder by qsEditSafePath.
-- ----------------------------------------------------------------------------

-- Is this connection from the local network (so it MAY reach the editor)? The only
-- trustworthy signal is the TCP peer address the engine hands us, which a remote
-- attacker cannot forge across the internet - NEVER a request header. Tor (ox:) is by
-- definition remote, so it is always refused. For clearweb (cw:) the connection token
-- carries the accepted-socket id "<ip>:<port>"; the peer ip is up to the first colon.
function qsEditIsLocal pConn
   local tKind, tId, tIp, tSavedID, tA, tB
   put char 1 to 3 of pConn into tKind
   if tKind is not "cw:" then
      return false                    -- Tor, and anything unexpected: not local
   end if
   put char 4 to -1 of pConn into tId
   if tId begins with "::1" then
      return true                     -- IPv6 loopback ("::1:<port>")
   end if
   -- The rest assumes an IPv4 "<ip>:<port>" peer id (what OXT's TCP listener yields on a
   -- LAN). A globally-routable IPv6 peer (2xxx.., fe80.., fc00..) has a non-numeric first
   -- field, so it falls through to false = REMOTE - a safe default. IPv6 LAN peers other
   -- than loopback are therefore not recognised as local (refused, never wrongly allowed).
   put the itemDelimiter into tSavedID
   set the itemDelimiter to ":"
   put item 1 of tId into tIp         -- "<ip>:<port>[|n]" -> the ip
   set the itemDelimiter to "."
   put item 1 of tIp into tA
   put item 2 of tIp into tB
   set the itemDelimiter to tSavedID
   if tA is not a number then
      return false
   end if
   -- Deliberately STRICTER than qsIsPrivateIp: a true LAN / loopback only. Carrier-NAT
   -- space (100.64/10) is the ISP's SHARED range, not your home network, so it is NOT
   -- treated as local for the editor - even though qsIsPrivateIp (used only to decide
   -- whether to SHOW an internet link) accepts it. Loopback 127/8, RFC-1918 10/8 +
   -- 172.16-31/12 + 192.168/16, and link-local 169.254/16 are the local ranges.
   if tA is 10 or tA is 127 then
      return true
   end if
   if tA is 192 and tB is 168 then
      return true
   end if
   if tA is 169 and tB is 254 then
      return true
   end if
   if tA is 172 and tB is a number and tB >= 16 and tB <= 31 then
      return true
   end if
   return false
end qsEditIsLocal

-- The disk root the editor may read/write: the CURRENTLY-shared clearweb FOLDER. A
-- single-file share or no active folder share -> empty (editing unavailable). Editing
-- is tied to the clearweb folder server because that is the only surface a LAN browser
-- can reach.
function qsEditServedRoot
   if sCwActive is "true" and sCwKind is "folder" then
      return sCwRoot
   end if
   return ""
end qsEditServedRoot

-- Is the editor even reachable for this connection? It must be ENABLED, SodiumXT must
-- be present, there must be a served folder, AND the peer must be local. The outer
-- gate: when false the route answers 404 (invisible to the caller), never hinting an
-- editor could exist.
function qsEditReachable pConn
   if sEditOn is not "true" then
      return false
   end if
   if not sCanEncrypt then
      return false
   end if
   if qsEditServedRoot() is empty then
      return false
   end if
   return qsEditIsLocal(pConn)
end qsEditReachable

-- Does pKey open the edit verifier (proving the login password was correct)? Mirrors
-- qsKeyOpensVerifier; a wrong key makes sxSecretBoxOpen throw, which we catch as false.
function qsEditKeyOpens pKey
   local tOut, tErr
   if sEditVerify is empty then
      return false
   end if
   try
      put sxSecretBoxOpen(sEditVerify, pKey) into tOut
   catch tErr
      return false
   end try
   return (textDecode(tOut, "ASCII") is kEditVerify)
end qsEditKeyOpens

-- Is this request authorised to EDIT? Reachable (enabled + local + served folder) AND
-- carrying the current session token in the x-edit-token header. The token is minted
-- only by a correct-password login, so this is the write gate.
function qsEditAuthed pConn, pRequest
   if not qsEditReachable(pConn) then
      return false
   end if
   if sEditSession is empty then
      return false
   end if
   -- As TEXT, a letter on each side, exactly as qsCwServe's capability gate
   -- (gotcha 21): bare `is` compares two number-like texts as NUMBERS (suite
   -- engine note 2.11), so on a session whose hex token reads as
   -- digits-e-digits and overflows, an `x-edit-token: 1e999` header would
   -- have passed this WRITE gate. Found by the family checker's check 23
   -- (2026-09-25), which the capability-gate sweep had missed.
   return (("t" & pRequest["x-edit-token"]) is ("t" & sEditSession))
end qsEditAuthed

-- Enable the editor with a login password. Derives an Argon2id key from the password +
-- a fresh random salt, seals a known marker under it as the verifier, and stores salt +
-- verifier (never the password or the key). Any existing session is invalidated, so
-- changing the password forces a re-login. Requires SodiumXT; returns "" on success or
-- an error string. KDF params (opslimit "2", interactive memory) match the share-code
-- path - keep them identical across the demo.
function qsEditEnable pPassword
   local tSalt, tKey, tErr
   if not sCanEncrypt then
      return "The live editor needs SodiumXT (org.openxtalk.library.sodium) for its password. Install it, then try again."
   end if
   if pPassword is empty then
      return "Set an edit password first."
   end if
   try
      put sxRandomBytes(16) into tSalt
      put sxPwHash(textEncode(pPassword, "UTF-8"), tSalt, 32, "2", sxPwMemInteractive()) into tKey
      put sxSecretBox(textEncode(kEditVerify, "ASCII"), tKey) into sEditVerify
   catch tErr
      return ("Could not set up the editor: " & tErr)
   end try
   put tSalt into sEditSalt
   put "" into sEditSession            -- force a fresh login under the new password
   put empty into sEditFails           -- a new password clears any brute-force throttle
   put empty into sEditLastMs
   put "true" into sEditOn
   return ""
end qsEditEnable

-- The LAN editor URL, logged when the editor is on AND a folder is web-shared (a single
-- file or no clearweb folder means there is nothing to edit yet - say so instead).
command qsEditShowLink
   if sEditOn is not "true" then
      exit qsEditShowLink
   end if
   if qsEditServedRoot() is empty then
      qsLog "Editing is armed - it becomes reachable once you share a FOLDER via web link (not a single file)."
      exit qsEditShowLink
   end if
   if sCwLanIp is empty then
      qsLog ("Editor: open http://YOUR-LAN-IP:" & sCwPort & "/" & sCwToken & "/_edit on a device on this network.")
   else
      qsLog ("Editor: open http://" & sCwLanIp & ":" & sCwPort & "/" & sCwToken & "/_edit on this network.")
   end if
end qsEditShowLink

-- Disable the editor and forget everything about it: no session, no salt, no verifier.
command qsEditDisable
   put "false" into sEditOn
   put "" into sEditSalt
   put "" into sEditVerify
   put "" into sEditSession
   put empty into sEditFails
   put empty into sEditLastMs
end qsEditDisable

-- The peer IP a throttle keys on. The editor is clearweb-only (Tor is refused earlier),
-- so this is the accepted-socket ip; Tor/unknown -> empty (no per-peer throttle bucket).
function qsEditPeerIp pConn
   if char 1 to 3 of pConn is "cw:" then
      return qsCwPeer(char 4 to -1 of pConn)
   end if
   return ""
end qsEditPeerIp

-- How many ms this peer must STILL wait before another login attempt is allowed. The
-- first kEditFreeTries failures are free; after that the required gap doubles each failure
-- (kEditLockBaseMs, capped at kEditLockCapMs). Returns 0 to allow the attempt now. Pure;
-- mirrored by edit_login_wait() in the golden.
function qsEditLoginWait pFails, pLastMs, pNowMs
   local tExp, tNeed, tElapsed
   if pFails is not an integer or pFails < kEditFreeTries then
      return 0
   end if
   put pFails - kEditFreeTries into tExp
   if tExp > 20 then
      put 20 into tExp                    -- bound the exponent; kEditLockCapMs caps it anyway
   end if
   put kEditLockBaseMs * (2 ^ tExp) into tNeed
   if tNeed > kEditLockCapMs then
      put kEditLockCapMs into tNeed
   end if
   if pLastMs is not an integer then
      return 0
   end if
   put pNowMs - pLastMs into tElapsed
   if tElapsed < 0 then
      put 0 into tElapsed                  -- clock went backwards: never wait more than tNeed
   end if
   if tElapsed >= tNeed then
      return 0
   end if
   return tNeed - tElapsed
end qsEditLoginWait

-- POST /_edit/login : the request body is the candidate password (raw UTF-8 bytes). On
-- a correct password we mint a NEW random session token (invalidating any prior one)
-- and return it as plain text for the browser to keep and send back in x-edit-token. A
-- wrong password -> 401, with no hint about which half was wrong. A per-peer brute-force
-- throttle is applied BEFORE the Argon2id hash, so a flood cannot even spin up the KDF.
command qsEditLoginRoute pConn, pRequest
   local tPass, tKey, tErr, tToken, tIp, tFails, tNow, tWait, tRetry
   if not qsEditReachable(pConn) then
      qsHttpReply pConn, 404, "text/plain; charset=utf-8", "Not found."
      exit qsEditLoginRoute
   end if
   put qsEditPeerIp(pConn) into tIp
   put the milliseconds into tNow
   -- a streak gone quiet past the window is forgiven, so an honest user is never stuck
   if tIp is not empty and sEditLastMs[tIp] is an integer \
         and (tNow - sEditLastMs[tIp]) > kEditFailWindowMs then
      put 0 into sEditFails[tIp]
   end if
   put sEditFails[tIp] into tFails
   if tFails is not an integer then
      put 0 into tFails
   end if
   put qsEditLoginWait(tFails, sEditLastMs[tIp], tNow) into tWait
   if tWait > 0 then
      -- Retry-After (whole seconds, rounded up) so a well-behaved client waits exactly long
      -- enough instead of hammering; matches the human-readable delay in the body.
      put (tWait div 1000 + 1) into tRetry
      qsHttpReply pConn, 429, "text/plain; charset=utf-8", \
         ("Too many attempts. Try again in " & tRetry & "s."), \
         ("Retry-After: " & tRetry & numToChar(13) & numToChar(10))
      exit qsEditLoginRoute
   end if
   put textDecode(pRequest["__body"], "UTF-8") into tPass
   if tPass is empty then
      qsHttpReply pConn, 400, "text/plain; charset=utf-8", "Missing password."
      exit qsEditLoginRoute
   end if
   try
      put sxPwHash(textEncode(tPass, "UTF-8"), sEditSalt, 32, "2", sxPwMemInteractive()) into tKey
   catch tErr
      qsHttpReply pConn, 500, "text/plain; charset=utf-8", "Login failed."
      exit qsEditLoginRoute
   end try
   if not qsEditKeyOpens(tKey) then
      if tIp is not empty then
         add 1 to sEditFails[tIp]           -- record the failure for the throttle
         put tNow into sEditLastMs[tIp]
      end if
      qsHttpReply pConn, 401, "text/plain; charset=utf-8", "Wrong password."
      exit qsEditLoginRoute
   end if
   if tIp is not empty then
      put 0 into sEditFails[tIp]             -- a correct password clears this peer's streak
      delete variable sEditLastMs[tIp]
   end if
   put qsMakeToken(kEditTokenBytes) into tToken
   put tToken into sEditSession
   qsHttpReply pConn, 200, "text/plain; charset=utf-8", tToken
end qsEditLoginRoute

-- Uniform refusal for an authenticated editor API: 404 when the editor is not even
-- reachable for this caller (keep it invisible), 401 when it IS reachable but the
-- request has no valid session (the browser should re-login).
command qsEditDeny pConn
   if qsEditReachable(pConn) then
      qsHttpReply pConn, 401, "text/plain; charset=utf-8", "Not logged in."
   else
      qsHttpReply pConn, 404, "text/plain; charset=utf-8", "Not found."
   end if
end qsEditDeny

-- One URL-decoded query-string value, or empty. Splits on & (as lines) then = (as
-- items) using DIFFERENT delimiters so neither loop rescans the other's separator -
-- no mid-loop delimiter change (an xTalk footgun).
function qsQueryParam pQuery, pName
   local tLine, tSavedID, tSavedLD, tRet
   put "" into tRet
   put the lineDelimiter into tSavedLD
   put the itemDelimiter into tSavedID
   set the lineDelimiter to "&"
   set the itemDelimiter to "="
   repeat for each line tLine in pQuery
      if item 1 of tLine is pName then
         if the number of items of tLine >= 2 then
            put qsUrlText(item 2 to -1 of tLine) into tRet
         end if
         exit repeat
      end if
   end repeat
   set the lineDelimiter to tSavedLD
   set the itemDelimiter to tSavedID
   return tRet
end qsQueryParam

-- GET /_edit : the editor page itself. Reachable (enabled + local + served folder)
-- callers get the self-contained HTML; everyone else gets a 404. The page carries the
-- login form, so it needs no session yet.
command qsEditPageRoute pConn, pRequest
   if not qsEditReachable(pConn) then
      qsHttpReply pConn, 404, "text/plain; charset=utf-8", "Not found."
      exit qsEditPageRoute
   end if
   qsHttpReply pConn, 200, "text/html; charset=utf-8", qsEditHtml()
end qsEditPageRoute

-- GET /_edit/api/list : newline-separated relative paths of every file under the
-- served folder (forward slashes). Auth required.
command qsEditListRoute pConn, pRequest
   if not qsEditAuthed(pConn, pRequest) then
      qsEditDeny pConn
      exit qsEditListRoute
   end if
   qsHttpReply pConn, 200, "text/plain; charset=utf-8", qsEditFileList(qsEditServedRoot())
end qsEditListRoute

-- GET /_edit/api/read?path=REL : the file's bytes as text/plain (UTF-8). Auth
-- required; the path is confined to the served root by qsEditSafePath, and a file
-- bigger than the editor cap is refused (a browser textarea is for text/code).
command qsEditReadRoute pConn, pRequest
   local tRel, tDisk, tData
   if not qsEditAuthed(pConn, pRequest) then
      qsEditDeny pConn
      exit qsEditReadRoute
   end if
   put qsQueryParam(pRequest["__query"], "path") into tRel
   put qsEditSafePath(qsEditServedRoot(), tRel) into tDisk
   if tDisk is empty then
      qsHttpReply pConn, 400, "text/plain; charset=utf-8", "Bad path."
      exit qsEditReadRoute
   end if
   if there is no file tDisk then
      qsHttpReply pConn, 404, "text/plain; charset=utf-8", "No such file."
      exit qsEditReadRoute
   end if
   put "" into tData
   open file tDisk for binary read
   if the result is not empty then
      qsHttpReply pConn, 500, "text/plain; charset=utf-8", "Could not open the file."
      exit qsEditReadRoute
   end if
   -- read in chunks and stop the moment we cross the cap (avoids reading a huge file
   -- twice just to size it; a browser textarea is for text/code, not big binaries)
   repeat
      read from file tDisk for 65536
      if it is empty then
         exit repeat
      end if
      put it after tData
      if the number of bytes in tData > kEditMaxFileBytes then
         close file tDisk
         qsHttpReply pConn, 413, "text/plain; charset=utf-8", "This file is too large to edit in the browser."
         exit qsEditReadRoute
      end if
   end repeat
   close file tDisk
   qsHttpReply pConn, 200, "text/plain; charset=utf-8", tData
end qsEditReadRoute

-- PUT /_edit/api/write?path=REL : replace (or create) the file with the request body.
-- Auth required; qsEditSafePath confines the target to the served root. The body is
-- already bounded by kFsMaxReq at the transport, and we re-check the editor cap.
command qsEditWriteRoute pConn, pRequest
   local tRel, tDisk, tBody, tErr
   if not qsEditAuthed(pConn, pRequest) then
      qsEditDeny pConn
      exit qsEditWriteRoute
   end if
   put qsQueryParam(pRequest["__query"], "path") into tRel
   put qsEditSafePath(qsEditServedRoot(), tRel) into tDisk
   if tDisk is empty then
      qsHttpReply pConn, 400, "text/plain; charset=utf-8", "Bad path."
      exit qsEditWriteRoute
   end if
   -- refuse CREATING a hidden (dot-leading) file or folder: those are invisible to the folder
   -- listing and to visitors, so writing one is a footgun, and a nested dotfolder could house a
   -- server-significant dotfile (e.g. .qsroutes.json). This also rejects a trailing "." segment
   -- (which qsEditParentDirs would otherwise mis-treat as a folder). Editing an EXISTING dotfile
   -- via /_edit is unchanged; only creating a new hidden PATH is blocked.
   if qsEditHidden(tRel) then
      qsHttpReply pConn, 400, "text/plain; charset=utf-8", "Hidden (dot) paths cannot be written through the editor."
      exit qsEditWriteRoute
   end if
   if there is a folder tDisk then
      qsHttpReply pConn, 409, "text/plain; charset=utf-8", "That path is a folder."
      exit qsEditWriteRoute
   end if
   put pRequest["__body"] into tBody
   if the number of bytes in tBody > kEditMaxFileBytes then
      qsHttpReply pConn, 413, "text/plain; charset=utf-8", "That file is too large to save through the editor."
      exit qsEditWriteRoute
   end if
   -- a save may target a folder that does not exist yet (e.g. assets/uploads/...):
   -- create the missing parent levels first, so uploads can organise themselves
   qsEditEnsureFolders qsEditServedRoot(), tRel
   -- REPLACE the file wholesale, without leaning on what `open file ... for binary
   -- write` does to a longer existing file. Until 2026-09-24 this comment said it does
   -- NOT truncate here (overwriting from offset 0 and keeping any longer tail); the
   -- LiveCode reference and engine source say it DOES, and no run has settled it on OXT
   -- (engine note 6.14). Delete first - the same guard qsEncryptFile uses - which is
   -- right under both readings, so the saved bytes are exactly the new content.
   if there is a file tDisk then
      delete file tDisk
   end if
   open file tDisk for binary write
   if the result is not empty then
      qsHttpReply pConn, 500, "text/plain; charset=utf-8", "Could not open the file for writing."
      exit qsEditWriteRoute
   end if
   write tBody to file tDisk
   put the result into tErr
   close file tDisk
   if tErr is not empty then
      qsHttpReply pConn, 500, "text/plain; charset=utf-8", ("Write failed: " & tErr)
      exit qsEditWriteRoute
   end if
   add 1 to sEditGen             -- a live edit invalidates every weak ETag -> caches revalidate
   qsHttpReply pConn, 200, "text/plain; charset=utf-8", "Saved."
end qsEditWriteRoute

-- PUT /_edit/api/append?path=REL : append the request body to the file (created if absent).
-- The chunked half of an UPLOAD: a client sends the FIRST slice to /_edit/api/write (which
-- creates/truncates) and every further slice here, so a file bigger than the per-request
-- transport cap (kFsMaxReq) arrives in bounded pieces - the download path's fixed-slice
-- discipline, in reverse. Auth required; the path is confined by qsEditSafePath; the file's
-- TOTAL size is capped by kEditMaxUploadBytes (each slice is already capped by kFsMaxReq).
command qsEditAppendRoute pConn, pRequest
   local tRel, tDisk, tBody, tErr, tSize
   if not qsEditAuthed(pConn, pRequest) then
      qsEditDeny pConn
      exit qsEditAppendRoute
   end if
   put qsQueryParam(pRequest["__query"], "path") into tRel
   put qsEditSafePath(qsEditServedRoot(), tRel) into tDisk
   if tDisk is empty then
      qsHttpReply pConn, 400, "text/plain; charset=utf-8", "Bad path."
      exit qsEditAppendRoute
   end if
   if qsEditHidden(tRel) then             -- no creating/growing a hidden path (see qsEditWriteRoute)
      qsHttpReply pConn, 400, "text/plain; charset=utf-8", "Hidden (dot) paths cannot be written through the editor."
      exit qsEditAppendRoute
   end if
   if there is a folder tDisk then
      qsHttpReply pConn, 409, "text/plain; charset=utf-8", "That path is a folder."
      exit qsEditAppendRoute
   end if
   put pRequest["__body"] into tBody
   -- qsFileSize returns empty for an ABSENT file (fine: the first slice starts from 0) but ALSO
   -- for an existing-but-unsizable one (unreadable, or beyond the 8 GiB size-probe ceiling).
   -- Treat only a genuinely absent file as size 0; refuse when a file exists but cannot be
   -- measured, so the total-size cap is never silently under-counted.
   put qsFileSize(tDisk) into tSize
   if tSize is empty then
      if there is a file tDisk then
         qsHttpReply pConn, 409, "text/plain; charset=utf-8", "Could not size the existing file to check the upload cap."
         exit qsEditAppendRoute
      end if
      put 0 into tSize
   end if
   if tSize + (the number of bytes in tBody) > kEditMaxUploadBytes then
      qsHttpReply pConn, 413, "text/plain; charset=utf-8", "That upload is too large."
      exit qsEditAppendRoute
   end if
   qsEditEnsureFolders qsEditServedRoot(), tRel
   open file tDisk for binary append
   if the result is not empty then
      qsHttpReply pConn, 500, "text/plain; charset=utf-8", "Could not open the file for appending."
      exit qsEditAppendRoute
   end if
   write tBody to file tDisk
   put the result into tErr
   close file tDisk
   if tErr is not empty then
      qsHttpReply pConn, 500, "text/plain; charset=utf-8", ("Append failed: " & tErr)
      exit qsEditAppendRoute
   end if
   add 1 to sEditGen             -- growing a file invalidates its weak ETag too
   qsHttpReply pConn, 200, "text/plain; charset=utf-8", "Appended."
end qsEditAppendRoute

-- POST /_edit/api/delete?path=REL : delete ONE file. Auth required; the path is confined by
-- qsEditSafePath; a folder is refused (the dangerous verb is deliberately file-only and
-- non-recursive - removing a tree stays a job for the machine's own file manager).
command qsEditDeleteRoute pConn, pRequest
   local tRel, tDisk
   if not qsEditAuthed(pConn, pRequest) then
      qsEditDeny pConn
      exit qsEditDeleteRoute
   end if
   put qsQueryParam(pRequest["__query"], "path") into tRel
   put qsEditSafePath(qsEditServedRoot(), tRel) into tDisk
   if tDisk is empty then
      qsHttpReply pConn, 400, "text/plain; charset=utf-8", "Bad path."
      exit qsEditDeleteRoute
   end if
   if there is a folder tDisk then
      qsHttpReply pConn, 409, "text/plain; charset=utf-8", "That path is a folder."
      exit qsEditDeleteRoute
   end if
   if there is no file tDisk then
      qsHttpReply pConn, 404, "text/plain; charset=utf-8", "No such file."
      exit qsEditDeleteRoute
   end if
   delete file tDisk
   if the result is not empty then
      qsHttpReply pConn, 500, "text/plain; charset=utf-8", "Could not delete the file."
      exit qsEditDeleteRoute
   end if
   add 1 to sEditGen             -- the file is gone: revalidations must not 304 a ghost
   qsHttpReply pConn, 200, "text/plain; charset=utf-8", "Deleted."
end qsEditDeleteRoute

-- The chain of PARENT folders (forward-slash relative paths, one per line, outermost first)
-- that must exist before REL can be created: "a/b/c.png" -> "a" then "a/b"; a root-level
-- file -> empty. The leaf (the file) is the LAST segment AFTER dropping empty and "." segments,
-- so it matches qsEditSafePath's own leaf exactly - a trailing "/", "/.", or "//" can never turn
-- the real leaf into a folder (which would make the write open a directory and fail). Pure;
-- golden: edit_parent_dirs(). Call it only on a path qsEditSafePath has already accepted.
function qsEditParentDirs pRel
   local tRel, tSeg, tClean, tCur, tOut, tSavedID, tCount, tI
   put pRel into tRel
   replace "\" with "/" in tRel
   put the itemDelimiter into tSavedID
   set the itemDelimiter to "/"
   put "" into tClean                       -- the real segments (empties and "." dropped)
   repeat for each item tSeg in tRel
      if tSeg is not empty and tSeg is not "." then
         put tSeg & return after tClean
      end if
   end repeat
   set the itemDelimiter to tSavedID
   if the last char of tClean is return then
      delete the last char of tClean
   end if
   put the number of lines of tClean into tCount
   put "" into tOut
   put "" into tCur
   put 0 into tI
   repeat for each line tSeg in tClean
      add 1 to tI
      if tI is tCount then
         exit repeat                        -- the last real segment is the file itself
      end if
      if tCur is empty then
         put tSeg into tCur
      else
         put tCur & "/" & tSeg into tCur
      end if
      put tCur & return after tOut
   end repeat
   if the last char of tOut is return then
      delete the last char of tOut
   end if
   return tOut
end qsEditParentDirs

-- Create any missing parent folders for REL under pRoot. Confined by construction:
-- qsEditParentDirs only recombines REL's own vetted segments (REL already passed
-- qsEditSafePath - no "..", ":", or control bytes survive to here). A no-op when
-- every level exists; a create failure surfaces as the caller's open-for-write 500.
command qsEditEnsureFolders pRoot, pRel
   local tLine, tDir
   repeat for each line tLine in qsEditParentDirs(pRel)
      if tLine is empty then
         next repeat
      end if
      put pRoot & "/" & tLine into tDir
      if there is no folder tDir then
         create folder tDir
      end if
   end repeat
end qsEditEnsureFolders

-- Every file under pRoot, as newline-separated forward-slash relative paths. Recursion
-- is depth-bounded (kEditMaxDepth) so a directory symlink loop cannot run away.
function qsEditFileList pRoot
   return qsEditListDir(pRoot, "", 0)
end qsEditFileList

function qsEditListDir pRoot, pRel, pDepth
   local tSaved, tFiles, tFolders, tName, tOut, tChildRel, tDiskDir
   put "" into tOut
   if pRel is empty then
      put pRoot into tDiskDir
   else
      put pRoot & "/" & pRel into tDiskDir
   end if
   put the defaultFolder into tSaved
   set the defaultFolder to tDiskDir
   put the files into tFiles
   put the folders into tFolders
   set the defaultFolder to tSaved
   repeat for each line tName in tFiles
      if tName is empty then
         next repeat
      end if
      if pRel is empty then
         put tName & return after tOut
      else
         put pRel & "/" & tName & return after tOut
      end if
   end repeat
   if pDepth >= kEditMaxDepth then
      return tOut
   end if
   repeat for each line tName in tFolders
      if tName is "." or tName is ".." or tName is empty then
         next repeat
      end if
      if pRel is empty then
         put tName into tChildRel
      else
         put pRel & "/" & tName into tChildRel
      end if
      put qsEditListDir(pRoot, tChildRel, pDepth + 1) after tOut
   end repeat
   return tOut
end qsEditListDir

-- The self-contained editor page: no external assets (CSP/offline safe), all HTML
-- attributes single-quoted and all JS single-quoted so the string never needs a double
-- quote. The JS derives its API base from location.pathname (which ends in /_edit,
-- token prefix and all), logs in for a session token, lists files, and reads/saves via
-- plain-text endpoints so there is no JSON to parse.
function qsEditHtml
   return ("<!doctype html><html><head><meta charset='utf-8'>" & \
      "<meta name='viewport' content='width=device-width,initial-scale=1'>" & \
      "<title>No Cloud Quick Share Live Editor</title><style>" & \
      "*{box-sizing:border-box}body{margin:0;font-family:system-ui,-apple-system,sans-serif;color:#1c2430;background:#fff;height:100vh;display:flex;flex-direction:column}" & \
      "#bar{padding:.6em .9em;border-bottom:1px solid #e5e8ee;display:flex;gap:.8em;align-items:baseline;flex:0 0 auto}" & \
      "#bar b{font-size:1.05em}#msg{font-size:.85em}.muted{color:#8a909a}" & \
      "#login{max-width:24em;margin:3em auto;padding:0 1em}#login input{width:100%;padding:.5em;font-size:1em;margin:.4em 0}" & \
      "#app{flex:1 1 auto;display:flex;min-height:0}" & \
      "#files{flex:0 0 15em;overflow:auto;border-right:1px solid #e5e8ee;padding:.4em}" & \
      "#files .f{padding:.3em .4em;font-size:.86em;cursor:pointer;border-radius:4px;word-break:break-all}" & \
      "#files .f:hover{background:#eef2f8}#files .f.on{background:#2c5aa0;color:#fff}" & \
      "#pane{flex:1 1 auto;display:flex;flex-direction:column;min-width:0}" & \
      "#tools{padding:.4em;display:flex;gap:.4em;border-bottom:1px solid #e5e8ee}" & \
      "#tools input{flex:1 1 auto;padding:.4em;font-family:ui-monospace,monospace}" & \
      "button{padding:.4em .8em;cursor:pointer;border:1px solid #b9c1cd;background:#f6f8fb;border-radius:5px}button:hover{background:#eef2f8}" & \
      "#ed{flex:1 1 auto;width:100%;border:0;padding:.7em;font-family:ui-monospace,SFMono-Regular,Consolas,monospace;font-size:.9em;resize:none;outline:none;line-height:1.45}" & \
      "@media(prefers-color-scheme:dark){body{background:#12151a;color:#dfe4ea}#bar,#files,#tools{border-color:#2a2f38}" & \
      "#files .f:hover{background:#20242c}#tools input,#ed{background:#12151a;color:#dfe4ea}" & \
      "button{background:#20242c;color:#dfe4ea;border-color:#39404b}button:hover{background:#2a2f38}}" & \
      "</style></head><body>" & \
      "<div id='bar'><b>No Cloud Quick Share Live Editor</b><span id='msg' class='muted'>LAN-only. Changes are written to the shared folder.</span></div>" & \
      "<div id='login'><p>This folder is shared live. Enter the edit password to make changes.</p>" & \
      "<input id='pw' type='password' placeholder='edit password' autofocus>" & \
      "<button id='unlock'>Unlock</button></div>" & \
      "<div id='app' style='display:none'><div id='files'></div>" & \
      "<div id='pane'><div id='tools'>" & \
      "<input id='path' placeholder='path/to/file.html' spellcheck='false'>" & \
      "<button id='save'>Save</button><button id='new'>New</button><button id='reload'>Refresh</button></div>" & \
      "<textarea id='ed' spellcheck='false' placeholder='Select a file on the left, or type a path and Save to create one.'></textarea>" & \
      "</div></div>" & \
      "<script>(function(){" & \
      "var base=location.pathname.slice(0,location.pathname.lastIndexOf('/_edit'))+'/_edit';" & \
      "var token='';var cur='';" & \
      "var msg=document.getElementById('msg');" & \
      "function say(t){msg.textContent=t;}" & \
      "function api(p,o){o=o||{};o.headers=o.headers||{};if(token)o.headers['x-edit-token']=token;return fetch(base+p,o);}" & \
      "function unlock(){var pw=document.getElementById('pw').value;" & \
      "fetch(base+'/login',{method:'POST',body:pw}).then(function(r){if(!r.ok){say('Login failed. Check the password.');return null;}return r.text();})" & \
      ".then(function(t){if(!t)return;token=t;document.getElementById('login').style.display='none';document.getElementById('app').style.display='flex';list();})" & \
      ".catch(function(){say('Network error.');});}" & \
      "function list(){api('/api/list').then(function(r){return r.text();}).then(function(t){" & \
      "var box=document.getElementById('files');box.innerHTML='';var n=0;" & \
      "t.split('\n').forEach(function(name){name=name.trim();if(!name)return;n++;" & \
      "var d=document.createElement('div');d.className='f';d.textContent=name;" & \
      "d.onclick=function(){open1(name);};box.appendChild(d);});" & \
      "say(n+' file(s). Click one to edit.');}).catch(function(){say('Could not list files.');});}" & \
      "function mark(name){var fs=document.getElementById('files').children;for(var i=0;i<fs.length;i++){fs[i].className=(fs[i].textContent===name)?'f on':'f';}}" & \
      "function open1(name){api('/api/read?path='+encodeURIComponent(name)).then(function(r){if(!r.ok){say('Could not open '+name);return null;}return r.text();})" & \
      ".then(function(t){if(t===null)return;cur=name;document.getElementById('path').value=name;document.getElementById('ed').value=t;mark(name);say('Editing '+name);});}" & \
      "function save(){var p=document.getElementById('path').value.trim();if(!p){say('Enter a file path first.');return;}" & \
      "api('/api/write?path='+encodeURIComponent(p),{method:'PUT',body:document.getElementById('ed').value}).then(function(r){" & \
      "return r.text().then(function(t){if(r.ok){say('Saved '+p);if(p!==cur){cur=p;list();}}else{say('Save failed: '+t);}});}).catch(function(){say('Network error.');});}" & \
      "function newFile(){cur='';document.getElementById('path').value='';document.getElementById('ed').value='';mark('');document.getElementById('path').focus();say('New file - type a path, then Save.');}" & \
      "document.getElementById('unlock').onclick=unlock;" & \
      "document.getElementById('pw').addEventListener('keydown',function(e){if(e.key==='Enter')unlock();});" & \
      "document.getElementById('save').onclick=save;" & \
      "document.getElementById('new').onclick=newFile;" & \
      "document.getElementById('reload').onclick=list;" & \
      "})();</script></body></html>")
end qsEditHtml

-- Tor prologue: the transport-specific front of the serve pipeline. Tor hands us a pre-parsed
-- request and always closes the stream, so there is no keep-alive decision and no capability
-- token - the onion root IS the share. Decode, guard (traversal / control / unframeable), log,
-- then hand off to the SHARED route + static pipeline (appPath = the whole decoded path, since
-- Tor serves at the folder root). Mirrored by qsCwServe's prologue.
command qsFsServePath pStream, pHeaders
   local tRaw, tPath, tConn
   put pHeaders["__method"] into sFsMethod[pStream]   -- a HEAD reply must carry no body (qsFsSendText)
   put pHeaders["__path"] into tRaw          -- still %xx-encoded; used for the redirect Location
   put qsFsPath(tRaw) into tPath             -- real chars for disk mapping
   -- traversal guard AFTER decoding, before any disk touch AND before route dispatch
   if tPath contains ".." then
      qsFsSendText pStream, "403 Forbidden", "text/plain; charset=utf-8", "Forbidden."
      exit qsFsServePath
   end if
   if qsPathHasControl(tPath) then
      qsFsSendText pStream, "400 Bad Request", "text/plain; charset=utf-8", "Bad request."
      exit qsFsServePath
   end if
   -- unframeable request: a chunked body or conflicting Content-Lengths would
   -- desync body extraction, so refuse before any route sees it (mirrors qsCwServe)
   if pHeaders["transfer-encoding"] contains "chunked" or pHeaders["__dupcl"] is "true" then
      qsFsSendText pStream, "400 Bad Request", "text/plain; charset=utf-8", "Unsupported request framing."
      exit qsFsServePath
   end if
   qsAccessLog "via Tor", pHeaders["__method"], tPath
   -- shared pipeline: a dynamic/user route answers first, else the static GET/HEAD pipeline. Use
   -- the Tor share's OWN root (not qsShareRoot(), which would pick a concurrent clearweb folder).
   put ("ox:" & pStream) into tConn
   qsHttpTryRoutes tConn, tPath, sActiveShare["root"], pHeaders
   if the result is "true" then
      exit qsFsServePath
   end if
   qsHttpServeStatic tConn, tPath, tRaw, sActiveShare["root"], pHeaders
end qsFsServePath

-- The path a Tor visitor asked for: decoded, with "/" for "\", and ANCHORED at the share's
-- root. The disk path is the root's text with this behind it, and the root carries no
-- slash at its end, so a raw client's target with no leading "/" (`GET -old/x HTTP/1.1`)
-- named a SIBLING folder whose name begins with the share's, "/home/u/Site" & "-old/x",
-- and was given its files. No browser sends one. PURE; pinned in the golden (fs_path).
function qsFsPath pRaw
   local tPath
   put qsUrlText(pRaw) into tPath
   replace "\" with "/" in tPath
   if char 1 of tPath is not "/" then
      put "/" before tPath
   end if
   return tPath
end qsFsPath

-- Response headers added to EVERYTHING we serve (both transports), as CRLF-terminated
-- lines: identify the server, forbid MIME sniffing (safer when hosting untrusted-looking
-- files), and - because the folder can be edited live - tell the browser to revalidate
-- rather than serve a stale cached copy. Four privacy/safety headers ride along for an app
-- whose whole point is not leaking:
--   * Referrer-Policy: no-referrer  - a page served here never leaks its own URL (a Tor .onion
--       address or a capability-token web link) to anywhere it links out to.
--   * X-Frame-Options: DENY         - the page cannot be framed, so it cannot be clickjacked;
--       these pages are meant to be visited directly, never embedded.
--   * X-Robots-Tag: noindex, nofollow - a temporary share link is not for search engines; keep
--       it out of the index (a deliberate default for a share tool - flip it if you host a
--       public site over a web link and WANT it crawled).
--   * Permissions-Policy: browsing-topics=() - opt every response out of the browser's ad-topics
--       (FLoC successor) sampling; nothing here needs it, and a no-cloud app should not feed it.
function qsHttpExtraHeaders
   local tCrlf, tDate, tOut
   put (numToChar(13) & numToChar(10)) into tCrlf
   put "Server: No Cloud Quick Share" & tCrlf into tOut
   -- `the seconds` is UTC epoch, so qsHttpDate needs no timezone conversion. A blank
   -- (should not happen) simply omits the Date line rather than sending a broken one.
   put qsHttpDate(the seconds) into tDate
   if tDate is not empty then
      put "Date: " & tDate & tCrlf after tOut
   end if
   put "X-Content-Type-Options: nosniff" & tCrlf & "Cache-Control: no-cache" & tCrlf after tOut
   put "Referrer-Policy: no-referrer" & tCrlf & "X-Frame-Options: DENY" & tCrlf after tOut
   put "X-Robots-Tag: noindex, nofollow" & tCrlf & "Permissions-Policy: browsing-topics=()" & tCrlf after tOut
   return tOut
end qsHttpExtraHeaders

-- A filename safe to drop into a Content-Disposition quoted-string: printable ASCII
-- only, no quote/backslash/control byte (so we never need RFC 5987 encoding). Empty in
-- -> "download".
function qsSafeFilename pName
   local tOut, tCh, tN
   put "" into tOut
   -- by codepoints: charToNum answers 63, a "?", for every letter this system's own
   -- character set does not have, so an emoji went into the header (observed 2026-12-24)
   repeat for each codepoint tCh in pName
      put codepointToNum(tCh) into tN
      if tN >= 32 and tN <= 126 and tCh is not quote and tCh is not "\" then
         put tCh after tOut
      end if
   end repeat
   if tOut is empty then
      return "download"
   end if
   return tOut
end qsSafeFilename

-- Content-Disposition so a saved file keeps its REAL name (not the URL token): "inline"
-- by default (a browser still renders html/img/pdf in place), upgraded to "attachment"
-- (force a download) when the request carries ?dl. CRLF-terminated. Transport-neutral.
function qsHttpDisposition pForMime, pHeaders
   local tName, tKind, tCrlf, tLeaf, tWhole
   put (numToChar(13) & numToChar(10)) into tCrlf
   put qsFsLeaf(pForMime) into tLeaf
   put qsSafeFilename(tLeaf) into tName
   put empty into tWhole
   if qsQueryParam(pHeaders["__query"], "dl") is not empty then
      put "attachment" into tKind
   else
      put "inline" into tKind
   end if
   -- a name with other than plain letters goes along a second time, whole, in the form
   -- browsers prefer (RFC 6266, RFC 5987)
   if tName is not tLeaf and tLeaf is not empty then
      put "; filename*=UTF-8''" & qsFsPathEncode(tLeaf) into tWhole
   end if
   return ("Content-Disposition: " & tKind & "; filename=" & quote & tName & quote & tWhole & tCrlf)
end qsHttpDisposition

-- The WEAK validator (ETag) for a file response: W/"<size>-<seed>-<gen>". We cannot cheaply
-- read a per-file modification time on this engine, so the ETag changes on every signal the
-- server CAN see: the byte size, the per-launch seed (a restart never revalidates a stale
-- same-size copy), and the edit generation (any editor write bumps it). Weak because it is not a
-- byte-hash; that is correct for conditional GET, where the match is always same-URL. Pure;
-- golden: http_weak_etag().
function qsHttpWeakETag pSize, pSeed, pGen
   return "W/" & quote & pSize & "-" & pSeed & "-" & pGen & quote
end qsHttpWeakETag

-- The comparable core of one ETag token: drop an optional weak "W/" prefix and the surrounding
-- quotes, so two etags compare by value (RFC weak comparison). Pure; golden: etag_core().
function qsETagCore pTag
   local tOut
   put qsTrim(pTag) into tOut
   if char 1 to 2 of tOut is "W/" then
      delete char 1 to 2 of tOut
   end if
   put qsTrim(tOut) into tOut
   if char 1 of tOut is quote then
      delete char 1 of tOut
   end if
   if char -1 of tOut is quote then
      delete char -1 of tOut
   end if
   return tOut
end qsETagCore

-- Does an If-None-Match request header match our current ETag? "*" matches anything; otherwise
-- the header is a comma-list of etags and we weak-compare each (etags never contain a comma, so
-- a plain split is safe). Pure; golden: if_none_match().
function qsIfNoneMatch pHeader, pETag
   local tTok, tWant, tSavedID, tHit
   if pHeader is empty then
      return false
   end if
   if qsTrim(pHeader) is "*" then
      return true
   end if
   put qsETagCore(pETag) into tWant
   put false into tHit
   put the itemDelimiter into tSavedID
   set the itemDelimiter to comma
   repeat for each item tTok in pHeader
      if qsETagCore(tTok) is tWant then
         put true into tHit
         exit repeat
      end if
   end repeat
   set the itemDelimiter to tSavedID
   return tHit
end qsIfNoneMatch

-- The ONE file-response head decision, shared by both transport twins (the deep-dive's
-- Phase 2: qsFsServeFile and qsCwServeFile each carried this whole block verbatim, and
-- twin copies are exactly the drift class that once let keep-alive land on one
-- transport and not the other). Everything up to "which bytes do I write" is
-- transport-neutral: pick the Content-Type (a user "file" route may override it),
-- answer a matching If-None-Match with 304 (full requests only - a Range request
-- always serves bytes), refuse an unsatisfiable Range with 416, else assemble the
-- 200/206 head. Returns an array:
--   ["kind"]    "304" / "416" (terminal: write ["head"], close) or "serve"
--   ["head"]    the complete head text, through the blank line
--   ["status"]  "200 OK" / "206 Partial Content" (for the serve log line)
--   ["start"] / ["length"]   the byte window the pump must stream ("serve" only)
-- Every branch carries "Connection: close" unconditionally: a streamed body always
-- closes, and 304/416 are close-per-response on BOTH transports today (that is
-- as-built behavior kept byte-identical by this factoring, not a new decision).
-- Mirrored by http_file_head() in the golden, which pins the branch ONCE instead of
-- the twin copies being trusted twice.
function qsHttpFileHead pSize, pForMime, pHeaders, pTypeOverride, pExtra
   local tCrlf, tType, tETag, tRange, tStart, tEnd, tLen, tStatus, tHead, tSavedID, tOut
   put (numToChar(13) & numToChar(10)) into tCrlf
   put qsFsMime(pForMime) into tType
   if pTypeOverride is not empty then
      put pTypeOverride into tType
   end if
   -- Conditional GET: on a full (non-Range) request whose If-None-Match still matches
   -- our weak ETag, the client's cached copy is current -> 304 with no body
   -- (Cache-Control: no-cache already told it to revalidate, not to skip the cache).
   put qsHttpWeakETag(pSize, sHttpEtagSeed, sEditGen) into tETag
   if pHeaders["range"] is empty and qsIfNoneMatch(pHeaders["if-none-match"], tETag) then
      put ("HTTP/1.1 304 Not Modified" & tCrlf & "ETag: " & tETag & tCrlf) into tHead
      put qsHttpExtraHeaders() after tHead
      put pExtra after tHead
      put ("Connection: close" & tCrlf & tCrlf) after tHead
      put "304" into tOut["kind"]
      put tHead into tOut["head"]
      return tOut
   end if
   put qsFsParseRange(pHeaders["range"], pSize) into tRange
   if tRange is "unsatisfiable" then
      -- deliberately spartan, as both twins always sent it: no ETag, no extra block
      put ("HTTP/1.1 416 Range Not Satisfiable" & tCrlf & "Content-Range: bytes */" & pSize & tCrlf & \
         "Content-Length: 0" & tCrlf & "Connection: close" & tCrlf & tCrlf) into tHead
      put "416" into tOut["kind"]
      put tHead into tOut["head"]
      return tOut
   end if
   if tRange is empty then
      put 0 into tStart
      put (pSize - 1) into tEnd
      put "200 OK" into tStatus
   else
      put the itemDelimiter into tSavedID
      set the itemDelimiter to ","
      put item 1 of tRange into tStart
      put item 2 of tRange into tEnd
      set the itemDelimiter to tSavedID
      put "206 Partial Content" into tStatus
   end if
   put (tEnd - tStart + 1) into tLen
   put ("HTTP/1.1 " & tStatus & tCrlf & "Content-Type: " & tType & tCrlf & \
      "Accept-Ranges: bytes" & tCrlf & "ETag: " & tETag & tCrlf & "Content-Length: " & tLen & tCrlf) into tHead
   if tStatus begins with "206" then
      put ("Content-Range: bytes " & tStart & "-" & tEnd & "/" & pSize & tCrlf) after tHead
   end if
   put qsHttpExtraHeaders() after tHead
   put pExtra after tHead
   put qsHttpDisposition(pForMime, pHeaders) after tHead
   put ("Connection: close" & tCrlf & tCrlf) after tHead
   put "serve" into tOut["kind"]
   put tHead into tOut["head"]
   put tStatus into tOut["status"]
   put tStart into tOut["start"]
   put tLen into tOut["length"]
   return tOut
end qsHttpFileHead

-- The clearweb peer's IP, from the accepted-socket id "<ip>:<port>[|n]".
function qsCwPeer pSocketID
   local tIp, tSavedID
   put the itemDelimiter into tSavedID
   set the itemDelimiter to ":"
   put item 1 of pSocketID into tIp
   set the itemDelimiter to tSavedID
   return tIp
end qsCwPeer

-- A compact ACCESS-LOG line in the Activity panel, so you can SEE the server working:
-- who connected and what they asked for. pPeer is an IP (clearweb) or "via Tor".
command qsAccessLog pPeer, pMethod, pPath
   qsLog (pPeer & "  " & toUpper(pMethod) & " " & pPath)
end qsAccessLog

-- Serve a file over Tor: size it, take the shared head plan (conditional GET / Range /
-- head assembly live in ONE place, qsHttpFileHead, for both transports), write the
-- head, then arm the pump. The file is NEVER read whole into memory.
-- pTypeOverride/pExtra (optional): a Content-Type override and extra CRLF-terminated header
-- lines, used by user "file" routes. Existing 4-arg callers leave both empty (no change).
command qsFsServeFile pStream, pDisk, pForMime, pHeaders, pTypeOverride, pExtra
   local tSize, tPlan
   put qsFileSize(pDisk) into tSize
   if tSize is empty then
      qsFsSendText pStream, "404 Not Found", "text/plain; charset=utf-8", "Not found."
      exit qsFsServeFile
   end if
   put qsHttpFileHead(tSize, pForMime, pHeaders, pTypeOverride, pExtra) into tPlan
   if tPlan["kind"] is not "serve" then
      -- a terminal mini-response (304 / 416): write the head, close, no pump
      oxWrite pStream, textEncode(tPlan["head"], "UTF-8")
      oxCloseStream pStream
      qsFsCleanup pStream
      exit qsFsServeFile
   end if
   oxWrite pStream, textEncode(tPlan["head"], "UTF-8")
   if the result is not empty then
      qsFsAbort pStream
      exit qsFsServeFile
   end if
   put qsFsLeaf(pForMime) into sFsTxName[pStream]
   qsLog "Serving " & quote & sFsTxName[pStream] & quote & " (" & qsBytes(tPlan["length"]) & ") over Tor - " & tPlan["status"]
   if pHeaders["__method"] is "HEAD" then
      oxCloseStream pStream
      qsFsCleanup pStream
      exit qsFsServeFile
   end if
   put pDisk into sFsTxPath[pStream]
   put tPlan["start"] into sFsTxPos[pStream]
   put tPlan["length"] into sFsTxRemaining[pStream]
   put the milliseconds into sFsTxDeadline[pStream]
   send ("qsFsPump " & pStream) to me in kOnionPumpTick milliseconds
end qsFsServeFile

-- One slice per tick. The file is opened/seeked/read/closed within this single tick
-- (no yield between), so concurrent downloads of the same file never share a cursor.
-- No writability gate (the false-stall lesson): pace on the timer + oxWrite's error.
command qsFsPump pStream
   local tWant, tSlice, tErr
   if sFsTxPath[pStream] is empty then
      exit qsFsPump
   end if
   put kOnionChunk into tWant
   if sFsTxRemaining[pStream] < tWant then
      put sFsTxRemaining[pStream] into tWant
   end if
   if tWant <= 0 then
      qsFsFinish pStream
      exit qsFsPump
   end if
   open file sFsTxPath[pStream] for binary read
   if the result is not empty then
      qsFsAbort pStream
      exit qsFsPump
   end if
   -- VERIFY (on-engine): `seek to N in file` sets the read cursor N bytes from the
   -- START (0-based), so the next read returns bytes [N..].
   seek to sFsTxPos[pStream] in file sFsTxPath[pStream]
   read from file sFsTxPath[pStream] for tWant
   put it into tSlice
   try
      close file sFsTxPath[pStream]
   catch tErr
   end try
   if tSlice is empty then
      qsFsFinish pStream
      exit qsFsPump
   end if
   oxWrite pStream, tSlice
   if the result is not empty then
      qsFsAbort pStream
      exit qsFsPump
   end if
   add (the number of bytes in tSlice) to sFsTxPos[pStream]
   subtract (the number of bytes in tSlice) from sFsTxRemaining[pStream]
   put the milliseconds into sFsTxDeadline[pStream]
   send ("qsFsPump " & pStream) to me in kOnionPumpTick milliseconds
end qsFsPump

command qsFsFinish pStream
   qsLog "Served " & quote & sFsTxName[pStream] & quote & " over Tor."
   oxCloseStream pStream
   qsFsCleanup pStream
end qsFsFinish

-- pExtra (optional): additional CRLF-terminated response header lines (e.g. "Allow: ...").
-- Existing callers pass four arguments, so pExtra is empty and the output is unchanged.
command qsFsSendText pStream, pStatus, pType, pBody, pExtra
   local tData, tHead, tCrlf, tBody
   put (numToChar(13) & numToChar(10)) into tCrlf
   put textEncode(pBody, "UTF-8") into tData
   put ("HTTP/1.1 " & pStatus & tCrlf & "Content-Type: " & pType & tCrlf & \
      "Content-Length: " & (the number of bytes in tData) & tCrlf) into tHead
   put qsHttpExtraHeaders() after tHead
   put pExtra after tHead
   put ("Connection: close" & tCrlf & tCrlf) after tHead
   -- a HEAD reply must report the accurate Content-Length a GET would return but send NO
   -- body. Unlike the clearweb twin this can never DESYNC anything - a Tor response always
   -- closes its stream, so there is no next response to mis-frame - so the cost of getting
   -- it wrong (as this handler did until 2026-08-17, while qsCwSendText had the test from
   -- the start) is a body pushed down an onion circuit for a client that discards it
   -- unread: wasted bandwidth on the slowest transport we have, plus a plain spec
   -- violation. It reached EVERY non-file Tor reply - listings, 404s, /_qs/info,
   -- /_qs/transparency, /_qs/routes and every user-route body. (The file path already
   -- handles HEAD in qsFsServeFile.)
   if sFsMethod[pStream] is "HEAD" then
      put "" into tBody
   else
      put tData into tBody
   end if
   oxWrite pStream, (textEncode(tHead, "UTF-8") & tBody)
   oxCloseStream pStream
   qsFsCleanup pStream
end qsFsSendText

command qsFsSendRedirect pStream, pLocation
   local tHead, tCrlf
   put (numToChar(13) & numToChar(10)) into tCrlf
   put ("HTTP/1.1 301 Moved Permanently" & tCrlf & "Location: " & pLocation & tCrlf & \
      "Content-Length: 0" & tCrlf & "Connection: close" & tCrlf & tCrlf) into tHead
   oxWrite pStream, textEncode(tHead, "UTF-8")
   oxCloseStream pStream
   qsFsCleanup pStream
end qsFsSendRedirect

command qsFsCleanup pStream
   delete variable sFsReq[pStream]
   delete variable sFsServed[pStream]
   delete variable sFsTxPath[pStream]
   delete variable sFsTxPos[pStream]
   delete variable sFsTxRemaining[pStream]
   delete variable sFsTxName[pStream]
   delete variable sFsTxDeadline[pStream]
   delete variable sFsMethod[pStream]
end qsFsCleanup

command qsFsAbort pStream
   oxCloseStream pStream
   qsFsCleanup pStream
end qsFsAbort

-- Idle watchdog per connection. No-ops once the connection is done/cleaned.
-- Keyed on sFsServed: that is "false"/"true" for the WHOLE life of a connection
-- and only goes empty when qsFsCleanup deletes it. The old sentinel (sFsReq
-- empty) could not tell "cleaned up" from "connected but silent", so a peer
-- that opened a stream and never sent a byte was NEVER reaped - the exact
-- slow-loris hold the watchdog exists to stop (the round-5 deep-dive bug).
command qsFsWatchdog pStream
   if sFsServed[pStream] is empty then
      exit qsFsWatchdog
   end if
   if (the milliseconds - sFsTxDeadline[pStream]) > kOnionSendTimeout then
      qsFsAbort pStream
      exit qsFsWatchdog
   end if
   send ("qsFsWatchdog " & pStream) to me in kOnionSendTimeout milliseconds
end qsFsWatchdog

-- Build the directory-listing page. Uses `the files` / `the folders` (the one-word
-- `the detailedFiles` is a misspelling of `the detailed files`: engine note 1.8). Names are
-- HTML-escaped and path-encoded; links are relative so a subfolder browses in.
-- Per-file sizes are omitted (`the detailed files` could give them cheaply; this
-- lister reads names only); the size is in each file's Content-Length.
-- The browsable directory page (used by BOTH transports). A card with a header
-- (folder icon + path + item-count pill), one rounded row per entry with a
-- type-coloured icon, and a brand footer. Per-file sizes are omitted on purpose (OXT
-- has no cheap size call - sizing every file would read each one just to draw a page);
-- each file's size is in its Content-Length. Rows are built first so the header can
-- show the final count.
function qsFsListing pDiskFolder, pUrlPath
   local tSaved, tFiles, tFolders, tName, tRows, tOut, tCount, tHeading, tBase, tSz
   put the defaultFolder into tSaved
   set the defaultFolder to pDiskFolder
   put the files into tFiles
   put the folders into tFolders
   set the defaultFolder to tSaved
   put pDiskFolder into tBase                -- for per-file sizing; ensure one trailing /
   if the last char of tBase is not "/" then
      put "/" after tBase
   end if
   -- present entries in a stable, case-insensitive A-Z order (the OS order is arbitrary)
   sort lines of tFolders ascending text by toLower(each)
   sort lines of tFiles ascending text by toLower(each)
   put "" into tRows
   put 0 into tCount
   if pUrlPath is not "/" then
      put "<li class='up'><a href='../'><svg class='ic'><use href='#i-up'/></svg><span class='nm'>Up a level</span></a></li>" after tRows
   end if
   repeat for each line tName in tFolders
      if tName is "." or tName is ".." or tName is empty then
         next repeat
      end if
      if char 1 of tName is "." then
         next repeat      -- hidden entries stay hidden (matches the 404 guard)
      end if
      put "<li class='dir t-dir'><a href='" & qsFsPathEncode(tName) & "/'>" & \
         "<svg class='ic'><use href='#i-dir'/></svg><span class='nm'>" & qsFsHtmlEscape(tName) & "</span></a></li>" after tRows
      add 1 to tCount
   end repeat
   repeat for each line tName in tFiles
      if tName is empty then
         next repeat
      end if
      if char 1 of tName is "." then
         next repeat      -- hidden entries stay hidden (matches the 404 guard)
      end if
      -- per-file size (cheap now: the O(log n) seek probe, not a full read)
      put qsSize(qsFileSize(tBase & tName)) into tSz
      put "<li class='file t-" & qsFsIcon(tName, false) & "'><a href='" & qsFsPathEncode(tName) & "'>" & \
         "<svg class='ic'><use href='#i-" & qsFsIcon(tName, false) & "'/></svg><span class='nm'>" & qsFsHtmlEscape(tName) & \
         "</span><span class='sz'>" & tSz & "</span></a></li>" after tRows
      add 1 to tCount
   end repeat
   if pUrlPath is "/" then
      put "Home" into tHeading
   else
      put qsFsHtmlEscape(pUrlPath) into tHeading
   end if
   put qsFsPageTop("Index of " & qsFsHtmlEscape(pUrlPath)) into tOut
   put qsFsIconSprite() after tOut
   put "<main class='card'><header class='hd'><svg class='fi'><use href='#i-dir'/></svg>" & \
      "<h1>" & tHeading & "</h1><span class='cnt'>" & tCount & " item(s)</span></header>" after tOut
   put "<ul class='fl'>" & tRows & "</ul>" after tOut
   put "<footer class='ft'><svg class='ic'><use href='#i-dl'/></svg>" & \
      "<span>Shared with <b>No Cloud Quick Share</b> - downloads resume if interrupted.</span></footer></main>" after tOut
   put qsFsPageBottom() after tOut
   return tOut
end qsFsListing

-- Classify a file (or folder) into an icon/colour type token used by the listing:
-- one of dir/img/vid/aud/code/doc/zip/pdf/file. Mirrors qsFsMime's extension families;
-- the extension is the last dot-item, lowercased. Item delimiter is saved + restored
-- around the whole lookup (it is set to '.' then ',' internally), with a SINGLE exit so
-- it can never leak. Pinned by fs_icon() in tests/fileserver_golden.py.
function qsFsIcon pName, pIsDir
   local tExtn, tSavedID, tType
   if pIsDir then
      return "dir"
   end if
   put "file" into tType
   put the itemDelimiter into tSavedID
   set the itemDelimiter to "."
   put toLower(the last item of pName) into tExtn
   set the itemDelimiter to ","
   if tExtn is among the items of "png,jpg,jpeg,gif,webp,svg,ico,avif,bmp,heic" then
      put "img" into tType
   else if tExtn is among the items of "mp4,m4v,webm,mov,mkv,avi" then
      put "vid" into tType
   else if tExtn is among the items of "mp3,ogg,oga,wav,flac,m4a,aac" then
      put "aud" into tType
   else if tExtn is among the items of "html,htm,css,js,mjs,json,xml,yml,yaml,wasm,map,ts,tsx,jsx,py,rb,go,rs,c,h,cpp,sh" then
      put "code" into tType
   else if tExtn is among the items of "txt,md,log,csv,doc,docx,rtf,odt" then
      put "doc" into tType
   else if tExtn is among the items of "zip,tar,gz,tgz,rar,7z,bz2,xz" then
      put "zip" into tType
   else if tExtn is "pdf" then
      put "pdf" into tType
   end if
   set the itemDelimiter to tSavedID
   return tType
end qsFsIcon

-- The icon set as a hidden inline SVG sprite (defined once per page; each row references
-- a symbol with <use>). Feather-style line icons; they inherit stroke + colour from the
-- .ic / .t-* CSS, so the same geometry recolours per type and adapts to dark mode.
function qsFsIconSprite
   return ("<svg xmlns='http://www.w3.org/2000/svg' width='0' height='0' style='position:absolute' aria-hidden='true'>" & \
      "<symbol id='i-dir' viewBox='0 0 24 24'><path d='M22 19a2 2 0 0 1-2 2H4a2 2 0 0 1-2-2V5a2 2 0 0 1 2-2h5l2 3h9a2 2 0 0 1 2 2z'/></symbol>" & \
      "<symbol id='i-file' viewBox='0 0 24 24'><path d='M13 2H6a2 2 0 0 0-2 2v16a2 2 0 0 0 2 2h12a2 2 0 0 0 2-2V9z'/><polyline points='13 2 13 9 20 9'/></symbol>" & \
      "<symbol id='i-img' viewBox='0 0 24 24'><rect x='3' y='3' width='18' height='18' rx='2'/><circle cx='8.5' cy='8.5' r='1.5'/><path d='M21 15l-5-5L5 21'/></symbol>" & \
      "<symbol id='i-vid' viewBox='0 0 24 24'><polygon points='23 7 16 12 23 17 23 7'/><rect x='1' y='5' width='15' height='14' rx='2'/></symbol>" & \
      "<symbol id='i-aud' viewBox='0 0 24 24'><path d='M9 18V5l12-2v13'/><circle cx='6' cy='18' r='3'/><circle cx='18' cy='16' r='3'/></symbol>" & \
      "<symbol id='i-code' viewBox='0 0 24 24'><polyline points='16 18 22 12 16 6'/><polyline points='8 6 2 12 8 18'/></symbol>" & \
      "<symbol id='i-doc' viewBox='0 0 24 24'><path d='M14 2H6a2 2 0 0 0-2 2v16a2 2 0 0 0 2 2h12a2 2 0 0 0 2-2V8z'/><polyline points='14 2 14 8 20 8'/><line x1='16' y1='13' x2='8' y2='13'/><line x1='16' y1='17' x2='8' y2='17'/></symbol>" & \
      "<symbol id='i-pdf' viewBox='0 0 24 24'><path d='M14 2H6a2 2 0 0 0-2 2v16a2 2 0 0 0 2 2h12a2 2 0 0 0 2-2V8z'/><polyline points='14 2 14 8 20 8'/><line x1='16' y1='13' x2='8' y2='13'/><line x1='16' y1='17' x2='8' y2='17'/></symbol>" & \
      "<symbol id='i-zip' viewBox='0 0 24 24'><path d='M21 8v13H3V8'/><rect x='1' y='3' width='22' height='5'/><line x1='10' y1='12' x2='14' y2='12'/></symbol>" & \
      "<symbol id='i-up' viewBox='0 0 24 24'><polyline points='9 14 4 9 9 4'/><path d='M20 20v-7a4 4 0 0 0-4-4H4'/></symbol>" & \
      "<symbol id='i-dl' viewBox='0 0 24 24'><path d='M21 15v4a2 2 0 0 1-2 2H5a2 2 0 0 1-2-2v-4'/><polyline points='7 10 12 15 17 10'/><line x1='12' y1='15' x2='12' y2='3'/></symbol>" & \
      "<symbol id='i-warn' viewBox='0 0 24 24'><circle cx='12' cy='12' r='10'/><line x1='12' y1='8' x2='12' y2='12'/><line x1='12' y1='16' x2='12.01' y2='16'/></symbol>" & \
      "</svg>")
end qsFsIconSprite

function qsFsNotFound pPath
   return (qsFsPageTop("Not found") & qsFsIconSprite() & \
      "<main class='card'><header class='hd'><svg class='fi' style='color:#dc2626'><use href='#i-warn'/></svg>" & \
      "<h1>Not found</h1></header><div class='msg'>There is nothing at " & qsFsHtmlEscape(pPath) & \
      " in this share.<br><br><a href='/'>Back to the top</a></div></main>" & qsFsPageBottom())
end qsFsNotFound

-- Single-page-app fallback (auto, no configuration). When a request does not resolve
-- to a real file or folder, and the served folder is a WEBSITE (has index.html at its
-- root), and the requested path looks like a client-side ROUTE (its last segment has
-- no ".", so it is not a missing asset such as app.js or logo.png), serve the root
-- index.html so the app's own router handles the route - the standard behaviour of a
-- static host for a SPA. Returns the index.html disk path, or empty for "send a real
-- 404". Safe: pRelPath already passed the ".." guard, and we serve a FIXED file (root
-- index.html), never a path-derived one, so there is no traversal here. A folder with
-- no root index.html is a plain file share and never falls back (returns empty). A
-- missing ASSET (a path whose leaf has an extension) always gets a real 404.
function qsSiteSpaTarget pRoot, pRelPath
   local tIndex, tLeaf, tSavedID, tRel
   put pRoot & "/index.html" into tIndex
   if there is no file tIndex then
      return ""
   end if
   put pRelPath into tRel
   replace "\" with "/" in tRel
   put the itemDelimiter into tSavedID
   set the itemDelimiter to "/"
   put the last item of tRel into tLeaf
   set the itemDelimiter to tSavedID
   if tLeaf contains "." then
      return ""
   end if
   return tIndex
end qsSiteSpaTarget

-- THE editor security linchpin. Resolve a browser-supplied relative path to an
-- absolute disk path *confined to the served root*, or return empty to refuse. It
-- rejects anything that could climb out or reach an absolute location before it
-- ever touches the disk: any ".." (dot-dot in any segment), any ":" (a Windows
-- drive or a scheme like http:), and any control byte (NUL / CR / LF / tab, which
-- could smuggle a second path or fool the OS). Then it rebuilds the path from clean
-- segments only - "" and "." are dropped, a bare ".." aborts - so the result is
-- always pRoot followed by ordinary names. Mirrored byte-for-byte by edit_safe_path
-- in tests/fileserver_golden.py, which pins ~20 adversarial vectors; change both
-- together or the confinement guarantee drifts. NOTE this is LEXICAL confinement: the
-- returned string is guaranteed under pRoot, but if the sharer placed a SYMLINK inside
-- the shared folder pointing elsewhere, the OS follows it on open. The editor never
-- CREATES links (a save always writes a regular file), so this is only reachable via a
-- link the sharer put there themselves - on a LAN-only, password-gated surface. Don't
-- share a folder containing links you would not want followed.
function qsEditSafePath pRoot, pRelPath
   local tRel, tSeg, tOut, tSavedID, tCh, tBad
   put pRelPath into tRel
   replace "\" with "/" in tRel
   if tRel contains ".." then
      return ""
   end if
   if tRel contains ":" then
      return ""
   end if
   put false into tBad
   repeat for each char tCh in tRel
      if charToNum(tCh) < 32 then
         put true into tBad
      end if
   end repeat
   if tBad then
      return ""
   end if
   put the itemDelimiter into tSavedID
   set the itemDelimiter to "/"
   put "" into tOut
   repeat for each item tSeg in tRel
      if tSeg is empty or tSeg is "." then
         next repeat
      end if
      if tSeg is ".." then
         set the itemDelimiter to tSavedID
         return ""
      end if
      put "/" & tSeg after tOut
   end repeat
   set the itemDelimiter to tSavedID
   if tOut is empty then
      return ""
   end if
   return pRoot & tOut
end qsEditSafePath

-- Would the editor write a hidden (dot-leading) file or folder? Read with the separators
-- qsEditSafePath writes with: it turns "\" into "/", so "\.env" and "sub\.hidden\x" are dot
-- paths too, which qsHasDotSegment alone took for one plain name. PURE; pinned in the
-- golden (edit_hidden).
function qsEditHidden pRel
   local tSegs
   put pRel into tSegs
   replace "\" with "/" in tSegs
   return qsHasDotSegment(tSegs)
end qsEditHidden

-- Shared page chrome. Single-quoted HTML attributes so the string literals never
-- contain a double quote. Light + dark, mobile-friendly, no external assets.
-- Shared page chrome (folder listing, 404, web-download-off). Single-quoted HTML
-- attributes so the string literal never needs a double quote. A centred card with a
-- gradient header, rounded rows, type-coloured icons, and a brand footer; light + dark,
-- mobile-friendly, fully self-contained (no external asset - required over Tor and CSP).
function qsFsPageTop pTitle
   return ("<!doctype html><html><head><meta charset='utf-8'>" & \
      "<meta name='viewport' content='width=device-width,initial-scale=1'>" & \
      "<title>" & pTitle & "</title><style>" & \
      "*{box-sizing:border-box}" & \
      "body{font-family:system-ui,-apple-system,sans-serif;margin:0;padding:2.2em 1em;color:#1c2430;background:#f4f6fa;-webkit-font-smoothing:antialiased}" & \
      ".card{max-width:52em;margin:0 auto;background:#fff;border:1px solid #e6e9f0;border-radius:14px;box-shadow:0 1px 3px rgba(20,30,50,.06),0 10px 34px rgba(20,30,50,.05);overflow:hidden}" & \
      ".hd{display:flex;align-items:center;gap:.7em;padding:1.05em 1.25em;border-bottom:1px solid #eef1f6;background:linear-gradient(180deg,#fbfcfe,#f5f8fc)}" & \
      ".hd .fi{width:26px;height:26px;color:#2c5aa0;flex:0 0 auto;fill:none;stroke:currentColor;stroke-width:1.9;stroke-linecap:round;stroke-linejoin:round}" & \
      ".hd h1{font-size:1.05em;margin:0;font-weight:640;letter-spacing:.2px;word-break:break-all}" & \
      ".hd .cnt{margin-left:auto;font-size:.76em;color:#5b6472;background:#eef2f8;border:1px solid #e2e8f2;padding:.18em .62em;border-radius:999px;white-space:nowrap}" & \
      "ul.fl{list-style:none;margin:0;padding:.4em}" & \
      "ul.fl li a{display:flex;align-items:center;gap:.72em;padding:.5em .72em;border-radius:9px;color:inherit;text-decoration:none;transition:background .12s}" & \
      "ul.fl li a:hover{background:#f1f5fb}" & \
      "ul.fl li .nm{flex:1 1 auto;min-width:0;overflow:hidden;text-overflow:ellipsis;white-space:nowrap}" & \
      "ul.fl li .sz{flex:0 0 auto;color:#8a909a;font-size:.85em;font-variant-numeric:tabular-nums;padding-left:1em}" & \
      "ul.fl li.dir .nm{font-weight:600;color:#2c5aa0}" & \
      "ul.fl li.up a{color:#8a909a}ul.fl li.up .nm{font-size:.9em}" & \
      ".ic{width:20px;height:20px;flex:0 0 auto;fill:none;stroke:currentColor;stroke-width:1.9;stroke-linecap:round;stroke-linejoin:round}" & \
      ".t-dir .ic{color:#e8a317}.t-img .ic{color:#22a06b}.t-vid .ic{color:#8b5cf6}.t-aud .ic{color:#ec4899}" & \
      ".t-code .ic{color:#3b82f6}.t-doc .ic{color:#64748b}.t-zip .ic{color:#b45309}.t-pdf .ic{color:#dc2626}.t-file .ic{color:#94a3b8}" & \
      ".ft{display:flex;align-items:center;gap:.5em;padding:.85em 1.25em;border-top:1px solid #eef1f6;background:#fafbfd;color:#8a909a;font-size:.82em}" & \
      ".ft .ic{width:15px;height:15px;color:#2c5aa0}.ft b{font-weight:600;color:#2c5aa0}" & \
      ".msg{padding:1.4em 1.25em;color:#5b6472;line-height:1.55}.msg a{color:#2c5aa0}" & \
      "@media(prefers-color-scheme:dark){" & \
      "body{background:#0e1116;color:#dfe4ea}" & \
      ".card{background:#161a20;border-color:#262c35;box-shadow:0 1px 3px rgba(0,0,0,.3),0 12px 38px rgba(0,0,0,.32)}" & \
      ".hd{background:linear-gradient(180deg,#1a1f26,#161a20);border-color:#242a33}" & \
      ".hd .fi{color:#7ea6e0}.hd .cnt{background:#20262f;border-color:#2b323c;color:#aab2bf}" & \
      "ul.fl li a:hover{background:#1e242c}ul.fl li.dir .nm{color:#7ea6e0}" & \
      ".ft{background:#141820;border-color:#242a33;color:#828a96}.ft .ic,.ft b{color:#7ea6e0}" & \
      ".msg{color:#aab2bf}.msg a{color:#7ea6e0}}" & \
      "</style></head><body>")
end qsFsPageTop

function qsFsPageBottom
   return "</body></html>"
end qsFsPageBottom

-- The leaf (basename) of a path, for the log.
function qsFsLeaf pPath
   local tOut, tSavedID
   put pPath into tOut
   replace "\" with "/" in tOut
   put the itemDelimiter into tSavedID
   set the itemDelimiter to "/"
   put the last item of tOut into tOut
   set the itemDelimiter to tSavedID
   return tOut
end qsFsLeaf

-- Parse a single HTTP byte-range against a known total. Returns "start,end"
-- (inclusive, 0-based), "" (no/ignored range -> whole file), or "unsatisfiable"
-- (valid but out of bounds -> 416). Matches tests/fileserver_golden.py.
function qsFsParseRange pRange, pTotal
   local tSpec, tStart, tEnd, tSavedID
   if pRange is empty then
      return ""
   end if
   if not (pRange begins with "bytes=") then
      return ""
   end if
   put char 7 to -1 of pRange into tSpec       -- after "bytes="
   if tSpec contains "," then
      return ""                                 -- multi-range: serve the whole file
   end if
   put the itemDelimiter into tSavedID
   set the itemDelimiter to "-"
   put item 1 of tSpec into tStart
   put item 2 of tSpec into tEnd
   set the itemDelimiter to tSavedID
   if tStart is empty then
      if tEnd is empty or tEnd is not an integer then
         return "unsatisfiable"
      end if
      put (pTotal - tEnd) into tStart
      if tStart < 0 then
         put 0 into tStart
      end if
      put (pTotal - 1) into tEnd
   else
      if tStart is not an integer then
         return "unsatisfiable"
      end if
      if tEnd is empty then
         put (pTotal - 1) into tEnd
      else if tEnd is not an integer then
         return "unsatisfiable"
      end if
   end if
   if tStart > tEnd or tStart < 0 or tStart >= pTotal then
      return "unsatisfiable"
   end if
   if tEnd >= pTotal then
      put (pTotal - 1) into tEnd
   end if
   return tStart & "," & tEnd
end qsFsParseRange

-- Map a file extension to a MIME type. Unknown -> octet-stream (the browser
-- downloads it); known media/text/image types render inline.
function qsFsMime pPath
   local tSavedID, tExtn
   put the itemDelimiter into tSavedID
   set the itemDelimiter to "."
   put toLower(the last item of pPath) into tExtn
   set the itemDelimiter to tSavedID
   if tExtn is "html" or tExtn is "htm" then
      return "text/html; charset=utf-8"
   else if tExtn is "css" then
      return "text/css; charset=utf-8"
   else if tExtn is "js" then
      return "application/javascript; charset=utf-8"
   else if tExtn is "json" then
      return "application/json; charset=utf-8"
   else if tExtn is "txt" or tExtn is "md" or tExtn is "log" then
      return "text/plain; charset=utf-8"
   else if tExtn is "png" then
      return "image/png"
   else if tExtn is "jpg" or tExtn is "jpeg" then
      return "image/jpeg"
   else if tExtn is "gif" then
      return "image/gif"
   else if tExtn is "webp" then
      return "image/webp"
   else if tExtn is "svg" then
      return "image/svg+xml"
   else if tExtn is "ico" then
      return "image/x-icon"
   else if tExtn is "pdf" then
      return "application/pdf"
   else if tExtn is "mp4" or tExtn is "m4v" then
      return "video/mp4"
   else if tExtn is "webm" then
      return "video/webm"
   else if tExtn is "mp3" then
      return "audio/mpeg"
   else if tExtn is "ogg" or tExtn is "oga" then
      return "audio/ogg"
   else if tExtn is "wav" then
      return "audio/wav"
   else if tExtn is "zip" then
      return "application/zip"
   else if tExtn is "wasm" then
      return "application/wasm"
   else if tExtn is "mjs" then
      return "application/javascript; charset=utf-8"
   else if tExtn is "xml" then
      return "application/xml; charset=utf-8"
   else if tExtn is "map" then
      return "application/json; charset=utf-8"
   else if tExtn is "webmanifest" then
      return "application/manifest+json"
   else if tExtn is "woff" then
      return "font/woff"
   else if tExtn is "woff2" then
      return "font/woff2"
   else if tExtn is "ttf" then
      return "font/ttf"
   else if tExtn is "otf" then
      return "font/otf"
   else if tExtn is "eot" then
      return "application/vnd.ms-fontobject"
   else if tExtn is "avif" then
      return "image/avif"
   else if tExtn is "csv" then
      return "text/csv; charset=utf-8"
   else if tExtn is "flac" then
      return "audio/flac"
   else if tExtn is "m4a" then
      return "audio/mp4"
   else if tExtn is "aac" then
      return "audio/aac"
   else if tExtn is "opus" then
      return "audio/ogg"
   else if tExtn is "weba" then
      return "audio/webm"
   else if tExtn is "ogv" then
      return "video/ogg"
   else if tExtn is "mov" then
      return "video/quicktime"
   else if tExtn is "mkv" then
      return "video/x-matroska"
   else if tExtn is "avi" then
      return "video/x-msvideo"
   else if tExtn is "bmp" then
      return "image/bmp"
   else if tExtn is "heic" then
      return "image/heic"
   else if tExtn is "heif" then
      return "image/heif"
   else if tExtn is "apng" then
      return "image/apng"
   else if tExtn is "tiff" or tExtn is "tif" then
      return "image/tiff"
   else if tExtn is "ics" then
      return "text/calendar; charset=utf-8"
   else if tExtn is "vtt" then
      return "text/vtt; charset=utf-8"
   else if tExtn is "yaml" or tExtn is "yml" then
      return "application/yaml; charset=utf-8"
   end if
   return "application/octet-stream"
end qsFsMime

-- A name as one segment of a URL's path: its UTF-8 bytes, each that is not a plain letter,
-- a digit or one of "-._~" as "%xx". (urlEncode wrote this system's own bytes, and "?" for
-- every letter it has none for.) PURE; pinned in the golden (path_encode).
function qsFsPathEncode pName
   local tBytes, tByte, tI, tNum, tOut
   put textEncode(pName, "UTF-8") into tBytes
   put empty into tOut
   repeat with tI = 1 to the number of bytes in tBytes
      put byteToNum(byte tI of tBytes) into tNum
      put numToChar(tNum) into tByte
      if tNum < 128 and offset(tByte, "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-._~") > 0 then
         put tByte after tOut
      else
         put "%" & char (tNum div 16 + 1) of "0123456789ABCDEF" & char (tNum mod 16 + 1) of "0123456789ABCDEF" after tOut
      end if
   end repeat
   return tOut
end qsFsPathEncode

-- What a visitor's URL says, as text: "%xx" stands for a byte, and the bytes are UTF-8.
-- urlDecode alone answers the bytes as this system's own letters, so a name with an
-- umlaut came back as two others (observed on Linux, 2026-12-24) and one in another
-- alphabet was never found. PURE; pinned in the golden (url_text).
function qsUrlText pRaw
   return textDecode(urlDecode(pRaw), "UTF-8")
end qsUrlText

-- Escape a value for HTML so a crafted file name cannot inject markup ("&" first).
function qsFsHtmlEscape pText
   local tOut
   put pText into tOut
   replace "&" with "&amp;" in tOut
   replace "<" with "&lt;" in tOut
   replace ">" with "&gt;" in tOut
   replace quote with "&quot;" in tOut
   replace "'" with "&#39;" in tOut
   return tOut
end qsFsHtmlEscape

-- ==== the CLEARWEB web server (a direct browser link, no Tor) =================
-- Serves the shared file/folder over a plain LiveCode socket HTTP server, so the
-- recipient just opens http://<ip>:<port>/<token>/... in ANY browser - no app, no
-- Tor. No Cloud Quick Share's libtorrent opens the router port automatically (btMapPort /
-- UPnP-NAT-PMP) and reports the public IP (the externalIp event); the LAN link always
-- works. The <token> (random capability string) gates every request, so an open port
-- is not an open directory to port-scanners. Reuses the qsFs* pure helpers
-- (parse/route/listing/range/mime/escape); only the I/O differs - LiveCode sockets,
-- mirroring OnionXT's proven on-engine accept/read/write/close idiom.
--
-- NEEDS AN ON-ENGINE PASS: the socket, UPnP, and local-IP calls are the most
-- engine-dependent code in this demo. Each such site is flagged VERIFY.

command qsStartClearweb pPath, pName
   local tErr, tPort
   if sSession is 0 or sSession is empty then
      qsSay "A web page needs TorrentXT, which did not start. Use a link.", "bad"
      exit qsStartClearweb
   end if
   if sCwActive is "true" then
      qsStopClearweb            -- one active clearweb share at a time
   end if
   replace "\" with "/" in pPath
   if the last char of pPath is "/" then
      delete the last char of pPath
   end if
   if there is a folder pPath then
      put "folder" into sCwKind
      put pPath into sCwRoot
      put "" into sCwFilePath
      put "" into sCwFileName
   else if there is a file pPath then
      put "file" into sCwKind
      put "" into sCwRoot
      put pPath into sCwFilePath
      put qsFsLeaf(pPath) into sCwFileName
   else
      qsSay "That file is not there any more.", "bad"
      exit qsStartClearweb
   end if
   put qsSafeLeaf(pName) into sCwName
   put qsMakeToken() into sCwToken
   put qsPickPort() into tPort
   put tPort into sCwPort
   -- VERIFY (on-engine): `accept connections on port N with message` starts a TCP
   -- listener (bound to ALL interfaces, so LAN + WAN clients reach it); `the result`
   -- is empty on success, else the bind error (usually the port is in use). Mirrors
   -- OnionXT's oxStartService listener.
   accept connections on port tPort with message "qsCwAccept"
   if the result is not empty then
      qsSay "The web page could not start (" & the result & "). Try again.", "bad"
      exit qsStartClearweb
   end if
   put "true" into sCwActive
   put 0 into sCwMapId
   put "false" into sCwMapped
   put empty into sCwExtIp
   put qsLanIp() into sCwLanIp
   -- Ask the router to open the port automatically (UPnP / NAT-PMP via libtorrent).
   -- Best-effort and NON-FATAL: this is only for the INTERNET link - the LAN link
   -- works without it - so any failure (an older native library without the port-map
   -- ABI, UPnP off, no mapper) must never break the share. Wrap it so a throw or a 0
   -- both just mean "no automatic internet link". A portMapped / portMapError /
   -- externalIp event arrives later through the poll loop and fills in the link.
   put 0 into sCwMapId
   try
      put btMapPort(sSession, tPort, tPort, true) into sCwMapId
   catch tErr
      put 0 into sCwMapId
   end try
   if sCwMapId is 0 then
      qsLog "The router was not asked to open a port (UPnP and NAT-PMP are off or unknown). The link works on this network; for the internet, forward port " & tPort & " (TCP) to this computer."
   else
      qsLog "Asked the router to open port " & tPort & "."
   end if
   -- Find our public IP so the internet link can show a real address. libtorrent only
   -- reports it (the externalIp event) once it sees peer/tracker traffic, which a
   -- torrent-less clearweb session never has - so we ask a lightweight HTTP echo. This
   -- also returns the TRUE internet-facing IP, making carrier-NAT detection accurate.
   qsCwFetchPublicIp
   qsLog "Web page started for " & quote & sCwName & quote & " on port " & tPort & "."
   put empty into sUi["toast"]
   put "web|" into sUi["made"]
   put "send" into sUi["page"]
   qsCwShowLinks
   qsEditShowLink      -- if the editor is armed and this is a folder, point to /_edit
end qsStartClearweb

command qsStopClearweb
   local tK, tErr, tRc, tRootKey
   if sCwActive is not "true" then
      exit qsStopClearweb
   end if
   qsCwSafeClose sCwPort        -- VERIFY: closing the port-id socket stops accepting
   repeat for each key tK in sCwReq
      qsCwSafeClose tK
      qsCwClean tK
   end repeat
   if sCwMapId is not 0 and sSession is not 0 and sSession is not empty then
      try
         put btUnmapPort(sSession, sCwMapId) into tRc
      catch tErr
      end try
   end if
   put "false" into sCwActive
   put 0 into sCwMapId
   put empty into sCwToken
   put qsRootKey(sCwRoot) into tRootKey
   delete variable sUserRoutes[tRootKey]        -- custom routes reload if this folder is re-shared
   delete variable sUserRoutesLoaded[tRootKey]
   put empty into sCwRoot
   put empty into sCwFilePath
   delete variable sMade["web|"]
   if sUi["made"] is "web|" then
      put empty into sUi["made"]
   end if
   put empty into sCwLink
   qsLog "The web page was taken down."
end qsStopClearweb

-- A browser connected. Stream the request in (`read ... with message`, re-armed per
-- delivery - OnionXT's proven pattern) and answer once the header block arrives.
command qsCwAccept pSocketID
   if sCwActive is not "true" then
      qsCwSafeClose pSocketID
      exit qsCwAccept
   end if
   -- bound concurrent connections: per-socket state rides eleven sCw* arrays
   -- plus a watchdog timer, and UPnP exposes this port to the whole internet -
   -- refuse at accept beyond the cap so a connect flood cannot grow them.
   if the number of lines of (the keys of sCwServed) >= kCwMaxConns then
      qsCwSafeClose pSocketID
      exit qsCwAccept
   end if
   put "" into sCwReq[pSocketID]
   put "false" into sCwServed[pSocketID]
   put "false" into sCwKeep[pSocketID]
   put "" into sCwMethod[pSocketID]        -- no method parsed yet (qsCwServe sets it)
   put 0 into sCwReqCount[pSocketID]
   put the milliseconds into sCwDeadline[pSocketID]
   read from socket pSocketID with message "qsCwData"
   -- idle watchdog: closes a connection that stalls (never sends, or a kept-alive
   -- connection that goes quiet), so a slow-loris or an abandoned keep-alive cannot
   -- pile up sockets. Re-armed while the connection makes progress (qsCwData/qsCwWrote
   -- refresh sCwDeadline). The socket id ("ip:port") MUST be quoted: `send` re-parses
   -- the trailing text as an expression, and an unquoted id syntax-errors instead of
   -- arriving intact.
   send ("qsCwWatchdog " & quote & pSocketID & quote) to me in kCwIdleTimeout milliseconds
end qsCwAccept

command qsCwData pSocketID, pData
   -- PIN (2026-09-09): this handler is named by `with message`, so the defaultStack is
   -- whatever stack is in front when it runs, not this one. Every
   -- unqualified control reference below, and in everything it calls,
   -- resolves against that stack instead. Engine notes 5.3.
   set the defaultStack to the short name of this stack
   if sCwServed[pSocketID] is empty then
      exit qsCwData            -- not one of ours (or already cleaned up)
   end if
   if sCwServed[pSocketID] is "true" then
      exit qsCwData            -- already answering; ignore trailing bytes
   end if
   put the milliseconds into sCwDeadline[pSocketID]   -- recv activity: not idle
   put pData after sCwReq[pSocketID]
   if the number of bytes in sCwReq[pSocketID] > kFsMaxReq then
      put "true" into sCwServed[pSocketID]
      -- this path never runs qsCwServe, so sCwKeep still holds the PREVIOUS request's
      -- decision on a reused connection. Force close: the request is oversized/unframed,
      -- so continuing (qsCwNext) would mis-trim the unread body into bogus requests.
      put "false" into sCwKeep[pSocketID]
      qsCwSendText pSocketID, "413 Payload Too Large", "text/plain; charset=utf-8", "Request too large."
      exit qsCwData
   end if
   if qsHttpReqComplete(sCwReq[pSocketID]) then
      put "true" into sCwServed[pSocketID]
      qsCwServe pSocketID
   else
      read from socket pSocketID with message "qsCwData"   -- more head/body to come
   end if
end qsCwData

-- Parse, check the capability token (the first path segment), then route: for a file
-- share only the one file is reachable; for a folder share, browse within the root.
-- Clearweb prologue: the transport-specific front of the serve pipeline. Unlike Tor, clearweb
-- parses the request itself, decides keep-alive, and gates on the /<token>/ capability segment;
-- it can also be a SINGLE-FILE share. Once decoded and token-stripped it hands off to the SAME
-- shared route + static pipeline as Tor (appPath = the token-stripped path). Mirrors qsFsServePath.
command qsCwServe pSocketID
   local tHeaders, tMethod, tRaw, tPath, tTok, tRest, tSavedID, tConn
   put qsHttpParse(sCwReq[pSocketID]) into tHeaders
   put tHeaders["__method"] into tMethod
   put tMethod into sCwMethod[pSocketID]   -- a HEAD reply must carry no body (qsCwSendText)
   put tHeaders["__path"] into tRaw
   -- decide keep-alive for THIS request. We can only frame a request that ends at its
   -- Content-Length; a chunked body is unframeable, so refuse it (and close, so its
   -- trailing bytes can never be mis-read as the next request). HTTP/1.1 defaults to
   -- keep-alive unless "Connection: close"; HTTP/1.0 needs an explicit "keep-alive".
   put "false" into sCwKeep[pSocketID]
   -- unframeable request: a chunked body OR conflicting Content-Lengths would
   -- desync keep-alive trimming into bogus requests. Refuse and (sCwKeep is
   -- still false here) close, so no trailing bytes are ever re-framed.
   if tHeaders["transfer-encoding"] contains "chunked" or tHeaders["__dupcl"] is "true" then
      qsCwSendText pSocketID, "400 Bad Request", "text/plain; charset=utf-8", "Unsupported request framing."
      exit qsCwServe
   end if
   if tHeaders["__version"] is "HTTP/1.1" then
      if toLower(tHeaders["connection"]) is not "close" then
         put "true" into sCwKeep[pSocketID]
      end if
   else
      if toLower(tHeaders["connection"]) is "keep-alive" then
         put "true" into sCwKeep[pSocketID]
      end if
   end if
   put qsUrlText(tRaw) into tPath
   replace "\" with "/" in tPath
   if tPath contains ".." then
      qsCwSendText pSocketID, "403 Forbidden", "text/plain; charset=utf-8", "Forbidden."
      exit qsCwServe
   end if
   if qsPathHasControl(tPath) then
      qsCwSendText pSocketID, "400 Bad Request", "text/plain; charset=utf-8", "Bad request."
      exit qsCwServe
   end if
   qsAccessLog qsCwPeer(pSocketID), tMethod, tPath
   -- capability token: the first path segment must equal the share token, else 404 (an open
   -- port must not be an open directory). The rest ("/..." with the token stripped) is the
   -- app-relative path handed to the shared pipeline, so a route is transport-neutral.
   put the itemDelimiter into tSavedID
   set the itemDelimiter to "/"
   put item 2 of tPath into tTok            -- /<token>/... ; item 1 is "" (leading /)
   set the itemDelimiter to tSavedID
   put qsCwRest(tPath) into tRest
   -- The token is compared as TEXT: a letter on each side keeps `is` off its
   -- number path. Bare `is` turns both operands into numbers when both parse
   -- (C strtod, no range check; suite engine note 2.11, from the engine
   -- source, not yet observed), and a hex token that is digits-e-digits
   -- overflows to +inf, as do "1e999" and "inf" in a request: on about one
   -- share in 1.2 million, `/1e999/` would have passed this gate
   -- (2026-09-25). Case still folds, which admits only this token in
   -- another case.
   if ("t" & tTok) is not ("t" & sCwToken) then
      qsCwSendText pSocketID, "404 Not Found", "text/plain; charset=utf-8", "Not found."
      exit qsCwServe
   end if
   -- the mount this request rides under. The static trailing-slash redirect never needs
   -- it (qsHttpServeStatic reuses tRaw, token and all), but a user-route redirect's
   -- Location is folder-absolute, so qsUserRouteServe must re-prefix it with the mount
   -- or the browser leaves /<token>/ and this very token gate 404s the redirected
   -- request. Carried as a "__" pseudo-field: qsHttpParseHead drops any client header
   -- starting "__", so a visitor can never plant a fake mount.
   put ("/" & sCwToken) into tHeaders["__mount"]
   -- shared route layer FIRST (any method), so /_qs/* and OPTIONS work even for a single-file
   -- share - exactly as before the two paths were unified.
   put ("cw:" & pSocketID) into tConn
   qsHttpTryRoutes tConn, tRest, sCwRoot, tHeaders
   if the result is "true" then
      exit qsCwServe
   end if
   if sCwKind is "file" then
      -- single-file share: only the one file is reachable ("/<token>/" or "/<token>/<name>"), no
      -- folder pipeline (a dotfile explicitly chosen as the shared file is served on purpose).
      if tRest is "/" or tRest is ("/" & sCwFileName) then
         qsCwServeFile pSocketID, sCwFilePath, sCwFileName, tHeaders
      else
         qsCwSendText pSocketID, "404 Not Found", "text/plain; charset=utf-8", "Not found."
      end if
      exit qsCwServe
   end if
   -- folder share: the SAME static pipeline Tor uses, within sCwRoot
   qsHttpServeStatic tConn, tRest, tRaw, sCwRoot, tHeaders
end qsCwServe

-- What stands behind "/<token>" in a request's path, from its "/" on: the TEXT after
-- the token's item, never items joined up again. The engine ignores ONE trailing
-- delimiter when it counts items (suite engine note 2.2), so `item 3 to -1` of
-- "/<token>/docs/" was "docs" and the folder's slash was lost: every subfolder answered
-- a redirect to ".../docs//", and its "Up a level" link came back there. Item 1 is
-- counted too, because a raw client's target need not begin with "/". PURE; pinned in
-- the golden (cw_rest).
function qsCwRest pPath
   local tSkip, tRest
   set the itemDelimiter to "/"
   put (the number of chars of item 1 of pPath) + (the number of chars of item 2 of pPath) + 2 into tSkip
   if tSkip > the number of chars of pPath then
      return "/"
   end if
   put char tSkip to -1 of pPath into tRest
   return tRest
end qsCwRest

-- Serve a file over the socket: size it, take the shared head plan (conditional GET /
-- Range / head assembly live in ONE place, qsHttpFileHead, for both transports), write
-- the head, then pump the body. The file is opened/seeked/read/closed within each pump
-- tick (concurrency-safe).
-- pTypeOverride/pExtra (optional): a Content-Type override and extra CRLF-terminated header
-- lines, used by user "file" routes. Existing 4-arg callers leave both empty (no change).
command qsCwServeFile pSocketID, pDisk, pForMime, pHeaders, pTypeOverride, pExtra
   local tSize, tPlan
   put qsFileSize(pDisk) into tSize
   if tSize is empty then
      qsCwSendText pSocketID, "404 Not Found", "text/plain; charset=utf-8", "Not found."
      exit qsCwServeFile
   end if
   put qsHttpFileHead(tSize, pForMime, pHeaders, pTypeOverride, pExtra) into tPlan
   if tPlan["kind"] is not "serve" then
      -- a terminal mini-response (304 / 416): buffered write, then close (both always
      -- close-per-response today; the plan's head says "Connection: close" accordingly)
      qsCwWriteClose pSocketID, textEncode(tPlan["head"], "UTF-8")
      exit qsCwServeFile
   end if
   write textEncode(tPlan["head"], "UTF-8") to socket pSocketID
   if the result is not empty then
      qsCwClose pSocketID
      exit qsCwServeFile
   end if
   put qsFsLeaf(pForMime) into sCwTxName[pSocketID]
   qsLog "Web: serving " & quote & sCwTxName[pSocketID] & quote & " (" & qsBytes(tPlan["length"]) & ") - " & tPlan["status"]
   if pHeaders["__method"] is "HEAD" then
      qsCwClose pSocketID
      exit qsCwServeFile
   end if
   put pDisk into sCwTxPath[pSocketID]
   put tPlan["start"] into sCwTxPos[pSocketID]
   put tPlan["length"] into sCwTxRemaining[pSocketID]
   qsCwPump pSocketID
end qsCwServeFile

-- One slice per call, paced by the socket write-completion callback (qsCwWrote) for
-- natural backpressure - no unbounded buffering of a big file. The file is
-- opened/seeked/read/closed within this call (no yield), so concurrent downloads of
-- the same file never share a cursor.
command qsCwPump pSocketID
   local tWant, tSlice, tErr
   if sCwTxPath[pSocketID] is empty then
      exit qsCwPump
   end if
   put kCwChunk into tWant
   if sCwTxRemaining[pSocketID] < tWant then
      put sCwTxRemaining[pSocketID] into tWant
   end if
   if tWant <= 0 then
      qsCwFinish pSocketID
      exit qsCwPump
   end if
   open file sCwTxPath[pSocketID] for binary read
   if the result is not empty then
      qsCwClose pSocketID
      exit qsCwPump
   end if
   -- VERIFY (on-engine): `seek to N in file` sets the read cursor N bytes from the
   -- START (0-based), so the next read returns bytes [N..].
   seek to sCwTxPos[pSocketID] in file sCwTxPath[pSocketID]
   read from file sCwTxPath[pSocketID] for tWant
   put it into tSlice
   try
      close file sCwTxPath[pSocketID]
   catch tErr
   end try
   if tSlice is empty then
      qsCwFinish pSocketID
      exit qsCwPump
   end if
   add (the number of bytes in tSlice) to sCwTxPos[pSocketID]
   subtract (the number of bytes in tSlice) from sCwTxRemaining[pSocketID]
   -- VERIFY (on-engine): `write ... to socket ... with message` calls the handler when
   -- the slice has been sent, giving backpressure. Mirrors OnionXT's write idiom.
   write tSlice to socket pSocketID with message "qsCwWrote"
   if the result is not empty then
      qsCwClose pSocketID
   end if
end qsCwPump

command qsCwWrote pSocketID
   -- PIN (2026-09-09): this handler is named by `with message`, so the defaultStack is
   -- whatever stack is in front when it runs, not this one. Every
   -- unqualified control reference below, and in everything it calls,
   -- resolves against that stack instead. Engine notes 5.3.
   set the defaultStack to the short name of this stack
   if sCwTxPath[pSocketID] is empty then
      exit qsCwWrote           -- already finished/cleaned
   end if
   put the milliseconds into sCwDeadline[pSocketID]   -- send progress: not idle
   qsCwPump pSocketID
end qsCwWrote

command qsCwFinish pSocketID
   qsLog "Web: sent " & quote & sCwTxName[pSocketID] & quote & "."
   qsCwClose pSocketID
end qsCwFinish

-- Small text/redirect responses: fully buffered, with an exact Content-Length, so they
-- are the ONLY responses that may keep the connection alive (a streamed file always
-- closes - see qsCwServeFile). qsCwWantsKeep decides per response; on keep-alive we
-- write with a "continue" completion (qsCwNext), else the terminal "close" completion.
-- We always write BEFORE closing (a raw socket can drop unsent bytes if closed at once).
function qsCwWantsKeep pSocketID
   -- "< cap - 1": the response that will be the LAST one allowed must advertise close,
   -- so we never send "keep-alive" and then close the socket under a pipelined next
   -- request. Still serves exactly kCwMaxKeepAlive requests per connection.
   return (sCwKeep[pSocketID] is "true" and sCwReqCount[pSocketID] < (kCwMaxKeepAlive - 1))
end qsCwWantsKeep

-- pExtra (optional): additional CRLF-terminated response header lines (e.g. "Allow: ...").
-- Existing callers pass four arguments, so pExtra is empty and the output is unchanged.
command qsCwSendText pSocketID, pStatus, pType, pBody, pExtra
   local tData, tHead, tCrlf, tKeep, tBody
   put (numToChar(13) & numToChar(10)) into tCrlf
   put textEncode(pBody, "UTF-8") into tData
   put qsCwWantsKeep(pSocketID) into tKeep
   put ("HTTP/1.1 " & pStatus & tCrlf & "Content-Type: " & pType & tCrlf & \
      "Content-Length: " & (the number of bytes in tData) & tCrlf) into tHead
   put qsHttpExtraHeaders() after tHead
   put pExtra after tHead
   -- a HEAD reply must report the accurate Content-Length a GET would return but send NO
   -- body; on a kept-alive connection an unread body would be mis-read as the framing of
   -- the next response. (The file path already handles HEAD in qsCwServeFile.)
   if sCwMethod[pSocketID] is "HEAD" then
      put "" into tBody
   else
      put tData into tBody
   end if
   if tKeep then
      put ("Connection: keep-alive" & tCrlf & tCrlf) after tHead
      qsCwWriteContinue pSocketID, (textEncode(tHead, "UTF-8") & tBody)
   else
      put ("Connection: close" & tCrlf & tCrlf) after tHead
      qsCwWriteClose pSocketID, (textEncode(tHead, "UTF-8") & tBody)
   end if
end qsCwSendText

command qsCwSendRedirect pSocketID, pLocation
   local tHead, tCrlf, tKeep
   put (numToChar(13) & numToChar(10)) into tCrlf
   put qsCwWantsKeep(pSocketID) into tKeep
   put ("HTTP/1.1 301 Moved Permanently" & tCrlf & "Location: " & pLocation & tCrlf & \
      "Content-Length: 0" & tCrlf) into tHead
   if tKeep then
      put ("Connection: keep-alive" & tCrlf & tCrlf) after tHead
      qsCwWriteContinue pSocketID, textEncode(tHead, "UTF-8")
   else
      put ("Connection: close" & tCrlf & tCrlf) after tHead
      qsCwWriteClose pSocketID, textEncode(tHead, "UTF-8")
   end if
end qsCwSendRedirect

command qsCwWriteClose pSocketID, pBytes
   put "true" into sCwWriting[pSocketID]   -- a buffered flush is in flight (watchdog: not idle)
   write pBytes to socket pSocketID with message "qsCwWroteClose"
   if the result is not empty then
      qsCwClose pSocketID
   end if
end qsCwWriteClose

command qsCwWroteClose pSocketID
   put "false" into sCwWriting[pSocketID]
   qsCwClose pSocketID
end qsCwWroteClose

-- Keep-alive write: after the response flushes, DO NOT close - advance to the next
-- request on the same connection.
command qsCwWriteContinue pSocketID, pBytes
   put "true" into sCwWriting[pSocketID]   -- a buffered flush is in flight (watchdog: not idle)
   write pBytes to socket pSocketID with message "qsCwWroteContinue"
   if the result is not empty then
      qsCwClose pSocketID
   end if
end qsCwWriteContinue

command qsCwWroteContinue pSocketID
   -- PIN (2026-09-09): this handler is named by `with message`, so the defaultStack is
   -- whatever stack is in front when it runs, not this one. Every
   -- unqualified control reference below, and in everything it calls,
   -- resolves against that stack instead. Engine notes 5.3.
   set the defaultStack to the short name of this stack
   put "false" into sCwWriting[pSocketID]
   qsCwNext pSocketID
end qsCwWroteContinue

-- One response is fully sent on a kept-alive connection: drop the request we just
-- answered from the buffer (preserving any pipelined bytes for the next one), bump the
-- per-connection request count against the cap, then serve or await the next request.
command qsCwNext pSocketID
   local tLen, tBuf
   put qsHttpReqLength(sCwReq[pSocketID]) into tLen
   if tLen <= 0 then
      qsCwClose pSocketID          -- cannot frame what we just served; do not risk a hang
      exit qsCwNext
   end if
   put sCwReq[pSocketID] into tBuf
   delete byte 1 to tLen of tBuf
   put tBuf into sCwReq[pSocketID]
   add 1 to sCwReqCount[pSocketID]
   put "false" into sCwServed[pSocketID]
   -- next request's method is not parsed yet: a 413 fired before qsCwServe must not
   -- inherit this request's method and wrongly suppress its body as if it were a HEAD.
   put "" into sCwMethod[pSocketID]
   put the milliseconds into sCwDeadline[pSocketID]
   if sCwReqCount[pSocketID] >= kCwMaxKeepAlive then
      qsCwClose pSocketID          -- connection hit its request cap; close politely
      exit qsCwNext
   end if
   qsCwDrain pSocketID
end qsCwNext

-- Serve a request already buffered behind the one we just answered (HTTP pipelining),
-- else re-arm the read for the next request's bytes.
command qsCwDrain pSocketID
   if qsHttpReqComplete(sCwReq[pSocketID]) then
      put "true" into sCwServed[pSocketID]
      qsCwServe pSocketID
   else
      read from socket pSocketID with message "qsCwData"
   end if
end qsCwDrain

-- Close a kept-alive connection that has gone idle past kCwIdleTimeout. Re-arms itself
-- while the connection is still alive but not yet idle; a no-op once cleaned/closed. Only
-- a connection that is genuinely idle (waiting to READ the next request) is reaped - an
-- in-progress file stream or an in-flight buffered write is NOT idle and must never be
-- force-closed, or a slow/paused download or a large listing on a slow link is truncated.
command qsCwWatchdog pSocketID
   if sCwServed[pSocketID] is empty then
      exit qsCwWatchdog            -- already cleaned up
   end if
   if not (pSocketID is among the lines of the openSockets) then
      qsCwClean pSocketID
      exit qsCwWatchdog
   end if
   if sCwTxPath[pSocketID] is not empty or sCwWriting[pSocketID] is "true" then
      -- actively streaming a file, or flushing a buffered response: paced by
      -- write-completion backpressure, not idle. Keep watching, do not close.
      send ("qsCwWatchdog " & quote & pSocketID & quote) to me in kCwIdleTimeout milliseconds
      exit qsCwWatchdog
   end if
   if (the milliseconds - sCwDeadline[pSocketID]) >= kCwIdleTimeout then
      qsCwClose pSocketID
      exit qsCwWatchdog
   end if
   send ("qsCwWatchdog " & quote & pSocketID & quote) to me in kCwIdleTimeout milliseconds
end qsCwWatchdog

command qsCwClose pSocketID
   qsCwSafeClose pSocketID
   qsCwClean pSocketID
end qsCwClose

-- Idempotent close (mirrors OnionXT's oxSafeCloseSocket): only close an id the engine
-- still lists, so a stale id is a clean no-op.
command qsCwSafeClose pSocketID
   if pSocketID is empty then
      exit qsCwSafeClose
   end if
   if pSocketID is among the lines of the openSockets then
      close socket pSocketID
   end if
end qsCwSafeClose

command qsCwClean pSocketID
   delete variable sCwReq[pSocketID]
   delete variable sCwServed[pSocketID]
   delete variable sCwTxPath[pSocketID]
   delete variable sCwTxPos[pSocketID]
   delete variable sCwTxRemaining[pSocketID]
   delete variable sCwTxName[pSocketID]
   delete variable sCwKeep[pSocketID]
   delete variable sCwReqCount[pSocketID]
   delete variable sCwDeadline[pSocketID]
   delete variable sCwMethod[pSocketID]
   delete variable sCwWriting[pSocketID]
end qsCwClean

-- Stack-level socket messages: OUR clearweb sockets first, then the EMBEDDED
-- OnionXT layer's, then pass whatever is neither.
--
-- The middle step is what changed on 2026-08-24, and it is what let OnionXT
-- move inside this file. These three names are the ENGINE's, so OnionXT
-- declares them too and one script cannot define a name twice - which is why
-- this app used to require a manual `start using stack "onionxt"` and could
-- only reach OnionXT by PASSING to it down the message path. OnionXT now
-- keeps its logic behind names of its own (oxSocketError / oxSocketClosed /
-- oxSocketTimeout, each answering "was that socket mine, and did I handle
-- it?"), tools/sync-demo-embeds.py drops its three thin wrappers from the
-- copy embedded above, and these handlers call the named function exactly
-- where they used to pass. The ORDER and the OWNERSHIP TESTS are unchanged -
-- the tests are disjoint (sCwServed here, sSockToStream/sControlSocket
-- there), so this is the same dispatch chain flattened into one script, not a
-- new policy. The trailing `pass` stays for anything below us.
--
-- No copy of OnionXT's logic lives here, which is the point: there is nothing
-- to go stale. Verified statically; the OnionXT branches need a live-Tor
-- re-pass (runbook S2/S4), the clearweb ones are unchanged.
on socketClosed pSocketID
   if sCwServed[pSocketID] is not empty then
      qsCwClean pSocketID
      exit socketClosed
   end if
   if oxSocketClosed(pSocketID) then
      exit socketClosed
   end if
   pass socketClosed
end socketClosed

on socketError pSocketID, pError
   if sCwServed[pSocketID] is not empty then
      qsCwClean pSocketID
      exit socketError
   end if
   if oxSocketError(pSocketID, pError) then
      exit socketError
   end if
   pass socketError
end socketError

on socketTimeout pSocketID
   if sCwServed[pSocketID] is not empty then
      qsCwClose pSocketID
      exit socketTimeout
   end if
   if oxSocketTimeout(pSocketID) then
      exit socketTimeout
   end if
   pass socketTimeout
end socketTimeout

-- A random capability token, hex (URL-safe). Uses SodiumXT's CSPRNG when present;
-- else OXT's random() (weaker, but still an unguessable demo link). pBytes is the
-- entropy in bytes; empty defaults to the clearweb token size.
function qsMakeToken pBytes
   local tRaw, tHex, tI, tByte, tN
   put pBytes into tN
   if tN is not a number or tN < 1 then
      put kCwTokenBytes into tN
   end if
   put "" into tRaw
   if sCanEncrypt then
      put sxRandomBytes(tN) into tRaw
   else
      repeat tN times
         put numToByte(random(256) - 1) after tRaw
      end repeat
   end if
   put "" into tHex
   repeat with tI = 1 to the number of bytes in tRaw
      put byteToNum(byte tI of tRaw) into tByte
      put char ((tByte div 16) + 1) of "0123456789abcdef" after tHex
      put char ((tByte mod 16) + 1) of "0123456789abcdef" after tHex
   end repeat
   return tHex
end qsMakeToken

-- Best-effort LAN IP for the local link. VERIFY (on-engine): platform-dependent;
-- hostNameToAddress of the machine's own name usually returns its LAN IP(s); take the
-- first non-loopback one. Empty -> the UI shows a "YOUR-IP" placeholder.
function qsLanIp
   local tIps, tIp, tErr
   -- the addresses of this computer's own network cards, where the engine can say
   -- (its name's address, asked for below, is 127.0.1.1 on many Linux systems)
   try
      put the networkInterfaces into tIps
      repeat for each line tIp in tIps
         if qsIsPrivateIp(tIp) and not (tIp begins with "127.") and not (tIp begins with "169.254.") then
            return tIp
         end if
      end repeat
      repeat for each line tIp in tIps
         if tIp is not empty and not (tIp begins with "127.") and not (tIp contains ":") then
            return tIp
         end if
      end repeat
   catch tErr
   end try
   try
      put hostNameToAddress(the hostName) into tIps
      repeat for each line tIp in tIps
         if tIp is not empty and not (tIp begins with "127.") then
            return tIp
         end if
      end repeat
   catch tErr
   end try
   return ""
end qsLanIp

-- The web page's link(s), onto the page of that share: the internet link (if we have
-- the public IP) and the one for this network.
command qsCwShowLinks
   local tPath, tLan, tWan, tM
   if sCwActive is not "true" then
      exit qsCwShowLinks
   end if
   if sCwKind is "folder" then
      put "/" & sCwToken & "/" into tPath
   else
      put "/" & sCwToken & "/" & qsFsPathEncode(sCwFileName) into tPath
   end if
   put "" into tLan
   put "" into tWan
   if sCwLanIp is not empty then
      put ("http://" & sCwLanIp & ":" & sCwPort & tPath) into tLan
   end if
   -- Show the internet link whenever we know a PUBLIC IP - if the router opened the
   -- port it works immediately, otherwise it works once the user forwards the port
   -- (qsCwNote explains which). A private / carrier-NAT address is never a
   -- usable internet link, so it is not shown.
   if sCwExtIp is not empty and not qsIsPrivateIp(sCwExtIp) then
      put ("http://" & sCwExtIp & ":" & sCwPort & tPath) into tWan
   end if
   -- the internet link leads when it works for certain; until then the one for this
   -- network does, and the other stands under it
   put sMade["web|"] into tM
   put "link" into tM["word"]
   put empty into tM["alt"]
   if tWan is not empty and (sCwMapped is "true" or tLan is empty) then
      put tWan into sCwLink
      if tLan is not empty then
         put tLan into tM["alt"]
         put "On your own network:" into tM["altSay"]
      end if
   else if tLan is not empty then
      put tLan into sCwLink
      if tWan is not empty then
         put tWan into tM["alt"]
         put "From the internet:" into tM["altSay"]
      end if
   else
      put ("http://YOUR-ADDRESS:" & sCwPort & tPath) into sCwLink
   end if
   put sCwLink into tM["code"]
   put sCwLink into tM["qr"]
   put "Your web page is up" into tM["head"]
   put qsCwNote() into tM["note"]
   put tM into sMade["web|"]
   qsRefreshXfers
end qsCwShowLinks

-- Who can open the page, exactly: everybody (the router opened the port), people on
-- this network until the user forwards the port, or only them (an address shared by
-- many customers of one provider cannot be reached).
function qsCwNote
   if sCwExtIp is not empty and not qsIsPrivateIp(sCwExtIp) then
      if sCwMapped is "true" then
         return "Anybody with the link can open it, while this window is open. It is not encrypted."
      end if
      return "People on your network can open it now. For the internet, your router has to let port " & sCwPort & " (TCP) through to " & sCwLanIp & ". It is not encrypted."
   end if
   if sCwExtIp is not empty then
      return "Only people on your network can open it: your internet provider shares your address with other customers. To reach further, send a link instead."
   end if
   return "People on your network can open it, while this window is open. It is not encrypted."
end qsCwNote

function qsCwWords
   if sCwExtIp is not empty and not qsIsPrivateIp(sCwExtIp) and sCwMapped is "true" then
      return "Open to anybody with the link"
   end if
   return "Open to people on your network"
end qsCwWords

-- Is pIp a private / loopback / carrier-NAT address (so it can never be a usable
-- internet link)? RFC 1918 (10/8, 172.16-31/12, 192.168/16), CGNAT (100.64-127/10),
-- link-local (169.254/16), loopback (127/8).
function qsIsPrivateIp pIp
   local tA, tB, tSavedID
   put the itemDelimiter into tSavedID
   set the itemDelimiter to "."
   put item 1 of pIp into tA
   put item 2 of pIp into tB
   set the itemDelimiter to tSavedID
   if tA is not a number then
      return false
   end if
   if tA is 10 or tA is 127 then
      return true
   end if
   if tA is 192 and tB is 168 then
      return true
   end if
   if tA is 169 and tB is 254 then
      return true
   end if
   if tA is 172 and tB is a number and tB >= 16 and tB <= 31 then
      return true
   end if
   if tA is 100 and tB is a number and tB >= 64 and tB <= 127 then
      return true
   end if
   return false
end qsIsPrivateIp

-- Fetch our public (internet-facing) IP from a lightweight HTTP echo, so the internet
-- link can show a real address even when libtorrent never reports one. ASYNCHRONOUS
-- (load URL ... with message) so a slow/unreachable echo never freezes the single UI
-- thread; the reply lands in qsCwIpReply. Non-fatal - if it fails, the LAN link and
-- the "forward the port / look up your IP" guidance still stand. VERIFY (on-engine):
-- the load URL / with-message flow and that plain-HTTP URL access is available.
command qsCwFetchPublicIp
   local tErr
   try
      -- https: an on-path attacker must not be able to feed us a wrong "public
      -- IP" for the displayed link. VERIFY (on-engine): OXT's libURL TLS.
      load URL "https://api.ipify.org/" with message "qsCwIpReply"
   catch tErr
   end try
end qsCwFetchPublicIp

command qsCwIpReply pUrl, pStatus
   local tIp, tErr, tSavedID, tOk
   -- PIN (2026-09-09): this handler is named by `with message`, so the defaultStack is
   -- whatever stack is in front when it runs, not this one. Every
   -- unqualified control reference below, and in everything it calls,
   -- resolves against that stack instead. Engine notes 5.3.
   set the defaultStack to the short name of this stack
   if pStatus is not "cached" then
      try
         unload URL pUrl
      catch tErr
      end try
      exit qsCwIpReply           -- "error"/other: leave the IP unset; guidance stands
   end if
   put qsTrim(URL pUrl) into tIp
   try
      unload URL pUrl
   catch tErr
   end try
   if sCwActive is not "true" then
      exit qsCwIpReply
   end if
   -- validate it really looks like an IPv4 (reject an HTML error page etc.)
   put the itemDelimiter into tSavedID
   set the itemDelimiter to "."
   put (the number of items of tIp is 4 and item 1 of tIp is a number and item 4 of tIp is a number) into tOk
   set the itemDelimiter to tSavedID
   if not tOk then
      exit qsCwIpReply
   end if
   put tIp into sCwExtIp
   qsCwShowLinks
end qsCwIpReply

-- RECEIVE entry: parse a BTXTOR1 code, verify the passphrase locally BEFORE dialing,
-- then dial the onion and wire the receiver state machine.
command qsReceiveOnion pCode
   local tRest, tOnion, tB64, tB64Salt, tB64Verify, tName, tPass, tSalt, tKey, tStream, tErr
   if not sHasOnion then
      qsGetWrong "This code comes over Tor, which is off here:" && qsOnionOffReason() && "Or ask for a link."
      exit qsReceiveOnion
   end if
   put char ((the number of chars of kTorCodePrefix) + 1) to -1 of pCode into tRest
   set the itemDelimiter to ":"
   put item 1 of tRest into tOnion
   put item 2 of tRest into tB64
   put item 3 of tRest into tB64Salt
   put item 4 of tRest into tB64Verify
   if not oxIsValidAddress(tOnion) then
      qsGetWrong "That code is damaged. Ask for it again, and copy all of it."
      exit qsReceiveOnion
   end if
   put qsSafeLeaf(textDecode(base64Decode(tB64), "UTF-8")) into tName
   if tName is empty then
      put "shared-file" into tName
   end if
   put qsTrim(field "qsRecvPass") into tPass
   put "" into tKey
   if tB64Verify is not empty then
      if not sCanEncrypt then
         qsGetWrong "This code is locked, and unlocking needs SodiumXT." && qsEncryptAdvice()
         exit qsReceiveOnion
      end if
      if tPass is empty then
         qsGetWrong "This code is locked. Type the passphrase you were given."
         exit qsReceiveOnion
      end if
      if tB64Salt is empty then
         qsGetWrong "That code is not whole. Ask for it again, and copy all of it."
         exit qsReceiveOnion
      end if
      put base64Decode(tB64Salt) into tSalt
      put "" into tKey
      try
         put sxPwHash(textEncode(tPass, "UTF-8"), tSalt, 32, "2", sxPwMemInteractive()) into tKey
      catch tErr
         qsGetWrong "That code is damaged. Ask for it again, and copy all of it."
         exit qsReceiveOnion
      end try
      if not qsKeyOpensVerifier(tKey, tB64Verify) then
         qsGetWrong "That is not the passphrase for this file."
         select text of field "qsRecvPass"
         exit qsReceiveOnion
      end if
   else
      if ("c" & sUi["torOk"]) is not ("c" & pCode) then
         put pCode into sUi["pending"]
         qsAsk "Not checked", "This code has no passphrase, so nobody can check who it comes from. Your address stays hidden either way.", "Download it", "qsTorUnchecked"
         exit qsReceiveOnion
      end if
      put empty into sUi["torOk"]
   end if
   if not qsOnionReadyNow() then
      put true into sUi["torWanted"]
      qsGetWrong qsTorWords() && "Then press Continue again."
      exit qsReceiveOnion
   end if
   oxDial tOnion, kOnionVPort
   put the result into tStream
   if tStream is not an integer then
      qsGetWrong "Tor could not reach that address:" && tStream
      exit qsReceiveOnion
   end if
   put "header" into sRxState[tStream]
   put "" into sRxBuf[tStream]
   put tKey into sRxKey[tStream]
   put tName into sRxName[tStream]
   put qsSaveFolder() into sRxSave[tStream]
   put 0 into sRxGot[tStream]
   put the milliseconds into sRxDeadline[tStream]
   put tName into sOnionXfers[tStream]["name"]
   put "receiving" into sOnionXfers[tStream]["dir"]
   if tB64Verify is not empty then
      put "true" into sOnionXfers[tStream]["enc"]
   else
      put "" into sOnionXfers[tStream]["enc"]
   end if
   put 0 into sOnionXfers[tStream]["total"]
   put 0 into sOnionXfers[tStream]["got"]
   put "connecting" into sOnionXfers[tStream]["state"]
   oxSetStreamCallback tStream, "qsOnionRecvStream"
   send ("qsOnionRecvWatchdog " & tStream) to me in kOnionRecvTimeout milliseconds
   put empty into field "qsRecvCode"
   put empty into field "qsRecvPass"
   qsLog "Connecting over Tor to fetch " & quote & tName & quote & "."
   if the width of this stack < 840 then
      put "moves" into sUi["page"]
   end if
   qsSay "Connecting over Tor. This can take a minute.", "ok"
   qsRefreshXfers
end qsReceiveOnion

on qsTorUnchecked
   set the defaultStack to the short name of this stack
   put sUi["pending"] into sUi["torOk"]
   qsReceiveOnion sUi["pending"]
end qsTorUnchecked

-- Receiver's per-stream handler: send the request on open, feed data to the state
-- machine, abort a partial transfer on close/error.
command qsOnionRecvStream pStream, pEvent, pData
   -- PIN (2026-09-09): this handler is registered as a library callback, so the defaultStack is
   -- whatever stack is in front when it runs, not this one. Every
   -- unqualified control reference below, and in everything it calls,
   -- resolves against that stack instead. Engine notes 5.3.
   set the defaultStack to the short name of this stack
   if pEvent is "open" then
      oxWrite pStream, kOnionMagic
      put the milliseconds into sRxDeadline[pStream]
   else if pEvent is "data" then
      qsOnionRecvData pStream, pData
   else if pEvent is "closed" or pEvent is "error" then
      if sRxState[pStream] is not "done" and sRxState[pStream] is not empty then
         qsOnionRecvAbort pStream, "The sender went offline before the transfer finished. Try the code again."
      end if
   end if
end qsOnionRecvStream

-- The receive state machine (section 3.3): reassemble the header, then drain
-- length-prefixed frames into a temp file, draining+compacting the buffer each call
-- so the payload never dwells whole in a Data.
command qsOnionRecvData pStream, pData
   local tNameLen, tName, tHi, tLo, tTotal, tFlags, tLen, tPayload
   if sRxState[pStream] is empty or sRxState[pStream] is "done" then
      exit qsOnionRecvData   -- already finished/cleared; ignore any trailing bytes
   end if
   put pData after sRxBuf[pStream]
   put the milliseconds into sRxDeadline[pStream]
   if sRxState[pStream] is "header" then
      if the number of bytes in sRxBuf[pStream] < 8 then
         exit qsOnionRecvData
      end if
      if (byte 1 to 4 of sRxBuf[pStream]) is not kOnionMagic then
         qsOnionRecvAbort pStream, "Unexpected data on the Tor stream (bad magic)."
         exit qsOnionRecvData
      end if
      if byteToNum(byte 5 of sRxBuf[pStream]) is not kOnionVer then
         qsOnionRecvAbort pStream, "Unsupported Tor stream version."
         exit qsOnionRecvData
      end if
      put byteToNum(byte 6 of sRxBuf[pStream]) into tFlags
      put qsBEu16(byte 7 to 8 of sRxBuf[pStream]) into tNameLen
      if tNameLen > kOnionMaxName then
         qsOnionRecvAbort pStream, "Tor stream header looks malformed (name too long)."
         exit qsOnionRecvData
      end if
      if the number of bytes in sRxBuf[pStream] < (8 + tNameLen + 8) then
         exit qsOnionRecvData
      end if
      put textDecode(byte 9 to (8 + tNameLen) of sRxBuf[pStream], "UTF-8") into tName
      put qsBEu32(byte (9 + tNameLen) to (12 + tNameLen) of sRxBuf[pStream]) into tHi
      put qsBEu32(byte (13 + tNameLen) to (16 + tNameLen) of sRxBuf[pStream]) into tLo
      put (tHi * 4294967296 + tLo) into tTotal
      if tTotal > kOnionMaxTotal then
         qsOnionRecvAbort pStream, "Refusing an oversized Tor transfer."
         exit qsOnionRecvData
      end if
      if sRxKey[pStream] is not empty and (tFlags bitAnd kFlagEnc) is 0 then
         qsOnionRecvAbort pStream, "This share was supposed to be encrypted but arrived unencrypted - do not trust it."
         exit qsOnionRecvData
      end if
      if (tFlags bitAnd kFlagEnc) is not 0 and sRxKey[pStream] is empty then
         qsOnionRecvAbort pStream, "This file is encrypted but the code had no passphrase - ask your friend to re-share."
         exit qsOnionRecvData
      end if
      put (tFlags bitAnd kFlagEnc) into sRxEnc[pStream]
      if tName is not empty then
         put qsSafeLeaf(tName) into sRxName[pStream]
      end if
      put tTotal into sRxTotal[pStream]
      put tTotal into sOnionXfers[pStream]["total"]
      put 0 into sRxGot[pStream]
      put qsTempEncPath() into sRxTmp[pStream]
      open file sRxTmp[pStream] for binary write
      if the result is not empty then
         qsOnionRecvAbort pStream, "Could not open a temp file to receive into."
         exit qsOnionRecvData
      end if
      delete byte 1 to (16 + tNameLen) of sRxBuf[pStream]
      put "body" into sRxState[pStream]
      put "active" into sOnionXfers[pStream]["state"]
   end if
   repeat while sRxState[pStream] is "body"
      if the number of bytes in sRxBuf[pStream] < 4 then
         exit repeat
      end if
      put qsBEu32(byte 1 to 4 of sRxBuf[pStream]) into tLen
      if tLen is 0 then
         delete byte 1 to 4 of sRxBuf[pStream]
         put "done" into sRxState[pStream]
         exit repeat
      end if
      if tLen > kOnionChunk then
         qsOnionRecvAbort pStream, "Tor stream frame too large - aborting."
         exit qsOnionRecvData
      end if
      if the number of bytes in sRxBuf[pStream] < (4 + tLen) then
         exit repeat
      end if
      put byte 5 to (4 + tLen) of sRxBuf[pStream] into tPayload
      write tPayload to file sRxTmp[pStream]
      if the result is not empty then
         qsOnionRecvAbort pStream, "Could not write the received data to disk:" && the result
         exit qsOnionRecvData
      end if
      add tLen to sRxGot[pStream]
      put sRxGot[pStream] into sOnionXfers[pStream]["got"]
      delete byte 1 to (4 + tLen) of sRxBuf[pStream]
   end repeat
   -- belt and suspenders: finish on the byte count even if the terminator frame is
   -- lost or a close event races it, so a fully-received file is never discarded.
   if sRxState[pStream] is "body" and sRxGot[pStream] >= sRxTotal[pStream] then
      put "done" into sRxState[pStream]
   end if
   if sRxState[pStream] is "done" then
      qsOnionRecvFinish pStream
   end if
end qsOnionRecvData

-- Transfer complete: verify the byte count, decrypt or move into the save folder.
command qsOnionRecvFinish pStream
   local tSave, tOut, tErr, tErr2
   close file sRxTmp[pStream]
   if sRxGot[pStream] is not sRxTotal[pStream] then
      qsOnionRecvAbort pStream, "The transfer ended early (incomplete) - nothing was saved."
      exit qsOnionRecvFinish
   end if
   put sRxSave[pStream] into tSave
   -- a name that is free: a file that is already there is somebody's
   put qlFreePath(tSave, qsSafeLeaf(sRxName[pStream])) into tOut
   if sRxEnc[pStream] is not 0 then
      put qsDecryptFile(sRxTmp[pStream], tOut, sRxKey[pStream]) into tErr
      try
         if there is a file sRxTmp[pStream] then
            delete file sRxTmp[pStream]
         end if
      catch tErr2
      end try
      if tErr is not empty then
         put "error" into sOnionXfers[pStream]["state"]
         qsSay sRxName[pStream] & " arrived but could not be unlocked:" && line 1 of tErr, "bad"
         qsOnionRecvClear pStream
         oxCloseStream pStream
         exit qsOnionRecvFinish
      end if
   else
      rename file sRxTmp[pStream] to tOut
      put the result into tErr
      if tErr is not empty then
         -- another disk, most likely: the long way round
         put url ("binfile:" & sRxTmp[pStream]) into url ("binfile:" & tOut)
         put the result into tErr
         if tErr is empty then
            delete file sRxTmp[pStream]
         end if
      end if
      if tErr is not empty then
         put "error" into sOnionXfers[pStream]["state"]
         qsSay sRxName[pStream] & " arrived but could not be saved:" && tErr, "bad"
         qsOnionRecvClear pStream
         oxCloseStream pStream
         exit qsOnionRecvFinish
      end if
   end if
   put "done" into sOnionXfers[pStream]["state"]
   qsSay sRxName[pStream] & " has arrived, over Tor.", "ok"
   qsOnionRecvClear pStream
   oxCloseStream pStream
end qsOnionRecvFinish

command qsOnionRecvClear pStream
   put empty into sRxBuf[pStream]
   put empty into sRxState[pStream]
   put empty into sRxTmp[pStream]
   put empty into sRxName[pStream]
   put empty into sRxEnc[pStream]
   put empty into sRxTotal[pStream]
   put empty into sRxGot[pStream]
   put empty into sRxKey[pStream]
   put empty into sRxSave[pStream]
   put empty into sRxDeadline[pStream]
end qsOnionRecvClear

command qsOnionRecvAbort pStream, pMsg
   local tErr
   try
      close file sRxTmp[pStream]
   catch tErr
   end try
   if sRxTmp[pStream] is not empty then
      try
         if there is a file sRxTmp[pStream] then
            delete file sRxTmp[pStream]
         end if
      catch tErr
      end try
   end if
   put "error" into sOnionXfers[pStream]["state"]
   qsSay pMsg, "bad"
   qsOnionRecvClear pStream
   oxCloseStream pStream
end qsOnionRecvAbort

-- Idle watchdog for a receive stream (also catches a dead peer that sends nothing).
command qsOnionRecvWatchdog pStream
   if sRxState[pStream] is empty or sRxState[pStream] is "done" then
      exit qsOnionRecvWatchdog
   end if
   if (the milliseconds - sRxDeadline[pStream]) > kOnionRecvTimeout then
      qsOnionRecvAbort pStream, "The private (Tor) download stalled - closing it. Try the code again."
      exit qsOnionRecvWatchdog
   end if
   send ("qsOnionRecvWatchdog " & pStream) to me in kOnionRecvTimeout milliseconds
end qsOnionRecvWatchdog

-- Flip the "Enable web editing" checkbox (managed two-state; autoHilite off). ON arms
-- the LAN-only editor from the edit password (a fresh Argon2id key + verifier); OFF
-- forgets the password and any live login session. Anything that would leave it half-on
-- (no SodiumXT, blank password, KDF error) reports and leaves the box unchecked.
command qsToggleEdit
   local tPass, tErr
   if sEditOn is "true" then
      qsEditDisable
      qsLog "Editing over the network is off."
      qsPaint
      exit qsToggleEdit
   end if
   put field "qsEditPass" into tPass
   if tPass is empty then
      qsSay "Type a password for it first.", "bad"
      focus on field "qsEditPass"
      exit qsToggleEdit
   end if
   put qsEditEnable(tPass) into tErr
   if tErr is not empty then
      qsSay tErr, "bad"
      exit qsToggleEdit
   end if
   qsLog "Editing is on, for devices on this network only."
   qsEditShowLink
   qsPaint
end qsToggleEdit

-- Shown to a browser when the sender did NOT tick the Tor Browser link checkbox.
function qsHtmlDisabled
   return (qsFsPageTop("Not available") & qsFsIconSprite() & \
      "<main class='card'><header class='hd'><svg class='fi' style='color:#e8a317'><use href='#i-warn'/></svg>" & \
      "<h1>Web download is off</h1></header><div class='msg'>The sender shared this file for the app only. " & \
      "Ask them for the share code, or to turn on the Tor Browser download link.</div></main>" & qsFsPageBottom())
end qsHtmlDisabled

command qsLog pMsg
   if there is no field "qsLog" then
      exit qsLog
   end if
   put the time & "  " & pMsg & return after field "qsLog"
   if the number of lines of field "qsLog" > 300 then
      delete line 1 to (the number of lines of field "qsLog" - 300) of field "qsLog"
   end if
   if sUi["sheet"] is "log" then
      quRoll "qsLog", the formattedHeight of field "qsLog"
   end if
end qsLog

-- ==== THE LINK: a file for anybody with a browser ============================
-- The sender gets https://<site>/<folder>/#q1-<code>. Opening it in a browser
-- opens this same stack as a web page; pasting it into the Receive box of
-- another copy does the same there. The file then goes STRAIGHT from the
-- sender's computer to the recipient's, over a WebRTC data channel
-- (DataChannelXT, which in a browser is the browser's own), and is never stored
-- anywhere on the way.
--
-- A page in a browser can neither join a swarm nor be called up, so the two ends
-- meet at web/share.php, a small post office on an ordinary web server: each
-- leaves the other sealed notes there, first what they need to connect directly.
-- Where two networks allow no direct connection, a small file may pass through
-- that server in sealed pieces (its owner sets how small).
--
-- FOUR LAYERS, each its own handlers:
--   THE CODE AND THE KEYS (qlCode ... qlOpenBox). The link's code is 16 random
--     bytes. Everything else is made from it: the room's name at the server (a
--     hash, so the server cannot turn it back into a link), the key the notes
--     are sealed with, and the key the file is sealed with, into which a
--     passphrase is mixed when there is one. The code stands after the "#",
--     which a browser never sends to a server.
--   THE POST OFFICE (qlNetGo ... qlNetNotes): one request at a time for every
--     link this copy has, sending what waits and bringing what came.
--   THE DIRECT WAY (qlDial ... qlDrop): offer, answer, channel.
--   THE FILE (qlPump, qlTake): the RECIPIENT is in charge. It asks for bytes
--     from where it stands up to a limit, and moves the limit on as it writes
--     them down. So a slow disk is never flooded, and a connection that breaks
--     is taken up again where it stopped, on the same way or another.
--
-- NOTES are "l" or "d" (which key) and base64url of a sealed box. In it:
--   recipient: hi <try> <d or ->       here I am; d: I can connect directly
--              an <try> <sdp>          the answer to an offer
--              w <from> <upto>         send me these bytes (direct way only)
--              m <upto>                ... and on to here
--              rl <n>                  leave me pieces from n on at the server
--              ok                      I have it all;  x  I am leaving
--   sender:    card <locked> <salt> <relay> LF <the list of files>
--              of <try> <sdp>          an offer
--              no <why>                it cannot be sent, in one word
-- On the direct way the same words go as "c" & words, and the file as "p", its
-- place in the file as 15 digits, and the bytes.
--
-- NOTHING here trusts the server: it cannot read a note, make one up, or give
-- one to somebody else (who from and who to are sealed in with it). It can only
-- lose them, or refuse. WHAT IT LEARNS is in docs/what-it-hides.md.

-- May this be the address of a link server's folder? https (or this very
-- computer, for trying things out), a plain set of characters, a slash at the
-- end. It goes into a request and into the page's script, so nothing that could
-- end a string is let through. PURE; pinned in the golden (link_home_ok).
function qlHomeOk pUrl
   local tCh, tLen
   put the number of chars of pUrl into tLen
   if tLen < 12 or tLen > 200 or char -1 of pUrl is not "/" then
      return false
   end if
   if not (pUrl begins with "https://" or pUrl begins with "http://127.0.0.1:" or pUrl begins with "http://localhost:") then
      return false
   end if
   repeat for each char tCh in toLower(pUrl)
      if offset(tCh, "abcdefghijklmnopqrstuvwxyz0123456789-._~:/%") is 0 then
         return false
      end if
   end repeat
   return true
end qlHomeOk

-- The folder this copy opens its links at: in a browser the page's own, else the
-- one from Settings, else openxtalk.org's.
function qlHome
   local tUrl
   if qsInBrowser() then
      put qsJs("location.origin+location.pathname.replace(/[^\/]*$/,'')") into tUrl
      return tUrl
   end if
   put sPref["home"] into tUrl
   if qlHomeOk(tUrl) then
      return tUrl
   end if
   return kQlHome
end qlHome

-- 16 bytes as 26 letters and digits, and back. Lower case, with no letter that
-- looks like a digit (Crockford's alphabet), so that a code read out over the
-- phone still works. PURE; pinned in the golden (link_code, link_secret).
function qlCode pBytes
   local tI, tHeld, tBits, tOut, tDiv
   put 0 into tHeld
   put 0 into tBits
   put empty into tOut
   repeat with tI = 1 to the number of bytes in pBytes
      put tHeld * 256 + byteToNum(byte tI of pBytes) into tHeld
      add 8 to tBits
      repeat while tBits >= 5
         put 2 ^ (tBits - 5) into tDiv
         put char ((tHeld div tDiv) + 1) of kQlLetters after tOut
         put tHeld mod tDiv into tHeld
         subtract 5 from tBits
      end repeat
   end repeat
   if tBits > 0 then
      put char ((tHeld * (2 ^ (5 - tBits))) + 1) of kQlLetters after tOut
   end if
   return tOut
end qlCode

function qlSecret pCode
   local tCh, tAt, tHeld, tBits, tOut, tDiv, tCode
   put toLower(pCode) into tCode
   replace "o" with "0" in tCode
   replace "i" with "1" in tCode
   replace "l" with "1" in tCode
   if the number of chars of tCode is not 26 then
      return empty
   end if
   put 0 into tHeld
   put 0 into tBits
   put empty into tOut
   repeat for each char tCh in tCode
      put offset(tCh, kQlLetters) into tAt
      if tAt is 0 then
         return empty
      end if
      put tHeld * 32 + tAt - 1 into tHeld
      add 5 to tBits
      if tBits >= 8 then
         put 2 ^ (tBits - 8) into tDiv
         put numToByte(tHeld div tDiv) after tOut
         put tHeld mod tDiv into tHeld
         subtract 8 from tBits
      end if
   end repeat
   return tOut
end qlSecret

function qlLinkText pHome, pCode
   return pHome & kQlMark & pCode
end qlLinkText

-- What a pasted link says: "home" (the folder of its server) and "code", or
-- "err" in words. A code alone is a link at this copy's own server. PURE; pinned
-- in the golden (link_parse).
function qlLinkParse pText, pMyHome
   local tA, tAt, tHome, tCode, tCh, tClean
   put empty into tA["err"]
   put empty into tA["home"]
   put empty into tA["code"]
   put offset(kQlMark, pText) into tAt
   if tAt > 0 then
      put char 1 to (tAt - 1) of pText into tHome
      put char (tAt + the number of chars of kQlMark) to -1 of pText into tCode
      -- the page's file, when the address was copied with it, is not the folder
      repeat while the number of chars of tHome > 8 and char -1 of tHome is not "/"
         delete char -1 of tHome
      end repeat
   else
      put pMyHome into tHome
      put char 4 to -1 of pText into tCode
   end if
   if not qlHomeOk(tHome) then
      put "That is not a link from No Cloud Quick Share." into tA["err"]
      return tA
   end if
   -- a full stop or a bracket that a message put behind the link is not part of it
   put empty into tClean
   repeat for each char tCh in toLower(tCode)
      if offset(tCh, "abcdefghijklmnopqrstuvwxyz0123456789") is 0 then
         exit repeat
      end if
      put tCh after tClean
   end repeat
   if the number of chars of tClean is not 26 then
      put "That link is not whole. Ask for it again, and copy all of it." into tA["err"]
      return tA
   end if
   put tHome into tA["home"]
   put tClean into tA["code"]
   return tA
end qlLinkParse

-- Does this text hold a link (or its code)? PURE.
function qlLooksLikeLink pText
   return (offset(kQlMark, pText) > 0 or (pText begins with "q1-" and the number of chars of pText is 29))
end qlLooksLikeLink

-- A key (or the room's name) made from the link's 16 bytes: BLAKE2b with the
-- secret as its key and what it is for as its message. With a passphrase, the
-- file's key is made from both, so the link alone opens nothing.
function qlKey pSecret, pUse, pPassKey
   if pPassKey is empty then
      return sxHashKeyed(textEncode("nocloud-q1 " & pUse, "UTF-8"), pSecret, 32)
   end if
   return sxHashKeyed(textEncode("nocloud-q1 locked " & pUse, "UTF-8"), pSecret & pPassKey, 32)
end qlKey

function qlRoom pSecret
   return textDecode(sxBin2Hex(qlKey(pSecret, "room", empty)), "ASCII")
end qlRoom

function qlPassKey pPass, pSalt
   return sxPwHash(textEncode(pPass, "UTF-8"), pSalt, 32, "2", sxPwMemInteractive())
end qlPassKey

-- base64url with no padding: plain letters whatever is in it, which no form and
-- no filter on the way can trip over. PURE; pinned in the golden (link_wrap).
function qlWrap pBytes
   local tOut
   put base64Encode(pBytes) into tOut
   replace return with empty in tOut
   replace numToChar(13) with empty in tOut
   replace "=" with empty in tOut
   replace "+" with "-" in tOut
   replace "/" with "_" in tOut
   return tOut
end qlWrap

function qlUnwrap pText
   local tText
   if pText is empty or not matchText(pText, "^[A-Za-z0-9_-]+$") then
      return empty
   end if
   put pText into tText
   replace "-" with "+" in tText
   replace "_" with "/" in tText
   repeat while the number of chars of tText mod 4 > 0
      put "=" after tText
   end repeat
   return base64Decode(tText)
end qlUnwrap

-- A whole number from 0 up, written the one way it can be, or empty. PURE.
function qlNum pText
   if the number of chars of pText > 15 or not matchText(pText, "^(0|[1-9][0-9]*)$") then
      return empty
   end if
   return pText + 0
end qlNum

function qlBox pPlain, pAd, pKey
   return sxAeadEncrypt(pPlain, textEncode(pAd, "ASCII"), pKey)
end qlBox

-- Two names of hex digits, the same or not: a letter in front, because the engine
-- would compare two of them that look like numbers AS numbers (engine note 2.11).
function qlSame pA, pB
   return (("h" & pA) is ("h" & pB))
end qlSame

-- What was in a box, or empty when it was not sealed with this key by that end
-- for this one. (A box is never empty inside: it has a word in it at least.)
function qlOpenBox pBox, pAd, pKey
   local tPlain, tErr
   if the number of bytes in pBox < 41 then
      return empty
   end if
   try
      put sxAeadDecrypt(pBox, textEncode(pAd, "ASCII"), pKey) into tPlain
   catch tErr
      return empty
   end try
   return tPlain
end qlOpenBox

-- ---- the list of files --------------------------------------------------------
-- A name from somebody else, made safe to put on this disk: a path of plain
-- parts below the folder it goes into, never above it, never hidden, with
-- nothing a file system trips over and none of the marks that turn text round
-- (which can make "photo_gpj.exe" read as "photo_exe.jpg"). Empty when there is
-- nothing left. PURE; pinned adversarially in the golden (link_safe_path).
function qlSafePath pPath
   local tPart, tOut, tN, tCh, tNum, tStem, tPath
   put pPath into tPath
   replace "\" with "/" in tPath
   put 0 into tN
   put empty into tOut
   set the itemDelimiter to "/"
   repeat for each item tPart in tPath
      put empty into tStem
      repeat for each codepoint tCh in tPart
         put codepointToNum(tCh) into tNum
         if tNum < 32 or tNum is 127 or (tNum >= 8206 and tNum <= 8207) \
               or (tNum >= 8234 and tNum <= 8238) or (tNum >= 8294 and tNum <= 8297) then
            next repeat
         end if
         if offset(tCh, "<>:|?*" & quote) > 0 then
            put "_" after tStem
         else
            put tCh after tStem
         end if
      end repeat
      repeat while char 1 of tStem is space
         delete char 1 of tStem
      end repeat
      repeat while char -1 of tStem is space or char -1 of tStem is "."
         delete char -1 of tStem
      end repeat
      if tStem is empty then
         next repeat
      end if
      if char 1 of tStem is "." then
         put "_" into char 1 of tStem
      end if
      set the itemDelimiter to "."
      put toLower(item 1 of tStem) into tCh
      if tCh is among the items of "con.prn.aux.nul.com1.com2.com3.com4.com5.com6.com7.com8.com9.lpt1.lpt2.lpt3.lpt4.lpt5.lpt6.lpt7.lpt8.lpt9" then
         put "_" before tStem
      end if
      if the number of chars of tStem > 120 then
         if the number of items of tStem > 1 and the number of chars of the last item of tStem < 12 then
            put char 1 to 100 of tStem & "." & the last item of tStem into tStem
         else
            put char 1 to 120 of tStem into tStem
         end if
      end if
      set the itemDelimiter to "/"
      add 1 to tN
      if tN > 32 then
         return empty
      end if
      if tOut is not empty then
         put "/" after tOut
      end if
      put tStem after tOut
   end repeat
   return tOut
end qlSafePath

-- The list as it travels: "1", the bytes in all, how many files, and the title;
-- then a line a file, its size and its path. PURE; pinned in the golden.
function qlListText pTitle, pTotal, pCount, pLines
   local tTitle
   put pTitle into tTitle
   replace tab with space in tTitle
   replace return with space in tTitle
   return "1" & tab & pTotal & tab & pCount & tab & tTitle & return & pLines
end qlListText

-- ... and read again, by somebody who believes none of it: "title", "total",
-- "count" and "lines" with paths made safe and no two alike, or empty when the
-- numbers do not add up. PURE; pinned in the golden (link_list_read).
function qlListRead pText
   local tA, tHead, tLine, tSize, tPath, tSum, tN, tSeen, tTry, tI, tLines, tTitle
   put line 1 of pText into tHead
   set the itemDelimiter to tab
   if item 1 of tHead is not "1" or qlNum(item 2 of tHead) is empty or qlNum(item 3 of tHead) is empty then
      return empty
   end if
   put 0 into tSum
   put 0 into tN
   put empty into tLines
   repeat for each line tLine in (line 2 to -1 of pText)
      set the itemDelimiter to tab
      put qlNum(item 1 of tLine) into tSize
      if tSize is empty then
         return empty
      end if
      put qlSafePath(item 2 of tLine) into tPath
      if tPath is empty then
         put "file" into tPath
      end if
      -- two names that differ only in what was taken out of them, or in case
      -- (one file, on a Windows or a Mac disk)
      put tPath into tTry
      put 1 into tI
      repeat while tSeen[qsHexKey(toLower(tTry))] is not empty
         add 1 to tI
         put qlNumbered(tPath, tI) into tTry
      end repeat
      put "x" into tSeen[qsHexKey(toLower(tTry))]
      put tSize & tab & tTry & return after tLines
      add tSize to tSum
      add 1 to tN
   end repeat
   set the itemDelimiter to tab
   if tN < 1 or tN > kQlMaxFiles or tN is not item 3 of tHead or tSum is not item 2 of tHead then
      return empty
   end if
   delete char -1 of tLines
   put tLines into tA["lines"]
   put tSum into tA["total"]
   put tN into tA["count"]
   put qlSafePath(item 4 of tHead) into tTitle
   replace "/" with "_" in tTitle
   if tN is 1 then
      set the itemDelimiter to tab
      put item 2 of tLines into tTry
      if not (tTry contains "/") then
         put tTry into tTitle
      end if
   end if
   if tTitle is empty then
      put "Shared files" into tTitle
   end if
   put tTitle into tA["title"]
   return tA
end qlListRead

-- "report.pdf" and 2 make "report (2).pdf". PURE.
function qlNumbered pPath, pN
   local tDir, tLeaf, tKind
   set the itemDelimiter to "/"
   put the last item of pPath into tLeaf
   put char 1 to (0 - the number of chars of tLeaf - 1) of pPath into tDir
   if tLeaf is pPath then
      put empty into tDir
   end if
   put empty into tKind
   set the itemDelimiter to "."
   if the number of items of tLeaf > 1 and the number of chars of the last item of tLeaf < 12 then
      put "." & the last item of tLeaf into tKind
      delete the last item of tLeaf
   end if
   return tDir & tLeaf & " (" & pN & ")" & tKind
end qlNumbered

-- A name that is still free in that folder.
function qlFreePath pFolder, pLeaf
   local tI, tLeaf
   put pLeaf into tLeaf
   put 1 into tI
   repeat while there is a file (pFolder & "/" & tLeaf) or there is a folder (pFolder & "/" & tLeaf)
      add 1 to tI
      put qlNumbered(pLeaf, tI) into tLeaf
   end repeat
   return pFolder & "/" & tLeaf
end qlFreePath

-- What was dropped or chosen (a path a line), as one list: "title", "total",
-- "count", "lines", and in "src" where each file stands on this disk and at which
-- byte of the whole it begins. "err" in words when it cannot be sent.
function qlGather pPaths
   local tA, tPath, tLeaf, tSize, tItems
   put 0 into tA["total"]
   put 0 into tA["count"]
   put empty into tA["lines"]
   put empty into tA["err"]
   put 0 into tItems
   repeat for each line tPath in pPaths
      if tPath is empty then
         next repeat
      end if
      replace "\" with "/" in tPath
      if char -1 of tPath is "/" then
         delete char -1 of tPath
      end if
      add 1 to tItems
      set the itemDelimiter to "/"
      put the last item of tPath into tLeaf
      if there is a file tPath then
         put qsFileSize(tPath) into tSize
         if tSize is empty then
            put "This file cannot be read: " & tLeaf into tA["err"]
            return tA
         end if
         qlGatherOne tA, tPath, tLeaf, tSize
      else if there is a folder tPath then
         qlGatherFolder tA, tPath, tLeaf, 1
      else
         put "This is not there any more: " & tLeaf into tA["err"]
         return tA
      end if
      if tA["err"] is not empty then
         return tA
      end if
   end repeat
   if tA["count"] is 0 then
      put "There are no files in that." into tA["err"]
      return tA
   end if
   delete char -1 of tA["lines"]
   if tItems is 1 then
      put tLeaf into tA["title"]
   else
      put tA["count"] & " files" into tA["title"]
   end if
   return tA
end qlGather

command qlGatherOne @pA, pPath, pName, pSize
   local tN
   if pA["count"] >= kQlMaxFiles then
      put "That is more than " & kQlMaxFiles & " files. Put them in a zip file and send that." into pA["err"]
      exit qlGatherOne
   end if
   add 1 to pA["count"]
   put pA["count"] into tN
   put pA["total"] into pA["src"][tN]["at"]
   put pSize into pA["src"][tN]["size"]
   put pPath into pA["src"][tN]["path"]
   add pSize to pA["total"]
   put pSize & tab & pName & return after pA["lines"]
end qlGatherOne

command qlGatherFolder @pA, pPath, pName, pDepth
   local tNames, tList, tLine, tLeaf, tErr, tI, tSize, tPairs
   if pDepth > 30 then
      put "The folders in that go too deep. Put them in a zip file and send that." into pA["err"]
      exit qlGatherFolder
   end if
   -- the names from the plain list, because the detailed one writes "?" for every
   -- letter this system's own character set does not have; the sizes from the
   -- detailed one, line for line, or by looking where the two do not agree
   try
      put files(pPath) into tNames
      put files(pPath, "detailed") into tList
   catch tErr
      put empty into tNames
   end try
   split tList by return
   put empty into tPairs
   put 0 into tI
   repeat for each line tLeaf in tNames
      add 1 to tI
      -- what a system keeps for itself (.DS_Store) is nobody's file
      if char 1 of tLeaf is "." then
         next repeat
      end if
      put tList[tI] into tLine
      set the itemDelimiter to comma
      if ("n" & item 1 of tLine) is ("n" & urlEncode(tLeaf)) and item 2 of tLine is an integer then
         put item 2 of tLine into tSize
      else
         put qsFileSize(pPath & "/" & tLeaf) into tSize
      end if
      if tSize is an integer then
         put tLeaf & tab & tSize & return after tPairs
      end if
   end repeat
   sort lines of tPairs by toLower(each)
   repeat for each line tLine in tPairs
      set the itemDelimiter to tab
      put the last item of tLine into tSize
      put char 1 to (0 - the number of chars of tSize - 2) of tLine into tLeaf
      qlGatherOne pA, pPath & "/" & tLeaf, pName & "/" & tLeaf, tSize
      if pA["err"] is not empty then
         exit qlGatherFolder
      end if
   end repeat
   try
      put folders(pPath) into tList
   catch tErr
      put empty into tList
   end try
   sort lines of tList
   repeat for each line tLeaf in tList
      if char 1 of tLeaf is "." then
         next repeat
      end if
      qlGatherFolder pA, pPath & "/" & tLeaf, pName & "/" & tLeaf, pDepth + 1
      if pA["err"] is not empty then
         exit qlGatherFolder
      end if
   end repeat
end qlGatherFolder

-- ---- can this copy do it? -------------------------------------------------------
-- "true" when notes can be sealed, which is all a link needs: without
-- DataChannelXT small files still go through the server.
function qlCanLink
   return (sCanEncrypt is "true")
end qlCanLink

function qlCanDirect
   local tErr
   if sQlDirect is empty then
      put "false" into sQlDirect
      if sPref["direct"] is not "false" then
         try
            if dcInit() is 0 then
               put "true" into sQlDirect
            end if
         catch tErr
            qsLog "DataChannelXT did not answer, so links go through the server only: " & line 1 of tErr
         end try
      end if
   end if
   return (sQlDirect is "true")
end qlCanDirect

-- ---- opening and closing ---------------------------------------------------------
-- SEND: a new link for what qlGather (or the page's file chooser) found. Returns
-- the link's name in this script ("s1"), or empty with the reason in `sQlWhy`.
function qlShare pGather, pPass
   local tE, tSecret, tSalt, tList, tErr, tKey
   put empty into sQlWhy
   if not qlCanLink() then
      put "A link needs SodiumXT to lock the file. " & qsEncryptAdvice() into sQlWhy
      return empty
   end if
   try
      put sxRandomBytes(16) into tSecret
      put compress(textEncode(qlListText(pGather["title"], pGather["total"], pGather["count"], pGather["lines"]), "UTF-8")) into tList
      if the number of bytes in tList > kQlMaxList then
         put "That is too many files for one link. Put them in a zip file and send that." into sQlWhy
         return empty
      end if
      add 1 to sQlSerial
      put "s" & sQlSerial into tE
      if pPass is not empty then
         put sxRandomBytes(sxPwSaltBytes()) into tSalt
         put qlKey(tSecret, "file", qlPassKey(pPass, tSalt)) into tKey
         put qlBox(tList, "list", tKey) into tList
      else
         put empty into tSalt
         put qlKey(tSecret, "file", empty) into tKey
      end if
      qlNewEnd tE, "host", qlHome(), tSecret
   catch tErr
      put "The link could not be made: " & line 1 of tErr into sQlWhy
      return empty
   end try
   put tKey into sQl[tE]["fileKey"]
   put tSalt into sQl[tE]["salt"]
   put (pPass is not empty) into sQl[tE]["locked"]
   put pPass into sQl[tE]["phrase"]
   put tList into sQl[tE]["list"]
   put pGather["title"] into sQl[tE]["title"]
   put pGather["total"] into sQl[tE]["total"]
   put pGather["count"] into sQl[tE]["count"]
   put pGather["src"] into sQl[tE]["src"]
   put pGather["page"] into sQl[tE]["page"]
   put qlLinkText(sQl[tE]["url"], qlCode(tSecret)) into sQl[tE]["link"]
   put "opening" into sQl[tE]["state"]
   put 0 into sQl[tE]["given"]
   put (sPref["relay"] is not "false") into sQl[tE]["relayOk"]
   qlPageBusy
   qlKick
   return tE
end qlShare

-- RECEIVE: go and look for the sender of a link. Nothing is asked of them but
-- the list of files, until the user says yes (qlWant).
function qlLookFor pParsed
   local tE, tSecret, tErr
   put empty into sQlWhy
   if not qlCanLink() then
      put "A link needs SodiumXT to unlock the file. " & qsEncryptAdvice() into sQlWhy
      return empty
   end if
   put qlSecret(pParsed["code"]) into tSecret
   if tSecret is empty then
      put "That link is not whole. Ask for it again, and copy all of it." into sQlWhy
      return empty
   end if
   try
      add 1 to sQlSerial
      put "r" & sQlSerial into tE
      qlNewEnd tE, "join", pParsed["home"], tSecret
   catch tErr
      put "The link could not be read: " & line 1 of tErr into sQlWhy
      return empty
   end try
   put qlLinkText(pParsed["home"], pParsed["code"]) into sQl[tE]["link"]
   put "reach" into sQl[tE]["state"]
   put 0 into sQl[tE]["got"]
   qlNewPeer tE, "host"
   qlHello tE
   qlKick
   return tE
end qlLookFor

command qlNewEnd pE, pRole, pUrl, pSecret
   local tA
   put pRole into tA["role"]
   put pUrl into tA["url"]
   put pSecret into tA["secret"]
   put qlRoom(pSecret) into tA["room"]
   put qlKey(pSecret, "note", empty) into tA["noteKey"]
   if pRole is "host" then
      put "host" into tA["me"]
   else
      put textDecode(sxBin2Hex(sxRandomBytes(8)), "ASCII") into tA["me"]
   end if
   put textDecode(sxBin2Hex(sxRandomBytes(16)), "ASCII") into tA["pass"]
   put "0" into tA["epoch"]
   put 0 into tA["after"]
   put 0 into tA["sent"]
   put empty into tA["box"]
   put 0 into tA["lastMs"]
   put 0 into tA["holdMs"]
   put 0 into tA["fails"]
   put false into tA["met"]
   put the milliseconds into tA["madeMs"]
   put tA into sQl[pE]
end qlNewEnd

command qlNewPeer pE, pWho
   local tA, tK, tMe
   put pE & "|" & pWho into tK
   put sQl[pE]["me"] into tMe
   put pE into tA["e"]
   put pWho into tA["who"]
   put "nq1 " & sQl[pE]["room"] & space & tMe & ">" & pWho into tA["adOut"]
   put "nq1 " & sQl[pE]["room"] & space & pWho & ">" & tMe into tA["adIn"]
   put 0 into tA["try"]
   put 0 into tA["misses"]
   put 0 into tA["helloMs"]
   put 0 into tA["dropMs"]
   put false into tA["up"]
   put empty into tA["dc"]
   put "hello" into tA["state"]
   put the milliseconds into tA["seenMs"]
   put 0 into tA["at"]
   put 0 into tA["upto"]
   put 0 into tA["got"]
   put tA into sQp[tK]
end qlNewPeer

-- The end of a link, at either end. pWhy empty: the user stopped it.
command qlClose pE
   local tK, tErr
   if sQl[pE] is not an array then
      exit qlClose
   end if
   repeat for each line tK in the keys of sQp
      if sQp[tK]["e"] is pE then
         if sQl[pE]["role"] is "host" and sQp[tK]["state"] is not "done" then
            qlTell tK, "no" & tab & "over"
         else if sQl[pE]["role"] is "join" and sQl[pE]["state"] is not "done" then
            qlTell tK, "x"
         end if
         if sQp[tK]["dc"] is not empty then
            -- a moment for the last word to go out
            send "qlFreeLater" && sQp[tK]["dc"] to me in 1200 milliseconds
            delete variable sQlDc[sQp[tK]["dc"]]
         end if
         delete variable sQp[tK]
      end if
   end repeat
   qlSayBye pE
   qlPutAway pE
   if sQl[pE]["page"] is not empty then
      get qsJs("window.nc.forget(" & sQl[pE]["page"] & ");''")
   end if
   delete variable sQl[pE]
   qlPageBusy
   qlKick
end qlClose

command qlFreeLater pDc
   local tErr
   try
      dcFreePeer pDc
   catch tErr
   end try
end qlFreeLater

-- One last section for the server: this end is leaving.
command qlSayBye pE
   if sQl[pE]["off"] is "true" or sQl[pE]["met"] is not true then
      put "true" into sQl[pE]["off"]
      exit qlSayBye
   end if
   put "true" into sQl[pE]["off"]
   put sQl[pE]["url"] & tab & qlSection(sQl[pE], "bye") & return after sQlByes
end qlSayBye

function qlSection pA, pOp
   return "=" & tab & pOp & tab & pA["room"] & tab & pA["me"] & tab & pA["pass"] \
         & tab & pA["epoch"] & tab & pA["after"] & tab & pA["sent"]
end qlSection

-- The app is closing: say goodbye now, and wait for it only a moment. (A browser
-- does it with a beacon as the page goes: web/index.html.)
command qlQuit
   local tE, tK, tUrl, tLine, tText, tWas, tErr
   repeat for each line tE in the keys of sQl
      qlSayBye tE
      qlPutAway tE
   end repeat
   repeat for each line tK in the keys of sQp
      if sQp[tK]["dc"] is not empty then
         qlFreeLater sQp[tK]["dc"]
      end if
   end repeat
   if sQlByes is not empty and not qsInBrowser() then
      set the itemDelimiter to tab
      put item 1 of line 1 of sQlByes into tUrl
      put "NQ1" into tText
      repeat for each line tLine in sQlByes
         if item 1 of tLine is tUrl then
            put return & item 2 to -1 of tLine after tText
         end if
      end repeat
      put the socketTimeoutInterval into tWas
      try
         set the socketTimeoutInterval to 2500
         post "m=" & qlWrap(tText) to url (tUrl & "share.php")
      catch tErr
      end try
      set the socketTimeoutInterval to tWas
   end if
   put empty into sQlByes
   put empty into sQl
   put empty into sQp
   put empty into sQlDc
   put empty into sQn
   put "false" into sQlOn
end qlQuit

-- ---- notes -----------------------------------------------------------------------
-- Leaves a note for the other end at the server. pKey: "l", the link's own key,
-- or "d", the file's, which only somebody with the passphrase has.
command qlNote pK, pWords, pKey
   local tE, tBox, tKey
   put sQp[pK]["e"] into tE
   if pKey is "d" then
      put sQl[tE]["fileKey"] into tKey
   else
      put sQl[tE]["noteKey"] into tKey
   end if
   put qlBox(textEncode(pWords, "UTF-8"), sQp[pK]["adOut"], tKey) into tBox
   put ">" & tab & sQp[pK]["who"] & tab & pKey & qlWrap(tBox) & return after sQl[tE]["box"]
end qlNote

-- The same for words with bytes behind them (the list of files).
command qlNoteBytes pK, pWords, pBytes
   local tE, tBox
   put sQp[pK]["e"] into tE
   put qlBox(textEncode(pWords & return, "UTF-8") & pBytes, sQp[pK]["adOut"], sQl[tE]["noteKey"]) into tBox
   put ">" & tab & sQp[pK]["who"] & tab & "l" & qlWrap(tBox) & return after sQl[tE]["box"]
end qlNoteBytes

-- Says something to the other end the quickest way there is.
command qlTell pK, pWords
   local tE, tRes, tErr
   put sQp[pK]["e"] into tE
   if sQp[pK]["up"] and sQl[tE]["fileKey"] is not empty then
      try
         put dcSendData(sQp[pK]["ch"], qlBox(textEncode("c" & pWords, "UTF-8"), sQp[pK]["adOut"], sQl[tE]["fileKey"])) into tRes
      catch tErr
         put -1 into tRes
      end try
      if tRes is 0 then
         exit qlTell
      end if
   end if
   if sQl[tE]["fileKey"] is not empty then
      qlNote pK, pWords, "d"
   else
      qlNote pK, pWords, "l"
   end if
end qlTell

command qlHello pE
   local tK, tFlag
   put pE & "|host" into tK
   if qlCanDirect() then
      put "d" into tFlag
   else
      put "-" into tFlag
   end if
   put the milliseconds into sQp[tK]["helloMs"]
   qlNote tK, "hi" & tab & sQp[tK]["try"] & tab & tFlag, "l"
end qlHello

-- ---- the clockwork -----------------------------------------------------------------
command qlKick
   if sQlOn is not "true" then
      put "true" into sQlOn
      send "qlTick" to me in 0 milliseconds
   end if
end qlKick

on qlTick
   local tErr, tBusy
   -- pin the stack: a `send ... in` tick has no defaultStack guarantee, and every
   -- control this reaches is named unqualified (OXT-ENGINE-NOTES 5.3)
   set the defaultStack to the short name of this stack
   if sQlOn is not "true" then
      exit qlTick
   end if
   try
      qlNetCollect
      qlEvents
      qlPump
      qlClock
      qlNetGo
   catch tErr
      qsLog "link: a step failed and was left out: " & line 1 of tErr
   end try
   if the keys of sQl is empty and sQlByes is empty and sQn["busy"] is not "true" then
      put "false" into sQlOn
      exit qlTick
   end if
   send "qlTick" to me in qlTickMs() milliseconds
end qlTick

-- How soon to look again: at once while a file is moving, seldom while nothing is.
function qlTickMs
   local tK, tMs
   put 250 into tMs
   if sQn["busy"] is "true" then
      put 60 into tMs
   end if
   repeat for each key tK in sQp
      if sQp[tK]["moving"] is true then
         return 4
      end if
      if sQp[tK]["dc"] is not empty and not sQp[tK]["up"] then
         put 40 into tMs
      end if
   end repeat
   return tMs
end qlTickMs

-- How long to leave the server alone, in milliseconds. A sender that waits for
-- somebody looks often at first and more seldom as time goes by; an end that is
-- finding its way to the other looks often; once both are connected directly the
-- server is only there for whoever comes next. PURE; pinned in the golden.
function qlPollMs pRole, pAgeMs, pBusy, pUp
   if pBusy then
      return 700
   end if
   if pRole is "join" then
      if pUp then
         return 20000
      end if
      if pAgeMs < 60000 then
         return 1200
      end if
      return 4000
   end if
   if pAgeMs < 180000 then
      return 1500
   end if
   if pAgeMs < 900000 then
      return 3000
   end if
   return 8000
end qlPollMs

-- What the time has to say about each end and each recipient.
command qlClock
   local tNow, tK, tE, tP, tWait
   put the milliseconds into tNow
   if tNow - sQlClockMs < 200 then
      exit qlClock
   end if
   put tNow into sQlClockMs
   repeat for each line tK in the keys of sQp
      put sQp[tK]["e"] into tE
      if sQl[tE] is not an array then
         delete variable sQp[tK]
         next repeat
      end if
      if sQp[tK]["state"] is not "done" and sQl[tE]["state"] is not "done" then
         qlRate tK, tNow
      end if
      if sQp[tK]["dc"] is not empty and not sQp[tK]["up"] then
         if sQp[tK]["dial"] is "gather" and tNow - sQp[tK]["dialMs"] > kQlGatherMs then
            qlBlob tK          -- with the ways found so far
         else if tNow - sQp[tK]["dialMs"] > kQlDialMs then
            qlDrop tK, "no direct way was found in time"
         end if
      end if
      if sQp[tK]["up"] and sQp[tK]["badMs"] is not empty and tNow - sQp[tK]["badMs"] > 8000 then
         qlDrop tK, "the direct connection broke"
      end if
      if sQl[tE]["role"] is "join" then
         qlClockJoin tE, tK, tNow
      else
         qlClockHost tE, tK, tNow
      end if
   end repeat
end qlClock

command qlClockHost pE, pK, pNow
   -- a recipient who has gone without a word is not waited for
   if sQp[pK]["state"] is "going" and sQp[pK]["moving"] is not true and not sQp[pK]["up"] \
         and pNow - sQp[pK]["seenMs"] > 60000 then
      put "gone" into sQp[pK]["state"]
      put empty into sQp[pK]["relNeed"]
      qsLog "link: a recipient left before the end of " & sQl[pE]["title"]
      qsTouched
   end if
end qlClockHost

command qlClockJoin pE, pK, pNow
   local tState
   put sQl[pE]["state"] into tState
   if tState is "reach" or tState is "absent" then
      -- the sender may have come back with an empty letter box
      if sQl[pE]["met"] and pNow - sQp[pK]["helloMs"] > 6000 and sQl[pE]["box"] is empty then
         qlHello pE
      end if
      if tState is "absent" and pNow - sQl[pE]["madeMs"] > 1800000 then
         qlFail pE, "gone"
      end if
      exit qlClockJoin
   end if
   if tState is not "run" then
      exit qlClockJoin
   end if
   if sQp[pK]["up"] then
      if sQl[pE]["route"] is not "direct" then
         qlAskDirect pE, pK
      else if pNow - sQl[pE]["movedMs"] > 15000 then
         qlDrop pK, "the direct connection went quiet"
      end if
      exit qlClockJoin
   end if
   if sQp[pK]["dc"] is not empty then
      exit qlClockJoin           -- still finding a direct way
   end if
   if sQl[pE]["route"] is "relay" then
      exit qlClockJoin
   end if
   -- no direct way (any more). Once more from the start, then the server
   if qlCanDirect() and sQp[pK]["misses"] < kQlTries then
      -- ask again soon after a break, or when nothing came of the last time
      if (sQp[pK]["dropMs"] > sQp[pK]["helloMs"] and pNow - sQp[pK]["dropMs"] > 700) \
            or pNow - sQp[pK]["helloMs"] > kQlDialMs then
         add 1 to sQp[pK]["misses"]
         add 1 to sQp[pK]["try"]
         put "dial" into sQl[pE]["route"]
         qlHello pE
      end if
      exit qlClockJoin
   end if
   if qlMayRelay(pE) then
      put "relay" into sQl[pE]["route"]
      put pNow into sQl[pE]["movedMs"]
      put 0 into sQl[pE]["pieceMs"]
      qsLog "link: no direct way to the sender, so the file comes through " & sQl[pE]["url"] & ", sealed"
      -- whole pieces only: what came directly may end in the middle of one
      qlRewind pE, (sQl[pE]["got"] div kQlBlock) * kQlBlock
      qlNote pK, "rl" & tab & (sQl[pE]["got"] div kQlBlock), "d"
      qsTouched
   else
      qlFail pE, "noway"
   end if
end qlClockJoin

function qlMayRelay pE
   return (sQl[pE]["cardRelay"] is "1" and sQl[pE]["relayMax"] is a number and sQl[pE]["total"] <= sQl[pE]["relayMax"])
end qlMayRelay

command qlRate pK, pNow
   -- bytes a second, evened out over a few seconds
   local tDone, tPast, tNew
   if sQl[sQp[pK]["e"]]["role"] is "join" then
      put sQl[sQp[pK]["e"]]["got"] into tDone
   else
      put sQp[pK]["got"] into tDone
   end if
   if sQp[pK]["rateMs"] is empty then
      put pNow into sQp[pK]["rateMs"]
      put tDone into sQp[pK]["rateAt"]
      exit qlRate
   end if
   put pNow - sQp[pK]["rateMs"] into tPast
   if tPast < 1000 then
      exit qlRate
   end if
   put max(0, (tDone - sQp[pK]["rateAt"]) * 1000 / tPast) into tNew
   if sQp[pK]["rate"] is a number and sQp[pK]["rate"] > 0 then
      put sQp[pK]["rate"] * 0.6 + tNew * 0.4 into tNew
   end if
   put tNew into sQp[pK]["rate"]
   put pNow into sQp[pK]["rateMs"]
   put tDone into sQp[pK]["rateAt"]
end qlRate

-- ---- the post office ------------------------------------------------------------------
-- One request at a time, whatever it is for: on the desktop `post` waits for its
-- answer (and lets messages through meanwhile), so a second one started inside it
-- would only hold the first one up.
command qlNetGo
   local tNow, tE, tDue, tUrl, tText, tSize, tLine, tN, tFly, tRest, tLines, tK
   put the milliseconds into tNow
   if sQn["busy"] is "true" then
      if tNow - sQn["goMs"] > kQlNetMs then
         qlNetDone "no", "no answer in " & (kQlNetMs div 1000) & " seconds"
      end if
      exit qlNetGo
   end if
   -- a piece of a relayed file, unless notes are waiting: they go first
   put empty into tDue
   put empty into tUrl
   repeat for each key tE in sQl
      if sQl[tE]["off"] is "true" or tNow < sQl[tE]["holdMs"] then
         next repeat
      end if
      if sQl[tE]["box"] is not empty or tNow - sQl[tE]["lastMs"] >= qlDueMs(tE, tNow) then
         if tUrl is empty then
            put sQl[tE]["url"] into tUrl
         end if
         if sQl[tE]["url"] is tUrl then
            put tE & return after tDue
         end if
      end if
   end repeat
   if tDue is empty and sQlByes is empty then
      qlPieceGo tNow
      exit qlNetGo
   end if
   put "NQ1" into tText
   put 0 into tSize
   if tUrl is empty then
      put sQlByes into tRest
      set the itemDelimiter to tab
      put item 1 of line 1 of tRest into tUrl
   end if
   put empty into sQn
   repeat for each line tE in line 1 to 20 of tDue
      put return & qlSection(sQl[tE], qlOp(tE)) after tText
      put 0 into tFly
      put empty into tLines
      repeat for each line tLine in sQl[tE]["box"]
         add the number of chars of tLine to tSize
         if (tSize > 90000 and tSize > the number of chars of tLine) or tFly >= 100 then
            exit repeat
         end if
         add 1 to tFly
         put return & tLine after tLines
      end repeat
      put tLines after tText
      put tFly into sQn["fly"][tE]
      put tE & return after sQn["order"]
      put tNow into sQl[tE]["lastMs"]
   end repeat
   -- goodbyes go along, once: a link that was stopped has nobody to try again for
   put empty into tRest
   set the itemDelimiter to tab
   repeat for each line tLine in sQlByes
      if item 1 of tLine is tUrl then
         put return & item 2 to -1 of tLine after tText
      else
         put tLine & return after tRest
      end if
   end repeat
   put tRest into sQlByes
   put "notes" into sQn["kind"]
   qlNetSend tUrl & "share.php", tText, empty
end qlNetGo

function qlOp pE
   if sQl[pE]["role"] is "host" then
      return "host"
   end if
   return "join"
end qlOp

-- How long this end leaves the server alone just now.
function qlDueMs pE, pNow
   local tK, tBusy, tUp, tAge
   put false into tBusy
   put false into tUp
   repeat for each key tK in sQp
      if sQp[tK]["e"] is pE then
         if sQp[tK]["up"] then
            put true into tUp
         else if sQp[tK]["dc"] is not empty then
            put true into tBusy
         else if pNow - sQp[tK]["seenMs"] < 20000 and sQp[tK]["state"] is not "done" and sQp[tK]["state"] is not "gone" then
            put true into tBusy
         end if
      end if
   end repeat
   put pNow - sQl[pE]["madeMs"] into tAge
   if sQl[pE]["role"] is "join" then
      if tUp then
         put false into tBusy
      else if sQl[pE]["state"] is "absent" then
         put false into tBusy
         put 60000 into tAge
      else if sQl[pE]["state"] is "ready" then
         put false into tBusy
      end if
   end if
   return qlPollMs(sQl[pE]["role"], tAge, tBusy, tUp)
end qlDueMs

command qlNetSend pUrl, pHead, pPiece
   add 1 to sQlRun
   put sQlRun into sQn["run"]
   put "true" into sQn["busy"]
   put the milliseconds into sQn["goMs"]
   put empty into sQn["reply"]
   if qsInBrowser() then
      -- pUrl went through qlHomeOk (or is the page's own), and the rest is
      -- base64url: nothing in it can end a string
      if sQn["kind"] is "put" then
         put pPiece into url ("binfile:" & kQlPageUp)
      end if
      get qsJs("window.nc.net(" & sQlRun & ",'" & sQn["kind"] & "','" & pUrl & "','" & qlWrap(textEncode(pHead, "ASCII")) & "');''")
   else
      put pUrl into sQn["url"]
      put qlWrap(textEncode(pHead, "ASCII")) into sQn["form"]
      put pPiece into sQn["piece"]
      send "qlNetPost" to me in 0 milliseconds
   end if
end qlNetSend

-- The desktop's request, in a message of its own because `post` waits. What
-- comes back is only put down here; qlNetCollect reads it on the next tick, and
-- throws it away when it was given up on meanwhile.
on qlNetPost
   local tRun, tErr, tAnswer, tMark, tCrLf, tBody, tWas, tThrown
   put sQn["run"] into tRun
   if sQn["busy"] is not "true" or sQn["form"] is empty then
      exit qlNetPost
   end if
   put the httpHeaders into tWas
   try
      if sQn["kind"] is "put" then
         put numToChar(13) & numToChar(10) into tCrLf
         put "nq" & sQn["run"] & textDecode(sxBin2Hex(sxRandomBytes(16)), "ASCII") into tMark
         put textEncode("--" & tMark & tCrLf & "Content-Disposition: form-data; name=" & quote & "m" & quote & tCrLf & tCrLf \
               & sQn["form"] & tCrLf & "--" & tMark & tCrLf \
               & "Content-Disposition: form-data; name=" & quote & "f" & quote & "; filename=" & quote & "piece" & quote & tCrLf \
               & "Content-Type: application/octet-stream" & tCrLf & tCrLf, "ASCII") into tBody
         put sQn["piece"] after tBody
         put textEncode(tCrLf & "--" & tMark & "--" & tCrLf, "ASCII") after tBody
         set the httpHeaders to "Content-Type: multipart/form-data; boundary=" & tMark
      else
         put "m=" & sQn["form"] into tBody
      end if
      put empty into sQn["form"]
      put empty into sQn["piece"]
      post tBody to url sQn["url"]
      put the result into tErr
      put it into tAnswer
   catch tThrown
      put line 1 of tThrown into tErr
   end try
   set the httpHeaders to tWas
   if sQn["run"] is not tRun or sQn["busy"] is not "true" then
      exit qlNetPost
   end if
   if tErr is empty then
      put "ok" into sQn["said"]
      put tAnswer into sQn["reply"]
   else
      put "no" into sQn["said"]
      put tErr into sQn["reply"]
   end if
   put "true" into sQn["here"]
end qlNetPost

command qlNetCollect
   local tText, tSaid
   if sQn["busy"] is not "true" then
      exit qlNetCollect
   end if
   if qsInBrowser() then
      put qsJs("window.nc.reply()") into tText
      if tText is empty then
         exit qlNetCollect
      end if
      if line 1 of tText is not sQn["run"] then
         exit qlNetCollect
      end if
      put line 2 of tText into tSaid
      put line 3 to -1 of tText into tText
      if tSaid is "piece" then
         put url ("binfile:" & kQlPageDown) into tText
         delete file kQlPageDown
         put "ok" into tSaid
      end if
      qlNetDone tSaid, tText
   else if sQn["here"] is "true" then
      qlNetDone sQn["said"], sQn["reply"]
   end if
end qlNetCollect

-- The answer to the request that was out, or why there is none.
command qlNetDone pSaid, pText
   local tKind, tFly, tE, tK, tN, tOrder
   put sQn["kind"] into tKind
   put sQn["order"] into tOrder
   put sQn["fly"] into tFly
   put sQn["who"] into tK
   put sQn["n"] into tN
   put empty into sQn
   put "false" into sQn["busy"]
   if tKind is "put" then
      qlPutDone tK, tN, pSaid, pText
      exit qlNetDone
   end if
   if tKind is "get" then
      qlGetDone tK, tN, pSaid, pText
      exit qlNetDone
   end if
   if pSaid is "ok" and char 1 to 7 of pText is ("ok" & tab & "NQ1" & tab) then
      qlNetNotes pText, tFly, tOrder
      exit qlNetDone
   end if
   -- no answer, or not one of ours (a page that says "404", say): keep what was
   -- sent and send it again, later each time. The server knows a note it has
   -- already had by its count ("sent").
   repeat for each key tE in tFly
      if sQl[tE] is not an array then
         next repeat
      end if
      add 1 to sQl[tE]["fails"]
      put the milliseconds + min(20000, 600 * (2 ^ min(sQl[tE]["fails"], 6))) into sQl[tE]["holdMs"]
      put pSaid && char 1 to 160 of line 1 of pText into sQl[tE]["lastWhy"]
      if sQl[tE]["fails"] is 3 then
         qsLog "link: " & sQl[tE]["url"] & "share.php does not answer: " & sQl[tE]["lastWhy"]
         if not sQl[tE]["met"] then
            put "unmet" into sQl[tE]["state"]
         end if
         qsTouched
      end if
   end repeat
end qlNetDone

command qlNetNotes pText, pFly, pOrder
   local tMax, tLine, tE, tAt, tI, tWas, tNotes, tErr
   set the itemDelimiter to tab
   put qlNum(item 3 of line 1 of pText) into tMax
   -- the answers stand in the order of the questions (two ends here can be in
   -- one room: somebody who tries their own link)
   put 0 into tAt
   put empty into tE
   put empty into tNotes
   repeat for each line tLine in (line 2 to -1 of pText)
      set the itemDelimiter to tab
      if item 1 of tLine is "=" then
         add 1 to tAt
         put line tAt of pOrder into tE
         if tE is empty then
            next repeat           -- the answer to a goodbye
         end if
         if sQl[tE] is not an array or qlSame(item 2 of tLine, sQl[tE]["room"]) is false then
            put empty into tE
            next repeat           -- stopped meanwhile
         end if
         if item 3 of tLine is not "ok" then
            qlRefused tE, item 4 of tLine
            put empty into tE
            next repeat
         end if
         put 0 into sQl[tE]["fails"]
         put tMax into sQl[tE]["relayMax"]
         add pFly[tE] to sQl[tE]["sent"]
         repeat with tI = 1 to pFly[tE]
            delete line 1 of sQl[tE]["box"]
         end repeat
         put sQl[tE]["epoch"] into tWas
         put item 4 of tLine into sQl[tE]["epoch"]
         put item 5 of tLine into sQl[tE]["after"]
         if item 6 of tLine is "1" then
            put 0 into sQl[tE]["lastMs"]
         end if
         put item 7 of tLine into sQl[tE]["quiet"]
         if not sQl[tE]["met"] then
            put true into sQl[tE]["met"]
            if sQl[tE]["role"] is "host" then
               put "live" into sQl[tE]["state"]
               qsLog "link: open at " & sQl[tE]["url"]
               qlPageBusy
            end if
            qsTouched
         else if ("e" & tWas) is not ("e" & sQl[tE]["epoch"]) then
            -- the server had put the link away (everybody was gone for a while)
            -- and opened it afresh: whoever is there says hello again
            if sQl[tE]["role"] is "join" and sQp[tE & "|host"] is an array and not sQp[tE & "|host"]["up"] then
               qlHello tE
            end if
         end if
         if sQl[tE]["state"] is "unmet" then
            if sQl[tE]["role"] is "host" then
               put "live" into sQl[tE]["state"]
            else
               put "reach" into sQl[tE]["state"]
            end if
            qsTouched
         end if
         if sQl[tE]["role"] is "join" and (sQl[tE]["state"] is "reach" or sQl[tE]["state"] is "absent") then
            if sQl[tE]["quiet"] is a number and sQl[tE]["quiet"] > 45 then
               put "absent" into sQl[tE]["state"]
            else
               put "reach" into sQl[tE]["state"]
            end if
            qsTouched
         end if
      else if item 1 of tLine is "<" and tE is not empty then
         -- read after the whole answer: a note can end a link
         put tE & tab & item 3 to 4 of tLine & return after tNotes
      end if
   end repeat
   repeat for each line tLine in tNotes
      set the itemDelimiter to tab
      if sQl[item 1 of tLine] is not an array then
         next repeat
      end if
      try
         qlNoteIn item 1 of tLine, item 2 of tLine, item 3 of tLine
      catch tErr
         qsLog "link: a note could not be used: " & line 1 of tErr
      end try
   end repeat
end qlNetNotes

-- The server's "no", by its reason.
command qlRefused pE, pWhy
   local tNow
   put the milliseconds into tNow
   put 0 into sQl[pE]["fails"]
   switch pWhy
      case "none"
         -- only a recipient is told this: the sender is not there (yet), or it
         -- is long gone. Keep looking, now and then
         put true into sQl[pE]["met"]
         put tNow + 3000 into sQl[pE]["holdMs"]
         if sQl[pE]["state"] is "reach" or sQl[pE]["state"] is "unmet" then
            put "absent" into sQl[pE]["state"]
            qsTouched
         end if
         break
      case "over"
         if sQl[pE]["role"] is "join" then
            if sQl[pE]["state"] is not "done" then
               put "true" into sQl[pE]["off"]
               if not (sQl[pE]["state"] is "run" and sQp[pE & "|host"]["up"]) then
                  qlFail pE, "over"
               end if
            end if
         else
            put "true" into sQl[pE]["off"]
            put "over" into sQl[pE]["state"]
            qsTouched
         end if
         break
      case "full"
         put tNow + 8000 into sQl[pE]["holdMs"]
         put "full" into sQl[pE]["lastWhy"]
         break
      default
         -- "busy", or a word of a later version
         add 1 to sQl[pE]["busyN"]
         put tNow + 4000 into sQl[pE]["holdMs"]
         if sQl[pE]["busyN"] is 3 and not sQl[pE]["met"] then
            put "unmet" into sQl[pE]["state"]
            put "busy" into sQl[pE]["lastWhy"]
            qsLog "link: " & sQl[pE]["url"] & " has as many links as it can hold just now"
            qsTouched
         end if
   end switch
end qlRefused

command qlNoteIn pE, pFrom, pNote
   local tK, tKey, tPlain, tWords, tAt, tBytes
   put pE & "|" & pFrom into tK
   if sQl[pE]["role"] is "join" and pFrom is not "host" then
      exit qlNoteIn
   end if
   if sQp[tK] is not an array then
      if sQl[pE]["role"] is not "host" or qlPeerCount(pE) >= 22 then
         exit qlNoteIn
      end if
      qlNewPeer pE, pFrom
      put true into sQp[tK]["new"]
   end if
   if char 1 of pNote is "d" then
      put sQl[pE]["fileKey"] into tKey
   else
      put sQl[pE]["noteKey"] into tKey
   end if
   put empty into tPlain
   if tKey is not empty then
      put qlOpenBox(qlUnwrap(char 2 to -1 of pNote), sQp[tK]["adIn"], tKey) into tPlain
   end if
   if tPlain is empty then
      if sQp[tK]["new"] is true then
         delete variable sQp[tK]
      end if
      exit qlNoteIn
   end if
   put empty into sQp[tK]["new"]
   put the milliseconds into sQp[tK]["seenMs"]
   put byteOffset(numToByte(10), tPlain) into tAt
   if sQl[pE]["role"] is "join" and tAt > 0 and textDecode(byte 1 to 5 of tPlain, "ASCII") is ("card" & tab) then
      put textDecode(byte 1 to (tAt - 1) of tPlain, "UTF-8") into tWords
      put byte (tAt + 1) to -1 of tPlain into tBytes
      qlCard pE, tWords, tBytes
      exit qlNoteIn
   end if
   qlWords tK, textDecode(tPlain, "UTF-8"), false
end qlNoteIn

function qlPeerCount pE
   local tK, tN
   put 0 into tN
   repeat for each key tK in sQp
      if sQp[tK]["e"] is pE then
         add 1 to tN
      end if
   end repeat
   return tN
end qlPeerCount

-- Something the other end said, by whichever way. pDirect: over the direct one,
-- where no connecting is done.
command qlWords pK, pText, pDirect
   local tE, tWord, tA, tB, tHost
   put sQp[pK]["e"] into tE
   put (sQl[tE]["role"] is "host") into tHost
   set the itemDelimiter to tab
   put item 1 of pText into tWord
   put item 2 of pText into tA
   put item 3 to -1 of pText into tB
   put the milliseconds into sQp[pK]["seenMs"]
   if tHost then
      switch tWord
         case "hi"
            if pDirect then
               break
            end if
            qlSendCard pK
            if tB is "d" and sQl[tE]["relayOnly"] is not "true" and qlNum(tA) is not empty \
                  and (sQp[pK]["dc"] is empty or ("n" & tA) is not ("n" & sQp[pK]["try"])) then
               put tA into sQp[pK]["try"]
               qlDial pK
            end if
            break
         case "an"
            if not pDirect and ("n" & tA) is ("n" & sQp[pK]["try"]) then
               qlAnswered pK, tB
            end if
            break
         case "w"
            put qlNum(tA) into tA
            put qlNum(tB) into tB
            if tA is empty or tB is empty or tA > sQl[tE]["total"] then
               break
            end if
            if sQp[pK]["state"] is not "going" then
               put "going" into sQp[pK]["state"]
               put the milliseconds into sQp[pK]["fromMs"]
               qsLog "link: sending " & sQl[tE]["title"] & " directly"
            end if
            put tA into sQp[pK]["at"]
            put tA into sQp[pK]["got"]
            put min(tB, sQl[tE]["total"]) into sQp[pK]["upto"]
            put empty into sQp[pK]["relNeed"]
            put true into sQp[pK]["moving"]
            qsTouched
            break
         case "m"
            put qlNum(tA) into tA
            put qlNum(tB) into tB
            if tA is empty or tB is empty then
               break
            end if
            put max(sQp[pK]["got"], min(tA, sQp[pK]["at"])) into sQp[pK]["got"]
            put max(sQp[pK]["upto"], min(tB, sQl[tE]["total"])) into sQp[pK]["upto"]
            put true into sQp[pK]["moving"]
            break
         case "rl"
            put qlNum(tA) into tA
            if tA is empty or not sQl[tE]["relayOk"] then
               qlTell pK, "no" & tab & "norelay"
               break
            end if
            if sQp[pK]["state"] is not "going" then
               put "going" into sQp[pK]["state"]
               put the milliseconds into sQp[pK]["fromMs"]
               qsLog "link: sending " & sQl[tE]["title"] & " through " & sQl[tE]["url"] & ", sealed"
            end if
            put false into sQp[pK]["moving"]
            if sQp[pK]["relNeed"] is empty or tB is "again" then
               put tA into sQp[pK]["relNext"]
            end if
            put tA into sQp[pK]["relNeed"]
            put min(tA * kQlBlock, sQl[tE]["total"]) into sQp[pK]["got"]
            put 0 into sQp[pK]["relHold"]
            qsTouched
            break
         case "ok"
            if sQp[pK]["state"] is not "done" then
               put "done" into sQp[pK]["state"]
               put sQl[tE]["total"] into sQp[pK]["got"]
               put false into sQp[pK]["moving"]
               put empty into sQp[pK]["relNeed"]
               put empty into sQp[pK]["blk"]
               add 1 to sQl[tE]["given"]
               qsDelivered tE
            end if
            break
         case "x"
            if sQp[pK]["state"] is not "done" then
               put "gone" into sQp[pK]["state"]
            end if
            put false into sQp[pK]["moving"]
            put empty into sQp[pK]["relNeed"]
            put empty into sQp[pK]["blk"]
            qlDrop pK, "the recipient left"
            qsTouched
            break
      end switch
      exit qlWords
   end if
   switch tWord
      case "of"
         if not pDirect then
            qlOffered pK, tA, tB
         end if
         break
      case "no"
         if sQl[tE]["state"] is not "done" then
            qlFail tE, tA
         end if
         break
   end switch
end qlWords

-- ---- what is offered ----------------------------------------------------------------
command qlSendCard pK
   local tE
   put sQp[pK]["e"] into tE
   qlNoteBytes pK, "card" & tab & qlBit(sQl[tE]["locked"]) & tab & qlWrap(sQl[tE]["salt"]) & tab & qlBit(sQl[tE]["relayOk"]), sQl[tE]["list"]
end qlSendCard

function qlBit pOn
   if pOn is true then
      return "1"
   end if
   return "0"
end qlBit

command qlCard pE, pWords, pList
   if sQl[pE]["list"] is not empty then
      exit qlCard                -- had it already
   end if
   set the itemDelimiter to tab
   put pList into sQl[pE]["list"]
   put (item 2 of pWords is "1") into sQl[pE]["locked"]
   put qlUnwrap(item 3 of pWords) into sQl[pE]["salt"]
   put item 4 of pWords into sQl[pE]["cardRelay"]
   if sQl[pE]["locked"] then
      put "locked" into sQl[pE]["state"]
   else
      put qlKey(sQl[pE]["secret"], "file", empty) into sQl[pE]["fileKey"]
      qlReadList pE, pList
   end if
   qsTouched
   qsCardCame pE
end qlCard

-- The passphrase, tried here before anything is asked of the sender. False when
-- it is not the one.
function qlUnlock pE, pPhrase
   local tKey, tList, tErr
   if sQl[pE]["state"] is not "locked" then
      return true
   end if
   try
      put qlKey(sQl[pE]["secret"], "file", qlPassKey(pPhrase, sQl[pE]["salt"])) into tKey
   catch tErr
      qsLog "link: the passphrase could not be tried: " & line 1 of tErr
      return false
   end try
   put qlOpenBox(sQl[pE]["list"], "list", tKey) into tList
   if tList is empty then
      return false
   end if
   put tKey into sQl[pE]["fileKey"]
   qlReadList pE, tList
   qsTouched
   return true
end qlUnlock

command qlReadList pE, pList
   local tA, tErr
   try
      put qlListRead(textDecode(decompress(pList), "UTF-8")) into tA
   catch tErr
      put empty into tA
   end try
   if tA is not an array then
      qlFail pE, "list"
      exit qlReadList
   end if
   put tA["title"] into sQl[pE]["title"]
   put tA["total"] into sQl[pE]["total"]
   put tA["count"] into sQl[pE]["count"]
   put tA["lines"] into sQl[pE]["lines"]
   put "ready" into sQl[pE]["state"]
end qlReadList

-- ---- the direct way -------------------------------------------------------------------
-- The SENDER offers, as soon as somebody says hello, and the recipient answers:
-- by the time a person has read the name of the file, the two are connected.
-- Every dc* call is in a try of its own: an engine without DataChannelXT sends
-- small files through the server and nothing else changes.
function qlNewDc pK
   local tDc, tErr
   if sQp[pK]["dc"] is not empty then
      qlDrop pK, "a new try"
   end if
   try
      put dcCreatePeer(kQlIce1 & return & kQlIce2) into tDc
   catch tErr
      put 0 into tDc
      qsLog "link: no direct connection can be made here: " & line 1 of tErr
   end try
   if tDc is 0 or tDc is empty then
      return empty
   end if
   put pK into sQlDc[tDc]
   put tDc into sQp[pK]["dc"]
   put empty into sQp[pK]["ch"]
   put false into sQp[pK]["up"]
   put empty into sQp[pK]["badMs"]
   put "gather" into sQp[pK]["dial"]
   put the milliseconds into sQp[pK]["dialMs"]
   return tDc
end qlNewDc

command qlDial pK
   local tDc, tCh, tErr
   if not qlCanDirect() then
      exit qlDial
   end if
   put qlNewDc(pK) into tDc
   if tDc is empty then
      exit qlDial
   end if
   try
      put dcCreateChannel(tDc, "nocloud") into tCh
   catch tErr
      put 0 into tCh
   end try
   if tCh is 0 then
      qlDrop pK, "no channel could be made"
   end if
end qlDial

command qlOffered pK, pTry, pSdp
   local tDc, tRes, tErr
   if not qlCanDirect() or sQp[pK]["up"] or qlNum(pTry) is empty or not (pSdp begins with "v=0") then
      exit qlOffered
   end if
   if ("n" & pTry) is not ("n" & sQp[pK]["try"]) then
      exit qlOffered             -- the answer to an older hello
   end if
   put qlNewDc(pK) into tDc
   if tDc is empty then
      exit qlOffered
   end if
   try
      put dcSetRemoteDescription(tDc, pSdp, "offer") into tRes
   catch tErr
      put tErr into tRes
   end try
   if tRes is not 0 then
      qlDrop pK, "an offer that could not be used"
   end if
end qlOffered

command qlAnswered pK, pSdp
   local tRes, tErr
   if sQp[pK]["dial"] is not "sent" or not (pSdp begins with "v=0") then
      exit qlAnswered
   end if
   put "answered" into sQp[pK]["dial"]
   try
      put dcSetRemoteDescription(sQp[pK]["dc"], pSdp, "answer") into tRes
   catch tErr
      put tErr into tRes
   end try
   if tRes is not 0 then
      qlDrop pK, "an answer that could not be used"
   end if
end qlAnswered

-- This end's description, with every way to reach it that was found, on its way
-- through the server.
command qlBlob pK
   local tText, tWord, tErr
   if sQp[pK]["dc"] is empty or sQp[pK]["dial"] is not "gather" then
      exit qlBlob
   end if
   try
      put dcLocalDescription(sQp[pK]["dc"]) into tText
   catch tErr
      put empty into tText
   end try
   if tText is empty then
      qlDrop pK, "no description"
      exit qlBlob
   end if
   put "an" into tWord
   if sQl[sQp[pK]["e"]]["role"] is "host" then
      put "of" into tWord
   end if
   put "sent" into sQp[pK]["dial"]
   qlNote pK, tWord & tab & sQp[pK]["try"] & tab & tText, "l"
end qlBlob

-- Everything the direct connections have to say. There is one queue for the whole
-- engine: what is not ours is passed over. A message is at most 60000 bytes and
-- comes one a call, so go on while there is something, for a moment at a time.
command qlEvents
   local tEvents, tEv, tK, tT0, tErr
   if the keys of sQlDc is empty then
      exit qlEvents
   end if
   put the milliseconds into tT0
   repeat 2000 times
      put dcPoll() into tEvents
      if the number of elements in tEvents is 0 then
         exit repeat
      end if
      repeat for each element tEv in tEvents
         put sQlDc[tEv["peer"]] into tK
         if tK is empty or sQp[tK] is not an array then
            next repeat
         end if
         try
            qlEvent tK, tEv
         catch tErr
            qsLog "link: something that came directly could not be used: " & line 1 of tErr
         end try
      end repeat
      if the milliseconds - tT0 > 30 then
         exit repeat
      end if
   end repeat
end qlEvents

command qlEvent pK, pEv
   local tPlain, tE, tKind
   switch pEv["name"]
      case "dcMessage"
         put sQp[pK]["e"] into tE
         put qlOpenBox(pEv["payload"], sQp[pK]["adIn"], sQl[tE]["fileKey"]) into tPlain
         if tPlain is empty then
            exit qlEvent
         end if
         put byteToNum(byte 1 of tPlain) into tKind
         if tKind is 112 then       -- "p", a piece
            qlTake tE, pK, qlNum(qlUnpad(textDecode(byte 2 to 16 of tPlain, "ASCII"))), byte 17 to -1 of tPlain
         else if tKind is 99 then   -- "c", words
            qlWords pK, textDecode(byte 2 to -1 of tPlain, "UTF-8"), true
         end if
         break
      case "dcGatheringStateChange"
         if pEv["state"] is 2 then
            qlBlob pK
         end if
         break
      case "dcChannelOpen"
         put pEv["channel"] into sQp[pK]["ch"]
         put true into sQp[pK]["up"]
         put "up" into sQp[pK]["dial"]
         put empty into sQp[pK]["badMs"]
         qsLog "link: connected directly"
         put sQp[pK]["e"] into tE
         if sQl[tE]["role"] is "join" and sQl[tE]["state"] is "run" then
            qlAskDirect tE, pK
         end if
         qsTouched
         break
      case "dcChannelClosed"
         if sQp[pK]["up"] then
            qlDrop pK, "the direct connection closed"
         end if
         break
      case "dcStateChange"
         if pEv["state"] is 2 then
            put empty into sQp[pK]["badMs"]
         else if pEv["state"] is 3 then
            put the milliseconds into sQp[pK]["badMs"]
         else if pEv["state"] > 3 then
            qlDrop pK, "no direct way"
         end if
         break
   end switch
end qlEvent

-- "000000000049152" is 49152. PURE.
function qlUnpad pDigits
   local tOut
   put pDigits into tOut
   repeat while char 1 of tOut is "0" and the number of chars of tOut > 1
      delete char 1 of tOut
   end repeat
   return tOut
end qlUnpad

-- The end of one try, or of a connection that was open.
command qlDrop pK, pWhy
   local tDc, tErr, tE
   put sQp[pK]["dc"] into tDc
   if tDc is empty then
      exit qlDrop
   end if
   delete variable sQlDc[tDc]
   put empty into sQp[pK]["dc"]
   put empty into sQp[pK]["ch"]
   put empty into sQp[pK]["dial"]
   put empty into sQp[pK]["badMs"]
   put false into sQp[pK]["up"]
   put false into sQp[pK]["moving"]
   put empty into sQp[pK]["blk"]
   put the milliseconds into sQp[pK]["dropMs"]
   put the milliseconds into sQp[pK]["seenMs"]
   try
      dcFreePeer tDc
   catch tErr
   end try
   put sQp[pK]["e"] into tE
   if sQl[tE]["role"] is "join" and sQl[tE]["route"] is "direct" then
      put "dial" into sQl[tE]["route"]
   end if
   qsLog "link: " & pWhy
   qsTouched
end qlDrop

-- ---- the file, on its way out -----------------------------------------------------------
-- For everybody who has asked for bytes and is connected, a few pieces each in
-- turn, for a moment at a time. Never more than the recipient has room for
-- ("upto"), and never more than the connection has taken ("buffered").
command qlPump
   local tT0, tK, tE, tAny, tKeys, tI, tBytes, tAt, tTo, tRes, tErr
   put empty into tKeys
   repeat for each key tK in sQp
      if sQp[tK]["moving"] is true and sQl[sQp[tK]["e"]]["role"] is "host" then
         put tK & return after tKeys
      end if
   end repeat
   if tKeys is empty then
      exit qlPump
   end if
   put the milliseconds into tT0
   repeat 200 times
      put false into tAny
      repeat for each line tK in tKeys
         put sQp[tK]["e"] into tE
         repeat with tI = 1 to 6
            put sQp[tK]["at"] into tAt
            if tAt >= sQp[tK]["upto"] or not sQp[tK]["up"] then
               if tAt >= sQp[tK]["upto"] then
                  put false into sQp[tK]["moving"]      -- until they ask for more
               end if
               exit repeat
            end if
            if dcBufferedAmount(sQp[tK]["ch"]) > kQlBuffer then
               exit repeat
            end if
            put min(kQlChunk, sQp[tK]["upto"] - tAt) into tTo
            put qlBytes(tK, tAt, tTo) into tBytes
            if tBytes is empty then
               if sQp[tK]["broken"] is not empty then
                  qlTell tK, "no" & tab & "changed"
                  put "gone" into sQp[tK]["state"]
                  put false into sQp[tK]["moving"]
                  put empty into sQp[tK]["broken"]
                  qsBroken tE
               end if
               exit repeat           -- (or the page is still reading it)
            end if
            try
               put dcSendData(sQp[tK]["ch"], qlBox(textEncode("p" & format("%015.0f", tAt), "ASCII") & tBytes, \
                     sQp[tK]["adOut"], sQl[tE]["fileKey"])) into tRes
            catch tErr
               put -1 into tRes
            end try
            if tRes is not 0 then
               qlDrop tK, "a piece could not be sent"
               exit repeat
            end if
            add the number of bytes in tBytes to sQp[tK]["at"]
            put true into tAny
         end repeat
         if the milliseconds - tT0 > 25 then
            exit qlPump
         end if
      end repeat
      if not tAny then
         exit repeat
      end if
   end repeat
end qlPump

-- Up to pLen bytes of what is shared, from pAt on, out of the block of it that
-- this recipient is reading. Fewer at the end of a block. Empty while the page is
-- still reading it, or, with "broken" set, when the file is not what it was.
function qlBytes pK, pAt, pLen
   local tN, tFrom, tE, tWant, tBlock
   put pAt div kQlBlock into tN
   put sQp[pK]["e"] into tE
   if sQp[pK]["blkN"] is not tN or sQp[pK]["blk"] is empty then
      put min(kQlBlock, sQl[tE]["total"] - tN * kQlBlock) into tWant
      if tWant <= 0 then
         return empty
      end if
      if sQl[tE]["page"] is not empty then
         put qlPageBlock(tE, tN, tWant) into tBlock
      else
         put qlDiskBlock(tE, tN * kQlBlock, tWant) into tBlock
         if tBlock is empty then
            put "true" into sQp[pK]["broken"]
         end if
      end if
      if tBlock is empty then
         return empty
      end if
      if the number of bytes in tBlock is not tWant then
         put "true" into sQp[pK]["broken"]
         return empty
      end if
      put tBlock into sQp[pK]["blk"]
      put tN into sQp[pK]["blkN"]
   end if
   put pAt - tN * kQlBlock + 1 into tFrom
   return byte tFrom to (tFrom + pLen - 1) of sQp[pK]["blk"]
end qlBytes

-- Bytes of the whole from the files on this disk, across their joins.
function qlDiskBlock pE, pAt, pLen
   local tLo, tHi, tMid, tOut, tLeft, tAt, tIn, tTake, tPath, tErr, tN
   put sQl[pE]["count"] into tN
   put 1 into tLo
   put tN into tHi
   repeat while tLo < tHi
      put (tLo + tHi + 1) div 2 into tMid
      if sQl[pE]["src"][tMid]["at"] <= pAt then
         put tMid into tLo
      else
         put tMid - 1 into tHi
      end if
   end repeat
   put empty into tOut
   put pLen into tLeft
   put pAt into tAt
   repeat while tLeft > 0 and tLo <= tN
      put tAt - sQl[pE]["src"][tLo]["at"] into tIn
      put min(tLeft, sQl[pE]["src"][tLo]["size"] - tIn) into tTake
      if tTake > 0 then
         put sQl[pE]["src"][tLo]["path"] into tPath
         open file tPath for binary read
         if the result is not empty then
            return empty
         end if
         read from file tPath at (tIn + 1) for tTake
         if the number of bytes in it is not tTake then
            close file tPath
            return empty
         end if
         put it after tOut
         close file tPath
         subtract tTake from tLeft
         add tTake to tAt
      end if
      add 1 to tLo
   end repeat
   return tOut
end qlDiskBlock

-- The same from files the user gave the page. They stay with the browser, however
-- big they are; the page reads one block at a time and puts it where this can
-- have it. Asked for a second time, with luck it is there; the next one is asked
-- for ahead.
function qlPageBlock pE, pN, pLen
   local tPath, tId, tBytes
   put sQl[pE]["page"] into tId
   put "/tmp/nc-out-" & tId & "-" & pN into tPath
   if there is not a file tPath then
      if qsJs("window.nc.read(" & tId & "," & pN & "," & kQlBlock & ")") is "bad" then
         -- the file was changed, moved or taken back
         repeat for each key tId in sQp
            if sQp[tId]["e"] is pE then
               put "true" into sQp[tId]["broken"]
            end if
         end repeat
      end if
      return empty
   end if
   put url ("binfile:" & tPath) into tBytes
   delete file tPath
   get qsJs("window.nc.read(" & tId & "," & (pN + 1) & "," & kQlBlock & ")")
   return tBytes
end qlPageBlock

-- ---- the file, on its way in --------------------------------------------------------------
-- The user said yes.
command qlWant pE
   local tK, tFree, tErr
   if (sQl[pE]["state"] is not "ready" and sQl[pE]["state"] is not "fail") or sQl[pE]["lines"] is empty then
      exit qlWant
   end if
   put pE & "|host" into tK
   put "run" into sQl[pE]["state"]
   put empty into sQl[pE]["why"]
   put 0 into sQp[tK]["misses"]
   put the milliseconds into sQl[pE]["movedMs"]
   put the milliseconds into sQl[pE]["wantMs"]
   put empty into sQp[tK]["rate"]
   if sQl[pE]["open"] is empty then
      qlMakeRoom pE
      if the result is not empty then
         put the result into sQl[pE]["whyText"]
         qlFail pE, "disk"
         exit qlWant
      end if
   end if
   qlPageBusy
   if sQl[pE]["got"] >= sQl[pE]["total"] then
      qlFinish pE                 -- nothing in it but empty files
      exit qlWant
   end if
   if sQp[tK]["up"] then
      qlAskDirect pE, tK
   else
      put "dial" into sQl[pE]["route"]
   end if
   qsTouched
   qlKick
end qlWant

command qlAskDirect pE, pK
   put "direct" into sQl[pE]["route"]
   put the milliseconds into sQl[pE]["movedMs"]
   put sQl[pE]["got"] + kQlWindow into sQl[pE]["upto"]
   put true into sQp[pK]["moving"]
   qlTell pK, "w" & tab & sQl[pE]["got"] & tab & sQl[pE]["upto"]
end qlAskDirect

-- Bytes that belong at pAt. Only the next ones are any use; anything else is an
-- echo of a connection that was given up.
command qlTake pE, pK, pAt, pBytes
   if sQl[pE]["role"] is not "join" or sQl[pE]["state"] is not "run" or pAt is not sQl[pE]["got"] then
      exit qlTake
   end if
   if sQl[pE]["got"] + the number of bytes in pBytes > sQl[pE]["total"] then
      exit qlTake
   end if
   put pBytes after sQlBuf[pE]
   add the number of bytes in pBytes to sQl[pE]["got"]
   put 0 into sQp[pK]["misses"]
   put the milliseconds into sQl[pE]["movedMs"]
   if the number of bytes in sQlBuf[pE] >= kQlBlock or sQl[pE]["got"] >= sQl[pE]["total"] then
      qlWriteDown pE
      if the result is not empty then
         put the result into sQl[pE]["whyText"]
         qlTell pK, "x"
         qlFail pE, "disk"
         exit qlTake
      end if
      if sQl[pE]["got"] >= sQl[pE]["total"] then
         qlFinish pE
         exit qlTake
      end if
      if sQl[pE]["route"] is "direct" then
         put sQl[pE]["got"] + kQlWindow into sQl[pE]["upto"]
         qlTell pK, "m" & tab & sQl[pE]["got"] & tab & sQl[pE]["upto"]
      end if
   end if
end qlTake

-- Back to a place before this one, for a way that starts at whole pieces. What is
-- thrown away was at most one piece, and never written down.
command qlRewind pE, pTo
   local tCut
   put sQl[pE]["got"] - pTo into tCut
   if tCut > 0 and tCut <= the number of bytes in sQlBuf[pE] then
      delete byte (0 - tCut) to -1 of sQlBuf[pE]
      put pTo into sQl[pE]["got"]
   end if
end qlRewind

-- Somewhere for the files to go: a folder of its own inside the download folder,
-- hidden until everything is there. Returns why not, in words.
command qlMakeRoom pE
   local tBase, tPath, tErr, tFree
   put empty into sQlBuf[pE]
   put 0 into sQl[pE]["fileN"]
   put 0 into sQl[pE]["fileLeft"]
   if qsInBrowser() then
      put textEncode(sQl[pE]["title"] & return & sQl[pE]["lines"], "UTF-8") into url ("binfile:" & kQlPageList)
      get qsJs("window.nc.sink('" & pE & "')")
      put "page" into sQl[pE]["open"]
      return empty
   end if
   put qsSaveFolder() into tBase
   if there is not a folder tBase then
      return "The folder for received files cannot be made: " & tBase
   end if
   put qlFreeBytes(tBase) into tFree
   if tFree is a number and tFree > 0 and tFree < sQl[pE]["total"] + 20000000 then
      return "There is not enough room on this disk. The files need " & qsSize(sQl[pE]["total"]) \
            & ", and " & qsSize(tFree) & " is free."
   end if
   put tBase & "/.receiving-" & sQl[pE]["me"] into tPath
   if there is not a folder tPath then
      create folder tPath
      if the result is not empty then
         return "The folder for received files cannot be written: " & tBase
      end if
   end if
   put tPath into sQl[pE]["open"]
   return empty
end qlMakeRoom

-- How much of that disk is free, or empty when the engine cannot say.
function qlFreeBytes pFolder
   local tWas, tFree, tErr
   put the defaultFolder into tWas
   try
      set the defaultFolder to pFolder
      put the diskSpace into tFree
   catch tErr
      put empty into tFree
   end try
   set the defaultFolder to tWas
   return tFree
end qlFreeBytes

-- What has come, onto the disk, each file's bytes into that file. Returns why not.
command qlWriteDown pE
   local tBuf, tTake, tLine, tPath, tErr, tWhy
   put sQlBuf[pE] into tBuf
   put empty into sQlBuf[pE]
   if sQl[pE]["open"] is "page" then
      if tBuf is not empty then
         add 1 to sQl[pE]["part"]
         put tBuf into url ("binfile:/tmp/nc-in-" & pE)
         if qsJs("window.nc.take('" & pE & "')") is "bad" then
            return "This browser has no room for files this big. The app for computers has no such limit."
         end if
      end if
      return empty
   end if
   repeat while tBuf is not empty
      if sQl[pE]["fileLeft"] <= 0 then
         qlNextFile pE
         if the result is not empty then
            return the result
         end if
         next repeat
      end if
      put min(the number of bytes in tBuf, sQl[pE]["fileLeft"]) into tTake
      put sQl[pE]["filePath"] into tPath
      write byte 1 to tTake of tBuf to file tPath
      if the result is not empty then
         return "The disk could not be written: " & the result
      end if
      subtract tTake from sQl[pE]["fileLeft"]
      delete byte 1 to tTake of tBuf
      if sQl[pE]["fileLeft"] is 0 then
         close file tPath
         put empty into sQl[pE]["filePath"]
      end if
   end repeat
   return empty
end qlWriteDown

command qlNextFile pE
   local tLine, tPath, tDir, tPart, tRel
   add 1 to sQl[pE]["fileN"]
   put line (sQl[pE]["fileN"]) of sQl[pE]["lines"] into tLine
   if tLine is empty then
      return "More came than was announced."
   end if
   set the itemDelimiter to tab
   put item 1 of tLine into sQl[pE]["fileLeft"]
   put item 2 of tLine into tRel          -- made safe by qlListRead
   put sQl[pE]["open"] into tDir
   set the itemDelimiter to "/"
   repeat for each item tPart in (item 1 to -2 of tRel)
      put "/" & tPart after tDir
      if there is not a folder tDir then
         create folder tDir
         if the result is not empty then
            return "A folder could not be made: " & tPart
         end if
      end if
   end repeat
   put sQl[pE]["open"] & "/" & tRel into tPath
   open file tPath for binary write
   if the result is not empty then
      return "A file could not be made: " & tRel
   end if
   if sQl[pE]["fileLeft"] is 0 then
      close file tPath
   else
      put tPath into sQl[pE]["filePath"]
   end if
   return empty
end qlNextFile

command qlFinish pE
   local tK, tErr, tTo, tFrom, tLeaf, tBase
   put pE & "|host" into tK
   if sQl[pE]["open"] is "page" then
      get qsJs("window.nc.done('" & pE & "')")
   else
      -- empty files at the end have no bytes to bring them
      repeat while sQl[pE]["fileN"] < sQl[pE]["count"]
         qlNextFile pE
         if the result is not empty then
            put the result into sQl[pE]["whyText"]
            qlFail pE, "disk"
            exit qlFinish
         end if
      end repeat
      put qsSaveFolder() into tBase
      set the itemDelimiter to tab
      put item 2 of line 1 of sQl[pE]["lines"] into tLeaf
      set the itemDelimiter to "/"
      if qlOneTop(sQl[pE]["lines"]) is not empty then
         put qlOneTop(sQl[pE]["lines"]) into tLeaf
         put sQl[pE]["open"] & "/" & tLeaf into tFrom
      else
         put sQl[pE]["title"] into tLeaf
         put sQl[pE]["open"] into tFrom
      end if
      put qlFreePath(tBase, tLeaf) into tTo
      if there is a folder tFrom then
         rename folder tFrom to tTo
      else
         rename file tFrom to tTo
      end if
      if the result is not empty then
         put "The files arrived but could not be put in place. They are in " & tFrom into sQl[pE]["whyText"]
         put "kept" into sQl[pE]["open"]
         qlFail pE, "disk"
         exit qlFinish
      end if
      if tFrom is not sQl[pE]["open"] then
         try
            delete folder sQl[pE]["open"]
         catch tErr
         end try
      end if
      put tTo into sQl[pE]["saved"]
      put "kept" into sQl[pE]["open"]
   end if
   put "done" into sQl[pE]["state"]
   put the milliseconds into sQl[pE]["doneMs"]
   put false into sQp[tK]["moving"]
   qlTell tK, "ok"
   qsReceived pE
   -- the last word goes out first, then this end leaves
   send "qlLeave" && quote & pE & quote to me in 2500 milliseconds
end qlFinish

-- When everything is in one folder, or is one file, its name; else empty. PURE.
function qlOneTop pLines
   local tLine, tTop, tOne
   put empty into tTop
   repeat for each line tLine in pLines
      set the itemDelimiter to tab
      put item 2 of tLine into tOne
      set the itemDelimiter to "/"
      put item 1 of tOne into tOne
      if tTop is empty then
         put tOne into tTop
      else if qsHexKey(tTop) is not qsHexKey(tOne) then
         return empty
      end if
   end repeat
   return tTop
end qlOneTop

-- A recipient that has what it came for, or never will.
command qlLeave pE
   local tK
   set the defaultStack to the short name of this stack
   put pE & "|host" into tK
   if sQl[pE] is not an array or sQl[pE]["state"] is "run" then
      exit qlLeave
   end if
   qlDrop tK, "done with the sender"
   qlSayBye pE
   qlPageBusy
   qlKick
end qlLeave

command qlFail pE, pWhy
   local tK
   put pE & "|host" into tK
   put "fail" into sQl[pE]["state"]
   put pWhy into sQl[pE]["why"]
   put false into sQp[tK]["moving"]
   qsLog "link: stopped (" & pWhy & ")" && sQl[pE]["whyText"]
   if pWhy is not "noway" then
      qlPutAway pE
      send "qlLeave" && quote & pE & quote to me in 1200 milliseconds
   end if
   qlPageBusy
   qsFailed pE
end qlFail

-- What was received so far of something that will not be finished.
command qlPutAway pE
   local tLine, tErr, tPart, tDirs, tDir
   if sQl[pE]["open"] is empty or sQl[pE]["open"] is "kept" then
      exit qlPutAway
   end if
   put empty into sQlBuf[pE]
   if sQl[pE]["open"] is "page" then
      if sQl[pE]["state"] is not "done" then
         get qsJs("window.nc.drop('" & pE & "')")
      end if
      put empty into sQl[pE]["open"]
      exit qlPutAway
   end if
   if sQl[pE]["filePath"] is not empty then
      try
         close file sQl[pE]["filePath"]
      catch tErr
      end try
      put empty into sQl[pE]["filePath"]
   end if
   -- only what this made: the files of the list, then the folders they are in,
   -- the deepest first, and last the hidden folder itself
   repeat for each line tLine in sQl[pE]["lines"]
      set the itemDelimiter to tab
      put item 2 of tLine into tPart
      if there is a file (sQl[pE]["open"] & "/" & tPart) then
         try
            delete file (sQl[pE]["open"] & "/" & tPart)
         catch tErr
         end try
      end if
      set the itemDelimiter to "/"
      repeat while the number of items of tPart > 1
         delete item -1 of tPart
         put the number of items of tPart into tDirs[tPart]
      end repeat
   end repeat
   put the keys of tDirs into tPart
   sort lines of tPart descending numeric by tDirs[each]
   repeat for each line tDir in tPart
      try
         delete folder (sQl[pE]["open"] & "/" & tDir)
      catch tErr
      end try
   end repeat
   try
      delete folder sQl[pE]["open"]
   catch tErr
   end try
   put empty into sQl[pE]["open"]
   put 0 into sQl[pE]["got"]
end qlPutAway

-- ---- through the server ------------------------------------------------------------------------
-- Where there is no direct way. A piece is one block of the whole (kQlBlock),
-- sealed like the rest, with its number in the seal. The recipient asks for them
-- one after the other; the sender keeps a few waiting there.
command qlPieceGo pNow
   local tK, tE, tN, tBytes, tHead
   repeat for each key tK in sQp
      put sQp[tK]["e"] into tE
      if sQl[tE]["off"] is "true" then
         next repeat
      end if
      if sQl[tE]["role"] is "host" then
         if sQp[tK]["relNeed"] is empty or pNow < sQp[tK]["relHold"] then
            next repeat
         end if
         put sQp[tK]["relNext"] into tN
         if tN >= sQp[tK]["relNeed"] + 4 or tN * kQlBlock >= sQl[tE]["total"] then
            next repeat
         end if
         put qlBytes(tK, tN * kQlBlock, kQlBlock) into tBytes
         if tBytes is empty then
            if sQp[tK]["broken"] is not empty then
               put empty into sQp[tK]["relNeed"]
               put empty into sQp[tK]["broken"]
               put "gone" into sQp[tK]["state"]
               qlTell tK, "no" & tab & "changed"
               qsBroken tE
            end if
            next repeat
         end if
         put empty into sQn
         put "put" into sQn["kind"]
         put tK into sQn["who"]
         put tN into sQn["n"]
         put "NQ1" & tab & "put" & tab & sQl[tE]["room"] & tab & "host" & tab & sQl[tE]["pass"] \
               & tab & sQp[tK]["who"] & tab & tN into tHead
         qlNetSend sQl[tE]["url"] & "share.php", tHead, qlBox(tBytes, sQp[tK]["adOut"] & " piece " & tN, sQl[tE]["fileKey"])
         exit qlPieceGo
      end if
      if sQl[tE]["state"] is "run" and sQl[tE]["route"] is "relay" and pNow >= sQl[tE]["pieceMs"] then
         put sQl[tE]["got"] div kQlBlock into tN
         put empty into sQn
         put "get" into sQn["kind"]
         put tK into sQn["who"]
         put tN into sQn["n"]
         put "NQ1" & tab & "get" & tab & sQl[tE]["room"] & tab & sQl[tE]["me"] & tab & sQl[tE]["pass"] & tab & tN into tHead
         qlNetSend sQl[tE]["url"] & "share.php", tHead, empty
         exit qlPieceGo
      end if
   end repeat
end qlPieceGo

command qlPutDone pK, pN, pSaid, pText
   local tWhy
   if sQp[pK] is not an array or sQp[pK]["relNeed"] is empty then
      exit qlPutDone
   end if
   set the itemDelimiter to tab
   if pSaid is "ok" and item 1 of pText is "ok" then
      put 0 into sQp[pK]["relBad"]
      if sQp[pK]["relNext"] is pN then
         add 1 to sQp[pK]["relNext"]
      end if
      exit qlPutDone
   end if
   put item 2 of line 1 of pText into tWhy
   if pSaid is "ok" and tWhy is "wait" then
      put the milliseconds + 900 into sQp[pK]["relHold"]
      exit qlPutDone
   end if
   if pSaid is "ok" and tWhy is among the items of ("off" & tab & "spent" & tab & "gone" & tab & "none" & tab & "over") then
      put empty into sQp[pK]["relNeed"]
      put "gone" into sQp[pK]["state"]
      qsLog "link: the server takes no more pieces (" & tWhy & ")"
      qlTell pK, "no" & tab & "spent"
      qsTouched
      exit qlPutDone
   end if
   add 1 to sQp[pK]["relBad"]
   if sQp[pK]["relBad"] > 8 then
      put empty into sQp[pK]["relNeed"]
      put "gone" into sQp[pK]["state"]
      qsLog "link: a piece could not be left at the server: " & char 1 to 160 of line 1 of pText
      qlTell pK, "no" & tab & "spent"
      qsTouched
      exit qlPutDone
   end if
   put the milliseconds + 1500 * sQp[pK]["relBad"] into sQp[pK]["relHold"]
end qlPutDone

command qlGetDone pK, pN, pSaid, pText
   local tE, tPlain, tNow
   put sQp[pK]["e"] into tE
   put the milliseconds into tNow
   if sQp[pK] is not an array or sQl[tE]["state"] is not "run" or sQl[tE]["route"] is not "relay" then
      exit qlGetDone
   end if
   if pSaid is "ok" and textDecode(byte 1 to 4 of pText, "ASCII") is "NQ1D" then
      put qlOpenBox(byte 5 to -1 of pText, sQp[pK]["adIn"] & " piece " & pN, sQl[tE]["fileKey"]) into tPlain
      if tPlain is not empty then
         put 0 into sQl[tE]["pieceMs"]
         qlTake tE, pK, pN * kQlBlock, tPlain
         if sQl[tE]["state"] is "run" then
            qlNote pK, "rl" & tab & (sQl[tE]["got"] div kQlBlock), "d"
         end if
         exit qlGetDone
      end if
   end if
   put tNow + 700 into sQl[tE]["pieceMs"]
   if pSaid is "ok" and char 1 to 2 of pText is "no" then
      set the itemDelimiter to tab
      if item 2 of pText is "over" then
         qlFail tE, "over"
         exit qlGetDone
      end if
   end if
   if tNow - sQl[tE]["movedMs"] > 90000 then
      qlFail tE, "quiet"
      exit qlGetDone
   end if
   -- the server may have been emptied meanwhile: ask for it again
   if tNow - sQl[tE]["movedMs"] > 25000 and tNow - sQl[tE]["askMs"] > 25000 then
      put tNow into sQl[tE]["askMs"]
      qlNote pK, "rl" & tab & pN & tab & "again", "d"
   end if
end qlGetDone

-- ---- the page ------------------------------------------------------------------------------------
function qsInBrowser
   return the platform is "HTML5"
end qsInBrowser

-- Runs a line of JavaScript in the page and returns its value; empty on the
-- desktop, and when the page refuses. Nothing another person sent goes into
-- pCode: names and lists cross in files (kQlPageList).
function qsJs pCode
   local tOut, tErr
   if not qsInBrowser() then
      return empty
   end if
   try
      do pCode as "JavaScript"
      put the result into tOut
   catch tErr
      put empty into tOut
   end try
   return tOut
end qsJs

-- Tells the page whether something would be lost if it went away now (it asks
-- first), and what to tell the server when it does.
command qlPageBusy
   local tE, tN, tText
   if not qsInBrowser() then
      exit qlPageBusy
   end if
   put 0 into tN
   put empty into tText
   repeat for each key tE in sQl
      if sQl[tE]["off"] is "true" then
         next repeat
      end if
      if sQl[tE]["role"] is "host" or sQl[tE]["state"] is "run" then
         add 1 to tN
      end if
      if sQl[tE]["met"] then
         put return & qlSection(sQl[tE], "bye") after tText
      end if
   end repeat
   if tText is not empty then
      put qlWrap(textEncode("NQ1" & tText, "ASCII")) into tText
   end if
   get qsJs("window.nc.busy(" & tN & ",'" & tText & "');''")
end qlPageBusy
-- ==== end of THE LINK ===========================================================

-- ---- the page around this stack (in a browser) ------------------------------------
-- What the user does in the page itself (files chosen or dropped, text pasted, the
-- system going dark) waits there as lines of news, fetched a few times a second:
--   pick <id> <files> <bytes> <title>    files were chosen; their list is in a file
--   none                                 ... none, or none that can be read
--   drag on|off                          files are being held over the window
--   text <base64url>                     pasted, or the address the page opened with
--   look                                 light turned to dark, or back
--   back                                 the page woke up again
--   say <kind> <base64url>               something the page has to tell
on qsPageNews
   local tNews, tLine, tErr
   set the defaultStack to the short name of this stack
   if not qsInBrowser() or sUi["built"] is not kQsUiVersion then
      exit qsPageNews
   end if
   put qsJs("window.nc.news()") into tNews
   repeat for each line tLine in tNews
      try
         qsPageLine tLine
      catch tErr
         qsLog "page: " & line 1 of tErr
      end try
   end repeat
   send "qsPageNews" to me in 200 milliseconds
end qsPageNews

-- The page takes its cover off the window. The engine loses a press that comes
-- before it has settled (its first moments after openStack), so this lets it go
-- round its loop a few times first, however slow the computer is.
on qsPageUp pTurns
   if pTurns > 0 then
      send "qsPageUp" && (pTurns - 1) to me in 50 milliseconds
      exit qsPageUp
   end if
   get qsJs("window.nc.ready();''")
end qsPageUp

command qsPageLine pLine
   local tA, tText, tLine
   set the itemDelimiter to tab
   switch item 1 of pLine
      case "pick"
         if qlNum(item 2 of pLine) is empty then
            break
         end if
         put url ("binfile:/tmp/nc-pick-" & item 2 of pLine) into tText
         delete file ("/tmp/nc-pick-" & item 2 of pLine)
         put textDecode(tText, "UTF-8") into tText
         put qlNum(item 2 of pLine) into tA["page"]
         put qlNum(item 3 of pLine) into tA["count"]
         put qlNum(item 4 of pLine) into tA["total"]
         put line 1 of tText into tA["title"]
         put line 2 to -1 of tText into tA["lines"]
         if tA["count"] > kQlMaxFiles then
            put "That is more than " & kQlMaxFiles & " files. Put them in a zip file and send that." into tA["err"]
         end if
         qsPicked tA
         break
      case "none"
         qsSay "Those files could not be read.", "bad"
         break
      case "drag"
         qsDragPaint (item 2 of pLine is "on")
         break
      case "text"
         put qsTrim(textDecode(qlUnwrap(item 2 of pLine), "UTF-8")) into tText
         if tText is empty then
            qsSay "There is no text on the clipboard.", "bad"
         else
            qsTakeText tText
         end if
         break
      case "look"
         qsLook
         qsPaint
         break
      case "back"
         qlKick
         break
      case "say"
         qsSay qsTrim(textDecode(qlUnwrap(item 3 of pLine), "UTF-8")), item 2 of pLine
         break
   end switch
end qsPageLine

-- How far it is, on the browser's own tab.
command qsPageTitle
   local tI, tPart
   put empty into tPart
   repeat with tI = 1 to sUi["rowN"]
      if sRows[tI]["pct"] is a number and (tPart is empty or sRows[tI]["pct"] < tPart) then
         put sRows[tI]["pct"] into tPart
      end if
   end repeat
   if tPart is not empty then
      put trunc(tPart) & "%" into tPart
   end if
   if tPart is not sUi["pageTitle"] then
      put tPart into sUi["pageTitle"]
      get qsJs("window.nc.title('" & tPart & "');''")
   end if
end qsPageTitle

command qsPicked pA
   local tPass
   put "send" into sUi["page"]
   put empty into tPass
   if sUi["lock"] is true then
      put qsTrim(field "qsSendPass") into tPass
      if tPass is empty then
         qsSay "Type a passphrase first, or switch the lock off.", "bad"
         exit qsPicked
      end if
   end if
   qsShareGathered pA, tPass
end qsPicked

-- The window is the browser's: as big as that is, turned when a phone is turned.
command qsWebWindow
   local tErr
   if not qsInBrowser() then
      exit qsWebWindow
   end if
   if sUi["touch"] then
      set the toolTipDelay to 0         -- a finger never leaves, so a tip would stay
   end if
   set the minWidth of this stack to 240
   set the minHeight of this stack to 300
   try
      mwFillScreen the short name of this stack
   catch tErr
      qsLog "page: " & line 1 of tErr
   end try
end qsWebWindow

-- The engine for browsers draws a computer's fonts badly unless it is given one.
command qsWebFonts
   local tName, tErr
   if not qsInBrowser() then
      exit qsWebFonts
   end if
   repeat for each item tName in "Arimo-Regular.ttf,Arimo-Bold.ttf"
      try
         start using font file ("/boot/standalone/" & tName)
      catch tErr
      end try
   end repeat
end qsWebFonts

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

-- Every control name this script names OR builds, derived from the source
-- rather than hand-picked. Both halves are needed: the first draft matched
-- only `field "x"` references and missed five of datachannel-loopback's eight,
-- because that demo reaches its two logs through a variable. A missing control
-- is not cosmetic - it is the "Chunk: error in object expression" class, found
-- at boot instead of when somebody clicks.
constant kQsScControls = "qsActivity,qsChipT,qsCode,qsDrop,qsEditPass,qsEditToggle,qsHelp,qsHomeField,qsLog,qsMadeAlt,qsMadePass,qsMethodCode,qsMethodLink,qsMethodTor,qsMethodWeb,qsName,qsPassSuggest,qsQr,qsRecvCode,qsRecvPass,qsRowsFolder,qsSendPass,qsSetA2,qsSettings,uiStatus"

command qsScRun
   local tMissing, tPort, tErr
   scBegin "qsLog"
   put scMissing(kQsScControls) into tMissing
   scAssert "all 25 controls this script names exist (missing: " \
         & scShow(tMissing) & ")", (tMissing is empty)
   scAssert "nothing shared yet (sShareCode is " & scShow(sShareCode) & ")", \
         (sShareCode is empty)
   scAssert "no folder routes loaded yet", (sUserRoutesLoaded is empty)

   if sSession is empty or sSession is 0 then
      scSkip "the torrentxt session surface", "no session - the extension is absent, or another TorrentXT stack " \
            & "holds THE session (runbook trap 5.1)"
   else
      put btListenPort(sSession) into tPort
      scAssert "the session is listening (handle " & scShow(sSession) \
            & ", port " & scShow(tPort) & ")", (tPort > 0)
      put btLastError() into tErr
      scAssert "btLastError is empty after a clean boot (" & scShow(tErr) & ")", \
            (tErr is empty)
      scAssert "the poll and repaint loops are armed", (sPolling is "true")
   end if

   -- sHasJson is a FAIL-CLOSED probe, not a feature flag: the .qsroutes.json
   -- loader refuses to run at all when the engine cannot parse JSON, so a
   -- false here silently removes a feature and the operator should see it.
   scLine "      optional layers: passphrase lock " & scShow(sCanEncrypt) \
         & ", engine JSON (.qsroutes.json loader) " & scShow(sHasJson)
   scArmProbe
end qsScRun
