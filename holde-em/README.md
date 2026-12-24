# holde-em

**Serverless online no-limit Texas Hold'em for OpenXTalk (OXT) and the xTalk family**
(also LiveCode 9.6.3+). No accounts, no server: players meet over the BitTorrent DHT,
every action lives in a signed, hash-chained transcript, and the deal runs on a
security ladder that tops out at a **ristretto255 mental-poker shuffle**, where nobody,
not even the table host, can see a card they are not entitled to, and every completed
hand is verifiable after the fact.

![A showdown against the computer: the five cards that win stay bright, and the status line says who won and with what](docs/table.png)

> **The residual risk (spec 2):** at Level 2 the deal is fair and the ledger is honest
> even against a cheating majority at the wire level, but *nothing* here stops two
> humans exchanging screenshots. Real value makes that threat profitable. Read
> [holdem-spec.md](holdem-spec.md) section 13 before attaching value.

| Extension | Provides |
|---|---|
| [TorrentXT](https://github.com/SethMorrowSoftware/TorrentXT) | rp1 peer messaging and DHT rendezvous (the table code, tagged with its protocol, IS the invite) |
| [SodiumXT](https://github.com/SethMorrowSoftware/SodiumXT) | identities, sealing, commitments, randomness, and the ristretto255 surface (ABI 8, plus ABI 9 for DLEQ and the batch step) |
| [OnionXT](https://github.com/SethMorrowSoftware/OnionXT) | optional onion tables and onion-hosted deck oracles; CARRIED inside the stack, so only a local tor daemon is needed |

## Running it

The whole game is one paste-and-run stack that builds its own table and draws its own
cards and chips; playing the computer, or passing one screen around, needs no extension
and no file beside it.

1. **Install [OpenXTalk](https://openxtalk.org) (OXT).** In
   [OXT-Beyond](https://github.com/SethMorrowSoftware/OpenXTalk-Beyond) every extension below
   is already built in (TorrentXT, SodiumXT and OnionXT load when the IDE starts), so step
   4 needs nothing installed there.
2. **Paste the stack.** `File > New Mainstack`, then `Object > Stack Script`; paste all
   of [`src/holdem.livecodescript`](src/holdem.livecodescript) and apply.
3. **Close the stack window and reopen it.** Reopening builds the table (1024x640) and
   opens on the menu: **Play the computer**, **Pass and play** (people take every seat on
   this screen), **Play online**, **How to play** and **Settings**. Close the window when
   done: that stops the session and cancels this stack's timers.
4. **For online play** in other OXT builds, install **TorrentXT**
   (`org.openxtalk.library.torrent`) and **SodiumXT** (`org.openxtalk.library.sodium`) via
   `Tools > Extension Manager`. Onion tables need a locally running **tor** daemon (SOCKS
   9050, control 9051) everywhere, OXT-Beyond included. Every dependency is probed at its
   point of use and fails closed with a readable reason.
5. **The self-test rides in the same stack:** `heRunSelftest` in the message box for
   the report panel, or `heSelfTest()` for the same report as a value.

## Putting it on a web site

The web version is a folder that is copied to a web site: about 14 MB for a player to load
the first time. The site needs https and PHP 7 or newer, as any shared hosting has; there is
no database and nothing to configure.

1. In an [OXT-Beyond](https://github.com/SethMorrowSoftware/OpenXTalk-Beyond) IDE (0.2.9 or
   newer) with this stack saved and open, run the command in
   [`web/build-web.livecodescript`](web/build-web.livecodescript); its header says how.
2. `python3 web/make-site.py BUILT SITE --zip holdem-web.zip` puts the page, the engine and
   the table server into one folder.
3. Copy the folder to the site and open `table.php` there once: it tests itself and says
   what is wrong when something is. Then open the folder's own address and play.

The players of a table meet at [`web/table.php`](web/table.php) and then connect to each
other directly; where a network does not allow that, the same script passes the game's
messages along. It never sees a card: hands are sealed to their players and every message is
signed before it leaves a computer. It does see the players' internet addresses and when they
play, as any web server does, and players who are connected directly see each other's. The
host's own page is the table, so it has to stay open. A desktop copy uses
`https://openxtalk.org/holdem/` unless the stack's `uHeWebHome` names another folder.

## What it does

- **A table you can read (v0.26.0).** Cards are dealt, turned and folded, chips slide to
  the pot and on to the winners, your best hand so far is named beside your cards, and
  each result says who won and with what. Settings hold the deck (plain, four colours, or
  Kenney's classic art when `assets/cards` is beside the stack), moving cards, sounds, deal
  speed, and whether the next hand waits for a press.
- **Keys:** F fold, C check or call, R or Return bet or raise, the arrows change the bet,
  Space deals or shows your cards, Esc closes a panel. All-in has no key, on purpose.
- **Play the computer (v0.25.7).** You take seat 1 and the computer plays the rest: a
  plain sparring partner (hand strength, pot odds, a little aggression and the odd
  bluff), whose cards stay face down until a showdown. Its moves go through the same
  betting engine as a click, so the transcript and History are a hotseat game's.
- **Pass and play, 2-6 seats** (the docs' "hotseat"). Cards stay face down until the
  player to act asks for them. Settings: opening chips, SB/BB, ante, seats, the blind
  schedule (fixed, every N hands, or every M minutes) and deal speed. Hands play at a
  dealing pace (`kHeStreetRevealMs`, `kHeRunoutStepMs`, `kHeShowdownHoldMs`,
  `kHeNextHandDelayMs`). With SodiumXT present, hands deal from the **Level 0 committed
  keyed-stream shuffle** (spec 7.1), falling back to a labelled practice PRNG. In
  hotseat one node holds every seed, so the deal is tamper-evident, not unstackable;
  online tables use per-player seeds committed before any reveal.
- **History** shows every hand, folded from the transcript and re-verified with two
  audits (the settlement, and the deal for Level 0), online chains included; **Copy
  transcript** exports the raw record.
- **Play online** (TorrentXT + SodiumXT): Create or Join; your own seat is always at the
  bottom of your screen ([a three-player table](docs/online.png)); signed admission; sealed
  hole delivery; verified settles and co-signed receipts; street checkpoints;
  show/muck; host election when the host goes silent.
- **A turn clock (v0.27.0).** The host picks 15, 30 or 60 seconds a turn, and each player
  has 30 seconds of extra time once a hand. The countdown is on the plate of whoever is to
  act, and large beside your own buttons. Time up checks when that is free and folds when it
  is not; two misses in a row sit a player out until they press **Sit back in**.
- **Players who drop out do not stop the table (v0.27.0).** After 20 seconds of silence a
  seat reads "No connection". When the hand needs something from a computer that is gone, it
  waits 30 seconds, says whom for, and goes on: a hand everybody else folded is paid, any
  other is called off and every bet goes back. The next hand is dealt without them, and they
  can sit back in when they return. New players can join between hands, and a table with too
  few players waits instead of ending.
- **In a web browser (v0.28.0).** The whole game runs in a page, with nothing to install,
  and so do online tables: the host's invite is a link that sits a friend down, browsers
  and desktop copies share a table, and a page that is loaded again gets its seat and its
  cards back ([one table in a browser window and on a phone-sized page](docs/web.png)).
  [Putting it on a web site](#putting-it-on-a-web-site) takes one folder and PHP.
- **Onion tables** with a deterministic address (the invite survives a host restart)
  and bounded auto-redial on stream loss.
- **"Host only deals"** (Level 1): the same stack deals as a non-playing oracle.
- **Level 2** (spec 7.3-7.4): the ristretto255 mask/unmask machine with void-and-audit,
  five scripted cheater bots (spec 12.4), Chaum-Pedersen DLEQ proofs, and a batched
  mask step (4 FFI crossings per step on ABI 9).

The math is backed by `tools/logic-fuzz.py`, which checks the logic against
*independently written* references: the evaluator exhaustively over all 2,598,960
five-card hands (exactly 7462 classes), and side pots and whole games (chip
conservation, no negative stacks, termination) over ~90k fuzzed configs, including the
dead-button rule.

## Status

**v0.28.1 (harness 52), 2026-12-24.** Two fixes to v0.28.0: a key pressed with Control,
Command or Alt held no longer plays (Control-C called), and a host who closes the desktop
window tells a web table's server, so the players hear it at once. Run the same day on the
same Linux machine, the self-test at **1230/0/5** again.

**v0.28.0 (harness 52), 2026-12-24.** The web version, and tables between browsers and
desktop copies. The wire is v0.27.0's (table protocol 3), so the two play together over the
older transports. Run on OXT-Beyond 0.2.9 on Linux: the self-test read **1230/0/5**, section
29 (the web transport) included; and in Chromium, at a desktop's and at a phone's size, whole
hands among browsers and a desktop copy, connected directly and by the server alone, with
players and pages leaving and coming back. All of that was ONE machine and PHP's own test
server. Not run: Safari and Firefox, a real phone, two networks, and a real web host:
verified statically; needs an OXT pass.

**v0.27.0 (harness 51), 2026-12-23.** The turn clock is shown, the host chooses its length,
and a table goes on without a player who has gone. The wire changed (table protocol 3), so
everybody at a table needs this version; an older one is refused by name at the invite. Run
that day on OXT-Beyond 0.2.9 on Linux (a virtual display): the self-test read **1174/0/5**,
sections 27 and 28 (the clocks, and players who lose the connection) included; and online
tables among three copies on ONE machine, with a player left idle and with a player, a
dealer and the host each cut off in the middle of a hand, played on as described above. Not
run: Windows and macOS, two machines, and Tor: verified statically; needs an OXT pass.

**v0.26.0 (harness 50), 2026-12-23.** The table, the menus and the card art are new; the
rules, the wire (table protocol 2) and the transcript are v0.25.7's. Run that day on
OXT-Beyond 0.2.9 on Linux (a virtual display): the self-test read **1072/0/5**, section
26 (the table) included; games against the computer, a six-player pass-and-play hand to
its showdown, every setting, and a table saved in the middle of a hand and reopened (the
web player ran a computer hand and the self-test too, 1071/0/6 without TorrentXT); and
three online games played to a winner between two copies on ONE machine over TorrentXT,
checks, calls, all-ins and a split pot among them, whose records History replayed and
verified. A v0.25.7 copy also joined its table, and both settled the same two hands. Not
run: Windows and macOS, the sounds by ear, and two machines: verified
statically; needs an OXT pass.

**v0.25.7 (harness 49), 2026-10-21.** Play vs computer, face-down card backs and the result in
words ran on an engine on Windows (OXT-Beyond 9.7.1, through its MCP bridge): nine bot hands
dealt and settled with the chips conserved, and the prebuilt stack OXT-Beyond ships opened with
no `assets` folder and drew its carried card art. On 2026-11-14 the self-test ran green on
OXT-Beyond 0.2.8-dp.1 (Windows) with only its built-in extensions: **960/0/5** at harness 49,
the computer opponents' section 25 included, the five live legs skipped by name. OXT-Beyond's
Learn no longer carries a prebuilt copy (it left in 0.2.7-rc.6.12); paste the script as below.
The rest below is unchanged from v0.25.6.

**v0.25.6 (harness 48).** The folded harness is engine-green at v0.25.6 (harness 48):
**929/0** on 2026-09-26 (in the suite paste, on Linux and then on Windows), every section
green, with the five
live legs skipped by name. So v0.25.6's wire change (every act names its turn, every stand
and sit-return the seat's next sit-out mark, and one sender predicate serves the table and
History alike; then table protocol 2, so a table mixing v0.25.6 with an older holde-em is
refused at the invite and the handshake with the reason in words, History replaying the
board order, the applied settle and the timeout rules the table applies, one dealLevel per
hand and one key per seat; then, once a hand is open, no host re-sit or move, only a late
joiner into an empty seat the hand did not deal, whom History now seats on the stack the
table gave it) has run on an engine through its harness pins, on one machine through
simulated wires. Before it, 751/0 at v0.25.5 (harness 47) on 2026-09-25, on Linux and on
Windows, where v0.25.4's hex-compare and near-integer fixes and v0.25.5's canonical wire
indices (a position, seat, count or hand number is checked as text and counted by walking
its range, and a per-hand wire must name the open hand) first ran through their pins; and
721/0 at v0.25.3 (harness 45) on 2026-09-24, Windows. In the standalone stack, in played
hands and between machines these fixes are verified statically; needs an OXT pass. Invites
name their protocol since then (`p3:<code>` today), and a build refuses another protocol's.
The first two-machine 2d contact was 2026-08-27, at v0.25.2.
[CLAUDE.md](CLAUDE.md) carries the full evidence ledger.
Anything visual, timed or multi-machine is "verified statically; needs an OXT pass"
until a person confirms it. **Honestly: no played hand deals on Level 2 yet.** The
wiring and the 4f deal-time check are open, and the Phase 5 hostile review and soak are
human work.

| Phase (milestone) | Built | Engine evidence | Exit still owed |
|---|---|---|---|
| 1 hotseat (M0) | evaluator, betting and side pots, deal, table UI, harness; 1d card and chip movement v0.26.0 | harness green folded; six-seat hotseat session of four hands, 2026-09-26 (the table before v0.26.0); v0.26.0's table on Linux, 2026-12-23 | a person's eye on v0.26.0's table on Windows and macOS |
| 2 online (M1) | 2a identity (BEP44 profiles not built); 2b-2d v0.17.0; 2e v0.18.0, v0.21.0, v0.23.0 (corrected v0.24.0); 2f onion v0.20.0 | headless slices green folded; first two-machine 2d contact 2026-08-27 dealt under the lobby overlay; three whole games between two copies on one machine 2026-12-23; the turn clock and players cut off mid-hand among three copies there the same day (v0.27.0); web tables among browsers and desktop copies on one machine (v0.28.0) | multi-machine rp1 session, timed liveness session, two-machine tor session with a redial |
| 3 oracle (M2) | v0.21.0 | oracle section green folded | three-machine round, oracle killed mid-hand |
| Workstream U | SodiumXT ABI 8 and 9 (2026-08-15) | ran 2026-08-17 (Windows) and 2026-08-18 (Linux) | none |
| 4 mental poker (M3) | 4a-4c v0.19.0, 4d/4e v0.22.0, batch step v0.25.0 | sections 16 and 19 green folded 2026-08-17; batch path 2026-08-24 | played-hand wiring, 4f, 6-max Level 2 sessions |
| 5 hardening (M4) | DLEQ v0.22.0 | a wrong unmask refused and named, 2026-08-17 | hostile review by a non-author, and a soak |

Open work is tracked in the suite's docs/WORK-PLAN.md.

## Development

```sh
bash tools/run-gates.sh                 # the whole gate list, in order
python3 tools/check-livecodescript.py   # the static gate: after EVERY script edit
python3 tools/check-script-vectors.py   # the harness itself, run headlessly
```

`tools/run-gates.sh` is the one list: the static gate, the docs and table-layout gates,
seven KAT mirrors, the independent fuzz, and the execution gate, which runs the shipped
stack's harness sections through the family's interpreter (compiling still needs an
engine). CI is the generated `.github/workflows/gates.yml`, and the suite runs the same
script.

## Documentation

- [holdem-spec.md](holdem-spec.md): the design contract (threat model, deal ladder,
  transcript, settlement receipts, non-goals). The source and the KAT tools cite it by
  name and section number, which is why the documents live at the member root.
- [CLAUDE.md](CLAUDE.md): the engineering playbook, layer contracts and evidence ledger.
- [assets/cards/NOTICE.md](assets/cards/NOTICE.md) and
  [assets/sounds/NOTICE.md](assets/sounds/NOTICE.md): licensing for the vendored art
  and audio.
- The suite index:
  [docs/README.md](https://github.com/SethMorrowSoftware/xtalk-suite/blob/main/docs/README.md).

<!-- ==== SUITE RELATIONSHIP BEGIN (generated by tools/sync-member-readmes.py in the xTalk suite from tools/member-registry.py and the carried-copy registries; do not edit inside the markers) ==== -->

## Relationship to the xTalk suite

holde-em is developed in the **xTalk suite** monorepo at https://github.com/SethMorrowSoftware/xtalk-suite, as its
`holde-em/` member, and PUBLISHED from there into this repository,
https://github.com/SethMorrowSoftware/hold-em: once a change lands on the suite's `main` and
the suite's gates pass, the suite's `tools/publish-members.py` replays it
here as a commit carrying a `Suite-Commit:` trailer that names the suite
commit it came from. The suite is the source of truth; this repository is
its published copy, one commit for each change to `holde-em/` that landed on
the suite's `main`.

**Contributing.** Please open issues and pull requests at the suite. A pull
request opened here is not lost - the suite brings it home with
`python3 tools/publish-members.py port holde-em --ref pull/<n>/head`, keeping its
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

- `../riptide` from https://github.com/SethMorrowSoftware/RipTide - `tools/check-demo-boot.py` and `tools/riptide_reference.py`, which `tools/check-script-vectors.py` drives the stack through.
- `../nostrxt` from https://github.com/SethMorrowSoftware/NostrXT - what riptide's runner loads at import time.
- `../coinxt` from https://github.com/SethMorrowSoftware/CoinXT - what riptide's runner loads at import time.

Clone them beside this checkout under exactly those directory names
(and keep this checkout named `holde-em`), or point `XTALK_SIBLINGS` at a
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

- Sibling libraries embedded by the suite's `tools/sync-demo-embeds.py` (the copy is the shipped file; the master is the sibling's `src/`):
  - `src/holdem.livecodescript` carries `onionxt/src/onionxt.livecodescript` from https://github.com/SethMorrowSoftware/OnionXT.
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
