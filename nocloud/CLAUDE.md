# CLAUDE.md - No Cloud Quick Share (`nocloud/`)

Guidance for Claude Code (claude.ai/code) and human contributors. **Inside `nocloud/`
this file wins over the suite root `CLAUDE.md`.** Paths are relative to this member's
root, which holds in the suite tree and in the repository this member is published
into. Engine BEHAVIOUR lives in the suite's
[`docs/OXT-ENGINE-NOTES.md`](https://github.com/SethMorrowSoftware/xtalk-suite/blob/main/docs/OXT-ENGINE-NOTES.md):
cite it by note number, and keep only this app's own traps here.

## 1. What this is

**No Cloud Quick Share** is peer-to-peer file sharing with no account and no size limit: a
shipped APP (not an extension), one OpenXTalk stack script, plus the site its links meet at
and a sample web app. The same script is the desktop app and, saved as a web standalone, the
page a link opens. Four ways to send (`qsMethodWords` says each in a sentence): **Link** (a
WebRTC data channel between two browsers, two apps or one of each; always sealed; the ends
meet at `web/share.php`), **Code** (BitTorrent over the DHT; the code is the info-hash),
**Private** (an onion stream; both IPs hidden; no torrent) and **Web page** (this computer is
the server; not encrypted). Read `docs/what-it-hides.md` before touching anything on the
wire. It began as a TorrentXT demo and was folded into the suite from its own repository on
2026-08-13; links, the web version and the window it draws itself came on 2026-12-24.

```
src/     nocloudquickshare.livecodescript: the whole app (its own window, the links,
         codes, Tor, the HTTP server and its LAN editor, one poll loop)
web/     share.php (the meeting point of links), index.html + page.js (the page around the
         app in a browser), build-web.livecodescript + make-site.py (build and pack it)
webapp/  the sample SPA to serve as a web page or over Tor (docs/webapp.md)
site/    the product landing page: static files, no build step (site/README.md)
tools/   run-gates.sh (THE gate list), check-livecodescript.py (the suite's unified
         checker), check-script-vectors.py (execution gate) + test-script-vectors.py,
         test-web-share.py (share.php on PHP's own server), test-web-page.py (page.js in Node)
tests/   fileserver_golden.py: Python mirrors of the pure helpers, pinned to vectors
docs/    what-it-hides, user-routes, webapp, building-a-standalone (and the web version),
         http-server-deep-dive (the HTTP host's contracts), oxt-pass-checklist (the engine pass)
```

| Dependency | Library id | Handlers | Required? | Without it |
|---|---|---|---|---|
| SodiumXT | `org.openxtalk.library.sodium` | `sx*` | optional | no links, no passphrases, no LAN-editor password, no Tor way |
| DataChannelXT | `org.openxtalk.library.datachannel` | `dc*` | optional | a link moves small files only, through the site |
| TorrentXT | `org.openxtalk.library.torrent` | `bt*` | optional | no codes and no web page (gotcha 8) |
| BarcodeXT | `org.openxtalk.library.barcodext` | `bc*` | optional | no square for a phone's camera |
| OnionXT | none: carried in the script since 2026-08-24 | `ox*` | nothing to install | the Tor way also needs SodiumXT and a local tor daemon (system tor: control 9051 / SOCKS 9050; Tor Browser: 9151 / 9150) |
| libURL | - | `post`, `load URL` | optional | on a desktop: no links; no public address on a web page |
| JSON library | - | `JSONToArray` | optional | no `.qsroutes.json` routes (a standalone must tick it) |

OnionXT rides between the suite's `tools/sync-demo-embeds.py` sentinels. Only `ox*` is
carried, never `oxh*` (the app ships its own HTTP server). Never edit inside the
sentinels: change `../onionxt/src/onionxt.livecodescript` and re-run that tool.

## 2. Rules for working here

1. **Fail closed, probed once.** Each dependency is probed ONCE at startup into a script
   local; no guarded handler is called outside its guard or a `try`. `qsCanEncrypt()`
   sets `sCanEncrypt` by a guarded `sxSecretBox`/`sxSecretBoxOpen` round trip and gates
   every `sx*` call. `qsHasOnion()` sets `sHasOnion`, requires `sCanEncrypt`, then a
   guarded `oxVersion()`, and gates every `ox*` call. `qlCanLink()` / `qlCanDirect()` do the
   same for links (`sx*`) and their direct way (`dcInit()`). `sTorReady` / `qsOnionReadyNow()`
   (`oxIsReady()`, true only at 100% bootstrap) is RE-CHECKED at the moment of use. A
   missing piece gets a clear install message and every other feature keeps working.
2. **Never call an extension handler from an engine thread** (BitTorrent events are
   poll-drained by `btPoll` in `qsPollOnce` every 250 ms; OnionXT stream callbacks, the one
   supported exception, are marshalled onto the interpreter thread), and **payload never
   crosses the FFI into script** (the Tor path moves bytes through script only by
   fixed-slice streaming, one bounded frame per pump). Why: suite rules 1 and 3.
3. **Wrap every `sx*`/`ox*` call, clipboard read and file op in `try`**, and every `bt*`
   call that can meet an absent TorrentXT (gotcha 8). Why: one throw takes the stack down.
4. **Socket messages dispatch, they never swallow.** `socketError` / `socketClosed` /
   `socketTimeout` handle OUR clearweb sockets first (`sCwServed`), then ask the embedded
   OnionXT (`oxSocketError` / `oxSocketClosed` / `oxSocketTimeout`: "was that socket
   mine, and did I handle it?"), then `pass`. The suite's `sync-demo-embeds.py` drops
   OnionXT's thin wrappers via `DROP_HANDLERS`, keyed by the (app, library) pair. Why: a
   swallowing socket handler is a silent hang. The OnionXT branches need a live-Tor pass.
5. **Encryption is SodiumXT, never OXT's `encrypt using "aes-256-cbc"`.** Argon2id via
   `sxPwHash` (opslimit `"2"` + `sxPwMemInteractive()`); files via `sxEncryptFile`
   (`crypto_secretstream`; truncation detected); tokens and verifiers via `sxSecretBox`.
   KDF parameters must match on both ends: change both AND bump the wire marker. Why: a
   one-sided change breaks every transfer silently.
6. **Every wire format has a versioned marker:** `#q1-` (a link; `nocloud-q1` in its keys,
   `NQ1` at `share.php`), `BTXQS1:` (encrypted share code),
   `BTXTOR1:` (Tor code), `BTXQSVERIFY` (passphrase authenticator), `BTXEDIT1` (editor
   login verifier); `BTXENC2:` is torrentxt's `torrent-dht-channels`. A new format gets a
   versioned prefix pinned in the golden, and old readers reject an unknown prefix
   cleanly. Verify the passphrase up front, before any ciphertext downloads.
7. **`qsEditSafePath` and `qsEditIsLocal` gate a path that WRITES TO DISK** and must be
   reachable only from the LAN. Change them with real care, in lockstep with their
   golden mirrors. Why: they are the editor's whole security boundary.
8. **Any change to what `qsBuild` makes bumps `kQsUiVersion`** (now `"ncqs-3"`), or a saved
   stack keeps its old controls. `kQsAppVersion` (`"2.0.0"`) is the release string (settings,
   startup log, `/_qs/info` `version`, the web version); the `Server:` header carries none.
9. **The app draws its own window** (THE LOOK: `qu*`), 1040 x 640 on a desk, any size down to
   a phone's in a browser. `qsBuild` makes every control once; `qsPaint` then says for each
   page what every control shows and where, and hides what it does not name. So there is no
   layout code outside a paint: change state (`sUi`), then `qsPaint`. It wore the suite's UI
   kit from 2026-08-14 to 2026-12-24 (the kit's v2 look had been absorbed FROM this app) and
   is exempt from it now, with the reason in the suite's `tools/check-ui-kit-drift.py`: the
   kit is a fixed desktop card. **The demo self-check stays a carried block:** change it in the
   suite (`tools/demo-selfcheck.livecodescript`), never here. `qsScRun` (the boot self-check)
   checks the 25 controls in `kQsScControls`.
10. **`tools/check-livecodescript.py` is the suite's unified checker**, byte-identical in
    every member (held by the suite's `tools/check-checker-drift.py`, fixture-tested by
    `tools/test-checker.py`). Never edit it here alone.
11. **Single-thread performance:** costs run interpreter ops, then FFI round trips, then
    redraws. One FFI round trip per poll (`btTorrentStatus` returns the whole Array);
    repaint at 4 Hz or less and only on change (`sLastXferRows`; dashboard 1 Hz), since a
    mid-drag repaint can make an OS drop fail; one clock read per pass. The HTTP servers
    stream one bounded slice per write completion (clearweb `kCwChunk` 256 KiB; Tor
    `kOnionChunk` 64 KiB paced by `kOnionPumpTick` 15 ms), each slice reopened, seeked,
    read and closed so concurrent downloads never share a cursor. A link's receiver asks
    for bytes up to a limit and moves it on as it writes (`kQlWindow`), so neither side
    ever holds more than that; the tick is 4 ms while bytes move and 250 ms while nothing does.
12. **Every pure-logic helper is mirrored AND driven.** (1) Keep its pure core separable
    from I/O. (2) Add a mirror named after it in `tests/fileserver_golden.py` and LIST IT
    in the docstring index, the one authoritative mirror list (hand-kept copies had
    drifted to 16, 13 and 33 entries by 2026-08-15). (3) Reproduce xTalk exactly:
    `item N` is 1-based and empty past the end; `is an integer` rejects decimals;
    `urlDecode` turns `+` into a space and answers BYTES (gotcha 23); `the round of` rounds half AWAY
    from zero; one trailing item delimiter is ignored (suite engine note 2.2). (4) Write
    table-driven edge cases. (5) Get the golden green. (6) Add the same inputs to
    `tools/check-script-vectors.py`'s drive and get it green. (7) Spot-check a couple on
    the engine during the OXT pass. An all-I/O handler has nothing to mirror.
13. **New interpreter spellings go in riptide's shared runner**, with their engine rule
    (`../riptide/tools/check-demo-boot.py`: `DemoExpr` / `DemoInterp` /
    `install_engine_functions`; since 2026-09-11, when holde-em became their second
    writer). This gate keeps only its write interception (`class NcInterp`). Never edit
    `lcs-interp.py` from here.
14. **Honesty.** Claim only "verified statically; needs an OXT pass" for anything not
    observed on a running engine; never write "fixed the server hang" unless you watched
    it in the IDE. PR text separates what was OBSERVED in OXT from what was verified
    statically. The golden and the execution gate settle LOGIC, not parser behaviour.
15. **Definition of done:** `bash tools/run-gates.sh` passes; the suite gates pass
    (`tools/build-all.sh --gates` at the suite root); the checker was not edited here
    alone; new pure helpers are mirrored, indexed and driven; `kQsUiVersion` is bumped on
    any layout change; an OXT pass was done (paste into the stack script, close + reopen,
    exercise the change); new comments explain the why, densely. Work on a per-task
    branch, open a draft PR, and never push to `main` without permission.

## 3. Gotchas and traps

Gotchas 1-10 keep their numbers: the suite work plan cites gotcha 8.

1. **Pure ASCII only**, even in comments: a curly quote fails compilation (engine note 1.4).
2. **Reserved-word stem shadowing:** `tExt` = `text`, `sSort` = `sort`, `pPut` = `put`
   evaluate as keywords, silently. Use multi-word stems like `tSuffix` (engine note 1.5).
3. **Prefixes:** `t` local, `p` parameter, `s` script-local, `k` constant; public
   handlers are `qsPascalCase` (namespace `qs*`).
4. **Constants are literal and declared before first use** (lexical position; a forward
   reference is empty); the `kClr*` and protocol `k*` block is at the top (notes 1.2, 1.3).
5. **Declare every `local` at the top of a handler:** a nested one has broken
   whole-script compilation in this family.
6. **Commands report via `the result`; functions return:** `btAddMagnet` is a command
   (`put the result into tH`); `btTorrentStatus(tH)` is a function.
7. **Set `itemDelimiter` / `lineDelimiter` right before use,** as the code does before
   splitting a `BTXQS1:`/`BTXTOR1:` code (engine note 2.3: the itemDelimiter is handler-local,
   OBSERVED on Windows and Linux; the lineDelimiter is unprobed, still treated as global).
8. **A `bt*` call outside a `try` with TorrentXT absent is an uncaught engine error.** With
   the library missing or ABI-skewed (recorded symptom: "can't find handler" on
   `btRp1Enable`), `btStartSession` raised out of `qsStart` AND `openStack` until
   2026-09-09: a built-but-dead window behind a raw engine dialog. It is guarded now, and
   the catch deliberately skips the session-refused branch, which opens with
   `btLastError()` and would throw again. Verified statically; the probe is
   `docs/oxt-pass-checklist.md` section 8.
9. **Engine and library callbacks are delayed handlers: pin the defaultStack at their
   entry** (engine note 5.3). Socket/URL `with message` handlers, the `socket*` messages
   and the callbacks handed to OnionXT have no defaultStack guarantee; eight here were
   pinned 2026-09-09, and the suite's `tools/check-timer-stack-pin.py` (fixture
   `tools/test-timer-stack-pin.py`) holds all three delivery classes.
10. **Nest a type guard** apart from the comparison it guards (engine note 2.5: `and` / `or`
    short-circuit on the engine and, since 2026-12-05, in the family interpreter, which until
    then evaluated BOTH operands, so a shared expression threw in the headless gates). `qsHttpReqLength` and `qsHttpDate`
    were nested 2026-09-11; the port guards and row formatters keep the shape on values
    only ever compared. `X + 0` on a non-number is a hard engine error; none is written.
11. **A script recompile sends `openStack` but NOT `preOpenStack`**, so a UI built only in
    `preOpenStack` is missing (`Chunk: no such object`). Now
    `preOpenStack` builds the UI, `qsStart` calls the idempotent `qsBuild` first, and every
    timer refresh exits when the field is missing.
12. **Never guess font metrics.** `quTextIn` sets a field's text and width, then takes its
    `formattedHeight`, and answers it, so the next thing goes below what is really there.
    The fonts differ on every platform, and in the browser they are the page's own.
13. **`set the margins` needs the 4-item form** (`"4,7,4,7"`); one number is ignored.
14. **Buttons and panels are graphics** made BEFORE the texts on them, for z-order. A press
    is found by name (`qsPress`), so a graphic's text and icon let the mouse through.
15. **`does not contain` is not valid xTalk:** write `not (X contains Y)`.
16. **Quote a `send` parameter that can hold `:`** (a clearweb socket id is `"ip:port"`):
    `send ("qsCwWatchdog " & quote & pSocketID & quote) to me in ...`. Numeric OnionXT
    handles are fine unquoted.
17. **Read the clipboard inside `try`** (it fails transiently on Windows). Offer each value
    once (`sClipSuggested`), never overwrite input, never offer own codes (`qsIsOwnCode`).
18. **A standalone quits via `shutdownRequest` with no guaranteed `closeStack`.** Both call
    the idempotent `qsStop` (session pause, flush resume, join; Tor service and web
    listener torn down; temp `.enc` files deleted). No teardown only on `closeStack`.
19. **LCB public handlers work in BOTH command and function form:** `btCreateTorrent(...)`
    is torrentxt's documented command (coinxt's engine passes proved the function form).
20. **A mirror can only be checked against what its author believed.** The execution
    gate's first run (2026-09-11) found two MIRROR defects: `fs_leaf` pinned `("dir/", "")`
    but the engine ignores ONE trailing delimiter, so the leaf is `"dir"` (engine note 2.2;
    fixed, `"dir//"` added); `parse_head` had a `__resource` field the script never sets and
    lacked the `__version` `qsCwServe` reads for the keep-alive default. The gate compares
    the WHOLE map (an unset key reads as empty), which caught both.
21. **A token, hash or nonce never meets bare `is`.** `is` compares two operands that
    both parse as numbers AS NUMBERS (C `strtod`, no range check; the suite's engine note
    2.11, from the engine source; `"1e999" is "2e999"` and `"1e5" is "100000"` read true
    on Linux and on Windows, 2026-09-25, OBSERVED): a hex token shaped digits-`e`-digits
    overflows to +inf, and so do `1e999` and `inf` in a request, so `qsCwServe`'s capability
    gate let `/1e999/` in on about one share in 1.2 million until it compared
    `("t" & tTok)` with `("t" & sCwToken)` (2026-09-25; verified statically; needs an OXT
    pass). Prefix a letter to both sides, or compare byte by byte. The same day the family
    checker's check 23 found the one the sweep missed, the LAN editor's WRITE gate
    (`qsEditAuthed` compared the `x-edit-token` header with bare `is`), fixed the same way;
    the checker now refuses a bare comparison with an operand named like a token, hash, nonce
    or hex value, so name such values that way. A share CODE is not named so and can be a
    bare 40-hex info-hash: `qsIsOwnCode`'s three compares (the clipboard offer's "is this
    ours?") went behind a letter on 2026-09-26, found by re-running check 23 with `Key` and
    `Handle` added; a miss there only withheld an offer. Verified statically; needs an OXT pass.
22. **A path is never an array key, and a route path never meets bare `is`.** Array keys
    fold case (suite engine note 2.7), so while `sHttpRoutes` and `sUserRoutes` were keyed
    by the text "METHOD /path", `GET /API/x` dispatched to the `/api/x` route, and share
    roots `/srv/Site` and `/srv/site` shared one table. Since 2026-09-25 both tables key by
    `qsRouteKey` (the hex of "METHOD /path", method upper-cased on purpose) under
    `qsRootKey(root)`, each entry carries its readable method and path, `qsUserRouteStore`
    is the one writer of a folder's table, and every route-path comparison (Allow, the CORS
    preflight, `qsRouteMatch`'s static segments, the pattern pick's method) goes through
    `qsSameText`, which is byte-exact where `is` folds case and reads "01" as "1". The
    guards may be stricter than the table, never looser: `qsHttpReservedPath` and the
    duplicate-capture check fold ON PURPOSE (`toLower`), because the engine folded them all
    along and the capture array folds too. The golden and the family interpreter compare
    case-exactly, so to them `/_QS/x` had been a legal user route the model's folded keys
    served at `/_qs/x`. The interpreter's case-exact `is` also cannot tell a bare `is` from
    `qsSameText`, so the execution gate drives the route layer a second time with `is`
    folding as the engine's does (`engine_is_folds`); without that pass a bare `is` in
    Allow, the CORS preflight or `qsSameText`'s exact stage passed every gate. A declared
    route method must be a token (`qsHttpMethodValid`): each entry's own method is what
    Allow copies into the header, so a CR, LF or space in it reached that header.
    Verified statically; needs an OXT pass (checklist section 4).

