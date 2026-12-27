# CLAUDE.md - xTalk Suite

This guides Claude Code at the suite root, and it is thin on purpose. **Each member owns its own
`CLAUDE.md`, and inside that member it wins: read it first.** This file holds only what is true
across members and the root machinery that keeps them one system. Engine BEHAVIOUR is not here: it
lives in `docs/OXT-ENGINE-NOTES.md`, numbered and cited by number ("engine note 5.5").

## What this repo is

Extensions and apps for OpenXTalk (OXT) and the xTalk family, each a thin binding over a proven
native library (or pure LiveCodeScript), developed together so they release and interoperate as a
suite. Thirty-six members, all in `tools/member-registry.py` (the one table the split tooling
reads; the other registries name members by hand, `docs/MEMBER-REPO-SPLIT.md` section 8):

- **Native extensions:** sodiumxt (libsodium), torrentxt (libtorrent), enetxt (ENet),
  datachannelxt (libdatachannel), box2dxt (Box2D v3 plus the pure-script b2k game Kit; the family
  ancestor), coinxt (trezor-crypto + libsecp256k1), curlxt (libcurl + libssh2, with the tsNet
  calls by name over it; joined 2026-11-14), box3dxt (Box3D, 3D rigid-body physics and a
  software renderer, plus the pure-script b3k game Kit; joined 2026-11-20, its libraries
  committed that day), audioxt (miniaudio: mixing, streaming, 3D sound and microphone capture,
  beside the engine's own `play`; joined 2026-11-20, its libraries committed 2026-11-21),
  render3dxt (this suite's own software 3D renderer, textured and lit, into an image's
  imageData, with stb_image and fast_obj compiled in; joined 2026-11-20 beside box3dxt, whose
  transform, move and camera texts it reads, its libraries committed 2026-11-21), pdfxt (PDFium:
  draw, text, search, outline, and since 2026-11-30 (ABI 2) making and filling PDFs; joined
  2026-11-20, its libraries committed 2026-11-22; the one member that ships a SECOND library, a
  pinned prebuilt PDFium its shim loads from beside itself, see Building), xlsxt (libxlsxwriter + zlib + Expat: Excel .xlsx files written and read; joined
  2026-11-20, its libraries committed 2026-11-21), gamepadxt (SDL 3's gamepad subsystem: game
  controllers; joined 2026-11-20, its desktop libraries and web archive committed 2026-11-21;
  desktop and web only), webpxt (libwebp) and barcodext (zxing-cpp), which joined 2026-11-20 too,
  their libraries committed 2026-11-21, and ShowControl's three, which joined 2026-11-21: oscxt
  (tinyosc: Open Sound Control) and midixt (RtMidi: realtime MIDI), their libraries committed
  2026-11-22 (desktop only, bar midixt's web archive over the browser's Web MIDI, committed
  by hand the same day), and artnetxt (Art-Net DMX lighting in pure LCB, with no native
  library at all, but a native lane: its suites run on an engine); and duckdbxt (DuckDB: SQL
  over CSV, Parquet and JSON files, built from source with Parquet and JSON compiled in; joined
  2026-11-30, its libraries committed 2026-12-01; no web build), mssqlxt (SQL Server and Azure SQL
  through FreeTDS's DB-Library, which it builds from source into a SECOND library of its own,
  `freetds.<ext>`, because FreeTDS is LGPL and is never linked into the MIT shim; joined
  2026-11-30, its libraries committed 2026-12-01; no web build), ocrxt (Tesseract 5 and
  Leptonica: text read from pictures, words with their places, searchable PDFs, built from
  source with libpng, libjpeg-turbo and zlib linked in; language data downloaded by a stack,
  never bundled; joined 2026-11-30, its libraries committed 2026-12-01; no web build); and aixt
  (llama.cpp and whisper.cpp: local language models and speech recognition; joined
  2026-11-30, 64-bit desktop only, its libraries committed 2026-12-01); and jsxt (QuickJS-ng:
  JavaScript run inside a stack, sandboxed, with time, memory and stack limits; joined
  2026-12-06, its libraries committed that day) and lanxt
  (mjansson/mdns: services announced and found on the local network by mDNS and DNS-SD,
  poll-driven with no thread; joined 2026-12-06, desktop only, its libraries committed that day) and gpioxt (joan2937/lg: a Raspberry Pi's pins, I2C and SPI,
  with a simulator of all three on every desktop platform; joined 2026-12-06, desktop only,
  real pins on Linux only and met by none yet, its libraries committed that day) and camxt (openpnp-capture: webcams, each frame an image's imageData, with a
  simulated camera on every desktop platform and libjpeg-turbo inside the Linux library;
  joined 2026-12-06, desktop only, its libraries committed that day, and one real camera opened by it, on Windows, that evening)
  and serialxt (serial ports through each system's own calls, in C with nothing vendored:
  listed, opened, read by the line and written in the background, with a simulated board on
  every desktop platform; joined 2026-12-26, desktop only, its libraries committed that day, no real
  device opened by it yet)
  and spellxt (Hunspell, its three licenses left open: spelling checked and suggested, a whole text's
  misspelled words given as the chars of a FIELD, the form `flaggedRanges` takes; no dictionary
  bundled, each downloaded by a stack from a pinned catalog and held to its SHA-256, with a
  license of its own; joined 2026-12-26, its libraries committed that day).
- **Pure-LiveCodeScript extensions:** onionxt (over a local tor daemon), nostrxt (over coinxt
  and sodiumxt), docxt (Word templates filled from script, one document or a mail merge;
  joined 2026-11-30, with a native lane like artnetxt's: its self-test runs on an engine),
  mailxt (email: SMTP, IMAP, MIME and OAuth2 over the engine's own sockets; joined 2026-11-30,
  with a native lane like artnetxt's: its tests run on an engine) and mqttxt (an MQTT 3.1.1
  client for Home Assistant, ESP32 and Arduino boards and any broker, over the engine's own
  sockets with TLS and WebSockets, and over the browser's WebSocket in a web page; joined
  2026-12-26, with a native lane like mailxt's: its tests run on an engine and in the web
  Stack Player, against brokers the run starts on 127.0.0.1).
- **Apps**, member-shaped so the same gates walk them: riptide (Riptide Social, implementing
  `docs/RIPTIDE-SOCIAL-SPEC.md`), nocloud (No Cloud Quick Share) and holde-em (serverless Hold'em,
  whose game and harness are ONE file).

This monorepo is the development repository and the source of truth. Since 2026-09-22 every member
is PUBLISHED from here into its own repository (see Publishing); the pre-suite repositories
(SodiumXT, OnionXT, dataChannelXT, and TorrentXT, which once vendored enetxt/ and datachannelxt/)
are now those destinations. archivext joined 2026-09-15 and left 2026-09-21 for its own repository
(last state here: commit 99806d2); its engine records stay in engine notes 2.7, 3.4, 5.7-5.10, 6.9.

## Layout

```
README.md                  the front door: the family, start-here, the honest status matrix
LICENSE                    MIT + the attribution of every bundled third-party library
start-here.livecodescript  the runnable front door: paste into a stack script SAVED in the repo root
                           and reopen (never File > Open Stack on it: engine note 5.5); launches every
                           demo and harness in place; held true by tools/check-launcher-registry.py
docs/                      cross-member docs, indexed by docs/README.md
tests/                     suite-selftest.core.livecodescript (hand-written), the GENERATED paste
                           and preflight, suite-closing-pass (the two-machine legs A-F),
                           cross-member-test.py (native invariants over the built shims)
tools/                     suite gates, their fixture tests, generators, carried-block masters,
                           member-registry.py, publish-members.py
.github/workflows/         suite-gates, native-<member>, release-binaries, publish-members,
                           lce-packages, pages (the extensions site)
<member>/                  each self-contained: CMakeLists.txt or build.sh, src/, tests/, docs/,
                           tools/run-gates.sh (its gate list), src/code/<arch>-<platform>/ + MANIFEST
```

## The rules that hold across every member (the numbers are cited; keep them)

1. **Never call an xTalk handler from a foreign thread.** Events are poll-drained on a timer; no
   callback runs script.
2. **The exception firewall.** Every `extern "C"` body is
   `try { ... } catch (...) { set_error; return err; }`; nothing crosses the FFI.
3. **Payload avoids the FFI into script** where the design allows; only small status records and
   events cross.
4. **Generation-tagged integer handles**, validated before use: a stale handle is a harmless no-op.
5. **The static gate is law for script.** Every member carries `tools/check-livecodescript.py`:
   ASCII only; the `k`/`p`/`s`/`t` token-shadow trap; literal constants before first use (both
   dialects); declarations at handler top in `.lcb` (measured, NOT enforced for `.livecodescript`,
   where a mid-handler `local` is legal); `unsafe` around foreign calls; block balance including
   `switch`; the zero-arg statement call and throw-in-catch refusals; the per-dialect antipattern
   sets; a hex digest, token, nonce or key (by name) meeting a bare comparison (check 23, engine
   note 2.11; a name heuristic that narrows the class, not a proof); a `.lcb` foreign handler that
   RETURNS a `ZString`, which the engine `free()`s (check 24, engine note 6.18). The copies are
   byte-identical (`tools/check-checker-drift.py`) and `tools/test-checker.py`
   fixture-tests every rule in every copy. **Done means:** a script change passes that gate; a shim
   change passes the member's smoke test under ASan/UBSan; a native-library change refreshes the
   committed `src/code/<arch>-<platform>/` binary in the same change.
6. **The honesty convention.** Anything not observed on a real engine is labelled "verified
   statically; needs an OXT pass" (Tor: "+ live-Tor pass"). A label is removed only for what a run
   exercised. It cuts both ways: understating what a dated record proves is a failure too.

**Where to look:** `docs/OXT-ENGINE-NOTES.md` (what the engine does; stable numbers, each entry
OBSERVED, INFERRED, DOCUMENTED or UNEVIDENCED; read it before an engine session, add to it after);
`docs/OXT-PASS-RUNBOOK.md` (how to run an engine session and what is still owed on one);
`docs/WORK-PLAN.md` (ALL open work: member docs keep a one-line status and honesty labels, not
to-do lists); `docs/OPEN-DECISIONS.md` (owner decisions D-01 onward); `docs/MEMBER-REPO-SPLIT.md`
(publishing, porting back, removing a member); `docs/ANDROID.md` (the Android libraries: method
and status); `docs/README.md` (the index of the rest).

## Carried blocks: one master, verbatim copies, a drift gate

Code carried byte-for-byte into many files keeps each demo and harness ONE paste-and-run file. For
every family: **edit the master, then regenerate or re-carry; never patch a copy.**

| Block | Master | Held by |
|---|---|---|
| UI kit v2, the card look | `tools/ui-kit.livecodescript` | `tools/check-ui-kit-drift.py`; its words' colours, `check-ui-kit-text-colour.py` |
| Demo boot self-check | `tools/demo-selfcheck.livecodescript` | `check-demo-selfcheck-drift.py`, `check-demo-control-lists.py` |
| Harness scaffold | `tools/harness-scaffold.livecodescript` | `tools/check-harness-scaffold-drift.py` |
| Script libraries in demos | `<member>/src/*.livecodescript` | `sync-demo-embeds.py --check` (after `test-demo-embeds.py --mutate`) |
| Checker, docs-style gate, interpreter, templates | every carrier's copy | `tools/check-checker-drift.py` (TEMPLATE_SETS: onionxt, coinxt) |

box2dxt carries the b2k Kit into its harness and games, and box3dxt the b3k Kit into its example
game, each under its own `tools/sync-embedded-kit.py`; the suite paste is the generated case below. The family interpreter, `coinxt/tools/lcs-interp.py`
(twinned in nostrxt), and riptide's stack runner built on it let execution gates in coinxt, nostrxt,
riptide, nocloud and holde-em RUN the shipped script headlessly (`check-script-vectors.py` and the
boot runners). They settle logic, not parser behaviour, so they upgrade no honesty label. Since
2026-09-25 the interpreter REFUSES a comparison the engine answers differently from IEEE, or text
the engine reads as a number differently (engine notes 2.10, 2.11), rather than answer it.

- **UI kit.** The gate also refuses any window-building stack that neither adopts nor carries a
  written exemption (box2dxt's games and holde-em's table, permanent by D-18). The four member
  harness windows match the kit by value, on D-18's reasoning; the suite paste adopts the kit and
  the boot self-check (D-23). Stacks converted 2026-08-14 say "UI unified 2026-08-14; needs an OXT
  re-pass".
- **Boot self-check.** The block owns counters, PASS/FAIL/SKIP lines, the completeness trailer and
  the delayed-write probe; a demo owns its assertions, one run handler and one line in `openStack`
  or `preOpenStack`, and the gate refuses one that never calls `scBegin`. `scMissing` walks EVERY
  card with a qualified `there is` (engine note 5.6) and asks about images: the types a demo builds
  are not the types the kit builds. Control lists are DERIVED from each source. Fail LOUD, pass
  QUIET: `scFinish` paints the status line only on failure.
- **Harness scaffold** (enetxt, datachannelxt, torrentxt, coinxt selftests and the suite core,
  which keeps it for its report and builds its window with the kit instead of `stBuild`).
  Every render appends `RUN NOT FINISHED` until `stReportDone`, and Copy results carries it: with a
  deadline of about 40 s, "it looks finished" is the normal state of a run that is not.
- **Demo embeds.** The embed goes ABOVE the demo's own code (below its `script "..."` line and
  header prose), providers in dependency order, because declarations resolve by lexical position
  (engine note 1.2); a provider's own `script "..."` line is stripped (1.1). Collisions are REFUSED
  and named, never merged. Registry-driven; `NOT_EMBEDDED` records torrent-quickshare (its live
  `socket*` bodies). **The banner must never say "GENERATED - do not edit"**: the kit and scaffold
  gates skip any file with that phrase in its first 4000 characters.

**Engine socket names (2026-08-24).** `socketError`, `socketClosed` and `socketTimeout` are the
engine's, so one script cannot define them twice. onionxt and nostrxt's relay layer keep the logic
in named functions (`oxSocketError`, `nxrSocketError`, ...) that answer "was this socket mine, and
did I handle it?"; `on socket*` only dispatches. An embedder drops the wrappers via `DROP_HANDLERS`,
keyed by the (app, library) PAIR, never by library (a carrier with no socket handlers of its own
would hang silently), and calls the named function where it would `pass`. Both halves are asserted,
and "false for a socket that is not ours" is pinned offline in both harnesses.

**One name, one library (2026-08-23).** Co-loaded or co-embedded libraries share one namespace.
`tools/check-cross-library-names.py` holds the library corpus disjoint (handlers public and
private, column-0 declarations, the `pass` discipline on engine socket messages, a public-prefix
ratchet), proven by `tools/test-cross-library-names.py` mutating real corpus files in place.

## The gates

**The gate list is the script:** the `== suite:` block of `tools/build-all.sh` plus each member's
`tools/run-gates.sh` (the member owns its list; the walker delegates). `bash tools/build-all.sh
--gates` is the compiler-free set that `suite-gates.yml` runs on every pull request and push to
main. Never glob `tools/*.py` for it: that directory also holds fixture tests, generators, a data
module and the publisher. Write no gate counts in prose; the gates print them. A fixture test runs before its gate.
The gates whose reason is not in their name:

- `check-doc-status-consistency.py` refuses a BLANKET negative (a whole page or member said never
  to have met an engine) unless a dated record that closed it FOLLOWS in the same paragraph.
  Direction is the whole rule; scoped negatives ("the receive leg has not run") are invisible to it.
- `check-lcb-call-types.py`: the script-to-`.lcb` boundary is TYPED and no public `.lcb` handler
  has an optional parameter, so an empty value into `in pX as Integer` is a hard runtime error
  (engine note 6.4). Check 4: event names and handler names share one namespace (6.7).
- `check-timer-stack-pin.py`: an unqualified control resolves against THE DEFAULTSTACK (engine note
  5.3), and `this stack` is the defaultStack. After a `go` to another stack a script comes back by
  name (`set the defaultStack to the short name of me`) before it takes a control of its own; the
  gate follows the calls. Its older half wants a pin in every delayed handler, though the engine
  delivers a message on its target's own stack (observed 2026-12-26). Entries are every delivery
  class: `send ... in`, engine socket and URL callbacks, and library-dispatched callbacks
  (`oxSetStreamCallback`, `nxrSetCallback`, `oxhRoute`, ...); reachability is a same-file closure
  plus the kit, stopping at a pin. Pin at the timer entry point; the kit half lives in the ui-kit
  master.
- `check-saved-stack-state.py`: a window is built once, stamped, and saved with its controls; its
  script locals end with the session. So a local that only the build fills is empty when the stack
  is opened from its file another day: `start-here` then listed every stack and answered no click
  (2026-12-26). Fill it on the way past the stamp too (`slRefill`).
- `check-lcb-signatures.py`: every foreign bind against its C definition (arity, return and
  parameter types); box2dxt runs its own, which adds the name bijection.
- `check-binary-freshness.py`: rule 5's automated half (a shim export change without a rebuilt
  committed library fails). It decodes the ABI from every committed library, the MSVC DLLs
  through the frame MSVC keeps around a shim's try/catch guard too (2026-09-25; before, it
  SKIPped enetxt's, datachannelxt's and torrentxt's), held by `test-binary-freshness.py`, whose
  recorded-build anchor lapses with a NOTE when a dispatch rebuilds the DLLs.
  `check-bundled-notices.py` (2026-12-25, fixture `test-bundled-notices.py`): a project whose mark is
  inside a committed library is named in the licence files that member's package ships, and the
  names a library cannot show (`WRITTEN`: files with a notice of their own) stay there. A new or
  moved pin means reading its SOURCES for such files; a project's own licence file leaves them out.
  `check-handler-calls.py`: every cross-member call resolves.
  `check-shim-scaffold-drift.py`: one handle table in three C++ shims (rule 4).
  `check-stack-size.py`: every window fits 1200 x 640 (720p); holde-em's controls are held by
  `holde-em/tools/check-table-layout.py`. `check-doc-anchors.py`: a suite-doc citation written
  `path` ("anchor") must resolve to one file containing the anchor verbatim.
