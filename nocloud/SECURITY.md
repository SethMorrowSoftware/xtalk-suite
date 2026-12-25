# Security Policy

## Reporting a vulnerability

If you believe you have found a security vulnerability in No Cloud Quick Share,
please report it privately so it can be fixed before it is disclosed publicly.

- **Contact:** use GitHub's **private vulnerability reporting** on this repository -
  the **Security** tab -> *Report a vulnerability* - which opens a draft security
  advisory visible only to you and the maintainers. This is the working default.
  [The maintainer may substitute a monitored security email address here; until one
  is published, use the private-advisory flow above.]

Please include enough detail to reproduce the issue: what you did, what you
expected, and what actually happened. A minimal proof of concept is more useful
than a general description. Please do not open a public issue for a suspected
vulnerability until it has been addressed.

There is no bug-bounty program. This is a small, community-maintained demo; fixes
are made on a best-effort basis.

## Security model in brief

No Cloud Quick Share is a peer-to-peer file-sharing tool: links over WebRTC data
channels (DataChannelXT), codes over BitTorrent (TorrentXT), Tor onion services (OnionXT)
and a small web server of its own. The design goal is to move a file from one person to
another **without an account or cloud storage** holding the file or knowing what it is.

- **Peer-to-peer.** The bytes go from the sender's machine to the receiver's. Codes, web
  pages and Tor shares involve no server of anybody's. A **link** needs a meeting point,
  one PHP file on a web site (`web/share.php`), and what follows says how little that is
  trusted with.

- **Links: the server is not trusted with content.** The secret is 128 bits from
  libsodium's generator, written as 26 characters after the `#` of the link, a part no
  browser sends to a server. Three separate values are made from it with keyed BLAKE2b:
  the room's name at the server, the key that seals the two sides' notes, and the key
  that seals the files and their list. So the server can neither read a note, nor put one
  in, nor learn a name or a file; it can refuse, delay or drop them. Every piece of a file
  is sealed together with its place in the whole (XChaCha20-Poly1305), so pieces cannot
  be changed, swapped or left out unnoticed. With a
  **passphrase** the files' key is made from the secret *and* an Argon2id key, and the
  list of files is sealed with it too: the link alone shows nothing.
  - A received name is somebody else's text: `qlSafePath` strips separators, `..`,
    control and direction marks and the names Windows reserves, and nothing that exists
    is overwritten. Pinned by the golden, with seeded defects.
  - A member of a room proves itself to the server with a secret of its own, so nobody
    with the room's name can speak for somebody else in it.
  - The server limits what it holds, by link, by address and in all (the numbers are at
    the top of `share.php`), and never runs, names or serves anything a visitor sent.
  - The page in the browser is code from the site. Whoever controls the site can change
    it; the desktop app does not depend on that code (`docs/what-it-hides.md`).

- **Codes: optional end-to-end encryption.** If the sender types a passphrase before
  sharing by code, the file is encrypted **end-to-end** on the sender's machine before it
  ever enters the swarm. Encryption is provided by the **SodiumXT** extension
  (`org.openxtalk.library.sodium`, libsodium):
  - The key is derived from the passphrase with **Argon2id** (a memory-hard KDF) over a
    fresh random 16-byte salt. The salt travels inside the share code, not the passphrase.
  - The file itself is sealed with libsodium's **`crypto_secretstream`** (authenticated,
    streaming encryption), so tampering with the ciphertext is detected on decryption.
  - Only the **ciphertext** - a blob under a neutral `.enc` name - is ever seeded to the
    swarm. The real filename rides inside the share code, not in the torrent.
  - The passphrase is communicated to the receiver **out of band** (a phone call, a
    different app). It is never placed in the share code and never sent over the wire.

- **Up-front passphrase verifier.** The share code carries a small authenticator: a
  fixed marker (`BTXQSVERIFY`) sealed under the derived key. Before downloading anything,
  the receiver derives the key from the passphrase they were given and checks it against
  this authenticator **locally**. A wrong passphrase is caught immediately, so a mistyped
  or incorrect passphrase never pulls a useless encrypted blob to disk. This is a
  convenience/failure-closed check; the real integrity guarantee is the authenticated
  `crypto_secretstream` on decryption.

- **Capability-token gate on web pages.** When a file or folder is served as a plain
  web page, every request must carry an unguessable random **capability token** (128
  bits) as the first path segment: `http://<ip>:<port>/<token>/...`. An open port is
  therefore not an open directory - a port scanner that finds the port but not the token
  sees nothing. The token is the access-control boundary for anonymous web recipients.

