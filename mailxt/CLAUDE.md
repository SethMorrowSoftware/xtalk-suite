# CLAUDE.md

Guidance for Claude Code in the mailxt member of the xtalk-suite monorepo (`mailxt/`). Where
anything disagrees, the code and this file win.

## What this is

**mailxt** is email for OXT and the xTalk family, in one pure-LiveCodeScript library,
`src/mailxt.livecodescript` (public `mail*`): compose (MIME), send (SMTP), read (IMAP),
take apart (`mailParse`), and sign in to Gmail and Microsoft 365 (OAuth2 with PKCE, loopback
redirect). No extension, no native code, nothing built per platform.
`examples/send-invoices.livecodescript` emails each customer their invoice PDF, dry run
first.

It was asked for "over curlxt and Beyond's MIME and OAuth2 libraries". It uses neither,
on purpose (2026-11-30): curlxt's libcurl has IMAP compiled out and no XOAUTH2 option, and
changing that means an ABI bump and a rebuild of every committed curlxt library and of
OXT-Beyond. Beyond's oauth2 library signs in inside a browser widget, which Google refuses,
and has no PKCE; its MIME composer Q-encodes with quoted-printable rules and writes no
Message-ID. The engine's sockets exist unchanged in OXT-Beyond, HyperXTalk and LiveCode
Community 9, so one file serves all three. Beyond's mime library is still asked for a MIME
type `mailTypeOfFile` does not know, when it is there.

## The rules

1. **No real mail in a test, ever.** Test servers listen on 127.0.0.1 and accept only
   `@example.test`; the runner checks nothing recorded went anywhere else. A live-provider
   pass sends only to the tester's own mailbox.
2. **Every wait has a deadline and keeps the app running.** No blocking read with a
   condition (it never times out, docs/engine-findings.md finding 1): reads are
   `read ... with message`, writes `write ... with message`, and every wait is
   `wait until ... with messages` against the account's timeout.
3. **TLS: open plain, `secure socket ... with verification for host`, then drive the
   handshake with a WRITE before anything is read** (findings 2, 3, 4, 8). A message read
   armed during a handshake hides a failed name check; a read that finds nothing makes
   engines before OXT-Beyond 0.2.8 hold the next write for good. Client-first protocols
   (after STARTTLS, HTTPS) let their first command drive it; server-first ones write empty.
   The open is retried when the hold still shows (`sMailHeld`).
4. **Secrets stay secret.** Never log a password, token or AUTH line (the log writes
   `[sign-in hidden]`); never send one over a connection that is not encrypted unless the
   account says `allowInsecureAuth`; refuse bytes that arrive between STARTTLS's go-ahead
   and TLS (command injection).
5. **Nothing from the caller reaches the wire raw.** Addresses, header values, folder names,
   search text and host names are checked: a CR or LF is refused, not stripped.
6. **The engine's socket messages are shared.** `socketClosed`, `socketError` and
   `socketTimeout` dispatch to `mailSocketClosed` and friends, which answer whether the
   socket was mailxt's; anything else is passed on (the suite's root CLAUDE.md, "Engine
   socket names").
7. **Done means:** `bash tools/run-gates.sh` passes, and `tools/run-engine-tests.py` passes
   on an engine (also with `--explicit`). New behaviour gets a test, a fix the test that
   would have caught it. The API reference is generated: edit the doc blocks, then run
   `tools/build-api-docs.py`.

## Gotchas (each cost a run)

- `is among the items of ",;"` does not find a comma: the items of that text are empty
  and ";". Compare characters with `is`. The itemDelimiter is per handler, and a handler
  that set it to tab or "@" still has it when it later splits on commas.
- A single-line `if ... then ...` followed by an `else` line does not compile as it reads.
- `textDecode(x, "UTF-8")` stops at the first bad byte instead of throwing; check that the
  text encodes back to the bytes (`__mailValidUtf8`). It knows only the host's 8-bit
  charset: "ISO-8859-1" throws on Windows and macOS, so go through `__mailByteText` and
  `__mailLatin1Bytes`, never textDecode with that name.
- In byte text (one char per byte), use `codepointToNum` and `numToCodepoint`, never
  `charToNum` and `numToChar`: those go through the NATIVE charset, CP1252 on Windows,
  where 0x80-0x9F are not the same characters (QP turned the euro sign into the wrong
  bytes there, CI 2026-11-30).
- Text made from bytes with `numToByte` and `&` went through the native charset too:
  `textEncode(x, "Native")` gives the bytes back on every platform; Latin-1 does not.
- `textEncode(x, "UTF-16BE")` loses characters on Windows (0.2.7); `__mailUtf16Be`
  swaps UTF-16LE itself.
- Text built with `numToByte` and `&` is no longer strictly binary.
- Decode a header once: running `mailDecodeHeader` over text it already decoded must leave it
  alone (non-ASCII text is checked before it is re-read as bytes).
- `is` and `ok` cannot be handler names in the test script.
- After closing a socket, let pending socket messages run before opening the next
  (finding 7); `__mailDrop` does.

## Status

Verified on OXT-Beyond's standalone engine with `-ui` (0.2.8-dp.3 and 0.2.7-rc.6, Linux
x86-64, 2026-11-30) against local servers; Python's email package re-read every message
sent. No real provider, IDE, other desktop platform, mobile, HyperXTalk or LiveCode
Community has run it: verified statically; needs an OXT pass and a live-provider pass. Open
work is in the suite's `docs/WORK-PLAN.md`.
