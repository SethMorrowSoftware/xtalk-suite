# No Cloud Quick Share

**Send files to anyone. No account, no size limit, and no copy left on a server: they go
straight from your device to theirs.**

Drop a file, a folder or twenty photos on the window and you get a link. Whoever opens it
needs nothing but a web browser, on a computer or a phone. The files travel from one
machine to the other, encrypted, and the window shows how far they are.

It is one [OpenXTalk](https://openxtalk.org) stack script. The same script is the desktop
app and, saved as a web standalone, the page at the other end of its links.

> **"No cloud" is not the same as "anonymous", and not the same as "encrypted".**
> Which protections you get depends on how you send. If you are deciding whether to
> trust it, read **[docs/what-it-hides.md](docs/what-it-hides.md)**, the honest page,
> before sending anything sensitive.

## Four ways to send

| Way | What it is | Your address hidden? | Encrypted? | The other person needs |
|---|---|---|---|---|
| **Link** (the one it starts with) | The files go directly between the two machines over WebRTC. Files, folders, several at once; it carries on after a break. | No | **Yes**, always. A passphrase adds a second lock | a web browser |
| **Code** | BitTorrent. The code *is* the file's content address. Best for very big files: it carries on days later. | No | Optional (passphrase) | this app |
| **Private** | Through the Tor network. Neither side learns the other's address. | **Yes** | Tor's own, and optionally a passphrase | this app (a folder: Tor Browser) |
| **Web page** | Your computer becomes a small web server for people on your network. Serves a file, a folder or a whole site. | No | No | a web browser |

In a browser only the first is offered: a page cannot run BitTorrent, Tor or a server.

## Quick start

1. **Install [OXT-Beyond](https://github.com/SethMorrowSoftware/OpenXTalk-Beyond) 0.2.9 or
   newer.** Every extension the app uses is built into it, so there is nothing else to
   fetch. (On another OpenXTalk or LiveCode, install the extensions under Requirements
   with `Tools > Extension Manager`. The app was not tried there since its 2.0.)
2. **Put the app in a stack:** `File > New Mainstack`, `Object > Stack Script`, paste all
   of [`src/nocloudquickshare.livecodescript`](src/nocloudquickshare.livecodescript),
   compile, save, then **close the stack and open it again**. It builds its own window.
3. **Drop something on it.** Send the link, and keep the window open until they have the
   files.

Links need **one small PHP file on a web site** (see The web version). The app expects it
at `https://openxtalk.org/quickshare/`; Settings, "The site your links are on" changes
that. The other three ways need no site at all.

## How a link works

- The link is `https://<the site>/quickshare/#q1-<26 letters and digits>`. A browser never
  sends the part after the `#` to the server, and that part is what the keys are made from.
- The two sides find each other through [`web/share.php`](web/share.php): each leaves the
  other a few short notes, sealed with a key from the link. It never gets to know a file's
  name or what is in it.
- The files then go directly from one machine to the other, sealed a second time under
  the link's own key. When two networks allow no direct way, a file of up to 25 MB goes
  through the site in sealed pieces, each deleted once it is collected; for more than that
  the app says so, and what to try instead.
- The sender's window has to stay open. That is the point (nothing is parked anywhere) and
  the price.

The **Code** way hands the file to libtorrent and finds the other copy through the DHT.
**Private** moves it over an OnionXT stream. **Web page** is a small streaming HTTP server
in the script: a file, a browsable folder or a static site, with ranges, `ETag`s, custom
routes and an editor for your own network ([docs/http-server-deep-dive.md](docs/http-server-deep-dive.md)).

## The web version

[`web/`](web/) holds what a site needs: the page around the app (`index.html`, `page.js`),
the meeting point (`share.php`), and the two scripts that build and pack the whole folder.
It runs on ordinary shared hosting with PHP 7 or newer and https; there is no database and
nothing to set up. Copy the folder up, then open `share.php` in a browser: it tests itself
and says what is wrong when something is. [docs/building-a-standalone.md](docs/building-a-standalone.md)
has the steps, and what the page can and cannot do.

## Requirements

| Component | Library id | Needed for |
|---|---|---|
| **SodiumXT** | `org.openxtalk.library.sodium` | links, every passphrase, Private, the folder editor's password |
| **DataChannelXT** | `org.openxtalk.library.datachannel` | the direct way of a link (without it, only small files, through the site) |
| **TorrentXT** | `org.openxtalk.library.torrent` | Code and Web page (opening the router's port) |
| **BarcodeXT** | `org.openxtalk.library.barcodext` | the square a phone's camera reads |
| a local **Tor** | - | Private: the tor daemon with its control port on, or Tor Browser running. OnionXT itself is carried in the script |
| JSON library | - | a shared folder's own routes (`.qsroutes.json`) |

Each is looked for once, at the start. What is missing is named in the window, and the
rest goes on working.

## The bundled sample site

[`webapp/`](webapp/) is a small single-page site to put behind the Web page way or a Tor
share: a **gallery**, a **cinema** that seeks over HTTP Range, a **music** page, a **shop**
with real forced downloads, a **blog** with deep links, an admin panel, and the live
`/_qs/info` route. See [docs/webapp.md](docs/webapp.md).

## Status

Version 2.0 (2026-12-24) ran on **OXT-Beyond 0.2.9 on Linux x86_64**, two copies side by
side on one computer: links (to 200 MB, broken off and resumed, through the site, with a
passphrase, to several people), codes, a web page (91 checks of its answers, 44 of its
editor), and Private over a Tor network of its own on that computer. The web version ran in
**Chromium**: browser to browser, browser to and from the desktop app, and with a phone's
screen. On 2026-12-25 Private ran on **Windows** over the **public Tor network**, two copies on
one computer: a file, a locked file, and a folder read through Tor the way Tor Browser does.
CLAUDE.md section 4 is the dated record.

**Not run yet:** the rest of the app on Windows, macOS, Firefox and Safari, a real phone, a
direct link between two networks. Until they are, those are "verified statically; needs an
OXT pass", and [docs/oxt-pass-checklist.md](docs/oxt-pass-checklist.md) is the sheet for it.

## Documentation

| Document | What it is |
|---|---|
| [docs/what-it-hides.md](docs/what-it-hides.md) | The honest page: what each way of sending hides, and what it does not. |
| [docs/building-a-standalone.md](docs/building-a-standalone.md) | Packaging the desktop app, and building the web version for a site. |
| [docs/user-routes.md](docs/user-routes.md) | Custom HTTP endpoints for a shared folder, declared in a `.qsroutes.json` file. |
| [docs/webapp.md](docs/webapp.md) | The `webapp/` demo: what it shows, how the host serves it, how to edit it. |
| [docs/http-server-deep-dive.md](docs/http-server-deep-dive.md) | The embedded HTTP host: architecture, contracts and design decisions. |
| [docs/oxt-pass-checklist.md](docs/oxt-pass-checklist.md) | The engine pass, what of it is done, and its own record sheet. |
| [CLAUDE.md](CLAUDE.md) | Maintainer and contributor guide: rules, traps, the evidence ledger, the definition of done. |
| [SECURITY.md](SECURITY.md) | How to report a vulnerability, and the security model. |
| [site/README.md](site/README.md) | The product landing page (static files, no build step). |

Suite-wide documents live in the xTalk suite's
[docs/](https://github.com/SethMorrowSoftware/xtalk-suite/blob/main/docs/README.md).

## Development and contributing

`bash tools/run-gates.sh` runs everything that needs no engine: the static script checker,
the golden (`tests/fileserver_golden.py`, Python mirrors of the pure helpers), the
execution gate (`tools/check-script-vectors.py`, which runs the shipped script's pure
helpers headlessly against those mirrors, after its own fixture test), the web link's PHP
file against a real PHP (`tools/test-web-share.py`) and the page's script in Node
(`tools/test-web-page.py`). The last two skip themselves, and say so, where PHP or Node is
missing. None of them is the engine, so a change still needs a manual **OXT pass** (paste
the script into a stack, close and reopen, exercise it) before anyone calls it working.

To contribute: read [CLAUDE.md](CLAUDE.md) first (the rules, the recipe for a new
pure-logic helper, the definition of done); open issues and pull requests at the
suite (below); say "verified statically; needs an OXT pass" for anything you did not
watch run; and report vulnerabilities privately per [SECURITY.md](SECURITY.md).

## License

MIT - see [LICENSE](LICENSE). Built on the OpenXTalk extension family (SodiumXT /
DataChannelXT / TorrentXT / BarcodeXT / OnionXT), which wrap libsodium (ISC),
libdatachannel (MPL-2.0), libtorrent-rasterbar (BSD-3), zxing-cpp (Apache-2.0) and Boost
(Boost Software License) under their own terms. The web version carries
OXT-Beyond's engine, which is under the GNU GPL version 3.

---

*No Cloud Quick Share began life as a demo in the [TorrentXT](https://github.com/SethMorrowSoftware/TorrentXT)
repository and graduated into its own project.*

<!-- ==== SUITE RELATIONSHIP BEGIN (generated by tools/sync-member-readmes.py in the xTalk suite from tools/member-registry.py and the carried-copy registries; do not edit inside the markers) ==== -->

## Relationship to the xTalk suite

No Cloud Quick Share is developed in the **xTalk suite** monorepo at https://github.com/SethMorrowSoftware/xtalk-suite, as its
`nocloud/` member, and PUBLISHED from there into this repository,
https://github.com/SethMorrowSoftware/nocloud: once a change lands on the suite's `main` and
the suite's gates pass, the suite's `tools/publish-members.py` replays it
here as a commit carrying a `Suite-Commit:` trailer that names the suite
commit it came from. The suite is the source of truth; this repository is
its published copy, one commit for each change to `nocloud/` that landed on
the suite's `main`.

**Contributing.** Please open issues and pull requests at the suite. A pull
request opened here is not lost - the suite brings it home with
`python3 tools/publish-members.py port nocloud --ref pull/<n>/head`, keeping its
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

**Sibling members this member's gates need beside it.** `bash
tools/run-gates.sh` (this member's own gate list, the one CI runs)
reaches into these siblings, found as `../<name>` beside this checkout:

- `../riptide` from https://github.com/SethMorrowSoftware/RipTide - `tools/check-demo-boot.py`, the boot runner `tools/check-script-vectors.py` drives the helpers through.
- `../nostrxt` from https://github.com/SethMorrowSoftware/NostrXT - what riptide's runner loads at import time.
- `../coinxt` from https://github.com/SethMorrowSoftware/CoinXT - what riptide's runner loads at import time.

Clone them beside this checkout under exactly those directory names
(and keep this checkout named `nocloud`), or point `XTALK_SIBLINGS` at a
directory holding them (`XTALK_SIBLING_<NAME>` for one). The generated
`.github/workflows/gates.yml` takes them from the suite itself, at the
commit named by this repository's newest `Suite-Commit:` trailer - the
versions the suite's gates ran with this tree - and sets
`XTALK_REQUIRE_SIBLINGS=1` so a missing sibling fails the job rather
than skipping its tier. Nothing the SHIPPED code needs is beside it: a
demo that uses a sibling's library carries its own copy (below).

**Carried copies inside this member, and where their masters are.**
Every runnable stack here is one paste-and-run file, so it carries what
it needs verbatim between marker lines. The masters, and the drift gates
that hold every copy byte-identical to them, live in the suite and do
not travel with this member; refresh a copy from the suite (the marker
lines name the master) rather than editing inside the markers.

- The boot self-check block (`tools/demo-selfcheck.livecodescript`; gate `tools/check-demo-selfcheck-drift.py`) in `src/nocloudquickshare.livecodescript`.
- Sibling libraries embedded by the suite's `tools/sync-demo-embeds.py` (the copy is the shipped file; the master is the sibling's `src/`):
  - `src/nocloudquickshare.livecodescript` carries `onionxt/src/onionxt.livecodescript` from https://github.com/SethMorrowSoftware/OnionXT.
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