- **LAN-only, password-gated web editor.** No Cloud Quick Share can expose a small
  in-browser editor for a shared folder. Because that is a write path reachable from a
  browser, it is deliberately locked down:
  - **Off by default.** It must be explicitly enabled.
  - **Password protected.** The edit password is run through Argon2id (SodiumXT); a
    login is proven against a sealed verifier (`BTXEDIT1`), and a correct login mints a
    fresh random **session token** (192 bits) that invalidates any prior one. A wrong
    password returns 401 with no hint about what was wrong. Without SodiumXT the editor
    cannot be enabled at all - it fails closed.
  - **LAN-only, always.** Editor routes refuse any request that is not from the local
    network, and refuse **all** Tor requests, based on the TCP peer address the engine
    reports. A public clearweb peer or a Tor visitor receives a 404 and never learns the
    editor exists - even though the site itself remains publicly shareable.
  - **Path confinement (`qsEditSafePath`).** This is the editor's security linchpin.
    Every editor read and write resolves the browser-supplied relative path through
    `qsEditSafePath`, which refuses anything that could escape the served folder **before
    touching disk**: any `..` segment, any `:` (Windows drive / URL scheme), and any
    control byte (NUL / CR / LF / tab) are rejected, and the path is rebuilt from clean
    segments only. The result is always the served root followed by ordinary names. This
    guard is mirrored byte-for-byte by an adversarial golden test
    (`tests/fileserver_golden.py`, ~20 vectors); the two must change together. Note this
    is **lexical** confinement: if the sharer places a symlink inside the shared folder
    that points elsewhere, the OS will follow it on open. The editor never creates
    symlinks, so this is only reachable via a link the sharer put there deliberately -
    on a LAN-only, password-gated surface. Do not share a folder containing symlinks you
    would not want followed.

- **Dotfile hiding.** The static read paths (both folder listing and file serving, on
  both transports) treat any path with a dot-prefixed segment as **nonexistent** - a
  `404`, not a `403`, so hidden means "does not exist". This keeps a shared website
  folder from leaking `.git`, `.env`, editor droppings, and similar over an anonymous
  link - the classic static-host mistake. (The password-gated editor keeps its own rules
  and may legitimately touch dotfiles; the dotfile guard applies only to the anonymous
  read paths.)

- **Declarative user routes (`.qsroutes.json`), no code.** A shared folder may declare
  its own HTTP endpoints by dropping a `.qsroutes.json` file in it (see
  `docs/user-routes.md`). The surface is designed so **no code ever runs**: a route can
  only return a canned body, a file from the shared folder, or a redirect. Its guards,
  all mirrored in `tests/fileserver_golden.py`: `{{...}}` template values are escaped
  **default-deny** for the response type (JSON types get JSON escaping, every other type
  gets HTML escaping, so a reflected visitor value can never inject markup or JSON);
  response header names and values are sanitised so a value cannot break a header line;
  a route path may not contain `..` or control bytes, and the `/_qs` and `/_edit`
  namespaces are reserved to the app; file routes are confined to the shared folder
  exactly like static files. The whole feature **fails closed** - a build without JSON
  support simply has no custom routes and everything else works - and the
  `.qsroutes.json` file itself is a dotfile, so it is never served or listed.

- **Connection caps and watchdogs.** Concurrent web connections are bounded (32 at a
  time), and an HTTP request (headers plus body) larger than 256 KB is refused outright,
  so an abusive request cannot stall the single engine thread or exhaust memory. Idle
  connections on both transports (web and Tor) are reaped by watchdog timers.

## Non-goals and known limits

These are deliberate boundaries of what No Cloud Quick Share protects. Read them before
relying on it for anything sensitive.

- **Your IP address is visible on non-Tor paths.** A link, a BitTorrent swarm or a web
  page exposes your IP address to the people you share with (in a swarm, to other peers;
  with a link, to the site it is on and to the two STUN servers a direct connection asks). Only the Tor path hides both ends. Encryption hides the *contents* of a file,
  not *that* you are sharing or *where you are*. `docs/what-it-hides.md` covers each
  path in full.

- **No formal third-party audit.** This is a demonstration application. The security
  model described above has been reasoned about carefully and the path-confinement guard
  is golden-tested, but the code has **not** undergone a formal independent security
  audit. Treat it accordingly.

- **Encryption requires the optional SodiumXT extension.** End-to-end encryption, the
  passphrase verifier, the editor password AND the whole Private / Tor path depend on
  SodiumXT (`org.openxtalk.library.sodium`) being installed. If SodiumXT is absent, those
  features are unavailable and **fail closed**: a passphrase share cannot be created (the
  app says so rather than sharing in the clear silently), links are off, the editor cannot
  be enabled, and the Tor path is not offered. Sharing by Code and Web page continues to
  work without SodiumXT, but it is exactly that - unencrypted. If you need confidentiality, install SodiumXT and set a
  passphrase.
