# CLAUDE.md

Guidance for Claude Code in the mqttxt member of the xtalk-suite monorepo (`mqttxt/`). Where
anything disagrees, the code and this file win.

## What this is

**mqttxt** is an MQTT 3.1.1 client for OXT and the xTalk family, in one pure-LiveCodeScript
library, `src/mqttxt.livecodescript` (public `mqtt*`, private `__mqtt*`): connect over plain
TCP, TLS, WebSockets and WebSockets over TLS, publish and subscribe at quality of service 0
to 2, retained messages, a last will, kept sessions, keep-alive, reconnecting. No extension,
no native code, nothing built per platform. On the desktop and mobile it rides the engine's
sockets; in a web page (`the platform is "HTML5"`) the browser's own WebSocket, driven
through `do ... as "javascript"`, and the public surface is the same.

`examples/mqtt-desk.livecodescript` is the demo (the library embedded by the suite's
`tools/sync-demo-embeds.py`; its own handlers are `md*`).
`examples/home-assistant-device.livecodescript` is a device that Home Assistant's MQTT
discovery finds (its handlers are `ha*`).

It speaks 3.1.1, not 5, on purpose: every broker takes 3.1.1, Home Assistant and the small
boards speak it, and MQTT 5's properties would double the codec for features these users do
not reach for. MQTT 5 is in the suite's `docs/WORK-PLAN.md`.

## The rules

1. **No broker but the tests' own.** Every listener a test talks to is started by the test,
   on 127.0.0.1. No test, example or doc sample names a public broker, and an example
   connects nowhere until the person gives it an address. A live pass uses the tester's own
   broker.
2. **Nothing blocks, and every wait has an end.** Reads and writes are the message forms.
   Every try has a deadline, kept by one housekeeping timer (`mqttOnTick`); the two waiting
   commands are `wait until ... with messages` against a deadline. Only that timer says that
   a limit has run out: it knows when the app was busy, which is no silence of the broker's
   (`__mqttMoreTime`; docs/engine-findings.md, "A busy app"). Every read and write of
   a socket goes through `__mqttRead` and `__mqttWrite`, which take the engine's own time
   limit off it: at that limit a Windows engine without a window can stop for good
   (docs/engine-findings.md, finding 14).
3. **No handler of the app's runs inside a socket message.** What the app is told is queued
   (`__mqttEmit`) with its target captured, and sent from `mqttOnDeliver`. An error in the
   app's handler is the app's to see and leaves no connection half handled.
4. **TLS: open plain, `secure socket ... with verification for host`, and let the client's
   first bytes drive the handshake; arm no read before that write is reported done**
   (docs/engine-findings.md, findings 1, 2, 4 and 6). `caFile` is set as `the
   sslCertificates` only around that first write and put back. No handler opens a socket
   at once, `mqttConnect` included: `__mqttOpenSoon` has the timer do it two rounds later,
   when the engine has had its say about the ones that were closed (finding 5). Count
   rounds for that, not lateness: on a slow computer every round is late.
5. **Secrets stay secret.** The log never holds a password, a user name (some services
   put a token there) or what follows a `?` in a WebSocket address (some put a key there).
   A refusal never repeats the address, which may hold any of them, and `mqttInfo` shows
   the address without them. An `@` after the path has begun is refused, because what
   stands before it is then a piece of a password.
6. **The broker is not trusted.** Every packet is decoded strictly and held to `maxPacket`;
   what is not MQTT 3.1.1 ends the connection with a reason, and nothing a broker sends
   can throw into the app or grow without bound.
7. **The engine's socket messages are shared.** `socketClosed`, `socketError` and
   `socketTimeout` only ask `mqttSocketClosed` and friends, which answer whether the socket
   was mqttxt's; anything else is passed on (the suite's root CLAUDE.md, "Engine socket
   names"). A socket's name carries a tag of this copy of the library, so a copy embedded
   in a demo and the library in use beside it never claim each other's sockets.
8. **No breaking changes.** The public handlers, the messages and their parameters, the
   option names and the error prefix "mqttxt:" are what apps are written against. Add; do
   not rename or re-order.
9. **Doc blocks are read by machines too.** No line of a `/** */` block starts with a word
   that opens or closes a handler or a declaration (`on`, `end`, `local`, ...), at any
   indent, and no prose line opens with one word and a colon. The five messages that the
   engine or the library sends itself are declared `on` and carry no block
   (`tools/build-api-docs.py`, `NOT_API`). Every example must compile: the engine run
   compiles each one.
10. **Done means:** `bash tools/run-gates.sh` passes, and `tools/run-engine-tests.py`
    passes on an engine (also with `--explicit` and with `--window`) and with `--web`. New
    behaviour gets a test, a fix the test that would have caught it, and the runner's
    floors rise with the counts. The API reference is generated: edit the doc blocks, then
    run `tools/build-api-docs.py`. After a library edit the suite's
    `tools/sync-demo-embeds.py` refreshes the demo.

## Gotchas (each cost a run)

