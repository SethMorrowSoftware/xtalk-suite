# The OXT engine pass runbook

**Scope: the whole suite. Audience: the person sitting at a real OpenXTalk engine.**
This file holds OPEN engine work only. A closed leg is one line in section 8; its
full record lives in the member's `CLAUDE.md` evidence ledger. Open work that is
not an engine leg is in [WORK-PLAN.md](WORK-PLAN.md).

> **Read [OXT-ENGINE-NOTES.md](OXT-ENGINE-NOTES.md) first, and add to it after.**
> It lists what the engine does that no gate predicted, with verbatim symptoms.

Everything labelled "verified statically; needs an OXT pass" waits on a session
like this. OXT has no headless way to compile or run `.lcb` / `.livecodescript`,
so CI proves the native shims and the pure-compute vectors but never that a
binding **loads**, that a foreign declaration **marshals**, or that a handler
**returns what the docs say**.

**The evidence rule.** A result flips a label only on a dated, recorded run (4.1:
the full result text plus OXT version, OS/arch, date and loaded extensions). A leg
that only partly ran records exactly the part that ran. Every session ends with
4.1's copy-back, then ONE label pass covering exactly what ran ("After the pass").

---

## The session plan

The open backlog is partitioned by the resources each leg needs, so whoever gets
engine time runs the session that matches what they have. Each table's `#` is a
stable citation key (code and docs cite "S1 row P", "S1 item 4", "S2 item 2", "S4
item 3"); rows are in run order. Each leg's green criterion and the labels it
flips are in its section-1.2 row.

| Session | Resources |
|---|---|
| S1 | one machine, no daemon |
| S2 | one machine plus tor: a system tor with the 2.3 torrc; Tor Browser for reach checks; a tor BINARY on disk for Mode B; curl |
| S3 | two machines on one LAN (not guest wifi, which isolates devices), UDP allowed; a second network (a phone hotspot) for the srflx done-criteria |
| S4 | two machines plus tor on both; packet capture on both ends; Tor Browser on the follower |
| S5 | a Mac, or a Windows box (32-bit engines too, where they exist) |
| NET / 2NET / 3M / PERSON | internet only (a public relay, testnet coins, a real swarm) / two machines on different networks / three machines / a human judgement |

On a day with more than one resource, run S1 first: it is the cheapest signal.
Trap 5.1.1 (quit and relaunch OXT before every torrent-bearing paste) governs
every session.

### S1 - one machine, no daemon (estimate 3-4 h for all of it)

A Windows engine, then a Linux one (x64 or x86); **the Linux machine needs glibc
2.38 or newer** to load all six native members (2.1). All six packaged extensions
installed from the current tree (section 2). The 2026-09-12 binaries (release
run 34657390798 from `0f17ab5`, committed as `421bab3`) first met an engine on
2026-09-24, on Windows (the suite paste, section 8), and their `x86_64-linux`
builds (sodiumxt's and box2dxt's still release run 12's) on 2026-09-25, the
same paste green on 64-bit Kubuntu 24.04 with "the latest builds" by the
maintainer's account (section 8), and again on 2026-09-26 on that machine,
the batch paste, by the same account; the Windows machine ran the batch paste
that evening too, twice in one launch (section 8). Both machines run a 64-bit
OXT, by the maintainer's account (answered 2026-09-26), so every Windows run
from 2026-09-24 to 2026-09-26 loaded the `x86_64-win32` DLLs (the 2026-09-26
preflight printed `processor: x86_64`). Still no record: the 32-bit rows
(`x86-win32` and `x86-linux`, each on a 32-bit OXT) and any Mac. Item 0,
the preflight, ran on Linux on 2026-09-26, presumably on that machine (not
stated): six LOADED at the current ABIs, on OXT `9.7.0-dp-1`; and on Windows
that evening, on the 2026-09-24 machine by the maintainer's account: six
LOADED at the same ABIs, on OXT `9.6.3`, with `libsodium 1.0.22` (section 8).
Record which DLL/`.so` row loaded,
the bitness and where the package came from; a regression is a finding about
those builds, not about the script.

| # | Run | Expect / record | ~min |
|---|---|---|---|
| 0 | `tests/preflight.livecodescript` (3.2) | six LOADED; Box2Dxt found 4; copy the whole report back, its engine block and details lines included (Linux and Windows ran it green on 2026-09-26) | 5 |
| 1 | `tests/suite-selftest.livecodescript`, then its board (3.1) | RECORD every member total (below; the summary prints them per row), do not match it; wait for `summary` (4.1.1); copy riptide's `numeric compare probe 4` line back VERBATIM (below; Linux and Windows each read it twice on 2026-09-26, identically). Then row 48's open half in the same launch: three rows' Run, each filter (a second Run all ran on Linux on 2026-09-25 and 2026-09-26, and on Windows on 2026-09-26) | 45 |
| P | engine-notes probes, message box | row P | 5 |
| Q | coinxt ABI 7 + silent-payment receive | row Q (its wallet half needs NET) | 20 |
| 3 | `riptide-social`, then `torrent-quickshare` and `torrent-dht-channels`, one fresh launch each | rows 35, 37 | 20 |
| 2 | `holde-em/src/holdem.livecodescript` standalone, then `heRunSelftest` in the message box | ends `==== N pass, 0 fail, M skip ====` and `RESULT: green`; row 14 (closed 2026-09-26, section 8) | 15 |
| 4 | holde-em hotseat in item 2's launch: 2-3 hands, blinds to showdown, a side pot if you can | hands complete, no error dialog; the header names `kHeVersion` **0.27.0**, harness **51**. Stretch: row 42's 6-seat exit | 15 |
| 5 | the remaining demo re-opens, one fresh launch each | rows 37, 38 | 60 |
| 6 | standalone `datachannel-selftest` (`enet-selftest`'s ran green on Windows on 2026-09-26: 4.3, section 8) | green, no `RUN NOT FINISHED` trailer (4.2) | 10 |
| S | `nocloud/src/nocloudquickshare.livecodescript`, then its checklist's web-page half (Linux ran it 2026-12-24) | row 22; row 46 if time allows | 75 |

Item 1's last records, to record against rather than match (section 8).
The batch paste on Linux, 2026-09-26: sodiumxt 106, torrentxt 106, onionxt
74/0/1, coinxt 299, enetxt 34 and datachannelxt 39 (sync halves), nostrxt
277/0/2, riptide 512/0/2 (library 0.13.0's harness; the skips are the live
anon-service legs), box2dxt 385/0 at harness v32, holde-em 929/0/5 at
v0.25.6 / harness 48 (the 5 skips are its live-transport legs); whole paste
2876/0/10 (2886), both live loopbacks completing, and a second report
that day (5:11 PM, a launch's on-open Run all by the maintainer's account)
read the same, line for line. The batch paste on Windows that evening,
twice in one launch: every member header the same, whole paste 2857/2/10
(2869), where enetxt reads 41/1 and datachannelxt 46/1 for Linux's 50/0 and
56/0, both loopbacks stalling (5.5). Before the batch
(2026-09-25, Linux and then Windows) the same but for coinxt 296, riptide
489/0/2 and holde-em 751/0/5 at v0.25.5 / harness 47: whole paste 2672/0/10
(2682) on Linux, both live loopbacks completing; 2653/2/10 (2665) on
Windows, where both loopbacks stalled. The three Windows runs of 2026-09-24 read
2620/5/3, 2623/2/3 (riptide's two fixes in) and 2623/2/10 (the skips
merged), with holde-em 721/0 at v0.25.3 / harness 45, and all three runs'
loopbacks stalled too: six stalls to 2026-09-26 in the same two phases on
that Windows machine, against Linux completions on 2026-09-25 and 2026-09-26
(5.5 and work plan suite engine #9: the stall is the paste's own pump,
INFERRED once enetxt's own loopback completed on that machine on 2026-09-26
and datachannelxt's loopback demo worked there by the maintainer's account;
fixed 2026-09-27, and both loopbacks COMPLETED on Windows on 2026-11-14,
below). A new total is not a regression by itself; a red line is.
The newest record, 2026-11-14 on Windows (OXT-Beyond 0.2.8-dp.1, its built-in
extensions, the paste at d859d3d; section 8): sodiumxt 125, torrentxt 118,
enetxt 50 and datachannelxt 56 (both loopbacks completing), box2dxt 417 at
harness v35, coinxt 320, onionxt 85/0/1, nostrxt 305, riptide 525/0/2 at
0.14.0, holde-em 962/0/5 at v0.25.7 / harness 49, cross-member 20; whole
paste 2983/0/8 (2991), the same on the launch's on-open Run all and a second.
Since those runs riptide 0.14.0 (2026-09-26, work plan riptide #10 and #11) adds
harness lines, the persona index cap and the room ids and kx roles of handles
whose hex reads as a number, and (its review, 2026-09-27) a LAN draft reading
nan from a device named NaN verifying intact, so its next total is a new one:
record it.

riptide's report carries FOUR numeric compare probe lines, printed and never
counted. The first three have read the same on Linux and on Windows (section
8). The fourth (added 2026-09-26, work plan suite-wide #22) first read on
Linux on 2026-09-26, `true,true,false,false,false,true` (engine note 2.11;
section 8), and read the same in a second run that day (presumably on the same
machine: a repeat, not a second platform). Windows read it identically that
evening, in both Run alls of one launch (section 8), so all six items have a
reading on both platforms, and the two agree. Copy it back VERBATIM, from its
leading spaces through its sixth item, with the platform and the OXT's
bitness, on each machine that runs the paste: a Mac, a 32-bit engine, another
locale or another OXT build is the corroboration still wanted.
It begins `numeric compare probe 4 (diagnostic;`, prints the source's
prediction `true,?,?,?,false,?`, and after its colon six
comma-separated readings: `"0x10" is "16"`, `"inf" is "1e999"`,
`"nan" is "nan"`, a NO-BREAK SPACE and "3" against 3, a 385-digit run
against 4294967296, and `"0x1.8" is "1.5"` (engine note 2.11 has what each
reads). Whatever it prints is a reading, not a failure: a `?` item is
decided by the C library under the engine, so platforms may differ (Windows
and Linux did not, 2026-09-26); an item that prints
`threw:` and a message is a reading too (copy the message whole). If item 1
or item 5 differs from the prediction, say so in the record: the engine
source decides those two.
The family interpreter refuses all six until it is taught the readings
(work plan suite-wide #22).

### S2 - one machine plus tor (~3 h with setup)

S1's install; a system tor per 2.3 with its `Opening Control listener` line
confirmed; Tor Browser (SOCKS 9150, trap 5.3); a tor binary on disk for item 2;
curl for item 5. Every stack here carries its script layers (holde-em since
2026-08-27, nocloud since 2026-08-24) except `torrent-quickshare`, the one
`NOT_EMBEDDED` demo in `tools/sync-demo-embeds.py` (its own socket handlers carry
clearweb logic), which keeps an optional `start using stack "onionxt"`. Re-read
traps 5.3, 5.3.1, 5.4, 5.8. Items 3, 4 and 6 each take THE torrent session.

| # | Run | Row | ~min |
|---|---|---|---|
| 1 | `onionxt-demo` against the live daemon (the cheapest daemon-config disqualifier) with the B.12 probes; then the onion-httpd spike | 44 | 30 |
| 2 | `tests/suite-closing-pass.livecodescript` leg **F** (Mode B + onion echo) on 9250/9251 beside the system tor (5.3.1) | 4 | 25 |
| 3 | `torrent-quickshare`, Tor toggle ON, the single-machine halves | 5 | 25 |
| 4 | #31 in `torrent-dht-channels` | 21 | 25 |
| 5 | riptide phase 7 serving: `riptide/docs/two-machine-runbook.md` phase 7, steps 1-5 | 19 | 30 |
| 6 | holde-em onion-table bring-up | 20 | 20 |
| 7 | the Tor half of `nocloud/docs/oxt-pass-checklist.md` | 22 | 25 |
| 8 | onionxt's live negative paths | 44 | 20 |
| 9 | the onion round trip (two OXT processes) | 44 | 30 |

### S3 - two machines, no daemon (~3-4 h)

The current extensions on BOTH machines; `tests/suite-closing-pass.livecodescript`
pasted on both (nothing to `start using`); one LAN with UDP allowed, plus a
second network for srflx; riptide identities per the two-machine runbook's setup
(DIFFERENT for the call, the SAME for the mesh), every riptide device on the
post-2026-09-09 build (the LAN domain tags changed); one OXT process per stack
instance (5.1). Trap 5.5 if anything loopback-flavoured fails. **Open the right
port, on the right machine:**

| Leg | Port | On which machine |
|---|---|---|
| closing-pass leg B | UDP 27300 (`kEnetPort`) | inbound, on the machine that clicks Host |
| closing-pass legs C/D/E | libtorrent's listen port, dynamic: `btListenPort` (section A prints it) | inbound on both is ideal; the DHT usually traverses without it |
| riptide call + mesh | UDP 27099 (`kLanPort`) | inbound, on the mesh host |
| enet LAN chat demo | UDP 27099 (`kEcPort`) | inbound, on the machine that clicks Host |

| # | Run | Row | ~min |
|---|---|---|---|
| 1 | closing-pass legs B-E on both machines (leg A closed 2026-08-15: skip it) | 6 | 75 |
| 2 | riptide phase 5: the call, then the typing lane | 16 | 35 |
| 3 | riptide phase 6: welcome round, sync payload, stranger test | 17 | 35 |
| 4 | holde-em 2d re-run on v0.27.0 | 18 | 40 |
| 5 | holde-em 2e timed liveness session | 28 | 40 |
| 6 | member demos on two machines: `enet-lan-chat`, `datachannel-dht-chat`, `torrent-dht-channels` / `torrent-rp1-chat` | 6 | 45 |
| 7 | riptide's phase-3 faststart re-run and phase-6 steps 7-8 | 41 | 30 |

### S4 - two machines plus tor (~3 h)

S3's state plus S2's tor prerequisites on BOTH machines (the follower dials
through its own SOCKS; item 4's POST needs curl and SOCKS on the posting machine);
Tor Browser on the follower; packet capture on both ends for items 2-3; give the
DHT its seconds (5.7); publish onions fresh (5.4).

| # | Run | Row | ~min |
|---|---|---|---|
| 1 | #32: A publishes an anon channel, B follows by the CARD only | 21 | 30 |
| 2 | #33: B downloads a release entirely over the onion | 21 | 40 |
| 3 | the two-machine Quick Share Model C gate | 5 | 30 |
| 4 | riptide phase 7, the finishing half | 19 | 30 |
| 5 | holde-em 2f exit: a multi-hand onion session | 20 | 45 |

### S5 - a Mac, or a Windows box

**Windows (~1 h on a 32-bit OXT).** Rows 23 and 47: install the current
packages, run the preflight and the suite paste, record OS, bitness and `put
sxVersion()`. `x86_64-win32` is on the record (the 64-bit runs of 2026-09-24 to
2026-09-26, section 8; the 2026-09-26 preflight read `sxVersion()` there,
`libsodium 1.0.22`); a 64-bit-only day adds nothing to these rows, so bring a
32-bit engine. Spare time goes to S1.

**Mac (~1 h, then S1 as time allows).** Row 24: an ordinary engine pass, not a
build session (CI built every universal dylib: release run 12, 2026-08-27, rebuilt
2026-09-12). Install the six packages, run the preflight and the suite paste,
`put b2Version()` (4), then the box2dxt spike for row 38's R1. Record the
first-load behaviour verbatim (2.1).

### NET, 2NET and 3M legs

These fit no S-session: row 34 (nostrxt relay receive, NIP-42, `ws://`, a bad
certificate); row 41's phase-8 live leg; row 43 (coinxt broadcast, wallet
surface, Core regtest); row 45 (torrentxt on a real swarm); rows 39-40 (2NET);
row 42's oracle round (3M + tor).

---

## 1. What is open

### 1.1 What CI proves, and what only an engine can

| Layer | Who proves it | Headless? |
|---|---|---|
| native shim over the vendored library | the member's smoke test under ASan/UBSan (+ TSan for datachannelxt) and its golden/record/KAT harnesses | yes, on every touch |
| pure-compute script logic | the KAT tools and the family interpreter (`check-script-vectors.py` and siblings) | yes |
| cross-member handler names | `tools/check-handler-calls.py` | yes, names only |
| cross-member crypto | `tests/cross-member-test.py` (ctypes over the built shims): one seed gives one ed25519 key in libsodium and libtorrent; libtorrent's DHT key is SodiumXT's expanded key; libtorrent verifies a libsodium BEP44 signature and refuses one for a different seq; `ENX_MAX_MESSAGE == DCX_MAX_MESSAGE == 60000` | yes |
| **the `.lcb` binding and every `.livecodescript`** | **an engine, and nothing else** | **no** |

So an engine failure is unlikely to be a handler-name typo or a crypto
disagreement: expect marshalling, ordering and environment. A failing
cross-member check points at the binding, not the crypto.

### 1.2 The open inventory

Row numbers are stable (code and docs cite them); closed numbers are in section 8
and are never reused. Every dated result also becomes one row in the member's
`CLAUDE.md` evidence ledger.

| Row | Leg | Where | Green looks like / record | Flips |
|---|---|---|---|---|
| P | the engine-notes probes (engine notes 2.4 and 2.5, DOCUMENTED until run) | S1 | One line at a time in any stack's message box; record EXACTLY what prints. (a) `put 9007199254740993 + 0`, then `put (9007199254740992 + 1 = 9007199254740992)`: `9007199254740992` (or a neighbour, never `...993`), then `true`; the `+ 0` matters, since a bare literal may echo its own spelling. (b) `put "abc" into x`, then `put (x is not an integer or x < 1)`: `true` with NO error (a silent text comparison); then `put (x is not an integer or x + 0 < 1)`: an ENGINE ERROR. If that last line prints `true` the engine short-circuits: REWRITE 2.5, do not promote it | 2.4 and 2.5 to OBSERVED, with the date and the exact text |
| Q | coinxt ABI 7 and silent-payment receiving | S1 (+ NET for the wallet: a backend, a little testnet coin) | RAN 2026-09-24 (the suite paste on the 2026-09-12 `x86_64-win32` DLL, 64-bit by the maintainer's account; section 8), and again 2026-09-25 on Linux (the 2026-09-12 `x86_64-linux` library by the maintainer's account; "cxCheckABI passes against the shipped binary", so ABI 7) and on Windows (the same lines, on the same DLL by inference, section 8): the "secp256k1 keys" section's six `cxPubkeyCombine` lines green (G+G is 2G, one key is itself, the intermediate-infinity sum, three refusals), the first `Data`-of-many-keys shape this binding has marshalled. OWED: `coinxt/examples/coin-wallet.livecodescript` on TESTNET with the test seed (never a seed holding real value: OXT script memory is not locked, per the custody section of `coinxt/docs/wallet.md`): Receive shows a `tsp1...` address and "Copy silent-payment address" fills the clipboard; pay it from Send; on Tools, with a backend chosen, paste the paying transaction ALONE and press Inspect: it logs `Asked <host> for the N transaction(s) these inputs spend`, then "finished", and the result box repaints `FOUND:` with the taproot address from the socket callback (the unproven half); Addresses gains the record; Save writes an `sp` line; a second Inspect scans without a request. Offline: one prevout script per input below the transaction. A refusal on the mac dylib is a finding about the build: say which | `cxPubkeyCombine` and `cwSpScan` in `coinxt/CLAUDE.md` (its Status paragraph) and `coinxt/docs/wallet.md` |
| 4 | onionxt Mode B, closing-pass leg F (record per 4.7) | S2 item 2 | `oxLaunchTor` writes its torrc and starts tor; the control port authenticates against the LAUNCHED tor; bootstrap reaches 100%; the onion echo returns exact bytes both ways; `oxStopTor` twice. Also the first OnionXT-to-OnionXT dial on record | the Mode B VERIFY item in `onionxt/CLAUDE.md` (the processId / open process line); the intro of `onionxt/docs/10-usage-guide.md`; `onionxt/docs/07-tor-lifecycle.md` Mode B; engine note 6.3 |
| 5 | Quick Share over Tor, Model C | S2 item 3; S4 item 3 | One machine: a Tor share code minted with NO torrent created and NO DHT call (the mutual exclusion is the invariant); folder-serving renders in Tor Browser; optionally a second OXT process receives the code. Two machines (the 12.4 gate of `docs/ONIONXT-INTEGRATION-PLAN.md`): a real file both directions with the toggle ON, byte-identical (sha256), an onion-only capture, passphrase reject then decrypt, downgrade refusal | both honesty comments in `torrentxt/examples/torrent-quickshare.livecodescript` (near the `kTorCodePrefix` constants and above the Model C block); the 12.3 register items that ran |
| 6 | the two-machine legs | S3 items 1, 6 | Closed: riptide propagation (2026-08-13), media + DMs (2026-08-15). On 2026-08-27 the maintainer reported rp1 chat and the DHT-signalled WebRTC chat WORKING across two machines on one LAN; for those, the closing-pass PASS lines and row 40 remain. Owed: leg B (enet chat: "peer connected", text and binary with a NUL echoed byte-exact, a graceful disconnect); leg C (seed/leech with a hash-verified payload, plus resume saved to disk and re-added across an OXT restart); leg D (rp1 chat over a DHT rendezvous); leg E (dc chat signalled over the real DHT; the selected-pair line records host vs srflx); `enet-lan-chat` (joins/leaves announced, lines relayed through one `enBroadcast`, RTT on the dashboard); `datachannel-dht-chat` (Host, room code, Join, OPEN in 10-30 s, the direct/TURN readout); `torrent-dht-channels` and `torrent-rp1-chat` between two machines | `enetxt/CLAUDE.md`'s LAN-chat line; both chat demos' headers; the two-machine seed/leech and resume line of `torrentxt/CLAUDE.md`'s Status |
| 16 | riptide phase 5, the call and typing lane (script: the two-machine runbook's phase 5) | S3 item 2, across two networks | `CALL CONNECTED: direct peer-to-peer channel open` on both sides with a `via` line (`typ srflx` across two networks is the done-criterion); `the far side is typing...` appears and clears; hang-up leaves the DM alive | `riptide/CLAUDE.md`, phase 5 |
| 17 | riptide phase 6, the LAN mesh | S3 item 3 | `ADMITTED - the host ... Mesh is mutual.`; `draft from <name> seq N applied` in BOTH directions, converging; `[typing]` then `[quiet]` on a kill; `feed seq N adopted`; `a peer FAILED admission (not your device)` for a stranger, with no record crossing. Steps 7-8: row 41 | `riptide/CLAUDE.md`, phase 6 |
| 18 | holde-em 2d, online Level 0 over rp1, on v0.27.0 (v0.25.3's overlay fix, v0.25.4's hex compares, v0.25.5's canonical wire indices and hand binding, v0.25.6's turn-bound acts, sit-out marks and one sender predicate, and table protocol 3 since v0.27.0: every machine must run the same holde-em) | S3 item 4 (3+ seats via extra instances) | several hands complete on every seat; the invite reads `p3:<64hex>`; optionally, a machine on an older holde-em is refused at the paste or the handshake, with the reason in words on this side (record the words; what the older side shows is `holde-em/holdem-spec.md` section 6's list); receipts match; the audit verdicts land in the net feed; the lobby overlay is dismissed at handStart (the 2026-08-27 defect, fixed statically) | the 2d status in `holde-em/CLAUDE.md` |
| 19 | riptide phase 7, the anon persona over Tor | S2 item 5 (serving); S4 item 4 (finishing) | Serving (two-machine runbook phase 7, steps 1-5): the anon feed page renders in Tor Browser; `/prekey` returns 264 hex and `rsVerifyPrekey` proves it; a curl POST to `/dm` answers `accepted`, and `refused` when mangled or replayed. Finishing: B builds a sealed intro with its PUBLIC identity and POSTs it to A's onion through tor; `accepted`, A's Anon card logs the PROVEN sender handle, and a trace shows zero `bt*` calls for the persona | `riptide/CLAUDE.md`, phase 7; the two-machine runbook's phase-7 intro |
| 20 | holde-em 2f onion tables | S2 item 6 (bring-up); S4 item 5 (exit) | Bring-up: the lobby Tor pill walks its states; the invite prints as `p3:<64hex>@<56base32>.onion` (the table-protocol tag since v0.25.6; 3 since v0.27.0); the offline-derived address equals `oxServiceAddress` at publish. Exit: a multi-hand onion session joined by that invite, failures only where scripted, each fail-closed and readable; a real host-stream loss, redial and a trimmed resync | the 2f status in `holde-em/CLAUDE.md` |
| 21 | Quick Share Channels anon, #31-#33 (the 12.3 register's numbering in `docs/ONIONXT-INTEGRATION-PLAN.md`; the criteria are carried here in full) | #31: S2 item 4; #32, #33: S4 items 1, 2 | **#31** (`torrent-dht-channels`): Anonymous ON drives the `chTor` pill to "Tor: ready" with the onion service up; OFF is refused while an `onion:` release is listed (removal offered; built 2026-09-24) and otherwise leaves every clearnet channel bit-for-bit unchanged; tor absent shows the fail-closed messages and public channels are untouched; `chVerifyOnionIdentity` passes offline; the `chTor` pill and `chAnon` button fit the unchanged 1180x640 window. **#32**: A publishes an anon channel; B follows by the CARD only; the signed feed arrives over the onion with the DHT OFF for that channel; releases list; the live `oxServiceAddress == chChannelOnionAddr(pub)` byte-compare holds (else `svc=` is the source of truth and the derivability claim drops, settling D-04); an old 2-field card recovers via the `chDashOnce` onion-retry. **#33**: B downloads a release entirely over the onion (swarm and DHT off); byte-identical (sha256); an encrypted release auto-decrypts; the transfers row shows the teal `Onion` source; a capture shows ZERO swarm/DHT traffic for that file on both ends; a publisher restart prunes the stranded relIds (`chPruneStrandedAnon`), and a follower asking for a relId the publisher no longer serves sees "not currently available" (built 2026-09-24), not a zero-byte file or a downgrade alarm | tick the register items themselves |
| 22 | the nocloud checklist, `nocloud/docs/oxt-pass-checklist.md` (its own record sheet; the web-page half ran on Linux on 2026-12-24, section 8) | S1 item S (web page, on Windows or macOS); S2 item 7 (Tor) | Web page: sections 0-6a over `/<token>/` from a LAN browser plus `curl -i`, a second-origin page for section 5; the boot record reads all 25 controls PASS; section 2's "without JSON" needs a relaunch; budget 60-75 min. Tor: sections 1, 1a and 4 over the `.onion`; `/_qs/transparency` answers `both_ends_hidden:true`; HEAD gives 0 body bytes; concurrent shares see only their own routes. Sections 7-8: row 46. Sections 9 and 10 (links, the web version): two computers, two networks, a phone | the checklist |
| 23 | sodiumxt's Windows DLLs: MSVC builds with libsodium 1.0.22, committed 2026-09-12 (the 2026-08-24 x64 proof ran on a mingw DLL that no longer ships); the `x86_64-win32` half RAN 2026-09-24 and 2026-09-25 (section 8): a 64-bit OXT by the maintainer's account (the bitness answered 2026-09-26), 106/106 in the suite paste each time, SHA3, ristretto and the ABI-10 ChaCha20 xor included, which run only past the `.lcb`'s exact ABI guard; again 2026-09-26 (twice in one launch), when that evening's Windows preflight read `SodiumXT 0.1.0 (libsodium 1.0.22)` from it, D-08's version (section 8), so the `x86_64-win32` half is met whole | S5 | OWED: `x86-win32` on a 32-bit OXT, named by its bitness: LOADED at ABI 10; the full SodiumXT section (106) green, including SHA3, ristretto and the ABI-10 ChaCha20 xor; `put sxVersion()` (or the preflight's details line) shows `libsodium 1.0.22` on that DLL too (the `x86_64-win32` DLL read so on 2026-09-26; Linux's preflight read `libsodium 1.0.20`, its pin, the same day) | the Windows rows of `sodiumxt/CLAUDE.md`'s committed-binaries table; the root README's 32-bit note |
| 24 | the first Mac engine load (the builds closed 2026-08-27) | S5 | PARTLY DONE 2026-12-27 (section 8): OXT-Beyond 0.2.10's IDE on a GitHub Mac (macOS 15.8.3, arm64) installed the six packages, and each library loaded and answered one call, `b2Version()` 4 among them. OWED, on a person's Mac: the preflight shows six LOADED and the suite paste's member sections run; Intel if available; the first-load / Gatekeeper behaviour recorded (2.1) | each native member's mac line; 2.1 |
| 28 | holde-em 2e liveness, a timed multi-machine session | S3 item 5 | every seat's countdown is shown and agrees to a second or two; a seat times out on wall clocks; the extra time arms once per hand; a machine whose network is pulled (at its turn, during the deal, as the dealer, after folding) reads "No connection" within 20 s, the hand ends within the 30 s deal clock and the next is dealt without it, and it comes back and sits in again; the same with the HOST's network pulled for under and for over a minute; two misses sit a seat out; a late joiner is seated at a hand boundary with identical fold state; a dial failure mid-redial still lets the election conclude; a parked table resumes when a seat returns; also attempt the recorded KNOWN EDGE | the 2e status in `holde-em/CLAUDE.md` |
| 34 | nostrxt's live relay, the inbound half (the send half closed 2026-08-24) | NET; a local relay for `ws://` | From `nostrxt/examples/nostrxt-demo.livecodescript` with CoinXT and SodiumXT: a REQ answered with EVENTs that VERIFY through the callback (no `REFUSED`), then EOSE; a NOTICE and a CLOSED observed; NIP-42 (`ok <id>: true` for the kind-22242 event, a `closed` reason starting `auth-required:`; the demo's buttons drive it since 2026-09-24, verified statically: Answer auth signs the latest challenge, Send raw's preset kind-4 REQ is the `auth-required:` probe and a non-JSON line draws a NOTICE, Unsubscribe sends CLOSE); a deliberately BAD certificate (self-signed, expired or wrong-host): a `socketError` means refused, reaching "the server did not upgrade" means it fails OPEN; record it in engine note 6.8 WHATEVER it is. `ws://` is now the unproven form: its own leg against nostr-rs-relay or strfry on loopback | the STATUS header and the VERIFY at the `open secure socket` call in `nostrxt/src/nostr-relay.livecodescript`; `nostrxt/docs/05-relay-client.md`; `nostrxt/docs/07-capabilities-required.md` |
| 35 | riptide's phase-8 boot re-paste | S1 item 3 | The v11 boot ran 2026-08-29 at 9 passed / 1 failed; the FAIL was the self-check's own card-scope defect (engine note 5.6), fixed in the carried `scMissing`. Owed: one fresh paste reading **10 passed / 0 failed**; then the Nostr card offline: with CoinXT, Create/unlock shows `npub1...`; with no relay, Post reports "not sent"; Save/Load round-trips the RIPTAPP1 store. The re-land's `openStack` is byte-identical to the engine-proven body, and `riptide/tools/check-demo-boot.py` boots it headlessly (a model, not an engine) | `riptide/CLAUDE.md`'s v11 label; `riptide/examples/README.md`'s phase-8 label |
| 37 | the demo re-open fleet: restyled 2026-08-14 and re-carried since, so each stack needs a fresh open (its handler-logic evidence stands) | S1 items 3, 5; one fresh launch each | Copy the boot self-check block, or record a human judgement for a non-adopter. `start-here.livecodescript` (the launcher, itself an adopter; pasted into a stack saved in the repo root, per its header): self-check green and its LOADED line naming the installed extensions; then saved, OXT quit, and the stack opened from its file: green again, and a click on a row still shows its card (it did not until 2026-12-26: a saved launcher listed every stack and answered no click). `torrent-quickshare`, `torrent-dht-channels`, `torrent-client`, `torrent-rp1-chat`: self-check green, the card look, no error dialog on open or close; in `torrent-quickshare`, also look at the header: the Tor pill (`qsTorPill`, `430,8,612,32`) and the two transport toggles (`qsTorToggle`, `qsWebShareToggle`) do not overlap the title (`uiTitle`) or the tagline (`qsTagline`), which closes register #30 (no gate can: `check-stack-size.py` checks the window size only). `onionxt-demo` with NO tor: its probes FAIL CLOSED (that is the pass), then the About tab's `oxSelfTest` green; the onion-httpd spike builds. `datachannel-loopback` (no itemised engine record of its own yet: on 2026-09-26, on the Windows machine, the maintainer's account was only "datachannel loopback demo seems to work as intended", section 8): Connect gives connected + open on both sides, chat in both panes, and copy its boot self-check block. `coinxt-demo` (no self-check): the test mnemonic's published BIP-84 / BIP-44 / ETH addresses, sign/verify, the P2WPKH and EIP-1559 transactions decode. `sodium-demo` (no self-check): all 7 tabs build, the About self-test green, the tamper case rejected. `nostrxt-demo`'s `ndTests` button ("Run nxSelfTest"): the "relay layer, offline paths" section, including `nxrSocketError` disowning a foreign socket, which SKIPs in the paste and has no engine record anywhere: 17 sections, 0 failed, 0 skipped. With one machine, a two-machine demo is recorded as "UI built, session started, no second peer available" | each stack header's re-pass label; the member's ledger; register #30 in ONIONXT-INTEGRATION-PLAN.md 12.3 (the quickshare header overlap) |
| 38 | the five box2dxt games; risk R1 | S1 item 5 (Windows, Linux); R1 also S5 | `box2dxt-demo`, `-platformer`, `-slingshot`, `-contraption-builder`, `-spike-gamekit` from `start-here.livecodescript` (no self-check: a human judgement): each builds on its FIRST open (the 2026-08-27 launcher fix is itself unverified: engine note 5.5); the contraption Images panel does not throw; the platformer card fade reveals the level and the L7 vertical camera works; the platformer's first-run import (2026-10-08, work plan 2.8 engine #7; verified statically, needs this pass): its first open slices both atlases in full, synthesizes every tone and offers a save, and the SAVED copy, reopened with the art folder moved away, plays L1 to L7 with no folder prompt and every sprite and sound present (Shift+Reset re-imports); the platformer's quiet build (2026-10-08, work plan 2.8 engine #8; verified statically, needs this pass): a flag advance builds the next level ONCE (one card hold, not two), the debug overlay's (`) build and first-frame times are noted for R and for a flag advance, with the IDE's project browser open and then closed, and the L7 win screen's totals cover all seven levels; from a fresh copy with Cancel at the folder prompt (the no-art build, quiet since 2026-10-08), L1 to L2 builds once with the placeholder hero (box2dxt's `tools/check-platformer-levels.py` has played all three ways headlessly: verified statically + headless, needs this pass); slingshot's own seven-item list passes. R1: `box2dxt-spike-gamekit` on Linux and a Mac, recording the S1-S12 verdicts | each example's STATUS; `box2dxt/CLAUDE.md` |
| 39 | `enet-internet-chat` across two networks | 2NET | The Host needs enetxt + torrentxt and UPnP UDP 27199 (or a forward); on one network the invite cannot hairpin (2026-08-27; the watchdog names it). Green: the pill reads INTERNET LIVE with a non-RFC-1918 remote; RTT/loss from `enPeerStatus`; a same-LAN run reads LAN ONLY | `enetxt/CLAUDE.md`, README and getting-started |
| 40 | datachannelxt's two-network call; browser interop | 2NET; S1 + a browser | Leg E or the DHT chat across two networks: a `srflx` / `prflx` selected pair (record `relay` honestly if both NATs force TURN). Browser interop, one machine: `datachannelxt/tests/browser-peer.html` in a browser against `datachannelxt/tests/datachannel-browser-peer.livecodescript` pasted into a stack (procedure: `datachannelxt/docs/browser-interop.md`): the channel opens, text arrives as a string, `dcSendData` as an ArrayBuffer, and the reverse pair arrives as text and payload; both records end without `RUN NOT FINISHED`. On one machine a `prflx` remote is expected (the browser hides its host address behind an mDNS name) and is not NAT traversal | `datachannelxt/CLAUDE.md`'s open list; the root README row |
| 41 | riptide: phase 8 live; the faststart re-run; phase-6 steps 7-8 | NET; S3; S3 + a third device | Phase 8 (the two-machine runbook's phase 8, steps 0-9): the npub resolves in a web client; relays `OPEN`; `publish -> true`; a verified follow timeline (needs row 34's receive leg); both bridge halves (needs an app bridge reader, work plan); the guard refuses `nostr` for anon. Faststart: playback starts while visibly below 100% (measured negative 2026-08-27, fixed the same day). Steps 7-8: the media handoff and the three-device relay | `riptide/CLAUDE.md`; the spec's phase-8 item |
| 42 | holde-em's Phase 3 oracle round (its Phase 1 exit, this row's other half, ran 2026-09-26: section 8) | 3M + tor | Two players and a non-playing onion oracle: kill the oracle mid-hand, then void and resume | `holde-em/CLAUDE.md` |
| 43 | coinxt's network legs | NET; S2 + NET; S1 + a local node | Four-family broadcast: legacy P2PKH is done in substance (the 2026-09-02 spend, section 8), so record it; owed are native P2WPKH from the wallet, EIP-1559 from the demo on Sepolia (broadcast externally), EIP-155 from the message box (`cxEthLegacySighash` / `cxEthLegacyEncode`). The wallet's post-2026-09-04 surface: BOLT11 and a runestone Inspect, BIP-322 from a taproot wallet checked in Core or Sparrow, a vault release after its height, the Ordinals and Vault screens, testnet4 with BIP-329 labels, Electrum on the mainnet onion. Use testnet, or the public test mnemonic for the mainnet Electrum leg; never a seed holding real value, because OXT script memory is not locked (the custody section of `coinxt/docs/wallet.md`). A Bitcoin Core 26+ regtest node: the Node-screen sandbox, `core-rpc`, `core-cli` (+ tor for `core-tor`), per section 9 of `coinxt/docs/bitcoin-core-plan.md` | the "What has not run on an engine or a node" section and the "Not run against a node" line in `coinxt/docs/wallet.md`; the coinxt README's broadcast line |
| 44 | onionxt's live probes | S2 items 1, 8, 9 (the round trip also S4) | Demo (S2 item 1): `onionxt-demo` against the system tor: the control connection authenticates, bootstrap progress seeds from GETINFO (trap 5.8), a service publishes and is reachable in Tor Browser; then the onion-httpd spike (`onionxt/examples/onion-httpd/spike.livecodescript`): Start, Share Folder, REACHABLE, and the listing renders and downloads in Tor Browser. B.12: a second service on the same local port refused; the raw accepted socket id recorded (settles engine note 6.2's live half); a stale `close socket` tolerated; the topStack callback owner; `oxWrite` into a closed stream errors. Negative paths: a wrong cookie gives authfailed, a bad onion gives a mapped REP, a stalled daemon times out cleanly. Round trip: `onionxt/examples/onion-roundtrip/roundtrip-example.livecodescript` with two OXT processes (or machines), tor and sodiumxt, a sealed round trip (`startServiceA` builds the two fields it writes since 2026-09-24); a stalled daemon's stream `error` reason says which timeout fired, the OnionXT deadline or the engine's `socketTimeout` (record which, and whether `socketTimeout` repeats: engine note 6.1) | `onionxt/CLAUDE.md`; the VERIFY lines in `onionxt/src/onionxt.livecodescript`; the re-pass labels in the `onionxt-demo` and spike headers |
| 45 | torrentxt on a real swarm | NET; S1 per platform | A legal ISO magnet through to `torrentFinished` with a hash match; `btMoveStorage` actually moving and `btRemoveTorrent` actually deleting (`btMoveStorage`'s stale-id refusal is engine-proven, 2026-08-17; `btRemoveTorrent` has no refusal check, only the non-delete teardown call); a packaged fresh install per platform | `torrentxt/CLAUDE.md` |
| 46 | nocloud checklist sections 7-8 | S1 + a standalone build | 7, the webapp over a web page: Theater/Music `206` by hand, `?dl=1` `.wav`, `pushState` reload/paste/Back, the `file://` fallback, the admin panel. 8: a clean shutdown via a standalone's Cmd-Q (the launches without SodiumXT and without TorrentXT ran on Linux on 2026-12-24) | the checklist's tallies |
| 47 | platform rows with no engine record | S5 (32-bit engines where they exist) | `x86-win32` for torrentxt and coinxt (coinxt's 32-bit DLL may never have executed, even in CI: CI's Windows KAT step is x86_64 only, and the Windows runs of 2026-09-24 and 2026-09-25 were 64-bit by the maintainer's account, so they loaded the `x86_64-win32` DLLs and close neither) and sodiumxt (row 23); `x86-linux` for sodiumxt and torrentxt (the 2026-09-25 Linux run was 64-bit by the maintainer's account, so it closes neither). Green: the preflight LOADED and the member's sections green on that row, bitness recorded | the platform tables in each member's README and `CLAUDE.md` |
| 48 | the suite board's first engine run (D-23: the paste wears the demos' card look, 3.1); PARTLY RUN 2026-09-24, 2026-09-25, 2026-09-26 and 2026-11-14 (section 8) | S1 item 1 | RAN 2026-09-24 (Windows): the window built at 1200x640 with every row (the boot self-check green, 9/0/0, its delayed write included, and its note in the summary); **Run all** end to end, with the summary saying the rows account for every counted check (2620/5/3); box2dxt's total at 1200 wide (385/0; row 31, closed); **Copy results** unchanged (the counts line, a blank line, then the whole report). The board review's fixes that a report can show RAN in the day's third run (section 8): riptide's and holde-em's skips merged into their rows (491/0/2, 723/0/5; totals 2623/2/10), the corrected banner, and the renamed `suPump` driving Run all to its summary. RAN again 2026-09-25 (Linux, the paste as at `f1346e0`, INFERRED from its version lines, section 8): the build at 1200 x 640 with every row and the board stamp, the boot self-check 9/0/0 (its delayed write included), Run all to its summary with the rows accounting for every counted check (2672/0/10) and both loopbacks completing, box2dxt's 385/0 at 1200 wide, and **Copy results** (the maintainer's account, 2026-09-26). **A SECOND Run all in one launch RAN there**, TorrentXT installed: by the maintainer's account Run all ran on open and they pressed it again, and the report is that second run's (its boot block is the one written on open). riptide's four session sections (chunked-post store, DM, live feed, media) were green on it, 489/0/2 with only the two live-tor skips: the fold's stale-session fix ran (work plan 3.1 engine #10, closed). The same run's probe took a fresh torrent session ("btStartSession returned a positive handle", the TorrentXT row 118/0/0), which the shim allows only once the first run's session has been released (5.1, 5.1.1). RAN again 2026-09-25 on Windows (the same paste by its version lines, section 8): the boot self-check 9/0/0, identical to Linux's (the 1200 x 640 build, the board stamp, the delayed write), and Run all to its summary with the rows accounting for every counted check (2653/2/10; the 2 are the stalled loopbacks, 5.5); whether that was a launch's first or second Run all was not stated. RAN again 2026-09-26 on Linux (the batch paste as at `2ec9594`, INFERRED from its version lines, the same machine by the maintainer's account, section 8): the boot self-check 9/0/0 with the DERIVED stamp's line ("the board is stamped suite-board-0961bb91e5ee", work plan suite-wide #17), Run all to its summary with the rows accounting for every counted check (2876/0/10), both loopbacks completing, the teardown's counted ENet release ("one enDeinitialize for each of this run's 3 counted enInitialize calls, and no more", suite-wide #16), and, by the maintainer's account, a SECOND Run all in one launch again, copied with **Copy results**. It was a FRESH stack, so the rebuild over the old stamp below did not run. A second report that day (5:11 PM, section 8) read the same, line for line: by the maintainer's account (given later that day) its launch's on-open Run all and the only one, as box2dxt's joint handles had INFERRED, how it was copied not stated, so a first Run all and a second read alike. RAN on Windows too that evening (the same batch paste by its version lines; by the maintainer's account the machine of 2026-09-24 and 2026-09-25, a FRESH stack, and both runs in ONE launch; section 8): the launch's on-open Run all and a SECOND Run all in the same launch, each to its summary with the rows accounting for every counted check (2857/2/10 both times; the 2 are the stalled loopbacks, 5.5); the boot self-check's lines as on Linux, the derived stamp's line among them ("the board is stamped suite-board-0961bb91e5ee", suite-wide #17), its delayed write still pending when the on-open run reached its summary ("its one delayed check had not fired yet") and in the block by the second run's (9/0/0, GREEN); the teardown's counted ENet release in both runs (suite-wide #16); and, on the second Run all, riptide's session sections green and TorrentXT's probe taking a fresh session, so the second-Run-all item has now run on both platforms. How either Windows report was copied was not stated, so Copy results is not claimed for them. A fresh stack again, so the rebuild over the old stamp below did not run. RAN again 2026-11-14 on Windows (OXT-Beyond 0.2.8-dp.1, the paste at d859d3d, section 8): a fresh stack, the on-open Run all and a SECOND Run all in one launch, each to its summary with the rows accounting for every counted check (2983/0/8 both times) and BOTH loopbacks completing (5.5's fix, its first Windows record); the boot self-check 9/0/0. Each report was read through OXT-Beyond's MCP bridge, so Copy results, a row's Run and Show, and the filters were not exercised that day. OWED, because a text report cannot show them: the pills' look after Run all (OK, or `absent` for what is not installed, `unavailable` for torrentxt); **Run** on sodiumxt; on torrentxt TWICE (the second run must take a fresh session: its pill reads OK, not `unavailable`); on enetxt (its loopback: the pill reads `running...`, then OK, on a machine where UDP to 127.0.0.1 is not blocked, 5.5; the 2026-09-25 Linux machine is one); each filter: All, Failures, Skips, Boot check (the Skips view should now list exactly the summary's skipped count), and a row's Show; the board-review fixes no report shows: resize the window, close the stack and reopen it, and the boot self-check still reads 1200 x 640 (the stamped build re-asserts the size); paste this build into a stack an earlier paste built under the old `suite-board-1` stamp, and the board is rebuilt once (the stamp is DERIVED from the build since 2026-09-25, work plan suite-wide #17, verified statically; needs this pass; the 2026-09-26 runs show the derived stamp but not the rebuild: the 4:23 PM Linux and the Windows ones were fresh stacks by the maintainer's account, the 5:11 PM one's stack not stated, and a text report cannot show a rebuild); and with `enet-selftest`'s loopback running in its own window, opening the paste must not kill it, and neither may the paste's enetxt Run or its close (the paste cancels only its own `suPump` and `suRunTick`, and since 2026-09-25 gives back only the ENet holds it took, counted in `sSuEnHeld`: work plan suite-wide #16, verified statically and in the headless boot model; needs this pass; the count itself ran on 2026-09-26, on Linux and on Windows, with no other ENet stack recorded beside it). The reverse, closing `enet-selftest` or pressing its Re-run while a paste run that holds ENet is live (the enetxt row, the cross row, Run all; the cross row holds one), gave back one hold more than that window took until 2026-09-26 (its `stCleanup`'s bare `enDeinitialize`), which would end the paste's loopback hosts; it now counts its holds (work plan enetxt #4, closed; verified statically and in the headless model, `tools/check-transport-holds.py`; needs this pass): record that closing it, and its Re-run, leave the paste's loopback hosts alone. Keep `datachannel-selftest` and the DataChannel demos closed for any run that includes DataChannelXT (its row, the cross row, Run all): `dcCleanup` is not counted in its shim and frees every DataChannel peer in the process; the paste calls it only while it holds a `dcInit` of its own (at the end of such a run, or when a close or a re-entry cuts one short). Record whether a row's Run button stays hilited during its run, and whether the press arms the run at all: the design acts on a button-1 `mouseDown`, which no engine has delivered to this board (the fallback is one line in the scaffold master's `mouseUp`) | THE BOARD section's "FIRST ENGINE RUN" paragraph and the board's footer, in `tests/suite-selftest.core.livecodescript` ("THE BOARD (D-23)") (then regenerate the paste); D-23's label in `docs/OPEN-DECISIONS.md`; the board bullet of the root `CLAUDE.md`; the suite paste's row in `start-here.livecodescript`'s registry |

---

## 2. Install order and prerequisites

### 2.1 Platforms: check yours first

Every native member (sodiumxt, torrentxt, enetxt, datachannelxt, coinxt,
box2dxt) commits all five platforms (`x86_64-linux`, `x86-linux`,
`x86_64-win32`, `x86-win32`, `universal-mac`) plus `MANIFEST.sha256`;
`ls <member>/src/code/` is ground truth. The current binaries come from the
2026-09-12 release run, whose `x86_64-win32` builds first met an engine on
2026-09-24 (section 8; a 64-bit OXT, by the maintainer's account), and again
on 2026-09-25 on that machine (the set INFERRED the same, section 8). The
`x86_64-linux` builds of all six (sodiumxt's and box2dxt's still release run
12's) first met an engine on the record on 2026-09-25: 64-bit Kubuntu 24.04
with "the latest builds", by the maintainer's account (section 8). torrentxt's
enforced the 996-byte BEP44 cap, which entered the shim on 2026-09-08 and
which, among committed Linux builds, only the
2026-09-12 set carries, so that account and the report agree. No engine has loaded the
32-bit builds, `x86-win32` or `x86-linux` (rows 23 and 47); the mac builds have
answered one call each (2026-12-27, row 24). onionxt, nostrxt, riptide and the apps
are pure script.

- **macOS.** Every dylib is a genuine two-slice universal build (arm64 + x86_64),
  tested by CI on the runner that built it, and unsigned (the linker's ad-hoc
  signature, no notarization; accepted 2026-08-23). OXT-Beyond 0.2.10's IDE loaded all
  six on 2026-12-27, for one call each, on a GitHub Mac (macOS 15.8.3, Apple silicon;
  row 24, section 8). What such a machine downloads carries no quarantine mark, so
  Gatekeeper/quarantine behaviour is unrecorded: if macOS refuses a library, record the
  exact dialog or error and what cleared it (for example `xattr -dr
  com.apple.quarantine` on the downloaded package). If a Mac throws `SodiumXT: ABI
  mismatch`, the package predates release run 12 (2026-08-27): repackage from the
  current `src/code/`, do not debug the member. Record the macOS version: the dylibs
  committed since 2026-10-16 are built for macOS 10.15 (11.0 on Apple silicon); before
  that torrentxt's and datachannelxt's needed macOS 15 and enetxt's 11 (work plan 1.1).
  "Function: error in function handler" at a member's first call, with the handler's
  name as the hint, means its extension is not loaded (engine note 4.1): check
  `the loadedExtensions` first.
- **Windows.** The DLLs carry different upstream versions from Linux and mac:
  sodiumxt's are MSVC builds with libsodium 1.0.22 (D-08) and torrentxt's carry
  libtorrent 2.1.1 from vcpkg, against the pinned 1.0.20 and 2.0.11 elsewhere.
  Both loaded on 2026-09-24 by the maintainer's account, and again on
  2026-09-25 by inference (the same machine, nothing newer committed, and
  torrentxt's 997-byte refusals pass; section 8: sodiumxt 106/106, torrentxt
  106/106 each time; the report prints no library version). Those runs were
  64-bit, by the maintainer's account given 2026-09-26, so they are the
  `x86_64-win32` rows' records; the `x86-win32` DLLs wait on a 32-bit OXT (rows
  23 and 47). On 2026-09-26 that machine's preflight READ libsodium's version,
  `libsodium 1.0.22` (section 8); libtorrent's is still unprinted there (the
  preflight prints none).
- **Linux glibc floors** (the highest `GLIBC_` version each committed `.so`
  needs, from `objdump -T`). An S1 Linux machine needs 2.38+ to load all six;
  Ubuntu 22.04 (2.35), Debian 12 (2.36) and RHEL 9 (2.34) cannot load
  datachannelxt, nor torrentxt's 32-bit build. The 2026-09-25 Linux machine was
  Kubuntu 24.04 by the maintainer's account, a release that ships glibc 2.39
  (the run did not print it), and it loaded all six. The 2026-09-26 preflight,
  presumably on that machine, printed its kernel (`Linux 6.8.0-139-generic`)
  and not its glibc.

| Member | x86_64-linux | x86-linux |
|---|---|---|
| sodiumxt | 2.33 | 2.33 |
| torrentxt | 2.28 (manylinux, static OpenSSL) | 2.38, plus `libssl.so.3` |
| enetxt | 2.14 | 2.28 |
| datachannelxt | 2.38 | 2.38 |
| coinxt | 2.25 | 2.25 |
| box2dxt | 2.17 | 2.34 |

### 2.2 Dependencies and install order

**sodiumxt goes first: everything that composes anything composes it.** onionxt
needs sodiumxt ABI >= 6 AND a tor with the CONTROL port. torrentxt runs alone,
but its demos use sodiumxt (passphrase lock, private channels) and onionxt (Tor
mode); `datachannel-dht-chat` needs torrentxt for its DHT signalling. nostrxt
composes coinxt (BIP-340, sha256, ECDH) and sodiumxt; riptide composes sodiumxt,
torrentxt, coinxt and nostrxt (plus enetxt / datachannelxt per leg and onionxt
for the anon persona). enetxt, datachannelxt and box2dxt are independent.

Install the six packaged extensions through `Tools > Extension Manager`, in
order: sodiumxt (`org.openxtalk.library.sodium`), torrentxt
(`org.openxtalk.library.torrent`), enetxt (`org.openxtalk.library.enet`),
datachannelxt (`org.openxtalk.library.datachannel`), coinxt
(`org.openxtalk.library.coin`; 2.4), box2dxt (`org.openxtalk.box2dxt` - NOT
`org.openxtalk.library.*`). The native library resolves from inside the
extension: no loose library, no `sudo`, no `LD_LIBRARY_PATH`, no rename. onionxt,
nostrxt and riptide are pure-script layers, not packages: the suite paste and
every registered demo embed the layers they call (3.2); a real project uses
`start using` on the sources under `<member>/src/`.

**Verify each one loaded** (the preflight does all of this in one paste):

```
put sxVersion()          -- sodiumxt, e.g. "SodiumXT 0.1.0 (libsodium 1.0.22)"
put btStartSession()     -- torrentxt: a handle > 0. Then btStopSession it.
put enLibraryVersion()   -- enetxt
put dcLibraryVersion()   -- datachannelxt
put oxVersion()          -- onionxt (after start using, or in a carrying demo)
put cxKeccak256Len()     -- coinxt: prints 32
put b2Version()          -- box2dxt: prints the shim ABI, 4
```

`cxCheckABI` is declared `returns nothing`, so `put cxCheckABI()` proves nothing:
call it as a COMMAND, where silence is the pass and it THROWS on skew. `handler
not found` means the extension is not installed or not loaded: fix it first.

### 2.3 Tor: the daemon and the exact torrc

onionxt talks to a LOCALLY running tor; it does not embed, ship or (by default)
launch one. **tor opens SOCKS by default but never a control port unless asked**
(dialling out works against a stock tor; publishing a service and bootstrap events
do not), and **Tor Browser exposes no control port** (SOCKS `9150`; control `9151`
only if you enable it). The bring-up `torrc`, verbatim:

```
SocksPort 9050
ControlPort 9051
CookieAuthentication 1
```

Or as flags: `tor --ControlPort 9051 --CookieAuthentication 1`. `torrc` lives at
`/etc/tor/torrc` (Linux), `/opt/homebrew/etc/tor/torrc` (macOS Homebrew; Intel
`/usr/local/etc/tor/torrc`) or `%APPDATA%\tor\torrc` (Windows). Restart tor and
confirm the proof line in its log:

```
[notice] Opening Control listener on 127.0.0.1:9051
```

Prefer cookie auth over `HashedControlPassword` (tor writes the cookie; onionxt
reads it). Match the app ports: system tor 9050/9051; Tor Browser 9150/9151 only
if you enabled control.

### 2.4 coinxt

Nothing to build: all five libraries are committed at ABI 7 (44 `cnx_*`
exports). A local rebuild is `cd coinxt && sh native/build.sh pack` (a cross
build names its target: `pack x86-linux`). From `coinxt/`,
`python3 tools/package-extension.py --assemble` stages the package,
`--refresh-manifest` records a newly packed platform, and
`--lib <path> --platform-id universal-mac` installs a library built elsewhere and
REFUSES one missing any `cnx_*` export. Details: `coinxt/CLAUDE.md`.

---

## 3. The run order

### 3.1 The paste-and-reopen procedure (every stack)

Every selftest and demo is a single stack script that builds its own UI:

1. `File > New Mainstack` (a one-card stack).
2. `Object > Stack Script`.
3. Copy ALL of the `.livecodescript` file from a text editor, paste it into the
   stack script, and Apply.
4. **Close the stack window, then reopen it.** Reopening fires `openStack`, which
   builds the UI and starts the run; nothing happens until you do. (Or, from the
   message box: `send "openStack" to this stack`.)
5. When done, **close the window** so `closeStack` runs the clean shutdown
   (sessions flushed, hosts destroyed, `dcCleanup` / `enDeinitialize` /
   `btStopSession`).

**The suite paste's window is a board** (D-23, 2026-09-24). Its build, boot check,
Run all and Copy results ran on an engine on 2026-09-24, and a second Run all in
one launch on 2026-09-25 (Linux, row 48). A row's Run, Show, the
filters and the pills' look are "verified statically; needs an OXT pass" (row 48). It still builds itself and runs everything on open
(step 4). Down the left, one row per member of `tools/member-registry.py` that has an
in-engine harness, plus a cross-member row: a pill (`OK`, `N FAILED`, `skipped`, `absent`, `unavailable` for
torrentxt, `running...` while a loopback is live, `not run` outside the run's
scope; a finished row that counted nothing reads `nothing ran`, a defect), its
pass / fail / skip counts, **Run** (that member alone, end to end: the probe, its
sections, teardown and a summary) and **Show** (only the lines its row counted).
The members with no in-engine harness (nocloud, box3dxt, render3dxt, xlsxt,
curlxt, audioxt, pdfxt, oscxt, midixt and artnetxt when this was
written) have no row: since
2026-11-21 they are names in a band under the rows, whose caption says their
tests run headlessly in the gates (the band was drawn on the Linux engine that
day, section 8). Across the top,
**Run all** (the old Re-run: everything, and the only run that is the suite
record) and **Copy results**. Over the report, **All**, **Failures**, **Skips** and
**Boot check** (the window's own boot self-check, never counted in the totals).
The filters change only what the pane shows; Copy results always copies the whole
report (4.1). A row's Run is refused while a run is live (5.1.1).

**Never `File > Open Stack` a `.livecodescript` file:** a script-only stack opened
from disk does not build its GUI (engine note 5.5). Two harnesses are functions:
put the script where its handlers are in scope (a stack script, or a script-only
stack you `start using`) and call `put sxSelfTest()`
(`sodiumxt/examples/sodium-tests.livecodescript`) or `put oxSelfTest()`
(`onionxt/examples/onionxt-tests.livecodescript`).

### 3.2 Order of play

**Before the session, headless, on a dev machine.** After the last
regeneration of the paste, run `python3 tools/test-suite-ui-boot.py --full`,
then `python3 tools/check-suite-ui-boot.py --full` (work plan suite-wide #14,
closed 2026-09-26). The second delivers the paste ritual (3.1: close, reopen,
close) to the whole generated paste through the family interpreter, every
native absent, lets Run all run to its end through the pump, and fails BY NAME
on a section that throws or that the interpreter refuses (section, row,
handler, line), rows that do not add up to the totals, a report that ends in
`RUN NOT FINISHED`, a red boot self-check or a teardown that never ran. It
prints the per-row table that run produced: the interpreter's run, NOT an
engine record. It runs no present-extension path, settles logic and not
parsing, and upgrades no label. It takes minutes, not seconds, so it is not in
the per-push gate set; the gate's docstring has the measured cost.

**The preflight first.** `tests/preflight.livecodescript` answers "can this
machine run the pass at all?" in one paste. `tools/build-preflight.py` generates
it and READS the expected ABIs from the C shims (sodiumxt 10, torrentxt 11,
enetxt 2, datachannelxt 1, coinxt 7, box2dxt 4), so nothing is retyped on a bump.
Only Box2Dxt reports the number it FOUND; the other five guards are private and
throw without exposing it, so their rows are a three-way verdict: LOADED / NOT
INSTALLED / ABI SKEW. A SKIP means not installed, not a defect; an ABI SKEW is the
defect it saves a session over. It ran green on its first outing, 2026-08-17
(Windows), and on its first Linux run, 2026-09-26, whose report also carried the
OXT version (`9.7.0-dp-1`) and three library versions, and on Windows that
evening at the current ABIs (OXT `9.6.3`, `libsodium 1.0.22`; section 8). No
recorded run has shown a SKEW, NOT INSTALLED or UNCLASSIFIED row.

**Then the suite paste**, `tests/suite-selftest.livecodescript`. It carries TEN
folded harnesses (sodiumxt, onionxt, coinxt, torrentxt, the sync halves of enetxt
and datachannelxt, nostrxt, riptide, box2dxt with the b2k Kit, holde-em) plus the
embedded script layers (coinxt, onionxt, riptide, the b2k Kit, nostrxt); an
absent member SKIPs. Since D-23 its window is the board described in 3.1, with a
Run per member. By design it does NOT fold the ENet/DataChannel async
loopbacks (S1 item 6) or holde-em's live game (unreachable by
`tools/check-suite-selftest.py` check 7d; S1 items 2 and 4). It is BREADTH; the
per-member harnesses are depth. ONE compile error takes the whole paste down
(43,366 lines, about 2 MB, on 2026-09-23). A layer-probe FAIL means the paste is
damaged: re-copy the whole file; a stale `start using` copy of a layer is
shadowed for the harness's own calls. **Coverage:** run
`python3 tools/check-suite-coverage.py`, never transcribe it. It read 864/878 on
2026-09-23, when the 14 exemptions were all onionxt's (9 engine socket events, 2
watchdogs, 3 live-daemon); on 2026-09-24 the 3 live-daemon ones (`oxLaunchTor`,
`oxStopTor`, `oxTransportDial`) retired to offline harness calls on their refusal
paths, leaving the 11 only an engine can reach. The
box2dxt row measures the Kit, not the raw `b2*` binding; holde-em's row is
advisory and not summed.

**Getting the paste onto the engine.** You never need Python on the OXT machine:
the suite paste and the preflight are generated and committed, each generator's
`--check` in the gate set keeps them fresh, and the demos carry their generated
regions the same way (`tools/sync-demo-embeds.py`,
`box2dxt/tools/sync-embedded-kit.py`). Three ways: (1) `git pull`; (2) the
`suite-selftest` artifact of any `suite gates` CI run (the paste, the coverage
report and this runbook; needs a GitHub login); (3) let OXT fetch it, from the
message box, then close and reopen the stack (3.1). The line names the stack
`xTalkSuiteSelfTest`: the name the script's own first line declares, and the one
`start-here.livecodescript` gives the stack it builds, which is how the launcher
recognises the paste as the open session holder. Name your one-card stack that
first (or put its own name in the quotes):

```
set the script of stack "xTalkSuiteSelfTest" to \
   URL "https://raw.githubusercontent.com/SethMorrowSoftware/xtalk-suite/main/tests/suite-selftest.livecodescript"
```

GitHub needs TLS 1.2+, so an old SSL build fails the fetch (a fetch problem, not
a harness problem). Pin a commit sha in place of `main` to reproduce a run.

**The standalone harnesses, for depth**, in order: `put sxSelfTest()` (no I/O;
everything composes sodiumxt, so a failure here invalidates the rest);
`enetxt/tests/enet-selftest.livecodescript` (loopback UDP, the fastest detector of
blocked loopback, 5.5); `datachannelxt/tests/datachannel-selftest.livecodescript`
(two WebRTC peers in one process); `torrentxt/tests/torrent-selftest.livecodescript`
(nothing else torrent-flavoured open, 5.1; 4.4); `put oxSelfTest()` (pure, offline,
tears down live state, 5.6); `coinxt/tests/coin-selftest.livecodescript` (4.6);
`box2dxt/examples/box2dxt-selftest.livecodescript` (card hooks: click RUN ALL
TESTS); holde-em's `heRunSelftest` (S1 item 2).

**The demos print their own record.** Fifteen stacks (the count
`tools/check-demo-selfcheck-drift.py` prints) run a boot self-check on open and
print a block into their own log, from `== boot self-check (nothing is hosted,
connected, or bound) ==` to the `n passed, m failed, k skipped` count line. **No
count line means the run is not finished** (the delayed-write probe lands 400 ms
in). An absent extension SKIPs, never FAILs; every observed value prints beside
its assertion; the status line paints red only on failure. Where it prints:
`onionxt-demo` in the About tab's `about:testlog`; the onion-httpd spike in
`demo:out`; `riptide-social` in the Feed card's `raIdOut`; `datachannel-loopback`
in the A-side log; every other adopter in its one log. Not adopters (record a
human judgement): `coinxt-demo`, `sodium-demo` and the five box2dxt games.

**The closing pass**, `tests/suite-closing-pass.livecodescript`: one stack for the
remaining multi-resource legs, each section printing PASS lines. A (dc local
async) closed 2026-08-15: skip it. B enet chat, C seed/leech plus resume across
an OXT restart, D rp1 chat over a DHT rendezvous and E dc chat signalled over the
real DHT need two machines (S3 item 1); F, Mode B plus the onion echo, needs one
machine and a tor binary (S2 item 2). It carries the ox* layer (install sodiumxt,
torrentxt, enetxt and datachannelxt on each machine) and takes THE torrent session
(5.1). Its header still counts "seven" live-Tor handlers; three remain. Since
2026-09-26 it gives back only the transport holds it took (work plan suite-wide
#20, closed): leg B's `enInitialize` and legs A and E's `dcInit` are counted
(`cpEnInit`, `cpDcInit`), `closeStack` gives back exactly that count (it called
`enDeinitialize` bare, leg B run or not, and `dcCleanup` on a flag a refused
`dcInit` set too), a second Host press is refused before it takes a hold, and a
refused init counts none. Verified statically and in the headless model
(`tools/check-transport-holds.py`); needs an OXT pass: record that closing this
stack beside another live ENet window (the suite paste's cross row, a chat demo)
leaves that window's hosts alone. `dcCleanup` still ends every DataChannel peer in
the process (datachannelxt's shim), so keep other DataChannel stacks closed while
legs A or E hold one.

---

## 4. What to record

### 4.1 How to copy a result back

- **Demos:** select the boot self-check block in the demo's log and copy it.
- **The suite paste, the preflight and the self-building selftests:** click
  **Copy results**: line 1 is `passed / failed / skipped / total`, a blank line,
  then every per-check line. On the suite paste it copies the whole report
  whatever the filter shows, and **the record is a Run all, copied after its
  summary** (4.1.1). A row's Run makes a one-member report that says `Scope:` at
  its top and again in its summary: it is never the record. On an older paste
  whose first copied line is not a count, click the selftest window so it is the
  default stack and run:

  ```
  set the clipboardData["text"] to (the text of field "stSummary" of this stack) & \
     return & (the text of field "stResults" of this stack)
  ```

- **Function harnesses** (`sxSelfTest()`, `oxSelfTest()`): copy the message box.

Copy the FULL text, not the count: the per-check lines let a failure be diagnosed
without a second session. With every result record the **OXT version, OS and
architecture, the date, and which extensions were loaded** (this cycle, also which
DLL/`.so` row). A result with no environment cannot become a claim.

#### 4.1.1 Wait for the `summary` section

The suite paste's Run all (and enetxt's and datachannelxt's own harnesses) ends
with two live loopbacks on a 33 ms timer chain with a 40-second deadline
(`kStDeadlineMs`). A row's Run starts only the loopback its scope uses (enetxt's,
datachannelxt's, or both for the cross-member row); every other row reaches its
teardown and summary on the next tick. The report re-renders every tick, so
mid-run it simply STOPS growing and reads like a hang. Until `stReportDone` it
ends with this trailer, which `Copy results` carries and announces:

```
      RUN NOT FINISHED - this is NOT the end of the report.
      An async section is still running. Wait for the SUMMARY
      section at the bottom, then Copy.
```

**The run is over when the last section is `summary`.** On 2026-08-19 a fully
green Windows run was copied early and ended inside `CROSS: the 60000-byte budget
both transports share`. The async half is the last ~27 checks and the only part
that takes wall-clock time.

Since D-23 the suite paste's window boot self-check sits just above the summary,
uncounted, every line prefixed `[boot] `. The summary then prints the scope, each
row's passed / failed / skipped (copy those for the tick sheet rather than reading
the pills), a line saying the rows account for every counted check (a FAIL only
when they do not), and the boot verdict; the status line reads `Finished (...)` at
the same moment.

### 4.2 datachannelxt

A green standalone re-run needs no label work (the async loopback closed
2026-08-15): tick it; this cycle it is also the first standalone run on the
2026-09-12 binaries. Open: rows 6 (leg E, the DHT chat), 37
(`datachannel-loopback`) and 40. Leave `datachannelxt/CLAUDE.md`'s rule about not
claiming unobserved behaviour alone: it is policy, not a label.

### 4.3 enetxt

A green standalone re-run needs no label work for the async loopback (closed
2026-08-13). It ran green on Windows on 2026-09-26 (68/0/0, its async loopback
complete, no `RUN NOT FINISHED` trailer; section 8): the first standalone run
on a recorded platform, and presumably the first since the `sEnPolling` rename
and on the 2026-09-12 binaries (which version of the harness and which DLL are
not stated). It DOES carry one label:
the counted holds of 2026-09-26 (enetxt `CLAUDE.md` gotcha 7; verified
statically and headlessly; needs an OXT pass). Copy back the teardown's note
line ("one enDeinitialize for each of this run's 2 counted enInitialize calls,
and no more") and the no-op leg's line, PASS with no other ENet window open and
SKIP beside one; then close it, or press Re-run, beside another ENet window (the
suite paste mid-run, a chat demo) and record that window's hosts surviving. The
chat demos' one-hold stop (gotcha 7, 2026-09-27) is the same check from their
side: close one beside another ENet window. Open: rows 6 (leg B, the LAN chat
demo) and 39.

### 4.4 torrentxt

A pass is `torrent-selftest` green at 106 checks (101 until the 2026-09-24 BEP44
size-boundary rows: 996 raw bytes accepted and 997 refused by `btDhtPutImmutable`
and `btDhtPutMutable`, which FAIL on a binary older than the 2026-09-12 dispatch,
so a red row there names the binary, not the harness), specifically the signed-puts
section: `btDhtBep44SignBuf` determinism, `btDhtPutSigned`, `btDhtGetPeers`,
`btAddInfohash`, `btMapPort` / `btUnmapPort` handling "no mapper", and
`btRp1Enable` / `btRp1SetToken` / `btRp1Send` / `btRp1Poll` handling "no peer".
It deliberately does NOT prove async DHT/tracker results, a real rp1 exchange, or
the positive paths of `btMoveStorage` and `btRemoveTorrent`-with-delete (row 45):
do not record those as passed. Copy the full `stResults`. The 2026-09-12
binaries' first green run on Windows (2026-09-24, in the suite paste, 106/106)
was also the first RECORDED engine run of libtorrent 2.1.1 there and of
`load_torrent_buffer` (both `btAddTorrentFile` forms), on the `x86_64-win32`
DLL (a 64-bit OXT, by the maintainer's account given 2026-09-26); 106/106
again on 2026-09-25 on that machine, the same DLL by inference (section 8). The
Windows DLLs have carried 2.1.1 since 2026-08-27, and that day's paste
recorded neither its platform nor its binaries. Linux followed on 2026-09-25
(the suite paste, 106/106, the 996-byte caps and both `btAddTorrentFile` forms
included), on the 2026-09-12
`x86_64-linux` build by the maintainer's account (64-bit, "the latest builds";
the caps agree, since no committed Linux build before it carries them), its
libtorrent version not printed (the tree pins 2.0.11 for Linux). The 32-bit
libraries, `x86-win32` and `x86-linux` (row 47), are still owed.

### 4.5 sodiumxt

`put sxSelfTest()` or the suite paste's section: 106 checks at ABI 10, SHA3,
ristretto and ChaCha20 included. Record `put sxVersion()` (libsodium 1.0.22 on
Windows, 1.0.20 elsewhere; the Linux preflight of 2026-09-26 read `SodiumXT
0.1.0 (libsodium 1.0.20)`, and the Windows preflight the same evening
`SodiumXT 0.1.0 (libsodium 1.0.22)`, section 8). The Windows re-proof is row
23: the 64-bit DLL has run (2026-09-24 to 2026-09-26) and read its version;
the 32-bit DLL has not run.

### 4.6 coinxt

- The address checks are the BIPs' own examples: `cxBtcAddressP2WPKH` of G must
  equal `bc1qw508d6qejxtdg4y5r3zarvary0c5xw7kv8f3t4` (BIP-173) and
  `cxBtcAddressP2TR` of x-only G must equal
  `bc1p0xlxvlhemja6c4dqv22uapctqupfhlxm9h8z3k2e72q4k9hcz7vqzk5jj0` (BIP-350).
- The script logic executes headlessly on every push, so a failure here is more
  likely a PARSER difference than arithmetic: record the exact line.
- If anything fails, read the phase-4 sections first: the test mnemonic walks
  `m/44'/0'/0'/0/0`, `m/84'/0'/0'/0/0` and `m/44'/60'/0'/0/0`, and a mis-derived
  path still looks like a valid address.
- `handler not found` in phase 3+ while earlier sections pass: the paste is
  truncated; re-copy it.
- `cxBtcAddressP2TR` deliberately does NOT tweak; `cxBtcAddressP2TRFromInternal`
  is the BIP-341 path.
- `cxCheckABI` throwing "ABI mismatch" means the package and its library came from
  different commits: reinstall. ABI 7's new surface is row Q.
- Settled 2026-08-08, do not re-litigate: the five `.lcb` FFI questions were all
  answered on the side the code assumed; neither fallback (`CUInt`, `optional
  Pointer`) was needed.

### 4.7 onionxt (rows 4 and 5)

- **`oxSelfTest()`** needs no daemon; with sodiumxt absent its ABI-6 section
  SKIPs, a legitimate recorded outcome, not a pass.
- **Mode B (row 4):** `oxLaunchTor` writes its torrc, starts the process, and the
  control port becomes connectable. Record `the processId`, whether tor
  bootstrapped (read it through the control port: OnionXT has no stdout capture,
  so "Bootstrapped 100%" on stdout cannot be recorded through it; since 2026-09-24
  tor logs to `<data dir>/onionxt-tor.log`, where that line can be read by hand),
  what `oxLaunchTor` returned (empty, or the `"OnionXT: ..."` reason its result
  checks now give), whether the child exits cleanly on shutdown, and which ports
  (5.3.1).
- **Quick Share over Tor (row 5):** a file's bytes cross an onion stream with
  **no torrent created and no DHT call**, both ends see the transfer complete,
  and folder-serving renders in Tor Browser. Tick the specific
  `docs/ONIONXT-INTEGRATION-PLAN.md` 12.3 items you exercised, never the register
  as a whole.

### 4.8 The suite summary

Once the member labels are updated, the last edit is the root `README.md` status
matrix, in the same follow-up pass, so the front door never claims more than the
members.

### 4.9 nostrxt (row 34)

The core's folded run is engine-proven (274/0/2, 2026-08-24). Copy the suite
paste's `NostrXT` line and any red lines into `nostrxt/CLAUDE.md`, with: the
NIP-44 seam verdict lines (against ABI 10+, "the official encrypt_decrypt vector
decrypts" and "and re-encrypts byte-identically"; against an older SodiumXT, the
fail-closed pair); the event C UTF-8 line (a FAIL is an engine-notes finding, not
a nostrxt bug to patch around); and which sections SKIPped and why (CoinXT absent
vs the relay layer absent). Those counts meet the measured floor at
`stMergeReturned "NostrXT"` in `tests/suite-selftest.core.livecodescript` (set
2026-09-24: 278 attempted with CoinXT, 253 without, derived at that call site). A
green run in the 2026-08-24 configuration now reads 277 passed, 0 failed, 2 skipped
(279 attempted: the 276 of that run plus the 2026-09-09 fix's three pins). A floor
FAIL on an otherwise green run means the derivation there is stale: re-derive it,
never lower it to fit. The TLS result, WHATEVER it is, goes to engine note 6.8.

---

## 5. Known traps

Each of these has already cost someone a debugging round.

### 5.1 Only ONE torrentxt session per OXT process

Close every other torrent-flavoured stack before `torrent-selftest` (its header
says so) and run one demo per OXT instance; for a two-party test use two machines,
not two windows. The suite paste holds THE session for the length of a run: its
probe takes it and its teardown releases it (the teardown section asserts
`btStopSession released THE session`), so a paste whose run has finished holds
none. Close its window before `torrent-selftest` all the same: a Run all or a
row's Run started while another stack holds the session cannot take it. It fails
soft that way: its torrent sections SKIP with a note.

#### 5.1.1 RESTART OXT BEFORE EVERY torrent-bearing PASTE

The one-session latch lives in the C shim, and its only key is the integer handle
`btStartSession` returned. TorrentXT exports nothing that enumerates or releases a
session (`live_session_count()` is a C++ test hook, not FFI), and the harness
keeps the handle in a script local, so **re-pasting or editing the stack script**
clears the local while the C-side session runs on, orphaned for the rest of that
engine launch. (A run that throws no longer strands it: every synchronous section,
folded harness and `stProbe` is contained, `suPump`'s poll blocks and render are
each wrapped in try/catch so the run converges to teardown, and `stRun` releases
the session before clearing the handle, so `send "openStack"` is safe.) The next
run reports `TorrentXT: ABSENT - TorrentXT is installed but a session is already
live in this process ...`, and **the only remedy is to quit and relaunch OXT.** Do
NOT hunt for a handle: they are `(generation << 16) | slot`, so the first is
`65536` and a search finds it at once - and if the owner is a real client stack,
`btStopSession` pauses it, flushes its resume data and joins its threads out from
under it. So:

1. **Quit and relaunch OXT before every paste** of the suite paste,
   `torrent-selftest` or any torrent-bearing stack: "I edited the script" means
   "I restart the engine". The other members tolerate a re-paste.
2. **Within one launch, re-run only from the window:** the Re-run button (on the
   suite paste, **Run all** or a row's **Run**), or by closing and reopening the
   window. Each runs `stCleanup` first. A row's Run is refused while a run is
   live (the status line says so): wait for the summary, or press Run all, which
   stops everything and starts over.
3. **If a run dies with an error dialog, click Re-run (Run all on the suite
   paste) BEFORE you touch the script.**

TorrentXT's absence also silently drops `CROSS: one seed, one identity` and
`CROSS: SodiumXT signs a BEP44 item TorrentXT accepts`; it cost the 2026-08-09
pass 85 checks.

### 5.2 A stack must be CLOSED and REOPENED

Pasting is not running: `openStack` builds the UI and starts the run. If nothing
happens after a paste, you skipped 3.1 step 4. `send "openStack" to this stack` is
safe; recompiling the script is the one loss path (5.1.1).

### 5.3 Tor Browser exposes no control port

Use a system tor on `127.0.0.1:9051`, or Tor Browser on `9151` with the port
explicitly enabled. A refused control connection (`Error 10061` /
`WSAECONNREFUSED` / "connection refused") means nothing is listening there, not
an onionxt bug. Confirm the `Opening Control listener` line before blaming script.

### 5.3.1 Mode B collides with the daemon you already run

`oxLaunchTor` defaults to SocksPort 9050 / ControlPort 9051, the ports a system
tor holds, so with S2's daemon up a second tor binds nothing and starts and dies.
It reads like "Mode B is broken"; it is a port collision. Two ways through, the
first better: **pass explicit high ports**, `oxLaunchTor tPath, tDir, 9250, 9251`
(both daemons coexist, Mode A stays up for the other S2 items, `oxLaunchTor` sets
the socks/control ports for the rest of the API, and the port arguments are proven
to marshal); or **stop the system daemon**, run leg F alone, then restart it.
Record WHICH: "Mode B on 9250/9251 beside a running system tor" and "Mode B on
9050/9051 with the system daemon stopped" are different claims, and only the
first proves the ports are honoured.

### 5.4 An ephemeral ADD_ONION service dies with its control connection

A control-socket drop un-publishes the service while its descriptor lingers about
three hours, so a later visit fails at rendezvous with `Unable to find any hidden
service associated identity key` (an empty browser response). onionxt passes
`Flags=Detach` by default, and teardown still `DEL_ONION`s. If an onion "works and
then does not", check whether the control connection dropped; always test a
FRESHLY published address.

Bind errors: `accept connections on port` sets `the result`. `Error 10013`
(`WSAEACCES`: Hyper-V / WSL2 / Docker reserve TCP ranges, often including 8080;
list them with an admin `netsh int ipv4 show excludedportrange protocol=tcp`) or
`Error 10048` (`WSAEADDRINUSE`): pick another LOCAL port such as 8090 or 9099, and
leave the VIRTUAL port at 80.

### 5.5 A live loopback that stalls: a blocked UDP loopback, or the paste's pump

The enet and dc loopbacks run over UDP on this machine (enet on 127.0.0.1); a
machine or security agent that blocks all UDP fails them (the dc harness fails
with a note rather than hanging). The independent test is each transport's own
loopback on that machine: `enetxt/tests/enet-selftest.livecodescript` (port
27098) and `datachannelxt/examples/datachannel-loopback.livecodescript`. If they
stall too, it is the machine (or the platform: record which), an **environment**
failure, distinct from a binding failure. If they complete, the paste's
loopbacks fail where the members' own do not, and that is a defect in the paste.

**The Windows machine, 2026-09-24 to 09-26: the paste's defect, not the
machine's.** The paste's two loopbacks stalled there in every D-23 paste run on
record, six (three on 2026-09-24, one on 09-25 and two on 09-26, section 8),
always enet in `connecting` and dc in `opening` at the 40 s deadline, while the
same loopback code completed on Linux (2026-09-25 and twice on 09-26, section 8).
(The 2026-08-27 stall, recorded as blocked UDP, has no machine or phase on the
record; the Windows pastes of 2026-08-20 and 2026-08-24, before the D-23 board,
ran with no failure, 08-20's loopbacks included.) On 2026-09-26 the independent
test ran on that Windows machine (the same machine as 2026-09-24 and 09-25, by
the maintainer's account): `enet-selftest` went 68/0/0 with its async loopback
section complete (connect, hello, echo, broadcast, the binary payload
byte-for-byte, disconnect: OBSERVED in its report), and the DataChannel loopback
demo "seems to work as intended", by the maintainer's account (no report; what
row 37 asks of it, connected and open on both sides and chat in both panes, was
not itemised). By this section's own criterion, the paste's loopbacks failed
where the members' own did not.

**The diagnosis, INFERRED** (the evidence chain; the core's THE PUMP'S CLOCK
comment above `suPump` has it too):

1. The pump judged the stall on its first tick or its second. enetxt's shim
   services a host only inside `enPoll`, so over a UDP loopback that works
   (`enet-selftest`'s did, on that machine) the client sees the connect on its
   second poll and the server on its third (the client's CONNECT goes out on
   the first, the VERIFY comes back on the second, the server sees the ACK on
   the third). Both reports lack the line the client's second poll writes
   ("enet client sees the handle enConnect gave it"), and ENet never left
   `connecting`.
2. That tick came MORE than 40 s after the deadline was armed. The first
   2026-09-26 run was the one `openStack` started (the maintainer's account, and
   box2dxt's joint handles), and its summary said the boot self-check's delayed
   probe "had not fired yet". `suScRun` arms that probe (due in 400 ms) after
   `stRun` has armed the pump (due in 33 ms), and the engine keeps its pending
   messages sorted by due time and delivers the earliest due one per pass
   (LiveCode's develop-9.6 `uidc.cpp`, `doaddmessage` and `handlepending`:
   DOCUMENTED from the source, never observed), so the pump reached its summary
   on a tick due before the probe, with the deadline already past.
3. The deadline was armed in `stRun` BEFORE the arm-time render of the whole
   report (about 3350 lines into field `stResults`), `suSyncDone`'s paints, the
   rest of `openStack` and the window's first layout, and the pump then
   re-rendered the whole report on every 33 ms tick; and the old pump judged
   a tick AFTER its polls. Anything among those, or in the first tick's own
   polls, that took 40 s failed both loopbacks after a poll or two, long
   before either could finish. The second 2026-09-26 run, the launch's second
   Run all (the maintainer's account), had no boot probe of its own (its boot
   block is the launch's, the probe long fired) and ran on a window already
   open, and it stalled the same way, so the window's first layout alone cannot
   explain it; the arm-time render and the per-tick renders, timers queued
   ahead of the pump, or a slow poll inside the first tick, can.
4. WHAT takes the time on Windows is NOT KNOWN: the arm-time render,
   `suSyncDone`'s paints, the window's first layout on open, timers queued
   ahead of the pump, and a slow native poll are the candidates. One fact
   narrows them without settling it: before the D-23 board the Windows pastes
   re-rendered a report on every tick and their loopbacks completed (1,982
   checks on 2026-08-20, both loopbacks recorded; 2,376 on 2026-08-24 with no
   failure and every extension loaded, so its DataChannel loopback completed
   and its ENet one too unless its one skip nostrxt does not account for was a
   held port: INFERRED).
   What changed on the way to a tick since then is where to look: the board
   (its window and results field, the boot self-check, `suSyncDone`, a report
   of some 2,900 checks) and, at the same time, the DLLs (the 2026-09-12
   `x86_64-win32` builds first met an engine with the D-23 board on
   2026-09-24; `enet-selftest` clears the ENet one, this section's own test,
   and the DataChannel one only by the maintainer's account of its demo). The
   notes below measure each.

**The fix (2026-09-27; verified statically and in the headless boot model;
RAN on Windows 2026-11-14, below):** the deadline starts at the pump's FIRST tick;
a loopback is judged stalled only once the deadline has passed AND the pump has
serviced it `kStMinTicks` times, or once `kStCeilingMs` has passed from that
tick whatever the count, so a run always ends; the pump renders nothing of the
report while a loopback is live (the rows' pills and the status line carry the
progress, the Failures and Skips views stay live, and the report is written
when the pump is armed and again at the finish, never on a live tick; Copy
results mid-run still copies it from the variable with its RUN NOT FINISHED
trailer); and a stall note now gives the ticks and the time and names both
causes. `tools/check-suite-ui-boot.py`'s Windows-stall scenario
reproduces the 2026-09-26 report on the old core (both loopbacks FAIL in
`connecting` and `opening` on the first tick, the probe not fired) when a
render of the report costs 45 s, and completes both on the new one;
`check-suite-selftest.py` check 19 holds the deadline to the pump and the
report out of a live tick. The standalone `enet-selftest` and
`datachannel-selftest` keep the old shape (the deadline armed before a render
every tick) at a report of about seventy lines; `enet-selftest`'s completed on
that Windows machine on 2026-09-26.

**What the next Windows run must read back.** On every run that arms a live
loopback the report carries an UNCOUNTED section just after the loopbacks, "the
loopbacks' pump: where the time went": the arm-time render's ms (and the
report's line count), `suSyncDone`'s ms, the ms from arming the pump to its
first tick (on open split into the boot self-check's share and the engine's
own: the window's first layout and redraw, and timers due first), the timers
queued at the arm and at the first tick, the serviced ticks, the pump's total
ms, the slowest tick and the longest wait between ticks, the slowest of each
part of a tick (enet's polls and events, datachannel's poll and events, the
board's paint), and each loopback's ending (its tick and time). Run all on
open, then Run all again in the same
launch, and copy each report back whole with Copy results: the first run's
split shows the window's first layout, the second's does not. If a loopback
still stalls, its note says after how many serviced ticks and how long, and
the section says where the time went.

**Read back 2026-11-14 (Windows, OXT-Beyond 0.2.8-dp.1; section 8).** Both
loopbacks COMPLETED in both runs, the on-open Run all and a second in the same
launch, so the fix holds on Windows. Where the time went, OBSERVED: the
arm-time render took 73 and 76 ms (3434 lines) and `suSyncDone` 13 and 302 ms;
inside a tick the polls took 1-2 ms and the board's paint about 300 ms; but the
pump's first tick came 48909 ms (on open; 3 ms of it the boot self-check) and
33782 ms (from the button) after it was armed, with 1342 and 964 other timers
queued at the arm (the IDE's `revIDEKeepTitleBarOnScreen`,
`ideMessageSend`, `positionOpenStacksButton` and the like). So on this machine
and IDE the delay was the engine's queue of timers due first, not a render and
not a native poll, and the old clock, armed before that gap, would have judged
both loopbacks stalled on their first tick, as the 2026-09-24 to 09-26 runs did
under OXT 9.6.3 (INFERRED for those runs: a different IDE, and whether the
same machine is not on the record). Once ticking, enet finished on tick 8 and
datachannel on tick 5, within 6.6 s.

### 5.6 onionxt's selftest tears down live state, on purpose

`oxSelfTest()` really calls `oxDisconnectControl` / `oxShutdown`, closing any open
control connection, streams or services: run it in a fresh session. It also
RESETS `oxSetSocksPort` / `oxSetControlPort` / `oxSetControlPassword` to their
defaults, so set ports AFTER it. The dispatch setters are restored to owner `me`,
status `onStatus`, no peer callback - what `onionxt-demo` sets in `preOpenStack` -
so running it from the demo's About tab leaves the demo working.

### 5.7 Give the DHT a few seconds

A new torrentxt session bootstraps into the swarm; "no peers" in the first seconds
is expected. Both peers must be online at the same time.

### 5.8 Bootstrap events fire only while bootstrapping

A tor already at 100% sends no `STATUS_CLIENT BOOTSTRAP` events; onionxt seeds its
progress from `GETINFO status/bootstrap-phase` on connect. A bar at 0 against a
bootstrapped daemon is cosmetic, not a hang.

---

## 6. If it fails

The goal: **one failure diagnosable without a second session.** Capture, every
time:

1. **The full result text,** not the count; the neighbours carry the context.
2. **The exact handler** from the failing line, with its arguments if shown.
3. **The last error, immediately:** `put sxLastError()`, `put btLastError()`,
   `put enLastError()`, `put dcLastError()`. onionxt has no `oxLastError`: capture
   `the result` ("OnionXT: ...") at the failure point. coinxt's handlers THROW
   ("CoinXT: cxSha256: ..."): wrap the call in `try` / `catch` and record the
   error verbatim.

   **The shim last-error cannot see the POLL PUMP.** A throw in the DRAIN
   (`dcPoll` / `enPoll`) or the DISPATCH is script-side and makes a demo go
   quiet. The pumps keep their own note (`dispatch of <name> failed: ...`,
   `dcPoll failed on drain #N: ...`, `enPoll failed on host ...`).
   `enet-lan-chat`'s `ecDashOnce` and `datachannel-dht-chat`'s `wxDashOnce` print
   it (`* event pump problem:` / `Event dispatch problem:`) and then CLEAR it, so
   **copy the demo's log line FIRST**. The fallback is `put dcPollLastError()` /
   `put enPollLastError()` (stack-script handlers: query with the demo as top
   stack); it is the PRIMARY query for `datachannel-loopback`, which reads the
   note only from its connect watchdog. `dcPollClearError` / `enPollClearError`
   reset it. Engine note 6.6 has the 2026-08-18 record.
4. **The environment:** OXT version, OS/arch, the loaded extensions and versions,
   and for Tor the daemon and ports.

Then: rule out the machine (5.5) and a second session (5.1); re-run once with the
Re-run button (Run all on the suite paste; non-reproduction is itself a finding);
and classify it as a bind failure ("would not load", "handler not found") or a
behaviour failure ("ran and returned the wrong bytes"), which route to different
fixes.

**ABI skew:** if handlers resolve but behave nonsensically, check that library and
binding are one ABI. The guards: `_checkABI()` (torrentxt, enetxt,
datachannelxt); `sPrepare()` (sodiumxt, on every `sx*` call: a skew throws
`SodiumXT ABI mismatch ... Reinstall the packaged extension.` and takes riptide
and onionxt's SHA3 / deterministic-onion / offline-address paths with it); the
public `cxCheckABI` (coinxt); `b2Version()` (box2dxt, which returns the number).

---

## 7. The tick sheet (open legs only)

Keys are the session items of the session plan; the row each one serves is in
brackets.

```
Environment: OXT ______  OS/arch ______  glibc ______  date ______
DLL/.so rows loaded (the 2026-09-12 set): ___________________________
(S2+) tor ControlPort 9051 + CookieAuthentication 1, log line seen ___

S1 [ ] 0 preflight (Linux, Windows ran 2026-09-26) ____/____/____ sxVersion ______
         layers: ox ___ cx ___ nx ___  engine version ______
         LOADED / NOT INSTALLED / ABI SKEW: SodiumXT ___ TorrentXT ___
         enetxt ___ DataChannelXT ___ CoinXT ___  Box2Dxt found ___ vs ___
   [ ] 1 suite paste ____/____/____ (summary reached ___)  sodiumxt ___
         torrentxt ___ onionxt ___ coinxt ___ enetxt ___ dc ___ nostrxt ___
         riptide ___ box2dxt v32 ___ holde-em v0.25.6/48 ___
         riptide probe 4, verbatim (#22; Linux, Windows read it 2026-09-26): ______
         board [48]: the pills look right after Run all ___
         Run: sodiumxt ___ torrentxt, twice ___ enetxt running... -> OK ___
         filters ___ a row's Show ___ Copy ___ old-stamp rebuild ___
         a pressed Run stays hilited? ___ the press arms the run? ___
   [ ] P 2^53 + 1 printed as ______  `or` with arithmetic: ERROR / printed ____
   [ ] Q tsp1 ___ Inspect FOUND: ___ sp line ___
   [ ] 3 riptide boot [35] ____/____/____ npub ___ "not sent" ___ RIPTAPP1 ___
         [37] quickshare ___ dht-channels ___
   [ ] 2 heRunSelftest RESULT ______ deal sections [14] ___
   [ ] 4 hotseat v0.25.6: hands ___ side pot ___ 6-seat exit [42] ___
   [ ] 5 [37] start-here ___ torrent-client ___ rp1-chat ___ onionxt-demo ___
         httpd spike ___ dc-loopback ___ coinxt-demo ___ sodium-demo ___
         nostrxt ndTests ___   [38] first open: demo ___ platformer ___
         slingshot ___ contraption ___ spike ___
         [38] platformer import + save ___ saved copy, no art folder ___
         [38] platformer build ms, R ____ flag ____ (browser open ____)
         one build per flag ___ win totals = 7 levels ___
         Cancel at the prompt: placeholder hero, L1 to L2 once ___
   [ ] 6 standalone datachannel-selftest ___ (enet-selftest: Windows, 2026-09-26)
   [ ] S nocloud web page [22] ______ sections 7-8 [46] ____ links 9 ____ web 10 ____
S2 [ ] 1 onionxt-demo live ___ B.12 [44] ______ httpd spike ___
   [ ] 2 leg F [4]: ports ____/____ processId ______ bootstrapped ___ exits ___
   [ ] 3 quickshare Tor ON [5]: no torrent ___ no DHT call ___ Tor Browser ___
   [ ] 4 #31 [21] ______
   [ ] 5 riptide serving [19]: page ___ prekey ___ dm accepted/refused ___
   [ ] 6 holde-em bring-up [20]: pill ___ invite ___ == oxServiceAddress ___
   [ ] 7 nocloud Tor half [22] ______
   [ ] 8 onionxt negative paths [44] ______   [ ] 9 round trip [44] ______
S3 [ ] 1 closing pass [6] B ____ C (restart ___) ____ D ____ E (pair ____) ____
   [ ] 2 riptide call [16]: CONNECTED ___ via ______ typing ___
   [ ] 3 riptide mesh [17]: welcome ___ draft converges ___ stranger ___
   [ ] 4 holde-em 2d [18]: machines ___ seats ___ receipts ___ overlay ___
   [ ] 5 holde-em 2e [28] ______
   [ ] 6 [6] enet-lan-chat ___ dc-dht-chat ___ dht-channels / rp1-chat ___
   [ ] 7 [41] faststart below 100% ___ phase-6 steps 7-8 ___
S4 [ ] 1 #32 [21] ______ byte-compare ___   [ ] 2 #33 [21] ______ capture ___
   [ ] 3 Model C gate [5]: sha256 ___ capture ___ passphrase ___ downgrade ___
   [ ] 4 riptide finishing [19]: accepted ___ proven sender ___ zero bt* ___
   [ ] 5 holde-em 2f exit [20] ______
S5 [ ] [23] sodiumxt MSVC DLLs: x86-win32 ___ its libsodium ____
   [ ] [47] x86-win32: torrentxt ___ coinxt ___ x86-linux: sodiumxt ___ torrentxt ___
   [ ] [24] Mac arm64 ___ Intel ___: preflight ___ paste ______ b2Version ___
            first-load / Gatekeeper behaviour ______
   [ ] [38] R1 spike verdicts: Linux ______ Mac ______
NET[ ] [34] nostrxt: EVENT verify ___ EOSE ___ NOTICE ___ CLOSED ___ NIP-42 ___
            bad certificate REFUSED / FAILS OPEN ___  ws:// local relay ___
   [ ] [41] riptide phase 8 live ______
   [ ] [43] coinxt: P2WPKH ___ EIP-1559 ___ EIP-155 ___ wallet ____ Core ____
   [ ] [45] torrentxt: ISO magnet ___ move ___ remove+delete ___ install ___
   [ ] [39] enet-internet-chat ____  [ ] [40] dc two-network ____ browser ____
   [ ] [42] holde-em oracle round (3M + tor) ______
AFTER  [ ] result text saved, each with its environment
       [ ] one label pass: member ledgers and labels first, root README last
```

---

## After the pass

Every result becomes a documentation edit, in ONE follow-up pass: members first
(a row in the member's `CLAUDE.md` evidence ledger, then the labels its row here
names), the root `README.md` LAST, so the front door never claims more than the
members. Anything not observed stays "verified statically; needs an OXT pass"
("+ live-Tor pass" for Tor). A leg that closes leaves this runbook: one line in
section 8, and out of 1.2, the session tables and the tick sheet. A partial pass
honestly recorded is worth more than a full pass generously described. Before
adding a question here, grep the carried lesson books: an engine session is the
most expensive way to learn something already written down (the `itemDelimiter`
question was withdrawn on 2026-08-08 because `coinxt/templates/CLAUDE.md` rule 5
answered it). A book's answer is still a claim until a dated run backs it: the
2026-09-24 probe answered that question the other way (engine note 2.3).

---

## 8. Engine record (closed)

One line per dated record, so a closed row stays findable here while the member
ledgers change. Full records: each member's `CLAUDE.md`, and
`docs/OXT-ENGINE-NOTES.md` for engine behaviour. "Not recorded" means the pasted
results carried no platform.

| Date | Engine / platform | What ran | Result |
|---|---|---|---|
| before 2026-08-08 (undated here) | OXT + a live tor | onionxt bring-up | the live-Tor core confirmed: SOCKS dial, SAFECOOKIE, ADD_ONION with Detach, inbound accept, streams both ways, events; the `oxh*` hosting layer rendered in Tor Browser (`onionxt/CLAUDE.md`) |
| 2026-08-07 | not recorded | `enet-selftest` standalone | green, all tests pass |
| 2026-08-08 | not recorded | first suite paste, all six members | green, zero failures, no skips. Closed row 1 (datachannelxt's first engine evidence: a live loopback negotiated, byte-exact round trip, the -4 refusal at 60001 bytes, a cap-sized payload, `dcCleanup`) and row 2 (coinxt phase 1: binds resolve, ABI guard, `UIntSize` as a return type, an empty `Data` through `MCDataGetBytePtr`, vectors byte-exact) |
| 2026-08-09 | not recorded | suite paste | the `dcCleanup()` statement call failed the whole compile (engine note 3.3); a lost torrent session cost 85 checks and both CROSS BEP44 sections (trap 5.1.1) |
| 2026-08-10 | not recorded | folded deep harnesses | 454 member checks, 1 red: coinxt 205/206, `cxHdDerivePath` "m/" fail-open (engine note 2.2), fixed the same day; the first paste hit trap 5.1.1 |
| 2026-08-10 | not recorded | re-run, script layers embedded | 455 member checks + the core, ZERO failures: sodiumxt 68, onionxt 40, coinxt 207/207, torrentxt 96, enetxt sync 21, dc sync 23, both loopbacks, clean teardown. Closed row 3 and coinxt phases 2-4; a C `int` flag (33 vs 65) and `Boolean` returns marshal; all 31 `dc*` handlers called |
| 2026-08-12 | Windows x64, SodiumXT ABI 7 (mingw DLL) | suite paste | 617 folded, 0 failed; sodiumxt 71. Closed rows 7 (riptide phase 1, 89/89), 8 (coinxt phase 5, 230/230), 9 (onion offline address, 43/43, `offlineAddress` true) and 10 (riptide phase 2 live feed, 133/133) |
| 2026-08-13 | not recorded | regenerated suite paste | 617 folded, 0 failed |
| 2026-08-13 | not recorded | `enet-selftest` standalone | green end to end, including the `enHostStatus` pair and the `enPeerStatus` statistics |
| 2026-08-13 | two machines (maintainer's account) | `riptide-social` | feeds published and received both directions over the live DHT, every post ingest-verified: phase 2's done-criterion, row 6's riptide propagation leg |
| 2026-08-15 | not recorded | `datachannel-selftest` standalone | green end to end with the async loopback (real SDP with candidates, roles, gathering, a selected pair, text and binary with NUL, a cap-sized send): closing-pass leg A |
| 2026-08-15 | two machines | `riptide-social` | media fetched and played, DMs both ways (phases 3-4) |
| 2026-08-15 | not recorded | suite paste, riptide section | three `rsBytesAreUtf8` refusal checks RED; fixed, green 2026-08-20 |
| 2026-08-16 | not recorded | suite paste x3, holde-em folded | the third run green, holde-em 507/0 (v0.24.3, harness v40); runs 1-2 found two liveness defects (`holde-em/CLAUDE.md`) |
| 2026-08-17 | Windows x86_64, NT 10.0, OXT 9.6.3 | preflight (its first run), suite paste | preflight six LOADED. 1,836 folded, 0 failed, 7 skips: holde-em 538, box2dxt 374 (v29), riptide 338, coinxt 278, torrentxt 101, sodiumxt 99, onionxt 61, dc 26, enet 21; ABIs sodium 9, torrent 11, enet 2, dc 1, coin 6, box2d 4 (read). Closed rows 11 (ristretto255, run at ABI 9), 12 (coinxt WIF), 15 (holde-em Level 2), 25 (sodiumxt ABI 9 batch algebra), 26 (4e named; 4d inferred from the member total), 27 (Phase 5 DLEQ), 30 (coinxt ABI 6 Schnorr/Taproot) and 32 (holde-em's fold compiles). Confirmed the onionxt loopback-guard fix and its eight socket-id fixtures, torrentxt's stale-id refusal legs and `btAddMagnet`, `dcSendText` NUL -3, box2dxt's duck collision filter, holde-em's sit-out election and the `heHandStart` ante check |
| 2026-08-17 | same pass | holde-em hotseat, 3 hands | the `heAwardedPot` display defect found (`pot 2400` shown for an awarded 784); fixed in v0.24.5 |
| 2026-08-18 | Linux | suite paste | box2dxt 373/1 at v29 (`playLoudness` readback, engine note 5.4); suite totals not captured |
| 2026-08-18 | Linux (both); Windows (dht-chat) | `enet-lan-chat`, `datachannel-dht-chat`, one machine each | UI built, no second peer; faults found and fixed (engine notes 1.7, 6.6, 6.7); re-runs reported working (maintainer's account) |
| 2026-08-19 | Windows | suite paste | fully green but copied early (it ended inside the CROSS budget section): the origin of 4.1.1's trailer |
| 2026-08-20 | Windows | suite paste | 1,981/0/1 (1,982), both loopbacks and teardown included; folded 1,868: sodiumxt 99, onionxt 61, coinxt 278, torrentxt 101, enetxt 34, dc 39, box2dxt 375 (v30), riptide 338/0/2, holde-em 543/0/5. Closed row 13 (riptide's phase-6 sync records, the phase-7 serving seams and the three UTF-8 refusals). `playLoudness` read back exact (24 -> 24, 73 -> 73) |
| 2026-08-21 | Linux | suite paste, box2dxt | v30 374/1: `playLoudness` reads back a constant 0 (engine note 5.4), hence harness v31 |
| 2026-08-24 | Windows x86_64, OXT 9.6.3 | preflight, suite paste | six LOADED; 2,373/0/3 (2,376). nostrxt 274/0/2, its first contact (closed row 33); coinxt's BIP-341 section, 12 checks (290/290); sodiumxt's ABI-10 ChaCha20 7/7, 106/106 (on the x64 mingw DLL, since replaced); holde-em v42 584/0; riptide 391/0 |
| 2026-08-24 | Windows x86_64, OXT 9.6.3 | `nostrxt-demo` | boot 9/9; connect, handshake, publish and ok-true on wss://nos.lol, the suite's first `open secure socket` (engine note 6.8): row 34's send half |
| 2026-08-27 | two machines, one LAN | suite paste, two-machine demos | 2440/2/3 (2445); holde-em 667/0 at v0.25.2 / harness 43, the first run carrying onionxt; the 2 failures were both loopbacks stalled on blocked UDP to 127.0.0.1 (environment, 5.5). rp1 chat and the DHT-signalled WebRTC chat work across the two machines; `enet-internet-chat` cannot connect on one network (hairpin); holde-em 2d joins worked but the hand dealt under the lobby overlay (fixed in v0.25.3, statically) |
| 2026-08-27 | not recorded (two machines) | `riptide-social` media playback | playback visibly mid-download measured NEGATIVE as then wired (Play unlocked on file existence, a hollow allocated file); fixed the same day (`raMediaFrontReady`); the re-run is row 41 |
| 2026-08-27 | CI, release run 12 | universal-mac builds | row 24's builds closed: the first universal dylibs for torrentxt, enetxt, datachannelxt and coinxt, and sodiumxt's refreshed to ABI 10; no engine loaded them |
| 2026-08-29 | not recorded | `riptide-social` phase-8 first landing | `openStack` broke with `Chunk: no target found`; reverted the same day |
| 2026-08-29 | not recorded | `riptide-social` re-land, then the v11 boot | the re-land reported working (maintainer's account); the v11 boot read 9 passed / 1 failed / 0 skipped, every capability true, all five cards built; the FAIL was the self-check reporting all 63 off-card controls missing (engine note 5.6), fixed in the carried block |
| 2026-09-01 to 09-03 | not recorded, testnet | `coin-wallet` | engine logs in `coinxt/CLAUDE.md`; a testnet spend, txid `7978bdd2c097c929cae2ab00084d4454b68b1d054a3f2d53fc7b51b70551e4d5`, accepted by the Esplora onion mirror over Tor (2026-09-02); Electrum over Tor (2026-09-03) |
| 2026-09-15 to 09-20 | the maintainer's engine | archivext (row 36) | first contact: harness 357/2/0, then 363/0/0; demo boot 11/11; live legs and a gallery run. The member left for its own repository 2026-09-21; its records are engine notes 2.7, 3.4, 5.7-5.10 and 6.9 |
| 2026-09-24 | Windows (the engine reports Win32), a 64-bit OXT (the maintainer's account, given 2026-09-26), so the `x86_64-win32` DLLs of the 2026-09-12 release (the maintainer's account: their first engine load); the OXT build not recorded | suite paste, the D-23 board's first run (built from 9aa62c8) | 2620/5/3 (2628), every extension present. The board: built at 1200x640 with every row, the boot self-check 9/0/0 (its delayed write included), Run all end to end, the rows accounting for every counted check, the boot block above the summary, Copy results (row 48, in part). Folded: sodiumxt 106 (ABI-10 ChaCha20 again green), onionxt 74/0/1 (75 attempted against its floor of 51), coinxt 296, torrentxt 106 (the 996-byte BEP44 caps), enetxt sync 34, dc sync 39, box2dxt 385 (v32) on the 1200-wide card (hScroll 900; its two delimiter lines settle engine note 2.3's itemDelimiter half for Windows: handler-local both ways, the lineDelimiter not probed; closed row 31), riptide 487/2/2, nostrxt 277/0/2 (279 attempted against 278, the count its floor predicted), holde-em 721/0 (v0.25.3, harness v45; 5 live-leg skips on its own line). The 5 failures: both loopbacks stalled (enet in `connecting`, dc in `opening`), as both loopbacks did on 2026-08-27, whose phases and machine were not recorded (5.5: suspected environment, not yet tested apart); riptide's stale seven-key capability count (the probe has returned ten since phase 8) and its u64 bound accepting 2^53 + 1 (engine note 2.10), both fixed statically since; and riptide's merge line |
| 2026-09-24 (the second run: 8:41 PM local, the first 6:46 PM) | as the first run: Windows, the same binaries (the maintainer's account); a fresh stack | the suite paste regenerated at 21aaa61 (riptide's two fixes) | 2623/2/3 (2628). Line for line the first run's report, bar riptide: 489/0/2, "probe reports exactly its ten keys" and "a seq of 2^53 + 1 is REFUSED" both green (work plan riptide engine #2 and #11 closed), and its probe line read `true,false,false,false` where IEEE reads `true,true,true,true`: the engine answers nearly-equal numbers as equal (engine note 2.10, which records the rules still in play). The 2 failures: both loopbacks stalled again, in the same phases. A fresh stack, so not the second Run all in one launch that row 48 asked for |
| 2026-09-24 (the third run: 10:10 PM local) | as the first run: Windows, the same binaries (the maintainer's account); a fresh stack | the suite paste as regenerated at b34f7b0 (the board review's fixes; unchanged through 87e0889) | 2623/2/10 (2635). Line for line the second run's report, bar what b34f7b0 changed. The banner no longer claims a re-confirmation before any check has run. riptide (489/0/2) and holde-em (721/0/5) open with three counts now, so their skips MERGED: rows 491/0/2 and 723/0/5, and the 10 skips are the four merged reports' own (onionxt 1, riptide 2, nostrxt 2, holde-em 5), where the second run's 3 left out seven. The renamed pump (`suPump`) drove Run all to its summary. riptide's second probe line read `true,false,16,16`: the engine's comparison tolerance is RELATIVE, between 8 and 16 DBL_EPSILON, the same at 1 and at 8 (engine note 2.10, whose source constant, 10 DBL_EPSILON of the smaller operand, reproduces all eight readings). The 2 failures: both loopbacks stalled a third time, in the same phases. A fresh stack again, so not row 48's second Run all in one launch either (that ran 2026-09-25, on Linux) |
| 2026-09-25 (4:50 PM local, the Kit report's clock) | Linux (the maintainer's "linux OXT pass"; box2dxt's Kit reads the platform and prints Linux). By the maintainer's account, given after the report: "64 bit linux, latest builds, the distro is kubuntu 24.04", so the `x86_64-linux` files committed at main (`421bab3` for torrentxt, enetxt, datachannelxt and coinxt; release run 12's `cec1e85` for sodiumxt and box2dxt) on a release that ships glibc 2.39. The OXT was "the latest", by the maintainer's account (2026-09-26; no version given); every library version not recorded (the report prints none); the stack "Untitled 1" | the D-23 suite paste as at `f1346e0`, merged to main as `cba3130` (INFERRED: holde-em's "stack v0.25.5 harness v47" header and riptide's third probe line first coexist there) | **2672/0/10 (2682)**, every extension present (all ten probe lines), the boot self-check 9/0/0 with its delayed write, the rows accounting for every counted check (row 48, in part). Folded: sodiumxt 106 (the ABI-10 ChaCha20 section: its first RECORDED Linux run), onionxt 74/0/1 (75 against its floor of 51), coinxt 296 (`cxCheckABI` passed, so an ABI-7 library; the six `cxPubkeyCombine` lines, row Q), torrentxt 106 (the 996-byte BEP44 caps, which no committed Linux build before `421bab3` carries: the report agrees with the account), enetxt sync 34, dc sync 39, box2dxt 385/0 (v32 at 1200 wide; its two delimiter lines settle engine note 2.3's itemDelimiter half for Linux; `playLoudness` read 0 for 24 and 73 again, a printed note since v31, engine note 5.4), riptide 489/0/2 (probes 1 and 2 read as on Windows, `true,false,false,false` and `true,false,16,16`; probe 3 read `true,true,false,true,false,true,true,false`, the engine source's predicted reading: the constant is 10 DBL_EPSILON, OBSERVED to the digit, engine note 2.10, and number-like texts compare as numbers, 2.11), nostrxt 277/0/2 (279 against 278), holde-em 751/0/5 (v0.25.5, harness 47: the first recorded engine run of the v0.25.4 `heHexEq` and near-integer pins and of v0.25.5's `heCanonIdx`, walked-count, hand-binding, alias and stale-wire pins). Both live loopbacks COMPLETED (5.5), where all three 2026-09-24 Windows runs stalled: enet on 127.0.0.1:27196 (connect, the sealed ciphertext byte-for-byte, 60000 bytes reassembled into ONE message, a graceful disconnect), dc (negotiated, both ends open, SCTP at or above its 16 KiB floor, the large payload whole). Against the Windows third run (2623/2/10, 2635) the rows differ in three places and account for the whole change: holde-em 753/0/5 for 723/0/5 (harness 47's pins, +30), enetxt 50/0 for 41/1 and dc 56/0 for 46/1 (each completed loopback's lines where a stall printed one FAIL). By the maintainer's account (2026-09-26), Run all ran on open and they pressed it again in the same launch, and this report, taken with Copy results, is that SECOND Run all's (the boot block is the one written on open): riptide's four session sections green on it, TorrentXT installed and its probe taking a fresh session, which closed row 48's second-Run-all item and work plan riptide engine #10. No preflight ran, by the same account |
| 2026-09-25 (10:54 PM local, the Kit report's clock) | Windows (box2dxt's lines print Win32), a 64-bit OXT and so the `x86_64-win32` DLLs, on the machine of 2026-09-24, both by the maintainer's account; the 2026-09-12 set (INFERRED: torrentxt's 997-byte refusals pass, and no earlier committed Windows build carries that cap); the OXT build not stated; the stack "Untitled 1" | the same paste as the Linux run (INFERRED from its version lines: the board stamp `suite-board-1`, holde-em's "stack v0.25.5 harness v47" and riptide's three probe lines) | **2653/2/10 (2665)**, every extension present (all ten probe lines), the boot self-check 9/0/0 as on Linux (the 1200 x 640 build, the board stamp, the delayed write), the rows accounting for every counted check (row 48, in part). Every member header reads as on Linux: sodiumxt 106 (the ABI-10 ChaCha20 section included), onionxt 74/0/1 (75 against 51), coinxt 296 (`cxCheckABI` passed; the six `cxPubkeyCombine` lines), torrentxt 106 (the 996/997-byte lines), enetxt sync 34, dc sync 39, box2dxt 385/0 (v32; `playLoudness` read back EXACT, 24 and 73, engine note 5.4; its two delimiter lines as on 2026-09-24, engine note 2.3; the slab-fall y reads 836.252747 where Linux printed 836.252708, a printed value, since both lines assert only y > 440, and its cause not examined), riptide 489/0/2 (all three probe lines exactly Linux's, probe 3 `true,true,false,true,false,true,true,false`: engine note 2.10's constant, near-zero branch and integer threshold and 2.11's two items are OBSERVED on Windows too), nostrxt 277/0/2 (279 against 278), holde-em 751/0/5 (v0.25.5, harness 47: the v0.25.4 and v0.25.5 pins green on Windows too). Against the Linux run the rows differ in two places and account for the whole change: enetxt 41/1 for 50/0 and dc 46/1 for 56/0. The 2 failures: both loopbacks stalled a FOURTH time on that machine, enet in `connecting` and dc in `opening`, the teardown green (5.5; work plan suite engine #9). Not stated: whether this was a launch's first or second Run all, and how the text was copied. No preflight ran, by the maintainer's account |
| 2026-09-26 (4:23 PM local, the Kit report's clock) | Linux (the maintainer's "latest linux pass"; box2dxt's lines print Linux). By the maintainer's account, given after the report ("same machine", answering a question that named 64-bit Kubuntu 24.04, the latest OXT and the committed builds): the same machine as 2026-09-25, so 64-bit Kubuntu 24.04 with "the latest" OXT and the latest committed builds, the `x86_64-linux` files (`421bab3` for torrentxt, enetxt, datachannelxt and coinxt; release run 12's `cec1e85` for sodiumxt and box2dxt; none committed since). The OXT version not given, nor whether it was the 2026-09-25 build (the day's preflight, the next row, printed `9.7.0-dp-1`: INFERRED for this run); every library version not recorded; a FRESH stack, "Untitled 1" | the batch paste as at `2ec9594`, PR #147's head (INFERRED: the board stamp `suite-board-0961bb91e5ee`, holde-em's "stack v0.25.6 harness v48" and riptide's fourth probe line first coexist at `bcde397`, and every later version of the paste to `2ec9594` differs from that one in comments only) | **2876/0/10 (2886)**, every extension present (all ten probe lines), the boot self-check 9/0/0 with its delayed write and the derived stamp's line, "the board is stamped suite-board-0961bb91e5ee (saw suite-board-0961bb91e5ee)" (work plan suite-wide #17), the rows accounting for every counted check (row 48, in part). By the maintainer's account Run all ran on open and was pressed AGAIN in the same launch, and this report, taken with Copy results, is that SECOND Run all's; no preflight ran. Folded, the harness headers: sodiumxt 106, onionxt 74/0/1 (75 against 51), coinxt 299/299 (296 and row #8's three "fail-closed regressions" lines: `cxBech32EncodeValues`' exact whole-number guard refused one ulp above 3 and -1e-15, and "3e0" encoded exactly as 3, so `"3e0" is an integer` is TRUE; engine note 2.12), torrentxt 106 (the 996/997-byte lines), enetxt sync 34, dc sync 39, box2dxt 385/0 (v32; its two delimiter lines as on 2026-09-25, engine note 2.3; `playLoudness` read 0 for 24 and 73 again, 5.4; the two slab-fall lines printed y 836.252747 where the 2026-09-25 Linux run printed 836.252708 and the Windows run 836.252747: both assert only y > 440, no box2dxt binary changed, and the cause is not recorded), riptide 512/0/2 (library 0.13.0's harness: the 17 "wire integers ordered exactly (`rsSeqCompare`)" lines and the 2^53 watermark lines green, engine note 2.10; probes 1-3 character for character as on 2026-09-25; probe 4's FIRST reading, `true,true,false,false,false,true` against the source's `true,?,?,?,false,?`: items 1 and 5 as the source decides, items 2, 3, 4 and 6 as a C99 `strtod` with 0xA0 no space would read them (that reason INFERRED): "inf" is "1e999", two texts "nan" built apart are not `is` each other, an NBSP-edged "3" is not 3 and "0x1.8" is "1.5"; engine note 2.11, work plan suite-wide #22 and #26), nostrxt 277/0/2 (279 against 278), holde-em 929/0/5 (v0.25.6, harness 48: its first engine run, every new line PASS, all on one machine (its wire lines through sections 14 and 15's single-machine loopbacks), among them table protocol 2's admission and naming, turn-bound acts, sit marks, the sender predicate, `dealLevel`, the board, the settle pick, the timeout rule, the open-hand seat rule, History's late joiner and the alias and stale pins; the 5 skips are its live legs, as before). Against the 2026-09-25 Linux run (2672/0/10) the rows differ in three places and account for the whole change: CoinXT 311 for 308, Riptide Social 514 for 491 and holde-em 931/0/5 for 753/0/5 (+3, +23, +178). Both live loopbacks COMPLETED again (enetxt 50/0, dc 56/0; 5.5), the second completion RECORDED on Linux (the earlier completions, from 2026-08-08 on, were on Windows or on a platform not recorded). The teardown ran the counted holds (work plan suite-wide #16): "one enDeinitialize for each of this run's 3 counted enInitialize calls, and no more", `enDeinitialize` and `dcCleanup` each returning 0. Not run: the board rebuilding over the old `suite-board-1` stamp (a fresh stack builds anyway), and what the paste does not carry (the riptide-social demo's LAN checks, coin-wallet, coinxt-demo); not recorded: the paste beside a live `enet-selftest`. Windows has not run this paste: the maintainer will run it later (it ran that evening: the Windows rows below) |
| 2026-09-26 (the preflight; and 5:11 PM local, the Kit report's clock, a second run of the batch paste) | Linux; both reports posted together, with nothing else stated: presumably the machine of the 4:23 PM run (not stated for these two reports). The preflight's engine block, OBSERVED: `platform: Linux`, `processor: x86_64`, `systemVersion: Linux 6.8.0-139-generic`, `engine version: 9.7.0-dp-1`, the first OXT version on the record since 2026-09-20 (Windows, 9.6.3: archivext's gallery session, engine notes 5.7 and 5.8) and the first on Linux; INFERRED to be the OXT of the day's two paste runs. For the paste run, by the maintainer's account given later that day ("5:11 was the on open run only"): its launch's on-open Run all and the only one in that launch, as box2dxt's joint handles below had INFERRED; Copy results and a fresh stack not stated | `tests/preflight.livecodescript` (its first Linux run, and its first at CoinXT's ABI 7; the file as last changed at `b34f7b0`, the version on main that day, whose closing note the report prints), and the batch paste again (INFERRED: the 4:23 PM version lines; `416ac2a`, PR #147's merge, carries the tree of `2ec9594`, so the report cannot tell which was pasted) | Preflight **6/0/3 (9)**: six LOADED at their expected ABIs, sodiumxt 10, torrentxt 11, enetxt 2, datachannelxt 1 and coinxt 7 by each guard's strict equality (an INFERENCE, as the report's own table says: the five guards are private and did not throw), box2dxt 4 READ through `b2Version()`; the three script-layer SKIPs (OnionXT, CoinXT's layer, NostrXT) expected, since the paste embeds them. Its details lines carry the first versions of a member's bound library this tree records from an engine (the engine's own libURL, 1.2.0, is on record from 2026-09-15/16 and 2026-09-20: engine notes 6.9 and 5.10): `SodiumXT 0.1.0 (libsodium 1.0.20)` (`sodium_version_string()`, agreeing with the 1.0.20 every non-Windows row pins), `enet 1.3.18` (`enet_linked_version()`, agreeing with enetxt's v1.3.18 pin) and `libdatachannel v0.24.5` (datachannelxt's CMake tag, compiled into the shim: it names the pin the build was configured with, not a reading of the library's code); torrentxt prints none, and no TorrentXT details line printed, so its probe took a session and gave it back. The paste: **2876/0/10 (2886)** again, line for line the 4:23 PM report (every member header, every probe line, the boot block, both loopbacks and the teardown) bar the Kit's clock line, four box2dxt joint handles and one image id. The handles are not noise: the shim's handle table is process-wide and tags each handle with its slot's generation (root CLAUDE.md rule 4; `box2dxt/src/box2d_lc.c`), so they count the joints the OXT launch made before them. The 4:23 PM four (10485764, 2097155, 3145730, 2097153), a second Run all by the maintainer's account, are the four the 2026-09-25 Linux run (also a second Run all by that account) and 2026-09-24's first Windows report printed; that day's later two Windows reports printed the same slots at higher generations. The 5:11 PM four (2097154, 1048577, 3, 4) put slots 3 and 4 at generation 0, allocated for the first time in that launch, and the subsection that prints them holds all four joints at once: so it had not run before in that OXT launch, and this report is INFERRED to be its launch's FIRST Run all (the one the paste starts on open; its boot block says the run started before the check), not a second, and a different launch from 4:23 PM's (whose reported run was a second Run all); the maintainer's account, given later that day, CONFIRMS it ("5:11 was the on open run only"). The image id moved with it (`st_sheet`, 1242, where the 2026-09-24, 2026-09-25 Linux and 4:23 PM reports printed 1398), not examined further. So probe 4 read `true,true,false,false,false,true` again (engine note 2.11): a repeat on one machine, not a second platform, and on a first Run all as on a second. box2dxt's two slab-fall lines printed y 836.252747 again: a second same-day run rules out run-to-run variation within that day on that machine, and nothing more (the handles add that a launch's first Run all and a second read it alike); the change from 2026-09-25 Linux's 836.252708 still has no recorded cause |
| 2026-09-26 (the evening; the Windows preflight) | Windows, OBSERVED in its engine block: `platform: Win32`, `processor: x86_64`, `systemVersion: NT 10.0`, `engine version: 9.6.3`. By the maintainer's account (given after the pass) the machine of 2026-09-24 and 2026-09-25, whose OXT is 64-bit by the earlier account (`processor: x86_64` agrees, INFERRED), so the `x86_64-win32` DLLs, presumably the 2026-09-12 set (INFERRED: nothing newer committed, and the paste's torrentxt 997-byte refusals pass). Whether it shared a launch with the paste runs below: not stated | `tests/preflight.livecodescript` as on main at `a812580` (INFERRED: its closing note prints the text `8c5b58f` wrote, "Its all-LOADED path has run on engines (runbook section 8)") | **6/0/3 (9)**: six LOADED at their expected ABIs, sodiumxt 10, torrentxt 11, enetxt 2, datachannelxt 1 and coinxt 7 by each guard's strict equality (an INFERENCE, as the report's table says), box2dxt 4 READ through `b2Version()`; the three script-layer SKIPs expected. The Windows preflights before it (2026-08-17 and 2026-08-24, both OXT 9.6.3) ran at SodiumXT 9 and 10 and CoinXT 6 on DLLs since replaced, so this is the first Windows preflight at CoinXT's ABI 7, and on the 2026-09-12 DLLs by the account and inference above. Its details lines, OBSERVED: `SodiumXT 0.1.0 (libsodium 1.0.22)`, the first `sxVersion()` recorded from a Windows DLL, agreeing with D-08's 1.0.22 (row 23's `x86_64-win32` half); `enet 1.3.18` and `libdatachannel v0.24.5`, as on Linux (the second a label compiled into the shim, not a reading of the library); no TorrentXT details line, so its probe took a session and gave it back, as on Linux. The OXT version is the one the 2026-08-17 and 2026-08-24 Windows runs recorded; the 2026-09-24 and 2026-09-25 Windows runs recorded none |
| 2026-09-26 (7:24 PM local, the Kit report's clock; paste run 1) | Windows (box2dxt's lines print Win32). By the maintainer's account, given after the pass ("this was the same wiondows machine, a fresh stack", verbatim): the Windows machine of 2026-09-24 and 2026-09-25, a fresh stack ("Untitled 2", the name box2dxt's sheet line prints), and this report the launch's on-open Run all ("ran the main self test again after the first launch run": run 2 below); OXT 9.6.3 by the preflight above (INFERRED for this run); how the text was copied not stated (its first line, "first ruin: 2857 passed, 2 failed, 10 skipped, 2869 total", is the maintainer's header) | the batch paste (INFERRED from its version lines: the board stamp `suite-board-0961bb91e5ee`, holde-em's "stack v0.25.6 harness v48" and riptide's fourth probe line). Main's paste from `416ac2a` to `a812580` changed coin-selftest's assert spellings (`90e1d5a`) and comments only, with every label and count unchanged, so the report cannot tell which was pasted: presumably `a812580`'s, the tree whose preflight text the same evening's preflight printed | **2857/2/10 (2869)**, every extension present (all ten probe lines). Every member header as on Linux that day: sodiumxt 106, onionxt 74/0/1 (75 against 51), coinxt 299/299 (`cxCheckABI` passed; row #8's three "fail-closed regressions" bech32 lines PASS on Windows too, engine note 2.12), torrentxt 106 (the 996/997-byte lines), enetxt sync 34, dc sync 39, box2dxt 385/0 (v32; `playLoudness` read back EXACT, 24 and 73, 5.4; its two delimiter lines as before, 2.3; the slab-fall y 836.252747, as on Windows on 2026-09-25 and Linux on 2026-09-26), riptide 512/0/2 (library 0.13.0's harness, the 17 `rsSeqCompare` lines green; probes 1-3 as on 2026-09-25; probe 4, its first Windows reading, `true,true,false,false,false,true`, IDENTICAL to the Linux reading item for item: engine note 2.11, work plan suite-wide #22), nostrxt 277/0/2 (279 against 278), holde-em 929/0/5 (v0.25.6, harness 48: its first Windows run, every line as on Linux, all on one machine; the 5 skips its live legs). The rows account for every counted check. Against the 4:23 PM Linux run (2876/0/10) they differ in two places and account for the whole change: enetxt 41/1 for 50/0 and DataChannelXT 46/1 for 56/0 (a completed run's nine enet and ten dc loopback lines, each stall printing one FAIL in their place). The 2 FAILs: both loopbacks stalled, enet in `connecting` ("UDP to 127.0.0.1 may be blocked") and dc in `opening` ("UDP to this machine may be blocked"), a fifth time in the same phases on that machine (5.5; work plan suite engine #9). The teardown ran the counted holds on Windows for the first time (suite-wide #16): "one enDeinitialize for each of this run's 3 counted enInitialize calls, and no more", `enDeinitialize` and `dcCleanup` 0. The boot block's lines as on Linux (the 1200 x 640 build, the derived stamp's line, "the board is stamped suite-board-0961bb91e5ee (saw suite-board-0961bb91e5ee)", suite-wide #17, and "the run started before this check"), but it ends "...one delayed-write check still to come" and the summary says "boot self-check: its one delayed check had not fired yet": the first report on the record whose summary printed that line (every earlier D-23 report carried the delayed write; what that implies for the stall is 5.5's and work plan suite engine #9's to record). box2dxt's joint handles read 2097154, 1048577, 3 and 4 and its sheet image id 1242, the 5:11 PM Linux values: the account now puts that set on a launch's first Run all on both platforms |
| 2026-09-26 (7:28 PM local, the Kit report's clock; paste run 2) | as run 1, and by the same account the SAME launch's second Run all; how the text was copied not stated (its first line, "second run: 2857 passed, 2 failed, 10 skipped, 2869 total", is the maintainer's header) | the same paste | **2857/2/10 (2869)** again, line for line run 1's report bar the Kit's clock line, box2dxt's four joint handles (10485764, 2097155, 3145730, 2097153, the set the 4:23 PM Linux, 2026-09-25 Linux and 2026-09-24's first Windows reports printed) and sheet image id (1398, as those printed), and the boot block, which now ends with its delayed write, "PASS a delayed handler writes the status line (defaultStack on entry: stack "Untitled 2")", 9 passed, 0 failed, 0 skipped, GREEN, the summary saying so: the block openStack wrote (a Run all does not rewrite it), so its probe fired after run 1's summary and before this one. The first Windows report the maintainer's account places as a launch's second Run all (no earlier Windows report was placed by that account: 2026-09-25's place in its launch was not stated; 2026-09-24's second and third runs were fresh stacks, which does not settle it, since the 4:23 PM Linux run was a fresh stack AND a second Run all; and 2026-09-24's first report printed this run's joint handles and image id, the set every recorded second Run all has printed, so a second box2dxt pass in its launch is INFERRED there, whether a second Run all or another box2dxt stack not recorded): riptide's four session sections green (none SKIPPED) and TorrentXT's probe taking a fresh session ("btStartSession returned a positive handle", the row 118/0/0), as on Linux on 2026-09-25 and 2026-09-26. Both loopbacks stalled in the same phases a sixth time on that machine; the teardown's counted holds as in run 1 |
| 2026-09-26 (the evening) | Windows, the machine of the pass by the maintainer's account (one machine named for the whole post; whether this shared the paste runs' launch not stated), so presumably the enetxt `x86_64-win32` DLL the preflight above LOADED | `enetxt/tests/enet-selftest.livecodescript` standalone (its report's lines are the file's since 2026-08-20, `4a7cf43`, so which version was pasted cannot be told: presumably main's) | **68/0/0 (68)**, green, no `RUN NOT FINISHED` trailer: lifecycle, the stale-handle no-ops, the enet-helpers dispatcher, tuning and the abrupt teardown (nothing listening on 27099), and the async section "loopback: hosts + connect (async)" COMPLETE on 127.0.0.1 (port 27098 by the file; the report does not print it): both hosts, the peer handle, the -3 and -4 send refusals, both connect events (the client's naming the `enConnect` handle, the server's carrying data 42), the hello, the server's echo on channel 0 and broadcast on channel 1, the peer connected (5) with rtt, loss and counters, both live `enHostStatus` readings, binary byte-for-byte including a NUL, `enDisconnect` 0 and the server's disconnect event carrying data 7; then retirement and teardown, `enDeinitialize` 0. The first standalone `enet-selftest` record naming its platform (2026-08-07 and 2026-08-13 named none), and presumably the first on the 2026-09-12 DLL. So the member's own ENet loopback COMPLETES on this Windows engine, where the paste's stalled in both runs the same evening: what that tells apart is 5.5's and work plan suite engine #9's to record |
| 2026-09-26 (the evening) | Windows, the machine of the pass by the maintainer's account (whether this shared the paste runs' launch not stated) | `datachannelxt/examples/datachannel-loopback.livecodescript` | By the maintainer's account, verbatim: "datachannel loopback demo seems to work as intended". A human judgement with no report: what it covered is not stated, so row 37's criteria for this demo (Connect giving connected + open on both sides, chat in both panes) are not itemised, and its boot self-check block (the demo is an adopter) was not copied; row 37's `datachannel-loopback` item stays open. The demo's first engine account of any kind in the tree |
| 2026-09-26 (the evening, after the paste runs) | Windows by the maintainer's account (the message names the platform only; presumably the machine of the pass) | `holde-em/src/holdem.livecodescript` standalone: `heRunSelftest` ("holde-em self-test  stack v0.25.6  harness v48") | **929/0/5**, `RESULT: green`, every line the paste's folded holde-em report of that evening bar the fold's `he1` prefix (compared line by line); the five live legs SKIPped by name. Closed work plan holde-em engine #1 with the row below (`holde-em/CLAUDE.md`) |
| 2026-09-26 (the evening) | as the row above; the b2k Kit not loaded ("it was not the spritecheet version"), so the flat table | a six-seat hotseat session on the standalone stack, its transcript pasted back | Four hands to one winner (seat 5, 2400 chips), the Level 0 deal; no error dialog and "the layout for hold em looked decent, we saw all acrds etc." (the maintainer's account, verbatim). `holde-em/tools/fold-kat.py`, which now holds the transcript, re-derives every deal from its seeds, verifies every settle (hand 4 three-way over a side pot) and matches the dead-button schedule. Closed row 14 (the deal-path re-pass: the deals re-derive, and section 11 ran green standalone) and row 42's Phase 1 half, with work plan holde-em engine #1 and #2; the sprite-card table is engine #10 |
| 2026-11-14 (the preflight, a fresh launch) | Windows 11 Home 10.0.26200, OBSERVED (`platform` Win32, `processor` x86_64, `systemVersion` NT 11.0); OXT-Beyond 0.2.8-dp.1 (installed `.version`, build 202611122022), engine `9.7.1-BeyondEngine` build 25923; Seth's PC (the machine of 2026-10-21), driven by Claude through OXT-Beyond's xTalk MCP Bridge, sound muted. Every extension OXT-Beyond's built-in copy (`the loadedExtensions` listed all six), nothing installed by hand; the six `x86_64-win32` DLLs hashed on the machine (SHA-256, OBSERVED): sodiumxt, torrentxt, enetxt, datachannelxt and box2dxt the 2026-11-07 dispatch's (059adc7), coinxt the 2026-10-16 dispatch's (e7300f5), each one's first engine load | `tests/preflight.livecodescript` at d859d3d | 9/0/0: six LOADED at their ABIs (sodiumxt 10, torrentxt 11, enetxt 2, datachannelxt 1, coinxt 7; Box2Dxt found 4), the OnionXT, CoinXT and NostrXT script layers answering; `SodiumXT 0.1.0 (libsodium 1.0.22)`, `enet 1.3.18`, `libdatachannel v0.24.5`, `OnionXT 1.0.0`. No NOT INSTALLED, ABI SKEW or UNCLASSIFIED row |
| 2026-11-14 (the suite paste: the on-open Run all, then a second in the same launch; OXT quit and relaunched after the preflight) | as the row above | `tests/suite-selftest.livecodescript` at d859d3d (stamp `suite-board-0961bb91e5ee`) as the stack script of a fresh `xTalkSuiteSelfTest`, closed and reopened; each report read whole through the bridge (the board's Copy results button not pressed) | **2983/0/8 (2991) both times**, the rows accounting for every check: sodiumxt 125, torrentxt 118, enetxt 50, datachannelxt 56, box2dxt 417 (harness v35), coinxt 320, onionxt 85/0/1, nostrxt 305, riptide 525/0/2 (0.14.0), holde-em 962/0/5 (v0.25.7 / h49), cross-member and teardown 20; boot self-check 9/0/0. **Both live loopbacks COMPLETED on Windows**, the first D-23 paste there to do so (5.5): the pump's first tick came 48909 ms (run 1) and 33782 ms (run 2) after it was armed, with 1342 and 964 other timers queued at the arm, then enet finished on tick 8 and datachannel on tick 5, within 6.6 s of that tick; inside a tick the polls took 1-2 ms and the board's paint about 300 ms. Riptide's four numeric probes as on 2026-09-26. The runs differ only in box2dxt's timestamp, joint ids and one image id and the pump notes; the teardown green both times; closeStack with no dialog. One bridge call timed out while run 1's synchronous half held the engine (OXT-Beyond's bridge, not the paste) |
| 2026-11-21 (about 04:00 UTC) | Windows, the maintainer's PC, their installed 64-bit OXT-Beyond (its version not recorded) | audioxt at 7dcbb41: `audioxt.lcb` compiled with that install's `lc-compile`, over the `x86_64-win32` DLL native audioxt run 44846481316 built; `audioxt/tests/engine-selftest.lc` run inside the IDE as a script-only stack | LOADED, answering `audioxt ABI 1; miniaudio 0.11.26` on WASAPI; **89 passed, 0 failed**. audioxt's first desktop IDE and first Windows engine. Nothing was heard: the self-test plays and records through miniaudio's silent device (`audioxt/CLAUDE.md`, "As built") |
| 2026-11-21 (the suite paste, nothing installed) | Linux x86_64, OXT-Beyond's headless engine (`9.7.1-OXT` build 25923, `-ui`) under a virtual X display (Xvfb, the fonts Inter and DejaVu Sans Mono), in the cloud session that merged oscxt, midixt and artnetxt with main's audioxt and its band; no extension installed or loaded | `tests/suite-selftest.livecodescript` of that merge (stamp `suite-board-395388d13feb`) as the script of a fresh `xTalkSuiteSelfTest`, opened, so its openStack built the board and started Run all; the window exported as a picture and its fields read back | **888/0/48 (936)**, the rows accounting for every check: the six native members absent, their sections SKIPped (sodiumxt 0/0/2, torrentxt 0/0/2 `unavailable`, enetxt 0/0/2, datachannelxt 0/0/2, box2dxt 0/0/1, coinxt 0/0/2), onionxt 80/0/6, nostrxt 248/0/7, riptide 5/0/1, holde-em 553/0/18, cross-member and teardown 2/0/5; boot self-check 9/0/0, its "every member row and name sits above the members caption" among them. The board drawn with eleven rows at a pitch of 29 and, under them, the band's first engine draw: the nine members with no harness, three names to a line, every word whole. The same paste one build earlier (stamp `suite-board-1feabdb08aaf`, a muted "gates" beside each name) showed "No Cloud Quick Share" as "No Cloud Quick": the 108 pixels the note left it, against the 124 the engine measured for it at 10 bold; a name takes its whole cell (152) since. Earlier that day, on this branch's own builds: nineteen rows at a pitch of 21 cut each row's counts in half and the names' descenders (the reason for a band, work plan 2.13 #9), and the counts column, 76 wide, wrapped a three-figure count; at 94 by 18 it did not. Not exercised: any extension, either live loopback, and a row's Run, Show and the filters (row 48) |
| 2026-11-21 (the suite paste after gamepadxt's merge, nothing installed) | as the row above, the same session | `tests/suite-selftest.livecodescript` of this branch merged with main at f456a5c (gamepadxt joined the band; stamp `suite-board-531264148263`), opened the same way | **888/0/48 (936)**, every row's counts as the row above; boot self-check 9/0/0 (21 rows built, the window 1200 x 640, every row and name above the members caption, the stamp read back). The board drawn with the same eleven rows and a band of ten names, three to a line in four lines, the fourth (No Cloud Quick Share) above the caption, every word whole. Not exercised: as the row above |
| 2026-11-21 (the suite paste after webpxt's and barcodext's merge, nothing installed) | as the row above, the same session | `tests/suite-selftest.livecodescript` of this branch merged with main at 0fabe05 (webpxt and barcodext joined the band; stamp `suite-board-1e80f0b1dd25`; drawn from a rehearsal of that merge before #199 landed, its paste byte for byte this one by SHA-256), opened the same way | **888/0/48 (936)**, every row's counts as the row above; boot self-check 9/0/0 (23 rows built, the window 1200 x 640, every row and name above the members caption, the stamp read back). The board drawn with the same eleven rows and a band of twelve names, its whole room: three to a line in four full lines, the fourth (midixt, artnetxt, No Cloud Quick Share) above the caption, every word whole. Not exercised: as the row above |
| 2026-11-22 (the suite paste after the merge of curlxt's, ShowControl's, audioxt's and box3dxt's pull requests, nothing installed) | Linux x86_64, OXT-Beyond 0.2.7-rc.6's desktop engine (`9.7.1-OXT` build 25923) run with `-ui`, so with no window on a screen: it reported a screenRect of 0,0,0,0, and the picture, the card drawn into a snapshot, came out pixel for pixel the same under a virtual X display (Xvfb, 1600 x 900) and with none; the fonts Inter and DejaVu Sans Mono installed; in the cloud session of the pdfxt branch; no extension installed or loaded | `tests/suite-selftest.livecodescript` of the pdfxt branch merged with main at 9e7f3b2 (pdfxt joined the band as its thirteenth name, and the rows' pitch went from 29 to 28; stamp `suite-board-57e6e42b9f81`) as the script of a fresh `xTalkSuiteSelfTest`: `go stack`, then `openStack` sent to it, since under `-ui` a `go` opens no window and sends no open message (the pdfxt demo drive sends its demo's preOpenStack the same way); the card exported as a picture and its fields read back | **888/0/48 (936)**, every row's counts as the rows above; boot self-check 9/0/0 (24 rows built, the window 1200 x 640, every row and name above the members caption, the stamp read back). The board drawn with eleven rows at a pitch of 28, no row's controls touching the next row's (the last row's end at 445, the band's caption at 450), and a band of thirteen names, three to a line in five lines, the fifth (No Cloud Quick Share) at 530 to 544, above the members caption at 546; every word whole, each name one line inside its 152-pixel cell (No Cloud Quick Share's measured 124). Not exercised: as the rows above |
| 2026-11-30 (the suite paste on ocrxt's branch, nothing installed) | Linux x86_64, OXT-Beyond's desktop engine (`9.7.1-OXT`, the `LiveCode-Community` of a 0.2.7-rc.6 install) run with `-ui` under a virtual X display (Xvfb, 1600 x 900); the fonts Inter and DejaVu sans installed; in the cloud session that added ocrxt; no extension installed or loaded | `tests/suite-selftest.livecodescript` of that branch (ocrxt the sixteenth name in the band, the rows' pitch 27, the band's step 14; stamp `suite-board-2b3013906863`) as the script of a fresh `xTalkSuiteSelfTest`: `go stack`, then `openStack` sent to it; the card exported as a picture and its fields' rects read back, then again after 90 seconds | **888/0/48 (936)**, every row's counts as the 2026-11-22 row; boot self-check 9/0/0 (27 rows built, the window 1200 x 640, every row and name above the members caption, the stamp read back). The board drawn with eleven rows at a pitch of 27, no row's controls touching the next row's (the cross row's buttons end at 435, the band's caption at 439 to 453), and a band of sixteen names, three to a line in six lines 14 apart, the sixth (No Cloud Quick Share) at 525 to 539, above the members caption at 546; every word whole, each name one line inside its 152-pixel cell (No Cloud Quick Share's measured 124). Not exercised: as the rows above |
| 2026-11-21 (after 07:41 UTC, reported 16:01) | Windows, the maintainer's PC, OXT-Beyond 0.2.8-dp.1 (64-bit; screen 0,0,1821,960), driven remotely through the IDE | the three ShowControl showcases as staged at 07:41 UTC (INFERRED to be b60b3c3's: none has changed since 06:28); artnetxt's `artnet.lcb` compiled by the IDE's own lc-compile (`revIDEExtensionCompile`) into the user Extensions folder and loaded as `org.openxtalk.library.artnet` 0.1.0 (the staged copy is the size of 268be0e's, whose code is 0e9c5da's: one comment digit changed at 07:39); oscxt and midixt not installed, with no Windows library yet | artnetxt's first desktop IDE and first Windows engine: the Light Board RAN, its board sending ArtDmx to 127.0.0.1:6454 and the rig lit from what arrived ("35 sent, 34 read, 0 ignored, 11 a second" when its picture was taken, the IDE busy taking it). OSC Show Surface and MIDI Stage opened in their missing-extension state and said so. All three opened at rect -390,-3,710,617, their left 390 px past the screen's edge, and held the IDE as they opened: Art-Net 112 s, MIDI 81 s, OSC 42 s, the `go stack` call's run time. Fixed the same day: each builds with messages locked (engine note 5.15; unlocked, the headless engine's front script heard 276, 494 and 1286 create, rename and delete messages from the three builds) and centres its window; `TestTheWindowIsBuiltQuietly` and `TestTheWindowOpensCentredOnTheScreen` failed against the old builds and pass on the new, on the headless engine. The fixed showcases need a Windows pass |
| 2026-11-21 (before 16:00 UTC) | Windows, the maintainer's PC, OXT-Beyond 0.2.8-dp.1 (64-bit), driven by Claude; screen 1821 x 960 | audioxt's demo, Sound Stage: its stack file as `audioxt/examples/build-demo-stack.livecodescript` made it from the demo at 59b4072 (no controls; the window built when it opens), opened in the IDE with the audioxt extension installed in the user's Extensions folder (its DLL not hashed) | PLAYED through a real sound device, by the demo's own report: its status line read `audioxt ABI 1; miniaudio 0.11.26 \| playing through` a sound card `(NVIDIA High Definition Audio), 48,000 Hz, 2 channels`; the beat machine at bar 3 with the drums' group panning, the oscilloscope drawing, both meters moving, the clock at 6.5 s with 9 sounds. Nobody listened. Two faults: the window opened at -320,-140,640,460, its title bar 140 px above the screen (moved by hand), and the `go stack` call froze the IDE for 59 s (engine notes 5.15 and 5.18); both fixed the same day, and the fix run there at about 17:00 UTC (below) |
| 2026-11-21 (reported at about 16:00 UTC) | Windows, the maintainer's PC, OXT-Beyond 0.2.8-dp.1 (64-bit), a 1821 x 960 screen | gamepadxt 0.1.0 in the user's Extensions folder, over a DLL the size of the committed `x86_64-win32` one (1,936,384 bytes, not hashed; staged at 08:21 UTC, after commit fdcb830 put run 44848412320's in the tree at 08:13); `gamepadxt/examples/gamepad-lab.livecodescript` saved as a stack, its script the size of the committed demo's (unchanged since e1450f3), opened in the IDE | LOADED: the header read "SDL 3.4.20, gamepadxt ABI 1: reading controllers", which the demo writes only after `gpStart()` answers true; the window opened in 453 ms at 1180 x 640; showcase 1 of 5, "Every button", played on the software pad, each press read back from `gpEvents()`; the footer read "Controllers: 1", no event pushed out of a full queue and SDL's assertions 0. gamepadxt's first desktop IDE and first Windows engine. No physical controller was listed, so only the software pad ran (`gamepadxt/CLAUDE.md`, "Status") |
| 2026-11-21 (about 16:00 UTC) | Windows, the maintainer's PC: OXT-Beyond 0.2.8-dp.1, engine `9.7.1-BeyondEngine` build 25923, 64-bit, driven by Claude | webpxt and barcodext as extensions: the `org.openxtalk.library.webpxt.0.1.0` and `org.openxtalk.library.barcodext.0.1.0` folders (each member's compiled `.lcb` and its committed libraries) copied into the IDE's user Extensions folder and loaded with `load extension`, no restart; their `x86_64-win32` DLLs hashed on the machine (SHA-256 `5e32bee6...` and `2a96d409...`), the files release run 44846691681 committed (21f75b8). Then the community gallery's two demo stacks (oxt-community-stacks pull request 18) | LOADED: `wpLibraryVersion()` answered `webpxt ABI 1; libwebp 1.6.0` and `bcLibraryVersion()` `barcodext ABI 1; zxing-cpp 3.1.1`. Barcode Studio opened in 177 ms and played its first scene: a QR Code typed a letter at a time, each made in under a millisecond (`bcCreateMatrix`, `bcCreateAdvanced` at scale 11) and read back (the run's account; its screenshot shows the code made). WebP Studio opened in 349 ms and played its first scene: `wpEncode` at quality 70 wrote its picture (277,708 bytes as a PNG) as 7,222 bytes in 40 ms, and `wpDecode` read it back in 4 ms. Both members' first desktop IDE and first Windows engine. Their `tests/engine-selftest.lc` did not run there |
| 2026-11-21 (about 16:20 UTC) | Linux x86_64 (a container), OXT-Beyond 0.2.8-dp.1's release package, its IDE under Xvfb at 1440 x 900 | Sound Stage's stack file before the fix and after it, each opened with `go stack` by a script the IDE opened when it had started (no other stack of ours open), with audioxt loaded from a module compiled from the suite's binding over the committed `x86_64-linux` library (78223d8) | Before: `go` 1.8 s, 514 `ideMessageSend` messages queued, handled 1.9 s after the `go` began (3.2 s with the project browser open), the window moved by the IDE to 0,96. After (built with messages locked, saved at 160,60): 0.14 s, 2 queued (0.23 s with the project browser open). With the demo drive's runs that hour over the same library (the desktop engine, `-ui` and in a window on a 1280 x 720 Xvfb screen: 93/0 and 94/0, and without the extension 21/0 and 22/0), the first loads of a committed audioxt library by a desktop engine and an IDE; nothing heard (no sound card) |
| 2026-11-21 (about 17:00 UTC) | Windows, the maintainer's PC, OXT-Beyond 0.2.8-dp.1 (64-bit), driven by Claude; working area 0,0,1821,912 | Sound Stage at 566564e. The stack file could not be copied in, so a stack was made in the IDE with `audioxt/examples/build-demo-stack.livecodescript`'s steps (`audioxtDemo`, 960 x 600, topLeft 160,60, its colour and title) and that commit's demo script, its SHA-256 checked, and saved; the old `audioxtDemo` was deleted from memory; then `go stack` on the file was timed | `go` 796 ms (59 s before the fix); the window at 160,60,1120,660, inside the working area; 8 messages pending after it, 7 of them the IDE's and 2 there before the `go`. The status line named a sound card `(NVIDIA High Definition Audio), 48,000 Hz, 2 channels`, and the beat machine played by the demo's own counts and meters (12 notes, 7 sounds on the engine). Nobody listened. Closing took 68 ms and left none of its timers. Both fixes hold where the faults were found |
| 2026-11-21 (reported 17:03 UTC) | Windows, the maintainer's PC, OXT-Beyond 0.2.8-dp.1 (64-bit; screen 0,0,1821,960, working area 0,0,1821,912), driven remotely through the IDE | the three ShowControl showcases at 6a1794b (each file's SHA-256 checked against that commit), each made a stack in the IDE, saved with its script only, removed from memory and opened with `go stack` on its file, a genuine first open; artnetxt's binding as loaded in the row below; oscxt and midixt not installed | the fixed builds, each timed as its `go stack`: Art-Net Light Board 4,960 ms (was 112 s), running ("29 sent, 28 read, 16 a second" at its picture); OSC Show Surface 1,737 ms (was 42 s) and MIDI Stage 3,022 ms (was 81 s), each in its missing-extension state. All three at rect 360,170,1460,790: wholly on the screen, inside the working area. After each `close stack` a frame message of the show's loop was still queued, and the IDE keeps a closed stack in memory. Fixed the same day: the loop stops itself once its stack is closed, by a close made with messages locked too, which sends no closeStack (`TestAClosedWindowStopsItsShow` failed against 6a1794b's showcases on the headless engine and passes on the fix). The fix needs a Windows pass |
| 2026-11-21 (reported 17:42 UTC) | Windows, the maintainer's PC, OXT-Beyond 0.2.8-dp.1, driven remotely through the IDE with nothing shown on the screen | the three ShowControl showcases at 8359560 (each file's SHA-256 checked against that commit), each rebuilt and saved without being shown, opened with `go invisible stack` (a genuine open, mode 1), run 4 s and closed by script twice, once plainly (closeStack sent) and once with messages locked (none sent); artnetxt's binding loaded as in the rows below, oscxt and midixt not installed | the closed-window fix: each show had one frame message of its own queued while it ran and none a second after either kind of close. Sockets: OSC Show Surface listed `9000` and `127.0.0.1:9000` (without oscxt it sends nothing) and neither after a close; MIDI Stage opened none; the Light Board's `6454` and `127.0.0.1:6454` were gone after each close, but a third, `127.0.0.1:55205` (58223 the second time), named by the address its board sent from, was still listed a second after each close and went only when the stack was deleted (engine note 6.21; the OSC show, with oscxt, leaves the same on the headless engine). Fixed the same day: each show closes every sender's name with its listener (`TestAClosedWindowStopsItsShow`, strengthened first, failed against 8359560's OSC and Art-Net showcases on the headless engine and passes on the fix). That fix needs a Windows pass |
| 2026-11-21 (reported 18:23 UTC) | as the row above (engine `9.7.1-BeyondEngine` build 25923), nothing shown on the screen | the OSC and Art-Net showcases and `artnetxt/examples/artnet-selftest.livecodescript` at c473100 (each file's SHA-256 checked against that commit), the showcases opened, run and closed as in the row above; the self-test as a hidden stack, artnetxt's binding loaded | the socket fix. The Light Board listed `6454`, `127.0.0.1:6454` and `127.0.0.1:49682` (52177 the second time) while it ran, and a second after either kind of close none of them and no frame of its loop, still none at 3 s. OSC Show Surface listed `9000` and `127.0.0.1:9000` and no sender's name (without oscxt it sends nothing), and neither after a close. The Art-Net self-test: Tier 1 32 passed, 0 failed; Tier 2 `[PASS] Tier 2 Art-Net loopback`; 2 s after `runArtnetSelfTest` it listed `9996`, `127.0.0.1:9996` and `127.0.0.1:58187`, and straight after `artnetStopSelfTest` none of them. The Art-Net half of the fix has its Windows pass; the OSC half needs one with oscxt loaded |
| 2026-11-22 (about 04:50 UTC; the fixed stack about 05:15) | Linux x86_64 (a container), headless Chromium (Playwright's), a 1280 x 860 page; OXT-Beyond 0.2.8-dp.2.1's web Stack Player (the release's `web-player.zip`, engine `9.7.1-BeyondEngine`, which links audioxt's committed web archive by SHA-256), in a play page `oxt-community-stacks`' builder made with that release pinned: a frame with no `allow-same-origin` and no microphone | Sound Stage: the stack file `audioxt/examples/build-demo-stack.livecodescript` made from the demo at 566564e, as shared to the gallery, nothing installed (the library is in the engine); one click on the page (a visitor's first gesture) while Play all ran from the open, and later the microphone scene picked | PLAYED through Web Audio, by the demo's own report: before the click the browser held the AudioContext; after it the status line read `audioxt ABI 1; miniaudio 0.11.26 \| playing through Default Playback Device, 44,100 Hz, 2 channels`, every scene of Play all ran in turn (the beat machine's notes and meters, the sound round your head, the synth's four shapes on the oscilloscope, the tape looped) and the card came after the tape. Nobody listened. The microphone scene: the page refused a microphone (`Permissions policy violation: microphone is not allowed in this document`), the capture opened (`Default Capture Device`) and nothing came; after its nine-second wait the reason was on the stage for one frame (the scene's clock was not started again, so its four seconds were already over) and the status line was cut off at its end. Both fixed in the demo the same day (`adMicNone`, `adMicNoSoundLine`; the drive's three new checks fail on the old demo). The stack file made from the fix, played the same way, kept the reason up (on the stage at 13.0 s on its clock, the card by 19.2 s) with the whole line. The drive on that release's Linux desktop engine (`-ui`), over the committed `x86_64-linux` library and the binding compiled by its `lc-compile`: 100/0, and without the extension 21/0 |
| 2026-11-22 (reported 08:10 UTC) | the maintainer's two PCs, driven by Claude: Windows, OXT-Beyond 0.2.8-dp.1 (engine `9.7.1-BeyondEngine` build 25923, 64-bit); Linux x86_64, OXT-Beyond 0.2.8-dp.2's IDE, and 0.2.7-rc.6's standalone engine with `-ui` and no display | oscxt and midixt over the libraries release run 44985328988 committed (0996fba), installed on both: on Windows the bindings compiled by the IDE's own lc-compile and loaded in the running IDE; on Linux the packages `tools/build-lce-packages.py stage` made with rc.6's toolchain, their libraries byte for byte the committed ones, loaded in the running IDE. The shipped self-tests (on Windows in the IDE; on Linux in the standalone engine, since the server engine never delivers a datagram), and the showcases opened hidden and closed (OSC Show Surface and MIDI Stage at c473100 on Windows, whose code differs from 0996fba's only in comments; all three at 0996fba on Linux) | Both members' first desktop IDEs and first Windows engine. Windows: `oscVersion()` 2, `midiVersion()` 2, the ports 0 in and 1 out (Microsoft GS Wavetable Synth 0); `osc-selftest` 29 passed, 0 failed, its Tier 2 UDP loopback PASS and its sockets gone after `oscStopSelfTest`; `midi-selftest` 29 passed, 0 failed, 2 skipped (Windows MM has no virtual ports). OSC Show Surface said "Nothing to set up and no gear needed", MIDI Stage "No MIDI cable here ... Press Sound to hear it through Microsoft GS Wavetable Synth 0"; after each close no socket was listed and nothing was queued: the OSC half of the socket fix, with oscxt loaded. Linux: `osc-selftest` 29 passed, 0 failed, Tier 2 PASS; `midi-selftest` 38 passed, 0 failed, 0 skipped on ALSA, its Tier 3 loopback (a note, a controller, a bend and a SysEx through a virtual port and back) among them: midixt's first MIDI service on the record. The three showcases started in their "Nothing to set up" state (MIDI Stage's virtual port made and found again through ALSA) and left no socket, message or ALSA port after their close. Two things seen there: MIDI Stage offered Sound through `RtMidi Input Client:ShowControl In 130:0`, the port RtMidi makes to read the stage's own cable, which would have played the player's notes into the stage's own input (fixed the same day: `mdsReads`, its test failing first); and two port-less ALSA clients, `RtMidi Input Client` and `RtMidi Output Client`, stayed in the IDE after the stage closed, the shim's two port listers, kept for the life of the process (`midixt/CLAUDE.md`, "As built"). Nobody watched or heard either showcase |
| 2026-11-22 (reported 10:45 UTC) | the maintainer's Linux PC, driven by Claude: OXT-Beyond 0.2.8-dp.2's IDE, midixt installed over 0996fba's library | MIDI Stage rebuilt from 2b3fb81 (with `mdsReads`), opened hidden, closed (the IDE keeps the stack in memory) and opened again | Its Sound line offered no output: "There is no MIDI output here to play through.", where 0996fba's stage had offered the port that reads its own cable; after the close nothing was queued and the stage's ALSA ports were gone. The reopen threw "can't find handler midiControlChange" (a type conversion error) through `openStack` > `mdsStart` > `mdsStop` > `mdsSilence` > `mdsOut`: the close's stop had emptied the cable's handles and left the mode "cable", so the next open's own stop silenced through an empty handle into a typed `Integer` (engine note 6.4). Fixed the same day: the stop leaves no mode to send through (`midixt/CLAUDE.md`); `TestTheStageOpensAgainAfterAClose` failed against the old stage, after either kind of close, and passes. Nobody watched or heard the stage |
| 2026-11-22 (reported 11:14 and 11:16 UTC) | the maintainer's two PCs, driven by Claude: Linux, OXT-Beyond 0.2.8-dp.2's IDE; Windows, OXT-Beyond 0.2.8-dp.1; midixt installed on both over 0996fba's libraries, as in the 08:10 row | MIDI Stage rebuilt from b0e9179 (the reopen fix; the script 81,197 bytes, its SHA-256 `3cb0cc49...91fcbe` checked against that commit), run hidden in the running IDE: opened, closed plainly (the IDE keeps the stack in memory), opened again, closed with messages locked, opened again and closed, then deleted from memory; then once more on each, left playing 10 s and read with `mdsState()` and the text of its stats field before the close | The fix holds where the fault was found. Linux, over the stage's ALSA virtual port: each open said "Nothing to set up: the player sends through a virtual port, "MIDI Stage", and the stage reads it back from your MIDI service. There is no MIDI output here to play through.", and both reopens ran with no error (the step that threw on 2b3fb81's stage); after each close the stack stayed in memory, closed, with nothing queued, and after the last no "MIDI Stage" port was left (ALSA listed System, Midi Through, PipeWire and the shim's two port-less listers). Windows, decoding (no loopback driver): the same sequence, each open clean in about 80 ms with "No MIDI cable here: the stage decodes each message itself. A loopMIDI port makes one. Press Sound to hear it through Microsoft GS Wavetable Synth 0.", and nothing queued after either kind of close. The 10 s of play: on Linux, over the cable `RtMidi Output Client:MIDI Stage 128:0` (its virtual port), 86 messages sent and 86 read back through ALSA, 43 notes timed at 142 ms in all (the stats line: "86 sent   86 read   3 ms send to stage"), 285 frames, no trouble: the stage's own messages through a MIDI service, a first; on Windows, decoding, 86 sent and 86 read, 301 frames ("10 a second"); nothing queued after either close. Nobody watched or heard the stage |
| 2026-11-22 (about 12:43 UTC) | Linux x86_64 (a container), headless Chromium (Playwright's), a 1280 x 760 page; OXT-Beyond 0.2.8-dp.2.1's web Stack Player (the release's `web-player.zip`, engine `9.7.1-BeyondEngine`, which links gamepadxt's committed web archive by SHA-256), in a play page `oxt-community-stacks`' builder made with that release pinned: a frame with no `allow-same-origin` that allows `gamepad` | Gamepad Lab: the stack file shared to the gallery (that repository's pull request 20; its script byte for byte `gamepadxt/examples/gamepad-lab.livecodescript` as of e1450f3), nothing installed (the library is in the engine). Before the page's scripts ran, the test replaced the frame's `navigator.getGamepads` with one that lists a pad of its own: a `standard` mapping with the id "Test Pad (STANDARD GAMEPAD Vendor: 045e Product: 02ea)", 17 buttons and 4 axes, plugged in by a `gamepadconnected` event 8 s after the stack opened; then its button 0 held 0.6 s and its axis 0 set to 1 | READ, by the window's own words: the header read "SDL 3.4.20, gamepadxt ABI 1: reading controllers" and showcase 1 of 5 played on the software pad, each press a line of `gpEvents()`. The test's pad was taken over at once: `connected,258`, then "hello, Xbox One S Controller"; SDL's Emscripten driver named it by the vendor and product in its id (kind `xboxone`, 15 of 26 buttons, 6 of 6 axes, GUID `0300a96b5e040000ea02000000000082`, no rumble, no light). The button read `button,258,south,down` with south held and drawn lit, then up; the stick read 1.00, 0.00 through `gpPadStick` and the game's ball rolled right. The footer read "Controllers: 2", no event pushed out of a full queue and SDL's assertions 0. gamepadxt's first pad through a browser's Gamepad API; no device: the pad was the test's |
| 2026-11-30 (a forum report, 13:23 forum time) | a tester's M4 Mac (macOS, CoreMIDI), a hardware keyboard over USB; an older Yamaha PSR and a Korg Pa4X played its program changes; OXT-Beyond and midixt versions not stated | MIDI Stage as published before this date, its Sound output forced to the keyboard by editing the script | By the tester's account: MIDI Stage ran on the Mac and played the keyboard over USB, its first CoreMIDI and hardware-keyboard run on the record. Sound's automatic pick was a network MIDI session (a CoreMIDI network port the tester uses only for lyric messages), so the keyboard could be used only by editing the script; the Yamaha PSR lost the first note after each program change, the Korg did not. Fixed 2026-11-30: a chooser under Sound picks its output by name, Automatic staying the default and picking what it picked before (`TestYouCanChooseTheOutputSoundPlaysThrough`); and scene 5 sends every program change a sixteenth (134 ms) ahead of the first note in its sound (`TestAProgramChangeComesAheadOfItsNotes`); both failed against the old stage on the headless engine and pass. Whether 134 ms is enough for that PSR is unevidenced: neither fix has met a Mac or a keyboard |
| 2026-12-01 (the board only, no Run all; nothing installed) | Linux x86_64, OXT-Beyond's desktop engine (`9.7.1-OXT` build 25923) run with `-ui`, so with no window on a screen (screenRect 0,0,0,0); the fonts Inter and DejaVu Sans Mono installed; in the cloud session of the pdfxt and docxt branch, merged with main's duckdbxt | `tests/suite-selftest.livecodescript` of that merge, before and after the band was widened (stamps `suite-board-b197b88e371d` and `suite-board-c6c91362cf87`), each as the script of a fresh `xTalkSuiteSelfTest`: `suBuild` dispatched to it, `suRowsFit` asked, every name field's rect and formatted width read back and the card exported as a picture; and the after paste once more with six made-up harness-less keys added to its three board constants, to fill the band | Before: eleven rows at a pitch of 28, the band's fifteen names (docxt the fifteenth) in five lines, the fifth at 530 to 544, above the members caption at 546. After: the rows at a pitch of 26, no row's buttons touching the next row's (the last row's at 401 to 425, the band's caption at 428), the band's lines 14 apart, the fifteen names ending at 514; with the six added, twenty-one names in seven lines, the seventh at 528 to 542. `suRowsFit` true in all three, every word whole, each name one line inside its 152-pixel cell (No Cloud Quick Share's measured 124). Not exercised: Run all, any extension, a row's Run, Show and the filters (row 48), and a desktop IDE's fonts |
| 2026-12-24 (about 01:40 to 03:00 UTC) | Linux x86_64 (a container, Ubuntu 24.04), OXT-Beyond 0.2.9's IDE (engine `9.7.1-BeyondEngine` build 25923), two of them side by side, each on a virtual X display (Xvfb, 1440 x 900, openbox) with a home folder of its own; its own copies of every extension, nothing installed; the web version on 0.2.9's web runtime in headless Chromium (Playwright's) from PHP 8.3's own server on 127.0.0.1 | `nocloud/src/nocloudquickshare.livecodescript` 2.0 (`ncqs-3`), before its first commit, driven through scripts sent to the running stack and its real buttons | Boot self-check 7 passed, 0 failed, all 25 controls; with TorrentXT unloaded 4 passed, 1 skipped. Links, codes, a web page (91 raw HTTP checks, 44 of its editor) and Private over a Tor network of its own, both ways between the two; the web version browser to browser and to and from the desktop, once with an iPhone 13's screen and touch: `nocloud/CLAUDE.md` section 4 lists what ran, what it found and what is still open |
| 2026-12-26 (23:52 UTC, run 52027642081) and 2026-12-27 (00:51 and 00:59 UTC, runs 52034089199 and 52034978284) | GitHub's machines: Windows Server 2025 (x64), macOS 15.8.3 (Apple silicon), Ubuntu 24.04 (x86_64 and ARM); OXT-Beyond 0.2.8's server engines, and 0.2.10's IDE (its "core" download, which has no extension of the suite built in) | The 44 packages of release `v2026.12.26.7`, the files people download. On the server engines, each member's engine self-test over its package (`tools/run-published-selftests.py`). In the IDE (`tools/run-packages-in-ide.py`, started three times over one user's folders): each installed by the command behind the Extension Manager's +, asked for its version or the like, its Dictionary entries counted against its `api.lcdoc`; after a restart asked again, uninstalled, installed anew, uninstalled; after another restart gone, and installed anew | The self-tests: 19 of 19 members on each of the four, and 18 of 18 on the Mac as Intel programs (curlxt's starts the engine itself), none failed. The IDE: 44 of 44 packages on each of the four in the second run (in the first, two were marked wrong on Windows and macOS because the test asked serialxt and gpioxt there for Linux's answer). First engine loads on this record: the `universal-mac` and `arm64-linux` libraries of sodiumxt, torrentxt, enetxt, datachannelxt, box2dxt and coinxt, on macOS and ARM Linux, one call each (row 24 in part). On Windows the folder of each package with a library of its own outlives the uninstall, because the engine keeps the DLL loaded, and the package installs over it, at once and after a restart. render3dxt's ran on a GPU renderer once, on the Mac as an Intel program (Apple's Software Renderer, 93 checks). Not exercised: anything beyond that one call in the IDE, a sound, a camera, a controller, a real serial port or pin, a server, a language or speech model |
| 2026-12-26 and 27 | Linux x86_64 (a container, a virtual display, openbox): OXT-Beyond 0.2.10's IDE for Linux; its IDE for Windows (its "core" download) under Wine 9.0; and OpenXTalk Lite 1.15's IDE scripts (its repository at f7374c05) on that Windows engine under Wine | `serialxt-0.1.0.lce` from the extensions site, by a script with the system's own mouse and keyboard: installed, the Extension Manager opened over it, its Dictionary entries, the demo pasted, saved, reopened and opened from `start-here`, its scenes and buttons clicked, lines typed, a port that is not there refused, uninstalled | 53 checks in each of the two OXT-Beyond IDEs, none failed. With Lite's scripts 52, every step but the look at its Extension Manager, which opened and listed serialxt but threw an error of its own; the same scripts installed, asked and uninstalled all 44 packages. Wine is not Windows, and Lite's scripts were not on Lite's engine. No port was opened |
| 2026-12-27 | the same container, Wine 9.0; the engine HyperXTalk builds 64-bit Windows apps with (it says 0.9.14; `ide/Runtime/Windows/x86-64/Standalone` of its repository at dc1225da) | serialxt's published module and library: its self-test (`serialxt/tests/selftest-in-a-stack.livecodescript`), the demo with the extension, without it and with its library missing, and in a window with the engine's own pointer and keys, and the guide's example | 186 checks; the demo 218, 179 and 12, and 21 in the window; the guide 21; none failed. HyperXTalk's first extension of this suite on the record, and engine note 6.26's leftover error is there too. Its IDE was not run: eight of its scripts use words that only its own IDE engine has |

**Closed row numbers** (never reused; member docs and dated records cite some
of them): 1, 2, 3 (2026-08-08/10); 7, 8, 9, 10 (2026-08-12); 11, 12, 15, 25, 26,
27, 30, 32 (2026-08-17); 13 (2026-08-20); 33 (2026-08-24); 24's builds
(2026-08-27; its engine half stays open); 31 (2026-09-24); 14 (2026-09-26). Row 29 was a note (CI's committed-binary
execution lanes), not a leg; row 36 (archivext) left with its member on
2026-09-21.
