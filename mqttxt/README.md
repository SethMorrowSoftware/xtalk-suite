# mqttxt

**MQTT for OpenXTalk / the xTalk family: talk to Home Assistant, ESP32 and Arduino boards,
and any MQTT broker.**

mqttxt is one script library, pure LiveCodeScript: an MQTT 3.1.1 client. It connects to a
broker, publishes, subscribes with wildcards, keeps the connection alive, comes back by
itself when the connection is lost, and hands every message to a handler of yours. It uses
the engine's own sockets, so it needs no extension and nothing native beside it, and the
same file works in OXT-Beyond, HyperXTalk and LiveCode Community 9. In a web page, where
the engine has no sockets, it uses the browser's WebSocket, and the handlers are the same.

```
src/mqttxt.livecodescript                   the library (public mqtt*)
examples/mqtt-desk.livecodescript           a demo: a pretend lamp and thermometer, a log, a box to publish from
examples/home-assistant-device.livecodescript   a stack that Home Assistant finds by itself
```

To install it in the IDE, download the `mqttxt` package, an `.lce` file, from the
[extensions site](https://sethmorrowsoftware.github.io/xtalk-suite/#mqttxt), open
**Tools > Extension Manager**, click **+** and choose it. The
[guide](docs/getting-started.md) has the other ways.

## What it can do

- **Connect** (`mqttConnect`) over plain TCP (`mqtt://`), TLS (`mqtts://`), WebSockets
  (`ws://`) and WebSockets over TLS (`wss://`), with a user name and password, a clientId
  of your own, and a session the broker keeps. `mqttAddressInfo` reads an address without
  connecting, to check what someone typed.
- **Publish** (`mqttPublish`, `mqttPublishData`) text or bytes at quality of service 0, 1
  or 2, retained or not. Messages published while there is no connection wait in a queue
  and go out when it is back.
- **Subscribe** (`mqttSubscribe`, `mqttUnsubscribe`) with the `+` and `#` wildcards, each
  subscription to a handler of its own if you like. Subscriptions are made again after
  every reconnect.
- **Stay connected.** Keep-alive pings, a broker that stops answering noticed, and
  reconnecting with waits that grow (and differ a little from client to client, so a room
  full of them does not come back in one instant). A wrong password or a certificate that
  is not trusted ends the client instead: waiting does not change those.
- **A last will**, so that others learn that your app is gone.
- **Nothing blocks.** `mqttConnect` returns at once; what happens later arrives as
  messages (`mqttConnected`, `mqttMessage`, `mqttDisconnected`, `mqttError`, ...), sent
  from the engine's own message loop. Two waiting commands exist for scripts that want to
  go step by step, and the app keeps running while they wait.
- **Safe by default.** Certificates are checked, against the host name; `caFile` trusts an
  authority of your own for one client without touching the rest of the app. A password,
  a user name or a key in the address never reaches the protocol log, and a refusal never
  repeats the address (it may hold one of them). What the broker sends is held to the
  specification and to a size limit. No wait has no end.

What it does not do: MQTT 5, client certificates, or keep its queue when the app quits.

## Quick taste

```livecodescript
local sClient

on openStack
   mqttConnect "mqtt://192.168.1.10"
   put it into sClient
   mqttSubscribe sClient, "home/+/temperature"
end openStack

on mqttMessage pClient, pTopic, pMessage
   put pTopic && pMessage & return after field "Log"
end mqttMessage

on mouseUp
   mqttPublish sClient, "home/kitchen/light/set", "ON"
end mouseUp

on closeStack
   mqttDisconnectAll
end closeStack
```

[docs/getting-started.md](docs/getting-started.md) carries on from there: topics, quality
of service, the options, TLS at home, a web page, Home Assistant, boards, and what each
error means.

## The examples

`examples/mqtt-desk.livecodescript` is **MQTT Desk**: paste it into a new stack's stack
script, apply, then close the stack and open it again. It is a desk with a pretend
thermometer and a lamp that talk to the stack through the broker you give it, so you can
watch MQTT work with no hardware: readings arrive, the lamp answers its switch, pulling
the pretend device's plug shows its last will, and a log lists everything that passes. It
carries the library inside it and connects nowhere until you press Connect.

`examples/home-assistant-device.livecodescript` makes a stack a device in Home Assistant,
a temperature sensor and a switch, found by Home Assistant's MQTT discovery with nothing
set up by hand there.

## Status

Joined the suite on 2026-12-26. What has run, and where:

- **On an engine**, 2026-12-26: `tools/run-engine-tests.py` ran the library in OXT-Beyond's
  standalone engines 0.2.10, 0.2.9 and 0.2.7-rc.6, on Linux x86-64 and on Windows 11
  x86-64, with a window and without one (`-ui`), also with `explicitVariables` and loaded
  as an IDE loads an installed extension, against a test broker written for it and, on
  Linux, against Mosquitto 2.0.18, all on 127.0.0.1: all four transports, quality of
  service 0, 1 and 2 both ways, retained messages, wills, kept sessions, keep-alive, every
  way of losing a connection that the test broker can stage, and the refusals (untrusted
  and wrong-name certificates, each CONNACK refusal, wrong WebSocket answers, a silent
  broker, a closed port, bad input). Python then reads what the broker received. Both
  examples run inside it, built and driven by script. The suite's lane repeats it for
  every change, on Linux, Windows Server 2025 and macOS 15 (Apple silicon), on 0.2.10 and
  0.2.7-rc.6: green on all of them the same day.
- **On LiveCode Community 9.6.3's engine**, 2026-12-26, the 64-bit one for Windows, and on
  OpenXTalk Lite 9.7.1's, on Windows 11: the same tests against the test broker, with a
  window, with a window and loaded as an installed extension is, and without a window. All
  of them passed.
- **With six more brokers**, 2026-12-26, by hand, on Linux x86-64, engine 0.2.10, all four
  transports: ActiveMQ Artemis, Mochi MQTT, HiveMQ CE, aedes, amqtt and RabbitMQ. mqttxt
  works with each; [docs/testing.md](docs/testing.md) says what each does its own way, and
  which two faults of mqttxt 0.1.0 they found.
- **In a web page**, 2026-12-26: the same tests ran inside the web Stack Player of
  OXT-Beyond 0.2.10 in headless Chromium, over `ws://` and `wss://`, against both brokers.
- **In an IDE**, 2026-12-26: OXT-Beyond 0.2.10's on Linux x86-64, on a virtual screen. The
  package was installed with the command behind the Extension Manager's **+**, a new stack
  used the library with nothing else set up, and MQTT Desk, opened from the suite's
  `start-here` stack, was used with the mouse ([docs/testing.md](docs/testing.md)).
- **As people install it**, on 2026-12-27: OXT-Beyond 0.2.10's IDE on Windows, macOS
  and Linux (x86_64 and ARM) installed the package from the suite's extensions site
  (`v2026.12.26.7`), and it loaded, answered one call and was there again after a restart
  (the suite's run 52034978284, repeated after every release).
- **Not yet:** no run has reached a real Home Assistant, a board, or a broker on another
  machine; an IDE on Windows or macOS has made that one call and no more; it has not run
  on Android or iOS, in LiveCode Community's IDE, in HyperXTalk, or in a browser other
  than Chromium: verified statically; needs an OXT pass (and a live pass). Nobody has
  used the demo by hand.
- **Three engine faults to know about.** Engines up to OXT-Beyond 0.2.9, and LiveCode
  Community's and OpenXTalk Lite's, accept a trusted certificate that has no common name
  for any host. mqttxt cannot check what the engine did not;
  [docs/engine-findings.md](docs/engine-findings.md), finding 12, says what narrows it. On
  Windows, a script that runs without a window (`-ui`) needs OXT-Beyond 0.2.8 or later for
  `mqtts://` and `wss://` (finding 6). And on every engine so far, a
  socket that your own script opens in the handler that has just closed another one, or
  dropped a client, can be cut at once (finding 5): open it from a
  `send ... in 50 milliseconds` that is the last thing your handler does.

## Building and testing

There is nothing to build. To test, with an OXT-Beyond engine:

```sh
python3 tools/run-engine-tests.py <path to standalone-community> [--explicit] [--as-extension] [--window]
python3 tools/run-engine-tests.py --web <the StackPlayer folder of a web-player archive>
bash tools/run-gates.sh
```

Every broker the tests use is started by the tests, on 127.0.0.1; none ever reaches a
public broker. [docs/testing.md](docs/testing.md) has the details.

## Documentation

- [docs/getting-started.md](docs/getting-started.md) - connecting, topics, options, TLS,
  a web page, Home Assistant, boards, errors.
- [docs/api-reference.md](docs/api-reference.md) - every public handler and message.
- [docs/testing.md](docs/testing.md) - the test brokers and what a run proves.
- [docs/engine-findings.md](docs/engine-findings.md) - the engine behaviours the transport
  is built around.
- [CLAUDE.md](CLAUDE.md) - rules and gotchas for anyone changing this member.

## License

MIT (see [LICENSE](LICENSE)).

<!-- ==== SUITE RELATIONSHIP BEGIN (generated by tools/sync-member-readmes.py in the xTalk suite from tools/member-registry.py and the carried-copy registries; do not edit inside the markers) ==== -->

## Relationship to the xTalk suite

mqttxt is developed in the **xTalk suite** monorepo at https://github.com/SethMorrowSoftware/xtalk-suite, as its
`mqttxt/` member, and PUBLISHED from there into this repository,
https://github.com/SethMorrowSoftware/mqttxt: once a change lands on the suite's `main` and
the suite's gates pass, the suite's `tools/publish-members.py` replays it
here as a commit carrying a `Suite-Commit:` trailer that names the suite
commit it came from. The suite is the source of truth; this repository is
its published copy, one commit for each change to `mqttxt/` that landed on
the suite's `main`.

**Contributing.** Please open issues and pull requests at the suite. A pull
request opened here is not lost - the suite brings it home with
`python3 tools/publish-members.py port mqttxt --ref pull/<n>/head`, keeping its
author - but a commit made here directly holds up the next publish until
it has been ported, because publishing never overwrites work it did not
write. The suite's `docs/MEMBER-REPO-SPLIT.md` is the whole workflow.

**Suite-level paths cited from here.** This member's `CLAUDE.md` and
`docs/` cite files that live at the suite root, not in this tree:
`docs/OXT-ENGINE-NOTES.md` (engine behaviour, the authoritative list),
`docs/OXT-PASS-RUNBOOK.md`, `tools/build-all.sh`,
`tests/suite-selftest.livecodescript` and the suite-level `docs/`
index. Read them at `https://github.com/SethMorrowSoftware/xtalk-suite/blob/main/<path>`. A path of the
form `../<member>/...` names a sibling member of the suite; each has its
own repository, listed in `tools/member-registry.py` there.

**Sibling members this member's gates need beside it.** None: `bash
tools/run-gates.sh` (this member's own gate list, the one CI runs)
needs nothing but this checkout and Python 3.

**Carried copies inside this member, and where their masters are.**
Every runnable stack here is one paste-and-run file, so it carries what
it needs verbatim between marker lines. The masters, and the drift gates
that hold every copy byte-identical to them, live in the suite and do
not travel with this member; refresh a copy from the suite (the marker
lines name the master) rather than editing inside the markers.

- The demo UI kit (`tools/ui-kit.livecodescript`; gate `tools/check-ui-kit-drift.py`) in `examples/mqtt-desk.livecodescript`.
- The boot self-check block (`tools/demo-selfcheck.livecodescript`; gate `tools/check-demo-selfcheck-drift.py`) in `examples/mqtt-desk.livecodescript`.
- This member's own library, embedded into its own stacks by the same tool so each is one file to paste: `examples/mqtt-desk.livecodescript` carries `src/mqttxt.livecodescript`.
- `tools/check-livecodescript.py`: byte-identical copies of the family's unified tooling, held identical across members by the suite's `tools/check-checker-drift.py` and fixture-tested there by `tools/test-checker.py`.

**What this repository cannot check on its own.** The suite-wide gates -
cross-library name disjointness (`tools/check-cross-library-names.py`),
the carried-copy drift gates above, embed freshness, the cross-member
handler-call and typed-boundary checks (`tools/check-handler-calls.py`,
`tools/check-lcb-call-types.py`), the timer-pin closure, and the suite
paste's coverage ratchet (`tools/check-suite-coverage.py`) - run only in
the suite. `tools/run-gates.sh` here is this member's own list, and the
suite's `tools/build-all.sh` runs that same script, so the two cannot
disagree about what this member's gates are.

<!-- ==== SUITE RELATIONSHIP END ==== -->