23. **A name leaves this app as UTF-8 and comes back as UTF-8.** `urlEncode` writes the
    system's own bytes and "?" for a letter it has none for; `urlDecode` answers bytes, not
    text ("%C3%BC" is two chars); `files(x, "detailed")` writes "?" for every such letter
    while plain `files(x)` has them right; `charToNum` answers 63 for them. All OBSERVED on
    OXT-Beyond 0.2.9 on Linux, 2026-12-24, where the folder server had never found a file
    with an umlaut in its name. So: `qsUrlText` and `qsFsPathEncode` for URLs, names from
    plain `files()`, `repeat for each codepoint` to look at a stranger's name.
24. **`codepointToNum` throws on a char of two codepoints** (a letter and its accent, a flag;
    OBSERVED the same day), so a name is walked by codepoint, never by char.
25. **A record that a share leaves behind goes with the share.** `sMade[id]` is what the page
    for something shared shows; the handler that stops a share deletes it. So stop the old
    one BEFORE storing the new one: a second web page came up with no name (2026-12-24).
26. **In a browser, script must give the page its turn.** Every tick is a `send ... in`; a
    long loop freezes the tab and its connections. Files, saving, drops, the clipboard and
    the network are the page's (`web/page.js`, `window.nc`), reached with `qsJs` and handed
    over as files under `/tmp`. Whatever another person sent goes into that script only as
    base64url (`qlWrap`), never as text.