- `check-dictionary-docs.py` (fixture `test-dictionary-docs.py`): the libraries OXT-Beyond ships
  built in reach its two dictionaries only through `/** */` doc blocks, which Beyond's docs parser
  hands to the NEXT entry it recognises. Every public handler of its `CORPUS` has its own block
  (a Summary, its own parameters), every package's source has its `CORPUS` row (since
  2026-12-27: mailxt had none, and one line of its library block cost the Dictionary the rest
  of it), no block is orphaned, a script library's first block is its
  library entry, and every `<link>` resolves; `EXEMPT` names the send targets left out, each
  with a reason. The parser reads a plain `/* */` comment as source, so no line of one may
  start with a word that opens an entry there (`library`, `handler`, `on`, ...): on 2026-11-21
  oscxt's and midixt's swallowed their library entries. Comments only: no handler changes for it.
- `build-preflight.py --check`: `tests/preflight.livecodescript` is GENERATED from the shims' C ABI
  macros, cross-checked against each `.lcb` literal and each guard's throw text (`ABI `); it reads
  the mac ABI from the one `universal-mac` row of `sodiumxt/CLAUDE.md`'s table.
- The root scripts (`start-here`, `tests/`, `tools/*.livecodescript`) go through one checker copy,
  bar `tools/harness-scaffold.livecodescript` (a template with holes; the exemption asserts the file
  exists). `tests/cross-member-test.py` settles the marquee cross-member claims natively over the
  built sodiumxt and torrentxt shims (full build, and `suite-gates.yml`'s `cross-member` job).

## The generated suite self-test

`tests/suite-selftest.livecodescript` is the one script a maintainer pastes into an OXT stack to
exercise the whole suite. It is **built, never hand-edited**:

```sh
python3 tools/build-suite-selftest.py          # rebuild after touching a harness, the core or a layer
python3 tools/build-suite-selftest.py --check  # in the gates: the committed copy matches the sources
python3 tools/check-suite-selftest.py          # the checks a compiler would make
python3 tools/check-suite-coverage.py          # does it reach the suite? (prints the ratio)
python3 tools/sync-demo-embeds.py              # the OTHER carrier of the script layers
```

It is `tests/suite-selftest.core.livecodescript` (UI, probe, runner, cross-member sections) plus ten
member harnesses with every name PREFIXED (sodiumxt `sx1`, onionxt `ox1`, coinxt `cx1`, torrentxt
`bt1`, enetxt `en1`, datachannelxt `dc1`, box2dxt `b21`, riptide `rs1`, holde-em `he1`, nostrxt
`nx1`), plus five pure-script libraries embedded VERBATIM and unprefixed so the tests call them by
their real names: coinxt, onionxt, the b2k Kit, riptide and the nostrxt core. (The embeds exist
because a harness once ran against a stale in-memory library and reported failures already fixed.)

- **The board (D-23).** The paste wears the demos' look: one row per `tools/member-registry.py`
  member with a harness plus a cross-member row (a pill, its counts, a scoped **Run**, **Show**), a
  results filter and the boot self-check. A member with no in-engine harness (the generator's
  `NO_HARNESS`, which refuses a registry member with neither a harness nor such a reason) takes no
  row: it is a name in a band under the rows (three columns until 2026-12-06, four since) (`suNoteCell`), so a new harness-less
  member costs a third of a line. Twelve names filled its four lines above the members caption
  once webpxt, barcodext and ShowControl's three had joined (2026-11-21); pdfxt's, the
  thirteenth (2026-11-22), took the rows' pitch from 29 to 28, which left the band five lines,
  room for fifteen, filled by duckdbxt's and docxt's (2026-11-30); on 2026-12-01 the pitch went
  to 26 and the band's lines to 14 apart, seven lines, room for twenty-one (drawn on an
  engine that day; mssqlxt's, the sixteenth, and ocrxt's, the seventeenth, followed, and jsxt's
  and lanxt's on 2026-12-06 were the twentieth and the twenty-first, which filled it; the same day the band went to four
  columns 117 apart, a name longer than fourteen characters taking two cells (`suNoteSpan`),
  room for twenty-seven, and gpioxt's was the twenty-second, camxt's the twenty-third, and mqttxt's,
  serialxt's and spellxt's (all three 2026-12-26) the twenty-fourth to the twenty-sixth: the four columns are verified
  statically; needs an OXT pass), and the boot self-check (`suRowsFit`) and `check-suite-ui-boot.py` fail a
  name that ends below the caption. A row's Run is a subsequence of Run
  all, never a reordering, and every block tallies into its row. The kit builds the scaffold's four report controls under their own
  names, so the report plumbing is the engine-run code. Held by `check-suite-selftest.py` checks
  6b, 7 (hardened), 10b, 13b, 14, 15, 16a and 17 (fixtures `test-suite-selftest.py` and
  `test-build-suite-selftest.py`), the drift fixtures `test-ui-kit-drift.py` and
  `test-harness-scaffold-drift.py`, and `check-suite-ui-boot.py` (fixture `test-suite-ui-boot.py`),
  which drives the board's logic through the family interpreter in an all-absent profile and
  upgrades no label; its `--full` profile (runbook 3.2: the step before an engine session, not
  per push) runs Run all over the whole paste from openStack and fails by name on a throw, a
  refusal, rows that miss the totals or a teardown that never ran. The build stamp
  `kSuUiVersion` is DERIVED, never bumped:
  `check-suite-ui-version.py` (fixture `test-suite-ui-version.py`) holds it to a hash of the code
  `suBuildAll` reaches and the constants it names; after a build change run it with `--fix`, then
  regenerate. Run all has run on an engine (2026-09-24 on Windows: the build, the boot
  self-check, the rows adding up to the totals, Copy results; 2026-09-25 on Linux, the same, and
  by the maintainer's account a SECOND Run all in one launch, riptide's session sections green;
  2026-09-25 on Windows again; 2026-09-26 on Linux, the batch paste, again a second Run all in
  one launch by that account, the derived stamp's boot line green, and that evening on Windows,
  an on-open Run all and a second in one launch by that account; runbook section 8); a row's
  Run, Show and the filters are verified statically; needs an OXT pass (runbook row 48).
