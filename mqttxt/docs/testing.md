# Testing mqttxt

Every test talks to a broker that the test itself starts, on 127.0.0.1. Nothing here ever
reaches a public broker, a Home Assistant or anybody's device.

## The engine run

```sh
python3 tools/run-engine-tests.py <path to standalone-community> [--explicit] [--as-extension] [--window]
```

`tools/run-engine-tests.py` starts the brokers, then runs
`tests/engine-tests.livecodescript` in the engine with `-ui` (no window, no display). First
it compiles the library, the tests and both examples in that engine, because a script that
does not compile leaves a `-ui` engine idle with no message.

The library is loaded with `start using`, as an app does it. `--as-extension` puts it into
the backscripts instead, as an IDE does with a script library that was installed as an
extension; `--explicit` turns `explicitVariables` on first. `--window` starts the engine
with its user interface, as every app with a window has it: a Windows engine then hears of
its sockets in another way (docs/engine-findings.md, findings 6, 13 and 14), so a green
run without a window says little about one with it there. The tests open no window of their
own; on Linux the engine needs a display (`xvfb-run -a` gives it one) and GTK 2. The tests
are the same whatever the options. `--strict-names` is for an engine that refuses the
certificate of finding 12, and makes taking it a failure.

A run needs Python 3 and an `openssl` command: the brokers' certificates are made for each
run, by an authority of the run's own, and thrown away with it. `MQTTXT_OPENSSL` names the
command where the one on PATH will not do.

**The test broker**, `tools/mqttbroker.py`, is an MQTT 3.1.1 broker written for the tests,
standard library only. It keeps a record of every packet it received, which is what makes
the second verdict below possible, and it holds what it receives to the specification: a
packet a real broker would let pass and the specification does not is a recorded fault.
In one thing it asks for more than the specification does: it hangs up on a WebSocket frame
of more than 65536 bytes, because some brokers do ("Other brokers" below).
Its listeners:

| Listener | What it is for |
|---|---|
| plain TCP, TLS, WebSockets, WebSockets over TLS | a broker that behaves: quality of service 0, 1 and 2 both ways, retained messages, a last will, sessions it keeps, passwords, a client that takes over another's clientId |
| silent | accepts a connection and never answers: a try must time out, not hang |
| closing | hangs up as soon as it has read CONNECT |
| one for each CONNACK refusal | wrong protocol, clientId not taken, not available, wrong password, not allowed |
| garbage | answers with bytes that are not MQTT |
| fragment | sends its answers one byte a segment |
| no ping | never answers a ping: the client must notice and come back |
| late | takes 0.6 seconds over CONNACK and over the answer to a ping, as a broker far away does, and waits half a minute longer than others for a client it hears nothing from |
| no QoS 2 | grants 1 for it and takes a message sent at 2 as one sent at 1, as RabbitMQ does |
| inject | takes orders from the test on a topic of its own: cut the line, go quiet, stop reading for a while, cut a large message off in the middle, send these bytes |
| TLS, wrong name | a certificate for another host, from the tests' authority |
| TLS, stray | a certificate for the right host, from an authority nobody trusts |
| TLS, address | a certificate made for the address 127.0.0.1 |
| TLS, no common name | a certificate for another host, with no common name (docs/engine-findings.md, finding 12) |
| TLS, slow to start | waits before it starts TLS: one with a good certificate, and a stray one |
| six wrong WebSocket answers | 404, a wrong accept key, no subprotocol, a wrong one, a text frame, frames in pieces with a ping in the middle |