- `codepointOffset(needle, text, skip)` answers from the start of the text; `offset` with a
  skip answers from the skip. Give no skip; cut the text.
- `empty & data` is no longer strictly binary; `put data after x` is. Build buffers with
  `put ... after`, and make what a caller handed over binary with `__mqttBytes`.
- Array keys fold case: subscriptions are kept under `__mqttKey` (hex of the UTF-8).
- Two texts that both read as numbers compare as numbers: topic levels are compared with a
  letter in front.
- Never delete handled bytes from the front of a buffer: walk it with a position (finding
  8). It was seventy times slower.
- Closing a socket with unread data resets the connection and the broker loses what it had
  not read, the DISCONNECT included: the goodbye lingers (`__mqttGoodbye`).
- A write's result says that the engine has taken the bytes, not that they are out. A
  large message counts as sent when its write is reported (`["q0Left"]`): an app that
  quit right after `mqttDisconnected` cut one off before the goodbye waited for that.
- Two SUBSCRIBEs or UNSUBSCRIBEs for one filter can be unanswered at once. Only the answer
  to the last one counts (`["pid"]`).
- The engine's text about a TLS failure may be an earlier socket's (finding 10). Believe it
  only for a client that verifies, and only at the second look.
- A socket's open message also arrives for a connection that was refused, now and then
  when the engine has let go of the socket already (finding 11): look for it in
  `the openSockets`, then ask `peerAddress`, and not on a phone, where that says nothing.
- A single-line `if ... then ...` followed by an `else` line does not compile as it reads.
- The suite's token-shadow trap: `tEnd`, `tOp`, `tAb`, `tIme` and friends are refused by
  the static gate. Name locals with a whole word.
- In the tests, set `the defaultStack` back before deleting a stack you made it: 0.2.7-rc.6
  crashes otherwise.
- In a page nothing says why a WebSocket failed; three different causes read alike. Do not
  write a test that expects them told apart.
- Windows with a window and Windows without one hear of their sockets by different code in
  the engine (findings 6, 13 and 14). Run both. A connection that the other side ends is a
  `socketClosed` in the one and often "Error 10053 on socket" in the other: word a reason
  for both (`__mqttHungUp`).
- On Windows without a window, before 0.2.8, what is published on a quiet TLS connection
  waits in the engine until the broker speaks (finding 6). A test that publishes on one and
  waits uses `arrivesAfterQuiet`, which makes the broker speak there, and says so.
- In a test, a new client's socket is not in `the openSockets` yet when `mqttConnect` has
  returned (finding 5): ask `openedOne()`, which has it opened. A test that has to be
  faster than the engine fails on a slow computer: wait for the event or the line of the
  log, not for a time, and run a new test on a core that it shares with ten busy loops.
- Brokers differ where the specification lets them, and some do less than it says: RabbitMQ
  answers a message at quality of service 2 with a PUBACK, ActiveMQ Artemis hangs up on a
  WebSocket frame of more than 65536 bytes. The test broker does both (mode `qos1`,
  `MAX_FRAME`). docs/testing.md, "Other brokers", has the six that were tried.
- In a test, write to a socket of the test's own with a message: a write that waits
  swallows the `socketClosed` that comes in that time (finding 13).
- An app that cancels every pending message cancels the library's clock with its own. It is
  looked for (`__mqttWatch`, `__mqttToCome`): a new place that arms or needs it has to ask
  whether the message is still to come, not whether there is an id.
- macOS answers a connection to a port that is bound and not listened on with silence, not
  with a refusal: `dead_port` in the runner picks a port nobody has.
- `this stack` is the defaultStack, not the stack whose script is running. To name that
  one, use `me`.

## Status

Verified on 2026-12-26 on OXT-Beyond's standalone engines 0.2.10, 0.2.9 and 0.2.7-rc.6, on
Linux x86-64 and Windows 11 x86-64, with a window and without, also with
`explicitVariables` and loaded as an installed extension is, against the test broker and,
on Linux, Mosquitto 2.0.18; on the engines of LiveCode Community 9.6.3 and OpenXTalk Lite
9.7.1, on Windows 11 x86-64, against the test broker; in the web Stack Player of 0.2.10 in
headless Chromium; and in 0.2.10's IDE on Linux, on a virtual screen (the package
installed, the demo used with the mouse: docs/testing.md). macOS 15 on Apple silicon runs
it in the suite's lane only, on 0.2.10 and 0.2.7-rc.6, green the same day. On Windows, the
last changes of that day (a busy app, a slow TLS start) have run on OXT-Beyond's engines
in the lane and under Wine. OXT-Beyond 0.2.10's IDE on Windows, macOS and Linux (x86_64
and ARM) installed the published package and had one answer from it on 2026-12-27 (the
suite's run 52034978284). More than that in an IDE on Windows or macOS, a mobile engine,
LiveCode Community's IDE, HyperXTalk, a real Home Assistant, board or public broker:
verified statically; needs an OXT pass and a live pass. Open work is in the suite's
`docs/WORK-PLAN.md`.
