# Work plan: what each member still needs

**The single LIVE list of open work for the suite**, per member and suite-wide.
Last re-audited 2026-09-23: every member was reviewed against its own tree (code,
tests, committed binaries, git history) at `e3d2496`, and the list was refreshed the
same day, after the docs consolidation closed its doc-fix items. The open items that
consolidation's review and repair passes found were added 2026-09-24, each checked
against the tree first. The same day a headless pass (suite PR #144) closed most of
the rows blocked by nothing, deleting each here as it landed, and added the rows its
work turned up (torrentxt #18-#20, box2dxt #10-#11, riptide #8, nocloud #6). The
suite paste's card look (owner decision D-23, 2026-09-24) added suite-wide #13-#14,
suite engine #8 and riptide engine #10. That paste's first engine run, the same day
(Windows, 2620/5/3; runbook section 8), closed box2dxt coding #10 and the Windows
half of box2dxt engine #1, ran the Windows paste half of suite engine #1 and part of
suite engine #8, and added suite-wide #15, suite engine #9 and riptide engine #11.
Its second run that evening (2623/2/3, riptide's two fixes in) closed riptide engine
#2 and #11. The third (2623/2/10, the board review's fixes in) named the engine's
comparison rule and closed suite engine #10; reading that rule in the engine source
added suite-wide #18-#19, suite engine #11, coinxt #8 and riptide #9; the sites
that reading found were fixed the same day (engine note 2.11; holde-em v0.25.4),
and the holde-em fix turned up holde-em #11-#12, closed the same day at v0.25.5,
whose own sweep added holde-em #13-#15. A fourth run, the D-23 paste's first on
Linux (2026-09-25, 2672/0/10, the paste as at `f1346e0` by its version lines;
runbook section 8; 64-bit Kubuntu 24.04 with the committed `x86_64-linux` builds
by the maintainer's account), read riptide's third probe line exactly as the
engine source predicts and closed suite engine #11; it closed box2dxt engine #1
and, on that account of its bitness and builds, sodiumxt engine #3 and torrentxt
engine #1; it ran the Linux paste half of suite engine #1 and more of #8, narrowed
#9 (the paste's loopbacks completed there), and narrowed holde-em engine #1. The
maintainer's answers (2026-09-26) added that the Linux report came from Copy
results and from a SECOND Run all in that launch, TorrentXT installed, which
closed riptide engine #10 and narrowed suite engine #8; that neither machine ran
the preflight; and that both engines are 64-bit, so every Windows run loaded the
`x86_64-win32` DLLs, which narrowed sodiumxt engine #1 to the 32-bit DLL and
`sxVersion()`. A fifth reported run, on that Windows machine the same day
(2653/2/10), read riptide's third probe line exactly as Linux did (engine note
2.10's constant and the two items of 2.11 that line probes are now OBSERVED on
Windows too) and stalled both loopbacks a fourth time (suite engine #9).
A batch of headless work from 2026-09-25 and 09-26, integrated on 2026-09-26,
closed suite-wide #14 (the paste's headless `--full` run, runbook 3.2: no
fold-level fault), #15 (the itemDelimiter premise, reworded to engine note 2.3's
answer), #16 (the paste gives back exactly the ENet holds it took, and
calls `dcCleanup` only while it holds a `dcInit` of its own), #17 (the board's
stamp derived from its build), #18 (the family checker's check 23) and #19 (the
family interpreter refuses a comparison the engine answers differently);
holde-em #13-#15 at v0.25.6 / harness 48, and the rows its review, fix pass and
round 2 found and closed in the same two days (row 16's History rules, a second
dealLevel in one hand, the dealer seat re-sat mid-hand, History's late joiner;
table protocol 2 refuses a mixed-version table by name); riptide #9 at 0.13.0;
coinxt #8; nocloud #6 and torrentxt #18 (case-exact QuickShare routes); and
enetxt #3 (the freshness gate reads every Windows DLL's ABI, through MSVC's
guard frame where the shim has one, hardened by its review). Its workers and
reviewers added suite-wide #20-#23, enetxt #4, datachannelxt #8-#9, torrentxt
#21, coinxt #9-#12, riptide #10-#12 and holde-em #17, each checked against the
tree first. None of that batch has met an engine: every script change in it is
verified statically; needs an OXT pass (the checker, the interpreter and the
freshness gate are headless tools, held by their own fixtures). Its paste
first ran on 2026-09-26, on Linux (2876/0/10; runbook section 8): the batch's
harness pins green and riptide's fourth probe line read (#22), which added #26.
So what the paste carries has now run there: #16's counted ENet and
DataChannel holds and #17's derived stamp in the core, holde-em #13-#15 and the rows after them
through its harness on one machine, and riptide #9's and coinxt #8's library
halves. What it does not carry (the demos, coin-wallet, nocloud and
torrent-quickshare's routes) keeps the label above; Windows ran the paste
that evening (below).
The same day the preflight had its first Linux run (six LOADED at their
ABIs on OXT 9.7.0-dp-1, and the first versions of the members' bound libraries
an engine has printed into this tree: runbook section 8), which ran suite
engine #1's Linux preflight half, and a second report of the batch paste read
the first one line for line (probe 4 the same twice on one machine, presumably
the same one: not stated), on its launch's on-open Run all, its only one, where
the first report was a second (by the maintainer's account, given later that
day, as box2dxt's joint handles had INFERRED; runbook section 8).
That evening the Windows machine of 2026-09-24 and 2026-09-25 ran what the
runbook asked of it (by the maintainer's account: the same machine, a fresh
stack, and both paste runs in ONE launch; runbook section 8). Its preflight
LOADED all six at their ABIs on OXT 9.6.3 and read `libsodium 1.0.22`, and
with the batch paste on Windows that closed suite engine #1. The paste ran
twice, the launch's on-open Run all and a second one, 2857/2/10 each: every
member header as on Linux (holde-em's harness 48, riptide 0.13.0 and coinxt's
row #8 lines green on Windows too), riptide's fourth probe line identical to
Linux's (#22: all six items now read on both engines, and they agree), the
counted holds and the derived stamp on Windows, and both loopbacks stalled
again (suite engine #9). Standalone, `enet-selftest` ran 68/0/0 with its
async loopback complete, which closed enetxt engine #1, and the
`datachannel-loopback` demo "seems to work as intended", by the maintainer's
account (not itemised, so datachannelxt engine #1 stays open). The standalone holde-em
stack then ran `heRunSelftest` 929/0/5 green and a six-seat hotseat session of four hands,
the flat table looking right by the maintainer's account, whose transcript
`tools/fold-kat.py` now holds and re-derives: that closed holde-em engine #1 and #2 and
added #10 (the sprite-card table); the counted-holds re-run of `enet-selftest` is enetxt
engine #7.
On 2026-11-14 OXT-Beyond 0.2.8-dp.1 on Windows (Seth's PC, driven through its
xTalk MCP Bridge, every extension its built-in copy) gave the 2026-11-07 dispatch's
`x86_64-win32` DLLs, and coinxt's of 2026-10-16, their first engine load (hashed on
the machine): the preflight LOADED all six at their ABIs, and the paste at d859d3d
ran 2983/0/8 on open and again in the same launch, both loopbacks COMPLETING on
Windows for the first time on the pump's new clock, with the timing notes back from
both runs (the first tick 48.9 s and 33.8 s after the arm, behind 1342 and 964 IDE
timers; runbook 5.5). That closed suite engine #9.
On 2026-12-05 an audit of OXT-Beyond's engine ran runbook row P on its 0.2.7 and
0.2.8-dp.4 Linux engines: (a) promoted engine note 2.4, and (b) showed the engine
short-circuits `and` and `or`, which rewrote engine note 2.5, closed box2dxt coding
#12 (the Kit's guards hold as written) and the P(b) half of nostrxt #8, and added
suite-wide #35 (the family interpreter does not short-circuit), which the same day
closed: `p_and` and `p_or` pass over the right operand once the left decides, pinned
by coinxt's tier-0 `check_interp_short_circuit`, whose marked rows the old model
failed; every member's execution gates gave the answers they gave before.

Where the rest lives: each engine leg's full green criterion, and the labels it flips,
is its numbered row in [OXT-PASS-RUNBOOK.md](OXT-PASS-RUNBOOK.md) section 1.2 (this
plan cites the row); owner decisions are in [OPEN-DECISIONS.md](OPEN-DECISIONS.md);
closed results are in each member's `CLAUDE.md` evidence ledger and runbook section 8;
engine behaviour is in [OXT-ENGINE-NOTES.md](OXT-ENGINE-NOTES.md).

**The rule.** When an item closes, delete it here in the same change, and record the
result at its primary source (the member's ledger, the runbook). Re-read the tree,
not the entry: descriptions rot and checks do not, so work that turns a description
into a check ranks above work that re-describes. This document claims no engine
result. Every "engine-proven" below quotes a dated record already in the tree.

## How to read it

- **Size:** S = hours, M = a day or two, L = a multi-day workstream.
- **Blocked by:** `none`; `D-xx` (a decision in OPEN-DECISIONS) or `owner` (a call
  with no brief yet); `dispatch` (a `release-binaries.yml` run, which suite rule 5
  reserves for a person); `engine` (waits on an engine finding).
- **Where** uses the runbook's session types: S1 one machine, no daemon; S2 one
  machine plus tor; S3 two machines; S4 two machines plus tor; S5 a Mac, or a Windows
  box (32-bit engines too). Beyond those: NET internet only (a public relay, testnet
  coins, a real swarm); 2NET two machines on different networks; 3M three machines;
  PERSON a human judgement (a review, a feel pass).
- Each member has a **Coding** table (work in this tree) and an **Engine** table (a
  run). The engine table's Row column is the runbook row; `-` means no row exists yet.
- **Numbers are stable.** A closed row is deleted and its number is never reused, so
  a table can have gaps: rows cite each other ("1.2 #2", "2.2 coding #3").

## At a glance

| Member | Latest dated engine record | Headless work open | Engine work open | Needs |
|---|---|---|---|---|
| sodiumxt | `sxSelfTest()` 106/106 in the suite paste on Linux, 2026-09-25 (again 2026-09-26), on the `x86_64-linux` file (run 12's) by the maintainer's account (the ABI-10 ChaCha20 section's first recorded Linux run), and on Windows, 2026-09-24 to 09-26, on the `x86_64-win32` MSVC DLL by the maintainer's account (64-bit; the 2026-09-12 build's first engine load; the 2026-09-26 Windows preflight read its `libsodium 1.0.22`) | only optional: the unbound length accessors | the 32-bit MSVC DLL; its section of the paste on a Mac; 32-bit Linux; the demo | S1, S5 |
| torrentxt | harness 106/106 in the suite paste on Linux, 2026-09-25 (again 2026-09-26), the 2026-09-12 `x86_64-linux` build's first engine load by the maintainer's account (the 996-byte caps included, which agree), and on Windows, 2026-09-24 to 09-26, on the 2026-09-12 `x86_64-win32` build by the maintainer's account (64-bit; its first engine load, and libtorrent 2.1.1's first recorded Windows run; the 09-25 and 09-26 builds INFERRED the same); 101/101 on 2026-08-17, 08-20 and 08-24 | ABI 12 alert codes; Windows libtorrent pin; the shim's btih hex check; Windows short names past the dotfile guard (#22) | the 32-bit rows (row 47); demo re-opens; Tor toggle and #31-#33; closing-pass C/D; a real swarm | S1-S5, NET |
| enetxt | folded 34/34 and the paste's live loopback COMPLETED, Linux, 2026-09-25 and 09-26, on the 2026-09-12 `x86_64-linux` build by the maintainer's account; folded 34/34 on the 2026-09-12 `x86_64-win32` DLL, Windows, 2026-09-24 to 09-26 (the paste's loopback stalled there all six times, 5.5); folded with the loopback 50/0 and the loopback COMPLETED on Windows, 2026-11-14, on the 2026-11-07 `x86_64-win32` DLL (OXT-Beyond 0.2.8-dp.1, twice in one launch), where the standalone `enet-selftest` ran 68/0/0 with its async loopback COMPLETE on 2026-09-26 (presumably that DLL); async loopback 2026-08-13 | the second pump chain a mid-run Re-run leaves (#5) | the standalone re-run with its counted holds (#7); leg B and the LAN chat on two machines; internet chat; Mac | S1, S3, 2NET, S5 |
| datachannelxt | folded 39/39 and the paste's live loopback COMPLETED, Linux, 2026-09-25 and 09-26, on the 2026-09-12 `x86_64-linux` build by the maintainer's account; folded 39/39 on the 2026-09-12 `x86_64-win32` DLL, Windows, 2026-09-24 to 09-26 (the paste's loopback stalled there all six times, 5.5); folded with the loopback 56/0 and the loopback COMPLETED on Windows, 2026-11-14, on the 2026-11-07 `x86_64-win32` DLL (OXT-Beyond 0.2.8-dp.1, twice in one launch); standalone async loopback 2026-08-15; the loopback demo "seems to work as intended", Windows, 2026-09-26, by the maintainer's account (not itemised) | the process-wide `dcCleanup` (owner, then dispatch), and its script half, the windows that call it with no hold (#10); owner calls: the Windows OpenSSL pin and notice, the legacy shim removal | the loopback demo's itemised record; leg E; two-network call; browser interop; Mac | S1, S3, 2NET, S5 |
| onionxt | offline self-test 74/0/1 in the suite paste, Linux 2026-09-25 and 09-26 and Windows 2026-09-24 to 09-26 (its floor held each time: 75 against 51); the live-Tor core from the early bring-up | Mode B's lifecycle (after leg F) | Mode B (leg F); the B.12 probes; negative paths; the round trip | S1, S2, S4 |
| coinxt | 299/299 in the suite paste, Linux and Windows 2026-09-26 (row #8's three bech32 lines green on both, engine note 2.12); 296/296 in the suite paste, Linux 2026-09-25 (the 2026-09-12 `x86_64-linux` library by the maintainer's account, at ABI 7) and Windows 2026-09-24 and 09-25 on the 2026-09-12 `x86_64-win32` DLL (64-bit by the maintainer's account; ABI 7's six `cxPubkeyCombine` checks included each time); wallet logs to 2026-09-03 | D-17; per-push Windows/mac CI; Core residue; gap limit; the wallet's own typed and saved integers | row Q's wallet half (silent payments); demo; broadcast; the wallet's post-2026-09-04 surface; Core regtest | S1, S2, NET, S5 |
| nostrxt | core 277/0/2 in the suite paste, Linux 2026-09-25 and 09-26 and Windows 2026-09-24 to 09-26 (its floor held each time: 279 against 278); relay SEND live 2026-08-24 | owner scope only: phase 9 (NIP-17/59, the outbox, `.onion` relays) | relay receive, NIP-42, `ws://`, a bad certificate, forced negatives | S1, NET, a local relay |
| box2dxt | harness v32 385/0 in the suite paste on its 1200-wide card, Linux 2026-09-25 and 09-26 and Windows 2026-09-24 to 09-26 (on the 2026-09-12 DLL there, `playLoudness` exact); every run's delimiter lines settle engine note 2.3's itemDelimiter half | x86-linux glibc regression; platformer polish; three shim defects (dispatch) | harness v33 and the platformer's first-run import and quiet build; the five games; R1; the paste on a Mac; feel pass | S1, S5, PERSON |
| riptide | phases 1-4 on two machines (to 2026-08-15); 512/0/2 at 0.13.0's harness in the suite paste, Linux and then Windows 2026-09-26 (on each a second Run all in one launch, by the maintainer's account; `rsSeqCompare` green; its fourth probe line read the same on both, engine note 2.11); 489/0/2 in the suite paste, Linux 2026-09-25 (a second Run all in one launch, by the maintainer's account; its third probe line read the engine source's comparison rule, engine notes 2.10 and 2.11), Windows 2026-09-25 (the same three probe lines) and Windows 2026-09-24 (the day's second and third runs; its first read 487/2/2, both FAILs fixed that day); phase-8 boot 2026-08-29 | bridge reader; RSL1 magic; own-head refresh; per-identity app state; how far to widen the persona-index cap (owner) | row 35; phases 5, 6, 7 live; phase 8 live; faststart re-run | S1-S4, NET |
| nocloud | 2.0 on OXT-Beyond 0.2.9 on Linux and in Chromium, 2026-12-24; Private over the public Tor network on Windows, and the web version on openxtalk.org, 2026-12-25 | a headless boot gate (#4); the D-02 menu (deferred) | the rest of its checklist: Windows bar Private, macOS, the checklist's own Tor items, a direct link between two networks, Firefox, Safari and a phone | S1, S2 |
| holde-em | the standalone `heSelfTest()` 1230/0/5 at v0.28.0 / harness 52 with web tables of browsers (Chromium) and desktop copies played on one machine, Linux, OXT-Beyond 0.2.9, 2026-12-24; 1174/0/5 at v0.27.0 / harness 51 with the turn clock run and a player, a dealer and the host each cut off mid-hand among three copies on one machine, Linux, OXT-Beyond 0.2.9, 2026-12-23; 1072/0/5 at v0.26.0 / harness 50 with its new table played (the computer, pass and play, and three online games between two copies on one machine), Linux, OXT-Beyond 0.2.9, 2026-12-23; the standalone `heRunSelftest` 929/0/5 green and a six-seat hotseat session of four hands (the table before v0.26.0; its transcript re-derived by `tools/fold-kat.py`), Windows, 2026-09-26; 929/0/5 folded at v0.25.6 / harness 48, Linux and then Windows, 2026-09-26 (its first engine runs, single-machine lines); 751/0/5 folded at v0.25.5 / harness 47, Linux and Windows, 2026-09-25 (the v0.25.4 and v0.25.5 pins' first recorded engine runs; the 5 skips are the live legs); 721/0/5 at v0.25.3 / harness 45, Windows, 2026-09-24 | **Level 2 not wired into play**; the untested handlers; a keyless dealt seat (owner) | the v0.26.0 table on Windows and macOS (#10); web tables beyond Chromium and one machine (#11); 2d/2e/2f on real machines; the oracle round | S1-S4, 3M, PERSON |

Suite coverage is what `python3 tools/check-suite-coverage.py` prints: the ratio
of public handlers the suite harness names, the exemptions (all onionxt's: engine
socket callbacks and watchdogs), and two advisory rows with armed floors,
holde-em's `he*` surface and box2dxt's raw `b2*` binding. This summary copies
none of its numbers (root `CLAUDE.md`: hand-copied ratios go stale); run it.

---

## 1. Suite-wide

### 1.1 Facts that shape the work

**The 2026-09-12 binaries have engine records on two rows: `x86_64-win32`,
2026-09-24 to 2026-09-26, and `x86_64-linux`, 2026-09-25 and 2026-09-26.** The
D-23 suite paste loaded all six native members from them and ran every member's
sections, first on Windows (runbook section 8; the maintainer's account that the
latest binaries were installed, and, given 2026-09-26, that the engine is 64-bit),
then on Linux
(2672/0/10; by the maintainer's account 64-bit Kubuntu 24.04 with "the latest
builds", read as the committed `x86_64-linux` files: the 2026-09-12 set, bar
sodiumxt's and box2dxt's run-12 files below), then on the same Windows machine
again by that account (2653/2/10, the loopbacks stalled; that run's binaries
were not stated, and every record below that puts it on the 2026-09-12 set does
so by INFERENCE: no Windows DLL has been committed since, and the refusals
below pass), then on the Linux machine again with the batch's paste
(2876/0/10, 2026-09-26; the same machine and builds by that account), then on
the Windows machine again that evening (2857/2/10, twice in one launch, the
loopbacks stalled; the same machine by that account, the builds INFERRED as
on 2026-09-25, and the preflight LOADED all six at their ABIs). The
reports agree where they can: torrentxt enforced the 996-byte
BEP44 cap, which entered the shim on 2026-09-08 (`aad430a`) and which among
committed builds only `421bab3`'s carry, and coinxt's `cxCheckABI` passed, so
its library answered ABI 7. No engine loaded that commit's
`x86-win32`, `x86-linux` or mac builds.
`release-binaries.yml` run
`34657390798` from `0f17ab5` was committed as `421bab3` on 2026-09-12. That commit
replaced every Windows DLL (all six members, both bitnesses) and the Linux and mac
libraries of torrentxt, enetxt, datachannelxt and coinxt. It left sodiumxt's Linux and
mac files and box2dxt's Linux files unchanged: those are still the release run 12 files
(`cec1e85`, 2026-08-27). box2dxt's universal-mac dylib shows one commit in git, the
2026-08-14 fold (`6070585`), but it is not a stale build: both release runs built,
verified and installed it, and each installer log says "(unchanged)", a sha256 match
(the shim and its build have not changed since the fold; runs 33025459610 and
34657390798, read 2026-09-24). Git records only changes, so since 2026-09-24 the
release commit's message carries the installer's per-library verdicts. No shipped native code has
changed since `421bab3`: the native edits since are comments (enetxt's guard note of 2026-09-25
among them) and datachannelxt's test-only seams, which the shipped library does not compile.
Before 2026-09-24 the latest dated engine records predated it: the
2026-08-24 paste, the 2026-08-27 two-machine paste and holde-em fold, the 2026-08-29
riptide boot, and the 2026-08-31 to 09-03 coin-wallet logs (the 2026-08-27 paste,
2440/2/3, does not record which platform or binaries it loaded). So the 2026-09-24
and 2026-09-25 runs are the first records for the `x86_64-win32` and
`x86_64-linux` rows, and a 32-bit run will be the first for `x86-win32` or
`x86-linux`. Record which DLL or `.so` row loaded; a regression there is a finding
about those builds.

**Windows ships different upstream versions from Linux and mac.** sodiumxt's MSVC
DLLs carry libsodium 1.0.22, which is since 2026-11-07 also the pin the Linux and mac
builds use (the Windows version was accepted by D-08 and read on an engine by the
2026-09-26 Windows preflight, `libsodium 1.0.22`; the experimental `wasm32-emscripten`
archive is still a 1.0.20 build, to be rebuilt by hand).
torrentxt's carry libtorrent 2.1.1 from vcpkg's unpinned port against 2.0.11: **no
decision covers it**. Its first Windows engine run was the 2026-09-24 suite paste
(106/106, on the `x86_64-win32` DLL, 64-bit by the maintainer's account; again
2026-09-25 and 2026-09-26; no run prints its version). The Windows DLLs of both
torrentxt and datachannelxt statically carry OpenSSL 3.6.5 (vcpkg, unpinned; read from
the files committed 2026-11-07, with torrentxt's libtorrent 2.1.2) against the pinned
3.5.9 that the 64-bit Linux and mac rows link statically since 2026-11-07 (3.5.4 before);
the x86-linux rows link the system `libssl.so.3`.

**Linux glibc floors** (the highest `GLIBC_` symbol each committed library needs,
from `objdump -T`, measured 2026-09-23):

| Member | x86_64-linux | x86-linux | Stated in the member's docs |
|---|---|---|---|
| sodiumxt | 2.33 | 2.33 | not stated |
| torrentxt | **2.28** (manylinux, static OpenSSL) | **2.38** + `libssl.so.3` | yes, README |
| enetxt | 2.14 | 2.28 | yes, `enetxt/docs/building.md` |
| datachannelxt | **2.38** | **2.38** | yes, README and building |
| coinxt | 2.25 | 2.25 | yes, `coinxt/CLAUDE.md` |
| box2dxt | 2.17 | **2.34** (2.17 before run 12) | yes, README |

The 2.38 floors come from C23 `__isoc23_strtol` and friends, `arc4random` and
`_dl_find_object`. They mean **datachannelxt cannot load on Ubuntu 22.04 (2.35),
Debian 12 (2.36) or RHEL 9 (2.34)**, nor can torrentxt's 32-bit build. The S1 Linux
machine needs glibc 2.38 or newer to load all six members. The 2026-09-25 Linux
machine, Kubuntu 24.04 by the maintainer's account (a release that ships glibc 2.39;
the run did not print it), loaded all six.
Since 2026-10-16 the 64-bit release rows of every CMake member build in a manylinux_2_28
container and assert a 2.28 floor (1.2 #1). The release dispatch of 2026-10-16 (run
38837804799 from fac0257, committed as e7300f5) rebuilt them; measured the same way on
the committed files, the 64-bit floors are now: sodiumxt 2.25, torrentxt 2.28, enetxt
2.14 (arm64 2.17; it keeps the system libstdc++, held to GLIBCXX_3.4.25), datachannelxt
2.25 with OpenSSL linked in (no `libssl.so.3`), coinxt 2.25 and box2dxt 2.17, so all
six load on Ubuntu 20.04, Debian 11, RHEL 8 or newer (INFERRED from the symbols; no
engine has loaded these files yet). The x86-linux column above is unchanged. The
2026-11-07 dispatch (run 42338859619, commit 059adc7: libsodium 1.0.22, OpenSSL 3.5.9)
rebuilt sodiumxt, torrentxt and datachannelxt rows at the same floors, measured the same
way (sodiumxt's x86-linux row still 2.33).

**macOS floors** (the oldest macOS whose system libraries have every symbol each
committed universal-mac dylib imports, read with `llvm-nm -u` on both slices,
measured 2026-10-09). Every one was built for macOS 15.0, both slices, because no
mac lane named a deployment target before 2026-10-09:

| Member | Imports need | Because it imports |
|---|---|---|
| torrentxt | **macOS 15.0** | `___cxa_init_primary_exception` and `std::exception_ptr::__from_native_exception_pointer` (libc++'s LLVM 18 symbols, macOS 15.0 by its availability table) |
| datachannelxt | **macOS 15.0** | the same two |
| enetxt | **macOS 11.0** | `___darwin_check_fd_set_overflow` (`FD_SET`'s overflow check, `__API_AVAILABLE(macosx(10.16))` in xnu's `sys/_types/_fd_def.h`: macOS 11) |
| box2dxt | 10.15 | `aligned_alloc` and `___chkstk_darwin` |
| sodiumxt | 10.15 | `___chkstk_darwin` |
| coinxt | 10.15 | `___chkstk_darwin` |

dyld does not refuse a library for the macOS it was built for: it refuses one
whose import the running macOS lacks, and only then names the version ("built for
macOS 15.0 which is newer than running OS"; dyld-1378 `Loader::tooNewErrorAddendum`,
DOCUMENTED). The target decides the imports, because the SDK and libc++ weak-import
or avoid what is newer than it. So since 2026-10-09 every release mac lane builds at
`MACOSX_DEPLOYMENT_TARGET` 10.15 (clang raises arm64 to 11.0), and
`tools/install-release-binaries.py` refuses a slice built for anything newer (its
`MAC_FLOOR`, and `--mac-floor` in the lanes). The committed files keep the floors
above until a dispatch rebuilds them (1.2 #28). The 2026-10-16 dispatch (above)
did: every committed universal-mac dylib's slices now say 10.15 (x86_64) and 11.0
(arm64), read from each slice's LC_BUILD_VERSION; the table is the record of the
files before it. The table is INFERRED from the
imports and those availability tables. The first Mac report, a forum tester on
OXT-Beyond on 2026-10-08, never reached a library: by its error text, box2dxt's
extension was not loaded (INFERRED, engine note 4.1).

**Platform rows with no engine record** (runbook rows 23 and 47; row 24 for the Mac,
where all six dylibs have answered one call each since 2026-12-27, in OXT-Beyond 0.2.10's
IDE, runbook section 8, and no section of the paste): x86-win32 for sodiumxt, torrentxt
and coinxt (the Windows runs of 2026-09-24 to 09-26 were 64-bit by the maintainer's
account; coinxt's 32-bit DLL has not executed even in CI: its Windows KAT step is x86_64
only); x86-linux for sodiumxt and torrentxt (the 2026-09-25 Linux run was 64-bit by the
maintainer's account).

**State writes are best-effort, not durable.** No `.c`, `.cpp`, `.h` or
`.livecodescript` file in the tree calls `fsync`, `fdatasync` or `FlushFileBuffers`.
The tree has no atomic replace either: `rename file` appears only in one
download-completion helper, copied three times (nocloud, `torrent-quickshare`,
`torrent-dht-channels`), and no state-writing path uses it. The house safe-write is
delete-then-recreate, motivated by a claim the tree carried as fact, that `open file
... for binary write` does not truncate a longer file; engine note 6.14 (2026-09-24)
files that claim as UNEVIDENCED, because the LiveCode reference and engine source say
write mode DOES truncate. Delete-first is right under both readings, and neither
in-place form is crash-safe: only write-to-temp plus `rename` keeps the old bytes until
the new ones are whole. The research found no recorded run that restarted a process
and read its own state back. The first run scheduled to do that is torrentxt closing-pass leg C,
which resumes across an OXT restart (2.2 Engine #4).

**Publishing is live.** `publish-members.yml` run 3, attempt 2, adopted and published
all eleven member repositories at 16:11 UTC on 2026-09-23 (recorded in
[MEMBER-REPO-SPLIT.md](MEMBER-REPO-SPLIT.md)). CoinXT's own `gates.yml` pays the
multi-hour wallet-gate cost on every publish (that file's section 9). Members that
joined later are adopted one dispatch at a time (that file's section 6): curlxt on
2026-11-15, box3dxt on 2026-11-21, and audioxt, xlsxt, render3dxt, gamepadxt, webpxt,
barcodext, pdfxt, oscxt, midixt and artnetxt on 2026-11-22, so every member of
`tools/member-registry.py` is published into its own repository.

**Permanent exemptions, recorded rather than open:** onionxt's 11 engine-socket
coverage exemptions (only the engine can mint a socket id); `release-binaries.yml`'s
manual dispatch (rule 5); the UI kit's non-adoption by the four member harness
windows (the enetxt, datachannelxt, torrentxt and coinxt selftests), which carry the
harness scaffold and match the kit by value, on D-18's reasoning. The suite paste is
not among them: it adopted the kit and the boot self-check under D-23 (2026-09-24),
keeping the scaffold for its report.

### 1.2 Coding and doc work

| # | Work | Why | Size | Blocked by |
|---|---|---|---|---|
| 1 | **Choose a suite Linux glibc floor.** CHOSEN 2026-10-16 for the 64-bit rows: glibc 2.28 (manylinux_2_28), the owner's call while making OXT-Beyond 0.2.6 stable, which promises 2.31. Every x86_64-linux and arm64-linux release row of the CMake members now builds in a manylinux_2_28 container, datachannelxt's with torrentxt's pinned static OpenSSL, and each lane's "Assert the portability floor" step refuses a GLIBC_ symbol above 2.28 or a dynamic libssl, libcrypto, libstdc++ or libgcc_s; the committed files keep section 1.1's floors until a dispatch rebuilds them. Left: the 32-bit x86-linux rows (no i686 manylinux_2_28 image; the 2.17 manylinux2014_i686 one cannot host GitHub's node20 actions, so it would take `native-box2dxt.yml`'s `docker run` shape), coinxt's job (2.25 by section 1.1, not containerized), and moving the floor check into `tools/install-release-binaries.py` so a hand-assembled bundle meets it too | Section 1.1: two members cannot load on current LTS distributions, and box2dxt's x86 floor regressed silently | M | dispatch (64-bit); none (the rest) |
| 4 | **Supply-chain hygiene.** SHA-pin the 54 `uses:` lines in `.github/workflows` (none is pinned today); add a root SECURITY.md with a disclosure contact (only nocloud has one); add a gate that checks coinxt's vendored trezor-crypto and libsecp256k1 against the commits `coinxt/native/vendor/VENDOR.md` names. No member has had an external security review | Standing gaps found by the 2026-09-08 blockchain research, re-verified 2026-09-23 | M | owner |
| 6 | macOS Gatekeeper/quarantine guidance for the unsigned universal dylibs, written from the first Mac session's record (runbook 2.1 and row 24 ask it to record the first-load behaviour and remedy) | None exists; unsigned distribution was accepted 2026-08-23 | S | engine |
| 8 | Publishing follow-ups: watch each member repository's first generated `gates.yml` / `native.yml` run and record the result; put the `XTALK_PUBLISH_TOKEN` expiry in a calendar (rotation steps: MEMBER-REPO-SPLIT section 2) | This session's GitHub scope cannot see the member repositories' runs; the token is the owner's | S | owner |
| 9 | Draft PR #138 (archivext reviewed against the 9.6.3 dictionary) targets a member that left this tree on 2026-09-21; it was still open and conflicted on 2026-09-23. Move it to the archivext repository or close it | A dead PR against this tree | S | owner |
| 12 | *(optional)* Pay down bare citations: `tools/check-doc-anchors.py` re-resolves anchored citations only and counts the rest as unverified | A line number is a fact about today's file | S-M | none |
| 13 | **Harness scaffold v2: `stPaint` paints by FIRST WORD**, as the suite core's `suLineKind` does (case-sensitive `FAIL`, `PASS`/`ok`, `SKIP`/`skip`, section headers), with a fixture for the note lines a first-word rule could misread. Carry it just before the four member harness windows' next engine re-pass, so one session proves the new block in all four; the suite paste repaints its own view after each run meanwhile (`suPaintResults`), which v2 would retire | The carried `stPaint` tests `begins with`, so a returned member report's indented `  FAIL` stays muted in the paste's All view. A master change re-carries into four published member harnesses, the preflight and the core, and relabels every window it touches | S | engine (rides the harness windows' next re-pass) |
| 21 | **Number-like literals in check 23.** The rule exempts every literal, but by engine note 2.11's parse a hex chunk compared with a number-like literal compares as a number: "14e0" is "0014" (INFERRED from the engine source). Sites in the tree: riptide's zero-target checks against `kRsZeroTarget` (40 zeros, so a target spelled `0e` and then digits reads as 0), and `nostrxt-tests`' `... is "610162"` (and its demo copy: an 8-hex `"00610162"` would read equal). coinxt's wallet sites were settled by hand on 2026-09-26: `"0014"`, `"0020"`, the segwit marker `"0001"`, Electrum's `"100"`, the `"00000000"` fingerprints and `kCwScalarZero` go through `cwSameHex`, and what stays bare (`"5120"`, `"02"`, `"87"`) compares a chunk whose width a length check fixes with a literal no other hex of that width equals (`coinxt/CLAUDE.md`). coin-selftest's number-like constants (four `0x` Ethereum addresses, the 32-zero BIP-39 entropy) and its `"80"` were settled the same day through `stSameText` / `stSameHex`, and `check-selftest-vectors.py` refuses them bare in that one file (a member-local stand-in for this row's rule). Extend the rule so a literal or declared constant whose VALUE is number-like counts as hex-shaped beside a hex operand (a must-refuse fixture from each shape), then fix the sites (a letter prefix, or compare the chunk as text) | The literal exemption lets through the genesis-against-"0" shape note 2.11 names; the checker's review measured these sites on 2026-09-25 (holde-em's genesis-head assert took `heHexEq` at integration, `57ce37d`) | S-M | none |
| 22 | **Settle the interpreter's UNSURE forms on an engine.** The line LANDED 2026-09-26: riptide's harness prints a fourth diagnostic probe line (`rstTextProbe`, each item in its own `try`, nothing counted) reading `"0x10" is "16"`, `"inf" is "1e999"`, `"nan" is "nan"` (two texts built apart), an NBSP-edged `"3"` against 3 (`numToCodepoint(160)`), a 385-digit run (375 zeros, then 4294967296) against 4294967296, and `"0x1.8" is "1.5"`, beside the source's prediction `true,?,?,?,false,?` (each `?` the C library's). The last two replace this row's first spelling: the interpreter ANSWERS `"0x.8" is "0.5"` (text before strtod), and a run against itself reads true under every reading, so neither could teach it anything. riptide's check-script-vectors tier 1e holds the line's shape (each item's statements pinned, the line at `rstSectionHead`'s top level) and the interpreter's refusal of each item. READ on Linux on 2026-09-26 (the batch paste; runbook section 8; engine note 2.11 records it item by item): `true,true,false,false,false,true`, items 1 and 5 as the source decides, items 2, 3, 4 and 6 as a C99 `strtod` in a locale where 0xA0 is no space would read them, that reason INFERRED ("inf" is "1e999", two "nan" texts built apart are unequal, the NBSP-edged "3" is not 3, "0x1.8" is "1.5"); riptide's tier 1e holds the reading twice, its record and its ledger row, so a corrupted item fails. A second Linux run that day (5:11 PM, presumably the same machine; its launch's on-open Run all by the maintainer's account) printed the line identically: a repeat, not a second platform. READ on Windows the same evening, in both Run alls of one launch (OXT 9.6.3 by that evening's preflight; runbook section 8): `true,true,false,false,false,true`, IDENTICAL to Linux's, so all six items now have a reading on both engines and the two agree, the four C-library items included (engine note 2.11); tier 1e holds it as a second record, in both copies, and its seeds corrupt every key. Left: teach `coinxt/tools/lcs-interp.py` (and its nostrxt twin) the answers the engines agree on (now all six, on Linux and Windows; the interpreter names no platform, so whether it answers the C-library four before macOS reads them is this row's call, and a platform that later reads one differently puts that item back to a refusal), and move tier 1e's refusal rows to the recorded answers. Teachable on the source alone: items 1 and 5, and a zero-padded run past 384 characters against an IDENTICAL copy, which `_eq` refuses (`_n` reads it first) though every reading answers true | Since 2026-09-25 the interpreter REFUSES these forms, because engine note 2.11 did not establish them; the engine readings now let it answer (the source already decides items 1 and 5; engine note 2.11). Items 2, 3, 4 and 6 are the C library's, so one platform's reading could not teach them alone; Linux and Windows now agree on all four | S | none |
| 23 | *(optional)* After the next `release-binaries.yml` dispatch, re-record `tools/test-binary-freshness.py`'s `VECTORS` (bytes, VAs, cookie, section ranges and each DLL's sha256) from the new DLLs, and re-measure the guarded shape if the gate SKIPs a Windows ABI again | The recorded-build anchor is keyed by each DLL's SHA-256 and lapses with a printed NOTE once the DLLs are rebuilt; the mutation battery, the live sweep and the objdump and execution legs keep running on the new bytes. A new MSVC may vary the frame, and the gate then SKIPs by design | S | dispatch |
| 24 | **A dropped delimiter restore is invisible to an end-state check.** A handler that sets the itemDelimiter to comma and then restores what it found passes every check that only asks "is it comma afterwards?" (the coinxt, riptide and nostrxt vector gates, holde-em's execution gate, `check_delimiters`) whether or not the restore is there. Add a hostile-caller sweep to the headless boots (call each delimiter-setting handler with `"|"` set and require `"|"` back, as `check-suite-ui-boot.py` now does for `stCancelPump`), or a checker rule that a handler which sets a delimiter restores it on every exit path | On the engine the delimiter is handler-local (engine note 2.3), so a missing restore now costs only the rest of that handler, but the interpreter models it GLOBAL, so headless gates are exactly where a dropped restore would show and do not look. Found by the itemDelimiter rewording's review, 2026-09-26 (`stCancelPump`'s restore could be deleted with every gate green) | S-M | none |
| 25 | *(optional)* A second Run all in the `--full` profile: press the board's Re-run (`stRerun`) after the first run finishes and hold the second to the same facts, as the maintainer's Linux run of 2026-09-25 did on the engine | `--full` reproduces only the first Run all, and state left over from it is where check 6b's class of fault lives; about double the profile's run time | S | none |
| 26 | **Free text meets the number path.** Where user-typed or wire text (names, labels, tags, JSON keys, routes, device names) meets a bare `is`, `is not`, `=`, `<>` or an ordering, `strtod`'s `nan`, `inf`, `infinity` and hex-float spellings compare as NUMBERS, beside the exponent and leading-zero forms engine note 2.11 already names: on Linux and on Windows a "nan" is never `is` another "nan" held apart from it, "inf" is "1e999", "0x1.8" is "1.5" and "0x10" is "16" (riptide's fourth probe line, read on both 2026-09-26; "Infinity" and "INF" INFERRED from the same parse). Sweep every member's shipped script for a bare comparison where BOTH operands can be free text, or free text and a number-like literal or number, and route each through a text compare: a letter on both sides (never `i` or `n`: engine note 2.11's free-text rule), `set the caseSensitive to true` where case matters, or a byte compare (holde-em's `heTSame` and nocloud's `qsSameText` are two such helpers). Pin each fixed site with vectors that pair different spellings of one value ("inf" against "Infinity", "0x1.8" against "1.5", "1e5" against "100000") and bring a "nan" (against a "nan" built apart): the family interpreter REFUSES a bare comparison of each such pair (#22), so a site left bare stops its gate instead of passing. A vector that feeds one spelling to both sides does not: the interpreter ANSWERS identical text other than a NaN ("Infinity" is "Infinity" is true under every reading, so a bare site passes it). Filed already, and not duplicated here: riptide 3.1 coding #12 (the LAN draft's change detection; closed 2026-09-26, riptide/CLAUDE.md trap 16, whose review on 2026-09-27 also took riptide's UTF-8 round trip off the number path: `rsBytesAreUtf8` and riptide-social's `raProfileLine` compared a text with its own re-encoding by bare `is`, so every valid text reading nan was refused as not UTF-8) and datachannelxt 2.4 coding #9 (the DHT chat's offer nonce, where the "n" prefix before a wire `an` spells "nan"; closed 2026-09-27, `wxNonceValid` refusing all but 8 lowercase hex at the split, datachannelxt/CLAUDE.md, the DHT chat's decision 4), two sites of this class; #21 covers hex beside a number-like literal, and check 23 (a name rule for hex) cannot see free text | Under a bare `is`, a display name "nan" never matches its own copy read back, the tags "inf" and "Infinity" are one tag, and a device named "0x10" is the one named "16" (on Linux and on Windows; the "Infinity" spelling, and "NaN" in other cases, INFERRED from the same parse): any lookup, dedupe, own-post or change check over such text answers wrong, silently, and a person or a peer chooses the spelling. Items 2, 3, 4 and 6 of the probe line are the C library's, so a site's answer may differ by platform too (Windows read the same as Linux on 2026-09-26; macOS unread). Found from the line's first engine reading, 2026-09-26; no sweep has run. One more site, found by reading the same day: coin-wallet's separator guards compare a value with its own stripped copy (`waSafeText(X) is not X` in `waSerializeWallet` and its label loop), so a wallet named "nan", or one holding an address labelled "nan" (a label a BIP-21 URI can carry), would refuse every Save, naming a tab or newline it does not have (INFERRED from the Linux reading; the wallet is not in the paste). The same shape, found by the riptide review of 2026-09-27: nostrxt's `nxNip44Unpad` validates a decrypted NIP-44 plaintext by round trip, `textEncode(tText, "UTF-8") is not tBytes`, so a direct message reading "nan" (any case, or "nan(...)") is refused as not valid UTF-8 (INFERRED from the Linux reading; its carriers are nostrxt/src/nostrxt.livecodescript, the nostrxt and riptide-social demos' embeds and the suite paste; riptide's own round trip took `("b" & ...) is ("b" & ...)` under `set the caseSensitive to true`, a pattern that fits here) | M | none |
| 27 | **The family interpreter rounds digit text just past 2^53 without its stop firing.** `_n` reads text through Python's `float()` and then `_exact()`, which refuses a DOUBLE past 2^53, so text whose decimal value is past 2^53 but whose nearest double is not ("9007199254740993", 2^53 + 1, reads as 2^53; "9007199254740992.4" as the whole 2^53) goes into arithmetic as that double with no refusal, exactly as the engine rounds it (engine note 2.4), where trap 20 in `coinxt/CLAUDE.md` says the model refuses any value past 2^53. Found 2026-09-26 by coinxt row #10's vectors: the old `cxVarInt` wrote `ff0000000000002000` (2^53's bytes) for "9007199254740993" headlessly. Decide it on the text in `_n` (the digits' value against 2^53, before `float()`), in both byte-identical copies (`coinxt/tools/lcs-interp.py` and nostrxt's), with a tier-0 row in coinxt's `check-script-vectors.py` that fails with the refusal removed, and re-run the census over every member's gate list for new refusals in shipped script | A headless gate is the only thing that runs this code between engine sessions, and a model looser than the engine at 2^53 is how row #8's class hid from every gate; stricter than the engine is acceptable, looser is a bug (trap 19) | S | none |
| 28 | DONE 2026-10-16 (run 38837804799, commit e7300f5): **the six mac dylibs rebuilt at the macOS floor**. Each slice says 10.15 (x86_64) or 11.0 (arm64), those of the later rebuilds too (section 1.1; read again 2026-12-27), and the arm64 ones answered in an IDE on macOS 15.8.3 that day (#29). Not on the record: a load on a Mac older than macOS 15 | Two native members could not load on any Mac older than macOS 15, and a third before 11 | S | - |
| 29 | **Install the .lce packages through an IDE's Extension Manager.** DONE for OXT-Beyond's IDE, 2026-12-27: `tools/run-packages-in-ide.py` starts it on Windows, macOS and Linux (x86-64 and ARM) after every publication (the `ide` jobs of `published-selftests.yml`) and does with each package what the Extension Manager does: installed, asked for its version, looked up in the Dictionary, there again after a restart, uninstalled, installed anew. 44 of 44 on each that day (run 52034978284; runbook section 8). Before it a few had been installed by hand: sodiumxt's on Windows (2026-10-21), spellxt's, mqttxt's and serialxt's on Linux (2026-12-26). STILL OWED: stock LiveCode Community 9.6.3's, OpenXTalk Lite's and HyperXTalk's own IDEs (they load a `module.lcm` from OXT-Beyond's lc-compile, same bytecode header, or recompile it from the `.lcb` beside it; Lite 1.15's IDE scripts took all 44 on OXT-Beyond's Windows engine under Wine on 2026-12-27, and eight of HyperXTalk's need an engine of its own), and the enetxt and box2dxt packages on a PC WITHOUT the Visual C++ Redistributable, which their libraries, linking it statically since 2026-12-25, do not need | The packages are for those IDEs too, and only OXT-Beyond's is tested | S | a PC with each IDE |
| 31 | **The script members and the apps on Android.** onionxt needs a Tor it can reach (an app cannot start a daemon the way a desktop does): decide whether a Tor app's SOCKS port (Orbot) is the supported path, and what becomes of the control-port calls there; nostrxt should need nothing (pure script over coinxt, sodiumxt and sockets): its two library files were read on 2026-11-18 and call nothing a desktop alone has ([ANDROID.md](ANDROID.md)), and it has not run on an Android engine; riptide, nocloud and holde-em build 1200 x 640 desktop windows and have no phone layout | The pivot of 2026-11-18 asked for as much of the suite on Android as possible; the native members came first | L | owner (onionxt's path) |
| 32 | **The dangling `else if`.** Check 20 refuses a bare `else` after a single-line `if`, but not an `else if ... then` there, which the engine binds to the single-line `if` just the same (engine note 3.6: `190` "if: missing 'end if'" at the handler's end; gamepadxt's demo had it twice, found only by compiling). The form is legal when that else is meant for the single-line `if`, so the rule is the indentation: refuse an `else` or `else if` written to the LEFT of the single-line `if` before it. Every carrier's copy, with `tools/test-checker.py` fixtures both ways | The checker passed a script the engine refused | S | none |
| 34 | **Check the suite's script servers against engine note 6.20.** On Windows an accepted socket's id is its handle, which the next connection gets as soon as the engine closes the old one, so a `close socket` by id that can run after the client has closed (in a write's message, a timer, `socketClosed` or `socketError`) closes the NEXT connection. curlxt Live lost one request in four to it on 2026-11-21 and now lets the client close, forgets on `socketClosed` without closing, and closes a straggler only by a serial (`cdSrvTakeId`, `cdSrvReap`). Read each other server for the same shape: holde-em (`holde-em/src/holdem.livecodescript`), torrentxt's `torrent-dht-channels` and `torrent-quickshare`, coinxt's `coin-wallet`, onionxt (`onionxt/src/onionxt.livecodescript`, its demo, its tests and the `onion-httpd` spike), the suite closing pass, nocloud and riptide-social; fix each site that has it, with a headless check where the family interpreter can drive one | Found on the maintainer's Windows PC through curlxt Live's server (engine note 6.20); the other servers were not looked at, and most of them run on Windows | M | none |
| 36 | **Typing dies after a click in the kit's table.** The UI kit's `uiTable` is a list with `traversalOn` false, so after a click on a row an EMPTY `uiInput` that has the focus takes no typing, clicked again or not (engine note 5.26; reproduced with the kit's own two on 2026-12-26). Five demos have both: `torrent-client`, `torrent-quickshare`, `torrent-dht-channels`, `coin-wallet` and `xlsxt-demo`. Put the caret back after a click on a row in each (`select after text of field ...`, in `mouseUp` and `mouseRelease`), or teach the kit one handler they call; look at the lists that are not the kit's too (`pdfxt-demo`, the chat demos). Serial Bench did it first, with a drive that clicks and types on a virtual display (`serialxt/tests/demo-drive.livecodescript`, `SB_MODE=screen`), whose recipe carries over. An engine that made the clicked line active again would mend every stack at once: OXT-Beyond's to decide | A person clicks a row, then the empty line, and nothing they type appears | S | none |
| 37 | **The members' engine tests on LiveCode Community 9's and OpenXTalk's engines.** Every package is published for them too, and a member's `tests/engine-selftest.lc` has run on OXT-Beyond's engines only, bar mqttxt's tests, spellxt's and serialxt's, which ran on both on a Windows 11 PC on 2026-12-26. Fourteen end early there for one reason that is no fault of the member's (engine note 6.26): they pass a wrong value on purpose, catch the error, and the engine gives it again at the next call. Seen the same day with the packages as built from main, on OXT-Beyond 0.2.4-rc.6's Linux server engine, which has it too (`tools/run-published-selftests.py`): aixt, audioxt, barcodext, box3dxt, duckdbxt, gamepadxt, gpioxt, jsxt, lanxt, mssqlxt, ocrxt, pdfxt, webpxt and xlsxt stopped at that call, and camxt, curlxt, render3dxt and spellxt passed whole. Give each one more call after the error, in a `try` of its own, as `testTypedBoundary` of `spellxt/tests/engine-selftest.lc` has (and `dropLeftover` of serialxt's), and run the packages on that engine again: what else differs there is hidden behind the stop. Then run them on the two IDEs' own engines: `spellxt/tools/run-app-engine-tests.py` turns such a file into a stack for the engine an IDE installs (its `Standalone`), and would serve every member from `tools/`. HyperXTalk's app engine for 64-bit Windows is in its public repository (`ide/Runtime/Windows/x86-64/Standalone`, 0.9.14): serialxt's self-test and demo ran on it under Wine on 2026-12-27 | The packages are for these engines too, and nothing tests them there | M | none; a Windows PC with both IDEs for the last step |
| 38 | **Demos that stop, or report a fault, where their extension is not installed.** `start-here` opens any of its 43 stacks, whatever is installed. Each was opened on OXT-Beyond 0.2.10's app engine with no extension loaded, saved, and opened again in another session (2026-12-26). Eight stop at the engine's own error as they open: `torrent-dht-channels`, `torrent-quickshare` and `torrent-rp1-chat` (at `btStartSession`), `box2dxt-demo` (at `b2NewWorld`), and the harness windows of enetxt, datachannelxt, torrentxt and coinxt. In four more the boot self-check reports a failure where there is none: `enet-lan-chat` and `enet-internet-chat` ("the 1 Hz dashboard chain is armed", under their own "is not installed" line), `onionxt-demo` ("oxIsValidAddress refuses a tampered one": the checksum needs SodiumXT), and `datachannel-dht-chat` when it was saved before ("the phase machine starts idle (got empty)": `wxStart` leaves before it sets the phase). Name the missing extension in the first eight, and skip those checks there, as the demos' other checks are skipped | A person who opens a demo first and installs second sees an engine error or a red line, not the name of what to install | S | none |

### 1.3 Engine work (suite-level)

| # | Run | Where | Row | Green (in brief) |
|---|---|---|---|---|
| 2 | Engine-notes probes: the 2^53 line and the `or` probe | S1 | P | notes 2.4 and 2.5 promoted to OBSERVED with the exact text, or 2.5 rewritten |
| 3 | Other engine-notes probes: 5.3 (a second stack in front, and a `send ... in` handler writing an unqualified field: record where the write lands); 2.6 (`the number of chars of X + 1`, and `field "x" & tKind`); optionally 1.1 (a second `script "..."` line mid-file with a declared local read below it); 2.3's lineDelimiter half (a caller's lineDelimiter into a called handler and back, as box2dxt v32 probes the itemDelimiter; never probed on any platform) | S1 | - | each note promoted with a date, or left DOCUMENTED / UNEVIDENCED |
| 4 | The demo re-open fleet, including `start-here.livecodescript`: open one card-hook box2dxt game and one stack-hook demo from the launcher and record whether each builds on first open (its `go invisible stack` / parked-closed create path, engine note 5.5; two stack-hook demos did in OXT-Beyond 0.2.10's Linux IDE on 2026-12-26, mqttxt's and spellxt's) | S1 items 3, 5 | 37, 38 | per row; this is the largest engine item |
| 5 | Platform rows: 32-bit Windows and Linux, and the first Mac load of all six dylibs (the 64-bit Windows and Linux rows ran 2026-09-24 and 09-25; a forum tester's Mac run on 2026-10-08 stopped before any library, its error text saying box2dxt's extension was not loaded, engine note 4.1). The mac dylibs rebuilt at the macOS floor (1.2 #28) have answered one call each, on a GitHub Mac (macOS 15.8.3, Apple silicon) in OXT-Beyond 0.2.10's IDE on 2026-12-27; owed there: the preflight and the paste | S5 | 23, 24, 47 | preflight LOADED and the member sections green on that row, bitness recorded, and on a Mac the macOS version |
| 6 | *(optional)* Cheap measurements nothing schedules: FFI-crossing cost and interpreter op rate; whether `byte N of X` on a 60,000-byte Data is O(1) or O(N); `seek to N in file` (a standing nocloud VERIFY) and `rename file` semantics; whether `open file ... for binary write` truncates an existing longer file (engine note 6.14 gives the four-line probe: the reference and engine source say it does, the tree's comments said it does not); whether OXT exposes SQLite through revDB | S1 | - | numbers recorded in engine notes; 6.14 promoted to OBSERVED with a date, or rewritten as a divergence |
| 7 | Model C Phase 4 exit: a FRESH user on each of macOS, Windows and Linux, following only section 13 of [ONIONXT-INTEGRATION-PLAN.md](ONIONXT-INTEGRATION-PLAN.md), completes a two-machine anonymous transfer | S4 on each OS + PERSON | - | all three done; the phase does not close before |
| 8 | The suite board's first engine run (D-23), in item 1's launch. PARTLY RUN 2026-09-24 (Windows): the build at 1200x640 with every row, the boot self-check green (9/0/0) with its summary note, Run all with the rows accounting for every check, box2dxt at 1200 wide, Copy results unchanged; the board review's fixes that a report can show (the merged skips, the banner, the renamed pump) ran in the day's third run. The same half ran on Linux on 2026-09-25 (2672/0/10, both loopbacks completing, Copy results by the maintainer's account), and there a SECOND Run all in one launch, TorrentXT installed (the maintainer's account): riptide's session sections green, which closed 3.1 engine #10. Windows ran the report half again that day (2653/2/10; whether a launch's first or second Run all, and how the text was copied, not stated). RAN again 2026-09-26 on Linux with the batch's paste, a fresh stack (2876/0/10): the derived stamp's boot line (`suite-board-0961bb91e5ee`, 1.2 #17), the teardown's counted ENet release (3 counted `enInitialize` calls, one `enDeinitialize` each, 1.2 #16), and by the maintainer's account a second Run all in one launch, copied with Copy results; a second report that day (5:11 PM) read the same, line for line, on its launch's on-open Run all, the only one, by the maintainer's account (box2dxt's joint handles had INFERRED it; its copying not stated). RAN on Windows that evening too, the same batch paste on a fresh stack, twice in ONE launch by the maintainer's account (2857/2/10 each; runbook section 8): the on-open Run all and a second one, each to its summary with the rows adding up, the derived stamp's boot line, the counted ENet release, and on the second run riptide's session sections green, so the second-Run-all item has run on both platforms; Copy results not stated for either. What a text report cannot show is still owed, and so are the halves of those two changes that need another stack: the rebuild over an old-stamp board (the 4:23 PM Linux stack and the Windows one were fresh by the maintainer's account; the 5:11 PM one not stated, and no text report shows a rebuild) and the counted holds beside a live `enet-selftest` | S1 item 1 | 48 | the pills' look after Run all; Run on sodiumxt, on torrentxt twice and on enetxt; each filter and a row's Show; whether a pressed Run stays hilited and whether the press arms the run; opening, running and closing the paste beside a live `enet-selftest` loopback leaves that loopback's hosts alone, and (since 2026-09-26) closing `enet-selftest` or pressing its Re-run beside a live paste run leaves the paste's loopback hosts alone; the first open of a window built under the old `suite-board-1` stamp rebuilds it once |
| 9 | **Android, the engine loads still owed.** The seven members' `x86_64-android` libraries were loaded by an engine on 2026-11-19, one call each, in an app OXT-Beyond's CI built and ran on x86_64 emulators (the record is in [ANDROID.md](ANDROID.md), "The first engine load"; its Android workflow repeats that probe whenever its pins move). Still owed: the same app on an arm64 device or emulator (no ARM library has executed anywhere), and on a 32-bit x86 system for `x86-android`; each extension's ABI check; each member's selftest where it has one that fits a phone; box3dxt's, render3dxt's, xlsxt's, webpxt's and barcodext's libraries once OXT-Beyond pins them | an Android device or emulator, OXT-Beyond | - | all seven LOADED at their ABIs on arm64 (the first execution of any ARM library); curlxt fetches an https URL against the system store; the record names the device, Android version and library hashes |

### 1.4 Owner calls this plan waits on

- **Open: D-04**, which `.onion`-derivability wording ships. Recommended: pre-approve
  both the strong and the `svc=` wording, so the S4 #32 run flips a label.
- **Worth re-opening:** D-17 (its premise is false: no workflow invokes
  `coinxt/tools/verify-independent-decoder.py`, last run 2026-08-13) and D-03 ("the
  glibc floor stands as-is" no longer holds for box2dxt's x86-linux build).
- **Raised, not briefed:** the rows marked `owner` here. OPEN-DECISIONS lists them
  with the suite-wide ones: Windows upstream pins, a glibc floor, OpenSSL notices,
  32-bit engines for rows 23 and 47, supply-chain hygiene, the blockchain direction.
- **Deferred, no action:** D-02 (nocloud's endpoint menu), D-13 (onionxt's v2 menu),
  D-19 (box2dxt's roadmap triggers).

---

## 2. The extensions

### 2.1 sodiumxt

- 73 public `sx*` handlers over 124 shim exports; coverage 73/73. **ABI 10** in the
  shim, the `.lcb` and all five binaries.
- Windows DLLs: MSVC + vcpkg libsodium 1.0.22 (D-08); Linux/mac: pinned 1.0.22 since 2026-11-07 (1.0.20 before).
- Latest records: 106/106 at ABI 10 in the suite paste on Linux, 2026-09-25, the
  7-check ChaCha20 section included: its first RECORDED Linux run (before it, Linux
  was last recorded at ABI 9, 2026-08-18), on the `x86_64-linux` file (release run
  12's, 1.1) by the maintainer's account (64-bit, "the latest builds"), which closed
  engine #3; `put sxVersion()` was not recorded. Again 106/106 on Linux on
  2026-09-26 (the batch paste, the same machine by that account, and in a second
  report that day), where the day's preflight read `SodiumXT 0.1.0 (libsodium
  1.0.20)`, the Linux pin (the first `sxVersion()` on record; runbook section
  8). On Windows, 106/106 in the suite
  paste, 2026-09-24, again 2026-09-25 and twice on 2026-09-26, on the
  `x86_64-win32` MSVC DLL (64-bit by the maintainer's account, given
  2026-09-26), which narrowed engine #1 to the 32-bit DLL and `sxVersion()`;
  the 2026-09-26 Windows preflight then read `SodiumXT 0.1.0 (libsodium
  1.0.22)` from that DLL, D-08's version and the first Windows `sxVersion()`
  on record (runbook section 8), which narrowed it to the 32-bit DLL alone;
  earlier, 106/106 on
  2026-08-24 on a mingw DLL since replaced. The 2026-08-27 paste
  (sodiumxt green, platform and package not recorded) may have loaded the run-12
  Linux build first (coding #6).

**Coding.**

| # | Work | Why | Size | Blocked by |
|---|---|---|---|---|
| 5 | *(optional)* Bind the shim length accessors the `.lcb` does not expose (`sxt_secretbox_keybytes`, `sxt_aead_keybytes`, `sxt_kdf_*` ...); only `sxPwSaltBytes` is public, so callers hard-code 32. No ABI bump | API completeness; adds engine-pass debt | S-M | none |
| 6 | If anyone knows it, record which platform and which sodiumxt package the 2026-08-27 two-machine suite paste (2440/2/3) loaded: if it was a run-12 build, it is the first engine record for a committed sodiumxt binary | The record names no platform | S | owner |

**Engine.**

| # | Run | Where | Row | Green (in brief) |
|---|---|---|---|---|
| 1 | Preflight and suite paste (or `put sxSelfTest()`) on a **32-bit** Windows engine, the `x86-win32` DLL (the `x86_64-win32` one ran 106/106 on 2026-09-24 to 09-26, and the 2026-09-26 preflight read its `libsodium 1.0.22`), with `put sxVersion()` there | S5 | 23 | LOADED at 10; 106/0 with SHA3, ristretto and ChaCha20; `put sxVersion()` shows libsodium 1.0.22 |
| 2 | The same on a Mac (arm64; Intel too if available) | S5 | 24 | 10 and 106/0 |
| 4 | The same on a 32-bit Linux engine | S5 | 47 | the first x86-linux record |
| 5 | `sodiumxt/examples/sodium-demo.livecodescript` | S1 item 5 | 37 | all 7 tabs build, the About self-test green, the tamper case rejected (no boot self-check: a human judgement) |

### 2.2 torrentxt

- 85 public `bt*` handlers, 78 binds against 78 exports; coverage 85/85. **ABI 11**
  (`torrentxt/src/btx_abi.h` ("#define BTX_ABI_VERSION 11")), matching the `.lcb` and
  the committed binaries.
- The 2026-09-12 binaries carry the bounded rp1 queue, the 996-byte BEP44 cap and
  `alerts_dropped_alert` counting, reported through `btLastError()` until ABI 12:
  `torrentxt/src/torrent_shim.cpp` ("THE BOUNDED INBOUND QUEUE").
- Latest records: harness 106/106 in the suite paste on Linux, 2026-09-25, the
  996-byte caps and both `btAddTorrentFile` forms included, on the 2026-09-12
  `x86_64-linux` build by the maintainer's account (64-bit, "the latest builds"; the
  caps agree, since no committed Linux build before `421bab3` carries them): its
  first engine load, which closed engine #1; its libtorrent version was not printed
  (the tree pins 2.0.11 for Linux); again 106/106 on Linux on 2026-09-26 (the
  batch paste, the same machine by that account, and in a second report that
  day), when the day's preflight LOADED it at ABI 11 (still no libtorrent version
  printed; runbook section 8). Harness 106/106 in the suite paste on Windows,
  2026-09-24, on the 2026-09-12 `x86_64-win32` build by the maintainer's account
  (64-bit; its first engine load, and libtorrent 2.1.1's and
  `load_torrent_buffer`'s first RECORDED Windows run, the 2026-08-27 paste having
  recorded neither platform nor binaries; the 996-byte caps included), and again
  on 2026-09-25 and twice on 2026-09-26 (the batch paste in one launch, the
  second Run all's probe taking a fresh session; that evening's Windows
  preflight LOADED it at ABI 11, no libtorrent version printed); 101/101 on
  2026-08-17, 08-20 and 08-24, the destructive handlers' refusal legs included. The 2026-08-27 suite paste (2440/2/3,
  platform not recorded) had every folded member green, torrentxt included.
  Two-machine evidence: riptide (2026-08-13, 08-15) and a maintainer report of rp1 chat
  on one LAN (2026-08-27, no PASS lines). The 2026-08-17/20/24 harness runs and the
  riptide runs used binaries built before run 12. The 2026-08-27 session does not
  record which binaries it loaded (run 12 committed torrentxt's at 00:38 UTC that day).
- No dated record shows these running: the `examples/torrent-helpers.livecodescript`
  helpers (Engine #8); `btRemoveTorrent` with deleteFiles=true, which the harness skips
  by design; a real `btMoveStorage` move, proven only on its stale-id refusal leg
  (2026-08-17) (Engine #6).
- `torrent-quickshare`'s route table is case-exact since 2026-09-25 (hex route keys;
  `qsRouteLookupKey` mirrored in `tests/fileserver_golden.py` and driven against the
  demo), and its LAN editor's session token is compared as text since the check-23
  sweep of the same day; verified statically; needs an OXT pass (Engine #2's re-open).
- Its folder server refuses what nocloud's does since 2026-09-27 (coding #21, closed):
  a dot-leading segment and a `/_qs` or `/_edit` path no route answered are 404s on
  both transports, the listing hides dot-leading names, the LAN editor will not write
  one, and a clearweb subfolder keeps its trailing slash. `tools/check-script-vectors.py`
  runs the real serve paths, listing and editor write route over a folder carrying
  `.env` and `.git/config` against `tests/fileserver_golden.py`, which it now holds to
  the demo mirror by mirror (`torrentxt/CLAUDE.md`, "The Quick Share lineage");
  verified statically; needs an OXT pass (Engine #2's re-open; the onion half Engine #3).
  The same day's review closed three more ways past those guards, each pinned over a
  real folder: a request target with no leading `/` is read from the share root on
  both transports (before, the Tor path served a sibling folder named like the share,
  and the web link's first slash fix did too), and the editor's dot refusal reads a
  backslash as the separator `qsEditSafePath` makes it (nocloud's twins: nocloud #8).

**Coding.**

| # | Work | Why | Size | Blocked by |
|---|---|---|---|---|
| 1 | **ABI 12:** `A_RP1_QUEUE_OVERFLOW` and an alerts-dropped alert code, replacing the interim `btLastError()` reporting. Deliberately not prepared headlessly: this environment rebuilds only the x86_64-linux library, and a bump would leave four binaries answering 11 under a source saying 12 (the freshness gate refuses it, rule 5 forbids it) | Apps see a shed or a dropped alert only by reading the last error | M | dispatch (the same change as the rebuild of all five) |
| 2 | Pin Windows libtorrent to 2.0.11 (a vcpkg baseline or overlay, or FetchContent), or record 2.1.1 as accepted, D-08 style | The Windows build is a different upstream from the tested one | S + dispatch | owner |
| 8 | QuickShare's cross-action guard (design 7.3, guard 3): re-dropping a file already shared anonymously, with the Tor toggle off, seeds it publicly with no "also seed this publicly" confirmation; the `qsAssertNotClearnet` / `chAssertNotClearnet` predicates were never built. Build the confirmation, or record the guard as dropped | A mixing path the design said to refuse | S | owner |
| 11 | The `chAnon` tooltip, the `chHelp` text and the `chSetAnon` dialog in `torrent-dht-channels` say a channel is "reachable from the channel card alone": the strong derivability claim D-04 holds back until register #27's live half passes. Reword to the `svc=`-safe copy, or settle D-04 | Shipped copy ahead of its evidence | S | D-04 |
| 15 | *(optional)* About 55 code comments in 15 files cite "plan section N" of the deleted design brief (it resolves through git history, last changed `bf9b158`) | Pointers into history | S | none |
| 16 | Add the OpenSSL (Apache-2.0) notice: OpenSSL is statically linked into x86_64-linux (3.5.4), both Windows DLLs (3.6.4) and universal-mac (3.5.4), and neither `torrentxt/THIRD-PARTY-LICENSES.md` nor the root LICENSE's torrentxt row carries it | Binary redistribution obligation | S | owner (legal) |
| 17 | Acknowledge the positioning and distribution risk of shipping a BitTorrent client, which the design brief asked to flag before public release (TorrentXT has been public since 2026-09-23); the legitimate framing is resilient distribution of large payloads | Recorded risk, never signed off | S | owner |
| 19 | Refuse a non-hex btih in the shim: libtorrent 2.0.x's `magnet_uri.cpp` ignores `from_hex`'s failure (2.1.1 checks it), so `btx_add_magnet` adds a garbage info-hash on the Linux and mac builds, and a pre-Model-C QuickShare fed a `BTXTOR1:` code cut to 40 characters joins swarm b000...0. Both QuickShares' share-code checks now require hex (`qsIsHex`, 2026-09-24); the shim fix is a native change, so it rides a dispatch. The smoke test pins today's behaviour per libtorrent version | A malformed code joins a real swarm instead of refusing | S + dispatch | dispatch |
| 20 | A truncated LOCKED `BTXTOR1:` code is offered as plaintext: when the address survives and the verifier is cut off, `qsReceiveOnion` shows the "not encrypted, download anyway?" prompt and dials without a key; the encrypted header then refuses it, so nothing is saved, but only after a network dial and a misleading prompt. Distinguishing "unlocked" from "lock cut off" needs a marker the code format does not carry today | A misleading prompt and a needless dial | S | owner (code format) |
| 22 | **Windows short names past the dotfile guard**, both Quick Shares. `qsHasDotSegment` judges the name a visitor SENT, and on an NTFS volume that generates 8.3 names (by default the system volume, where a user's folders live) `.git` and `.env` also answer to `GIT~1` and `ENV~1` (Microsoft's documented 8.3 aliasing; Git for Windows guards the same alias of `.git`), so `GET /GIT~1/config` would pass the guard and `there is a file` would find `.git/config`. Refuse a segment of the `~` + digits short-name shape on Windows, or judge the long name (`longFilePath`) of what the path resolves to; pin it in `torrentxt/tools/check-script-vectors.py` and nocloud's gate | Found by reading at the 2026-09-27 review of #21's port: the guard half runs headlessly (`qsHasDotSegment("/GIT~1/config")` is false), the disk half is Windows behaviour no run here can show; not observed on an engine | S | a Windows engine to confirm |

**Engine.**

| # | Run | Where | Row | Green (in brief) |
|---|---|---|---|---|
| 2 | Re-opens: `torrent-quickshare`, `torrent-dht-channels`, `torrent-client`, `torrent-rp1-chat` | S1 items 3, 5 | 37 | boot self-check green, the card look; in `torrent-quickshare`, the Tor pill (`qsTorPill`, `430,8,612,32`) and the two transport toggles do not overlap the title or tagline, which closes register #30 (ONIONXT-INTEGRATION-PLAN 12.3; row 37 names it) |
| 3 | Quick Share with the Tor toggle ON; #31 (Anonymous ON / OFF / tor absent) | S2 items 3, 4 | 5, 21 | a share code with no torrent and no DHT call; #31's three behaviours |
| 4 | Closing-pass legs C (seed/leech hash-verified, resume across an OXT restart) and D (rp1 chat); `torrent-dht-channels` and `torrent-rp1-chat` on two machines | S3 items 1, 6 | 6 | each leg's PASS lines |
| 5 | #32, #33 and the Model C gate (plan 12.4); measure throughput in MB/s for register #28 in the same session | S4 | 21, 5 | the feed over the onion with the DHT off; a sha256-identical download; a capture with no swarm/DHT traffic; **settles D-04** |
| 6 | A legal ISO magnet to `torrentFinished` with a hash match; `btMoveStorage` moving a live torrent and `btRemoveTorrent` with deleteFiles=true deleting for real, by hand (the harness skips the delete path by design: its `stNote` in `torrentxt/tests/torrent-selftest.livecodescript` ("deletes real files: manual only")); a packaged fresh install per platform, whose standalone Model C probe reports "needs SodiumXT" distinctly from "no Tor" | NET; S1 per platform | 45 | as named |
| 7 | x86-win32, x86-linux, and a Mac (whose first load, one call, was on 2026-12-27) | S5 | 47, 24 | 106/0 on each row |
| 8 | The helper stack, `torrentxt/examples/torrent-helpers.livecodescript`: `btStartPolling`, `btStopPolling`, `btTorrentPollOnce`, `btFormatBytes`, `btStateName`. No harness calls them. `enet-internet-chat` carries a verbatim copy and calls `btStartPolling` when it hosts, but its 2026-08-27 record does not say the host path ran. A short check in the member harness, or a demo pass recorded by name, closes it | S1 | - | events drained to the target card, polling stopped cleanly, the two formatters' outputs recorded |

### 2.3 enetxt

- ENet 1.3.18, **ABI 2**, 23 public handlers; coverage 23/23. The 2026-09-12
  binaries carry the 2026-09-09 `enx_disconnect` handle-retire fix (`23a2914`).
- Latest records: the suite paste on Linux, 2026-09-25: folded 34/34 and the paste's
  own live loopback COMPLETED (127.0.0.1:27196: connect, the sealed ciphertext
  byte-for-byte, 60000 bytes reassembled into one message, a graceful disconnect),
  on the 2026-09-12 `x86_64-linux` build by the maintainer's account, and the same
  again on 2026-09-26 (the batch paste, its holds counted, suite-wide #16; the
  same machine by that account; twice that day), when the day's preflight
  LOADED it at ABI 2 and read `enet 1.3.18`, the pin (runbook section 8); the Windows
  pastes of 2026-09-24, 2026-09-25 and 2026-09-26 (twice in one launch), folded
  34/34 on the 2026-09-12 `x86_64-win32` DLL with that loopback stalled every
  time (1.3 #9); on 2026-09-26 the standalone `enet-selftest` on that machine
  (by the maintainer's account; presumably that DLL) ran 68/0/0 with its own async loopback
  COMPLETE and no `RUN NOT FINISHED` trailer, which closed engine #1 (runbook
  section 8 and 4.3), and that evening's Windows preflight read `enet 1.3.18`
  too; standalone selftest 2026-08-07; async loopback 2026-08-13; folded 34 on
  2026-08-20; `enet-lan-chat` on one Linux machine 2026-08-18; `enet-internet-chat`
  could not connect on one network 2026-08-27 (no hairpin, as expected).

**Coding.**

| # | Work | Why | Size | Blocked by |
|---|---|---|---|---|
| 5 | **A Re-run mid-run leaves the old pump chain queued** in `enet-selftest` (and in `datachannel-selftest`, which has the same shape): `stCleanup` sets the phase to done, but the queued `stPump` fires after `stRun` has set it back to connecting, so two chains pump the same hosts until `stFinish`. Not a cancel by name: `the pendingMessages` is engine-wide, so cancelling "stPump" would also cancel the other selftest's loopback (the suite core's `stCancelPump` note); a generation token that `stPump` checks is the shape, with a headless pin that counts the queued pumps after a mid-run Re-run | Harmless as far as a read and `tools/check-transport-holds.py`'s mid-run Re-run show (each phase transition is taken once, and both chains stop at done), but it is not what the harness means, and a later phase that acts twice would count twice. Found 2026-09-26 while fixing enetxt #4 and left in that work's report; recorded by its review, 2026-09-27; not observed on an engine | S | none |

**Engine.**

| # | Run | Where | Row | Green (in brief) |
|---|---|---|---|---|
| 2 | Closing-pass leg B (inbound UDP 27300 on the Host) | S3 item 1 | 6 | "peer connected"; text and binary with a NUL echoed byte-exact; a graceful disconnect |
| 3 | `enet-lan-chat` on two machines (UDP 27099) | S3 item 6 | 6 | joins and leaves announced; lines relayed through one `enBroadcast`; RTT on the dashboard; and (since 2026-09-27, the one-hold stop of `enetxt/CLAUDE.md` gotcha 7, verified statically and headlessly) closing it beside another ENet window on one machine leaves that window's hosts |
| 4 | `enet-internet-chat` across two networks | 2NET | 39 | INTERNET LIVE with a non-RFC-1918 remote |
| 5 | Suite paste on a Mac | S5 | 24 | LOADED at 2; the en1 sections green |
| 6 | *(optional)* `enPollLastError`'s throw paths (a dispatched handler that throws; a drain failure), after a small harness addition | S1 | - | the api-reference label on the throw paths flips |
| 7 | `enetxt/tests/enet-selftest.livecodescript` standalone again, now carrying its counted holds (its standalone async run closed on 2026-09-26 on Windows, 68/0/0, with the harness before them: enetxt's ledger) | S1 item 6 | - (runbook 4.3) | no `RUN NOT FINISHED` trailer; the run's counted holds (2026-09-26): `enDeinitialize returns 0` with the note "one enDeinitialize for each of this run's 2 counted enInitialize calls, and no more", and the no-op leg PASS with no other ENet window open (SKIP beside one) |

### 2.4 datachannelxt

- libdatachannel v0.24.5, `NO_MEDIA` by decision; **ABI 1**; 31 public handlers;
  coverage 31/31. The 2026-09-12 binaries carry the 2026-09-09 orphan-channel fix.
  Both Linux libraries need glibc 2.38 (1.1).
- Latest records: the suite paste on Linux, 2026-09-25: folded 39/39 and the paste's
  own live loopback COMPLETED (negotiated, both ends open, SCTP at or above its
  16 KiB floor, the large payload whole), on the 2026-09-12 `x86_64-linux` build by
  the maintainer's account (it needs glibc 2.38; Kubuntu 24.04 ships 2.39), and
  the same again on 2026-09-26 (the batch paste, its holds counted, suite-wide
  #16; the same machine by that account; twice that day), when the day's
  preflight LOADED it at ABI 1 and printed `libdatachannel v0.24.5`, the pin as
  the build records it (runbook section 8); the
  Windows pastes of 2026-09-24, 2026-09-25 and 2026-09-26 (twice in one launch),
  folded 39/39 on the 2026-09-12 `x86_64-win32` DLL with that loopback stalled
  every time (1.3 #9), and on 2026-09-26 the `datachannel-loopback` demo, by the
  maintainer's account "seems to work as intended" (not itemised; engine #1);
  first live
  loopback 2026-08-08; standalone async loopback
  2026-08-15; folded 39 on 2026-08-20; `datachannel-dht-chat` on one machine each on
  Linux and Windows 2026-08-18. On 2026-08-27 the maintainer reported a DHT-signalled
  WebRTC chat working on two machines on one LAN; the stack and the selected-pair
  type were not recorded.

**Coding.**

| # | Work | Why | Size | Blocked by |
|---|---|---|---|---|
| 5 | *(optional)* Remove the legacy `dcLocalDescription` transition shim (script gotcha 11) once no supported build emits the old event | The cleanup its own comment schedules | S | owner |
| 6 | Pin Windows OpenSSL, or record the acceptance as D-08 did for libsodium | Windows and mac ship different OpenSSL versions | S + dispatch | owner |
| 7 | Correct `datachannelxt/THIRD-PARTY-LICENSES.md`'s "OpenSSL is NOT bundled": the Windows DLLs (3.6.4) and the mac dylib (3.5.4) link it statically; add the Apache-2.0 notice | Binary redistribution obligation | S | owner (legal) |
| 8 | **`dcCleanup` is process-wide and uncounted.** `dcx_init` is an idempotent one-time init (`dcCreatePeer` also calls it implicitly); `dcx_cleanup` frees every peer and channel in the process and joins libdatachannel's threads, however many inits came first; and `dcPoll` drains one queue shared by the whole process. So any stack's `dcCleanup` ends every other DataChannel stack's peers. Callers: the suite paste (since 2026-09-25 only while it holds a `dcInit` of its own), `tests/preflight.livecodescript`'s `pfProbeDc` (a `dcInit` then a `dcCleanup`, generated by `tools/build-preflight.py`), `datachannel-selftest`, the DataChannel demos, `riptide-social`, and closing-pass legs A and E (since 2026-09-26 only while it holds a counted `dcInit` of its own: `cpDcInit` / `cpDcRelease`). Refcount init and cleanup in the shim, the implicit init included, or scope cleanup and polling to an owner. A native change: rebuilt binaries (rule 5) | Found reading the shim for the paste's counted holds, 2026-09-25; the paste and preflight halves shown in the headless model, not observed on an engine. Runbook row 48 says meanwhile to keep DataChannel stacks closed for a run that includes DataChannelXT | M | owner, then dispatch |
| 10 | **The DataChannel windows call `dcCleanup` with no hold of their own.** `datachannel-selftest`'s `stCleanup` calls it bare on every close and every Re-run (after a finished run whose `stFinish` already called it twice, and on a close with nothing run), and `datachannel-dht-chat`'s `wxStop` (its `closeStack`) gates it on `sHaveDc`, the extension PROBE, so a close with Start never pressed calls it too. `dcCleanup` frees every peer in the process (#8), so each such call ends another window's peers (the suite paste's cross row mid-run, a chat) with nothing of its own to give back. Count `dcInit` the way the suite paste and the closing pass do (`suDcInit` / `suDcRelease`, `cpDcInit` / `cpDcRelease`: a refused init is none, the release only with a hold) and drive both in `tools/check-transport-holds.py`, a fixture planting the bare call back. (`datachannel-loopback` initializes on open, so its close usually has a hold, but its `closeStack` calls `dcCleanup` unconditionally, so a close whose open stopped short of `lbStart`'s `dcInit`, or whose `dcInit` threw, has none: the shape the enetxt chat demos had until 2026-09-27, when a drive found that the path this plan called harmless there was not; count it with the rest. `riptide-social` sets its `sDcInit` guard only on a 0) | The script half of #8's class, which a refcount in the shim would close outright; until then a count narrows it to a window that really holds DataChannel. Found 2026-09-26 by reading, while fixing the closing pass's flag (suite-wide #20); not observed on an engine | S | none |

**Engine.**

| # | Run | Where | Row | Green (in brief) |
|---|---|---|---|---|
| 1 | `datachannel-loopback`: **the only member demo with no itemised engine record** (the maintainer's account of 2026-09-26, on the Windows machine, is "seems to work as intended", no more; runbook section 8) | S1 item 5 | 37 | connected + open on both sides; chat in both panes; the boot self-check green |
| 2 | `datachannel-selftest` standalone on the 2026-09-12 binaries (Windows; Linux with glibc 2.38 or newer), recording which library loaded. The paste's own loopback completed on Linux 2026-09-25 on the `x86_64-linux` build (the maintainer's account) and stalled on Windows 2026-09-24 to 09-26 (1.3 #9); the standalone harness's own async loopback has not run since 2026-08-15 | S1 item 6 | - (runbook 4.2) | green, no trailer |
| 3 | Closing-pass leg E, and `datachannel-dht-chat` on two machines recorded BY NAME (the 2026-08-27 one-LAN report does not say whether the demo or leg E ran; its getting-started section 6 flow has no recorded run either) | S3 items 1, 6 | 6 | OPEN across machines; the record names the stack, both platforms and the selected ICE pair type |
| 4 | Leg E or the DHT chat across two networks | 2NET | 40 | a `srflx` / `prflx` pair (record `relay` honestly if both NATs force TURN) |
| 5 | Browser interop: `datachannelxt/docs/browser-interop.md` (the page and its OXT half landed 2026-09-24; the page was exercised in headless Chromium against the committed `.so` through its C ABI, which proves neither the `.lcb` binding nor an engine) | S1 + a browser | 40 | the channel opens; text arrives as a string, `dcSendData` as an ArrayBuffer |
| 6 | Suite paste on a Mac | S5 | 24 | the dc sections green on the two-slice-lipo dylib |

### 2.5 onionxt

- Pure script; coverage 37/48 (the 11 exemptions are engine socket callbacks and
  watchdogs; the 3 live-daemon ones retired 2026-09-24 to harness calls on their
  refusal paths).
- The **live-Tor core is engine-proven** from the early bring-up (before 2026-08-08),
  `oxh*` hosting included; the offline self-test ran 74/0/1 in the suite paste on
  Windows (2026-09-24 to 09-26) and Linux (2026-09-25 and 09-26), 61/0 on
  2026-08-17 (Windows);
  coinxt's wallet logs show `oxDial` reaching third-party v3 onions (2026-09-02/03).
- Static only: Mode B; an OnionXT-to-OnionXT dial; the live-accept socket id; the
  2026-08-23/24 socket-message split on a live socket; the 2026-09-09 `oxWrite`
  capture and callback pins; the four B.12 hypotheses.

**Coding.**

| # | Work | Why | Size | Blocked by |
|---|---|---|---|---|
| 2 | Mode B's lifecycle: no stdout capture, no `close process`, no torrc or DataDirectory cleanup, fixed ports, and `oxStopTor` cannot stop a child whose control connection never authenticated. `onionxt/docs/07-tor-lifecycle.md` now describes the code as it is; decide whether to implement these | A lifecycle the docs once promised | S-M | after leg F (D-07 keeps Mode B optional) |

**Engine.**

| # | Run | Where | Row | Green (in brief) |
|---|---|---|---|---|
| 1 | `onionxt-demo` with **no tor**, then its About self-test; the `onion-httpd` spike | S1 item 5 | 37 | probes fail closed; `oxSelfTest` green; the spike builds |
| 2 | The demo against a system tor with the B.12 probes, `oxWrite` into a closed stream, and N services live at once (one per anon channel) | S2 item 1 | 44 | a second service on the same local port refused; the raw accepted socket id recorded (engine note 6.2's live half); a stale `close socket` tolerated; the topStack callback owner; the write errors |
| 3 | Closing-pass **leg F** on 9250/9251 beside the system tor (trap 5.3.1) | S2 item 2 | 4 | control authenticated against the LAUNCHED tor; bootstrap 100% (read through the control port); exact bytes echoed; `oxStopTor` twice; the processId recorded and whether the child exits (engine note 6.3). Also the first OnionXT-to-OnionXT dial |
| 4 | Negative paths: a wrong cookie; a bad onion, scoped to an `ExtendedErrors` `0xF*` REP for a well-formed v3 onion that does not exist, with the SocksPort set to `ExtendedErrors` (the mapped REP `0x01` on a retired v2 onion already failed closed on an engine, 2026-09-02, coin-wallet log); a stalled daemon; a double close; a peer vanishing mid-handshake; a descriptor that never publishes; and a cold-start bootstrap that shows progress and never freezes the UI. In the same run, observe `socketTimeout`, including whether it repeats while a read or write is pending, and (after coding #4) which timeout path fired | S2 item 8 | 44 (the last three not yet in it) | each fails closed with a readable reason, none hangs; engine note 6.1 promoted from DOCUMENTED to OBSERVED with a date, or rewritten |
| 5 | The 2026-08-23 `pass` lines and the 2026-08-24 wrapper split on a live socket, including an embedder (nocloud) calling the named functions | S2 | 22, 44 | foreign sockets pass through; nothing hangs |
| 6 | The round trip: two OXT processes or machines, tor and sodiumxt (after coding #5) | S2 item 9 / S4 | 44 | a SodiumXT-sealed message B to A and back, authenticated, both IPs behind Tor |

### 2.6 coinxt

- 95 public handlers (44 in the `.lcb`, 51 in script); coverage 95/95. **ABI 7** in
  the shim, the `.lcb` and all five binaries (2026-09-12).
- Library: 296/296 in the suite paste, Windows, 2026-09-24, on the 2026-09-12
  `x86_64-win32` DLL (64-bit by the maintainer's account): ABI 7's six
  `cxPubkeyCombine` checks ran green (its first engine run); again 296/296 on
  2026-09-25, on Linux on the 2026-09-12 `x86_64-linux` library by the
  maintainer's account (`cxCheckABI` passed: ABI 7) and on Windows on, by
  inference, the same DLL; 299/299 on Linux on 2026-09-26 (the batch paste, the
  same library by that account, and in a second report that day), row #8's three
  new bech32 lines included (below), and the day's preflight LOADED it at ABI 7
  (`cxCheckABI` silent; runbook section 8); 299/299 on Windows that evening, twice in one
  launch, the three bech32 lines green there too, and that evening's Windows preflight
  LOADED it at ABI 7; 290/290 at ABI 6, Windows x64, 2026-08-24 (BIP-341).
- Row #8's exact-integer bounds (2026-09-25: `is an integer` in `cxBech32EncodeValues`, digit
  bounds before the arithmetic, `cwAmountAdd` for sums, the boot self-check's `div` / `mod`
  round trip) and its review's three (2026-09-26: `cwExpandExponent`'s exponent, every
  coinxt-demo counter field, coin-selftest's message-checked bech32 refusals). The library's
  half RAN green on Linux and on Windows on 2026-09-26 (the batch paste): `cxBech32EncodeValues`'
  `is an integer` refused one ulp above 3 and -1e-15 through coin-selftest's
  message-checked lines, and "3e0" encoded exactly as 3 (engine note 2.12). The rest,
  in the wallet, wallet-core and coinxt-demo, which the paste does not carry, is
  verified statically; needs an OXT pass (`coinxt/CLAUDE.md`).
- Rows #9-#11 closed 2026-09-26 (`coinxt/CLAUDE.md`): the library's encoders take
  their integers as digits at most 2^53 (`cxCheckedWhole`; the paste and coin-selftest
  carry it, with its refusal lines for the next run), a backend's integers are
  bounded at their parse, every sum of coin values goes through `cwAmountAdd`, and
  mBTC is read and written by moving the point in text. Every fix's old spelling is
  planted back on each gate run and must fail its vectors. The same day's review
  narrowed `cxEthLegacyEncode`'s recovery id to EIP-155's 0 or 1 (the first bound, 3,
  let 2 on chain 1 write chain 2's v), sent Core's coin values through
  `waCheckedCount` too (listunspent and a scan took a negative coin), made a scan
  refuse a coin height past 2^53 and commit its chain tip after the last check
  that can refuse it, and held every
  source-pinned sum by its writes, planting a bare `+` into each as a wrong fix.
  A second review (2026-09-28) settled the indexes the library USES on their digits
  too (`cxCheckedIndex`: `cxHdDeriveChild` took "1e1" as child 10 and an empty index
  as child 0, and the three sighash builders took an input index of 1.5 through a
  number range test to a chunk index), held `cxEth1559Encode`'s y-parity to the
  legacy recovery id's 0 or 1 (coin-selftest and the paste carry four lines for these
  for the next run), and took Core's listtransactions fee's minus off as text (off by
  arithmetic, the engine writes the fee with the default numberFormat's six decimals,
  INFERRED), each held by vectors its old line fails. Verified statically; needs an
  OXT pass.
- Hex compares off `is`'s number path (engine note 2.11), 2026-09-26: check 23's 27 wallet
  findings through `cwSameHex` / `cwHexCompare` (one a version number, renamed), then a
  hand sweep's 15 more no name rule sees (PSBT signing's three scriptPubKey checks,
  BIP-322's key check, PSBT combining, the script-type and segwit-marker literals,
  `kCwScalarZero`, the inspect wait, the coinbase test, Electrum's seed prefix, the
  xpub fingerprints), each pinned by a tier-5 vector in `check-wallet-vectors.py` that
  fails with the site undone. Its review the same day found what the sweep had passed:
  coinxt-demo's EIP-55 test (`tPlain is not toLower(tPlain)`, false for every address
  because `is` folds case, so a mixed-case recipient with a mistyped letter was never
  checked; `cdIsMixedCase` decides by byte value, `check-script-vectors.py` tier 2b runs
  it with `is` folded), and coin-selftest's bare asserts of four `0x` Ethereum addresses,
  the 32-zero BIP-39 entropy and every Base58, WIF and xprv constant (now `stSameText` /
  `stSameHex`, held by `check-selftest-vectors.py`). Verified statically; needs an OXT
  pass (the 2026-09-26 Windows paste was presumably `a812580`'s, which carries
  coin-selftest's rewrite, but its lines read the same either way).
- The wallet (`kWaVersion` 1.2.0, 13 screens) has engine logs from 2026-08-31 to
  2026-09-03: all four transports over clearnet and Tor, RBF, CPFP, a legacy broadcast
  (`7978bdd2...`, 2026-09-02), and in the tenth log the silent-payment send, an
  inscription reveal and a vault payment. Its surface from 2026-09-04 is headless only.

**Coding.**

| # | Work | Why | Size | Blocked by |
|---|---|---|---|---|
| 1 | Wire `verify-independent-decoder.py --require` (with its pip installs) into the release job, or re-decide D-17 on true facts | D-17's premise is false (1.4); the check last ran 2026-08-13 | S | owner |
| 2 | Per-push CI is Linux only: add Windows lanes (a MinGW build and KATs on a Windows runner, including a 32-bit Python for the x86 DLL) and a mac lane, or record that dispatch-only is permanent | The x86-win32 DLL may never have executed anywhere (CI's Windows KAT step is x86_64 only, and the Windows engine runs of 2026-09-24 and 09-25 loaded the 64-bit DLL, by the maintainer's account) | M | owner |
| 3 | The rest of the Core plan: a `verifymessage` second opinion on the 2011-format signed message (allowlisted in `kWaCoreMethods`, called by nothing); JSON-RPC batching for the Core backends (one POST per request today); a Node-screen card for the regtest sandbox's own mining address (Mine pays the wallet's first address) | Named as left in `coinxt/docs/bitcoin-core-plan.md` | M | none |
| 4 | Restoring past the gap limit: a sync never extends the address window (windows extend on demand since 2026-09-03, a sync does not), so a restored wallet whose whole window is used can miss funds | Funds a restore cannot see | M | owner (it changes what a sync is) |
| 7 | Chain inclusion: the wallet verifies no inclusion proof (no `get_merkle`, `gettxoutproof` or `getblockheader` in any script), so "confirmed" is the backend's word | A trust gap stated by the 2026-09-08 research, still true | M-L | owner (scope) |
| 12 | Decide what the History screen shows for an UNKNOWN amount: `cwSatToBtc` prints an empty amount as "0.00000000", because the engine orders empty as 0 (`coinxt/CLAUDE.md` records the question the 2026-09-25 census raised) | A blank may say "unknown" more honestly than a zero | S | owner |
| 13 | **The wallet's own typed and saved integers still ask `is an integer`, or nothing.** Rows #9-#11 settled what a backend reports, what the wallet sums and what the library writes (2026-09-26, `coinxt/CLAUDE.md`); left are coin-wallet's reads of its own screens and file: the account number (`wl_account`) and a multisig's m (`wl_m`) on the Wallet screen, and a lock recipe's height and index read back from the wallet file (`waLeafKeyFrom`), each `is an integer` and then `+ 0`, so "1e3" is 1000 and twenty nines rounds (the `+ 0` also hands CoinXT a clean number, so its own digit guards cannot see the typed spelling); the Send screen's locktime (`sd_locktime`, in `waBuildSpend`), `is an integer` alone (since row #10 CoinXT's encoders refuse what then reaches them malformed, so a typed "1e3" is refused at the build, not read as 1000); the wallet file's own `account` and `m` lines (`tValue + 0` in the loader, with no shape check at all, so "abc" is an engine error there, which the loader's catch reports as a file that did not parse); and a coin typed on the offline Coins screen (`waAddManualCoin`: its vout is `cwTrim(tVout) + 0`, its amount may be NEGATIVE, since `cwParseAmount` reads a minus, and the coin is appended to the coin table without `waCoinTotal`, the bound every merge takes, so there only the balance's own `cwAmountAdd` refuses a total past 2^53, on every repaint). Settle each on its digits with a bound (the account and m through `waWholeInRange`, which decides on the digits since 2026-09-26; the recipe's height below 500000000 as `waLockPrepare` already bounds it; the manual coin's vout through `waCheckedCount`, its amount at least 1 sat, and the coin through `waCoinTotal` before it is appended), each with a vector that fails on the old line | The person's own typing and the wallet's own file, not a stranger's, so no payment is at stake the way a backend's number put one; the class rows #8-#11 closed. Found by the row #9 sweep, 2026-09-26; the locktime, the file's `account` and `m` lines and the manual coin by its review the same day | S | none |

**Engine.**

| # | Run | Where | Row | Green (in brief) |
|---|---|---|---|---|
| 1 | **Row Q's wallet half:** silent-payment receiving in `coin-wallet` on testnet (the "secp256k1 keys" section's six `cxPubkeyCombine` lines ran green 2026-09-24, and on Linux and Windows 2026-09-25) | S1 + NET | Q | Inspect repaints `FOUND:` from the socket callback; Save writes an `sp` line; a second Inspect makes no request |
| 2 | `coinxt/examples/coinxt-demo.livecodescript` | S1 item 5 | 37 | the test mnemonic's published BIP-84 / BIP-44 / ETH addresses; sign/verify; the P2WPKH and EIP-1559 transactions decode; an EIP-1559 recipient written in mixed case with one letter's case flipped is refused (the 2026-09-26 EIP-55 fix) |
| 3 | The four-family broadcast: record the legacy P2PKH spend (`7978bdd2...`, 2026-09-02); still owed are native P2WPKH from the wallet, EIP-1559 on Sepolia from the demo (broadcast externally) and EIP-155 from the message box | NET (testnet and Sepolia funds) | 43 | each transaction accepted by the network |
| 4 | The wallet's surface since 2026-09-04, and legs the logs did not reach, shortest first: the boot record; BOLT11 and runestone Inspects (a mainnet backend); the Ordinals screen (prepare, save and reopen, fund on signet or testnet4, reveal); the Vault (lock, pay, then spend after its height with a node accepting it); BIP-322 from a taproot wallet verified in Core or Sparrow; testnet4 with a BIP-329 export and import; Electrum on the mainnet onion (port 110); the Update-from-main swap; the right-click selection fix and three corrected menu items; the stale-answer skip, paint and pump timing and the mixed tip+fees batch; a backend un-marking a coin it still lists, and Esplora's 400 body in the log; CPFP on a foreign transaction; an Electrum-format seed opening real coins; the 2026-09-10 audit fixes (a refused socket, a non-ASCII label saved and reopened, the boot record's four address lines, the new `cw*` shapes); the 2026-09-26 hex-compare rewrites (broadcast marks, the bump guard, CPFP coins, the raw-transaction check, the PSBT, multisig, taproot and BOLT11 key matches: on ordinary txids a broadcast, RBF and CPFP run shows they did not regress) | S2 + NET | 43 | each `coinxt/docs/wallet.md` line's own criterion |
| 5 | A Bitcoin Core 26+ regtest node: the Node-screen sandbox (Start, Mine, Reorg, Stop), the autotest once, `core-rpc` and `core-cli` (+ tor and the node as an onion for `core-tor`). Settle the plan's section 11 risks: HTTP/1.1 keep-alive and megabyte `Content-Length` replies over a LiveCode socket (fallback `Connection: close`), the pruned-node rescan refusal offering the scan tier, and on Windows the cookie under `%APPDATA%\Bitcoin` and console flashes | S1 + a local node (+ tor) | 43 | every "Not run against a node" line in wallet.md flips |
| 6 | Suite paste on a Mac and on a 32-bit Windows engine | S5 | 24, 47 | `cxCheckABI` silent; the coinxt sections green |
| 7 | Open the wallet once on each engine: the boot self-check's "two exponent-form txids are two values, in hex order" line is the first engine reading of `cwSameHex` / `cwHexCompare` at a number-like pair (engine note 2.11) | S1 | 43 | the line PASS |

### 2.7 nostrxt

- Two files: the `nx*` core (81 handlers) and the `nxr*` relay client (23); coverage
  104/104. NIPs 01, 19/21, 44 v2, 42 (build and answer), 13, 05, 11, 65 (build and
  parse).
- **The core is ENGINE-PROVEN 2026-08-24:** 274/0/2 in the suite paste (the 2 skips
  are the relay section, which is not in the paste); 277/0/2 on Windows 2026-09-24
  to 09-26 and on Linux 2026-09-25 and 09-26, the 2026-09-09 fix's pins and the
  278 floor included.
  **The relay SEND half was live-proven 2026-08-24** against wss://nos.lol: connect,
  handshake, publish, ok-true.
- Static only: the receive leg, NIP-42, every `ws://` path, TLS on a bad certificate,
  and the 2026-09-09 guard-nesting change's third site (`nxPowCheck`), which no
  harness runs.

**Coding.**

| # | Work | Why | Size | Blocked by |
|---|---|---|---|---|
| 5 | Phase 9 scope: NIP-17 private DMs over NIP-59 gift wrap (the cipher and NIP-44 blockers cleared 2026-08-23/24; pin the published vectors first); NIP-59 as its own layer; NIP-65 outbox routing and a relay pool as a third file over `nxr*`; `.onion` relays over OnionXT (needs a transport seam in `nxrConnect`); NIP-44's extended length (blocked on upstream vectors). Each lands with vectors or is declined with a reason | Scope, not debt | M-L | owner |

**Engine.**

| # | Run | Where | Row | Green (in brief) |
|---|---|---|---|---|
| 1 | **The receive leg** from `nostrxt-demo`: Connect, Subscribe (kind 1) | NET (CoinXT + SodiumXT installed) | 34 | EVENTs that verify with no `REFUSED`, then EOSE |
| 2 | NIP-42 plus CLOSED and NOTICE (the demo's Answer auth, Unsubscribe and Send raw controls, 2026-09-24), recording the ok/closed reason texts real relays send (docs/05 VERIFY item 9) | a relay that demands auth | 34 | `ok <id>: true` for the kind-22242 event; a `closed` reason starting `auth-required:` |
| 3 | The `ws://` leg against nostr-rs-relay or strfry on loopback | a local relay | 34 | open, publish ok, subscribe returns the event, a ping answered, a clean teardown |
| 4 | **A bad certificate** (self-signed, expired or wrong host); in the same session record whether SNI is sent, which TLS versions negotiate, and how a TLS failure is delivered | NET | 34 | a `socketError` means refused; "the server did not upgrade" means it fails OPEN. Record it in engine note 6.8 whatever it is |
| 5 | Forced negatives: a non-websocket server (fail closed at the 101 check), a handshake timeout (the 20 s watchdog), a mid-session close | NET or a local server | - (add to 34) | each fails closed with a reason |
| 6 | Socket behaviour: whether a large `write to socket` blocks, queues or partially writes; whether the engine-global `socketTimeoutInterval` set by `nxrConnect` disturbs a co-loaded library's sockets (docs/05 VERIFY 5); the close-handshake ordering (VERIFY 8) | NET + OnionXT co-loaded | - (add to 34) | measured and recorded in engine notes |
| 7 | The demo's own test button (`ndTests`), whose relay section SKIPs in the paste | S1 item 5 | 37 | 17 sections, 0 failed, 0 skipped |
| 8 | Message-box probe: raw `base64Encode` emission (does it wrap, how) for the VERIFY at `nxB64Encode` (docs/07 "Other engine unknowns") | S1 | P | as the runbook states |
| 9 | *(optional)* The byte-loop JSON parse on a ~100 KB kind-30023 event, and `nxByteXor` masking on a 1 MB frame (optimise only after an observed stall; docs/07 "Measure before optimizing") | S1 | - | timings recorded |

### 2.8 box2dxt

- Box2D v3.1.0: 376 public `b2*` handlers plus the pure-script Kit's 316 `b2k*`. Kit
  coverage 316/316; the raw binding 133/376, the other 243 held as a floor.
- Records: harness v32 385/0 in the suite paste on Windows (2026-09-24, 09-25 and
  twice on 09-26, `playLoudness` read back exact every time; the 09-26 runs'
  slab-fall y 836.252747 again, and that evening's Windows preflight READ ABI 4
  through `b2Version()`) and Linux (2026-09-25 and 09-26; the
  2026-09-26 run's slab-fall y printed Windows' 836.252747, not 2026-09-25 Linux's
  836.252708, its cause not recorded: `box2dxt/CLAUDE.md`'s ledger; a second
  report that day printed 836.252747 again, which rules out run-to-run variation
  within that day and nothing more, and the day's preflight READ ABI 4 through
  `b2Version()`); v30 375/0
  Windows (2026-08-20), 374/1 Linux (2026-08-21; the line
  is `playLoudness` readback, engine note 5.4, a printed note since v31, and the
  2026-09-25 Linux run read the same constant 0). v31 (374 expected) has no record
  of its own: the 2026-08-24 paste's zero failures make it green by inference only.
- Six desktop platforms committed; the universal-mac dylib (ABI 4) first met an engine
  on 2026-12-27, for one call (runbook section 8). It was rebuilt byte-identical by both
  release runs (1.1). CI's smoke test enters all 370 LC_API exports under ASan/UBSan.
  Risk R1 has Win32 verdicts only (2026-06-10).
- Harness v32 (2026-09-24) drives the ten 2026-09-09 delimiter-fixed Kit handlers
  under a caller's tab; it ran 385/0 on Windows on 2026-09-24, on the suite paste's
  1200-wide card, and its two lines answered engine note 2.3 there: a caller's tab
  does not reach a called handler, and a Kit call leaves its caller's delimiter
  alone. That closed coding #10 (restore the ten handlers' delimiter only if a
  callee's comma leaked back: it did not). Linux gave the same two answers on
  2026-09-25 (385/0 on the same card), which closed engine #1, and Windows gave
  them again the same day. Both references name
  every handler (376/376 raw, 316/316 Kit), held by `tools/check-reference-docs.py`.
- Harness v33 (2026-10-08) adds 20 assertions (405 expected) for the Kit half of
  the platformer's first-run import: a persisting atlas load stamps its regions on
  its source image and a later load adopts that stamp with no file
  (`b2kSheetAdoptAtlas`), a sound clip saved in the stack is adopted by name
  (`b2kSoundClip`), and the orphan sweep is one backward pass. With it the
  platformer imports every frame, flip and tone on its first open and offers a
  save; a saved copy runs with no art folder and no re-import (a level's BUILD is
  not saved: its Box2D world is native, so each level start still makes its
  bodies and controls). Verified statically; needs an OXT pass (engine #7).
- The same day the platformer's level builds went quiet (example-only, harness
  unchanged): `pfStartGame` tears down and builds with messages and the screen
  locked (engine note 5.15: in the IDE each scripted create, rename and delete
  runs IDE script and queues a broadcast), and syncs the level picker while
  still locked, because an option menu's `menuHistory` set sends `menuPick`
  (engine note 5.14): the picker's jump had built every flag-advanced level
  twice and zeroed the run's banks. The debug overlay prints each build's time.
  Verified statically; needs an OXT pass (engine #8).
- Also 2026-10-08: `tools/check-platformer-levels.py` PLAYS the platformer
  headlessly, on a model of the engine over the committed `x86_64-linux` library
  (riptide's runner's interpreter; the engine's rules read from its source): the
  first-run import and save, the saved stack reopened with no art folder (it must
  read no file), and Cancel at the folder prompt, each played L1 to the L7 win
  with every key, door, switch, coin, gem, star, checkpoint, ?-box and brick
  taken. It fails a level built twice, a picker `menuPick`, a create/delete/rename
  message mid-build with messages unlocked, an error no `try` catches or an
  undesigned caught one, a tripped sound system and a build past its statement
  budget; `tools/test-platformer-levels.py` seeds a defect of each class (the old
  L4 loop among them) and requires each to fail by name. Its first run found the
  no-art build making the placeholder hero's image and slices with messages on;
  fixed (`pfEmbedPlaceholder` under the build's lock). It needs riptide and
  nostrxt beside box2dxt (the registry's gate siblings). Verified statically +
  headless; needs an OXT pass (engine #7, #8).
- 2026-11-21: `b2LoadNativeLibError` bound `dlerror` returning a `ZString`, which the
  engine frees (engine note 6.18). Under lc-run on Linux its first answer after a
  failed `b2LoadNativeLib` was empty (6.19) and the process then aborted with a double
  free. The reason is now read at the failure and kept, for `b2LoadNativeLib` and
  `b2LoadNativeLibHere`; a scratch lc-run probe passed three runs out of three, and
  harness v36's `stTestLoaderErrorKept` asserts it on a Linux engine (engine #9). The
  checker's check 24 now refuses the form in every member. Verified under lc-run;
  needs an OXT pass.

**Coding.**

| # | Work | Why | Size | Blocked by |
|---|---|---|---|---|
| 2 | **The x86-linux glibc regression, 2.17 to 2.34:** build that release row in a `manylinux2014_i686` container (as `native-box2dxt.yml` already does), or publish the floor | A silent portability regression | M | dispatch; revisit D-03 |
| 4 | Platformer polish that can be done in the tree: the dev level-picker behind the debug toggle, or styled as intentional; sweep unused handlers and the dead camera-fallback paths; extend `tools/audit-platformer.py` to the vertical L7; check the win-screen summary (time, falls, gems, stars, coin score, hero, a "flawless run" callout); retune `pfMakeCoin`'s coin-tier thresholds if wanted | The code half of the polish plan | M | none |
| 5 | The raw `b2*` script ratchet: 243 handlers named by no script | Blind assertions against a foreign-bound API would mostly be test bugs | L | engine |
| 8 | Point `box2dxt/README.md`'s build badge at the member repository's own `native.yml` once that lane has run | It still points at the suite lane | S | the first member-repository run |
| 11 | Native shim defects found statically 2026-09-24, each a shim change that needs its binaries rebuilt by a dispatch (rule 5): the per-type joint accessors (`src/box2d_lc.c` near 1610-1712) check that the handle is live, not the joint's type, so a wrong-type joint reaches Box2D, and `b2lc_joint_type` answers 0 for both a distance joint and a stale handle; `b2lc_shape_polygon_update` on a non-polygon zeroes the count but keeps the previous radius; the committed Linux `.so` files carry SONAME `libbox2dxt.so` (`BOX2DXT_BARE_SONAME` is OFF), so `b2LoadNativeLib` / `b2LoadNativeLibHere` cannot preload them. All three are documented in `box2dxt/docs/api-reference.md` | Wrong answers a script cannot tell apart | S + dispatch | dispatch |
| 13 | An lc-run lane for the binding, as oscxt's and midixt's native lanes have: `native-box2dxt.yml` compiles no LCB, so the loader fix's checks (2026-11-21) ran in a scratch probe only | A binding fix should have a test CI runs on every change | S | none |

Parked by D-19 (2026-08-27, "triggers stand"), not scheduled: Wave 8 builder
cross-pollination, `b2kScene*` and enemy-pattern promotion (when a second game needs
them), streamed music, multi-player controller keying, the snake/serpent audit
extension, true multi-layer parallax (waits on transparent overlay art).

**Engine.**

| # | Run | Where | Row | Green (in brief) |
|---|---|---|---|---|
| 2 | The five games from `start-here.livecodescript`: `box2dxt-demo`, `-platformer`, `-slingshot`, `-contraption-builder`, `-spike-gamekit` | S1 item 5 (Windows, Linux) | 38 | each builds on FIRST open; the contraption Images panel does not throw; the platformer card fade reveals the level and the L7 camera works; slingshot's own list passes |
| 3 | Risk R1: `box2dxt-spike-gamekit` on Linux and a Mac, recording the S1-S12 verdicts | S1 + S5 | 38 | the verdicts |
| 4 | PARTLY DONE 2026-12-27: the first Mac load, the published `.lce` installed on a GitHub Mac and `b2Version()` 4 (runbook section 8). OWED: the paste section and the spike on a Mac | S5 | 24 | as named |
| 5 | The platformer polish pass with the owner: facing and scale clean on every sprite in all 7 levels (hitbox vs art, bind offsets, HUD scale, the heart/portrait row); feel locked (move and jump speeds, coyote/buffer/jump-cut, air and wall jumps, dash, springs, swimming, lifts, conveyors); fair hazard timing and an intentional L1-to-L7 ramp; scenery placed by eye; consistent particles; every action audibly cued, nothing doubled; an accurate pause/help overlay; the first 30 s need no unexplained move; transition-card cosmetics and light card text on L6/L7; the parallax seam; each hero skin clean across idle/walk/jump/duck/climb | S1 + PERSON | - | the owner's sign-off |
| 6 | A fresh-machine package run: build with `tools/make-release.py`, install on a clean machine, play end to end | S1 (a clean machine) | - | installs and runs |
| 7 | The platformer's first-run import (harness v33, 2026-10-08): open it from a fresh launch with its art folder present, let the import finish and accept the save; quit, move the art folder away, reopen the SAVED stack and play L1 to L7; then Shift+Reset re-imports | S1 item 5 (Windows, Linux) | 38 | no folder prompt after the save; every sprite, flip and sound present in the saved copy; the paste's box2dxt row at 405/0 |
| 8 | The platformer's quiet build (2026-10-08): in the saved stack, R on L1 and a flag advance from L1, each with the IDE's project browser open and then closed, noting the debug overlay's (`) build and first-frame times; then play on to the L7 win; once more from a fresh copy with Cancel at the folder prompt (the no-art build, quiet since the level gate's first run) | S1 item 5 (Windows, Linux) | 38 | a flag advance builds once (one card hold); the times recorded; the win screen's totals cover all seven levels |
| 9 | Harness v36's `stTestLoaderErrorKept` in the suite paste on a Linux engine (2026-11-21's loader fix) | S1 (Linux) | - | its eight lines green, the first reason naming its path |

### 2.9 curlxt

- Joined 2026-11-14: libcurl 8.22.0 and libssh2 1.11.1 behind the `cux_*` shim (ABI 1),
  the `cu*` binding and helpers, and the tsNet calls by name (`tsNet*`), written from
  tsNet's public dictionary only (`curlxt/docs/tsnet-compat.md`). Records: the shim's
  smoke test (90 checks, clean under ASan/UBSan) and a headless run of both script
  layers over the built library against loopback HTTP and SMTP servers, in its gates.
  No engine had loaded it when it joined; since then Windows x86-64 has (2026-11-14 and
  2026-11-15), and OXT-Beyond's headless Linux server engine (2026-11-21, below), by the
  records in `curlxt/README.md`, Status.
- Binaries: none committed when it joined; the first release-binaries dispatch lands
  them (its rows ride `cmake-members` and `mac-lipo`), and the change after it lists
  the platforms in `check-binary-freshness.py`'s `ships` row. Since 2026-11-21 all ten
  committed libraries are an ABI 2 build: run 44825160471's (from ac22df8, commit 02b4238),
  then, with the 0.2.1 shim, run 44925581646's (from eadc350, commit a336ba5).
- Publishing: `SethMorrowSoftware/curlxt` was adopted on 2026-11-15 (publish-members run
  43681066515 at 3a5a9e0, 1 commit), and each green main publishes it from then on.
- WebSockets, 2026-11-20 (ABI 2): `ws://` and `wss://` on libcurl's own WebSocket support,
  as new handlers only (`cuWs*` in the binding, `cuWsOpen` and its messages in the helpers).
  Records: the smoke test's WebSocket sections against a server it runs itself, clean
  under ASan/UBSan, and a headless run of the helpers' calls over the built library
  against `ws://` and `wss://` servers, in its gates. On 2026-11-21 OXT-Beyond
  0.2.7-rc.6's headless Linux server engine ran `curlxt/tests/engine-selftest.lc` over a
  library built from the tree (138 checks, none failed): every public handler of the
  binding, requests through the binding and the helpers, and `ws://` and `wss://` sockets
  through the binding and the helpers' timer; the same day again over the committed
  `x86_64-linux` library (run 44825160471), 138 checks, none failed, and over run
  44925581646's (the 0.2.1 shim), 141 checks, none failed. The native lane's
  `engine` job runs it on every change. OXT-Beyond 0.2.8-dp.1's IDE on Windows opened them
  the same day: `ws://` in curlxt Live's scenes, and `wss://` over Schannel to a public echo
  service through the binding and the helpers, every WebSocket call over run 44925581646's
  library (`curlxt/README.md`, Status). OXT-Beyond 0.2.8's macOS server engine opened both
  on 2026-12-26, in the published package's self-test (runbook section 8). No Android engine
  and no Linux or mac IDE has opened one yet: needs an OXT pass there (row 3). curlxt has no
  web archive, so none of it reaches an HTML5 standalone. A review's finding, fixed
  2026-11-21: control frames had no bound (a peer that pinged without reading grew the pong
  queue without limit, and a flood of control frames held one pump); at most one automatic
  pong now waits behind the frame in flight, and a pass handles at most 1024 control frames,
  both pinned by the smoke test (`curlxt/README.md`, Status). The same day, by the owner's
  choice, `cuWsWait` with a message already waiting moves the socket once before it answers,
  so a loop that waits for the close with a message unread ends (curlxt gotcha 6; the former
  row 5, pinned by the smoke test and the engine test).
- The demo, 2026-11-21: `curlxt/examples/curlxt-live.livecodescript` (curlxt Live), five
  scenes that run themselves in OXT-Beyond's dark look against a server the stack runs on
  the engine's own sockets, launched from `start-here`. It ran start to finish the same day
  on OXT-Beyond 0.2.7-rc.6's desktop engine with no screen
  (`curlxt/tests/engine-demo.livecodescript` through `curlxt/tools/run-engine-demo.py`, 26
  checks, a close and a reopen included; again over the committed `x86_64-linux` libraries
  of runs 44825160471 and 44925581646, 26 checks each; the native lane's `engine` job runs it
  on every change). The server engine cannot host it (engine note 6.15). What it draws needs
  an OXT pass on a screen (row 6).
  Its first picture on a screen, 2026-11-21 (OXT-Beyond 0.2.8-dp.1 on Windows x86-64, over the
  IDE's built-in curlxt 0.1.0, ABI 1): the boot self-check green and scene 4 running, but the
  window opened 430 px off the screen's left edge, every one-line label had its top cut off,
  building the window held the IDE for 22.7 s, the tiles still running said "queued", and
  scene 4's HEAD tile failed with no reason shown. The HEAD tile was the demo's own server:
  it closed a finished connection by an id Windows had already given to the next one (engine
  note 6.20; one request in four the same day, GETs too, reproduced on that PC). Fixed the
  same day (the server lets the client close and closes a straggler only by its serial, the
  window is centred when it is not on a screen, messages are locked while the window is
  built, running tiles say so, and a failed tile's reason goes to the log) and run on that PC
  again from f5309f5: boot self-check green, the window centred and open in 1.6 s, scene 4
  seven times with 105 of 105 local requests answered. Its labels were still cut, because a
  field lays its first line out 6 px above its top margin (engine note 5.19) and the demo's
  were 2. Every field's top margin is 6 since, and the boot self-check measures each field's
  first line (it fails all 46 quiet fields with the old margins on Linux); from 104f95a on
  that PC every label read whole, the boot self-check passed 27 with none failed, and scene 4
  answered 105 of 105 in seven more runs. Its WebSocket scenes ran on that PC the same day
  over ABI 2 (the binding compiled there and loaded in place of the built-in 0.1.0, over run
  44825160471's `x86_64-win32` library): the boot self-check green (28), every scene's verdict
  the one the Linux run checks, and a close and a reopen that left nothing behind; scene 1
  was looked at, every label whole. It all ran again over run 44925581646's library, and
  every scene was looked at, every label whole (`curlxt/README.md`, Status). Row 6 still
  wants light mode, the window opened from `start-here`, Linux and a Mac.

| # | What | Needs | Runbook | Done when |
|---|---|---|---|---|
| 1 | The first engine pass: load the library (`cuLibraryVersion()`), one `cuRequestSync` GET over https, one `cuRequestAsync` with its message, and a tsNet-era script (`tsNetGetSync`, `tsNetGet` with its callback) on Windows, Linux and a Mac | S1 | - | each answers as `curlxt/docs/api-reference.md` and `tsnet-compat.md` say |
| 2 | An in-engine harness folded into the suite paste, replacing its NO_HARNESS entry | coding | - | the board's curlxt row has a pill and a Run |
| 3 | WebSockets in the IDE (the headless Linux server engine ran loopback `ws://` and `wss://` on 2026-11-21, and Windows' IDE the rest of this row the same day, over Schannel, bar seeing a ping: nothing counts a server's pings, and the socket stayed open through 85 s of idle: `curlxt/README.md`, Status): `cuWsOpen` to a public `wss://` echo service with a handler that sends on "open" and logs "text"; `cuWsClose` and the "closed" message with 1000; a socket left open across a minute of idle (the server's pings answered); `cuWsOpenSync` with `cuWsWait` and `cuWsReadText`; on Linux and a Mac | S1 | - | each message arrives once and in order, "closed" arrives once, and the window stays responsive while a socket is open |
| 4 | nostrxt's relay layer over `cuWs*` in place of its hand-written WebSocket framing over engine sockets, behind the same `nxr*` names | coding, after row 3 | - | nostrxt's vectors and relay harness pass unchanged over the new transport |
| 6 | The demo on a screen (Windows' IDE in dark mode on 2026-11-21, the stack opened in the IDE rather than from `start-here`: every scene's picture said what its log line said and no label was cut, `curlxt/README.md`, Status): open curlxt Live from `start-here` in OXT-Beyond's IDE on Windows (in dark mode and in light), Linux and a Mac, and watch scene 1 start by itself and each other scene from its button; then close the stack and reopen it | S1 | - | each scene's picture says what its log line says; no text overlaps or is cut, none is white on a light ground; the window stays responsive throughout; Windows' firewall question, if it comes, is the only prompt |
| 7 | LiveCode 11's liburlHttpRequest calls in the IDE (the headless Linux server engine ran them on 2026-11-29, `curlxt/docs/liburlhttp-compat.md`, Status): with `liburlHttp` in use, the article's synchronous GET, an asynchronous one with completion and progress messages from a button, `liburlHttpRequestAbort` from a Cancel button, and a `download-file` of a large file, on Windows, Linux and a Mac, and in HyperXTalk and LiveCode Community 9 from the extensions site's package | S1 | - | each answers as `liburlhttp-compat.md` says, and `get url` behaves as it did with the stack in use |

### 2.10 box3dxt

- Joined 2026-11-20: Box3D (pinned to a commit; it has no tagged release yet) behind the
  `b3x_*` C shim (ABI 2 since the renderer, 2026-11-20; ABI 3 since the sky, 2026-11-21) and the `b3*` binding, whose names are mechanical. Records: the
  shim's smoke test and random-call test, clean under ASan/UBSan with Box3D's asserts on,
  also as a 32-bit build and as WebAssembly under node; and `tests/engine-selftest.lc` on
  OXT-Beyond's headless Linux server engine over a locally built library (2026-11-20), which
  its native lane repeats on every change. The first desktop IDE run, 2026-11-20: OXT-Beyond's
  IDE on 64-bit Linux (engine 9.7.1-BeyondEngine build 25923, Ubuntu 24.04) over a library
  built on that machine from 144d529, loaded by `load extension` and `revLibraryMapping`; a
  stack built there ran a twelve-body drop in a frame loop with a ray cast and contact
  events, and Box3D counted no assert. A real model (the Utah teapot) is in both tests
  since that day. The renderer (a software rasteriser in the shim; the picture crosses as
  imageData) is held natively to Box3D's own ray casts and has crossed as data on the server
  engine, and OXT-Beyond's Linux IDE showed its pictures in an image on 2026-11-20 (from
  9b7b59a, a library loaded by hand; picking by pixel and by ray agreed; about 30 frames a
  second solid at 640 by 400 with the default paintCompression, 48 with "rle"). Beyond those runs it is verified statically;
  needs an OXT pass.
- Binaries: committed 2026-11-20 by its first release-binaries dispatch (run 44806507517 from
  de53e6c, commit 6d132d3: six desktop rows and four Android ids, ABI 2 with the renderer),
  and the web archive beside them, built with emsdk 6.0.12 outside that workflow as the other
  members' are. The `ships` row lists all eleven. The engine and IDE runs above used locally
  built libraries. Of those ABI 2 files three met an engine on 2026-11-21: the web archive (a
  web engine built locally from OXT-Beyond's pull request 606 linked it from that pull
  request's pin, this repository at 46ad996, its SHA-256 checked, and played Orb Island in
  Chromium), the `x86_64-win32` DLL (installed in OXT-Beyond 0.2.8-dp.1's IDE on Windows, its
  SHA-256 read there; row 2) and the `x86_64-android` library (one call in an app that
  OXT-Beyond's pull request 606 built). All eleven were rebuilt at ABI 3 the same day (the
  web archive by hand with the sky, commit 562242c; the ten by release run 44914775780, commit
  938befc), and of those only the `x86_64-linux` library has met an engine: OXT-Beyond
  0.2.8-dp.1's Linux server engine loaded it (its SHA-256 as committed) and passed the engine
  self-test, the Kit's test and Orb Island's with it, with render3dxt and without.
- Publishing: `SethMorrowSoftware/box3dxt` was adopted on 2026-11-21 (publish-members run
  44920434025 at 59b4072, 3 commits), and each green main publishes it from then on.
- The b3k game Kit (2026-11-21): `src/box3dxt-kit.livecodescript`, box2dxt's b2k Kit in 3D,
  drawing through render3dxt when it is loaded and through box3dxt's own renderer when it is
  not, and its example game, Orb Island (`examples/box3dxt-orb-island.livecodescript`, which
  carries the Kit verbatim). Records: `tests/engine-kit.lc` and `tests/engine-demo.lc` on the
  headless Linux server engine over a locally built library, with box3dxt's renderer, with a
  render3dxt built from its pull request, and (the game) with no extension at all; the native
  lane repeats the first and last of those on every change. Orb Island has also played once
  in a browser (2026-11-21, Chromium): a web engine built locally from OXT-Beyond's pull
  request 606, with the committed web archives of box3dxt and render3dxt linked in, ran its
  frame loop at about 12 pictures a second with nothing in the console; its keys were not
  driven. The same day it played in the web-2026.11.21 pre-release's Stack Player, keys and
  mouse driven, built into a stack file for the community gallery (row 13). No IDE has run
  either:
  verified statically; needs an OXT pass (row 10).

| # | What | Needs | Runbook | Done when |
|---|---|---|---|---|
| 1 | DONE 2026-11-20 (run 44806507517, commit 6d132d3, and the web archive): the first release-binaries dispatch with `members: box3dxt`, then the `ships` row | - | - | `box3dxt/src/code/` holds every platform and the freshness gate demands them |
| 2 | The IDE pass with the RELEASE library, installed as an extension: `b3LibraryVersion()`, the drop scene of its README in a frame loop, a ray cast and a contact event, on Windows, Linux and a Mac. (Linux ran these on 2026-11-20 over a locally built library that was loaded by hand, not installed. Windows ran them on 2026-11-21 with the ABI 2 release library installed, from script in a hidden stack, the steps in a loop and not on a timer: box3dxt's README, "Status". Of the ABI 3 libraries committed since, only the `x86_64-linux` one has met an engine: OXT-Beyond 0.2.8-dp.1's Linux server engine, 2026-11-21, under the engine, Kit and Orb Island tests, not in an IDE.) | S1, after #1 | - | each answers as `box3dxt/docs/api-reference.md` says |
| 3 | The web archive (`wasm32-emscripten/box3dxt.a`) linked into OXT-Beyond's web engine, as box2dxt's is | OXT-Beyond | - | `b3LibraryVersion()` answers in the web IDE |
| 4 | An lce package and a place on the extensions site. PACKAGED 2026-11-21: `box3dxt-0.1.0.lce` (`org.openxtalk.library.boxthreed`, the six desktop rows and the four Android ids) is a row of `tools/build-lce-packages.py`, and a package built from that change's tree passed the workflow's engine check run locally (validated, loaded and `b3LibraryVersion()` probed on OXT-Beyond v0.2.7-rc.6's Linux server engine). The site lists it from the release the first push to main after that change publishes. Still owed: an install from the site in an IDE (verified statically; needs an OXT pass) | S1, after that release | - | the package installs from the site |
| 5 | An in-engine harness folded into the suite paste, replacing its NO_HARNESS entry | coding | - | the board's box3dxt row has a pill and a Run |
| 6 | DONE 2026-11-21: Orb Island, `examples/box3dxt-orb-island.livecodescript`, a game on the b3k Kit in the UI kit's look, drawn by `b3RenderWorld` when render3dxt is not loaded | - | - | a paste-and-run example in `box3dxt/examples/` |
| 8 | The renderer in an IDE: an image set from `b3RenderPixels()` in a frame loop shows the scene, a click through `b3RenderShapeAt` and `b3RenderRay` finds the body under it, and the frame rate is recorded. (Linux did, 2026-11-20, over a library loaded by hand.) | S1 | - | the picture matches the scene on Windows, Linux and a Mac |
| 9 | Renderer speed: back-face culling for the closed shapes (a small ball already gets fewer sides and one outside the picture none, which halved a scene of 150 balls natively; not yet measured in an IDE); the engine's `set the imageData` was the larger cost until `the paintCompression` "rle" (13 ms to 1 ms on the Linux IDE, 2026-11-20; the guide says so) | coding; OXT-Beyond | - | the teapot scene of row 8 draws solid at 640 by 400 in under 8 ms on that machine |
| 10 | Orb Island and the Kit in an IDE: the eight checks under "WHAT TO VERIFY" in the game's header (the window, walking, the orbs, the toys, falling, the mouse, the keys and buttons, the light and dark appearance), with box3dxt alone and with render3dxt, on Windows, Linux and a Mac | S1 | - | each check answers as the header says, or the Kit is fixed |
| 11 | The Kit's engine tests with render3dxt in CI: the native lane runs `tests/engine-kit.lc` and `tests/engine-demo.lc` with box3dxt's renderer only, because it was written before render3dxt joined main (#182, 2026-11-21); both pass with render3dxt locally (2026-11-21) | coding: the lane builds render3dxt's library and module too, and the published member takes render3dxt as a gate sibling | - | a lane runs both with render3dxt's module and library |
| 12 | The Kit shipped as a script library beside the extension: a `.lce` of its own and an entry in OXT-Beyond's extension list, as box2dxt's Kit has, probed by `b3kVersion()`. PACKAGED 2026-11-21: `box3dxt-kit-0.1.0.lce` (the stack `box3dxt-kit`, requiring `org.openxtalk.library.boxthreed`) is a row of `tools/build-lce-packages.py`, loaded and probed by the workflow's engine check on every run, and on the extensions site from the release that change's push to main publishes. Still owed: the entry in OXT-Beyond's extension list, and an IDE answer | OXT-Beyond | - | `b3kVersion()` answers 1 in an IDE with nothing pasted |
| 13 | Orb Island in the community gallery (oxt-community-stacks), playing in a browser. The Stack Player sets the rect a stack was saved with back after its openStack has run, so the listed file must be saved at the game's built size (1104 by 640): one saved before its first opening shows at 256 by 256 (found 2026-11-21 on a local web engine). Built so on 2026-11-21 (its window built once, then saved at 1104 by 640) and played in the web-2026.11.21 pre-release's Stack Player, the gallery's pinned one, keys and mouse driven (section 2.10's prose); the gallery's pull request 22 listed it (merged 2026-11-22), and later versions followed as new folders of `stacks/orb-island/`, each the game's script alone in a stack of its size, its window built by the engine that plays it: 3.5, fifteen isles (pull request 52, 2026-12-04), 3.9, the finished game of sixteen isles and the ending (pull request 53, 2026-12-06, from d90618f), 4.0, every isle dressed (pull request 54, 2026-12-06, from dc09aba, its script compared byte for byte after saving), 4.1, the last six isles audited (pull request 55, 2026-12-07, from 535a6ab), and 4.2, the first ten audited (pull request 56, 2026-12-07, from ac9a473), those two compared the same way. 3.9 and each since passed the gallery's checker (`tools/scan.py` with the pinned engine, run by hand: the Scan workflow did not start on pull requests 52 to 56, a `startup_failure` of the gallery's own), its Checks opened each in the pinned Stack Player in a browser, boxed in, and its Publish played the game on the gallery's real address after each was merged (the newest folder each time, 4.2 the last); nobody has played any of them there by hand. DONE for the listing; the gallery's Scan startup is the gallery's to fix | - | - | the gallery plays it |
| 14 | Orb Island 3.0, the far isles: Emerald Ruins (world 11), the five puzzle pieces it teaches, the monkey and full screen landed first (2026-12-03, box3dxt's README "Status"); Windmill Vale (world 12, 3.1: dominoes, the great mill, the cow) the same day; 3.2's first part that day too (Kenney's interface art over the view, an isle won leading on to the next, every loose thing a toy, the cast recast, `b3kTexture` in the Kit) and its second (the ground and the water of every isle in Kenney's tiles where render3dxt draws, given up by "auto" on a slow machine; `b3kShowTextures` in the Kit), with an opening sweep over each isle; Emerald Ruins rebuilt on 2026-12-04 as the game's longest isle, with temple courts 60 m wide, a pyramid, real masonry and puzzles that ask for several things at once (box3dxt's README "Emerald Ruins rebuilt"); Windmill Vale's second half rebuilt the same day as a village (a market square with houses built of the Fantasy Town kit's walls and roofs, a quay, crop fields, a lamp court), with a chain of growing dominoes whose giant is a bridge and a line that wants a caged domino, a switch wall and a lamp's light at once (box3dxt's README "Windmill Vale rebuilt"); Galleon Skies (world 13, 3.3) the same day: harbours on rocks that float over a sea of cloud, swings, great ships that sail when boarded with every deck of them solid (`b3kAddPartBox` in the Kit: one moving thing of many boxes), guns that fire across their way, and a ghost ship for a boss, touched within an oval that turns as it turns (box3dxt's README "Galleon Skies"); Copper Canyon (world 14, 3.4) the same day: buttes in a river and a railway through them, with trains that are boarded and ridden round curves (a heading for `b3kGlideTo` in the Kit), a crossing with a bell, a signal, points and a siding, a trestle walked between an express's runs, a change of trains with a crate in hand, and an engine off its rails for a boss (box3dxt's README "Copper Canyon"); Starlight Pier (world 15, 3.5) the same day: a funfair at night on a pier, with two coasters ridden on their carts' tops (a track's hills and the marks that say how fast a train may run), striped bars to jump on the second of them, bumper cars a prize crate is carried through, a big wheel whose gondolas are boarded and left, and the Dodgem King for a boss (box3dxt's README "Starlight Pier"); a sky picture in render3dxt (0.4.0, ABI 4, its release libraries committed by run 47460979672, merged in pull request 258 on 2026-12-05) and every isle under a painted sky (3.6); Orb Summit (world 16, 3.7) on 2026-12-05: the last isle, a citadel over the clouds where each far isle's piece is asked for once more, the elephant (the sixth far friend), Lord Gloom for the last boss in three shapes with night in the last and morning when he falls, and the ending (the friends found gathered round, fireworks, four cards, then the map), won by the keys-only player with every orb on OXT-Beyond's Linux server engine (box3dxt's README "Orb Island 3.7, Orb Summit"); 3.8 the same day, the polish pass's first part: the near isles, which were flat and laid out alike, each climb a stair up a cliff and each has a piece of its own (Buccaneer Bay's galleon over a harbour, Castle Heights on two heights with ramparts, Haunted Hollow's hill of tombs and ghost bridge, Frostbite Peaks' ferry and ice stair, Crystal Caverns' crystal stair), and the first isle's plain blocks wear masonry, all sixteen won again with every orb (box3dxt's README "Orb Island 3.8, the near isles climb"); 3.9 the same day carried the pass on to the floating isles (6, 7, 9, 10): Sweet Skies, the Toy Box and Star Station were looked at in pictures along their ways and kept, and Clockwork Works, taupe in a brown haze, took brass ground under a steel-blue sky, won again with every orb (box3dxt's README "Orb Island 3.9, the Works in brass"); the far isles were looked at in pictures along their ways and left as they were; 4.0 on 2026-12-06, one more pass over every isle: each valley's open grass dressed with its own small things in clumps and rocks at its cliffs' feet, the tops of the floating isles and the buttes too, flowers on the first isle's grass and craggy lit rock under its floating isles, all of it scenery with every route the same, all sixteen won again with every orb (box3dxt's README "Orb Island 4.0, every isle dressed"); 4.1 the same day, an audit of the last six isles asked for by the maintainer after playing them: every cannon that is climbed into stood breech first and points where it fires now, a train, coaster or ship that is boarded is back at its station the moment the player dies (the Last Ride had left its platform empty for most of a minute), Copper Canyon's two trains wait for the crate that is wanted beyond them and a crate lost there comes on to the next flag, F no longer picks up a rope bridge's planks or a line's standing dominoes, and a ring of red coins is called off by a fall, not left to run out over it; each of the six isles was won with every orb by a player that dies on purpose at every place of its way (`tests/engine-worlds.lc`, DEATHS), all sixteen won again without (box3dxt's README "Orb Island 4.1, the last six isles audited"); 4.2 on 2026-12-07, the same audit of the first ten isles: that player found no place on them a death leaves unwinnable, and what was wrong was how the isles look, on all fifteen that are built, because nothing knew which side of a model is its front: every set piece beside a way had its back to it, hedges and fences stood end-on to their borders, every other pair of machines round an isle's rim looked out, three guns and two stone heads were turned wrong by hand, and two landmarks showed their backs; the builder has a table of each model's front, drawn from pictures of all of them, and refuses a set piece that does not look at the way, and all sixteen isles were won again with a death at every place (box3dxt's README "Orb Island 4.2, the first ten isles audited"). Open on an IDE: F11, Esc and Alt+Return from the keyboard, full screen on macOS and in the web player, and the new puzzles played by hand | coding, then S1 | - | sixteen isles won by the keys-only player, and the IDE checks pass on Windows, Linux and a Mac |
| 15 | The Kit's mouse look reads the mouse wherever it is: `b3kCamTick` asks only whether the button is down and whether the pointer is inside the view's rect, so a game whose window is hidden, or lies under another window, turns its camera when something else is dragged over that place. Found on 2026-12-05 (UTC) filming Orb Island in a hidden stack on Windows while the machine was in use: the camera ended looking straight down, or up from under the ground (box3dxt's README "Status") | CODED 2026-12-05: a drag begins only when `b3kMouseOverView()` answers true (the view's stack open and visible, the `mouseStack` that stack, the pointer in the view), and `tests/engine-kit.lc` checks it answers false for a view whose window is never shown: it passed on OXT-Beyond's Linux server engine with box3dxt's renderer and over render3dxt (2026-12-05, and in pull request 258's native lane). Still owed: S1 for the drag itself | - | a hidden game's camera keeps still while the mouse is dragged, and a drag on the view still turns it, in an IDE |

### 2.11 render3dxt

- Joined 2026-11-20, beside box3dxt: a software 3D renderer of this suite's own (textured,
  lit, multi-threaded) behind the `r3x_*` C shim (ABI 1; ABI 2 since 2026-11-30, the GPU
  renderer, below) and the `r3*` binding, whose names
  are mechanical; stb_image and fast_obj are compiled in at pinned commits. Records: the
  shim's smoke test (pictures checked by reading pixels back) and random-call test, clean
  under ASan/UBSan and under TSan, also as a 32-bit build and as WebAssembly under node; and
  three tests on OXT-Beyond's headless Linux server engine over locally built libraries
  (2026-11-20), which its native lane repeats on every change: the binding alone
  (`tests/engine-selftest.lc`), a Box3D simulation drawn with box3dxt beside it
  (`tests/engine-interop.lc`), and its demo stack opened and driven by message
  (`tests/engine-demo.lc`). One desktop IDE has run it, the same day: OXT-Beyond
  0.2.8-dp.2 on the owner's Linux machine, locally built libraries installed as extensions.
  The demo's window was built, its boot self-check read 11 passed, 0 failed, 0 skipped, the
  picture was seen and recorded, and a real pointer dragged the camera, kicked a thing and
  pressed every button. Its first frame loop showed 20 pictures a second, 36 of each
  frame's 47 ms in `set the imageData` (the engine encoding a PNG, #11); with "rle" set
  around that line and the picture begun in the background it showed 57 with nine things
  and 50 to 52 with about fifty, the engine busy 12 ms a frame. On Windows (OXT-Beyond
  0.2.8-dp.1, 64-bit, dark system appearance, a locally built library, 2026-11-21 UTC)
  the demo drew (7.8 ms a picture on six threads, its words white on white) and then its
  rebuilt look was readable; the faults that run found are fixed (5fabc82, 904bb16), and
  those fixes, the wheel and the buttons' hover have not run there (#2). Later that day the
  demo as merged opened on the same Windows machine with its boot self-check green (12 passed,
  0 failed, 0 skipped). In a browser, 2026-11-21: a locally built OXT-Beyond web engine with
  the web archive linked (OXT-Beyond's box3dxt pull request with render3dxt's link applied on
  top, not a released engine) played OXT-Beyond's Render3D Tour in Chromium at 59 to 60
  pictures a second (2.2 ms a picture) and the demo at 34 to 36 (about 10 ms a picture,
  textures on), its boot self-check green there too (#4). That was the archive as merged
  (fa0a07a); the one rebuilt with the fix below has run its own tests under node only.
  The published package's self-test passed on OXT-Beyond 0.2.8's server engines for Windows,
  macOS and Linux (x86_64 and ARM) on 2026-12-26 (runbook section 8). Android has not run it,
  nor has a released web engine, and it has opened no window on a Mac: there it is verified
  statically; needs an OXT pass.
- Review of #182 found a leak, fixed 2026-11-21 (457c244): the materials a model's file made
  were found at destroy time through the mesh's slots, so one the script had moved out of its
  slot outlived the model. The mesh now lists them apart from the slots, as it already did its
  textures, and the smoke test moves both of a model's materials and counts what is left
  (three checks failed before the fix). Neither demo moves a model's material.
- The contract with box3dxt (world, transform text, move lines, camera text, picture
  coordinates, triangle text) is written in both members' CLAUDE.md and pinned by both
  smoke tests; the engine interop test pins the join. box3dxt's own lane does not run that
  test, so a box3dxt change to one of those texts shows red in render3dxt's lane only when
  render3dxt next changes (#7).
- Binaries: the web archive (`src/code/wasm32-emscripten/render3dxt.a`) was committed by
  hand on 2026-11-20, built with emsdk 6.0.12 as the native lane's wasm job builds it, so
  OXT-Beyond's web engine can pin it (#4), and rebuilt the same way with the leak fix on
  2026-11-21 (the tree before the fix first rebuilt the committed archive byte for byte). The six desktop and four Android libraries were
  committed on 2026-11-21 by its first release-binaries dispatch (run 44874931964 from 457c244, commit
  f6c0b1a), and the `ships` row lists all eleven; all ten were rebuilt at ABI 2, with the GPU
  renderer, on 2026-12-01 (release run 46564698994 from 54f8b8a, commit 42ab2c1, every lane's
  tests passing). Of the ABI 1 files only the x86_64-linux library has met
  an engine: on 2026-11-21 OXT-Beyond 0.2.8-dp.1's Linux server engine loaded it, under a binding
  compiled from f6c0b1a, and passed OXT-Beyond's Android functional test for render3dxt with it (a
  box, and a model read from an OBJ, its MTL and a TGA on disk, drawn, clicked and freed, nothing
  left). The engine and IDE runs above used locally built ones.
- Publishing: `SethMorrowSoftware/render3dxt` (created empty by the owner on 2026-11-20) was
  adopted on 2026-11-22 (publish-members run 45057822892 at 75d0713, 5 commits), and each
  green main publishes it from then on.
- **The GPU renderer** (0.2.0, ABI 2, 2026-11-30): a scene may ask for the graphics card
  (`r3SceneSetRenderer`), through OpenGL 3.3 (WGL on Windows, CGL on macOS), OpenGL ES 3
  (EGL on Linux and Android) or WebGL 2, every system library opened at run time; a scene
  that does not ask draws as before, to the byte. Shadows and normal maps are the GPU's
  alone. Records: the smoke and random-call tests through EGL over Mesa's llvmpipe on
  x86_64 Linux (with ASan/UBSan and TSan, driver suppressions only), the smoke test in
  headless Chromium over WebGL 2 (SwiftShader), the engine self-test on OXT-Beyond's Linux
  server engine (a GPU picture through the binding), and the b3k Kit's and Orb Island's
  engine tests over it (box3dxt section). The Windows build compiled with MinGW. On CI the
  smoke test drew on the Android 5.0 emulator's GPU (SwiftShader 4.0.0.1, both x86 ABIs;
  native lane run 46538204440, 2026-11-30) once a start-up test picture had found and
  corrected that driver's turned-over `gl_FrontFacing`; the macOS runner's Apple Software
  Renderer drew every GPU picture right but one floor's near triangle (runs 46538204440 and
  46546654750), so the test picture draws that floor since 2026-12-01 and refuses a driver
  that drops it; on the next run that driver drew it, and every smoke picture, right
  (run 46564695438), for a reason not known.
  A real graphics card and a Windows engine first drew with it on 2026-12-03
  (`render3dxt/README.md`, Status), and a macOS engine, on Apple's Software Renderer, on
  2026-12-26. No card on a Mac or Linux, and no Android engine, has (#14).
- **32 lights and bloom** (0.3.0, ABI 3, 2026-12-01): a scene holds 32 lights where it held
  8 (on both renderers; a scene of up to 8 draws the bytes it drew), and on the GPU a scene
  may ask for bloom (`r3SceneSetBloom`), a soft halo round what shines. The b3k Kit asks for
  both (`b3kSetBloom`, 31 lamps a world with render3dxt 0.3.0, seven before), and Orb Island
  2.5.1 lights the orbs nearest the player and turns the halo on while a card draws.
  Records: the smoke and random-call tests under ASan/UBSan over llvmpipe, the smoke test in
  headless Chromium over WebGL 2, and the engine self-test, the Kit's and Orb Island's
  engine tests on OXT-Beyond's Linux server engine. No real graphics card has drawn bloom (#14).

| # | What | Needs | Runbook | Done when |
|---|---|---|---|---|
| 1 | DONE 2026-11-21 (run 44874931964, commit f6c0b1a, and the web archive): the first release-binaries dispatch with `members: render3dxt`, then the `ships` row | - | - | `render3dxt/src/code/` holds every platform and the freshness gate demands them |
| 2 | The IDE pass on Windows and a Mac (Linux ran 2026-11-20, above; Windows showed the demo on 2026-11-21 but no pointer was driven there): install render3dxt and box3dxt, open `render3dxt/examples/render3d-physics-demo.livecodescript`, read its boot self-check, drag the picture, click a crate, try each button; note the milliseconds its stats line shows | S1, after #1 (or locally built libraries) | - | the picture is seen, the mouse works, and the record has the numbers |
| 3 | A model file with textures loaded from disk in the IDE (`r3MeshLoadObj`), on a path with a non-ASCII character on Windows | S1 | - | it draws as its file describes |
| 4 | The web archive (`wasm32-emscripten/render3dxt.a`) linked into OXT-Beyond's web engine (a local build with it linked played the Tour and the demo in Chromium on 2026-11-21, above; OXT-Beyond's pull request 607 links it) | OXT-Beyond | - | `r3LibraryVersion()` answers in the web IDE |
| 5 | An lce package and a place on the extensions site. Its row is in `tools/build-lce-packages.py` since 2026-11-21; it waited for #1's libraries, which are committed now, and the `table` check passes its Windows library's imports: the next `lce-packages.yml` run packages it, and on main publishes it to the site by itself | #1 | - | the package installs from the site |
| 6 | An in-engine harness folded into the suite paste, replacing its NO_HARNESS entry | coding | - | the board's render3dxt row has a pill and a Run |
| 7 | The interop test started by a box3dxt change too (a `paths:` entry the member-workflow generator and `tools/test-native-lane-paths.py` accept, or a suite-level job) | coding | - | a box3dxt change that breaks a shared text is red before it merges |
| 8 | Draw what box3dxt simulates exactly: a mesh from `b3ShapeTrianglesText` (box3dxt's ABI 2) through `r3MeshFromTrianglesText`, in the demo and the interop test, and the camera text check there no longer skipped | coding, after box3dxt's ABI 2 lands | - | a hull or mesh shape is drawn without a hand-made twin |
| 9 | The setup stage (transform, light, clip) on several threads; today only the filling is, so a picture of a model with tens of thousands of triangles is bound by one core | coding | - | the 45,000-triangle frame scales with threads as the filling does |
| 11 | An engine path for a picture a script sets every frame: `set the imageData` compresses it the way `the paintCompression` says (36.6 ms a frame as "png", the desktop default, and 6.5 ms as "rle", in the demo on OXT-Beyond 0.2.8-dp.2, 2026-11-20), and the demo and the docs now set "rle" around that line. Keeping the bitmap raw until the stack is saved would take the rest; it is an engine change, and existing stacks must read the same imageData back | OXT-Beyond, owner's say first | - | the demo's frame shows no compress step, and a stack saved before and after reads the same picture |
| 12 | The filling loop four pixels at a time (SSE2, NEON), keeping the picture the same for any thread count; today a pixel is filled alone, about 20 ns each on a 2.1 GHz core | coding | - | the smoke test's pictures are unchanged and the demo frame's milliseconds drop |
| 13 | **The kit's plain buttons are the system's, and saved stacks keep their old controls.** The white-on-white words are fixed in the master (2026-11-21: `uiInput`, `uiArea` and `uiCheckbox` say `kUiInk`, held by `check-ui-kit-drift.py`'s `SAYS_ITS_INK`, and re-carried into every adopter), but two things are left. `uiButton` sets no colour, so under a dark theme a button is a dark slab on the kit's white card: readable, not pretty; the physics demo paints its own (`rdButton`) and is the model if the kit should. And no adopter's build stamp was bumped for it, so a stack SAVED before the fix keeps its controls until it is rebuilt (start-here's moved to start-here-4 on 2026-11-21 for its new rows, which rebuilds a saved launcher with the fix). Decide both at the adopters' next engine re-pass, where the look can be seen | Seen in the physics demo on Windows, 2026-11-20 (dark system appearance). A kit button change repaints twenty windows nobody has looked at since | S | engine (a Windows pass under a dark theme) |
| 14 | **The GPU renderer on real graphics cards.** On Windows, a Mac, Linux with a hardware GPU, an Android device and a browser on a hardware GPU: `r3GpuInfo()` names the card as "hardware", the demo's Graphics card toggle draws (shadows under the crates, the lamp pool), its stats line says what drew, Orb Island's orbs glow with a halo and light the ground under them (render3dxt 0.3.0, ABI 3), and the engine self-test's `testGpu` passes. Note the milliseconds a picture against the processor's. The CI machines have no card (Windows and Linux runners refuse a software one in "auto"; the Mac runners have only the Apple Software Renderer, which draws the smoke test's GPU pictures right when "gpu" is asked for, since 2026-12-01). **Windows, in part, 2026-12-03** (render3dxt's README, the GPU renderer bullet; box3dxt's, "The graphics card"): a GeForce GTX 1650 SUPER named as "hardware", Orb Island drawn on it with shadows and its line saying so, a picture in 7.3 ms against the processor's 18.8; that was render3dxt 0.2.0, before the halo and the orbs' lamps; they, the demo's toggle and `testGpu` are still to run there | S1 (each platform), OXT-Beyond's web player for the browser | - | each platform's record names the card and the numbers, or the fault is fixed |
| 15 | A native GPU view: a widget the card draws into directly, with no read back into `imageData` (OXT-Beyond's native layer takes an HWND, an NSView, an X11 window, an Android View or an HTML element; each needs its own window and context code, and Android's and the web's cannot be made from the library alone) | coding, an engine pass on each platform | - | the demo draws through it at the screen's refresh rate on Windows and a Mac |

### 2.12 xlsxt

- Joined 2026-11-20: libxlsxwriter 1.2.4, zlib 1.4 (with its minizip) and Expat 2.10.0, each
  pinned to a commit, behind the `xlx_*` C shim (ABI 1) and the `xl*` binding, whose names
  are mechanical. Writing is libxlsxwriter; the reader is the shim's own. Records: the shim's
  smoke test and random-call test (damaged files included), clean under ASan/UBSan, also as
  a 32-bit build and as WebAssembly under node; and `tests/engine-selftest.lc` on
  OXT-Beyond's headless Linux server engine over a locally built library (2026-11-20), which
  its native lane repeats on every change. On 2026-11-21 it ran in the IDE on the
  maintainer's Windows PC over the native lane's DLL (run 44845807163: the self-test 64/0 in
  the IDE, the demo's checks 39/0; the demo's words were white on white under the dark theme,
  engine note 5.16) and in a browser (the committed web archive in OXT-Beyond's web engine,
  its pull request 605: a workbook written and read back in Chromium, Firefox and WebKit,
  run 44847676839). The same day the demo was rebuilt as Spreadsheet Studio, a showcase
  that opens playing four scenes, in OXT-Beyond's dark look with every colour named by the
  stack; that window is driven on the Linux engine (`xlsxt/tests/demo-drive.livecodescript`)
  and ran that day on the Windows PC under its dark theme: the tour's four scenes, About's
  checks 39/0, every word readable, and one clipped column, fixed after (checked on Linux
  only). OXT-Beyond 0.2.8-dp.2.1 builds it in: that repository's pull request 620 (merged
  2026-11-22; it carried 618, which replaced 605) pins it to 9ebbd6e, and its checks ran the
  committed files on 2026-11-21 (head e5d79df). The web IDE check's `xlsx` step passed again
  in the three browsers (run 44955451513; read back from the Chromium job's log, and the
  Firefox and WebKit jobs, which fail on a step that fails or does not finish, passed). Its
  Android builder (run 44955451306) put the `x86_64-android` library in the check app, and on
  an Android 13 x86_64 emulator and an Android 16 one with 16 KB pages `xlLibraryVersion()`
  answered `xlsxt ABI 1; libxlsxwriter 1.2.4; zlib 1.4; Expat 2.10.0` and the app's xlsxt test
  passed: a workbook of 5409 bytes written in the app's documents folder with no temporary
  folder set (the shim then uses the workbook's own folder), a zip, read back cell for cell
  and as one grid, nothing left open (read back from the job's log, both emulators). The same
  test passed that day on 0.2.8-dp.2's Linux standalone engine, headless, over the committed
  `x86_64-linux` library, in a probe script made by the check's own handlers. On
  2026-11-22 the demo, saved as a stack for the community gallery (its pull request 19),
  played in 0.2.8-dp.2.1's Stack Player in headless Chromium: the tour to its end, About's
  checks 39/0 (row 10). That pull request merged the same day, and the gallery's Publish
  run opened the stack in the player on the published site.
  Everything else is verified statically; needs an OXT pass.
- Binaries: committed 2026-11-21 by its first release-binaries dispatch (run 44838679488
  from b2d4a6c, commit 0be6db1: six desktop rows and four Android ids, ABI 1), beside the
  web archive committed before it (built with emsdk 6.0.12 outside that workflow, as the
  other members' are). The `ships` row lists all eleven. Beside the web archive, two have
  met an engine, both on 2026-11-21 (above): `x86_64-android` in OXT-Beyond's check app on
  two emulators and `x86_64-linux` on 0.2.8-dp.2's Linux standalone engine. No engine has
  loaded the Windows, Mac, 32-bit or ARM ones yet: the Windows runs above used the native
  lane's DLL.
- Publishing: `SethMorrowSoftware/xlsxt` (created empty by the owner, 2026-11-20) was
  adopted on 2026-11-22 (publish-members run 45057822892 at 75d0713, 6 commits; row 4), and
  each green main publishes it from then on.

| # | What | Needs | Runbook | Done when |
|---|---|---|---|---|
| 1 | DONE 2026-11-21 (run 44838679488, commit 0be6db1, beside the web archive): the first release-binaries dispatch with `members: xlsxt`, then the `ships` row | - | - | `xlsxt/src/code/` holds every platform and the freshness gate demands them |
| 2 | The first IDE pass: install the extension, `xlLibraryVersion()`, the export and import handlers of its README, on Windows, Linux and a Mac (Windows begun 2026-11-21 on the native lane's DLL: `xlLibraryVersion()`, the engine self-test 64/0 in the IDE, the demo's checks 39/0; the release DLL, Linux and a Mac remain; OXT-Beyond 0.2.8-dp.2.1 builds the release libraries in, so its IDE needs no install) | S1, after #1 | - | each answers as `xlsxt/docs/api-reference.md` says |
| 3 | A workbook it wrote (formats, a date, a formula, a chart, a picture, text outside ASCII) opened in Excel and in LibreOffice, and one saved by each read back | S1 | - | both open it without a repair prompt and show what was written; both files read back cell for cell |
| 4 | DONE 2026-11-22 (publish-members run 45057822892 at 75d0713, 6 commits): the adoption of `SethMorrowSoftware/xlsxt` (`publish-members.yml` dispatch, `adopt: xlsxt`) | - | - | the repository holds the member's history |
| 5 | DONE 2026-11-22: the web archive (`wasm32-emscripten/xlsxt.a`) linked into OXT-Beyond's web engine, as box2dxt's is, by OXT-Beyond's pull request 620 (0.2.8-dp.2.1, carrying 618, which replaced 605), whose web IDE check had `xlLibraryVersion()` answer and a workbook written and read back in Chromium, Firefox and WebKit (run 44955451513, 2026-11-21, as 605's had). OXT-Beyond 0.2.8-dp.2.1, published 2026-11-22, carries it in its web IDE and its Stack Player, whose `xlLibraryVersion()` answered in Chromium that day (row 10) | - | - | `xlLibraryVersion()` answers in the web IDE |
| 6 | An lce package and a place on the extensions site. PACKAGED 2026-11-21: its row in `tools/build-lce-packages.py` waited until #1's libraries landed, and `xlsxt-0.1.0.lce` (`org.openxtalk.library.xlsxt`, the six desktop rows and the four Android ids; the web archive is in no package) built from that tree passed the workflow's engine check run locally (validated, loaded and `xlLibraryVersion()` probed on OXT-Beyond v0.2.7-rc.6's Linux server engine). The site lists it from the release the first push to main after that publishes. Still owed: an install from the site in an IDE (verified statically; needs an OXT pass) | S1, after that release | - | the package installs from the site |
| 7 | An in-engine harness folded into the suite paste, replacing its NO_HARNESS entry | coding | - | the board's xlsxt row has a pill and a Run |
| 8 | `xlsxt/examples/xlsxt-demo.livecodescript` (Spreadsheet Studio) used by a person: the Showcase's tour and each scene, each tab's Make and Save, Open on a file from Excel, a click on a cell, Run every check (driven on the Linux engine by `xlsxt/tests/demo-drive.livecodescript` since 2026-11-21; on Windows on 2026-11-21 a session on the maintainer's PC built the first window and ran its checks, 39/0, and found its words white on white under the dark theme; the same day the demo was rebuilt as a self-playing showcase in OXT-Beyond's dark look, every colour named by the stack, and that window ran on the same PC under the dark theme: the tour's four scenes, About's checks 39/0, every word readable, one clipped column fixed after and checked on Linux only; a light theme, Make and Save by hand and a file opened in Excel remain) | S1, after #1 | - | the tour plays smoothly, the window looks right under a dark and a light theme, and the saved files open in Excel |
| 9 | On Android, a workbook written and read by an engine, with `xlSetTempFolder` set (begun 2026-11-21: OXT-Beyond's check app, its pull request 620, wrote one in the app's documents folder with no temporary folder set and read it back cell for cell on Android 13 and 16 x86_64 emulators, above; with `xlSetTempFolder` set, and on an ARM device, remain) | S1, after #1 | - | the file is on the device and reads back |
| 10 | DONE 2026-11-22 (the gallery's pull request 19, squash 44f94cb, after its pull request 24 moved the player's pins to OXT-Beyond 0.2.8-dp.2.1): Spreadsheet Studio in the community gallery (oxt-community-stacks), playing in a browser, the stack saved by `xlsxt/examples/build-demo-stack.livecodescript`. Before the merge, in a gallery built locally with those pins, the stack opened in headless Chromium with `xlLibraryVersion()` on its status line, played its tour to the end and passed About's checks 39/0; after it, the gallery's Publish run (44989253439) opened it in the player on the published site | - | - | the gallery plays it |

### 2.13 audioxt

- Joined 2026-11-20: miniaudio 0.11.26 (one header, fetched at a commit and held to a
  SHA-256) behind the `aux_*` C shim (ABI 1) and the `au*` binding, whose names are
  mechanical. Additive: the engine's `play` and player object are untouched. Records: the
  shim's smoke test and random-call test, clean under ASan/UBSan and TSan, also as
  WebAssembly under node; `tests/engine-selftest.lc` on OXT-Beyond's headless Linux server
  engine over a locally built library (2026-11-20), through miniaudio's silent device; and
  the web archive playing and recording in headless Chromium (`tests/web/`, the same day).
  Its native lane repeats all three on every change. On 2026-11-21 the archive was linked
  as OXT-Beyond's web engine links it (Asyncify and the engine's own settings, in Chromium),
  and two web faults were fixed: on a page with no microphone API (any page served over
  plain http) or no AudioContext, miniaudio's JavaScript threw through the whole engine; and
  a key press did not start a device the browser held (miniaudio waits for a click). The
  same day the IDE on the maintainer's Windows PC (64-bit OXT-Beyond) loaded a CI-built
  `x86_64-win32` DLL on WASAPI, and `tests/engine-selftest.lc`, run there as a script-only
  stack, passed 89 and failed 0; and the demo was driven on the Linux desktop engine (row 7).
  Later that day the demo played in that IDE (OXT-Beyond 0.2.8-dp.1) through a real sound
  device, by its own status line, meters and oscilloscope, but opened off the screen and
  froze the IDE for 59 s on opening; both were fixed the same day (engine notes 5.15 and
  5.18): the fixed stack opened in 0.14 s in that release's IDE on Linux, against 1.8 s
  before, and in 796 ms back in the Windows IDE, on the screen (runbook section 8). On
  2026-11-22 OXT-Beyond 0.2.8-dp.2.1's web engine, which links the committed web archive,
  played the demo in headless Chromium in a community gallery play page, every scene of
  Play all by its own report (row 3); its microphone scene, given no microphone there,
  showed its reason for one frame and cut its status line off at its end, both fixed that
  day (runbook section 8). Nobody has heard it: for everything beyond those runs it is
  verified statically; needs an OXT pass.
- Binaries: committed 2026-11-21. The six desktop rows and four Android ids came from its
  first release-binaries dispatch (run 44847619287 from 7dcbb41, commit 78223d8; the shim's only
  later change is inside `#if defined(__EMSCRIPTEN__)`, so they are what this tree builds for
  those platforms), and the web archive (`src/code/wasm32-emscripten/audioxt.a`, Emscripten
  6.0.12, the same bytes from two build folders) was built outside that workflow, as the other
  members' are. The `ships` row lists all eleven. Two have been loaded by an engine: the
  `x86_64-linux` one, by OXT-Beyond 0.2.8-dp.1's desktop engine and IDE, running the demo
  (2026-11-21), and the web archive, by OXT-Beyond 0.2.8-dp.2.1's web engine, running the
  demo (2026-11-22); the earlier runs above used locally built or CI-built libraries.
- Publishing: `SethMorrowSoftware/audioxt` (created empty by the owner on 2026-11-20) was
  adopted on 2026-11-22 (publish-members run 45057822892 at 75d0713, 5 commits), and each
  green main publishes it from then on.

| # | What | Needs | Runbook | Done when |
|---|---|---|---|---|
| 1 | DONE 2026-11-21 (run 44847619287, commit 78223d8, and the web archive): the first release-binaries dispatch, then the `ships` row | - | - | `audioxt/src/code/` holds every platform and the freshness gate demands them |
| 2 | The first IDE pass, with ears: install the extension, `auLibraryVersion()`, the README's music-and-click stack, a tone, a clone played several times at once, and a microphone recorded to a WAV and played back, on Windows, Linux and a Mac | S1, after #1 | - | each is HEARD and answers as `audioxt/docs/api-reference.md` says |
| 3 | The web archive (`wasm32-emscripten/audioxt.a`) linked into OXT-Beyond's web engine, as box2dxt's is. LINKED in OXT-Beyond 0.2.8-dp.2.1 (its `tools/oxt/xtalk-extensions.json` pins the committed archive by SHA-256), whose web Stack Player played Sound Stage in headless Chromium on 2026-11-22 after one click, by the demo's own status line, oscilloscope and meters, nobody listening (runbook section 8) | OXT-Beyond | - | a tone is heard in the web IDE after one click |
| 4 | Android on a device: a sound played, and a recording made by an app that holds `RECORD_AUDIO` | S1, after #1 | - | both happen on a phone |
| 5 | An lce package (`tools/build-lce-packages.py`) and a place on the extensions site. PACKAGED 2026-11-21: `audioxt-0.1.0.lce` (`org.openxtalk.library.audioxt`, the six desktop rows and the four Android ids; the web archive is in no package) is a row of `tools/build-lce-packages.py`, and a package built from that change's tree passed the workflow's engine check run locally (validated, loaded and `auLibraryVersion()` probed on OXT-Beyond v0.2.7-rc.6's Linux server engine, no device opened). The site lists it from the release the first push to main after that change publishes. Still owed: an install from the site in an IDE (verified statically; needs an OXT pass) | S1, after that release | - | the package installs from the site |
| 6 | An in-engine harness folded into the suite paste, replacing its NO_HARNESS entry | coding | - | the board's audioxt row has a pill and a Run |
| 7 | `audioxt/examples/audioxt-demo.livecodescript` (Sound Stage) used by a person, with ears: Play all through a real sound device, the 3D scene on headphones, the microphone scene with a real microphone, Run the checks and Copy the results (driven on the Linux desktop engine through the silent device, headless and in a window, by `audioxt/tests/demo-drive.livecodescript` since 2026-11-21; played on Windows through a real device that day with nobody listening; fixed the same day to open on the screen and quickly, and re-run there: 796 ms, on the screen; played in OXT-Beyond 0.2.8-dp.2.1's web player in headless Chromium on 2026-11-22, nobody listening, where the microphone scene, given no microphone, showed its reason for one frame and cut its status line off at its end, both fixed that day and the drive checking it since) | S1, after #1 | - | each scene is heard as its caption says, the checks pass, and the window opens on the screen within a second |
| 8 | Ogg Vorbis, only if asked for: it needs stb_vorbis beside the header, fuzzed before it ships | owner decision | - | decided |
| 9 | The suite board's band, which replaced the pitch of 25 that sixteen rows had needed (box3dxt #7 and render3dxt #10 until then): the members with no harness (thirteen since webpxt, barcodext, oscxt, midixt, artnetxt and pdfxt joined: artnetxt, audioxt, barcodext, box3dxt, curlxt, gamepadxt, midixt, nocloud, oscxt, pdfxt, render3dxt, webpxt, xlsxt) are names under the eleven rows, three to a line. Twelve filled the band's four lines above the members caption at a row pitch of 29, so pdfxt's name, the thirteenth (2026-11-22), brought the pitch to 28: a row's controls (+5 to +29) still clear the next row's (+33), the rows end at 445, and the band has five lines above the caption, room for fifteen, the fifth ending at 544. The boot self-check's `suRowsFit` and `tools/check-suite-ui-boot.py` (its fixtures ab and ac) fail a board whose rows run into the band or whose band runs into the members caption. Measured on OXT-Beyond's Linux desktop engine on 2026-11-21 with gamepadxt in it and seven names (the board built alone, read back, and pictured under a virtual display; no person has looked at it): the rows do not touch, the band's three lines end at 523, above the caption at 546, and every name reads in full bar nocloud's, which wrapped in its 108-pixel cell. DRAWN on the Linux headless engine under a virtual display the same day with oscxt, midixt and artnetxt in it instead (runbook section 8): rows and band clear of each other and of the caption, every word whole once a name took its whole cell, 152 wide (beside a muted "gates", No Cloud Quick Share had lost its last word). DRAWN again on that engine once gamepadxt's merge made the band ten names: four lines, the fourth above the caption, every word whole, `suRowsFit` passing (runbook section 8). DRAWN again once webpxt's and barcodext's merge made it twelve, its whole room: four full lines, the fourth (midixt, artnetxt, No Cloud Quick Share) above the caption, every word whole, `suRowsFit` passing (runbook section 8). DRAWN again once pdfxt's merge made it thirteen at the pitch of 28: eleven rows, none touching the next, and five lines, the fifth (No Cloud Quick Share) above the caption, every word whole, `suRowsFit` passing (runbook section 8) | S1 | 48 | the same on Windows and a Mac, in their own fonts |

### 2.14 gamepadxt

- Joined 2026-11-20: SDL 3.4.20's gamepad subsystem (pinned to the release commit, built
  static with only its joystick, haptic and HIDAPI parts) behind the `gpx_*` C shim (ABI 1)
  and the `gp*` binding, whose names are mechanical. Records: the shim's smoke test and
  random-call test, clean under ASan/UBSan with SDL's asserts on, also as a 32-bit build and
  as WebAssembly under node; and `tests/engine-selftest.lc` on OXT-Beyond's headless Linux
  server engine over a locally built library (2026-11-20), which its native lane repeats on
  every change. Its demo window, Gamepad Lab, was driven on OXT-Beyond's Linux desktop
  engine with no display on 2026-11-21 (`tests/demo-drive.livecodescript`, with that library
  and without it). The same day it ran in a desktop IDE for the first time, on the
  maintainer's Windows PC (OXT-Beyond 0.2.8-dp.1, 64-bit, the extension in the user's
  Extensions folder): Gamepad Lab opened reading "SDL 3.4.20, gamepadxt ABI 1: reading
  controllers" and played its first showcase, every button pressed on its software pad
  and each press read back from `gpEvents()`, SDL's assertions at 0 (runbook section 8).
  EVERY one of those drives SDL's virtual pads: no real controller has been read through
  it, and an IDE on Linux or a Mac has made one call to it and no more (2026-12-27); the
  published package's self-test passed on OXT-Beyond 0.2.8's server engines for Windows,
  macOS and Linux (x86_64 and ARM) on 2026-12-26 (runbook section 8). For everything beyond
  those runs it is verified statically; needs an OXT pass.
- Binaries: none committed when it joined. The web archive was committed on 2026-11-21
  (built with Emscripten 6.0.12, its tests run under node), and the six desktop libraries
  the same day by its first release-binaries dispatch (run 44848412320 from 4719e46,
  commit fdcb830; no Android ids, `docs/ANDROID.md`). The `ships` row lists all seven.
  The same day OXT-Beyond's pull request 612, which builds gamepadxt in, linked the
  committed archive into its web engine, and that pull request's web IDE check ran a
  gamepad step in Chromium, Firefox and WebKit: a virtual pad attached, a button pressed
  and read back as an event, a stick, rumble and the light, the pad unplugged, and SDL's
  assertions at 0 (Chromium's log read; the other two passed the same check). OXT-Beyond
  0.2.8-dp.2.1 ships that archive (its pull request 620 took 612's changes; its
  `tools/oxt/xtalk-extensions.json` pins the committed archive by SHA-256), and on
  2026-11-22 Gamepad Lab, as the community gallery shares it (that repository's pull
  request 20), played in that release's Stack Player in headless Chromium: gamepadxt
  found, the showcases on the software pad, and a pad the test put into the browser's
  Gamepad API (a standard mapping with an Xbox One S id, no device) taken over when
  plugged in, its south button and left stick read through SDL's Emscripten driver
  (runbook section 8). No real pad has been read in a browser. Of the desktop libraries two
  have met an engine: the `x86_64-win32` DLL, as the Windows IDE run above loaded a DLL of
  its size (1,936,384 bytes, not hashed), staged at 08:21 UTC, after commit fdcb830 (08:13
  UTC); and the `x86_64-linux` library, the committed file itself (by its hash), under
  OXT-Beyond 0.2.8-dp.1's Linux desktop engine with no display, where the drive passed all
  162 checks over it (run locally, 2026-11-21). The other Linux runs used a locally built
  library. On 2026-12-26 and 27 the published package's libraries for Windows, macOS and Linux
  (x86_64 and ARM) ran on OXT-Beyond's server engines and in its IDE (above); no engine has
  loaded the committed 32-bit ones.
- Publishing: `SethMorrowSoftware/gamepadxt` (created empty by the owner on 2026-11-20) was
  adopted on 2026-11-22 (publish-members run 45057822892 at 75d0713, 3 commits), and each
  green main publishes it from then on.

| # | What | Needs | Runbook | Done when |
|---|---|---|---|---|
| 1 | DONE 2026-11-21 (run 44848412320, commit fdcb830, and the web archive): the first release-binaries dispatch with `members: gamepadxt`, then the `ships` row | - | - | `gamepadxt/src/code/` holds every desktop platform and the freshness gate demands them |
| 2 | The first pass with a REAL controller in an IDE: install the extension, `gpStart()`, the frame loop of its README, a button event, a stick, hot-plug (pull it out and put it back), rumble; on Windows, Linux and a Mac, with at least an Xbox and a PlayStation pad. Gamepad Lab (`gamepadxt/examples/gamepad-lab.livecodescript`) shows every one of those steps in its window, so the pass can be: open it, plug the pad in, press, push, pull it out. On Windows it has already opened in the IDE and played on its software pad (2026-11-21), so there the pass is the controller alone | S1, after #1, a controller | - | each answers as `gamepadxt/docs/getting-started.md` says |
| 3 | The web archive (`wasm32-emscripten/gamepadxt.a`) linked into OXT-Beyond's web engine (its pull request 612, whose web IDE check read a virtual pad in three browsers on 2026-11-21), and a REAL pad read in a browser after a button press. LINKED in OXT-Beyond 0.2.8-dp.2.1 (its `tools/oxt/xtalk-extensions.json` pins the committed archive by SHA-256), whose web Stack Player ran Gamepad Lab in headless Chromium on 2026-11-22 and read a pad the test put into the browser's Gamepad API, no device (runbook section 8). Still owed: a real pad | a controller | - | `gpPads()` lists a real pad in the web IDE |
| 4 | An lce package (`tools/build-lce-packages.py`) and a place on the extensions site. PACKAGED 2026-11-21: `gamepadxt-0.1.0.lce` (`org.openxtalk.library.gamepadxt`, the six desktop rows; no Android ids, on purpose, as its `ships` row says, and the web archive is in no package) is a row of `tools/build-lce-packages.py`, and a package built from that change's tree passed the workflow's engine check run locally (validated, loaded and `gpLibraryVersion()` probed on OXT-Beyond v0.2.7-rc.6's Linux server engine, no device opened). Its Windows DLLs import only DLLs every Windows has (SDL's SetupAPI, COM and shell32 among them, which the builder's list gained as Beyond's did), so no Visual C++ runtime goes beside them. The site lists it from the release the first push to main after that change publishes. Still owed: an install from the site in an IDE (verified statically; needs an OXT pass) | S1, after that release | - | the package installs from the site |
| 5 | An in-engine harness folded into the suite paste (virtual pads make one possible without hardware), replacing its NO_HARNESS entry | coding | - | the board's gamepadxt row has a pill and a Run |
| 6 | b2k Kit input from a pad: a b2k game steered by a controller through gamepadxt. (The pad tester half of this row landed 2026-11-21 as Gamepad Lab, `gamepadxt/examples/gamepad-lab.livecodescript`; its record is in `gamepadxt/CLAUDE.md`'s status.) | coding | - | a b2k game played with a controller |
| 7 | Android: the Java side SDL's controller code needs, written for the engine's activity | OXT-Beyond | - | a pad read on an Android device |

### 2.15 webpxt

- Joined 2026-11-20: libwebp 1.6.0 (pinned to the commit of its tag) behind the `wpx_*` C
  shim (ABI 1) and the `wp*` binding. Records: the shim's smoke test and random-input test,
  clean under ASan/UBSan, also as a 32-bit build and as WebAssembly under node; and
  `tests/engine-selftest.lc` on OXT-Beyond's headless Linux server engine over a locally
  built library (2026-11-20), which its native lane repeats on every change. The engine
  loads of 2026-11-21 are under Binaries; beyond those runs it is verified statically; needs
  an OXT pass.
- Binaries: committed 2026-11-21 by its first release-binaries dispatch (run 44846691681 from
  527d109, commit 21f75b8: six desktop rows and four Android ids, ABI 1), beside the web
  archive committed before it (527d109), built with emsdk 6.0.12 outside that workflow as the
  other members' are. The `ships` row lists all eleven. On 2026-11-21
  `tests/engine-selftest.lc` passed over the committed `x86_64-linux` library on the same
  server engine (79 checks, none failed). The same day the IDE on the maintainer's Windows PC
  (OXT-Beyond 0.2.8-dp.1, 64-bit) loaded the committed `x86_64-win32` library as an installed
  extension: `wpLibraryVersion()` answered, and the community gallery's WebP Studio encoded a
  picture and decoded it back (runbook section 8). OXT-Beyond's Android check app (its pull
  request 614, run 44906425449) called `wpLibraryVersion()` on an Android 16 x86_64 emulator.
  All ten were rebuilt on 2026-11-22 for the animation-length limit (row 8: run 44965414934
  from 17cbef6, commit 3d35c4a), beside a web archive rebuilt by hand (17cbef6), and
  `tests/engine-selftest.lc` passed over the rebuilt `x86_64-linux` library on the same server
  engine (93 checks, none failed). The Windows IDE and Android app records above are of the
  2026-11-21 libraries. On 2026-12-26 the self-test passed over the published package's rebuilt
  libraries on OXT-Beyond 0.2.8's server engines for Windows, macOS and Linux (x86_64 and ARM;
  93 checks on each), and 0.2.10's IDE on those systems made one call to it the next day (runbook
  section 8); no engine has loaded the rebuilt 32-bit and Android ones.
- Publishing: `SethMorrowSoftware/webpxt` was adopted on 2026-11-22 (publish-members run
  45057822892 at 75d0713, 3 commits; row 7), and each green main publishes it from then on.

| # | What | Needs | Runbook | Done when |
|---|---|---|---|---|
| 1 | DONE 2026-11-21 (run 44846691681, commit 21f75b8, and the web archive): the first release-binaries dispatch with `members: webpxt`, then the `ships` row | - | - | `webpxt/src/code/` holds every platform and the freshness gate demands them |
| 2 | The first IDE pass: install the extension, `wpLibraryVersion()`, a WebP file decoded into an image object and that image encoded back, an animation stepped, on Windows, Linux and a Mac. (Windows, 2026-11-21: installed, `wpLibraryVersion()`, and WebP Studio's first scene, which encodes a picture and decodes it back; no animation stepped there yet.) | S1, after #1 | - | each answers as `webpxt/docs/api-reference.md` says |
| 3 | The web archive (`wasm32-emscripten/webpxt.a`) linked into OXT-Beyond's web engine | OXT-Beyond | - | `wpLibraryVersion()` answers in the web IDE |
| 4 | An lce package (`tools/build-lce-packages.py`) and a place on the extensions site. PACKAGED 2026-11-21: `webpxt-0.1.0.lce` (`org.openxtalk.library.webpxt`, the six desktop rows and the four Android ids; the web archive is in no package) is a row of `tools/build-lce-packages.py`, and a package built from that change's tree passed the workflow's engine check run locally (validated, loaded and `wpLibraryVersion()` probed on OXT-Beyond v0.2.7-rc.6's Linux server engine, no picture read). Its Windows DLLs import only DLLs every Windows has, so no Visual C++ runtime goes beside them. The site lists it from the release the first push to main after that change publishes. Still owed: an install from the site in an IDE (verified statically; needs an OXT pass) | S1, after that release | - | the package installs from the site |
| 5 | An in-engine harness folded into the suite paste, replacing its NO_HARNESS entry | coding | - | the board's webpxt row has a pill and a Run |
| 6 | A demo stack (open a WebP file, show it, save an image as WebP; the kit's look) | coding | - | a paste-and-run example in `webpxt/examples/` |
| 7 | DONE 2026-11-22 (publish-members run 45057822892 at 75d0713, 3 commits): adopt and publish `SethMorrowSoftware/webpxt` | - | - | the repository holds the member with its `Suite-Commit:` trailers |
| 8 | DONE 2026-11-22 (run 44965414934, commit 3d35c4a, and the web archive): the animation-length limit (found by Codex in review of the pull request that brought webpxt in): a whole animation ends by 2,147,483,647 ms (about 24.8 days), written or read, because libwebp keeps a frame's start in a 32-bit int both ways. Fixed 2026-11-22: `wpx_animenc_add` refuses the frame that would end an animation later (before, the 3,580th frame of ten minutes overflowed and the file read back with a frame of 0 ms) and `wpx_anim_open` refuses a file whose frames add up to more (before, libwebp's decoder overflowed). The smoke test and `tests/engine-selftest.lc` hold both sides; the engine test passes on the server engine over the rebuilt `x86_64-linux` library (93 checks, none failed) and fails exactly its five new checks over the libraries committed 2026-11-21. The web archive was rebuilt by hand with emsdk 6.0.12, the other ten by the release-binaries dispatch (`build: named`, `members: webpxt`) | - | - | `webpxt/src/code/` holds libraries built from the fix |

### 2.16 barcodext

- Joined 2026-11-20: zxing-cpp 3.1.1 (pinned to the commit of its tag, with the Zint backend
  its writer is built on) behind the `bcx_*` C++ shim (ABI 1) and the `bc*` binding.
  Records: the shim's smoke test (every kind the library writes is created and read back)
  and random-input test, clean under ASan/UBSan, also as a 32-bit build and as WebAssembly
  under node; and `tests/engine-selftest.lc` on OXT-Beyond's headless Linux server engine
  over a locally built library (2026-11-20), which its native lane repeats on every change.
  Every picture read so far was drawn by the library's own writer. The engine loads of
  2026-11-21 are under Binaries; beyond those runs it is verified statically; needs an OXT
  pass.
- Binaries and publishing: as webpxt's (`SethMorrowSoftware/barcodext` was adopted in the
  same publish run, 2 commits; row 8); its engine self-test passed over the committed
  `x86_64-linux` library on 2026-11-21 too (80 checks, none failed). The same day its
  `x86_64-win32` library loaded in the Windows IDE as webpxt's did (`bcLibraryVersion()`
  answered, and the gallery's Barcode Studio made a QR Code and read it back; runbook
  section 8), and its `x86_64-android` one answered `bcLibraryVersion()` in OXT-Beyond's
  Android check app. The published package's self-test passed on OXT-Beyond 0.2.8's server
  engines for Windows, macOS and Linux (x86_64 and ARM) on 2026-12-26 (80 checks on each), and
  0.2.10's IDE on those systems made one call to it the next day (runbook section 8). No engine
  has loaded the other committed libraries.

| # | What | Needs | Runbook | Done when |
|---|---|---|---|---|
| 1 | DONE 2026-11-21 (run 44846691681, commit 21f75b8, and the web archive): the first release-binaries dispatch with `members: barcodext`, then the `ships` row | - | - | `barcodext/src/code/` holds every platform and the freshness gate demands them |
| 2 | The first IDE pass: install the extension, `bcLibraryVersion()`, a QR Code created into an image object and read back from its `imageData`, on Windows, Linux and a Mac. (Windows, 2026-11-21: installed, `bcLibraryVersion()`, and Barcode Studio's first scene, a QR Code made and read back.) | S1, after #1 | - | each answers as `barcodext/docs/api-reference.md` says |
| 3 | A read of real photographs: a phone picture of a printed QR Code, an EAN-13 on a product, a turned and a poorly lit one | S1, after #1 | - | each is read, or the limit is written into `barcodext/docs/getting-started.md` |
| 4 | The web archive (`wasm32-emscripten/barcodext.a`) linked into OXT-Beyond's web engine | OXT-Beyond | - | `bcLibraryVersion()` answers in the web IDE |
| 5 | An lce package (`tools/build-lce-packages.py`) and a place on the extensions site. PACKAGED 2026-11-21: `barcodext-0.1.0.lce` (`org.openxtalk.library.barcodext`, the six desktop rows and the four Android ids; the web archive is in no package) is a row of `tools/build-lce-packages.py`, and a package built from that change's tree passed the workflow's engine check run locally (validated, loaded and `bcLibraryVersion()` probed on OXT-Beyond v0.2.7-rc.6's Linux server engine, no picture read). Its Windows DLLs import only DLLs every Windows has, so no Visual C++ runtime goes beside them. The site lists it from the release the first push to main after that change publishes. Still owed: an install from the site in an IDE (verified statically; needs an OXT pass) | S1, after that release | - | the package installs from the site |
| 6 | An in-engine harness folded into the suite paste, replacing its NO_HARNESS entry | coding | - | the board's barcodext row has a pill and a Run |
| 7 | A demo stack (type text, see its QR Code; drop a picture, see what it holds; the kit's look) | coding | - | a paste-and-run example in `barcodext/examples/` |
| 8 | DONE 2026-11-22 (publish-members run 45057822892 at 75d0713, 2 commits): adopt and publish `SethMorrowSoftware/barcodext` | - | - | the repository holds the member with its `Suite-Commit:` trailers |

### 2.17 oscxt

- Joined 2026-11-21 from ShowControl (Seth Morrow Software's OSC, MIDI and Art-Net
  extensions): tinyosc behind the `osc_*` C shim (ABI 2) and the `osc*` binding, a codec
  over the script's own UDP sockets. The library id, every public handler and the helpers'
  names are ShowControl's, so an installed ShowControl `osc` extension upgrades in place.
  Records: the shim's smoke test, the shared vectors and the fuzzer, clean under
  ASan/UBSan (23 million fuzz inputs, 2026-11-21); the LCB suite under lc-run and the
  Script suite in OXT-Beyond's standalone engine with `-ui` (real UDP and the interop peer
  included) on Linux x86_64 over a locally built library (2026-11-21), which its native
  lane repeats on Linux, Windows and a Mac. Its IDE installs of 2026-11-22 are under
  Binaries; beyond them it is verified statically; needs an OXT pass.
- Binaries: committed 2026-11-22 by its first release-binaries dispatch (run 44985328988
  from 80c3b28, `build: named` with midixt, commit 0996fba: the six desktop rows, ABI 2),
  and the `ships` row lists all six. The same day the LCB and Script suites passed over the
  committed `x86_64-linux` library on OXT-Beyond's headless Linux engine (23 and 39 tests,
  328 and 255 checks, none failed or skipped), and the extensions site's pipeline built its
  package here, which installed and loaded on the pinned Linux server engine, `oscVersion()`
  answering 2. Then the maintainer's two PCs installed it over those libraries (runbook
  section 8): on Windows, OXT-Beyond 0.2.8-dp.1's IDE compiled the binding and loaded it,
  `oscVersion()` answered 2 and the self-test passed (29 checks and its UDP loopback, its
  sockets closed by its stop); on Linux, 0.2.8-dp.2's IDE loaded it from packages staged by
  the site's builder, and the self-test passed in the standalone engine. No engine has
  loaded the mac, 32-bit or ARM libraries. No Android build (`tools/build-android.sh`'s
  `DESKTOP_ONLY`: none has run yet).
- The showcase, `examples/osc-show-surface.livecodescript` (2026-11-21;
  OXT-Beyond's dark look by the owner's request): its engine tests passed on OXT-Beyond's
  headless Linux engine the same day; with oscxt loaded, its window, look and feel are
  verified statically; need an OXT pass (row 7). It opened without oscxt in OXT-Beyond
  0.2.8-dp.1's IDE on Windows and said what was missing. That run found two faults in all
  three ShowControl showcases: each opened with its left 390 pixels off the screen, and held
  the IDE as it opened (42 s here; MIDI Stage 81 s, the Light Board 112 s), built with
  messages unlocked (engine note 5.15). Fixed the same day: each builds with messages locked
  and centres its window, held by two engine tests that failed against the old build. Built
  so, it opened there that afternoon in 1.7 s, wholly on the screen (runbook section 8).
  That run found a third fault: after each close a frame of the show's loop was still
  queued, and the IDE keeps a closed stack in memory. Fixed the same day: the loop stops
  itself once its stack is closed, held by an engine test that failed first, and a Windows
  pass of that fix found nothing queued after either kind of close (runbook section 8).
  That pass found the Light Board's closed show still listing a socket named by the
  address its board sent from (engine note 6.21); this one, with oscxt loaded, does the
  same on the headless engine. Fixed the same day: the show closes every sender's name with
  its listener, held by the same test, strengthened first, and a Windows pass with oscxt
  loaded (2026-11-22, opened hidden) found no socket listed and nothing queued after its
  close (runbook section 8).
- Publishing: `SethMorrowSoftware/oscxt` (created empty by the owner on 2026-11-22) was
  adopted the same day (publish-members run 45074787966 at ce705cb, 2 commits; row 6), and
  each green main publishes it from then on.

| # | What | Needs | Runbook | Done when |
|---|---|---|---|---|
| 1 | DONE 2026-11-22 (run 44985328988, commit 0996fba): the first release-binaries dispatch with `members: oscxt midixt`, then the `ships` row | - | - | `oscxt/src/code/` holds every desktop platform and the freshness gate demands them |
| 2 | The first IDE pass: install the extension, `oscVersion()`, then `examples/osc-selftest.livecodescript` and a message to and from a real OSC peer (TouchOSC, QLab, Max) on Windows, Linux and a Mac. (2026-11-22: installed on Windows, `oscVersion()` 2 and the self-test's 29 checks and UDP loopback passed in the IDE; installed on Linux, the self-test passed in the standalone engine; no real peer yet, no Mac.) | S1, after #1 | - | the self-test is green and the peer shows and sends what the README says |
| 3 | Its place on the extensions site: its package row went in when it joined (2026-11-21; the probe, `oscVersion()`, must answer 2) and waited for #1's libraries; since they landed the package builds (2026-11-22: built here, installed and loaded on the pinned Linux server engine, the probe answering 2), and the first lce-packages run on main after them published it the same day (run 45013496611 from 2b3fb81: pre-release v2026.11.22.5; the site rebuilt by run 45014091443). DONE for OXT-Beyond's IDE, 2026-12-27: 0.2.10's on Windows, macOS and Linux (x86-64 and ARM) installed it from the published release, and repeats that after every one (1.2 #29, which keeps the other IDEs) | after #1 | - | the package installs from the site in an IDE |
| 4 | An in-engine harness folded into the suite paste, replacing its NO_HARNESS entry | coding | - | the board's oscxt row has a pill and a Run |
| 5 | An Android library, built and run on the emulator like the other members' | coding | - | `build-android.sh` lists oscxt and its tests run on the x86 emulators |
| 6 | DONE 2026-11-22 (publish-members run 45074787966 at ce705cb, 2 commits): the adoption of `SethMorrowSoftware/oscxt` | - | - | the repository holds the member's history |
| 7 | The showcase on a desktop engine: `examples/osc-show-surface.livecodescript` from start-here on Windows, Linux and a Mac, in a light and a dark system theme. (2026-11-22, with oscxt loaded, on Windows and Linux: opened hidden, it said "Nothing to set up" and its close left no socket and nothing queued; nobody has seen it on a screen with oscxt.) | S1, after #1 | - | it opens whole on the screen within two seconds, all five scenes play by themselves, every word fits and none is white on white, the footer says what it found, and a second after its window closes nothing of its loop is queued and none of its sockets is listed |

### 2.18 midixt

- Joined 2026-11-21 from ShowControl: RtMidi 6.0.0 (ALSA, CoreMIDI or Windows MM) behind
  the `midi_*` C shim (ABI 2) and the `midi*` binding, with input drained by polling (no
  callback runs script). ShowControl's names are kept, so an installed ShowControl `midi`
  extension upgrades in place. Records: the shim against a mock RtMidi that reproduces each
  backend's failures, clean under ASan/UBSan; the real library's smoke test on its
  no-service path; the LCB and Script suites on OXT-Beyond's headless Linux engine over
  locally built libraries (2026-11-21), which its native lane repeats on Linux, Windows and
  a Mac. Its IDE installs of 2026-11-22, and the first MIDI service on its record (ALSA),
  are under Binaries; beyond them it is verified statically; needs an OXT pass.
- Binaries: committed 2026-11-22 by oscxt's dispatch (run 44985328988, commit 0996fba: the
  six desktop rows, ABI 2; the Linux libraries link ALSA's `libasound.so.2`, the Windows
  ones WINMM and KERNEL32 alone), and the `ships` row lists all six. The same day the LCB
  and Script suites passed over the committed `x86_64-linux` library on OXT-Beyond's
  headless Linux engine, beside the mock (25 and 38 tests, 191 and 322 checks, none failed;
  with no MIDI service there the real library took its no-service path and said so, and
  the checks that need a service skipped), and the extensions site's pipeline built its
  package here, which installed and loaded on the pinned Linux server engine,
  `midiVersion()` answering 2. Then the maintainer's two PCs installed it over those
  libraries (runbook section 8). On Linux, OXT-Beyond 0.2.8-dp.2's IDE loaded it and the
  self-test passed in the standalone engine with every check run (38), its Tier 3 loopback
  among them: a note, a controller, a bend and a SysEx through an ALSA virtual port and back,
  the first MIDI service on its record. On Windows, 0.2.8-dp.1's IDE compiled the binding and
  loaded it, `midiVersion()` answered 2, the ports listed were the GS Wavetable synth alone,
  and the self-test passed (29; 2 skipped, Windows MM having no virtual ports). Two port-less
  ALSA clients, the shim's two port listers, stay for the life of the process
  (`midixt/CLAUDE.md`, "As built"). OXT-Beyond 0.2.10's IDE loaded the mac and ARM Linux
  libraries on 2026-12-27, for one call (runbook section 8); no engine has loaded the 32-bit
  ones. No Android library: RtMidi's Android backend needs API 29 and JNI, above the suite's
  API 21 floor. The web archive (`wasm32-emscripten/midixt.a`, 2026-11-22, built by hand with
  Emscripten 6.0.12 as the other members' are): the same shim over midixt's own Web MIDI
  layer, `src/midi_web.c` (RtMidi 6.0.0's Web MIDI backend delivers input only to a callback,
  which a poll never reads), its tests run under node against a stand-in for the browser's
  Web MIDI (`tests/web/fake-web-midi.js`), and the `ships` row lists it. No web engine links
  it yet (row 7) and no browser has run it: verified statically; needs a pass in a browser.
- The showcase, `examples/midi-stage.livecodescript` (2026-11-21): its
  engine tests passed on OXT-Beyond's headless Linux engine the same day, over the mock
  library and over the real one with no MIDI service (where it decodes and says why). On
  2026-11-22, with midixt installed, it opened hidden in the IDE on the maintainer's Linux
  PC, its virtual port made and found again through ALSA ("Nothing to set up"), and on
  Windows, naming the GS Wavetable synth for Sound; each close left no port and nothing
  queued (runbook section 8). On Linux it offered for Sound the port RtMidi makes to read
  its own cable, which would have played the player's notes into the stage's own input;
  fixed the same day (`mdsReads`, its test failing first). Rebuilt there with that fix, it
  offered no output for Sound ("There is no MIDI output here to play through."), and
  opened again after a close threw "can't find handler midiControlChange": its stop had
  left the mode "cable" with the cable's handles emptied, so the next open's own stop
  silenced through an empty handle (engine note 6.4); fixed the same day
  (`TestTheStageOpensAgainAfterAClose`, failing first), and built from the fix it opened
  again after either kind of close on both PCs, with no error; left playing 10 s on
  Linux, it read back through ALSA all 86 messages its player sent, 3 ms from send to
  stage on average: its first messages through a MIDI service (runbook section 8).
  Nobody has watched or heard it: verified statically; needs an OXT pass (row 6). It
  opened without midixt in OXT-Beyond 0.2.8-dp.1's IDE on Windows and said what was
  missing. That run found two faults in all three ShowControl showcases: each opened
  with its left 390 pixels off the screen, and held the IDE as it opened (81 s here;
  OSC Show Surface 42 s, the Light Board 112 s), built with messages unlocked (engine note
  5.15). Fixed the same day: each builds with messages locked and centres its window, held
  by two engine tests that failed against the old build. Built so, it opened there that
  afternoon in 3.0 s, wholly on the screen (runbook section 8): over the two seconds row 6
  asks, and what the rest is has not been measured. That run found a third fault: after each
  close a frame of the show's loop was still queued, and the IDE keeps a closed stack in
  memory. Fixed the same day: the loop stops itself once its stack is closed, held by an
  engine test that failed first, and a Windows pass of that fix found nothing queued after
  either kind of close (runbook section 8). It opens no socket. On the web (2026-11-22) it
  says the web's reasons in its footer (a frame that does not allow MIDI, as a gallery's
  player is; a question the person has not answered; a refusal) and looks again each second
  until the browser has answered, held by two engine tests that hand it the web layer's
  words and failed against the stage before them; verified statically; needs a pass in a
  browser (row 8).
- Publishing: `SethMorrowSoftware/midixt` (created empty by the owner on 2026-11-22) was
  adopted the same day (publish-members run 45074787966 at ce705cb, 5 commits; row 5), and
  each green main publishes it from then on.

| # | What | Needs | Runbook | Done when |
|---|---|---|---|---|
| 1 | DONE 2026-11-22 (run 44985328988, commit 0996fba): the first release-binaries dispatch with `members: oscxt midixt`, then the `ships` row | - | - | `midixt/src/code/` holds every desktop platform and the freshness gate demands them |
| 2 | Real MIDI on the record: `examples/midi-selftest.livecodescript`'s Tier 3 (a virtual port looped back) and a hardware keyboard or a DAW sending notes in, on Linux (ALSA), a Mac (CoreMIDI) and Windows (where only hardware or a loopback driver works: Windows MM has no virtual ports). (Linux, 2026-11-22: Tier 3 passed through ALSA on the maintainer's PC, every check run; no keyboard or DAW yet.) | S1 + MIDI gear, after #1 | - | notes in and out arrive in order with their timing, and a DAW's saved routing finds "ShowControl In" / "ShowControl Out" |
| 3 | Its place on the extensions site: its package row went in when it joined (2026-11-21; the probe, `midiVersion()`, must answer 2) and waited for #1's libraries; since they landed the package builds (2026-11-22: built here, installed and loaded on the pinned Linux server engine, the probe answering 2), and the first lce-packages run on main after them published it the same day (run 45013496611 from 2b3fb81: pre-release v2026.11.22.5; the site rebuilt by run 45014091443). DONE for OXT-Beyond's IDE, 2026-12-27: 0.2.10's on Windows, macOS and Linux (x86-64 and ARM) installed it from the published release, and repeats that after every one (1.2 #29, which keeps the other IDEs) | after #1 | - | the package installs from the site in an IDE |
| 4 | An in-engine harness folded into the suite paste, replacing its NO_HARNESS entry | coding | - | the board's midixt row has a pill and a Run |
| 5 | DONE 2026-11-22 (publish-members run 45074787966 at ce705cb, 5 commits): the adoption of `SethMorrowSoftware/midixt` | - | - | the repository holds the member's history |
| 6 | The showcase on a desktop engine with a real MIDI service: `examples/midi-stage.livecodescript` on a Mac and Linux (its virtual port), on Windows with and without a loopMIDI port, Sound through the GS Wavetable synth, and a keyboard plugged in. (2026-11-22, hidden in OXT-Beyond's IDE on the maintainer's PCs, 10 s of play each: on Linux, over its virtual port through ALSA, the stage read all 86 messages the player sent, 3 ms from send to stage, and its close left no port; on Windows with no loopMIDI port it decoded all 86. Not yet on a screen, heard, on a Mac, through a loopMIDI port or with a keyboard. 2026-11-30, by a tester's forum report: on an M4 Mac it played a USB keyboard over CoreMIDI once its Sound output was forced in the script; the output chooser and the earlier program changes that report led to need a Mac pass, and an old Yamaha PSR's lost first note a pass on one; runbook section 8.) | S1 + a MIDI keyboard, after #1 | - | it opens whole on the screen within two seconds, the footer names the cable, the stage shows every note the player sends, Sound plays and stops with nothing left sounding, the keyboard's notes show in blue, and closing its window closes every port it opened |
| 7 | The web archive linked into OXT-Beyond's web engine (its `tools/oxt/xtalk-extensions.json` pins it by SHA-256, as it pins the other members'), then in a web player release | OXT-Beyond | - | `midiVersion()` answers 2 in the web IDE |
| 8 | Web MIDI in a browser: the web IDE or Stack Player in Chrome, the browser's question answered yes and no, a loopback port (loopMIDI, the IAC Driver) found as MIDI Stage's cable, Sound through a real output, a keyboard's notes in blue, and MIDI Stage in the community gallery's player (its frame allows no MIDI: it must decode and say so) | after #7 + a browser with Web MIDI | - | the stage reads what the player sends through the loopback port, and in the gallery it plays on, saying the frame does not allow MIDI |

### 2.19 artnetxt

- Joined 2026-11-21 from ShowControl: Art-Net (DMX512 lighting over UDP) in pure LiveCode
  Builder, with no shim and no native library: the codec packs and parses, and the
  script's own UDP sockets carry it. ShowControl's names are kept. Records: the LCB suite
  under lc-compile `-Werror` and lc-run, and the Script suite in OXT-Beyond's standalone
  engine with `-ui` (real UDP, discovery and DMX against the virtual node
  `tools/sim/artnet_node.py`), on Linux x86_64 (2026-11-21), which its native lane repeats
  on Linux, Windows and a Mac. The same day OXT-Beyond 0.2.8-dp.1's IDE on Windows (64-bit)
  compiled the binding with its own lc-compile, loaded it and ran the showcase: its first
  desktop IDE and first Windows engine (runbook section 8). The self-test has not run in an
  IDE, and no hardware node: verified statically; needs an OXT pass.
- Binaries: none, ever; there is no `src/code/`. An lce package carries the module alone.
- The showcase, `examples/artnet-light-board.livecodescript` (2026-11-21):
  its engine tests passed on OXT-Beyond's headless Linux engine the same day; its look and
  feel on a Mac and on Linux, and a real node or desk, are verified statically; need an OXT
  pass (row 7). On Windows the same day it ran, the rig lighting from what the board sent
  ("35 sent, 34 read, 0 ignored" when its picture was taken). That run found two faults in
  all three ShowControl showcases: each opened with its left 390 pixels off the screen, and
  held the IDE as it opened (112 s here; OSC Show Surface 42 s, MIDI Stage 81 s), built with
  messages unlocked (engine note 5.15). Fixed the same day: each builds with messages locked
  and centres its window, held by two engine tests that failed against the old build. Built
  so, it opened there that afternoon in 5.0 s, running, wholly on the screen (runbook
  section 8): over the two seconds row 7 asks, and what the rest is has not been measured.
  That run found a third fault: after each close a frame of the show's loop was still
  queued, and the IDE keeps a closed stack in memory. Fixed the same day: the loop stops
  itself once its stack is closed, held by an engine test that failed first, and a Windows
  pass of that fix found nothing queued after either kind of close (runbook section 8).
  That pass found a fourth: a second after each close one socket was still listed, named
  by the address the board sent from (engine note 6.21), and it went only when the stack
  was deleted. Fixed the same day: the show closes every sender's name with its listener,
  held by the same test, strengthened first, which failed on the headless engine too, and a
  Windows pass of that fix found nothing of the show listed a second after either kind of
  close, the self-test's stop likewise (runbook section 8).
- Publishing: `SethMorrowSoftware/artnetxt` (created empty by the owner on 2026-11-22)
  was adopted the same day (publish-members run 45074787966 at ce705cb, 2 commits; row 6),
  and each green main publishes it from then on.

| # | What | Needs | Runbook | Done when |
|---|---|---|---|---|
| 1 | The first IDE pass: install the extension, then `examples/artnet-selftest.livecodescript` on Windows, Linux and a Mac | S1 | - | the self-test is green on each |
| 2 | A real node or desk: ArtPoll discovery finds it and a DMX universe drives a fixture (or a node's own monitor), and a desk's ArtDmx arrives in script | S1 + Art-Net gear | - | the fixture follows the faders, and the desk's levels read back |
| 3 | Its place on the extensions site: its package row, a pure LCB module with no code folder, went in when it joined (2026-11-21; the probe builds an ArtPoll, which must be 14 bytes), and the lce-packages run of the push to main that brings it publishes the package. Staged, documented by Beyond's docs parser and packed here with the workflow's tools the same day. Published 2026-11-22 by the run of #200's merge (run 44973801763 from 9d534bd: pre-release v2026.11.22.2; the site rebuilt by run 44973913732). DONE for OXT-Beyond's IDE, 2026-12-27: 0.2.10's on Windows, macOS and Linux (x86-64 and ARM) installed it from the published release, and repeats that after every one (1.2 #29, which keeps the other IDEs) | S1, after the merge | - | the package installs from the site in an IDE |
| 4 | An in-engine harness folded into the suite paste, replacing its NO_HARNESS entry | coding | - | the board's artnetxt row has a pill and a Run |
| 5 | On Android, broadcast discovery and DMX from an engine (Internet permission ticked) | S1 | - | the virtual node or a real one sees the app |
| 6 | DONE 2026-11-22 (publish-members run 45074787966 at ce705cb, 2 commits): the adoption of `SethMorrowSoftware/artnetxt` | - | - | the repository holds the member's history |
| 7 | The showcase on a desktop engine: `examples/artnet-light-board.livecodescript` on Windows, Linux and a Mac; then with `kAlbAlsoTo` naming a real node, and paused with a desk sending universe 0 | S1 (+ Art-Net gear for the node and desk) | - | it opens whole on the screen within two seconds, all five scenes play by themselves, the node's fixture follows the board, the desk drives the rig, and a second after its window closes nothing of its loop is queued and none of its sockets is listed |
| 8 | The headless engine's rare abort at quit: 5 of 355 runs of `demo_test::TestAlsoToSendsOnlyWhenItNamesANode` on 2026-11-21 (OXT-Beyond's `9.7.1-OXT` build 25923, Linux x86_64; 1 of 211 with the showcase before that day's closed-window fix, 4 of 144 after) never exited. In one run of each, gdb found glibc reporting a corrupt heap (`free(): corrupted unsorted chunks`) as the engine freed its objects at quit, from the same engine frames, and the engine's abort handler then waiting in `exit()` on malloc's lock until the runner killed it, the run's TAP output lost with it. One run under valgrind's memcheck reported no invalid read or write (only mismatched free and delete pairs, from 7 sites). The likeliest cause, found the same day (engine note 6.21; INFERRED from the engine's source): the test closed its own listener after it had heard the show, which leaves the show's address listed as a socket on a closed descriptor and the engine's socket thread spinning over it, and at quit `X_close` frees every socket, and the list, without that thread's lock, and only later stops the thread. Since the same day the test closes the names its listener heard first, the show and the self-test do the same, and the members' test runner closes whatever a run left listed before it quits (`scCloseLeftSockets`). 700 runs of the test with its fix (the show's too, the runner's not), the same day: none failed, 350 of them counted by the test's own PASS line; under the earlier rate about ten would have. Other suites were not counted | S1 (Linux) | - | reported to OXT-Beyond (the lock in `X_close`, or a listener's closing taking its senders' names with it), and the test passes 1000 runs in a row |

### 2.20 pdfxt

- Joined 2026-11-20: PDFium (the prebuilt shared library of bblanchon/pdfium-binaries release
  `chromium/8165`, pinned by SHA-256 in `pdfxt/src/pdfium.pin`, shipped as a second file
  beside the shim and loaded at run time) behind the `pdx_*` C shim (ABI 1) and the `pdf*`
  binding, whose names are mechanical. Read-only: open, draw, text, search, outline, links.
  Records: the shim's smoke test over the PDFs it carries, clean under ASan/UBSan, and run by
  its lane on every platform it ships for (run 44840908920, 2026-11-21: the six desktop rows,
  and the Android 6.0 emulator for both x86 ABIs; the ARM ABIs built, not run; two PDFs then,
  the third, a filled-in form, added later that day, below); and
  `tests/engine-selftest.lc` on OXT-Beyond's headless Linux server engine over a locally built
  library (2026-11-20), which its native lane repeats on every change; and the Windows IDE
  (2026-11-21, the maintainer's 64-bit OXT-Beyond over CI's `x86_64-win32` library): the
  same self-test passed 64 checks and failed its 2 first-load checks, which cannot hold in a
  process that had loaded PDFium before, as that session had (`pdfxt/README.md` has the
  record; a fresh-session run is owed). The demo's dark look met the same PC that day
  (OXT-Beyond 0.2.8-dp.1): PDFium loaded and its tour ran to its end, and it showed the window
  opening partly off the screen and every label's words 5 pixels above it (engine note 5.19),
  both fixed the same day and held by `pdfxt/tests/demo-drive.livecodescript`, and the fixed
  window met the same PC that day: put back where it had opened off the screen, it moved itself
  onto the screen, and no label was cut. The runs over its committed libraries are under
  Binaries. For everything beyond those runs it is verified statically; needs an OXT pass.
- Form fields: until 2026-11-21 a filled-in form drew blank, because PDFium's page drawing
  leaves widgets out (a review of the pull request found it). Since then flag 1 draws them
  through PDFium's form module, started when a document opens, its callbacks doing nothing, and
  no click or key reaches a form; the module ignores gray, so the shim makes them gray itself.
  Held by `pdfxt/tests/fixtures/form.pdf` in the smoke test (under ASan/UBSan, where 4 of its
  checks fail without the change), the engine self-test on the server engine and the demo drive
  on the desktop engine, all on Linux; the sample's cover carries a field too. The native lane
  runs the smoke test on the other platforms.
- Floors: PDFium's builders', above the suite's: macOS 13.0 (the suite: 10.15 and 11.0),
  Android API 23 (21), glibc 2.16. On an older system the extension loads and refuses with a
  reason. No web build: the prebuilt wasm PDFium is a whole Emscripten program.
- Binaries: committed 2026-11-22 by its first release-binaries dispatch (run 44990932105
  from 65e722d, `build: named`, `members: pdfxt`, commit c7acd39): TWO files on each of the
  six desktop rows and the four Android ids, 80 MB in all, nearly all of it PDFium (4 to 8 MB
  a platform, 16 MB for the universal mac one), and the `ships` row lists all ten. The
  installer took each pair through its companion check, and every committed `pdfium.<ext>`
  is the pinned file byte for byte (the freshness gate's companion leg). The run's desktop
  lanes ran the smoke test on each row (the mac x86_64 slice under Rosetta); its Android job
  tested the x86 pairs on the Android 5.0 emulator, where the test runs only its 12 refusal
  checks and says "passed IN PART", as designed (PDFium needs API 23; the whole test is the
  native lane's, on Android 6.0, which had passed for the same sources that day, run
  44983372687 from f484709); the ARM ones built and checked, not run. The same day, over the
  committed `x86_64-linux` pair on OXT-Beyond 0.2.7-rc.6's Linux engines: the engine
  self-test passed 70 checks, none failed, and the demo drive 84 and the demo's own checks
  50, none failed; and the extensions site's package, built from the committed libraries
  by `tools/build-lce-packages.py` (both files a platform), was installed by OXT-Beyond's
  extension-utils, loaded and probed (`pdfLibraryVersion()`), and the same self-test passed
  over the installed copy, 70, none failed.
- Writing (ABI 2, 2026-11-30): 26 calls that make and change PDFs: new documents and pages,
  rotation, deleting, importing pages from another document, flattening, the 14 standard fonts
  and loaded TrueType fonts (measured by glyph advance), text at a point and in a wrapped,
  aligned box, lines, rectangles, images and JPEGs, the fields of a form listed and filled in,
  attachments, and saving to a file or to bytes. Records: the smoke test, 386 checks, clean
  under ASan/UBSan, and the engine self-test, 107 checks, and the demo drive (84, and the
  demo's own 50), all over a locally built library on OXT-Beyond 0.2.7-rc.6's Linux engines,
  none failing; the getting-started examples (an invoice, a stamped letter, a filled-in
  form) run on the server engine and drawn by Poppler's pdftoppm, a reader that shares no
  code with PDFium, each as written. Everything else about writing is verified statically;
  needs an OXT pass.
- Publishing: `SethMorrowSoftware/pdfxt` (created empty by the owner on 2026-11-20) was
  adopted on 2026-11-22 (publish-members run 45074787966 at ce705cb, 2 commits), and each
  green main publishes it from then on.

| # | What | Needs | Runbook | Done when |
|---|---|---|---|---|
| 1 | DONE 2026-11-22 (run 44990932105, commit c7acd39): the first release-binaries dispatch with `members: pdfxt`, then the `ships` row | - | - | `pdfxt/src/code/` holds both files for every platform and the freshness gate demands them |
| 2 | The first IDE pass: install the extension, `pdfLibraryVersion()`, open a PDF, a page into an image both ways (`pdfRenderPageBMP` as its text, `pdfRenderPage` as its imageData), `pdfPageText`, a search with its highlight rectangles, on Windows, Linux and a Mac | S1, after #1 | - | each answers as `pdfxt/docs/api-reference.md` says, and the colours are right (red is red) on each platform |
| 3 | A standalone on each desktop platform and on Android 6.0 or later: the builder carries BOTH libraries and the shim finds PDFium beside itself (on Android as `libpdfium.so`) | S1, after #1 | - | a built app opens a PDF |
| 4 | The extensions site's package, installed: `tools/build-lce-packages.py` has pdfxt's row since 2026-11-21 (it waited for #1's libraries; a package carries every file of a platform's folder, so both go in, and GDI32.dll, which the pinned `pdfium.dll` imports, is a system DLL there). Since they landed the package builds (2026-11-22: built here from the committed libraries, 40 MB, installed and loaded on the pinned Linux server engine, the probe answering, and the engine self-test passing over the installed copy, Binaries above), and the first lce-packages run on main after them published it the same day (run 45077570248 from 077ea0e: pre-release v2026.11.22.8; the site rebuilt by run 45077717801). DONE for OXT-Beyond's IDE, 2026-12-27: 0.2.10's on Windows, macOS and Linux (x86-64 and ARM) installed it from the published release, and repeats that after every one (1.2 #29, which keeps the other IDEs) | S1, after #1 | - | the package installs from the site in an IDE on each desktop platform, with both libraries, and `pdfLibraryVersion()` answers |
| 5 | An in-engine harness folded into the suite paste, replacing its NO_HARNESS entry | coding | - | the board's pdfxt row has a pill and a Run |
| 6 | `pdfxt/examples/pdfxt-demo.livecodescript` used by a person: the tour it opens playing (five scenes; any click stops it), each scene's button and Play them all, then Open on a PDF of your own, zoom and scroll, the outline, a search, a click on a link and on a word, a box dragged out, the locked sample, Save page, Run every check (driven without a display on the Linux engine by `pdfxt/tests/demo-drive.livecodescript` since 2026-11-21; its earlier kit look drew two fields white on white in the Windows IDE's dark appearance that day, which the dark look of the same day was made to end; the dark look then played its whole tour there and opened partly off the screen with every label's words 5 pixels above it, both fixed that day, and the fixed window seen there the same day, on the screen with no label cut; nobody has used it by hand yet) | S1, after #1 | - | the window looks right on each desktop platform in both the light and the dark system appearance, the tour moves smoothly, the pages draw in the right colours, and the saved BMP opens |
| 7 | The suite board on an engine with pdfxt's name in the band of the members with no harness (2.13 #9 has the band) | S1 | 48 | pdfxt's name shows whole in the band, and the band ends above the members caption |
| 8 | Decide whether to build PDFium from source (to bring its floors down to the suite's) or keep the prebuilt | owner | - | recorded in `docs/OPEN-DECISIONS.md` |
| 9 | DONE 2026-12-01 (release run 46509520396, commit 460827a): the ABI 2 libraries, a release-binaries dispatch with `members: pdfxt`, so the committed files carry the writing calls | - | - | every committed `pdfxt.<ext>` decodes ABI 2 and the freshness gate passes |
| 10 | The writing calls in an IDE: the getting-started invoice, the letter and the filled-in form, made on Windows, Linux and a Mac, and each opened in another PDF reader (Acrobat, a browser, Preview) | S1, after #9 | - | each file opens in the other reader and looks as the guide says |

### 2.21 docxt

- Joined 2026-11-30: Word `.docx` templates filled from LiveCode Script, one document or a
  whole mail merge, in pure script with no shim and no native library (a `.docx` is a zip of
  XML, read and written with the engine's own compress and decompress). Records: its engine
  self-test in OXT-Beyond 0.2.7-rc.6's standalone engine with `-ui`, Linux x86_64, the same
  day (59 checks over five generated templates), every document it wrote read again by
  Python's zip and XML readers (`tools/verify-output.py`, itself proven by fifteen breaks it
  must refuse) and by LibreOffice. Its native lane repeats the run on Linux, Windows and a
  Mac. OXT-Beyond 0.2.10's IDE on Windows, macOS and Linux installed the published package
  on 2026-12-27 and made one call to it (runbook section 8). No template has been filled in
  an IDE, and no copy of Microsoft Word has opened its documents: verified statically; needs
  an OXT pass.
- Binaries: none, ever; there is no `src/code/`. Its lce package carries the library alone.
- Publishing: `SethMorrowSoftware/docxt` was created empty on 2026-11-30 and adopted on
  2026-12-01 (publish-members run 46583870589 from 611cfb6: one commit, `9b123e8`); later
  changes reach it when the suite gates go green on main.

| # | What | Needs | Runbook | Done when |
|---|---|---|---|---|
| 1 | The first IDE pass: install the package from the site, `docxVersion()`, then the self-test (`tests/engine-selftest.livecodescript`, saved into `tests/` and reopened) on Windows, Linux and a Mac | S1 | - | the self-test's SUMMARY shows no failure on each |
| 2 | Microsoft Word opens every document the self-test writes, on Windows and a Mac, with no "unreadable content" message and no data source prompt, and the merge prints a page per letter | S1 + Word | - | each opens cleanly and reads as `tools/verify-output.py` expects |
| 3 | A template made by a person in Word (not generated): an invoice with a table of items, filled and opened again in Word | S1 + Word | - | the result keeps the template's look and holds every value |
| 4 | DONE 2026-12-01: adopted and published `SethMorrowSoftware/docxt` (publish-members run 46583870589) | - | - | the repository holds the member with its `Suite-Commit:` trailers |
| 5 | A showcase demo: a form built from a template's fields (`docxFields`), filled and saved, and a merge from a list | coding | - | it carries the UI kit and the boot self-check, and its engine test passes |
| 6 | An in-engine harness folded into the suite paste, replacing its NO_HARNESS entry | coding | - | the board's docxt row has a pill and a Run |
| 7 | Pictures from data: a tag whose value is an image put where the tag was | coding | - | a filled template shows the picture in Word and LibreOffice |

### 2.22 duckdbxt

- Joined 2026-11-30: DuckDB 1.5.6 (MIT, pinned to the commit its tag names, built from source
  by its own CMake as an ExternalProject, static, with its core functions, Parquet and JSON
  compiled in and extension loading compiled out) behind the `ddx_*` C++ shim (ABI 1) and the
  `duck*` binding, whose names are mechanical. SQL over CSV, Parquet and JSON files, database
  files, results as text or value by value, prepared statements, long queries stepped from a
  script timer, a tab-delimited table added in one call. Records: the smoke test over every
  export, 125 checks, clean under ASan/UBSan with no leaks, and `tests/engine-selftest.lc` on
  OXT-Beyond's headless Linux server engine (9.7.1-OXT) over a locally built library, 61 checks,
  none failed, both on x86_64 Linux, 2026-11-30; its native lane repeats both on every change.
  For everything beyond those runs it is verified statically; needs an OXT pass.
- Size: about 44 MB stripped on x86_64 Linux, DuckDB linked in whole. The universal mac file
  holds two of that and must stay under GitHub's 100 MB a file; the native lane prints each
  row's stripped size.
- Not in it: the Excel extension (it needs vcpkg packages; Excel goes in through xlsxt's
  `xlReadGrid` and `duckInsertText`), httpfs and every extension that downloads, and a web
  build (DuckDB would put tens of megabytes and threads into every web stack;
  `duckdbxt/docs/building.md`).

| # | What | Needs | Runbook | Done when |
|---|---|---|---|---|
| 1 | DONE 2026-12-01 (run 46690429266, the three new members in one dispatch): the first release-binaries dispatch with `build: named`, `members: duckdbxt`, then the `ships` row | - | - | `duckdbxt/src/code/` holds every platform and the freshness gate demands them |
| 2 | DONE 2026-12-01: adopted and published `SethMorrowSoftware/duckdbxt` (publish-members run 46767643872 from e5cae04: three commits, the last `7b64784`) | - | - | the repository holds the member with its `Suite-Commit:` trailers |
| 3 | The first IDE pass: install the extension, `duckLibraryVersion()`, a CSV file queried into a field, a prepared statement, a stepped query with its progress, on Windows, Linux and a Mac | S1, after #1 | - | each answers as `duckdbxt/docs/api-reference.md` says |
| 4 | The extensions site's package (published 2026-12-01, pre-release v2026.12.01.5), installed. DONE for OXT-Beyond's IDE, 2026-12-27: 0.2.10's on Windows, macOS and Linux (x86-64 and ARM) installed it from the published release, and repeats that after every one (1.2 #29, which keeps the other IDEs) | S1 | - | the package installs from the site in an IDE on each desktop platform, and `duckLibraryVersion()` answers |
| 5 | An in-engine harness folded into the suite paste, replacing its NO_HARNESS entry | coding | - | the board's duckdbxt row has a pill and a Run |
| 6 | A demo stack: a CSV or Parquet file opened, queried and charted, with a long query stepped and stopped | coding | - | the demo's drive passes on the Linux desktop engine |
| 7 | The suite board on an engine with duckdbxt's name in the band of the members with no harness (2.13 #9 has the band) | S1 | 48 | duckdbxt's name shows whole in the band, and the band ends above the members caption |
| 8 | Release libraries with `duckdbxt/src/duckdb_edits.cmake` in them (2026-12-24): every committed library is still DuckDB 1.5.6 as released, which can end an Android app as it opens a database (OXT-Beyond's Android check, 2026-12-16 and 2026-12-24) and any app given an option refused early, such as `block_allocator_memory=100000TB`. Then OXT-Beyond's pin | a release-binaries dispatch, `build: named`, `members: duckdbxt` | - | all ten libraries are rebuilt, `smoke` and `cgroup` pass in the native lane's Android job, and OXT-Beyond pins the new files |

### 2.23 aixt

- Joined 2026-11-30: llama.cpp b12868 (with its ggml) and whisper.cpp 1.9.6, each pinned to
  the commit of its tag and compiled into one library against ONE ggml, behind the `aix_*`
  C++ shim (ABI 1) and the `ai*` binding: GGUF language models answer and hold a
  conversation on a job a stack follows from a timer, embeddings compare texts by meaning,
  and whisper models transcribe WAV, MP3 and FLAC recordings. Records: the shim's smoke test
  (every export over a two-layer test model the repository makes from nothing, and
  whisper.cpp's own test model and recording) and its random-call test (jobs left running,
  models freed under them, damaged model files and noise as recordings), both clean under
  ASan/UBSan, the random-call test over 150 seeds; three faults it found are fixed, each
  with a check that fails without the fix. And `tests/engine-selftest.lc` on OXT-Beyond's
  headless Linux server engine over a locally built library, the same day: 70 checks, none
  failed. Its native lane repeats both on every change. What a REAL model writes, hears and
  finds alike is the smoke test's REAL section, over pinned downloads in the native lane:
  green on 2026-12-01 (run 46569035259, 199 checks, x86_64 Linux).
  The published package's self-test passed on OXT-Beyond 0.2.8's server engines for Windows,
  macOS and Linux (x86_64 and ARM) on 2026-12-26 (60 checks on each, no speech model there),
  and 0.2.10's IDE on those systems made one call to it the next day (runbook section 8).
  More than that in an IDE, and a real model through an engine: verified statically; needs
  an OXT pass.
- Binaries: committed 2026-12-01 (release run 46571526482, commit 4370097; row 2), and the
  engine self-test passed over the committed `x86_64-linux` one that day (70 checks). 64-bit
  desktop only by design (`aixt/CLAUDE.md`, "As built"): `x86_64-linux`, `arm64-linux`,
  `x86_64-win32` and `universal-mac`, the Mac's two slices built one at a time and joined by
  the release workflow's mac-lipo job.
- Publishing: `SethMorrowSoftware/aixt` was created empty on 2026-11-30 and adopted on
  2026-12-01 (publish-members run 46712636238 from 24c2cfd: one commit, `37dcf5c`); later
  changes reach it when the suite gates go green on main.

| # | What | Needs | Runbook | Done when |
|---|---|---|---|---|
| 1 | DONE 2026-12-01 (run 46569035259 printed the hashes; its REAL section passed, 199 checks): pin the REAL models in `native-aixt.yml` (the language and embedding models' SHA-256 read from the lane's first run, which fails until they are written) and see the REAL section pass | coding | - | the lane's real-models job is green with every model pinned |
| 2 | DONE 2026-12-01 (run 46571526482, commit 4370097; its commit stage first refused the libraries over a gate that read a prototype as a definition, fixed the same day): the first release-binaries dispatch with `members: aixt` and `build: named`, then the `ships` row | dispatch | - | `aixt/src/code/` holds the four platforms and the freshness gate demands them |
| 3 | The first IDE pass: install the package from the site, `aiLibraryVersion()`, then a real model (Qwen2.5 1.5B Instruct) answering the getting-started questions, a job followed into a field, and a recording transcribed, on Windows, Linux and a Mac | S1, after #2 | - | each answers as `aixt/docs/getting-started.md` says, and the window stays alive while a job writes |
| 4 | Speed where AVX2 exists: the x86_64 libraries are built for SSE4.2 (`GGML_NATIVE` off), about half of what AVX2 gives. Measure a model's tokens a second both ways on one machine and decide whether a second x86_64 build, chosen at run time by the binding, is worth its size | coding + S1 | - | the measured numbers are in `aixt/docs/building.md` and the decision in `docs/OPEN-DECISIONS.md` |
| 5 | Android: whether a phone can hold a useful model beside an app, and ggml's arm64 Android paths tested on the emulator; until then `tools/build-android.sh` names aixt desktop-only | coding | - | an Android row of its own, or the reason it stays desktop-only written there for good |
| 6 | DONE 2026-12-01: adopted and published `SethMorrowSoftware/aixt` (publish-members run 46712636238) | - | - | the repository holds the member with its `Suite-Commit:` trailers |
| 7 | A showcase demo: a chat window over a model the person picks, its answer shown as it is written with a Stop button, and a search by meaning over a list | coding | - | it carries the UI kit and the boot self-check, and its engine test passes |
| 8 | An in-engine harness folded into the suite paste, replacing its NO_HARNESS entry (the test model is 172 KB, small enough to carry) | coding | - | the board's aixt row has a pill and a Run |

### 2.24 mssqlxt

- Joined 2026-11-30: Microsoft SQL Server and Azure SQL through FreeTDS 1.5.9's DB-Library
  (LGPL 2.0 or later, at the commit its tag names, built from source by its own CMake as an
  ExternalProject, with OpenSSL), which ships as a SECOND library, `freetds.<ext>`, that the
  `msx_*` C shim (ABI 1, MIT) loads from its own folder and never links, so a user may replace
  it; the `mssql*` binding's names are mechanical. Connections log in at TDS 7.4, encrypted by
  default; queries and stored procedures, several result sets, server messages, prepared
  statements whose values go in as literals of their type through `sp_executesql`, and long
  queries stepped from a script timer. Records: the smoke test over every export against SQL
  Server 2022 in a container, 134 checks, clean under ASan/UBSan with no leaks, and
  `tests/engine-selftest.lc` on OXT-Beyond's headless Linux server engine (9.7.1-OXT) over
  locally built libraries against the same server, 51 checks, none failed, both on x86_64 Linux,
  2026-11-30; its native lane repeats both on every change against a SQL Server service
  container. For everything beyond those runs it is verified statically; needs an OXT pass.
- FreeTDS is built lean: no Kerberos, OpenSSL required, and a real iconv (glibc's, the
  system's on macOS, win-iconv on Windows, GNU libiconv on Android: since 2026-12-02, after the
  audit found its own converters read every code page but 1252 as Latin-1); `src/freetds/prepare.cmake` edits its build, never its code, and the five headers
  it generates with Perl and gperf are committed and held to a regeneration
  (`tools/check-pins.py --source`).
- Not in it: Windows integrated (Kerberos/SSPI) and Azure AD logins, bulk copy, a web build
  (a browser cannot open the TCP connection TDS needs), and a revDB driver (it is a standalone
  extension on purpose).

| # | What | Needs | Runbook | Done when |
|---|---|---|---|---|
| 1 | DONE 2026-12-01 (run 46690429266, the three new members in one dispatch): the first release-binaries dispatch with `build: named`, `members: mssqlxt`, then the `ships` row | - | - | `mssqlxt/src/code/` holds both files for every platform and the freshness gate demands them |
| 2 | DONE 2026-12-01: adopted and published `SethMorrowSoftware/mssqlxt` (publish-members run 46767643872 from e5cae04: three commits, the last `07226ff`) | - | - | the repository holds the member with its `Suite-Commit:` trailers |
| 3 | The first IDE pass: install the extension, `mssqlLibraryVersion()`, connect to a server, a query into a field, a prepared statement, a stepped query with a cancel, on Windows, Linux and a Mac | S1, after #1, a server | - | each answers as `mssqlxt/docs/api-reference.md` says |
| 4 | Azure SQL: a connection with `encrypt=strict` and one with the default, and a query | an Azure SQL database | - | both connect and the strict one checks the certificate |
| 5 | `strict` on Windows, macOS and Android, where OpenSSL's default trust store is not the system's: read the system store (as curlxt does) or document the CA file to pass | coding | - | `strict` connects to a server with a publicly trusted certificate on each platform |
| 6 | The extensions site's package (published 2026-12-01, pre-release v2026.12.01.5), installed. DONE for OXT-Beyond's IDE, 2026-12-27: 0.2.10's on Windows, macOS and Linux (x86-64 and ARM) installed it from the published release, and repeats that after every one (1.2 #29, which keeps the other IDEs) | S1 | - | the package installs from the site in an IDE on each desktop platform with both files, and `mssqlLibraryVersion()` answers |
| 7 | An in-engine harness folded into the suite paste, replacing its NO_HARNESS entry (it needs a server, so its live half skips without one) | coding | - | the board's mssqlxt row has a pill and a Run |
| 8 | The suite board's band of members with no harness is full at fifteen names: rethink it (a fourth column or a smaller step) before the next harness-less member joins | coding | 48 | DONE 2026-12-01: the rows' pitch 26 and the band's step 14, seven lines, room for twenty-one (drawn on an engine that day; nineteen names since aixt's) |
| 9 | The suite board on an engine with mssqlxt's name in the band (2.13 #9 has the band) | S1 | 48 | DONE 2026-11-30 on OXT-Beyond's Linux desktop engine under a virtual display (runbook section 8): mssqlxt's name whole in the band, the band above the members caption; a desktop IDE's fonts still need an OXT pass |

### 2.25 ocrxt

- Joined 2026-11-30: text recognition through Tesseract 5.5.5 and Leptonica 1.87.0, with libpng,
  libjpeg-turbo and zlib, each built from source at the commit its release tag names by its own
  CMake as an ExternalProject and linked statically into ONE library under the `ocx_*` C++ shim
  (ABI 1, every export behind `guard()`); the `ocr*` binding's names are mechanical. Language data
  is never bundled (the owner's rule): `ocrLanguageURL` names `tessdata_fast` or `tessdata_best`
  at a pinned commit and the stack downloads it. Pictures from files, bytes and an image's
  pixels; text, words with confidence and boxes, hOCR, TSV and ALTO; rectangles and page modes;
  a background reading polled from a script timer; searchable PDFs. Records: the smoke test
  over every export with English data, 229 checks, clean under ASan/UBSan, and
  `tests/engine-selftest.lc` on OXT-Beyond's headless Linux server engine (9.7.1-OXT) over a
  locally built library, 73 checks, none failed, both on x86_64 Linux, 2026-11-30; its native
  lane repeats both on every change with the pinned English file (its SHA-256 checked). For
  everything beyond those runs it is verified statically; needs an OXT pass.
- The suite board's band took its sixteenth name: the rows' pitch 28 to 27 and the band's step
  16 to 14, six lines (2.22 #8). Drawn on OXT-Beyond's Linux desktop engine under a virtual
  display the same day (runbook section 8).
- Not in it: a web build (judged not practical now: the web engine links a member's archive
  into its own module, and Tesseract plus a language download would weigh on every web stack;
  the browser route is tesseract.js, Tesseract compiled to WebAssembly, behind the same `ocr*`
  handlers, as its own piece of work, #6); TIFF, GIF and WebP input; handwriting; Tesseract's
  legacy engine.

| # | What | Needs | Runbook | Done when |
|---|---|---|---|---|
| 1 | DONE 2026-12-01 (run 46690429266, the three new members in one dispatch): the first release-binaries dispatch with `build: named`, `members: ocrxt`, then the `ships` row | - | - | `ocrxt/src/code/` holds the library for every platform and the freshness gate demands it |
| 2 | Android: the first build of the four ABIs (with the pinned cpu_features stage), which no machine has run yet | the native lane's `android` job | - | all four built, the x86 two tested on the emulator (in part: no language data on the device) |
| 3 | DONE 2026-12-01: adopted and published `SethMorrowSoftware/ocrxt` (publish-members run 46767643872 from e5cae04: two commits, the last `9cb7f6e`) | - | - | the repository holds the member with its `Suite-Commit:` trailers |
| 4 | The first IDE pass: install the extension, download English with `ocrLanguageURL`, read a receipt photo into a field, `ocrItems`, a background reading with a progress bar, a searchable PDF opened in a viewer, on Windows, Linux and a Mac | S1, after #1 | - | each answers as `ocrxt/docs/api-reference.md` says |
| 5 | The extensions site's package (published 2026-12-01, pre-release v2026.12.01.5), installed. DONE for OXT-Beyond's IDE, 2026-12-27: 0.2.10's on Windows, macOS and Linux (x86-64 and ARM) installed it from the published release, and repeats that after every one (1.2 #29, which keeps the other IDEs) | S1 | - | the package installs from the site in an IDE on each desktop platform and `ocrLibraryVersion()` answers |
| 6 | A web build over tesseract.js (WebAssembly), behind the same `ocr*` handlers | a design decision on size and download | - | a web stack reads the receipt fixture |
| 7 | An in-engine harness folded into the suite paste, replacing its NO_HARNESS entry (it needs language data, so its reading half skips without it) | coding | - | the board's ocrxt row has a pill and a Run |
| 8 | pdfxt plus ocrxt: a scanned PDF's pages drawn by pdfxt, read by ocrxt, written back as a searchable PDF, in a demo or the docs | coding | - | a demo or a documented script does it end to end |

---

### 2.26 mailxt

- Joined 2026-11-30: email in one pure-LiveCodeScript library over the engine's own sockets
  (asked for over curlxt and Beyond's MIME and OAuth2 libraries; why neither is used is in
  its CLAUDE.md). Records: `tools/run-engine-tests.py` in OXT-Beyond's standalone engine
  with `-ui`, 0.2.8-dp.3 and 0.2.7-rc.6, Linux x86-64 (2026-11-30), against local SMTP,
  IMAP, OAuth2 and HTTPS servers, Python's email package re-reading every message; its
  native lane repeats it on Linux, Windows and a Mac. The engine behaviours its transport is
  built around, a host-name check dropped while a message read is pending among them, are
  in `mailxt/docs/engine-findings.md`. No real provider: verified against local servers;
  needs a live-provider pass.
- Binaries: none; an lce package carries the script library alone.
- Publishing: `SethMorrowSoftware/mailxt` (created empty by the owner on 2026-11-30), to be
  adopted by a publish-members dispatch once the member is on main.

| # | What | Needs | Runbook | Done when |
|---|---|---|---|---|
| 1 | A live-provider pass: a Gmail and a Microsoft 365 test mailbox of the tester's own, signed in with `mailOAuthSignIn` (and a Gmail app password), mail sent to that mailbox only and read back over IMAP | S1 + test mailboxes + registered OAuth clients | - | both providers send and read, and a token refresh works |
| 2 | The first IDE pass on Windows, Linux and a Mac, and in HyperXTalk and LiveCode Community 9 | S1 | - | the example's dry run writes its .eml files, and a send to a local test server works |
| 3 | Report the engine's dropped host-name check (a pending message read during a TLS handshake; `mailxt/docs/engine-findings.md`, finding 3) to OXT-Beyond | the owner | - | fixed there, or an issue open |
| 4 | Its place on the extensions site: the package row went in when it joined. DONE for OXT-Beyond's IDE, 2026-12-27: 0.2.10's on Windows, macOS and Linux (x86-64 and ARM) installed it from the published release, and repeats that after every one (1.2 #29, which keeps the other IDEs) | those IDEs | - | the package installs from the site in an IDE |
| 5 | An in-engine harness folded into the suite paste, replacing its NO_HARNESS entry | coding | - | the board's mailxt row has a pill and a Run |
| 6 | The adoption of `SethMorrowSoftware/mailxt` | a publish-members dispatch | - | the repository holds the member's history |

### 2.27 jsxt

- Joined 2026-12-06: QuickJS-ng 0.18.0 (MIT, four C files at the commit of its tag, compiled
  into the library; `quickjs-libc` is NOT, so a context has no file, socket or process
  access) behind the `jsx_*` C shim (ABI 1) and the `js*` binding: code and ES modules
  evaluated, functions called with JSON arguments, values, JSON and bytes both ways, a
  module registry a script library is loaded from, timers and promise jobs pumped by the
  stack, events a script posts polled by the stack, and time, memory and stack limits.
  Records, all 2026-12-06: the shim's smoke test over every export and its random-call test
  (40 seeds), both clean under ASan/UBSan with the leak check; one fault the random test
  found inside QuickJS-ng (a use after free when a context closes over a module stopped at
  a top-level await) is worked around in the shim and held by a smoke case.
  `tests/engine-selftest.lc` on OXT-Beyond's headless Linux server engine (9.7.1-OXT,
  x86_64) over a locally built library: 92 checks, none failed. The web archive built with
  Emscripten 6.0.12, its tests run by node (there a context's stack limit is fixed small,
  as a browser's own stack cannot be measured). Its native lane repeats all of it on every
  change, on six desktop platforms and four Android ABIs. The package from the extensions
  site passed that self-test on 0.2.8's server engines for Linux (x86_64 and ARM), Windows
  and macOS, 2026-12-26 (run 52009337041). OXT-Beyond 0.2.10's IDE on those systems made one call to
  it the next day (runbook section 8). More than that in an IDE, and an engine on Android or the
  web: verified statically; needs an OXT pass.
- Binaries: the six desktop platforms and four Android ABIs, committed 2026-12-06 (row 1).
- Publishing: `SethMorrowSoftware/jsxt` does not exist yet; the owner creates it empty and a
  publish-members dispatch adopts it (row 3).

| # | What | Needs | Runbook | Done when |
|---|---|---|---|---|
| 1 | PARTLY DONE 2026-12-06 (run 47704336105, with lanxt, gpioxt and camxt; pull request 269): the ten libraries and the `ships` row. OWED: the web archive, committed by hand beside them | emsdk | - | `jsxt/src/code/` holds every platform and the freshness gate demands them |
| 2 | The first IDE pass: install the package from the site, `jsLibraryVersion()`, a script evaluated into a field, a JavaScript library loaded as a module and called, a timer pumped, a runaway loop stopped by the time limit, on Windows, Linux and a Mac | S1, after #1 | - | each answers as `jsxt/docs/getting-started.md` says |
| 3 | The repository `SethMorrowSoftware/jsxt` created empty, then adopted by a publish-members dispatch | the owner, then a dispatch | - | the repository holds the member with its `Suite-Commit:` trailers |
| 4 | Its package is on the extensions site. DONE for OXT-Beyond's IDE, 2026-12-27: 0.2.10's on Windows, macOS and Linux (x86-64 and ARM) installed it from the published release, and repeats that after every one (1.2 #29, which keeps the other IDEs) | S1 | - | the package installs from the site in an IDE, in HyperXTalk and LiveCode Community 9 too |
| 5 | An in-engine harness folded into the suite paste, replacing its NO_HARNESS entry | coding | - | the board's jsxt row has a pill and a Run |
| 6 | A demo stack: a JavaScript library (a Markdown or date library) loaded and used from a field, with the kit's look | coding | - | a paste-and-run example in `jsxt/examples/` |
| 7 | The web archive (`wasm32-emscripten/jsxt.a`) linked into OXT-Beyond's web engine | OXT-Beyond | - | `jsLibraryVersion()` answers in the web IDE |
| 8 | The band of members with no harness went to four columns on 2026-12-06 (room for twenty-seven names; gpioxt's is the twenty-second, camxt's the twenty-third, and mqttxt's, serialxt's and spellxt's, all three 2026-12-26, the twenty-fourth to the twenty-sixth), a long name taking two cells: drawn by no engine yet | S1 | 48 | the board shows every name whole, above the caption, on an engine |

### 2.28 lanxt

- Joined 2026-12-06: mDNS and DNS-SD (RFC 6762, RFC 6763) over mjansson/mdns 1.4.3 (public
  domain, one header vendored unchanged) behind the `lnx_*` C shim (ABI 1) and the `lan*`
  binding: services announced with a name, type, port and TXT entries; types browsed, each
  service a found, updated or lost event with its host, port and addresses; service types
  listed; `.local` names resolved. No thread: everything happens in `lanPoll`. A loopback
  kind of context runs the same code over 127.0.0.1 with no network. Records, all
  2026-12-06: the shim's smoke test over every export (91 checks on loopback contexts,
  hand-built and damaged packets among them, then a service announced and found over real
  multicast between two sockets on one machine) and its random-call and random-packet test
  (60 seeds), both clean under ASan/UBSan with the leak check; `tests/engine-selftest.lc`
  on OXT-Beyond's headless Linux server engine (9.7.1-OXT, x86_64) over a locally built
  library, 57 checks, none failed. Its native lane repeats all of it on six desktop
  platforms. The package from the extensions site passed that self-test on 0.2.8's server
  engines for Linux (x86_64 and ARM), Windows and macOS, 2026-12-26 (run 52009337041). Two
  machines have not found each other with it on the record, nothing has been exchanged with
  another mDNS program, and an IDE has made one call to it and no more (2026-12-27, runbook
  section 8): verified statically; needs an OXT pass.
- Binaries: the six desktop platforms, committed 2026-12-06 (row 1). Desktop only, by design
  (`lanxt/CLAUDE.md`).
- Publishing: `SethMorrowSoftware/lanxt` does not exist yet; the owner creates it empty and
  a publish-members dispatch adopts it (row 4).

| # | What | Needs | Runbook | Done when |
|---|---|---|---|---|
| 1 | DONE 2026-12-06 (run 47704336105, with jsxt, gpioxt and camxt; pull request 269): the first release-binaries dispatch with `build: named`, `members: lanxt`, then the `ships` row | dispatch | - | `lanxt/src/code/` holds the six desktop platforms and the freshness gate demands them |
| 2 | The first IDE pass, on TWO machines on one network (Windows, Linux or a Mac, in any pair): each announces, each finds the other, a socket opened to the address found, a withdrawal seen as lost; and the firewall or local-network prompt each system shows written down | S1 + a second machine, after #1 | - | each side lists the other within two seconds and loses it on close |
| 3 | Other mDNS programs: a printer or `_http._tcp` device found; a service of ours seen by `avahi-browse` and by `dns-sd -B`; a service of Avahi's and of Bonjour's found by us | S1 + those programs | - | each direction on the record, with what the names and TXT entries looked like |
| 4 | The repository `SethMorrowSoftware/lanxt` created empty, then adopted by a publish-members dispatch | the owner, then a dispatch | - | the repository holds the member with its `Suite-Commit:` trailers |
| 5 | Its package is on the extensions site. DONE for OXT-Beyond's IDE, 2026-12-27: 0.2.10's on Windows, macOS and Linux (x86-64 and ARM) installed it from the published release, and repeats that after every one (1.2 #29, which keeps the other IDEs) | S1 | - | the package installs from the site in an IDE, in HyperXTalk and LiveCode Community 9 too |
| 6 | Probing before announcing (RFC 6762 section 8.1): a name already in use on the network is refused or renamed, and a conflict heard later is an event | coding | - | two contexts announcing one name are told, on loopback and on a network |
| 7 | IPv6 transport (ff02::fb) beside IPv4, and known-answer suppression in queries | coding | - | a v6-only network finds services; a busy network's answers shrink |
| 8 | A demo stack: a network explorer (types, services, a service's record) and a two-machine chat that finds its peers, with the kit's look | coding | - | paste-and-run examples in `lanxt/examples/` |
| 9 | An in-engine harness folded into the suite paste (loopback contexts need no network), replacing its NO_HARNESS entry | coding | - | the board's lanxt row has a pill and a Run |
| 10 | Android: a Java helper in OXT-Beyond's Android engine that takes the MulticastLock, after which the library could be built for it | OXT-Beyond | - | an Android app finds a desktop's service |

### 2.29 gpioxt

- Joined 2026-12-06: a Raspberry Pi's pins (or any Linux board's with a GPIO character
  device), I2C and SPI over joan2937/lg 0.2.2 (public domain; its library half vendored
  unchanged and compiled on Linux only) behind the `gpx_*` C shim (ABI 1) and the `gpio*`
  binding: outputs, inputs with pull resistors, a watched pin's changes as queued events
  with their times, debounce and a watchdog, software PWM, servo pulses and pulse trains,
  I2C registers and blocks, SPI transfers. A simulator of all three (a chip of pins, an
  I2C device, an SPI loopback, a clock the stack moves) answers the same calls with the
  same refusals on every desktop platform. Records, all 2026-12-06 and ALL ON THE
  SIMULATOR: the shim's smoke test over every export (438 checks) and its random-call
  test (60 seeds), both clean under ASan/UBSan with the leak check, with lg compiled in
  and without; `tests/engine-selftest.lc` on OXT-Beyond's headless Linux server engine
  (9.7.1-OXT, x86_64) over a locally built library, 90 checks, none failed; and the package
  from the extensions site passed that self-test on 0.2.8's server engines for Linux
  (x86_64 and ARM), Windows and macOS, 2026-12-26 (run 52009337041).
  **No real pin has met it**: no Raspberry Pi, no `/dev/gpiochip`, no I2C or SPI device.
  Its native lane tries the kernel's `gpio-sim` and `i2c-stub` on the Linux runner
  (`tests/kernel-sim.sh`), best effort, and says which it reached. The lg path is
  verified statically; needs a Raspberry Pi pass.
- Binaries: the six desktop platforms, committed 2026-12-06 (row 1), 64-bit ARM Linux among
  them, a Raspberry Pi's own kind (row 2).
- Publishing: `SethMorrowSoftware/gpioxt` does not exist yet; the owner creates it empty
  and a publish-members dispatch adopts it (row 5).

| # | What | Needs | Runbook | Done when |
|---|---|---|---|---|
| 1 | DONE 2026-12-06 (run 47704336105, with jsxt, lanxt and camxt; pull request 269): the first release-binaries dispatch with `build: named`, `members: gpioxt`, then the `ships` row | dispatch | - | `gpioxt/src/code/` holds the six desktop platforms and the freshness gate demands them |
| 2 | PARTLY DONE 2026-12-06: the arm64 Linux library is built, committed and answers on OXT-Beyond's ARM Linux engine, on the simulator (run 52009337041). OWED: the same on a Raspberry Pi, and an armv7 one for 32-bit Raspberry Pi OS | a Raspberry Pi; coding for armv7 | - | `gpioLibraryVersion()` answers on a Raspberry Pi |
| 3 | The Raspberry Pi pass: an LED, a button with its events and debounce, PWM on a lamp, a servo, one I2C sensor and one SPI device, on a Pi 4 and a Pi 5 (whose chip number differs) | a Raspberry Pi, after #2 | - | each on the record with what was wired, and the labels in `gpioxt/README.md` narrowed to what ran |
| 4 | The kernel simulators in CI on the record: which of `gpio-sim` and `i2c-stub` the runner's kernel offers, and the smoke test's hardware section over them | CI | - | a lane run that names what it reached |
| 5 | The repository `SethMorrowSoftware/gpioxt` created empty, then adopted by a publish-members dispatch | the owner, then a dispatch | - | the repository holds the member with its `Suite-Commit:` trailers |
| 6 | Its package is on the extensions site. DONE for OXT-Beyond's IDE, 2026-12-27: 0.2.10's on Windows, macOS and Linux (x86-64 and ARM) installed it from the published release, and repeats that after every one (1.2 #29, which keeps the other IDEs) | S1 | - | the package installs from the site in an IDE, in HyperXTalk and LiveCode Community 9 too |
| 7 | A demo stack: a board drawn on the card over the simulator (LEDs, a button, a servo dial), the same script running on a board, with the kit's look | coding | - | a paste-and-run example in `gpioxt/examples/` |
| 8 | An in-engine harness folded into the suite paste (the simulator needs no board), replacing its NO_HARNESS entry | coding | - | the board's gpioxt row has a pill and a Run |
| 9 | COVERED by serialxt since 2026-12-26 (2.32): a board's UART is a serial port like any other there, listed and opened by name, with simulated ones for tests. Serial (UART), which lg's library half also offers | - | - | - |

### 2.30 camxt

- Joined 2026-12-06: webcams over openpnp-capture 0.0.30 (MIT; its common, linux, win and
  mac sources vendored unchanged: Video4Linux2, DirectShow, AVFoundation) behind the
  `cmx_*` C++ shim (ABI 1) and the `cam*` binding: the cameras listed with their formats,
  one opened, each new frame read as an imageData (or RGB, RGBA, grey), mirrored, flipped
  or shrunk; thirteen settings with ranges, defaults and automatics; the macOS permission
  question asked before the cameras are so much as listed. libjpeg-turbo 3.1.4.1 (ocrxt's pin) is built into the Linux library for
  cameras that send Motion-JPEG. A simulated camera answers the same calls with the same
  refusals on every desktop platform. Records, all 2026-12-06 and ALL ON THE SIMULATED
  CAMERA: the shim's smoke test over every export (491 checks) and its random-call test
  (60 seeds), both clean under ASan/UBSan with the leak check, with openpnp-capture
  compiled in and without; `tests/engine-selftest.lc` on OXT-Beyond's headless Linux
  server engine (9.7.1-OXT, x86_64) over a locally built library, 69 checks, none failed.
  **One real camera has been opened by it**: a Logitech C920 on Windows, in OXT-Beyond's
  IDE, the same day (row 2; `camxt/README.md` says what the run exercised). None on macOS
  or Linux, and the macOS permission question has never been asked. Its native lane tries the kernel's
  `vivid` test camera on the Linux runner (`tests/kernel-cam.sh`), best effort, and says
  whether it reached it. Verified statically; needs an OXT pass with a camera on macOS and
  Linux.
- Binaries: the six desktop platforms, committed 2026-12-06 (row 1). Desktop only, by design (`camxt/CLAUDE.md`).
- Publishing: `SethMorrowSoftware/camxt` does not exist yet; the owner creates it empty
  and a publish-members dispatch adopts it (row 5).

| # | What | Needs | Runbook | Done when |
|---|---|---|---|---|
| 1 | DONE 2026-12-06 (run 47704336105, with jsxt, lanxt and gpioxt; pull request 269): the first release-binaries dispatch with `build: named`, `members: camxt`, then the `ships` row | dispatch | - | `camxt/src/code/` holds the six desktop platforms and the freshness gate demands them |
| 2 | PARTLY DONE 2026-12-06 (OXT-Beyond's IDE on Windows x86_64, a Logitech C920: listed with 35 formats, opened at three sizes, a live picture at 20 frames a second on screen, mirror, flip, shrink, a snapshot exported, brightness read and changed, closed and reopened; `camxt/README.md`). OWED: every other setting, and a second program holding the camera. The first IDE pass with a camera, on Windows: the cameras listed, one opened near 640 by 480, a live picture in an image at 20 frames a second, mirror, shrink, a snapshot exported, every setting the camera has read and one changed, close and reopen, a second program holding the camera | S1 + a webcam, after #1 | - | each on the record with the camera's name and what its settings were |
| 3 | The same on Linux (a UVC camera: its YUYV and its MJPG formats both) and on macOS (the permission question: ask, yes, no, and a standalone with and without the usage text) | S1 + a webcam, after #1 | - | each on the record; the labels in `camxt/README.md` narrowed to what ran |
| 4 | The kernel test camera in CI on the record: whether the runner's kernel offers `vivid`, and the smoke test's real-camera section over it | CI | - | a lane run that names what it reached |
| 5 | The repository `SethMorrowSoftware/camxt` created empty, then adopted by a publish-members dispatch | the owner, then a dispatch | - | the repository holds the member with its `Suite-Commit:` trailers |
| 6 | Its package is on the extensions site, and OXT-Beyond's IDE on Windows had one installed on 2026-12-06 (row 2). DONE for OXT-Beyond's IDE, 2026-12-27: 0.2.10's on Windows, macOS and Linux (x86-64 and ARM) installed it from the published release, and repeats that after every one (1.2 #29, which keeps the other IDEs) | S1 | - | the package installs from the site in an IDE, in HyperXTalk and LiveCode Community 9 too |
| 7 | OXT-Beyond's macOS application and its standalone builder carry an `NSCameraUsageDescription` (without it `camOpen` refuses on a Mac, by design) | OXT-Beyond | - | `camPermission()` answers "ask" in the IDE on a Mac, then "granted" |
| 8 | A demo stack: a camera chooser, a live picture, the settings as sliders, a snapshot, and a barcode reader over barcodext, with the kit's look, running on the simulated camera when there is none | coding | - | a paste-and-run example in `camxt/examples/` |
| 9 | An in-engine harness folded into the suite paste (the simulated camera needs no camera), replacing its NO_HARNESS entry | coding | - | the board's camxt row has a pill and a Run |
| 10 | Cameras plugged in and unplugged noticed without `camRefresh`, and an open camera that is unplugged reported | coding | - | an event or an answer a stack can poll, on the three systems |

### 2.31 mqttxt

- Joined 2026-12-26: an MQTT 3.1.1 client in one pure-LiveCodeScript library (public
  `mqtt*`), for Home Assistant, ESP32 and Arduino boards and any broker: plain TCP, TLS,
  WebSockets and WebSockets over TLS on the engine's own sockets, and the browser's
  WebSocket in a web page; quality of service 0 to 2, retained messages, a last will, kept
  sessions, keep-alive and reconnecting, every event a message. A demo (`examples/mqtt-desk`,
  in the launcher) and a device Home Assistant's discovery finds
  (`examples/home-assistant-device`). Records, all 2026-12-26, x86-64:
  `tools/run-engine-tests.py` in OXT-Beyond's standalone engines 0.2.10, 0.2.9 and
  0.2.7-rc.6, on Linux and on Windows 11, with a window and without, also with
  `explicitVariables`, against brokers the run starts on 127.0.0.1 (a Python broker that
  also goes wrong on purpose, and on Linux Mosquitto 2.0.18), Python checking what the
  brokers received; the same, with the Python broker, in the engines of LiveCode Community
  9.6.3 and OpenXTalk Lite 9.7.1 on Windows 11; the same tests in the web Stack Player of
  0.2.10 in headless Chromium;
  and in 0.2.10's IDE on Linux, on a virtual screen, the package installed and the demo
  opened from `start-here` and used with the mouse. Its native lane repeats the engine run
  on Linux, Windows and a Mac on 0.2.10 and 0.2.7-rc.6, and the page run. The engine
  behaviours its transport is built around are in `mqttxt/docs/engine-findings.md`. No
  broker that is not the tests' own and no board: verified against local brokers; needs a
  live pass, and the demo an OXT pass by hand and in the other IDEs.
- Binaries: none; an lce package carries the script library alone.
- Publishing: `SethMorrowSoftware/mqttxt` is to be created empty by the owner; a
  publish-members dispatch then adopts it (row 9).

| # | What | Needs | Runbook | Done when |
|---|---|---|---|---|
| 1 | A live pass with Home Assistant on the tester's own network (its Mosquitto add-on, a user of its own): `examples/home-assistant-device` found by discovery, its reading shown, its switch thrown from Home Assistant and from the stack, the device shown unavailable when the stack quits | S1 + a Home Assistant of the tester's own | - | each on the record; the labels in `mqttxt/README.md` narrowed to what ran |
| 2 | A live pass with a board: an ESP32 or Arduino sketch (PubSubClient) publishing to a stack and switched from it, through the tester's own broker | S1 + a board + a broker | - | messages both ways on the record |
| 3 | A broker that is not on the same computer, over `mqtts://` and `wss://` with a certificate from a public authority and no `caFile` (the tests' certificates are an authority of their own, so the computer's own list of authorities has never decided a connection), and a line that really drops: the reconnect and what was queued | S1 + an account of the tester's own at a broker | - | connected with no option but the address; a pulled network cable survived |
| 4 | PARTLY DONE 2026-12-26 (OXT-Beyond 0.2.10's IDE on Linux x86-64, on a virtual screen, driven by a script and the screen's mouse: the package installed, the demo opened from the launcher and used against a local broker; `mqttxt/docs/testing.md`). OWED: the same by hand, and on Windows, a Mac, and in HyperXTalk and LiveCode Community 9: `examples/mqtt-desk` from the launcher, its thermometer and switch against a local broker, and its protocol log | S1 + Mosquitto on the tester's own machine | - | the window on the record on each, and the demo's honesty paragraph narrowed |
| 5 | Android and iOS: a client on a phone, the app sent to the background and brought back (the keep-alive, the reconnect) | S1 + a device | - | on the record, or the limits written into the guide |
| 6 | DONE 2026-12-26: OXT-Beyond 0.2.10 refuses a trusted certificate that has no common name and names only other hosts (`mqttxt/docs/engine-findings.md`, finding 12; 0.2.9 is the last that takes it), and the lane's rows on 0.2.10 hold it to that (`--strict-names`) | - | - | the lane shows the refusal on that release, and the finding names the last engine that took it |
| 7 | Its place on the extensions site: the package row went in when it joined. DONE for OXT-Beyond's IDE, 2026-12-27: 0.2.10's on Windows, macOS and Linux (x86-64 and ARM) installed it from the published release, and repeats that after every one (1.2 #29, which keeps the other IDEs) | those IDEs | - | the package installs from the site in an IDE, in HyperXTalk and LiveCode Community 9 too |
| 8 | An in-engine harness folded into the suite paste (the tests that need no broker: topics, the packet codec, addresses, the refusals), replacing its NO_HARNESS entry | coding | - | the board's mqttxt row has a pill and a Run |
| 9 | The repository `SethMorrowSoftware/mqttxt` created empty, then adopted by a publish-members dispatch | the owner, then a dispatch | - | the repository holds the member with its `Suite-Commit:` trailers |
| 10 | OXT-Beyond carries it built in: a row in its `tools/oxt/xtalk-extensions.json` pinned to the suite commit that holds the member, as mailxt's is | OXT-Beyond, after the merge | - | `mqttVersion()` answers in a released IDE with nothing installed |
| 11 | MQTT 5 (properties, reason codes, topic aliases, session and message expiry), beside 3.1.1 and chosen by an option, when an app needs something only it has | coding | - | a broker's MQTT 5 features reached from a stack, 3.1.1 clients unchanged |
| 12 | Client certificates (mutual TLS, which AWS IoT Core asks for): the engine's `secure socket` has no way to present one, so this starts in the engine | OXT-Beyond | - | a broker that demands a client certificate accepts a stack |
| 13 | A queue that outlives the app: messages of quality of service 1 and 2 that were not acknowledged kept in a file and sent on the next start | coding | - | a message published just before a quit arrives after the next launch |

### 2.32 serialxt

- Joined 2026-12-26: serial ports through each system's own calls behind the `srx_*` C shim
  (ABI 1) and the `serial*` binding: termios on Linux (and `termios2` for any speed), termios,
  `IOSSIOSPEED` and IOKit's list on macOS, overlapped I/O and SetupAPI's list on Windows.
  Ports listed with what they are, opened for one owner at any speed and shape, read as
  whole lines, text or bytes without waiting, written in the background; the signal lines
  set and watched; errors counted; an unplugged device told as an event. One thread to an
  open port, which only moves bytes and queues events. New names only: the engine's own
  serial ports (`open driver`) are untouched.
- Nothing is vendored. The library first picked for it (2026-12-06), wjwwood/serial (MIT),
  has had no commit since 2022-03-08 and no tag since 2015; its maintained fork,
  gbionics/serial_cpp, has the same gaps on Windows (blocking I/O without overlapped calls,
  no way to wait for data, no break) and takes no lock on an open port; libserialport is
  LGPL. The systems' own calls are few and documented, so the shim makes them itself.
- Simulated ports answer the same calls with the same refusals on every desktop platform: a
  loopback plug, a linked pair, and a board that talks as a small Arduino sketch does. The
  demo, `serialxt/examples/serial-bench.livecodescript`, plays on that board with nothing
  plugged in; `serialxt/examples/serialxt-board` is the same board as a sketch.
- Records, all 2026-12-26 and none with a real device: the shim's smoke test (every export;
  with two linked pseudo terminals opened by name as ports, 2922 checks) and its random-input
  test, clean under ASan/UBSan and under TSan; the Windows code built with MinGW-w64 and run
  under Wine 9.0, COM1 and COM2 the same linked pair (2749 checks), with OXT-Beyond's Windows
  engines over it there (the binding on the server engine, the pair opened through the public
  handlers, 205 checks; the demo on the desktop one), and built with Visual Studio 2022 for
  x64 and Win32 and run on Windows 11 with no port opened (1116 checks
  each, and the two ports of a paired Bluetooth device told apart); every desktop platform
  built and tested by the native lane on GitHub's machines, macOS among them (arm64, and
  x86_64 under Rosetta, 1278 checks each), and the one port their Windows machines have
  opened, set and closed on Windows' own driver (1182 checks in each build);
  `tests/engine-selftest.lc` on OXT-Beyond's headless Linux server engine (9.7.1-OXT,
  x86_64) over a locally built library, 184 checks, none failed; that file, carried by a
  stack (`tests/selftest-in-a-stack.livecodescript`), the guide's example and the demo on
  LiveCode Community 9.6.3's own engines for Windows, of 64 and of 32 bits, and on
  OpenXTalk Lite 9.7.1's, on Windows 11 (185 checks each, no port opened; the 64-bit two
  under Wine as well), which found that those engines give a refused value's error to the
  next extension call too (engine note 6.26);
  the demo driven on the
  desktop engine without a display in three states (with the extension, without it, with its
  library missing) and on a virtual one with the engine's own pointer and keys, and 68
  broken copies of it each caught; the guide's worked example taken
  out of the page and run; the sketch compiled for an Uno and run on an emulated one
  (simavr), held to the simulated board word for word through serialxt, 64 checks; and in a
  virtual machine (`serialxt/tests/vm/run.py`) a stock Ubuntu kernel's own `cdc_acm`,
  `ftdi_sio`, `8250` and `rfcomm` drivers with emulated devices behind them, by the C tests
  (356 checks, 64 over Bluetooth, and the smoke test over two joined boards) and by the
  public handlers on that engine (34 checks), which found and closed five faults: what went
  wrong in an open port's first 25 milliseconds was counted as old, a Bluetooth port
  opened again right after closing was lost, a stack that lists the ports when it is told
  that they changed could miss a board for good, when its list fell between the kernel naming
  the port and finishing it, a break fell among bytes that were written while it lasted, and
  froze a stack for good when the board took nothing, and seconds of text that a stack had
  thrown away still went out through an FTDI adapter, whose driver cannot take back what it
  has. What no test machine can show was read for in
  the code and is held by tests over made-up systems, each of which fails on the code before
  it: a Mac listing that gave a clone of an Arduino the maker and the number of the hub it is
  plugged into, and took a paired Bluetooth device for the Mac's own radio
  (`serialxt/tests/maclist_test.c`), a Windows one that gave such a clone the hub's number
  too, and an FTDI adapter and a Leonardo no name (`serialxt/tests/winlist_test.c`), settings
  that were not put back whole after a
  refusal on macOS and on Windows (`serialxt/tests/settings_test.c`), and what the stack and
  the port's thread could do to each other in one moment (`serialxt/tests/device_test.c`,
  whose made-up device makes that moment every time): output that was thrown away went out
  after all, old input turned up after a discard, a second timed break ended with the first,
  a line's older state was told after its newer one, and on Windows "sent" was told while a
  driver still held the bytes, a driver that failed every write and still answered was
  asked for ever, and one that kept a write whose bytes had been thrown away (Wine's does,
  about once in a thousand times) left the port unable to send. On GitHub's Windows, Mac (as ARM and as Intel programs) and ARM Linux
  machines all three engines of OXT-Beyond 0.2.7-rc.6 for that system, the server's, the
  IDE's and an app's, ran the self-test over the library built there, and the IDE's the demo
  and the guide's example (`serialxt/tests/run-on-engines.py`), and 0.2.10's engines for
  32-bit Linux and 32-bit Windows apps (that one under Wine, and an OXT-Beyond's on Windows
  11) ran the same over 32-bit builds. Its native lane repeats all of it bar what ran on
  Windows 11 and what ran on the engines of other IDEs. And in the OXT-Beyond 0.2.10 IDE on
  Linux, on a virtual display, by a
  script with the system's mouse and keyboard: a package of a locally built library
  installed, loaded, called and uninstalled, and the demo pasted and opened from
  `start-here`, played, clicked and typed into, which found and mended typing dead after a
  click in its port list (engine note 5.26). The package people download (`v2026.12.26.7`)
  went through all of that again in that IDE and, under Wine, in 0.2.10's for Windows; its
  self-test passed on the five engines of the suite's `published-selftests.yml` (183 checks
  and one for each port a machine has); OXT-Beyond's IDE on a real Windows, a Mac and ARM
  Linux made one call to it; and HyperXTalk's own engine for 64-bit Windows apps ran the
  self-test, the demo and the guide's example over its files under Wine (2026-12-26 and 27,
  runbook section 8). **No real serial device has been opened by it on any system**: verified
  statically there; needs an OXT pass with a board.
- Binaries: the six desktop platforms from the first release dispatch (run 52007595788
  from 4a9c847, 2026-12-26). Desktop only, by design (`serialxt/CLAUDE.md`).
- Publishing: `SethMorrowSoftware/serialxt` does not exist yet; the owner creates it empty
  and a publish-members dispatch adopts it (row 4).

| # | What | Needs | Runbook | Done when |
|---|---|---|---|---|
| 2 | The first pass with a REAL board, on Windows: the sketch `serialxt-board` on an Arduino, the board in the list with its maker and numbers, opened from Serial Bench at 9600, its readings drawn and its lamp switched, DTR restarting it, another speed, unplugged and plugged in while open, and refused while the Arduino IDE's monitor holds the port | S1 + an Arduino | - | each on the record with the board's name and its USB chip; the labels in `serialxt/README.md` narrowed to what ran |
| 3 | The same on Linux (the `dialout` group's refusal read too) and on a Mac (the `cu.` name), and a USB adapter with its TX and RX joined by a wire, at 921600 and at 250000 (`SERIALXT_TEST_ECHO=wire`, serialxt's `docs/building.md`) | S1 + the devices | - | each on the record |
| 4 | The repository `SethMorrowSoftware/serialxt` created empty, then adopted by a publish-members dispatch | the owner, then a dispatch | - | the repository holds the member with its `Suite-Commit:` trailers |
| 5 | PARTLY DONE 2026-12-26 and 27: the package is on the extensions site, and OXT-Beyond 0.2.10's IDE installed it on Windows, macOS and Linux (1.2 #29), and it was used there with mouse and keyboard, on Linux and, under Wine, in the one for Windows. OWED: the IDEs of HyperXTalk, LiveCode Community 9 and OpenXTalk | those IDEs | - | the package installs from the site in an IDE, in HyperXTalk and LiveCode Community 9 too |
| 6 | The web: the browser's Web Serial (Chromium only) behind the same handlers, in the web archive | coding + OXT-Beyond | - | Serial Bench opens a board from a web page |
| 7 | An in-engine harness folded into the suite paste (the simulated ports need no device), replacing its NO_HARNESS entry | coding | - | the board's serialxt row has a pill and a Run |
| 8 | PARTLY DONE 2026-12-27: the lane opens, sets, writes to and closes the one spare port a runner has, COM2 (run 52052921641: held back by flow control, thrown away, sent, a break, closed with bytes waiting; x64, Win32, and x64 under the address checker). OWED: bytes, lines and events ARRIVING through Windows' own driver. Nobody is at that port's far end, and its emulated chip did not keep the request for a loopback; a pair to talk through is under Wine alone. A virtual pair of COM ports on the runner, if a signed driver for one installs without a restart, or a USB adapter with TX and RX joined (#3) | CI, or an adapter | - | the smoke test's pair section, or `SERIALXT_TEST_ECHO=wire`, passes on Windows' own driver |
| 9 | DONE 2026-12-26: the simulated board dropped whole readings when its 2048 bytes of output were full (a `RATE` below about 35 ms at 9600 baud) where a real board waits for its line. It waits now, and so does the demo's recording | - | - | the sketch's test runs at `RATE 10` on both |

### 2.33 spellxt

- Joined 2026-12-26: spelling checked and suggested through Hunspell 1.7.6 (offered under
  the MPL 1.1, the GPL and the LGPL, and passed on with that choice open, because the MPL
  1.1 alone does not go together with the engines' GPL; eleven C++ files at the commit of
  its tag, compiled unchanged into the library) behind the `spx_*` C++ shim (ABI 1, every
  export behind `guard()`) and the `spell*` binding. A dictionary is two files a stack
  opens by path; none is in the library or the repository (the rule ocrxt's language data
  follows). The shim carries a catalog instead: 90 dictionaries of `wooorm/dictionaries` at
  pinned commits, each with its address, size, SHA-256 and license, so a stack downloads
  one, holds it to the catalog before a byte is written, and keeps its license beside it.
  Every one of them is read by Hunspell without a mistake, which was not so of the
  collection (row 12). Words, suggestions, stems; a person's own words; and a whole text
  checked into the places of its misspelled words as chars of the FIELD, the form the
  engine's `flaggedRanges` takes, whatever the text holds (the shim sums the lines it is
  sure of and asks the engine to count the others). Dictionaries in 8-bit encodings are
  asked in their own bytes through generated tables. Records, all 2026-12-26: the shim's
  smoke test over every export, 14,621 checks with the real English dictionary, and its
  random-input test (200 seeds, damaged dictionaries among them), both clean under
  ASan/UBSan with the leak check, and so were 81,020 damaged copies of 268 dictionaries
  opened and asked things in a run of their own; `tests/engine-selftest.lc` on OXT-Beyond's
  headless Linux server engine (9.7.1-OXT, x86_64) over a locally built library, 227
  checks, none failed, every range set as a real field's `flaggedRanges` and read back; the
  demo stack opened and driven on that engine by `tests/engine-demo.lc`, 159 checks, none
  failed, and its own download of English from the internet; the demo drawn, typed into and
  clicked with real keys and a pointer on that release's desktop engine on a virtual
  screen; all of that again on 0.2.10's two engines, with the same results; both releases'
  Windows server engines run under Wine over a MinGW build, the demo 76 of 76 with its own
  download, the self-test 226 of 227 (a folder named in three alphabets, which Hunspell
  opens only where MSVC built it, as the released libraries are), which found a fault of
  the self-test's own: `textEncode` knows "ISO-8859-1" on Linux alone; the demo typed into
  and clicked on 0.2.7-rc.6's Windows desktop engine there, with the results it had on
  Linux; the web archive built with Emscripten 6.0.12, its tests run by node (the same
  14,621). Its native lane builds and tests six desktop platforms and four Android ABIs on
  every change, and runs the self-test and the demo on the Linux, Windows and macOS server
  engines; its first run (51918250728) passed the tests on all six desktop platforms, on
  both halves of the Mac library, 12,702 checks each, and failed on Android 5.0 for x86_64
  on a fault of that Android's own `memchr`; the second (51925070005) passed on the
  emulator for both x86 ABIs (12,585 checks each: no real dictionary is put there), and its
  Windows machine ran the self-test (225) and the demo (75) on 0.2.7-rc.6's server engine
  over Visual C++'s build, none failed, and its Mac the self-test (225, none failed) on
  that release's macOS server engine, Apple silicon, before the lane stopped over its own
  reading of that engine's line ends, a CR alone (engine note 6.25). That led to a check: a
  `.dic` or an `.aff` whose lines end so, as `url "file:"` writes them on a Mac, is refused
  with the reason, where Hunspell read it as one line and said nothing. The third run
  (51932308128) passed whole, the self-test (227) and the demo (76) on the Windows and the
  Mac engine, and the self-test there as an Intel program too. 0.2.10's Linux IDE, on a
  virtual screen, installed a package of locally built libraries, loaded it again by itself
  after a restart, showed its pages in the Dictionary, and uninstalled it; in between, the
  demo, pasted into a stack, saved and opened there, downloaded English by its button,
  underlined, suggested and put in the word chosen, and still knew an added word when it
  was opened again. The package from the extensions site (`v2026.12.26.5`) was then installed
  in that IDE: the demo downloaded German by its button, underlined a mistake typed with real
  keys and put in the suggestion clicked, and after the IDE was quit and started again the
  library loaded by itself, the saved demo opened with German still chosen, and `start-here`
  opened it from its row. That package's self-test passed on 0.2.8's server engines for Linux,
  on x86_64 and ARM, for Windows, and for macOS, on Apple silicon and as an Intel program (run
  51978036417: 212 checks on each, the ones that want no real dictionary, none failed). An IDE
  on Windows or macOS has made one call to it and no more (2026-12-27, runbook section 8), and
  no person at a real screen, and no engine on Android or the web, has used it: verified
  statically; needs an OXT pass.
- Binaries: all six desktop platforms and the four Android ABIs, from release run
  51964033903 (2026-12-26, built from 74a8d34), and the web archive, placed by hand that day
  (three builds gave the same bytes). Over the committed ones both engine tests passed again
  that day, 227 and 159: on 0.2.7-rc.6's and 0.2.10's Linux engines, on 0.2.10's 32-bit
  Linux app engine, on 0.2.7-rc.6's Windows engines under Wine, and on a Windows 11 PC on the
  app engines of OXT-Beyond 0.2.9 and LiveCode Community 9.6.3 (64-bit and 32-bit) and of
  OpenXTalk Lite 1.15 (9.7.1-OXT, 64-bit).
- The two engine tests run in the engine that apps and IDEs run on as well as in the
  server's (`spellxt/tools/run-app-engine-tests.py`, the native lane on Linux, Windows and
  macOS). LiveCode Community's and OpenXTalk's throw a caught conversion error once more at
  the next call (engine note 6.26), which ended the self-test there at 151 checks until it
  took the second one; the other members' tests have the same end (section 1.2, row 37).
- Publishing: `SethMorrowSoftware/spellxt` does not exist yet; the owner creates it empty
  and a publish-members dispatch adopts it (row 3).
- Found on the way, in the engine: a `flaggedRanges` range that runs backwards ends it
  (engine note 5.23), `specialFolderPath("support")` is empty on Linux (5.24), and a
  script's `select` takes only where `traversalOn` is true (5.25). And in Android 5.0 on
  x86_64, a `memchr` that finds no char past ASCII, which the library works around
  (`docs/ANDROID.md`, the table of what differs per member).

| # | What | Needs | Runbook | Done when |
|---|---|---|---|---|
| 2 | The IDE pass with the package from the site: install it, `spellLibraryVersion()`, the demo pasted and opened, English downloaded by its button, a paragraph typed with the underlines following the keys, a suggestion taken, a word added and still known after a restart, a second language, by a person on Windows, Linux and a Mac (done in 0.2.10's Linux IDE on 2026-12-26, on a virtual screen, with keys and clicks sent by a script) | S1 | - | each answers as `spellxt/docs/getting-started.md` says, and the labels in `spellxt/README.md` narrowed to what ran |
| 3 | The repository `SethMorrowSoftware/spellxt` created empty, then adopted by a publish-members dispatch | the owner, then a dispatch | - | the repository holds the member with its `Suite-Commit:` trailers |
| 4 | Its package from the extensions site installed in HyperXTalk's IDE and LiveCode Community 9's (it is there since 2026-12-26, and OXT-Beyond 0.2.10's IDE installed it that day) | those IDEs | - | `spellLibraryVersion()` answers in each, and the demo marks a mistake |
| 5 | An in-engine harness folded into the suite paste, replacing its NO_HARNESS entry (a dictionary is a file: the harness writes a small one of its own, as the native tests do) | coding | - | the board's spellxt row has a pill and a Run |
| 6 | The web archive (`wasm32-emscripten/spellxt.a`) linked into OXT-Beyond's web engine, and a way for a web stack to put a dictionary's two files into the engine's own file system | OXT-Beyond | - | `spellLibraryVersion()` answers in the web IDE and a field is checked there |
| 9 | The engine ends on a `flaggedRanges` range that runs backwards (engine note 5.23): OXT-Beyond's pull request 829, merged 2026-12-26 after 0.2.10, flags nothing for one | OXT-Beyond's next release | - | a release whose engine takes `5,2` without ending, and the note says which |
| 10 | A field with thousands of underlines: the check of 96,000 words took 17 to 22 ms, and the engine took about two seconds to take 12,000 ranges as `flaggedRanges` (`spellxt/docs/getting-started.md` section 3; the server engine, Linux, 2026-12-26). The demo flags the whole field | coding, or OXT-Beyond | - | the demo flags what is in view, or the engine takes many ranges in a time that grows with their number |
| 12 | Armenian (`hy`) is not in the catalog and South African English is an older version, because the collection's `.aff` files have a mistake at which Hunspell stops, and it then refuses most words with an ending (measured on the Universal Declaration of Human Rights: 517 of 1,560 Armenian words marked as published, 52 with the one number corrected). `tools/build-dictionary-catalog.py` refuses such a file, so a new version is seen when `COMMIT` moves | upstream (the collection, or where it takes the two from) | - | a commit where both are read whole, and `OLDER` empty and `hy` out of `LEFT_OUT` (Kinyarwanda, `rw`, is out for another reason: it is a beginning of 62 verbs) |


## 3. The apps

### 3.1 riptide

- Library 0.14.0 (2026-09-26: the anon persona index capped at 2, two handles ordered
  byte by byte in `rsRoomId` and `rsDmSessionKeys`, and the demo's draft change detection
  compared as text, which closed coding #10-#12; riptide/CLAUDE.md's identity decisions
  and trap 16; verified statically; needs an OXT pass, the demo's half verified
  statically + headless). Its review (2026-09-27) moved three more compares of the same
  class off the number path: the UTF-8 round trip (`rsBytesAreUtf8` and the demo's
  `raProfileLine`), which refused every text reading nan and so the receiving end of the
  nan draft #12 sends, and the demo's outbound inbox match in `raHandleRp1` (trap 16;
  the same labels). Library 0.13.0 (2026-09-25: wire seqs ordered exactly by
  `rsSeqCompare` and bounded on their high half by `rsIsWireInt`, in the library and
  the demo's LAN checks; the
  hex handle, key and content-address compares check 23 and its review found, moved
  to text at integration, `57ce37d`; verified statically; needs an OXT pass). The
  library's half RAN on Linux and on Windows on 2026-09-26 (the batch paste, 512/0/2): the harness's
  17 `rsSeqCompare` lines and the 2^53 watermark lines green, and the moved compares
  in `rsIngestHead`, `rsIngestPost`, `rsIngestBlob` and `rsIngestBridge` on every
  ingest line, on ordinary hex (no line feeds them a number-like pair). The demo's
  LAN checks, which the paste does not carry, stay verified statically; needs an OXT
  pass. 107 `rs*` handlers, coverage 107/107 as the gate printed it on 2026-09-26. The
  five-card demo embeds
  nostrxt (core and relay), riptide, onionxt and onion-httpd; `check-demo-boot` boots it
  headlessly over two capability profiles (it prints its own count).
- Records: phases 1-2 two machines 2026-08-13, phases 3-4 2026-08-15; mid-download
  playback measured NEGATIVE 2026-08-27 and fixed that day (`raMediaFrontReady`);
  phases 6-7 compute engine-green to 2026-08-24 (391/0), the whole harness 489/0/2
  in the suite paste on Windows (2026-09-24 and 09-25) and Linux (2026-09-25; by
  the maintainer's account a second Run all in one launch, TorrentXT installed,
  whose green session sections closed engine #10), and 512/0/2 at 0.13.0's harness
  on Linux (2026-09-26, again a second Run all in one launch by that account; its
  fourth probe line's first reading, engine note 2.11; a second report that day,
  its launch's on-open Run all by the maintainer's account, read the same, the
  probe line included), and 512/0/2 on Windows the same evening, twice in one
  launch (the on-open Run all and a second, by the maintainer's account: the
  session sections green on the second there too; the fourth probe line
  identical to Linux's); phase 8's v11 boot 9/1 on
  2026-08-29 (the FAIL was the self-check's own defect, since fixed).
- The social UI and layer (ra-ui-social-12, 2026-10-21): a welcome card and a sidebar in
  the IDE's look; a follow list, a multi-author timeline synced from the DHT, a sealed
  per-identity post cache (`RIPTSOCIAL1`), replies as a first-line text convention,
  profiles, a 30-minute keep-alive (coding #4) and one conversation per person. No wire
  or library change. On OXT-Beyond on Windows the same day (riptide/CLAUDE.md's ledger):
  the boot self-check 12/0/0, every card looked at, a version-bump rebuild, the cache
  across lock and unlock, and a second identity in the same process finding the first's
  post on the DHT; the two-machine social leg is engine #10.
- Phase 5 has never run on two machines. The 2026-09-09 prefix-free LAN tags supersede
  the engine-green admission bytes; the harness sections added after 2026-08-24 have
  run in the suite paste since 2026-09-24 (above), while the demo's changes since its
  2026-08-29 boot are static only.

**Coding.**

| # | Work | Why | Size | Blocked by |
|---|---|---|---|---|
| 1 | **A bridge reader in the app:** `rsRequestBridge`, `rsIngestBridge` and `rsNostrBridgeFromEvent` have no app caller. Persist its `pMinSeq` watermark in RIPTAPP1 as `sHeadSeen` is | Phase 8's done-criterion needs the bridge resolved in BOTH directions; the runbook's phase-8 step 6 is blocked until it exists | M | owner (scope) |
| 2 | **Decide RSL1's magic** after the 2026-09-09 tag change: rule 3 says a framing change mints a new magic, and the preimage changed without one, so pre- and post-2026-09-09 devices silently fail admission with each other | Protocol hygiene; it dictates the phase-6 setup | S | owner |
| 4 | Own-head refresh while online: the demo re-puts its BEP44 head only on post, BEP44 items expire, and D-06 rules out follower republish, so the author's own re-put is the only retention. BUILT 2026-10-21 with the social layer (`raRepublish`: every 30 minutes while unlocked, the head with the same seq and bytes, the newest 12 own posts, the prekey and the name blob); the cadence (`kRepublishMs`, `kRepublishPosts`) is still the owner's to confirm, and the firing has not run on an engine | Feeds go dark | S | owner (cadence) |
| 6 | Scope calls: the pairwise room (`rsRoomId`, spec 5.2) is library-only, so wire it or record that for good; an anon file transfer over the onion (`rsBtxo*`, spec 8.3) has no app caller (M to build); followers-only sealed media (spec 4.4) is deferred and would need its own spec and record format (L) | Library surface the app does not use | S-L | owner (scope) |
| 8 | One app-state file per machine, not per identity: `raAppSave` seals the current identity's state over the one `RIPTAPP1` file (`riptide/examples/riptide-social.livecodescript`, the app-state path near 17312), and recovering your own head marks the state dirty, so unlocking a SECOND identity with a published head can overwrite the first identity's follows and watermarks. Key the file by identity, or refuse to save over another identity's file. Found statically 2026-09-24; the two-machine runbook's phase 8 step 8 now asks the tester to watch for it | Silent loss of a user's follow list | S-M | owner (file layout) |
| 13 | **How far to widen the persona index cap.** 0.14.0 refuses an anon persona index of 2 or more (`kRsAnonIndexLimit`, protocol section 2), the smallest cap the tree uses: one persona ships (index 0), and the harness and golden test derive persona 1 to show two differ. The row it closed (#10) proposed 100, the widest that keeps subkeys 100+n and 200+n apart. Widening is compatible (no persona anyone holds is stranded; narrowing later would strand them) and edits the bound in protocol section 2, the oracle's `ANON_INDEX_LIMIT`, the constant and the refusal vectors. Decide how many personas the protocol allows | The bound is normative (protocol section 2), so its width is a spec call; the cap was picked, not decided, 2026-09-26 | S | owner |

**Engine.**

| # | Run | Where | Row | Green (in brief) |
|---|---|---|---|---|
| 1 | Re-paste `riptide-social`, then the Nostr card offline | S1 item 3 | 35 | the boot self-check reads 10 passed / 0 failed; an npub shows; Post says "not sent" with no relay; RIPTAPP1 round-trips |
| 3 | Phase 7, the serving half | S2 item 5 | 19 | the onion page in Tor Browser; `/prekey` 264 hex, proven; `/dm` answers `accepted`, and `refused` when mangled |
| 4 | Phase 5, the call and the typing lane, across two networks. In the same slot, two 2026-08-17 changes that have never run: the D15 DM clean close (with a DM conversation open both ways, press Lock on A) and the B3 tick tiers (the pump at about 33 ms while a dc call or enet mesh is live, about 250 ms otherwise, spec 10.1: judge the call and the typing indicator for feel) | S3 item 2 | 16 | `CALL CONNECTED` on both sides with a `typ srflx` `via` line; typing appears and clears; B prints "-- <A's short handle> closed the conversation --", stops showing the channel as open, and renders no stray chat line (the close rides a filler body that is never rendered) |
| 5 | Phase 6, steps 1-11 (a third device or instance; every device on a post-2026-09-09 build). With a call and the mesh up together, watch CPU on the slower machine for the B3 tiers: the painters stay gated to 4 Hz, so a busy CPU with a smooth window points at the transport tier | S3 item 3 | 17, 41 | mutual ADMITTED; drafts converge both ways; presence; the media handoff; the stranger refused; the CPU observation recorded |
| 6 | Phase 7, the finishing half | S4 item 4 | 19 | `accepted` with the PROVEN sender; zero `bt*` calls in a trace |
| 7 | Phase 8 live, steps 0-9 (needs nostrxt's receive leg and coding #1) | NET | 41 | the npub resolves in a web client; `publish -> true`; a verified follow timeline; both bridge halves; the guard refuses `nostr` for anon |
| 8 | The phase-3 faststart re-run | S3 item 7 | 41 | playback starts while visibly below 100% |
| 9 | *(optional, low priority)* Diagnose the first phase-8 card's `Chunk: no target found` at `openStack` (2026-08-29), re-introducing the suspects one at a time: `repeat for each key` over the unset `sAppRelays` / `sNxRelayHandle`, and `nxrInit the long id of me` in `openStack` | S1 | - | the cause named (the re-landed `openStack` is byte-identical to the engine-proven body, so nothing waits on it) |
| 10 | The social layer on two machines: riptide `docs/two-machine-runbook.md`, "The social layer, two machines" (follow, timeline, reply, rename, the cache across a restart, the keep-alive after two idle hours, a conversation with unread counts) | two machines | - | each step's "Done when" in the runbook |

### 3.2 nocloud

- One stack, `nocloud/src/nocloudquickshare.livecodescript`: links (WebRTC, met at
  `nocloud/web/share.php`), codes, Tor and a web server; saved for the web it is also the
  page a link opens. It has carried onionxt embedded since 2026-08-24.
- **Version 2.0 ran on an engine on 2026-12-24** (OXT-Beyond 0.2.9 on Linux, and its web
  runtime in Chromium; `nocloud/CLAUDE.md` section 4 is the record). It closed #7 (the web
  link's lost subfolder slash) and #8 (the Tor path's unanchored target, the editor's
  backslash dot path), each fixed, pinned in the execution gate and seen on that engine bar
  #8's Tor half, and #3: the engine has no cheap single-file date, so the ETag stands (D-10).
- Decisions: D-09 keeps the Tor path close-per-response; D-02 defers the endpoint menu.
- Routes are case-exact since 2026-09-25 (gotcha 22) and the LAN editor's session token is
  compared as text; both seen on that engine over the web page, not over Tor.

**Coding.**

| # | Work | Why | Size | Blocked by |
|---|---|---|---|---|
| 4 | *(optional)* A headless boot gate on riptide's `check-demo-boot.py` pattern | Would exercise the TorrentXT-absent guard and the 25-control boot record without an engine; coinxt, riptide and holde-em have one | M | none |
| 5 | The HTTP-host endpoint menu, listed below | Recorded roadmap; the deep-dive carries the questions that order it, not the menu itself | L | D-02 (deferred until the first external user report) |

The deferred menu (D-02; the five questions at the end of
`nocloud/docs/http-server-deep-dive.md` section 4 decide the order):
- Phase 0 and 3 residue: `GET /_qs/health`; aggregate-only `encrypted` / `uptime`
  fields in `/_qs/info`; generated-body streaming (`qsHttpReplyStream`) through the
  bounded pump, the prerequisite for zip, hashes and SSE; `:param` built-in routes.
- Phase 4: `/_qs/manifest` (app-relative, honouring `qsHasDotSegment`), `/_qs/hashes`
  and `/_qs/integrity/:path` (sha256, incremental, cached), `/_qs/search` (names only,
  capped), `sitemap.xml` / `robots.txt`, `feed.json` / `rss.xml`, with golden pins.
- Phase 5 residue: rename and mkdir verbs; a LAN-and-password-only, 404-concealed
  `GET /_edit/api/shares`; SSE live-reload of an open editor.
- Other ideas, each with its constraint: `/_qs/stats` (counts only), `/_qs/qr`,
  `/_qs/zip` (stream zip64 or skip), a RAM-only LAN paste bin, a real `POST /api/order`
  (no PII kept), `security.txt` through a route, a SodiumXT-gated fail-closed
  `POST /_qs/verify-passphrase`; and polish: optional listing suppression, `.gz`
  sidecars via a golden-pinned `qsPickEncoding`, a 431 header limit, an opt-in
  redacted access log, CORS for read-only `/_qs/*` routes only.

**Engine.**

| # | Run | Where | Row | Green (in brief) |
|---|---|---|---|---|
| 1 | **The web-page half on Windows and macOS:** paste and reopen, then checklist sections 0-6a over `/<token>/` from a LAN browser plus `curl -i` (Linux: seen 2026-12-24) | S1 item S (60-75 min) | 22 | the boot record reads all 25 controls PASS; each checklist line's expectation |
| 2 | **The Tor half:** sections 1, 1a and 4 over the `.onion`; also settles the app's Tor VERIFYs (`serviceReady` `pInfo`, `oxStreamState`) and the 2026-08-24 socket-split branches | S2 item 7 | 22 | `both_ends_hidden:true`; HEAD gives 0 body bytes; concurrent shares see only their own routes; `/_edit` 404s |
| 3 | Sections 7-8: the webapp's admin panel, a reload on a deep page, Music and Theater by hand; a standalone's Cmd-Q | S1 + a standalone build | 46 | each line's expectation |
| 4 | The source's VERIFY markers ride 1-3: the window-manager property, the dashed drop outline, `seek to N in file`, `accept connections ... with message`, `write ... to socket ... with message`, the LAN-IP guess per platform, the libURL TLS public-IP probe | S1, S2 | 22 | each marker settled or re-dated |
| 5 | **Links between two real networks** (checklist section 9) through the page on its real web site, and the web version (section 10) in Firefox, Safari and on a real phone | two computers, a phone, the site | none | each line's expectation |

### 3.3 holde-em

- **v0.25.6, harness 48** (unreleased; table protocol `kHeEnvV` 2), carrying onionxt.
  Built: the Phase 1 hotseat; 2d, 2e, 2f; the Phase 3 oracle; 4a-4e Level 2 compute
  with void-and-audit; Phase 5 DLEQ; 4f's batch mask step. Coverage: the gate's
  advisory holde-em row (floor armed) prints the game handlers no test names; the
  third leaf tranche, section 24, named 14 more on 2026-09-24, and v0.25.6's pins
  named more.
- **v0.25.6 (2026-09-25 and 09-26): its pins engine-run on one machine 2026-09-26
  (below); across machines verified statically; needs an OXT pass:**
  turn-bound acts, sit-out marks and one sender predicate (`heWireSenderOk`, live and
  in History), which closed #13-#15; its fix pass: table protocol 2, so a table
  mixing it with an older holde-em is refused by name at the invite's `p2:` tag, the
  handshake and onion hello, the relay and the ingest (every machine at a table must
  run the same holde-em), History replaying row 16's rules (the board's street order,
  the settle the table applied, a timeout's prescription and bank checks, a timeout
  only for a dealt seat), one dealLevel per hand and one key per seat; that pass's
  review (the relay spends a sequence number only on what the ingest accepts; a cfg
  the host re-signs mid-game); and its round 2 with its review: the open-hand seat
  rule (`heSeatAssignOk`, which closed the dealer seat re-sat mid-hand) and History
  seating a late joiner. The v48 total was recorded on 2026-09-26 (engine #1):
  the harness pins RAN green on Linux (the batch paste, 929/0/5 at v0.25.6 /
  harness 48; every new line PASS, among them table protocol 2's admission and
  naming, turn-bound acts, sit marks, the sender predicate, `dealLevel`, the
  open-hand seat rule and History's late joiner), and then on Windows the same
  evening (929/0/5 in both Run alls of one launch; runbook section 8). They are
  single-machine loopback lines: on a live wire between machines v0.25.6 is
  still verified statically; needs an OXT pass (engine #4).
- Folded records to **929/0/5 (2026-09-26, v0.25.6, harness 48, Linux, then Windows;
  above)**, and
  **751/0/5 (2026-09-25, v0.25.5, harness 47, Linux, then Windows the same day)**:
  the harness pins of v0.25.4's `heHexEq` and near-integer fixes and of v0.25.5's
  canonical wire indices (`heCanonIdx`), walked counts, hand-bound wires and audit
  guards ran green, their first recorded engine runs; on a live wire
  between machines they are verified statically; needs an OXT pass (engine #4). 721/0/5 on
  2026-09-24 (v0.25.3, harness 45, Windows); 667/0 on 2026-08-27 (v0.25.2, harness 43). Played by a person:
  three hotseat hands (2026-08-17), and a first two-machine 2d contact (2026-08-27)
  where the hand dealt under the lobby overlay (v0.25.3 fixes it, statically).

**Coding.**

| # | Work | Why | Size | Blocked by |
|---|---|---|---|---|
| 1 | **Wire Level 2 into played hands.** The dealLevel gate refuses anything but 0 and 1 (`holde-em/src/holdem.livecodescript` ("unsupported deal level")). Needed: `shuffleStep` / `unmaskStep` on the wire, a `level=2` / `dleq=1` table config, the orchestration, a netsim section | The 4d machine it drives is pure and engine-green, but nothing plays on Level 2; it blocks 4f and the Phase 4 exit | L | none |
| 2 | DONE 2026-12-23 (v0.26.0): the Phase 1d / spec 11 movement (deals, turns, bets, the pot, the dealer button), drawn by the stack itself and not by the Box2Dxt Kit | - | - | - |
| 3 | **More leaf tranches over the untested handlers** (the coverage gate's no-test list). Section 24 (2026-09-24) named 14 consensus leaves (`heNetEngineFold`, `heNetTimeoutRearm`, `heNetTurnClockStart`, the `heBet*` leaves, `heL2ChainOrder`, `heL2VoidMark` and two `heL2*` point refusals). Still owed first: `heHandSettle`, which a harness cannot call as it stands because it sends `heNextHandTick`, which deals a hand (a seam, or a test of its pieces), and the rest of the `heL2*` point helpers | Consensus code no test names | M | none |
| 5 | BEP44 profiles and play-money standings (spec 3/5/8.3): the `btDht*` BEP44 calls have 0 call sites | Build it or strike it from the spec | M | owner |
| 6 | Seven to nine seats (a spec 1 goal; the build is 2-6) | Build it or strike it | M | owner |
| 7 | The optional direct-TCP upgrade lane (pairwise `btMapPort` plus engine sockets, for sub-100 ms actions; 0 call sites) | Build it or strike it | M | owner |
| 9 | `holde-em/assets/sounds/NOTICE.md`'s cardShuffle row reads as if the sound were wired "in the deal-animation increment"; the source leaves it unwired. A one-word fix in a frozen NOTICE file | Accuracy of a shipped notice | S | owner (explicit OK) |
| 10 | **Table admission list and `cfg` co-signing** (spec 5, 6, 7.3, 9): an admitted-pubkey list (or an explicit open flag) in the host `cfg`, void/forfeit rules in `cfg`, and per-player co-signing of `cfg` before hand 1. Today every table is effectively open (any key whose token verifies is admitted: `heAdmitTokenVerify`) and `cfg` is host-authored only (`heLobbyCfgBody`; `heHostRelay` refuses a `cfg` from any other key). A consensus change: the protocol-kat pins move, `kHeHarnessV` bumps, and so does the table protocol (`kHeEnvV`) | Specified, not built; a player cannot bound who sits at the table or bind the host to the rules | M | none |
| 17 | **A host can deal a seat that no key holds**, one no sit ever filled included: `handStart` checks only the seat list's format. Such a hand can never settle (no key may reveal that seat's position), a stall the host could cause anyway; the open-hand seat rule's refusal of a dealt but keyless seat exists only for this case. Refusing a `handStart` that deals a keyless seat would close it at the source | A further consensus narrowing, left for the owner by the fix pass's round 2 and its review (2026-09-26) | S | owner |

Deferred by the owner on 2026-08-16: spectators. Picking them up needs a wire and UI
decision (a role a joiner can choose, or a sit-request the host answers).

**Engine.**

| # | Run | Where | Row | Green (in brief) |
|---|---|---|---|---|
| 3 | 2f bring-up | S2 item 6 | 20 | the Tor pill's states; the invite `p3:<64hex>@<56base32>.onion` (the table-protocol tag since v0.25.6; 3 since v0.27.0); the derived address equals `oxServiceAddress` |
| 4 | 2d re-run and the Phase 2 exit: a 6-seat table over rp1 across at least 3 machines on real home networks (extra instances fill seats); a mid-hand disconnect that reconnects and resumes; tampered and replayed envelopes provably dropped; receipts matching on every seat. Every machine runs the same holde-em (table protocol 3 since v0.27.0); optionally one on an older build, refused by name (record the v0.25.6 side's words) | S3 item 4 (3+ seats) | 18 | as named |
| 5 | 2e liveness on wall clocks between machines, plus an attempt at the recorded KNOWN EDGE. v0.27.0 rebuilt it (a shown clock, a deal clock, `void`, `away`, a short `settle`, a 5 s keepalive, `kHeSeatLiveSecs` 20 s for 600), and it ran among three copies on one machine on 2026-12-23. Still owed: a real network dropped and restored for under 20 s, for a minute, and for longer than the host-loss 60 s; at each of a player's turn, the deal, and the end of a hand | S3 item 5 | 28 | per row |
| 6 | 2f exit: a multi-hand onion session, a real host-stream loss, redial and a trimmed resync | S4 item 5 | 20 | per row |
| 7 | Phase 3 exit: two players and a non-playing onion oracle; kill the oracle mid-hand, then void and resume | 3M + tor | 42 | the oracle never holds a seat; the void resumes per spec 9 |
| 8 | 4f and the Phase 4 exit (after coding #1): the batched mask step (4 FFI crossings) does not visibly hitch the table and the pre-ABI-9 fallback's ~312 crossings stay acceptable; then full Level 2 sessions at 6-max across real machines, about 6 s per street over rp1 | S3 | - | user-verified |
| 9 | Phase 5: a hostile review of the deal implementation by a non-author, and a soak; spec 13's value-readiness checklist honestly assessable. Name who does it | PERSON | - | review findings closed |
| 10 | v0.26.0's table (it replaced the flat and the Kit-sprite tables) on Windows and on macOS: play the computer, a pass-and-play hand, and an online table; the sounds by ear. It ran on Linux on 2026-12-23 under a virtual display, driven by Claude (`holde-em/CLAUDE.md`'s ledger) | S1 + PERSON | - | the table, the cards and their movement look right (the maintainer's eye); `heRunSelftest` green |
| 11 | v0.28.0's web version on a real web host (`table.php` opened there says everything works), in Safari on an iPhone, in Firefox and in Chrome on a phone; a table between two home networks, once connected directly and once where only the server's way is open (a phone on mobile data often is); a desktop copy at the same table. It ran in Chromium on one machine, 2026-12-24 (`holde-em/CLAUDE.md`'s ledger) | PERSON | - | whole hands; a page reloaded in the middle of one is back in its seat; the host's page put in the background does not stop the table |

---

## 4. Recommended order

Advisory, like the recommendations in OPEN-DECISIONS: a route, not a decision.

1. **Headless first.** The 2026-09-24 pass closed the short list that stood here
   (box2dxt v32, nostrxt's floor and pins, onionxt's exemptions and launch checks,
   torrentxt's boundary tests and HEAD port, the enetxt and datachannelxt smoke
   blocks, riptide's LAN keys, the stale-text rows), and the 2026-09-25/26 batch the
   next one (suite-wide #14-#19, holde-em #13-#15, riptide #9, coinxt #8, nocloud #6,
   torrentxt #18, enetxt #3; suite-wide #22's probe line landed 2026-09-26, and
   Linux and Windows read it the same day, identically). Left with no blocker,
   the short ones first: the DataChannel windows that call `dcCleanup` with no
   hold of their own (datachannelxt #10); the number-path compares
   check 23 cannot read (suite-wide #21's literal rule, and
   #26's free-text sweep);
   coinxt #13 (the wallet's own typed and
   saved integers; #9-#11 closed 2026-09-26) and #3 (the Core residue);
   suite-wide #27 (the interpreter at 2^53 + 1); nocloud's optional #4 boot gate;
   torrentxt #22 (the
   Windows short-name alias past both copies' dotfile guard, which a Windows run
   confirms); holde-em #3
   (more leaf tranches), #10 (the admission list, a table-protocol bump) and the
   L-sized #1 (Level 2 in played hands); box2dxt #4 (platformer polish); and the
   optional rows. Regenerate the paste, the preflight and the demo embeds once,
   at the end of any batch.
2. **Release-lane decisions, then one dispatch:** the Windows pins and the glibc floor
   decided, torrentxt ABI 12 landed in the same change,
   `release-binaries.yml` dispatched once, so the engine session proves one coherent set. Proving today's
   binaries first and dispatching after is equally honest; mixing the two wastes a pass.
3. **The engine sessions, in the runbook's order:** the paste's headless `--full`
   run first, on a dev machine (runbook 3.2, minutes), then S1 (Windows, then Linux with
   glibc 2.38 or newer; about 3-4 hours), then S2-S5 as resources allow, and the NET,
   2NET and 3M legs on their own. Record totals rather than matching them. S1 item 1
   now includes the half of the suite board's first run (runbook row 48, D-23)
   that a text report cannot show; the 2026-09-24 and 2026-09-25 runs settled
   engine note 2.3's itemDelimiter half for Windows and Linux (box2dxt v32), and S1
   still settles 6.14 (whether `open file ... for binary write` truncates; a
   four-line probe). Every S1 should record the bitness, the distribution and
   the package, as the 2026-09-25 account did, and what it did not: the OXT
   version (the account says only "the latest") and `put sxVersion()`, both of
   which the preflight prints (the 2026-09-26 Linux preflight's did: OXT
   9.7.0-dp-1, libsodium 1.0.20; the Windows one's that evening: OXT 9.6.3,
   libsodium 1.0.22; runbook section 8). The
   2026-09-25/26 batch's paste ran on Linux and then on Windows on 2026-09-26
   (2876/0/10; 2857/2/10 twice in one launch, the loopbacks stalled; its totals
   are the runbook's last records), each machine's preflight and riptide's
   fourth probe line (#22) read on both. On 2026-11-14 Windows ran the paste
   at d859d3d twice in one launch on OXT-Beyond 0.2.8-dp.1 (2983/0/8, both
   loopbacks completing, the pump's timing notes back; suite engine #9,
   closed). The next session: paste into a stack an earlier paste
   built under the old `suite-board-1` stamp and watch the board rebuild once
   (the 2026-09-26 stacks the maintainer described were fresh, the 5:11 PM
   one not stated, so no record shows the rebuild); keep the DataChannel
   stacks closed (datachannelxt #8), and with `enet-selftest` open beside a
   paste run that holds ENet, close it or press its Re-run and watch the
   paste's loopback survive (its holds are counted since 2026-09-26; runbook
   row 48).
4. **What only a person can close:** D-04's wording and the owner calls; the box2dxt
   scenery and feel pass; holde-em's Phase 5 review and soak; the Model C Phase 4 exit
   on each OS.