- **A script-layer edit is done only when every carrier is regenerated** (`build-suite-selftest.py`
  AND `sync-demo-embeds.py`). The carrier sets overlap without either containing the other: the
  b2k Kit is in the paste and no demo; `onionxt/src/onion-httpd.livecodescript` is in demos only.
- **Namespacing is total**, scaffolding and counters included: the "shared" scaffolding differs
  (`stRepeatByte` has three implementations that disagree at `pCount = 0`), and a folded harness
  must behave exactly as standalone. The core merges each member's counters; `stMergeCounted` and
  `stMergeReturned` both validate, so a bad counter is a reported failure.
- **Declared is not in scope.** Every folded declaration is HOISTED above the first handler through
  a second marker in the core: a name resolves by lexical position (engine note 1.2) and an
  undeclared one evaluates to its own spelling (2.1), so a fold that left 106 declarations below
  their first reader died on `add "cx1sPassed" to sPassed`. `split_handlers` collects every
  top-level non-handler line; `assert_no_declaration_dropped` guards only a column-0 declaration
  written inside a handler body. Since D-23 the core's own carried blocks sit below its first
  handler, so the generator hoists their column-0 declarations too and refuses a hand-written late
  or continued one. The paste's copies of the three blocks are therefore not byte copies: the
  drift gates skip it by exact path (`GENERATED_CARRIERS`), and `--check` pins it to the core.
