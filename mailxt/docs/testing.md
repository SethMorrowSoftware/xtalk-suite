# Testing mailxt

## The engine run

```sh
python3 tools/run-engine-tests.py <path to standalone-community> [--explicit]
```

`tools/run-engine-tests.py` starts the servers of `tools/mailservers.py` on 127.0.0.1, then
runs `tests/engine-tests.livecodescript` in the engine with `-ui` (no window, no display).
First it compiles the library, the tests and the example in that engine, because a script
that does not compile leaves a `-ui` engine idle with no message.

The servers:

| Server | What it is for |
|---|---|
| SMTP, implicit TLS | PLAIN, LOGIN, XOAUTH2 (with Google's 334 error dance), SIZE, a refused recipient |
| SMTP, STARTTLS | the upgrade, and a certificate check after it |
| SMTP, LOGIN only | the fallback mechanism |
| SMTP, no STARTTLS | a server that cannot encrypt must be refused |
| SMTP, injecting | bytes sent after the go-ahead and before TLS must be refused |
| SMTP, silent | a server that never greets must time out, not hang |
| SMTP, plain | a password over an unencrypted connection must be refused |
| IMAP, TLS and STARTTLS | a seeded mailbox: Python-built UTF-8 mail with a PDF, a hand-written Windows-1252 and Latin-1 message, folders with non-ASCII names, SASL-IR, UIDPLUS, MOVE, LOGINDISABLED |
| OAuth2 sign-in page | redirects to the engine's loopback listener with a code and the state, or with access_denied |
| Token endpoint, HTTPS | checks PKCE (S256) and the redirect, answers in chunks, refreshes, refuses a revoked token |

A thread plays the person's browser: the test hands it the sign-in address through a file,
and it follows the redirect back to the engine.

**Two verdicts.** The engine's own checks, and Python's: every message the SMTP servers
recorded is read again with Python's `email` package (headers, bodies, attachment bytes,
line lengths, CRLF, Bcc absent from the message and present in the envelope). A bug that
mailxt's parser shares with its composer cannot hide from the second reading.

**Green** means the engine exited 0, printed a SUMMARY line with no failure and at least the
floor of checks (`FLOOR` in the runner), and every Python check passed.

**No real mail.** The servers listen on 127.0.0.1 only, accept recipients only at
`@example.test` (a name that belongs to nobody) and deliver nowhere; the runner checks that
nothing recorded was addressed anywhere else.

## The servers' own test

`tools/test-mailservers.py` drives the servers with Python's `smtplib` and `imaplib`, which
owe nothing to mailxt: what they accept, and what they must refuse. It runs in
`tools/run-gates.sh` with no engine.

## What a green run proves, and what it does not

It proves the library speaks SMTP, IMAP and OAuth2 as these servers expect, through the
engine's real sockets and real TLS, with certificates checked; that what it composes is
read the same way by Python; and that the refusals refuse.

It does not prove that Gmail, Microsoft 365 or any real server accepts it: they are not
these servers. Until a run reaches one, the label is "verified against local servers; needs
a live-provider pass". A live pass needs a test mailbox of your own and sends mail only to
it.

## Engines

Green on 2026-11-30, Linux x86-64: OXT-Beyond 0.2.8-dp.3 (also with `--explicit`) and
0.2.7-rc.6, the release the suite's lanes pin. 0.2.7 has the engine's TLS write hold
(docs/engine-findings.md, finding 8), which LiveCode 9, HyperXTalk and LiveCode Community
share; the transport is built so it does not bite, and four runs in a row passed there.
`.github/workflows/native-mailxt.yml` in the suite runs the same on Linux, Windows and macOS.
