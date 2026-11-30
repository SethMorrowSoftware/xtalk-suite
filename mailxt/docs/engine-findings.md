# What the engine does with mail's sockets

mailxt talks SMTP and IMAP over the engine's own sockets. These are the
engine behaviours its transport was built around, each OBSERVED with a
probe on OXT-Beyond 0.2.8-dp.3's Linux standalone engine run with `-ui`
(2026-11-30), against local Python servers, unless it says otherwise.
The engine source cited is OXT-Beyond's `engine/src/opensslsocket.cpp`.

If a later engine changes one of these, the transport may be simplified;
`tools/run-engine-tests.py` is the run that says whether it still holds.

## 1. A blocking read with a condition never times out under -ui

`read from socket s until crlf` waits forever for a server that says
nothing, whatever `the socketTimeoutInterval` is, and no `send ... in`
message is delivered while it waits. A library that reads this way hangs
its app on a silent server. mailxt never blocks on a condition (it reads with messages, finding 8).

## 2. A message read on a TLS socket never starts the handshake

`read from socket s ... with message` on a socket opened with
`open secure socket`, or secured with `secure socket`, never delivers:
the engine waits for the socket to become readable before it reads, and a
TLS server says nothing until the client has sent its ClientHello, which
only a read or write from the engine's side produces.

## 3. With a message read pending, a certificate for the wrong host is accepted

This one is a security bug in the engine, reported to its maintainer with
this record. When a `read ... with message` is armed on a socket while its
handshake completes, a failure of the host-name check
(`post_connection_check`) is dropped: `readsome` reports an error only
`if (!doread && ...)`, and `doread` is true while a message read is
pending. A certificate that chains to a trusted root but names another
host is then accepted, and the read delivers the server's data. A chain
that does not verify (an untrusted root) is still refused, through
`socketError`. Seen in a probe: a server whose certificate names
`127.0.0.1`, reached as `localhost`, delivered its greeting.

mailxt never arms a message read on a TLS socket before its handshake has
ended: it ends the handshake with a write first (finding 8), so the
check's failure reaches it, and its tests refuse the wrong-name server
over implicit TLS and over STARTTLS.

## 4. `open secure socket` refused a good certificate for an IP address

`open secure socket to "127.0.0.1:port|id" with verification` failed
with `eof` against a certificate whose subject and IP SAN were both
127.0.0.1 and whose root was in `the sslCertificates`. A plain
`open socket`, then `secure socket s with verification for host h`,
verified the same certificate and checked the name. The name check
matches DNS names and the common name; an IP SAN alone does not satisfy
it. mailxt always opens plain and then secures with `for host`.

## 5. A blocking read `until empty` polls, at a price

`read from socket s until empty` returns at once with whatever has
arrived, or empty, and on a TLS socket it drives the handshake and
reports a failed host-name check. mailxt's first transport polled with it.
It no longer does: each poll that finds nothing sets the hold of finding
8 on engines before OXT-Beyond 0.2.8, and the next write never goes out.

