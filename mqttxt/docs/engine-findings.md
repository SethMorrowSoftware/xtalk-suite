# What the engine does with MQTT's sockets

mqttxt talks MQTT over the engine's own sockets, and in a web page over the browser's
WebSocket. These are the engine behaviours its transport was built around. Each was
OBSERVED with a probe or a test on OXT-Beyond's Linux standalone engines run with `-ui`,
0.2.9 and 0.2.7-rc.6 (2026-12-25 and 26), against brokers on 127.0.0.1, unless it says
otherwise. mqttxt's tests pass on 0.2.10 too (2026-12-26); findings 12 and 14 are what
changed there. What is said of Windows was seen on Windows 11 with these three releases,
unless it says otherwise. The tests pass on the engines of LiveCode Community 9.6.3 and
OpenXTalk Lite 9.7.1 too (Windows 11, 2026-12-26); findings 6 and 12 say which faults they
showed there. The engine source cited is OXT-Beyond's
`engine/src/opensslsocket.cpp` and `engine/src/mcssl.cpp`. Findings 1 to 6 were first
recorded by mailxt, the suite's email library, on 0.2.8-dp.3; they are repeated here
because mqttxt's tests hold each of them again, and the library's comments cite them by
these numbers.

If a later engine changes one of these, the transport may be simplified;
`tools/run-engine-tests.py` is the run that says whether it still holds.

## 1. `open secure socket` is not used: open plain, then `secure socket ... for host`

`open secure socket to "127.0.0.1:port|id" with verification` has no host name to hold the
certificate to, and mailxt saw it fail with `eof` against a good certificate for an IP
address. A plain `open socket`, then `secure socket s with verification for host h`,
verifies the same certificate and checks the name. mqttxt always opens plain and then
secures with `for host`, with the host of the address.