**Mosquitto**, where it is installed, is started as well, as a separate program with a
configuration and a password file of the run's own, on ports of its own, with the same four
transports. The groups for a broker that behaves run against both, so the library is not
only held to a broker written by the people who wrote the library. `--require-mosquitto`
makes its absence a failure (the suite's Linux lane passes it); `--no-mosquitto` leaves it
out.

**A Python client** is connected to each broker. It answers a question the engine asks and
sees everything the engine publishes, so the engine's side of every exchange has a witness
that shares no code with it.

**The groups** (`--only tls,ws` runs some of them): `pure` (topics, filters, the packet
codec against bytes written out by hand from the specification), `refusals` (bad addresses
and options), `py` and `mosq` (the exchanges, against each broker), `tls`, `ws`, `faults`
(ports where nothing listens, lines that are cut, a new client in the handler that closed
another connection), `inject`, `quiet`, `alive` (keep-alive), `busy` (an app that is busy
for longer than each of the time limits, and one that cancels every pending message),
`objects` (who is sent the messages), `log`, `demo` (the MQTT Desk, built and driven by
script), `ha` (the Home
Assistant example, with the test playing Home Assistant's part) and `all`
(`mqttDisconnectAll`).

**What it ran on** is the first line that the engine prints (`# RUN ON:`), in the engine's
own words. OXT-Beyond 0.2.10 and 0.2.9 say 9.7.1-BeyondEngine there, 0.2.7-rc.6 and
OpenXTalk Lite 9.7.1-OXT, and LiveCode Community 9.6.3.

**Two verdicts.** The engine's own checks, and Python's: the runner reads what the test
broker recorded and what the Python client received. Every CONNECT says MQTT 3.1.1, and
nothing sent broke the specification or RFC 6455. The client got the text as UTF-8, all
256 byte values, 70000 bytes and a burst of 200 messages in order, over each transport. A
will was published for the client that was dropped and none for the one that said goodbye.
An unacknowledged message was sent again with DUP and its old number where the broker kept
the session, and as a new message where it did not. The Home Assistant example's discovery
messages parse as JSON with the keys Home Assistant needs. A fault that mqttxt's decoder
shares with its encoder cannot hide from the second reading.

**No test may have to be faster than the computer.** A check waits for the event it is about,
or for the line in the protocol log, with a limit that is only there to end a run that
hangs; where a time limit is the subject itself, the test tries again with a longer one and
says so. A new test is run on one processor core that it shares with ten programs that only
burn time (`taskset`), because the suite's lanes run on machines that can be that slow.

**Green** means the engine exited 0, printed a SUMMARY line with no failure and at least
the floor of checks (`FLOOR` in the runner, and more with Mosquitto), and every Python
check passed, of at least its own floor. The floors sit at the counts of a full run: a run
that checks less than it did is not the run that was green before.

## Other brokers

Six more were tried in Mosquitto's place, on 2026-12-26: the same group of tests (`mosq`) in
engine 0.2.10 on Linux x86-64, over all four transports, with the broker on the same
computer. This is done by hand; no lane repeats it. mqttxt connected, subscribed, published
and received with every one of them. The checks that failed are the ones that ask for
Mosquitto's own way in something that the broker does in another:

| Broker | Checks that failed | Its own way |
|---|---|---|
| ActiveMQ Artemis 2.44.0 | none | hangs up on a WebSocket frame of more than 65536 bytes |
| Mochi MQTT 2.7.9 | none | |
| HiveMQ CE 2026.6 | 3 of Python's 28 | messages of different quality of service may overtake each other |
| aedes 2.2.1, the broker of a Node-RED add-on | 4 of Python's 28 | the same |
| amqtt 0.12.2 | 10 of the engine's 219, 4 of Python's 28 | delivers at the quality of service of the subscription, also what was published at a lower one; does not pass on the empty message that clears a retained one |
| RabbitMQ 3.12.1 | 10 of the engine's 219, 4 of Python's 28 | has no quality of service 2; hands out retained messages only to a subscription without a wildcard |

RabbitMQ's run was of a copy of the tests with two changes: the Python client takes a PUBACK
for what it published at quality of service 2, and the test of retained messages subscribes
without a wildcard.

Two of the six found a fault in mqttxt 0.1.0. 0.1.1 has neither, and the test broker does
what the two do, so that they stay found:

- RabbitMQ answers a message published at quality of service 2 as if it had been sent at 1.
  0.1.0 went on waiting for the other answer: `mqttPublished` never came, and with twenty
  such messages under way (`maxInflight`) the queue stood still.
- ActiveMQ Artemis closes the connection when a WebSocket frame is too large for it. 0.1.0
  sent a message of more than 65536 bytes as one frame, and again after each reconnect.
  0.1.1 cuts it into several, which MQTT allows.

## In a web page

```sh
python3 tools/run-engine-tests.py --web <the StackPlayer folder of a -web-player archive>
```

The same test script is the stack that OXT-Beyond's web Stack Player opens, in headless
Chromium driven by `tests/web-browser-test.mjs` (node and Playwright). A page has no
sockets, so there every connection is the browser's own WebSocket: the runner gives every
listener as a WebSocket one, the groups about sockets, TLS and the two examples do not run,
and a group of the page's own does (`page`: what a page is refused, a closed port, wrong
WebSocket answers, a certificate the browser does not trust). The player and the stack are
served from 127.0.0.1 by the runner. Chromium is told to accept the test broker's key, and
only that key, so `wss://` to the test broker works while a certificate from another
authority is still refused.

## The broker's own test, and the docs gate's

`tools/test-mqttbroker.py` holds the test broker to MQTT 3.1.1 with a small client of its
own and, where they are installed, with Mosquitto's `mosquitto_pub` and `mosquitto_sub`,
which nobody here wrote: what it accepts, what it must refuse, and that it records what it
saw. `tools/test-build-api-docs.py` breaks a copy of the library's doc blocks twelve ways
and checks that `tools/build-api-docs.py --check` catches each. Both run in
`tools/run-gates.sh` with no engine.

## What a green run proves, and what it does not

It proves that the library speaks MQTT 3.1.1 as these two brokers expect, through the
engine's real sockets and real TLS with certificates checked, and through a real browser's
WebSocket; that what it puts on the wire is read the same way by code that shares nothing
with it; that it comes back after each way of losing a connection that the listeners can
stage; and that the refusals refuse.

It does not prove:

- that a real Home Assistant shows the example's device (the test plays Home Assistant's
  part from its documentation), or that any board or cloud broker accepts it. Until a run
  reaches one: verified against local brokers; needs a live pass;