- **The `GENERATED EMBED` sentinels are a contract** with `check-suite-coverage.py`, which CUTS
  those spans before scanning (a library naming its own API is not a test; uncut, it once read a
  fake 309/309) and FAILS on a harness with none. The generator refuses any name defined twice.
- **Not folded, on purpose:** the enetxt and datachannelxt async loopbacks (the core drives its own
  on both transports; two state machines would race). torrentxt's `btStartSession` is rewritten to
  reuse the core's session (one per process), and riptide's `rstAcquireSession` to read the core's
  handle on every call and never start one (a cached handle went stale on every run after the
  first; check 6b). `en1stCleanup`/`dc1stCleanup` call
  `enDeinitialize`/`dcCleanup` and must stay unreachable; `check-suite-selftest.py` enforces it.
  Both libraries' init is PROCESS-wide (ENet's shim refcounts it and the release that reaches
  zero destroys every host; `dcCleanup` frees every peer), so the paste takes and gives back its
  holds only through the core's counted `suEnInit`/`suEnRelease` and `suDcInit`/`suDcRelease`,
  the two folds' inits rewritten to them (work plan suite-wide #16). Check 18 refuses any reachable
  call outside those four; `check-suite-ui-boot.py` drives them beside a modelled other stack.
  `enet-selftest` and the closing pass count their own holds the same way since 2026-09-26
  (enetxt #4, suite-wide #20), and enetxt's two chat demos take at most one flagged hold
  since 2026-09-27, all held by `check-transport-holds.py` (fixture
  `test-transport-holds.py`); all still need an OXT pass.
- **box2dxt's fold**, each mechanism asserting its inputs exist: `strip_spans` cuts the harness's
  carried Kit (embedded once, from `src/`); `drop_extra` drops `openCard`, `closeCard` and
  `buildStUI`; `keep_names` keeps `b2kFell`, `b2kSensorEnter` and `b2kContact` unprefixed, because
  the Kit dispatches them by literal name.
- **holde-em's fold** carries the whole application, prefixed. `drop_extra` drops nine chrome
  handlers (`preOpenStack` would resize the suite window; the other eight answer the mouse and keys). An `@PREFIX@` rewrite widens its
  pending-message sweep from `begins with "heNet"` to the member prefix: a fragment of a name is not
  a name, and nothing renames it. Check 7d's reachability closure from `he1heSelfTest` refuses
  `heNetStart` (a second libtorrent session), `heRunSelftest`, `heBuildTable`, `heReportShow`,
  `heArtInit` and `heArtBench`; reachable `heNetStop` only ever sees an empty `gGame["session"]` (only
  `heNetStart` writes it). The closure creates and deletes no control, never resizes or retitles,
  never touches `clipboardData`; check 7e refuses the dropped chrome coming back.
- **One line can take the whole paste:** the fold's first engine pass (2026-08-09) died on
  `dcCleanup()` in statement position (engine note 3.3); every checker copy refuses the form.
- `suite-gates.yml` uploads a `suite-selftest` artifact (paste, coverage report, runbook) without
  regenerating it.

## Coverage

`tools/check-suite-coverage.py` is a ratchet: every public handler of every member must be named in
the scanned view of the paste (comments stripped, embedded spans cut, string literals blanked except
on `do`/`dispatch`/`send`/`stThrows` lines). It fails on a new unexercised handler AND on a stale
excuse. The only exemptions are onionxt's engine socket callbacks and watchdogs, each with a
written reason (its three live-daemon ones retired 2026-09-24 to harness calls on their refusal
paths). It counts "called by name", not "tested well"; depth is each member's
vector gates. Run it for the ratio; never copy the ratio into prose. Two advisory rows sit outside
the ratchet, each with an armed floor (a new gap, a promoted or a stale entry fails):

- **box2dxt's raw `b2*` binding.** By the gate's convention (comments stripped, literals blanked)
  133 of 376 handlers are named by a script and 243 are not; a raw token count gives 134/242 (both
  since 2026-11-21: 131/245 and 132/244 before). Both are real; the convention decides. (An older "374 foreign declarations" was a `grep -c` that also
  counted a line of header prose at `box2dxt.lcb:16`.) The C side is measured by gcov, not grep:
  `box2dxt/tests/smoke_test.c` entered all 370 LC_API exports on 2026-08-23 (about 92% line
  coverage), in build-all's Release walk and the ASan/UBSan job of `native-box2dxt.yml`. A
  declaration is not a call: grep once counted six `extern`-declared, never-called exports.
- **holde-em's `he*` surface.** The one file is split at its selftest boundary, re-found each run.
  Reachability KEEPS literals (`heRunSection "x"` reaches `do pName`); coverage BLANKS them, which
  separates a wired section from a name in a test label. Also enforced: a unique boundary,
  test-shaped names below it, parseable blocks, harness reachability bar three interactive handlers,
  and a denominator floor (an unterminated `/*` once swallowed 2,200 lines into a false green).

The coinxt constant gate taught the rule the ratchet rests on: `check-selftest-vectors.py` printed
"66 harness constants re-derived", counting what it PARSED, not what it checked; it now fails on any
`k*` constant neither re-derived nor listed with a reason. A gate that overstates its coverage is
worse than no gate, because it answers the question nobody asks twice.

## Lessons (tools cite these as "root CLAUDE.md")

- **Shipped is not run**: an unexecuted line is not evidence in either direction, precedent included.
- **Exercise a gate the way the build will**, not the way its docstring describes; a guard tested on
  a hand-built input the pipeline never produces is "component verified, system claimed".
- **Fixture before gate**: a blind gate still prints OK. **Description rots; checks do not.**
- **Hand-copied numbers go stale silently** (ABI numbers, coverage ratios, counts, constants):
  generate them, or run the gate that prints them.
- **A gate is bounded by the question it asks**; the tempting question describes the bug already
  found (the timer-stack-pin gate was widened twice for that). **Look where the forbidden thing
  would actually be**: "is this string in the file" rarely is.
- **Comments versus literals** silently changed a scanner's answer three times: cut comments with a
  string-state-aware scanner, and decide per gate whether a literal is code or a label.
- **A check that cannot use the thing it checks will pass whatever that thing is**: a dry run must
  EXERCISE credentials without spending them. **Understating is dishonest too**: "unproven" over a
  green dated record teaches readers to skip labels.

## Building, CI and release

- `tools/build-all.sh` builds the CMake members (sodiumxt, torrentxt, enetxt, datachannelxt,
  box2dxt, curlxt, box3dxt, audioxt, render3dxt, pdfxt, xlsxt, gamepadxt, barcodext, webpxt, oscxt, midixt, duckdbxt, mssqlxt, ocrxt, aixt, jsxt, lanxt, gpioxt, camxt, serialxt, spellxt; midixt needs ALSA's headers on Linux, duckdbxt builds DuckDB from source, the longest walk, and ocrxt builds Tesseract and four libraries under it) with `<MEMBER>_BUILD_TESTS=ON` and `ctest --no-tests=error`, runs coinxt's
  `native/build.sh asan` self-test and KATs, every member's `tools/run-gates.sh`, the suite gates
  and `tests/cross-member-test.py`. Iterate on a shim under gcc `-fsanitize=address,undefined`
  (clang's ASan runtime is not installed here); include native headers with `-isystem`.
- **Only ROOT workflows run in the monorepo.** `suite-gates.yml`: `build-all.sh --gates` on every
  pull request and push to main (a newer commit cancels the older run of its pull request, or of main
  since 2026-11-06; never a dispatch's),
  with coinxt's `run-gates.sh` in a job beside it (its wallet gates are most of the time). On a pull
  request only the members its diff can reach run (`member-registry.py --affected`: the member and
  every member listing it as a gate sibling); main runs all. Plus the native cross-member job when
  a change touches it. `native-<member>.yml`: the
  member's matrix and sanitizer lanes, scoped by `paths:` (since 2026-11-16 a change to the
  member's docs or Markdown alone starts none, bar its THIRD-PARTY-LICENSES.md; the publisher
  holds a member to the lane run of its last change that does start one,
  `tools/test-native-lane-paths.py`); artifacts only, it NEVER commits a binary. Member
  `.github/workflows/` are GENERATED from these and run only in published repos.
- **`release-binaries.yml`** is a manual dispatch; pressing Run is the human decision rule 5
  requires. It builds every native member on every platform, installs each library through
  `tools/install-release-binaries.py` (name, object format, architecture and exports checked; a
  thin Mach-O, a fat one missing a slice, or a slice above the macOS floor refused), refreshes
  manifests, runs the gates and commits per `commit_mode` (`branch`, `pr`, `none`). The commit
  stage waits on the WHOLE matrix: one red lane discards every artifact. **`build: named`
  (2026-11-21)** builds only the lanes of the members `members` names, so one member's release
  does not queue behind every other member's builds: a `plan` job reads the rows of the
  workflow's own `include` lists through `tools/release-plan.py` (which refuses any shape it
  cannot read exactly) and twin jobs run those rows with the originals' steps, by YAML alias.
  `build: all` stays the default and runs as before. Rows are still added in place; a new JOB
  needs a place in the plan and in `tools/test-release-plan.py`, which evaluates every job's
  `if` against the conditions a full build had before.
- **The extensions site (the owner's rule, 2026-11-21): every extension the suite makes is on it**,
  for HyperXTalk and LiveCode Community 9 as well as OXT-Beyond. `lce-packages.yml` builds one
  `.lce` per extension (`tools/build-lce-packages.py`) and loads and probes each on OXT-Beyond's
  Linux server engine; on a push to main that changes any package (the build is deterministic,
  so only a real change does), its `publish` job publishes a dated pre-release (its notes name
  no author: a community effort, the owner's rule of 2026-11-28) and starts `pages.yml`, which writes the site from it. `build-lce-packages.py table`
  (a gate) refuses an extension member of the registry with no package and no `NOT_PACKAGED`
  reason, and package files the workflow's `paths:` would not notice; a member with no committed
  library yet WAITs, and a pure LCB module (`native=False`) needs none. A new extension member
  is not done until its package row is in. After each publication `published-selftests.yml` tests
  the files people download: every engine self-test over its package on five engines, and every
  package in OXT-Beyond's IDE on Windows, macOS and Linux (`tools/run-packages-in-ide.py`, since
  2026-12-27: installed, asked, in the Dictionary, there after a restart, uninstalled, installed
  anew). A library whose version names its system has `expect_windows=` and `expect_macos=` in
  its row.
- **macOS:** `macos-15` runners are arm64-only, so a plain build emits a thin dylib. sodiumxt,
  coinxt, enetxt and box2dxt build universal in one pass; torrentxt and datachannelxt use a
  two-slice lipo job. arm64 is tested natively, x86_64 under Rosetta. Unsigned, not notarized
  (accepted 2026-08-23). **The floor (2026-10-09):** every release mac lane, and the native mac
  lanes of sodiumxt, enetxt and box2dxt, build with `MACOSX_DEPLOYMENT_TARGET` 10.15 (Box2D needs
  `aligned_alloc`, new in 10.15; clang raises the arm64 slice to 11.0), and the release lanes
  assert it with the installer's `--mac-floor`. The target decides what a build imports, and dyld
  refuses a library only for a missing import, never for its tag: built with no target (so for
  the runner's 15.0), the torrentxt and datachannelxt dylibs committed before 2026-10-16 needed
  macOS 15 and enetxt's 11; that day's dispatch rebuilt all six at 10.15 and 11.0 (work plan 1.1).
- **Android (2026-11-18).** `tools/build-android.sh <member> <abi>-android` is the WHOLE recipe
  for the native members (bar gamepadxt, oscxt, midixt, aixt, lanxt, gpioxt, camxt and serialxt, which it names desktop-only, each with
  its reason) on `arm64-android`, `armv7-android`, `x86_64-android` and
  `x86-android`: the NDK revision OXT-Beyond pins, API 21 (torrentxt alone API 24 since
  2026-11-21: below it libtorrent uses a netlink socket Android 11 refuses an app, and a session
  starts paused; `--api <member>` prints a member's level, the installer's `ANDROID_API_FOR` holds
  it from both sides, and torrentxt's tests run on `android-emulator.sh start 24`; its four
  were rebuilt at API 24 that day, run 44914897842, commit d47060f, tests run on the Android 7.0
  emulator for the two x86 ABIs; on 2026-11-22 OXT-Beyond's app started a session of the
  `x86_64-android` one unpaused, listening on every address and seeding, on Android 13 and 16
  emulators, its pull request 625), libc++ inside each library, the desktop
  lanes' OpenSSL and Boost pins (`tools/test-build-android.py` compares them, and every table that
  names an Android id). The release workflow's `android` job (the `lanes` input runs it alone, or
  leaves it out) only calls it, per ABI. `install-release-binaries.py --android-check` holds each
  library to the ABI, the API floor, Android's own libraries in `DT_NEEDED` and 16 KB alignment,
  where it is built and again before it lands. Tests RUN on an Android 5.0 x86_64 emulator
  (`tools/android-emulator.sh`, through `tools/android-run.sh`, which takes a test's exit status
  from a marker line because old adb reports 0) for the two x86 ABIs only; the ARM ABIs are built,
  NOT run, and every output says which. Android is a SET in the tables that demand platforms (the
  package builder, box2dxt's packager): all four libraries or none. `docs/ANDROID.md` holds the
  status. The job first ran on 2026-11-18 (run 44379162842 from 7364c0f, `commit_mode: none`):
  all four rows green, every member's tests run on the emulator for both x86 ABIs. The same day
  run 44391791349 from 17b1f93 (green again) committed the twenty-eight libraries, commit
  5aa3ad4, and every member's `ships` row names the four ids since. An engine first loaded them
  on 2026-11-19: OXT-Beyond pinned the twenty-eight (its pull request 572) and its CI ran an app
  with the seven extensions on x86_64 emulators, each library answering ONE call; no member's
  selftest has run on an Android engine, and no `x86-android` or ARM library has been loaded by
  one. curlxt's four were rebuilt at ABI 2 on 2026-11-21 (run 44825160471, commit 02b4238, and
  for its 0.2.1 shim run 44925581646, commit a336ba5); the engine load was of its ABI 1 files.
  box3dxt's ABI 2 `x86_64-android` library answered one call in OXT-Beyond's pull request 606 app
  the same day, and its four were then rebuilt at ABI 3 (run 44914775780), which no app has
  carried. The five members that open sockets (`NETWORK_MEMBERS` in `tools/test-build-android.py`) declare
  `metadata android.permissions is "INTERNET"` in their `.lcb`, which OXT-Beyond's standalone
  builder writes into an app's manifest (observed in that app, 2026-11-19).
- **Companions (2026-11-20).** pdfxt does not build or link PDFium: each platform folder holds
  `pdfxt.<ext>` and a prebuilt `pdfium.<ext>` the shim loads at run time, from one release of
  bblanchon/pdfium-binaries pinned by SHA-256 in `pdfxt/src/pdfium.pin`. A companion cannot be
  held to the suite's floors (PDFium's are its builders': macOS 13, Android API 23, glibc 2.16),
  so it is held to the pin instead, in every place a library moves: the member's CMake and
  packager, `install-release-binaries.py` (`COMPANIONS`), `check-binary-freshness.py` (the
  row's `companions` key) and `build-android.sh` (`companion_of`). Both files or neither; the
  companion byte for byte, never stripped. `test-build-android.py` holds the three tables
  together. A device test that could run only part of itself prints `XTALK_TEST_PARTIAL:` and
  `build-android.sh`'s last line then says "passed IN PART". The first release dispatch to land
  a companion, pdfxt's (run 44990932105, commit c7acd39, 2026-11-22), installed ten pairs through
  the installer's companion check, each `pdfium.<ext>` the pinned file byte for byte; its Android
  job tested the x86 pairs on the Android 5.0 emulator, so there they passed IN PART, as designed:
  the full Android test is pdfxt's own lane's, on Android 6.0. **A BUILT companion
  (2026-11-30)** is the other kind: mssqlxt's `freetds.<ext>` is FreeTDS built from its pinned
  commit by the member's own CMake, so it is held to everything the shim is (floors, stripping,
  `--android-check`, the manylinux and mac births), not to a hash: `BUILT_COMPANIONS` in the
  installer, `built_companions` in the freshness row, the release rows' `companion` key, and
  `companion_of` in `build-android.sh` (which strips it, unlike a pinned one). Both files or
  neither, as for pdfxt.
- **History.** Run 12 (2026-08-27) was the first dispatch to reach its commit stage; runs 5, 10 and
  11 died on a missing Perl module, 70 leaked ENet symbols in enetxt's mac dylib, and a commit
  allowlist `[a-z]+xt` that could not match box2dxt. Every native member's CURRENT binaries come
  from the 2026-10-16 dispatch (run 38837804799 from fac0257, commit e7300f5: the 64-bit Linux
  rows at glibc 2.28 and every mac slice at 10.15 and 11.0), bar the x86-linux rows it left
  unchanged, and from the 2026-11-07 dispatch (run 42338859619 from 32600af, commit 059adc7), which
  rebuilt every file whose sources or pins had moved: sodiumxt on all six rows at libsodium 1.0.22,
  torrentxt's and datachannelxt's 64-bit Linux and mac rows at OpenSSL 3.5.9, and the Windows DLLs
  the MSVC lanes do not build byte-identically (its commit message lists each verdict). Their
  `x86_64-win32` DLLs first met an engine on 2026-11-14, as the built-in extensions of
  OXT-Beyond 0.2.8-dp.1 on the Windows machine (hashed there: five the 2026-11-07 builds, coinxt's
  the 2026-10-16 one): the preflight LOADED all six at their ABIs and the suite paste ran
  2983/0/8 twice in one launch, both loopbacks completing (runbook section 8). The committed
  64-bit Linux files are loaded at every package build (`lce-packages.yml`), and the mac and ARM
  Linux ones first met an engine on 2026-12-27, from the published packages in OXT-Beyond
  0.2.10's IDE (section 8 again): one call each. No engine has loaded the 32-bit files yet.
  Since the 2026-12-25 dispatch (run 51847472751 from 64dc15e, commit bd6d885) enetxt's and
  box2dxt's Windows DLLs link the C runtime statically and import only Windows' own, and
  torrentxt's mac dylib takes `net/route.h` from the SDK (its rebuilt torrentxt DLLs were put
  back, as nothing in them had changed); all three answered one call in that IDE too, and for
  more are verified statically; need an OXT pass. The older records below are of the 2026-09-12
  dispatch's (run 34657390798 from 0f17ab5, commit 421bab3). Its `x86_64-win32` builds first
  met an engine on 2026-09-24: the D-23 suite paste loaded all six and ran every member's sections (runbook section 8), on a 64-bit OXT by the maintainer's
  account (given 2026-09-26), and again on 2026-09-25 on that machine (the builds INFERRED the
  same: nothing newer is committed, and torrentxt's 997-byte refusals pass). Their
  `x86_64-linux` builds (sodiumxt's and box2dxt's still run 12's) first met an engine on the
  record on 2026-09-25: the same paste ran green (2672/0/10) on 64-bit Kubuntu 24.04 with "the
  latest builds" and "the latest" OXT, by the maintainer's account (torrentxt's 997-byte
  refusals agree: no committed Linux build before 421bab3 carries that cap; the OXT version and
  library versions not recorded), and again on 2026-09-26 on that machine by the same account (the
  batch paste, 2876/0/10). The same day the preflight's first Linux run (presumably that machine,
  not stated) LOADED all six at their ABIs and printed what those runs did not: OXT 9.7.0-dp-1,
  and libsodium 1.0.20, enet 1.3.18 and libdatachannel v0.24.5, the tree's Linux pins (runbook
  section 8). That evening the Windows machine, the same one by the maintainer's account, ran
  the preflight (all six LOADED at their ABIs on OXT 9.6.3) and the batch paste twice in one
  launch (2857/2/10, the loopbacks stalled). No engine loaded that dispatch's 32-bit
  (`x86-win32`, `x86-linux`) or mac builds. The Windows DLLs carry libsodium 1.0.22 (D-08) and
  libtorrent 2.1.1, not the versions pinned for the other platforms, and the 2026-09-24 runs
  exercised both
  by the maintainer's account, the later Windows runs by that inference; the 2026-09-26
  preflight READ libsodium's (`libsodium 1.0.22`), and no report prints libtorrent's.

