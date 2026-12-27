# mailxt

**Email for OpenXTalk / the xTalk family: compose, send over SMTP, read over IMAP, and sign
in to Gmail and Microsoft 365 with OAuth2.**

mailxt is one script library, pure LiveCodeScript. It builds standard messages (plain text,
HTML or both, attachments, inline pictures, any language), sends them over SMTP, reads a
mailbox over IMAP, takes received messages apart, and signs in to Gmail and Microsoft 365
with OAuth2, which both now prefer to passwords. It uses the engine's own sockets, so it
needs no extension and nothing native beside it, and the same file works in OXT-Beyond,
HyperXTalk and LiveCode Community 9.

```
src/mailxt.livecodescript    the library (public mail*)
examples/send-invoices.livecodescript   email each customer their invoice PDF
```

## What it can do

- **Compose** (`mailCompose`): From, To, Cc, Bcc, Reply-To, subject, text, HTML, files and
  inline pictures, extra headers. Non-ASCII text is encoded for you (subject, names, file
  names, bodies); the result is 7-bit, lines end CRLF and none passes 78 characters. Bcc is
  never written into the message. A line break smuggled into an address or header is refused.
- **Send** (`mailSend`, or `mailSmtpOpen` / `mailSmtpSend` / `mailSmtpClose` for a batch on
  one connection): implicit TLS (port 465), STARTTLS (587) or plain; AUTH PLAIN, LOGIN and
  XOAUTH2. One refused recipient stops the whole send, so nobody gets half a batch.
- **Read** (`mailImapOpen`, `mailImapFolders`, `mailImapSelect`, `mailImapSearch`,
  `mailImapList`, `mailImapFetch`, `mailImapSetFlags`, `mailImapMove`, `mailImapCommand`):
  folders with non-ASCII names, search, a list of headers, whole messages byte-exact, flags,
  moving.
- **Take a message apart** (`mailParse`): text, HTML and every attachment with its name,
  type, bytes and content id; Q and B encoded words, RFC 2231 names, quoted-printable,
  base64, UTF-8, Latin-1 and Windows-1252, including mail that says it is UTF-8 and is not.
- **Sign in** (`mailOAuthSignIn`, `mailOAuthRefresh`): the OAuth2 authorization-code flow
  with PKCE, in the person's own browser, answered on a loopback port, as Google and
  Microsoft require for installed apps. `mailProvider` knows Gmail, Microsoft 365, iCloud,
  Yahoo and Fastmail.
- **Safe by default.** Certificates are checked, against the host name. A password or token
  is never sent over a connection that is not encrypted. Bytes a server sends between
  "go ahead" and TLS (a known way to inject commands) are refused. Passwords and tokens never
  reach the protocol log. No wait has no end: a silent server costs one timeout.

What it does not do: POP3, S/MIME or PGP, DKIM signing (your provider signs), or run in a web
page (a browser gives a page no sockets).

## Quick taste

```livecodescript
local tAccount, tMessage
put mailAccount("gmail", "smtp", "shop@example.com", tAppPassword) into tAccount
put "Shop <shop@example.com>" into tMessage["from"]
put "Ada Lovelace <ada@example.com>" into tMessage["to"]
put "Your invoice 1042" into tMessage["subject"]
put "Hello Ada," & return & "your invoice is attached." into tMessage["text"]
mailAttachFile tMessage, specialFolderPath("documents") & "/invoice-1042.pdf"
mailSend tAccount, tMessage
if the result is not empty then answer the result
```

[docs/getting-started.md](docs/getting-started.md) carries on from there: an app password or
OAuth2, Microsoft 365, reading a mailbox, and what each error means.

## The example: send-invoices

`examples/send-invoices.livecodescript` emails each customer their invoice PDF from a list,
over one connection. It starts in **dry-run** mode: it builds every message and writes it to
an `.eml` file beside the invoices, and sends nothing, so you can open each one in your mail
program first. Only when you set `kDryRun` to false does it connect.

## Status

Joined the suite on 2026-11-30. What has run, and where:

- **On an engine**, 2026-11-30: `tools/run-engine-tests.py` ran the library in OXT-Beyond's
  standalone engine with `-ui` (0.2.8-dp.3 and 0.2.7-rc.6, Linux x86-64) against local
  SMTP, IMAP, OAuth2 and HTTPS servers written in Python: every SMTP mode and mechanism,
  every IMAP call, the sign-in end to end, and the refusals (untrusted and wrong-name
  certificates, injected bytes, a silent server, a closed port, bad input). Python's own
  email package then reads every message the library sent. Also with `explicitVariables`.
- **As people install it**, on 2026-12-27: OXT-Beyond 0.2.10's IDE on Windows, macOS and
  Linux (x86_64 and ARM) installed the package from the suite's extensions site
  (`v2026.12.26.7`), and it loaded, answered one call and was there again after a restart
  (the suite's run 52034978284, repeated after every release).
- **Not yet:** no run has reached Gmail, Microsoft 365 or any real server; no mail has been
  sent or read in an IDE, it has not run on Android or iOS, or in HyperXTalk or LiveCode
  Community: verified statically; needs an OXT pass (and a live-provider pass).

## Building and testing

There is nothing to build. To test, with an OXT-Beyond engine:

```sh
python3 tools/run-engine-tests.py <path to standalone-community> [--explicit]
bash tools/run-gates.sh
```

The servers listen on 127.0.0.1 only and accept mail only for `@example.test`; no test can
send mail to anyone. [docs/testing.md](docs/testing.md) has the details.

## Documentation

- [docs/getting-started.md](docs/getting-started.md) - accounts, sending, reading, signing
  in, errors.
- [docs/api-reference.md](docs/api-reference.md) - every public handler.
- [docs/testing.md](docs/testing.md) - the test servers and what a run proves.
- [docs/engine-findings.md](docs/engine-findings.md) - the engine behaviours the transport
  is built around.
- [CLAUDE.md](CLAUDE.md) - rules and gotchas for anyone changing this member.

## License

MIT (see [LICENSE](LICENSE)).

<!-- ==== SUITE RELATIONSHIP BEGIN (generated by tools/sync-member-readmes.py in the xTalk suite from tools/member-registry.py and the carried-copy registries; do not edit inside the markers) ==== -->

## Relationship to the xTalk suite

mailxt is developed in the **xTalk suite** monorepo at https://github.com/SethMorrowSoftware/xtalk-suite, as its
`mailxt/` member, and PUBLISHED from there into this repository,
https://github.com/SethMorrowSoftware/mailxt: once a change lands on the suite's `main` and
the suite's gates pass, the suite's `tools/publish-members.py` replays it
here as a commit carrying a `Suite-Commit:` trailer that names the suite
commit it came from. The suite is the source of truth; this repository is
its published copy, one commit for each change to `mailxt/` that landed on
the suite's `main`.

**Contributing.** Please open issues and pull requests at the suite. A pull
request opened here is not lost - the suite brings it home with
`python3 tools/publish-members.py port mailxt --ref pull/<n>/head`, keeping its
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