- anything about Android or iOS, HyperXTalk, or a browser other than Chromium: verified
  statically; needs an OXT pass;
- anything about an IDE: what has been seen in one is below, by itself;
- that a certificate from a public authority is accepted with no `caFile`: that needs a
  public broker, which no test here touches;
- that the demo looks right on a screen: its window is built and its buttons are clicked by
  script, out of sight (what has been looked at is below);
- that every wrong certificate is refused on every engine: see docs/engine-findings.md,
  finding 12, which the run reports as a NOTE on an engine that has the fault.

## Engines

Green on 2026-12-26:

- OXT-Beyond's standalone engines 0.2.10, 0.2.9 and 0.2.7-rc.6 on Linux x86-64, with
  Mosquitto 2.0.18, without a window and with one, also with `--explicit` and
  `--as-extension`. 0.2.7-rc.6 is the release the suite's lanes pin; it has the engine's
  TLS write hold (finding 6), as LiveCode Community 9.6.3 has, and HyperXTalk is taken to;
- the same three on Windows 11 x86-64, without a window. With one, all but two checks
  passed there, both about the words of an error (finding 13); the library's words were
  changed, and those groups passed when they ran again. The suite's lane then lost one
  connection on Windows with a window, the way finding 5 describes. mqttxt has opened its
  sockets a moment later since, and the test that stages it passes on the Windows engines
  0.2.7-rc.6 and 0.2.10 under Wine, where it failed before. What came last, the `busy` group
  and a broker that is slow to start TLS, passes on those two under Wine, with a window and
  without, and in the suite's lane on Windows Server 2025;
- LiveCode Community 9.6.3's 64-bit engine for Windows (build 15543) and OpenXTalk Lite
  9.7.1's, on Windows 11, by hand: with `--window`, with `--window --as-extension`, and
  without a window, 860 checks in the engine and 89 in Python each time. No Mosquitto was
  there. The first was taken from an older OpenXTalk Lite, which carries it: it is the
  `standalone-community.exe` in LiveCode's own installer, byte for byte;
- 0.2.10 and 0.2.7-rc.6 on macOS 15 (Apple silicon), in the suite's lane only, in each of
  its three ways. A Mac there is a slow and uneven computer: from `mqttConnect` to connected
  it is 54 to 334 ms with a broker on the same machine, where Linux and Windows take 51 to
  54;
- the web Stack Player of OXT-Beyond 0.2.10 in Playwright's headless Chromium.

`.github/workflows/native-mqttxt.yml` in the suite runs the desktop tests on Linux, Windows
and macOS, on 0.2.10 and 0.2.7-rc.6, three ways each: as they are, with `--explicit`, and
with `--window --as-extension`; and the page run on Linux.

## In an IDE

Seen once, on 2026-12-26, in OXT-Beyond 0.2.10's IDE on Linux x86-64, on a virtual screen
with a window manager, driven by a script and the screen's own mouse pointer:

- the member's `.lce` package installed by the command that the Extension Manager's **+**
  uses; the IDE then listed mqttxt as installed, and a new stack called it with nothing
  else set up;
- MQTT Desk opened from the suite's `start-here` stack, its boot self-check green, and
  every one of these clicked with the mouse, against the test broker: Connect, Plug the
  device in, Switch the lamp, the retained box, Publish, Pull its plug, Disconnect. The
  pictures of each step were looked at.

Owed: the same by hand, and on Windows, macOS, HyperXTalk and LiveCode Community 9
(verified statically; needs an OXT pass).
