# oscxt

**Open Sound Control for OpenXTalk / the xTalk family (and LiveCode 9.6.3+).**

oscxt builds and reads OSC messages and bundles: the network language of TouchOSC, QLab,
Resolume, SuperCollider, Pure Data, Max and most show-control software. It is
[tinyosc](https://github.com/mhroth/tinyosc) (ISC, vendored) behind the family's flat C shim
and a thin LCB layer. It is a codec: the network is the engine's own UDP sockets.

```
tinyosc (vendored, ISC)
   |- C shim   src/osc_shim.c  ->  oscxt.{so,dll,dylib}     (ABI: osc_*, v2)
        |- LCB binding  src/osc.lcb     (org.openxtalk.library.osc; public osc*)
             |- examples/osc-helpers.livecodescript   (send and route over UDP)
```

It is the OSC third of ShowControl, which joined the suite on 2026-11-21 as **oscxt**,
**midixt** (realtime MIDI) and **artnetxt** (Art-Net lighting). The library id, every handler
and the helpers are ShowControl's, so a stack written for ShowControl's `osc` extension keeps
working.

## What it can do

- **Build** a message from an address and typed arguments: int32, float32, float64, int64,
  timetag, string, blob, and true, false, nil and impulse; bundles of messages and bundles,
  with a timetag.
- **Read** any datagram into an array (address, type tag, arguments; or a bundle's timetag
  and messages, nested), and refuse anything that is not OSC, with a reason.
- **Match** an address against an OSC 1.0 pattern (`?`, `*`, `[a-z]`, `[!a]`, `{a,b}`).
- **The family's rules.** No thread and no callback (rule 1); the shim validates everything
  before tinyosc sees it, and reads a network datagram only at offsets a bounds-checked
  scan proved (rule 2); every builder and parsed message is a generation-tagged handle
  script never sees (rule 4).

What it does not do: open sockets (the engine does), OSC over TCP or SLIP, or schedule a
bundle by its timetag (the timetag is read and written, not acted on).

## Quick taste

```livecodescript
-- with examples/osc-helpers.livecodescript pasted into the stack script
on openCard
   accept datagram connections on port 9000 with message "socketReceived"
end openCard

on scOscMessage pAddress, pArgs, pSender
   if pAddress is "/1/fader1" then set the thumbPosition of scrollbar "Volume" to pArgs[1] * 100
end scOscMessage

on mouseUp
   local tArgs
   scAddArg tArgs, "f", the thumbPosition of scrollbar "Volume" / 100
   scOscSend "192.168.1.20", 7000, "/composition/master", tArgs
end mouseUp
```

[docs/getting-started.md](docs/getting-started.md) carries on from there.

## The showcase: OSC Show Surface

`examples/osc-show-surface.livecodescript` is a control surface and a
virtual rig in one window, talking real OSC over UDP on this computer only. It opens
straight into motion and plays five scenes by itself: faders feeding meters, an XY pad
steering a spotlight, address patterns lighting exactly the lamps OSC 1.0 says they name,
cues sent as timetagged bundles that land whole when they come due, and bad datagrams the
library refuses, each with its reason. Every lamp and meter is drawn from what the rig
READ, never from what the surface meant to send. It carries its helper script, so it is one file: open it from the suite's `start-here.livecodescript`, or paste the whole file into a new stack's script, apply, then close the stack and open it again. It needs the oscxt extension installed; without it the window still opens and says what is missing.

Its engine tests, `tests/lcs/demo_test.livecodescript`, passed on 2026-11-21 in
OXT-Beyond's headless engine (Linux x86_64). The same day it opened in OXT-Beyond
0.2.8-dp.1's IDE on Windows without oscxt installed, drew its window and said what was
missing. That run found the window opening with its left 390 pixels off the screen and the
IDE held for 42 seconds as it opened; both were fixed the same day: it now builds its
window with messages locked and centres it. Built so, it opened there that afternoon in
1.7 seconds, wholly on the screen. Closing its window stops the show, by a close made with
messages locked too: after each close in that IDE a frame of its loop was still queued,
and it now stops itself once its stack is closed, which a second Windows pass saw the same
day. A closed show also left one socket listed, named by the address it sent from (the
suite's engine note 6.21, seen there in the Art-Net showcase and here on Linux); it now
closes that too (that fix needs a Windows pass). With oscxt loaded, its look and its feel
are verified statically; need an OXT pass.

## Status

Joined the suite on 2026-11-21. What has run, and where:

- **Natively**, on x86_64 Linux: every export, the wire-format vectors, and a mutation
  fuzzer over the parser and every getter, clean under ASan/UBSan; a clean-room Python codec
  written from the OSC 1.0 specification agrees with every vector. Every fix oscxt made to
  ShowControl's code has a test that failed against it.
- **On an engine**, the same day, OXT-Beyond's headless engine (9.7.1-OXT, Linux x86_64),
  over a locally built library: the LCB suite under lc-run, and the Script suite in the
  standalone engine with `-ui` (the Script-to-LCB boundary, the helpers, the shipped
  self-test, real UDP through the engine's sockets, and interop with an independent OSC
  peer); on 2026-11-22 both again over the committed `x86_64-linux` library.
- **Committed libraries:** the six desktop ones under `src/code/`, from the suite's
  release-binaries dispatch of 2026-11-22. No Android library.
- **In an IDE**, 2026-11-22, over the committed libraries: on Windows, OXT-Beyond
  0.2.8-dp.1 compiled the binding and loaded it as an installed extension, `oscVersion()`
  answered 2, the shipped self-test passed (29 checks and its UDP loopback) and the
  showcase opened and closed clean; on Linux, 0.2.8-dp.2 loaded it, and the self-test passed
  in the standalone engine.
- **As people install it**, on 2026-12-27: OXT-Beyond 0.2.10's IDE on Windows, macOS and
  Linux (x86_64 and ARM) installed the package from the suite's extensions site
  (`v2026.12.26.7`), and its library loaded, it answered one call and it was there again
  after a restart (the suite's run 52034978284, repeated after every release).
- **Not yet:** more than that one call on a Mac, a real OSC application (TouchOSC, QLab,
  Max) and Android: there it is verified statically; needs an OXT pass.

## Building and testing

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DOSCXT_BUILD_TESTS=ON && cmake --build build && ctest --test-dir build
python3 tools/run-lcb-tests.py --oxt-bin <OXT bin folder> --build-dir build
python3 tools/run-lcs-tests.py --oxt-bin <OXT bin folder> --build-dir build
bash tools/run-gates.sh
```

[docs/building.md](docs/building.md) has the details.

## Documentation

- [docs/getting-started.md](docs/getting-started.md) - install, send, receive, the types and
  how numbers cross, bundles and patterns, the self-test, troubleshooting.
- [docs/api-reference.md](docs/api-reference.md) - every `osc*` handler, generated from the
  binding's doc blocks.
- [docs/building.md](docs/building.md) - builds, sanitizers, the fuzzer, the test layers,
  the gates.
- [CLAUDE.md](CLAUDE.md) - rules and gotchas for anyone changing this member.

## License

MIT (see [LICENSE](LICENSE)). tinyosc is ISC; [THIRD-PARTY-LICENSES.md](THIRD-PARTY-LICENSES.md)
carries its notice.

<!-- ==== SUITE RELATIONSHIP BEGIN (generated by tools/sync-member-readmes.py in the xTalk suite from tools/member-registry.py and the carried-copy registries; do not edit inside the markers) ==== -->

## Relationship to the xTalk suite

oscxt is developed in the **xTalk suite** monorepo at https://github.com/SethMorrowSoftware/xtalk-suite, as its
`oscxt/` member, and PUBLISHED from there into this repository,
https://github.com/SethMorrowSoftware/oscxt: once a change lands on the suite's `main` and
the suite's gates pass, the suite's `tools/publish-members.py` replays it
here as a commit carrying a `Suite-Commit:` trailer that names the suite
commit it came from. The suite is the source of truth; this repository is
its published copy, one commit for each change to `oscxt/` that landed on
the suite's `main`.

**Contributing.** Please open issues and pull requests at the suite. A pull
request opened here is not lost - the suite brings it home with
`python3 tools/publish-members.py port oscxt --ref pull/<n>/head`, keeping its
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

- This member's own library, embedded into its own stacks by the same tool so each is one file to paste: `examples/osc-show-surface.livecodescript` carries `examples/osc-helpers.livecodescript`.
- `tools/build-api-reference.py`, `tools/check-livecodescript.py`, `tools/run-lcb-tests.py`, `tools/run-lcs-tests.py`: byte-identical copies of the family's unified tooling, held identical across members by the suite's `tools/check-checker-drift.py` and fixture-tested there by `tools/test-checker.py`.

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