## Member repositories and publishing

- **`tools/member-registry.py` is the one table** (name, repository, native lane, gate siblings
  closed by hand). `tools/sync-member-workflows.py` and `tools/sync-member-readmes.py` derive each
  member's workflows and the generated block of its README from it (both `--check`s are gates).
- **`tools/check-member-standalone.py`** keeps every member ready to stand alone: the kit present
  (README.md, LICENSE, CLAUDE.md, .gitignore, `tools/run-gates.sh`); no markdown link that climbs
  out of the member, and no tool that does except through `sibling()` (`XTALK_SIBLINGS`,
  `XTALK_SIBLING_<NAME>`; `XTALK_REQUIRE_SIBLINGS=1` turns a sibling-absent skip into a failure);
  no gate file its `run-gates.sh` never names; registry and tree in agreement.
- **A departing member takes its ROWS with it**: archivext's exit left thirteen suite gates red, and
  `docs/MEMBER-REPO-SPLIT.md` lists every registry. Only this repository can run the carried-block
  drift gates, embed freshness, cross-library names, cross-member call gates and coverage ratchet.
- **Publishing (D-22, 2026-09-22).** When `suite gates` goes green on `main`, `publish-members.yml`
  runs `tools/publish-members.py`: the first-parent commits that changed `<member>/` are replayed
  onto that member's repository, fast-forward only, each stamped `Suite-Commit: <sha>`, and that
  trailer is the publisher's ENTIRE state. Adoption is an explicit dispatch input; commits the
  suite did not write are refused until ported (`publish-members.py port <member>` stamps
  `Mirror-Commit:`) or accepted; a member whose native lane is red on its last change is held back.
  Generated member CI checks its gate siblings out of the suite at the newest `Suite-Commit:`
  (pulling them from the sibling repositories would have failed five of the eleven).
- **The first real adoption, 2026-09-23, was refused on all eleven**: the token could read
  everything and push nowhere, and the plan run looked healthy because reading a public repository
  needs no token. `--check-push` now tests the credentials with a dry-run push that sends nothing,
  and a refusal names its cause (credentials, workflow files, branch protection, a moved
  repository). The same day, run 3 attempt 2 adopted and published all eleven (16:11 UTC). Re-run
  on an automatic run replays its empty inputs and never adopts; use the Run workflow form.
- The `git subtree split` procedure this replaced could never have run (it shares no history with
  the destination); `tools/test-publish-members.py` tests no-force-push where a race can happen,
  injecting one with a `git` shim on PATH.

## Docs and git

Member docs live in `<member>/docs/` and cite member-root-relative paths (true in the published
repository); member markdown never links out with `../`, so it names a suite doc in plain text or
by absolute URL. Suite docs live in `docs/`, indexed by `docs/README.md`. Dated records keep their
original path spellings.

Develop on a per-task branch, commit there, and open a draft PR if none exists. Match the
surrounding style: this codebase comments the WHY, densely. A member's `CLAUDE.md` may add stricter
rules; inside that member it wins.