A failed check ends a connection as a plain end of stream, and the
reason arrives a moment later as `socketError` ("-Error with certificate
at depth: 0 ..."). mailxt waits up to 200 ms after a close for that
message, so its error can say why.

## 6. `the sslCertificates` is read per socket

The store is loaded when a socket's TLS context is made, so setting the
property affects the next socket secured, not one already secured.
Setting it REPLACES the default store: a test that sets it empty to see an
untrusted server refused must set it back, or every later TLS connection
fails.

## 7. A closed socket's poll result can reach the next socket

The engine polls sockets on a thread of its own (`MCSocketsPoll`), which
hands what `select()` said to the main thread to handle. When a socket is
closed and the next one opened at once, the new socket can be given the
old one's descriptor number, and the stale answer reaches it before it
has connected: as `select error` (the exception set) or as
`Error 107 reading socket` (a read on a socket not yet connected). It
showed every time a connection that a server had just refused was
followed straight away by a new one.

mailxt lets pending socket messages run right after it closes a socket
(`wait 0 milliseconds with messages` in `__mailDrop`), and connects a
second time when the first try fails before it has connected. The tests
refuse four connections in a row and then send.

## 8. Before OXT-Beyond 0.2.8, a TLS write can be held back for good

OBSERVED on OXT-Beyond 0.2.7-rc.6 (Linux, 2026-11-30); the code is
LiveCode's, so HyperXTalk and LiveCode Community 9 have it too. On a
secured socket, `MCSocket::read` sets `SSTATE_RETRYREAD` whenever
`SSL_read` finds no complete record, and `MCSocket::write` sends nothing
while that flag is set. Only a read that returns data clears it. So a
write that follows a read which found nothing waits until the server
sends something, and a server waiting for that write sends nothing.
OXT-Beyond fixed it in 0.2.8 (issue 461, `tools/ci/tls_write_check.py`
there).

Two things set the flag. A poll that finds nothing (finding 5), and the
engine's own socket thread reading a TLS 1.3 server's session tickets,
which arrive just after the handshake and carry no data for the script.
mailxt's transport is built so neither can bite:

- it never polls: reads are message reads, armed only once the handshake
  is over, so a read happens only when the socket has something;
- the handshake is driven by a write. When the server speaks first
  (implicit TLS), an empty write ends it and the server's greeting, which
  follows its tickets, clears the flag. When the client speaks first
  (after STARTTLS, and the HTTPS token call), the client's own first
  command is the write that drives the handshake, so it is queued before
  the tickets can arrive;
- on 127.0.0.1 the tickets can still win that race now and then (seen in
  one run in three before the next point). A small write after a
  handshake that has not gone out in five seconds is that hold, so the
  connection is dropped and the whole open is tried again, up to three
  times. Over a real network the server's tickets take a round trip, so
  the race is rarely close.

With these, the full test run passed four times in four on 0.2.7-rc.6.

## 9. Smaller facts the library relies on

- A socket name may end in `|id`, so two connections to one server are
  two sockets.
- `textDecode(x, "UTF-8")` does not throw on bytes that are not UTF-8: it
  stops at the first bad byte and returns what came before. mailxt checks
  that the text encodes back to the same bytes before it trusts it, and
  reads mislabelled text as Windows-1252.
- `textDecode` and `textEncode` know only the HOST's own 8-bit charset:
  "ISO-8859-1" on Linux, "CP1252" on Windows, "MacRoman" on macOS. Any other
  of the three fails ("could not decode data", error 834): libfoundation's
  `MCStringDecode` compiles each in only for its platform. Seen on CI on
  2026-11-30, when OXT-Beyond 0.2.7-rc.6 on Windows threw on "ISO-8859-1".
  mailxt asks once whether the engine takes "ISO-8859-1" and otherwise maps
  byte N to code point N in script (the same result, checked over all 256
  bytes on Linux against the engine's own; about 1 s per 4 MB), and maps
  Windows-1252's 0x80 to 0x9F itself everywhere.
- Where it is known, "ISO-8859-1" round-trips bytes and text one for one.
- `charToNum` and `numToChar`, and text joined from `numToByte`, go through the
  NATIVE charset, so on Windows 0x80 to 0x9F are CP1252's characters, not
  code points 128 to 159. Byte text is read with `codepointToNum`, written with
  `numToCodepoint`, and text made from bytes is turned back with "Native".
- On Windows (OXT-Beyond 0.2.7-rc.6, CI 2026-11-30) `textEncode(x, "UTF-16BE")`
  wrote 00 00 for U+00FC, while decoding UTF-16BE was right. mailxt encodes
  UTF-16LE and swaps each pair itself.
- Text built with `numToByte` and `&` is no longer strictly binary.
  `mailAttachData` therefore treats data for a non-text type as one byte
  per character.
- A script that does not compile, run with `-ui`, leaves the engine idle
  with no message; the test runner compiles both files first.
- `is` and `ok` cannot be handler names; a single-line `if` followed by an
  `else` line does not compile as it reads.