## 4. Engine evidence ledger

The first dated engine pass of this stack is 2026-12-24's, on Linux; it closed what the rows
before it left open, as far as it says. Gotchas 11-18 came from undated pre-fold passes of
the standalone app. The rows from 2026-08-13 to 2026-09-26 are STATIC records.

| Date | Engine / platform | What ran | Result |
|---|---|---|---|
| undated, pre-fold | OXT (the standalone repository) | the app's own passes | gave gotchas 11-18; re-opened 2026-08-14 |
| 2026-08-13 | none (static) | fold into the suite under the unified checker | clean on first contact |
| 2026-08-14 | none (static) | kit adoption + audit fixes: six `if not sCwActive` became `is not "true"`; both crypto prologues try-guarded; a second control-connect failure reaches the Activity log | the whole stack needs an OXT re-pass |
| 2026-08-15 | none (static + golden) | `qsHttpFileHead` (one file head for both transports); `qsMountLocation` redirect re-prefix | green; checklist sections 1, 4 |
| 2026-08-16 | none (static + golden) | `:param` user routes | green; checklist section 1a |
| 2026-08-17 | none (static + golden) | HEAD reaches the GET route; the Tor text reply stops sending a HEAD body; `qsHttpReservedPath` | green; checklist section 4 |
| 2026-08-24 | none (static) | OnionXT embedded, with the socket split | OnionXT branches need a live-Tor re-pass |
| 2026-09-09 | none (static) | eight delayed handlers pinned; `btStartSession` guarded | checklist section 8 is its pass |
| 2026-09-11 | family interpreter, not the engine | `tools/check-script-vectors.py` on the golden's inputs | 435 checks green; the fixture test catches 4 of 4 seeded defects (dotfile guard false; FIRST Content-Length kept; `..` admitted; Tor HEAD body sent) |
| 2026-09-24 | none (static) | the OnionXT wording the 2026-08-24 embed made wrong: the header's builder list, `qsCapabilityLine`'s "OnionXT not in the message path", two `qsLog` lines advising an OnionXT install, the Tor chip's "extension not installed", two stale comments; one reason sentence, `qsOnionOffReason` | checklist section 8's "Without SodiumXT" line is its pass |
| 2026-09-25 | family interpreter, not the engine | case-exact routing (gotcha 22): hex route and root keys, `qsSameText`, the reserved guard and the capture-name check folded on purpose; `qsRouteLookupKey` now reads the table and answers the key that dispatches, or empty; a declared route method must be a token (`qsHttpMethodValid`) | golden and execution gate green; the fixture test catches 16 of 16 seeded defects, twelve of them this change's (the raw-text keys that fold, raw root keys, `qsSameText` as bare `is`, the reserved guard and the capture-name check compared exactly, the pattern tie-break on the readable key; then, from its review, bare `is` in both halves of Allow and in the CORS preflight, `qsSameText` without its exact stage, which only the gate's second, engine-`is` pass names, and the declared-method token's predicate and its call site); checklist section 4 is its pass |
| 2026-09-26 | family interpreter, not the engine | the gate under the interpreter's comparison refusal (suite engine notes 2.10, 2.11): a comparison the model REFUSES (`Indistinct`) now fails a row of its own, named by the call (`named_calls`); its first version handed the refusal back as text, which `boolish` read as false, so a script whose only fault was a refused `"1e2" is not "100"` passed the whole gate | execution gate green (the shipped script meets no refusal); the fixture test catches 17 of 17 seeded defects, the new one that script; a gate change, the shipped script untouched: no engine pass owed |
| 2026-09-26 | family interpreter, not the engine | `qsIsOwnCode` compares each code behind a letter (gotcha 21): two 40-hex codes `0e1...` and `0e2...` are one number to a bare `is`; the golden gains `is_own_code` and the gate drives it under the engine's folded `is` | golden and execution gate green (every one of the three compares, undone, fails it by name); the fixture test catches 18 of 18 seeded defects, the new one the retained-share compare |
| 2026-12-24 | **OXT-Beyond 0.2.9, Linux x86_64** (Ubuntu 24.04, an X server without a screen), two copies on one computer; the web version in **Chromium** (Playwright's), once with an iPhone 13's screen and touch | version 2.0: the window it draws itself, links, the web version, and every older way again. **Links:** 200 MB in about 3 s, folders and several files, passphrase (a wrong one refused), several recipients at once, the connection cut and taken up again, no direct way (24 MB through the site in sealed pieces), stopped by either side, the server away and back, names in Chinese, with accents and emoji. **Codes:** a file, a folder, locked, nothing overwritten. **Private:** 24 MB over a Tor network of its own on that computer. **Web page:** `docs/oxt-pass-checklist.md`'s sections 1 to 6a over raw HTTP, 91 checks and 44 of the editor, and section 7's pages. **Browser:** browser to browser, desktop to phone and back, a 224 MB zip, 0-byte files, dropping, pasting, leaving the page. Boot self-check: 7 passed, all 25 controls | all of it passed after what it found was fixed: a Tor visitor's path not anchored and a subfolder's slash lost (work plan nocloud #7), the editor's dot paths written with a backslash (#8), a received file that overwrote one of the same name, only the first of several dropped files sent, dialogs that stopped the transfers, names in other alphabets (gotcha 23), a second web page without its name (gotcha 25). NOT run: Windows, macOS, Firefox, Safari, a real phone, two computers or two networks, the public Tor network, a real web host |
| 2026-12-25 | **OXT-Beyond 0.2.9, Windows x86_64** (engine `9.7.1-BeyondEngine` build 25923), two copies in two processes on one computer, each run with `-ui`, so with no window; tor 0.4.9.18 from the Tor Expert Bundle 16.0.4, on its default ports | **Private, over the public Tor network**, with the released stack file (2.0.0) and its handlers called by a driver. SAFECOOKIE sign-in, an address published within seconds. A 3,000,000-byte file in 8 s and again in about 14 s, a locked one of 400,000 bytes in 13 s, each the same by SHA-256; a wrong passphrase refused; the "Not checked" question asked before an unlocked file. A folder: its page and a 200,000-byte file from it fetched with curl through tor's SOCKS port, the same by SHA-256; a file share with the browser link off answers 403 | all of it passed. Four of the eleven copies that shared something froze, at full CPU, 30 to 60 s after sharing: 0.2.9's own wait loop for `-ui` (`MCUIDC::wait`, read from the process with the release's symbols), fixed in OXT-Beyond after 0.2.9 (its pull request 794). An app with a window waits in another loop, so this was the test's, not the app's. NOT run: the window and its buttons on Windows, Tor Browser itself, two computers |

Decisions that bind this app (the suite's docs/OPEN-DECISIONS.md), all 2026-08-27: **D-09**
the Tor path stays close-per-response; **D-02** the HTTP-host endpoint menu waits for the
first external user report; **D-10** the cheap single-file mtime
probe ran on 2026-12-24 and found none, so the weak ETag stands; **D-11** the anon path warns above 256 MiB
(`kAnonSizeWarn`), never auto-downgrades; **D-07** tor stays a documented user install.

## 5. Status

Version 2.0 ran on an engine on 2026-12-24 (the ledger's last row): OXT-Beyond 0.2.9 on
Linux, and its web runtime in Chromium. What that row does not name is "verified statically;
needs an OXT pass": every other platform and browser, and two computers on two networks. The
pass is `docs/oxt-pass-checklist.md`, the suite runbook's row 22: web half in session S1
(row S), Tor half in S2 (item 7). The source's VERIFY markers say what each engine-dependent
line still needs. Open work is tracked in the suite's docs/WORK-PLAN.md.

## 6. Build and gates

No native code. `bash tools/run-gates.sh` (from anywhere) is the list CI runs: the static
checker; every `tests/*golden*.py`; `tools/test-script-vectors.py` BEFORE
`tools/check-script-vectors.py --check` (a gate gone blind prints OK); then the web version's
two, `tools/test-web-share.py` (PHP) and `tools/test-web-page.py` (Node), which skip
themselves, out loud, where that is missing. The golden holds the
mirrors to vectors and the execution gate holds the SHIPPED script to the mirrors (vector,
mirror, script: no expected value typed twice). The suite's `build-all.sh` delegates to
this script; its `check-member-standalone.py` refuses a gate file the script does not
name. The execution gate imports `../riptide/tools/check-demo-boot.py` (`DemoInterp`),
which loads nostrxt's interpreter and the committed coinxt, so its siblings are riptide,
nostrxt and coinxt (`../<name>`, or `XTALK_SIBLINGS` / `XTALK_SIBLING_<NAME>`). An absent
riptide exits 2 (a setup failure, not a vector failure); `XTALK_REQUIRE_SIBLINGS=1` in CI
turns sibling skips into failures. It does not drive `qsFsServePath`, `qsCwServe`,
`qsFileSizeSeek`'s file I/O or the `{{now}}` clock; its docstring says why.

Suite gates also walk this member: `check-handler-calls`, `check-stack-size` (the 720p
budget of 1200 x 640; this window is 1040 x 640), ui-kit (an exemption) and demo-selfcheck drift, the
timer-stack-pin closure, `check-lcb-call-types`, `sync-demo-embeds --check`. The list is
the `== suite: tools/...` block in the suite's `tools/build-all.sh` (run
`tools/build-all.sh --gates` there). Packaging: `docs/building-a-standalone.md`.
