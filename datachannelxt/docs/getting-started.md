# Getting started with DataChannelXT

This walks from install to a working two-machine connection. If you want the
zero-setup proof first, skip to section 5, **The loopback demo**: it needs no second
machine and no signaling infrastructure. The headline act, two machines chatting across the
internet with no server, is section 6.

**Status.** The binding is engine-proven (every public `dc*` handler; the async loopback
ran green standalone 2026-08-15). Section 6's `datachannel-dht-chat` ran on one machine on
Linux and on Windows on 2026-08-18, which is where the suite's engine notes 1.6, 6.6 and
6.7 were found (section 3 says why the event is `dcLocalDescriptionReady`), and a
DHT-signalled chat was reported working between two machines on one LAN on 2026-08-27
(the report did not name its stack: the dht-chat demo or closing-pass leg E). Section 6's
own two-machine flow has no recorded engine run, and the loopback demo of section 5 only
the maintainer's account that it "seems to work as intended" (Windows, 2026-09-26): treat
those steps as designed behaviour. The dated record is in
[../CLAUDE.md](../CLAUDE.md).

## 1. Install the extension

DataChannelXT is a standard OXT extension package: the LCB module
(`datachannel.lcb`, library `org.openxtalk.library.datachannel`) with the
native library bundled per platform under `code/<arch>-<platform>/
datachannelxt.{so,dll,dylib}`. Download its `.lce` from the
[extensions site](https://sethmorrowsoftware.github.io/xtalk-suite/#datachannelxt)
and choose it in **Tools > Extension Manager** with **+**; the engine then
resolves the `c:datachannelxt>` binding automatically via `the
revLibraryMapping`: no loose files, no `sudo`, no `LD_LIBRARY_PATH`. The Linux
libraries need glibc 2.38 or newer.

Also put `examples/datachannel-helpers.livecodescript` where your app can
`start using` it: it is the poll dispatcher every app wants.

## 2. The three habits every app needs

```livecodescript
on openStack
   dcInit                                      -- optional, but moves the one-time
                                               -- DTLS certificate cost off your
                                               -- first connection
   start using stack "dataChannelHelpers"
   dcStartPolling the long id of this card, 33 -- ~30 Hz; the latency knob
end openStack

on closeStack
   dcStopPolling
   -- BARE, not dcCleanup(): a zero-argument call in STATEMENT position parses as
   -- a command whose argument `()` is not an expression, and that one line fails
   -- the whole script's compile (dcStopPolling above is the same idiom). Parens
   -- belong only in EXPRESSION position, as in `dcCleanup() is 0`.
   dcCleanup     -- MANDATORY: there is no automatic unload hook; skipping this
                 -- leaks the native worker threads at quit
end closeStack
```

Everything the engine wants to tell you arrives as messages dispatched by the
helpers (`dcMessage`, `dcChannelOpen`, ...; the full list is in
[api-reference.md](api-reference.md)).

## 3. The WebRTC shape: signaling is yours

Two peers cannot meet out of thin air. WebRTC's contract: each side produces a
**description** (an SDP blob) and **candidates** (ways to reach it), and YOU
carry those between the peers over any channel that already exists: a
TorrentXT DHT rendezvous (serverless), a chat, a copy/paste, a web service.
After that, the peers talk directly.

With DataChannelXT the artifacts arrive as events, so a complete signaling
implementation is just four handlers:

```livecodescript
-- OFFERER (machine A)
put dcCreatePeer("stun:stun.l.google.com:19302") into sPeer
put dcCreateChannel(sPeer, "chat") into sChan   -- triggers the offer

on dcLocalDescriptionReady pEvent
   -- send pEvent["sdp"] and pEvent["sdpType"] to machine B somehow
end dcLocalDescriptionReady

on dcLocalCandidate pEvent
   -- send pEvent["candidate"] and pEvent["mid"] to machine B somehow
end dcLocalCandidate

-- when B's answer + candidates come back:
--   dcSetRemoteDescription sPeer, tSdp, tType
--   dcAddRemoteCandidate sPeer, tCandidate, tMid
```

Why `dcLocalDescriptionReady` and not `dcLocalDescription`: xTalk has ONE message
namespace, and `dcLocalDescription(pPeer)` is a public getter. An event of that name
is delivered to the getter, never to your handler (it threw "cannot convert value"
on an engine, the suite's engine note 6.7), so the event was renamed on 2026-08-18.

```livecodescript
-- ANSWERER (machine B)
put dcCreatePeer("stun:stun.l.google.com:19302") into sPeer
-- apply A's offer; DataChannelXT auto-creates the answer, which arrives as
-- B's own dcLocalDescriptionReady event -> ship it back to A
dcSetRemoteDescription sPeer, tOfferSdp, "offer"

on dcChannelIncoming pEvent
   put pEvent["channel"] into sChan   -- A's channel, arriving on B
end dcChannelIncoming
```

Both sides then get:

```livecodescript
on dcChannelOpen pEvent
   put dcSendText(pEvent["channel"], "hello!") into tResult   -- 0, or a negative code
end dcChannelOpen

on dcMessage pEvent
   if pEvent["text"] is not empty then
      -- a text message
   else
      -- pEvent["payload"] is a binary Data
   end if
end dcMessage
```

### Copy/paste (non-trickle) signaling: good for a first two-machine test

Shipping every candidate separately ("trickle") connects fastest, but you can
also wait for gathering to finish and ship ONE blob each way:

```livecodescript
on dcGatheringStateChange pEvent
   if pEvent["state"] is 2 then   -- kGatheringComplete
      -- this SDP now CONTAINS the candidates; paste it to the other machine
      put dcLocalDescription(pEvent["peer"]) into field "myBlob"
   end if
end dcGatheringStateChange
```

On the far side, `dcSetRemoteDescription` with that blob is the ONLY call
needed; no candidates are shipped at all. Two humans with a chat window can
bootstrap a connection this way.

## 4. STUN and TURN

- `dcCreatePeer("")`: no servers; works on one machine or a LAN.
- A **STUN** line (`stun:stun.l.google.com:19302`) lets peers behind ordinary
  home NATs discover their public addresses; most pairs connect directly.
- A **TURN** line (`turn:user:pass@turn.example.com:3478?transport=udp`) adds a
  relay for the hostile-NAT minority. TURN relays your traffic, so it needs
  credentials, which ride inside the URI and live in ordinary memory (the
  usual scripting-secret caveat).

One server per line in the `dcCreatePeer` argument.

## 5. The loopback demo

`examples/datachannel-loopback.livecodescript` runs both peers in one stack and
does its "signaling" in four script lines. It is ONE paste-and-run file - the
poll dispatcher is carried inside it, so there is no helpers stack to put in
use first. Paste it into a new stack's script and reopen the stack (opening the
file itself from disk builds no window: the suite's engine note 5.5), click
**Connect**, watch the states go `connecting -> connected`, then chat between
the two panes. Its `dcLocalDescriptionReady`/`dcLocalCandidate` handlers are
the template for real signaling: replace "hand it to the other local peer"
with "transmit it".

## 6. The flagship demo: DHT-signalled chat (two machines, no server)

`examples/datachannel-dht-chat.livecodescript` is the copy/paste flow of
section 3 with the human removed: **TorrentXT's DHT carries the blobs.** One
side clicks **Host a room** and sends the room code to the other, who pastes
it and clicks **Join**; the offer and answer travel as signed BEP44 mutable
items, ICE punches the NATs, and the chat itself is a direct DTLS data
channel, with no server of yours anywhere. Open it the same way as section 5.

Worth stealing from it even if you never run it:

- **The room code is a keypair.** `btDhtKeypair` is deterministic on a 64-hex
  seed, so handing someone the seed hands them the same signing keypair: a
  shared write-capability for one DHT mailbox, minted fresh per room.
- **Non-trickle over a slow channel.** A DHT round-trip is seconds, so the
  demo ships ONE blob per side (wait for `dcGatheringStateChange` == 2), never
  a candidate trickle.
- **The 1000-byte BEP44 budget.** Blobs are compressed and, when still too
  big, split across content-addressed immutable items listed in the mutable
  head (the wire-format comment at the top of the script has the details).
- **Nonce-paired offer/answer.** DHT items linger for hours; a nonce echoed
  from offer to answer is what lets "Reconnect" reuse a room code safely. The
  nonce is 8 lowercase hex, and a blob carrying anything else is dropped where
  the body is parsed, before the nonce is stored or compared (2026-09-27;
  verified statically; needs an OXT pass).

It needs BOTH extensions installed (TorrentXT is probed at startup and the
demo fails closed with an install message when absent).

## 7. Where to go next

- [api-reference.md](api-reference.md): every handler, event, key, and constant.
- The runtime self-test (`tests/datachannel-selftest.livecodescript`): paste
  it into a stack script to verify the installed binding end to end.
- Talking to a **browser**: the far side is standard WebRTC,
  `new RTCPeerConnection()` and `pc.ondatachannel`, with the same SDP/candidate
  dance over your signaling; text arrives as strings, `dcSendData` as
  `ArrayBuffer`. [browser-interop.md](browser-interop.md) has a ready-made page
  and OXT script that do this with copy/paste signaling.
- **Bulk transfer**: the per-message budget is 60000 bytes by design. Chunk
  small files over the channel if you must, but the family's answer to bulk is
  TorrentXT; use the data channel for control and presence.