A certificate for `localhost` does not cover `127.0.0.1`, and the tests refuse it. A
certificate made for an address is taken for that address when the address is its common
name as well as an IP entry of its subjectAltName (the tests' `ip.pem`, on both engines).
mailxt's record is that an IP entry alone did not satisfy the check on 0.2.8-dp.3; that
case has not been run here, and finding 12 says what a certificate with no common name
does on these engines.

## 2. Nothing is read before the TLS handshake has ended

mailxt found that with a `read ... with message` armed while a handshake completes, a
certificate for another host was accepted and the read delivered the server's data: the
failed check was taken for "nothing to read yet". OXT-Beyond's source now says so at the
place and closes it; LiveCode had the same hole, so HyperXTalk and LiveCode Community 9
are taken to have it. mqttxt does not depend on which engine it is: no read is armed on a
TLS socket until its first write has been reported done, and that write is what runs the
handshake. The tests connect to a broker whose certificate names another host and check
that not one byte of MQTT reached it.

## 3. A refused certificate can end the socket as a plain close

When the engine refuses a certificate it may close the socket first and say why a moment
later, as `socketError`. mqttxt waits 250 ms (`kMqttGraceMs`) after a close during the
handshake before it reports one, so that its error can name the certificate.

## 4. `the sslCertificates` is read once per socket, inside the first write

The store a socket trusts is loaded when its TLS context is made, and that happens inside
the first `write` on the secured socket, synchronously. So the `caFile` option sets
`the sslCertificates` to the file just around that one write and puts back what the app
had: the client trusts its own authority and no other connection of the app is touched.
The tests set the property to a path of the app's own before connecting and find it
unchanged afterwards, on both engines.

## 5. What is left to say about a closed socket ends the next one

The engine knows its sockets by the number the system gives each, and a system hands the
number of a closed socket straight to the next one. So what the engine had yet to say about
a socket when a script closed it reaches the socket that is opened next, when that happens
at once: the new one is told that it is open before it has connected, or that it has ended,
and is closed. On Linux and macOS it is what the engine's polling thread has found out
already. On Windows, in an app with a window, it is the window messages that tell the
engine about its sockets (`WM_USER` in `w32dcw32.cpp`): the ones still in the queue are not
taken out when a socket is closed.

OBSERVED, 2026-12-26: a probe opened a socket in the handler that had just closed another,
whose other side had hung up. The new socket was gone in 9 or 10 rounds of 10 on Linux, on
0.2.7-rc.6, 0.2.9 and 0.2.10, with a window and without ("Error 107 reading socket"), and
in 10 of 10 on the Windows engines 0.2.7-rc.6 and 0.2.10 with a window, run under Wine.
Without a window the Windows engines kept it every time. Not run on macOS.

mqttxt opens no socket in the handler that asks for one, because the same handler may have
closed one, of mqttxt's or of the app's. Its housekeeping timer opens it (`__mqttOpenSoon`),
when 50 ms have gone by (`kMqttSettleMs`) and the timer has come round twice, both counted
from when the socket was asked for and from when mqttxt last closed one. The clock alone
will not do: after a handler that took a while, the next timer message is due already, and
is sent before the engine looks at a socket. The one after it comes when the engine has had
its say. (A first version judged that by how late the timer came. On a slow or busy
computer it always comes late, and a socket was then opened up to a second after it was
asked for: seen in the suite's lane on macOS.) The tests make a client in the handler
that dropped another one whose broker had hung up, ten times over, with the app busy right
afterwards in every second round, and look in the log for a first socket that got through.

What mqttxt cannot see is a socket that something else in the app closed just before that
moment. For it, a try that fails before it has connected is made once more, without telling
the app. The other way round there is nothing to be done here: a socket that an app opens
itself, in the handler that closed one or called `mqttDrop`, can be cut like this. Open it
from a `send ... in 50 milliseconds` that is the last thing the handler does. (Sent earlier,
it may be due when the handler ends, and then it comes before the engine looks at a socket.)

## 6. Before OXT-Beyond 0.2.8, the first TLS write can be held back for good

On 0.2.7-rc.6 a write on a secured socket is not sent while the engine believes a read is
half done, and reading a TLS 1.3 broker's session tickets (which arrive right after the
handshake and carry nothing for the script) sets that state. The code is LiveCode's:
LiveCode Community 9.6.3 has it (seen on Windows, below), and HyperXTalk is taken to have
it; OXT-Beyond fixed it in 0.2.8.
mqttxt's first bytes (CONNECT, or the WebSocket request) are queued before the tickets can
arrive, which usually wins the race (on 127.0.0.1 mailxt saw the tickets win it in one run
in three). When the first write has not been reported done after a third of the `timeout`
option, the socket is dropped and the same try goes on with a new one, up to three sockets
a try. A broker that is slow at starting TLS looks just the same from a script, so after two
tries in a row that got no further, one stays with its first socket for all of its time. The
full run is green on 0.2.7-rc.6. (A socket that was given up this way stays open in such an
engine until the app quits: `close socket` waits for the write that never goes out. OBSERVED
on 0.2.7-rc.6 without a window, under Wine, 2026-12-26.)

**On Windows, without a user interface (`-ui`), it is every write after a quiet moment.**
There the engine tries each read as soon as the script asks for it, finds nothing yet, and
takes that for a read half done (`dskw32.cpp`, `Poll`). From then on nothing is sent on a
TLS connection until the broker has sent something. OBSERVED on 0.2.7-rc.6, on LiveCode
Community 9.6.3 and on OpenXTalk Lite 9.7.1, Windows 11, 2026-12-26: a message published on
a quiet connection stayed in the engine, and went out the moment another client's message
had come in. A script cannot reach that state, so
mqttxt cannot clear it. What is held back at quality of service 1 or 2 is not lost: the
ping is held back too, so mqttxt takes the line for dead, connects again and sends it. An
engine with its user interface, as every app with a window has it, asks Windows first
whether there is something to read, and does not do this; nor do Linux and macOS, nor
OXT-Beyond since 0.2.8. For a script that runs with `-ui` on Windows and wants `mqtts://`
or `wss://`, use one of those.

## 7. A folder in `the sslCertificates` is read from the wrong place

The engine means to take a folder of certificates there as well as a file. Its folder
loader (`load_ssl_ctx_certs_from_folder` in `mcssl.cpp`) lists the CURRENT folder instead of
the one named, and the connection fails with "Error loading CA file and/or directory".
Seen in a probe on 2026-12-25, and read in the source. So `caFile` is a file, and mqttxt
refuses a folder before it connects.

## 8. Bytes are walked with a position, never cut from the front

Deleting what was handled from the front of a buffer copies the rest each time. For a
burst of small packets that was about seventy times slower in the probes than joining what
arrived into one local and walking it with a position. The incoming buffer, the WebSocket
frames and the outgoing queue are all read that way.

## 9. WebSocket masking costs about half a second a megabyte

A WebSocket client must XOR every byte it sends with a mask (RFC 6455, 5.3). In script
that is about half a second for each megabyte on the machine the probes ran on. A status
message never notices; a large file over `ws://` does, and plain `mqtt://` has no such
cost. In a web page the browser does the masking.

## 10. The engine keeps ONE text about TLS errors for all its sockets

`opensslsocket.cpp` keeps the last certificate error in one process-wide buffer. Its
verify callback writes there even for a connection made without verification, and the text
is handed to whichever secured socket fails next. So a text about a certificate can arrive
on a socket whose certificate was fine, or that does not verify at all. Seen: a client with
`verify` false, then a TLS connection to a port that does not speak TLS, which was told
about the first client's certificate.

mqttxt therefore believes such a text only for a client that verifies, and only at a
second look: reading the text empties it, so the connection is made once more, at once,
and what that try says is this broker's own answer. For a client with `verify` false the
error says that the engine gives no reason. The text has several lines; mqttxt hands over
one. A certificate for another host arrives as "application verification failure".

More than the text is shared. REPORTED by the work on OXT-Beyond's own sockets
(2026-12-26), not seen in a run here: on engines up to 0.2.9, a server that refuses a TLS
connection, or hangs up without TLS's goodbye, can end ANOTHER TLS connection of the app
with that error, one that was well. mqttxt takes the end of a connection that was up as a
lost line whatever the text says: it connects again, subscribes again and sends what was
not acknowledged. The tests hold a client beside two connections that fail in those ways
and check that its messages still arrive; on Linux neither engine dropped it.

## 11. A socket's open message is sent when its connect has ENDED, well or badly

For a port nothing listens on, the engine still sends the message of `open socket ... with
message`. `peerAddress(socket)` is empty in that handler; then comes `socketError` with
"Error 111 reading socket" (the number is the system's "connection refused"), or a plain
`socketClosed` if something had been written. About one time in four the engine has let go
of the socket before the handler runs: it is not in `the openSockets` any more,
`peerAddress` answers "not an open socket", which is a text and not an address, and a
write is refused with "socket is not open". So mqttxt's open handler looks for the socket
in `the openSockets` first and asks for the peer's address second. When either says no, it
reports "nothing accepted the connection there", so a closed port does not read as a
broker that hung up. For a connected socket the answer is the other side's address with no
port, such as `127.0.0.1`.

`peerAddress` is a function of the desktop engines. READ IN THE ENGINE'S SOURCE
(`exec-network.cpp`), not seen in a run here: on Android and iOS it answers empty whoever
is at the other end, and LiveCode 9.6.3's Android engine stops the app. mqttxt does not
ask there: the first write finds out. On Windows, by the report of the work on OXT-Beyond's
own sockets, a refused connection sends no open message at all, only `socketError`, about
two seconds later.

## 12. Up to OXT-Beyond 0.2.9, a trusted certificate with no common name passes for any host

With verification on, the engine compares the names in a certificate with the host. On
0.2.9 and 0.2.7-rc.6 a certificate signed by a trusted authority whose subjectAltName
names ONLY another host, and which has no common name, is ACCEPTED: the tests' `nocn.pem`
(for `other.example.test`, reached as `localhost`) connects on both. A certificate for
another host that does have a common name is refused, as finding 2's test shows.
OXT-Beyond 0.2.10 refuses it (its pull request 817; OBSERVED, 2026-12-26, on Linux and
Windows), and mqttxt's lane holds that release to it (`--strict-names`). LiveCode Community
9.6.3 accepts it, and so does OpenXTalk Lite 9.7.1 (OBSERVED, 2026-12-26, on Windows 11).
HyperXTalk has not been run; its socket code has the same origin, so it is taken to have
the fault (INFERRED).

**mqttxt cannot close this.** Script never sees the broker's certificate, so the library
cannot check a name the engine did not. Public authorities now issue certificates with no
common name, so on such an engine a certificate for any site from an authority the client
trusts can pass for your broker. What narrows it: give `caFile` an authority of your own
that signs nothing but your broker, and then nobody else holds a certificate the client
trusts at all. What closes it is an engine with the fix. The test for it passes either
way and says which it saw (`# ENGINE: ... was TAKEN`), and the runner repeats it as a
NOTE, so that a green run on such an engine does not read as "every wrong certificate is
refused".

## 13. Smaller facts the library relies on

- The engine knows a socket by its NAME (`host:port|id`). Two copies of a library that
  number their sockets alike (one in use, one carried inside a stack's script) would open
  two sockets of one name. Each copy of mqttxt makes up six hexadecimal digits once and
  names its sockets `host:port|mqttxt<digits>-<n>`; a socket of another copy is not "ours"
  and its message is passed on.
- Closing a socket that still has unread data from the other side resets the connection,
  and the other side then throws away what it had not yet read. A DISCONNECT written just
  before such a close never reached the broker, which published the client's will. So the
  goodbye lingers: the socket is not closed when DISCONNECT has been written. A broker
  hangs up when it has read one, and the client waits for that, or for two seconds
  (`kMqttCloseMs`).
- `write ... with message` hands the bytes to the engine and returns; for a large message
  the engine then writes them as the other side takes them, and sends the message at the
  end. `close socket` meanwhile finishes the writing first, but quitting does not: eight
  megabytes for a broker that was slow to read were lost when the app quit after the
  client had said it was disconnected. So a client that is leaving says goodbye when the
  write of its last message has been reported, and `mqttWaitForDelivery` waits for the
  same. Windows takes a write of any size at once: there the engine reported eight
  megabytes as written after a millisecond, for a broker that was not reading, and when
  the connection was cut afterwards the rest of the message was gone without a word
  (OBSERVED on 0.2.9, Windows Server 2025, 2026-12-26).
- `write ... to socket` with no `with message` waits until the bytes are written. When the
  other side hangs up in that time, the engine says so in `the result` ("socket closed") and
  sends no `socketClosed`, neither then nor later (OBSERVED on 0.2.10 and 0.2.7-rc.6, Linux,
  2026-12-26; the reason is READ IN THE ENGINE'S SOURCE: `MCSocket::doclose` in
  `opensslsocket.cpp` sends the message only for a socket that no script waits for). mqttxt
  always writes with a message. A script of your own that waits for its writes has to look
  at the result of each.
- `codepointOffset(needle, text, skip)` answers with a position counted from the start of
  the text, where `offset` with a skip answers from the skip. mqttxt gives no skip and cuts
  the text instead.
- `empty & data` is not strictly binary data any more; data put `after` a variable is.
  Buffers are built with `put ... after`, and data a caller hands over is made binary by
  one function (`__mqttBytes`) before it is used.
- Array keys fold case, so two topic filters that differ only in case would be one
  element. Subscriptions are kept under the hexadecimal of the filter's UTF-8.
- Two texts that both read as numbers are compared as numbers ("007" is "7"). Topic levels
  are compared with a letter put before each.
- `textDecode(x, "UTF-8")` does not refuse bytes that are not UTF-8. A payload is handed
  over as text only when the text encodes back to the same bytes; otherwise as bytes.
- `base64Encode` breaks its result into lines; what goes into a header has the breaks
  taken out.
- A script that does not compile, run with `-ui`, leaves the engine idle with no message.
  The test runner compiles the library, the tests and the examples first.
- On 0.2.7-rc.6, deleting the stack that is `the defaultStack` and going on crashed the
  engine. The tests set the defaultStack back before they delete a stack they made.
- A single-line `if ... then ...` followed by an `else` line does not compile as it reads;
  the suite's static gate refuses it.
- The engine's text for a socket that failed carries the system's error number ("Error 111
  reading socket"), and mqttxt adds what that number means: for the number itself, never
  for a part of one. READ IN THE ENGINE'S SOURCE (`opensslsocket.cpp`, `w32dcw32.cpp` and
  `dskw32.cpp` of OXT-Beyond), not seen in a run: a Windows engine reports a write that
  failed as "Error n on socket" with the C library's number, not Winsock's, so the number
  there is often 0; and a Windows engine run with `-ui` reports a refused connection as
  "select error", with no number at all.
- A connection that the other side ends is a `socketClosed` on Linux, and on Windows
  without a window. With one, a Windows engine is told by Windows itself, and passes on
  what it says: often `socketError` with "Error 10053 on socket", the number of a
  connection that was cut, and now and then a close, as the moment has it (OBSERVED on all
  three releases, 2026-12-26). Where that happens before the broker's first answer, it is
  mostly the wrong port, so mqttxt says of a cut line what it says of a closed one, with
  the number added.

## 14. On Windows, without a window, an engine before 0.2.10 can stop for ever at a socket's time limit

The engine gives every read and every write the `socketTimeoutInterval` of the moment it
was asked for (10 seconds, unless a script set it), and sends `socketTimeout` each time it
has waited that long. An MQTT client always has a read waiting, and a broker with nothing
to say is no fault, so on a quiet connection the limit fell every ten seconds.

Without a user interface (`-ui`), a Windows engine can stop there for good. READ IN THE
ENGINE'S SOURCE: the wait it does then (`MCUIDC::wait` in `uidc.cpp`) reads the clock only
after it has had something to wait for; the clock counts whole milliseconds; and in the
very millisecond of the limit there is nothing to wait for and nothing to report yet, so
it goes round in that one instant for ever, and no timer and no time limit of the script's
own ends it. OBSERVED on 0.2.7-rc.6 and 0.2.9, Windows 11, 2026-12-26: a processor core at
full load, and the run never came back. OXT-Beyond 0.2.10 reads the clock each time round
(its pull request 794, which counts such a hang about two times in three for a server that
does not answer), and the same test ends there. An engine with its user interface has
another loop, which always did (the test ends on 0.2.9 with a window), and the clocks of
Linux and macOS are finer than a millisecond. HyperXTalk and LiveCode Community 9 are
taken to have it (INFERRED: the code is LiveCode's).

mqttxt asks for each of its reads and writes with a `socketTimeoutInterval` of 24 days,
and puts the property back at once. So the limit does not come, its sockets send no
`socketTimeout`, and the property is what the app made it. The tests hold a quiet
connection to that with the property at 300 ms. A socket of the app's own can still stop
such an engine.

## 15. Under Wine, timers stand still while TLS starts

A connection that is secured waits for the other side's part of the handshake. When a Windows
engine runs under Wine, in an app with a window, the app's own timers come later and later in
that time, by up to as long as the wait has lasted, and so does everything else that is a
pending message: what the engine has to say about the connection can come twice as late as
the other side's answer.

OBSERVED on 0.2.7-rc.6 and 0.2.10 under Wine 9.0, 2026-12-26, with a broker that waited a
second before it started TLS: a timer of 10 ms stood still for 80, 239, 697 and 984 ms in a
row, and the first write was reported after 2.0 seconds. With a broker that starts at once it
is 5 to 11 ms, so nothing is seen of it on a good line. Engines without a window, and Linux
ones, keep their time.

**A Windows computer does not do this.** In the suite's lane (Windows Server 2025, the same
day, the same engines with a window, a broker as slow), the tests' own timer never had to
wait for more than 33 ms. The tests print that ("the longest this stack's own timer had to
wait").

READ IN THE ENGINE'S SOURCE: while it waits, the engine asks to be told when the socket can
be written to (`MCSocket::sslconnect` in `opensslsocket.cpp`), which it always can. The
answer is a window message, and handling it (`WM_USER` in `w32dcw32.cpp`) asks again, more
than once each time. INFERRED: under Wine each of these is answered at once, so the messages
multiply for as long as the wait lasts, and are all handled before a timer is looked at. What
Windows does otherwise has not been looked into.

mqttxt keeps it from doing harm: a time limit that runs out while its own timer was kept
waiting starts again, once (`__mqttMoreTime`).

## A busy app

Not a fault, but what every library over sockets has to live with. While a handler of the
app's runs, the engine looks at no socket. What the other side said in that time is still to
be read when the handler ends, and a timer that is overdue comes before it. So a time limit
that ran out meanwhile says nothing about the broker. mqttxt's timer knows how late it came
(`kMqttBusyMs`), and gives such a limit once more: to a try at connecting, to a ping's answer,
to the wait of `mqttDisconnect`, and to a goodbye. The time of a try is counted from its first
socket, not from `mqttConnect`, for the same reason: a stack that connects in `openStack` is
often busy for a while after it.

An app can also cancel the library's timer. Going through `the pendingMessages` and
cancelling each one is a common way to stop one's own timers, and it stops everybody's.
mqttxt looks whether its message is still to come when something arrives, when something is
to be sent, and when it has called a handler of the app's, and starts again. In a web page
nothing arrives without the timer, so there it is only the last two. What a cancelled
message of the engine's own carried is lost, and the keep-alive finds that out.

## In a web page

OBSERVED in the web Stack Player of OXT-Beyond 0.2.9 (engine "9.7.1-BeyondEngine HTML5")
in headless Chromium, 2026-12-26.

- The web engine has no sockets. `do ... as "javascript"` runs a script in the page and
  hands back its value in `the result`, and that is the whole bridge: mqttxt installs a
  small helper in the page (`window.oxtMqttWeb`) that opens the browser's own WebSocket,
  keeps what arrives, and is asked for it every 40 ms from the housekeeping timer. Bytes
  cross the bridge as base64.
- `wait ... with messages` lets the browser's events and pending messages through, so the
  waiting commands work in a page.
- A page is told almost nothing about a WebSocket that failed. A closed port, a broker
  that is not a WebSocket server, a wrong path and a certificate the browser does not trust
  all arrive as one close with no reason (Chromium writes the reason to its console, which
  a page cannot read). mqttxt's error for it lists the three things to check.
- The browser checks the certificate, with its own roots and its own rules. `caFile` and
  `verify` can change nothing there and are refused in a page. A page served over https
  may open only `wss://`.
- The browser sets the request's headers; a user name and a password travel in MQTT's
  CONNECT as everywhere else, never in the address the browser is given.
- The Stack Player opens a `.zip` that holds exactly one stack file, and a script-only
  stack beside it under another extension loads with `start using stack`. That is how the
  tests bring the library and themselves into the page.
