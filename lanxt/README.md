# lanxt

**Find each other on the local network, for OpenXTalk / the xTalk family.**

lanxt is mDNS and DNS-SD (the system behind Bonjour and zeroconf) for xTalk script: a stack
announces a service, other stacks and other programs on the same network find it, and nobody
types an address or runs a server. It also finds what is already out there: printers,
speakers, web servers, Raspberry Pis, anything that announces itself. It wraps
[mjansson/mdns](https://github.com/mjansson/mdns) (public domain) behind the family's flat C
shim and a thin LCB layer:

```
mjansson/mdns 1.4.3 (one header, vendored)          the DNS packets
   |- C shim   src/lan_shim.c  ->  lanxt.{so,dll,dylib}      (ABI: lnx_*, v1)
        |- LCB binding  src/lanxt.lcb     (org.openxtalk.library.lanxt; public lan*)
```

## What it can do

- **Announce a service**: a name people see, a type such as `_mychat._tcp`, the port your
  stack listens on, and TXT entries (a version, a room, a public key) for whoever finds it.
- **Browse for a type**: every service of it becomes a `found` event with its host, port, IP
  addresses and TXT entries; `updated` when those change; `lost` when it is withdrawn or has
  not been heard from in time.
- **See what is on the network**: every service type any machine announces, for an explorer.
- **Resolve a `.local` name** to its addresses.
- **Try it with no network.** A loopback context talks only to other loopback contexts in the
  same program, through the same code, so a stack can be built and tested on a train.
- **The family's rules.** There is no thread: everything happens inside `lanPoll`, which the
  stack calls from a timer, so nothing can call script from anywhere else (rule 1). The shim
  is C and nothing throws (rule 2). A context is a generation-tagged integer handle, and a
  stale one is a harmless no-op (rule 4). Packets are other people's bytes: what is kept from
  them is capped, and a damaged one is dropped.

## Quick taste

Two copies of this stack on one network list each other:

```livecodescript
local sLan, sService

on openStack
   put lanOpen() into sLan
   accept connections on port 4000 with message "peerConnected"
   put lanAnnounce(sLan, "Chat on " & lanHostName(sLan), "_mychat._tcp", 4000) into sService
   get lanBrowse(sLan, "_mychat._tcp")
   send "lanTick" to me in 250 milliseconds
end openStack

on lanTick
   local tEvent
   if lanPoll(sLan) > 0 then
      repeat
         put lanNextEvent(sLan) into tEvent
         if tEvent["kind"] is empty then exit repeat
      end repeat
      put lanServices(sLan, "_mychat._tcp") into field "peers"
   end if
   send "lanTick" to me in 250 milliseconds
end lanTick

on closeStack
   lanClose sLan
end closeStack
```

[docs/getting-started.md](docs/getting-started.md) carries on from there.

## Platforms

Windows, macOS and Linux. Not Android (an app hears multicast only while it holds a Wi-Fi
MulticastLock, which is Java's to take) and not the web (a browser has no UDP). Packets
travel over IPv4; the IPv6 addresses a found service has are still reported.

## Status

Joined the suite on 2026-12-06. What has run, and where:

- **Natively**, on x86_64 Linux: the smoke test calls every export of the shim on loopback
  contexts (announce, browse, a late joiner, a change, a goodbye, a silent disappearance,
  packets built by hand and damaged ones, dead handles), clean under ASan/UBSan with no
  leak, and then announces and finds a service over real multicast between two sockets on
  one machine. A second test (`tests/fuzz_test.c`) makes random calls and throws random and
  damaged packets at the contexts.
- **On an engine**, the same day: `tests/engine-selftest.lc` ran on OXT-Beyond's headless
  Linux server engine (9.7.1-OXT, x86_64) over a locally built library: 57 checks, none
  failed. It loaded the module, passed the ABI check, announced and found services with
  names beyond ASCII and TXT entries as text and as bytes, read every event as an array, and
  called every public handler once.
- **As people install it**, on 2026-12-26: the package from the suite's extensions site
  (`v2026.12.26.6`) passed the same self-test on OXT-Beyond 0.2.8's server engines for Linux
  (x86_64 and ARM), Windows and macOS (Apple silicon, and as an Intel program): 57 checks on
  each, none failed (the suite's `published-selftests.yml`, run 52009337041). On 2026-12-27
  OXT-Beyond 0.2.10's IDE on Windows, macOS and Linux (x86_64 and ARM) installed the next
  release's (`v2026.12.26.7`), and it loaded, answered one call and was there again after a
  restart (run 52034978284). The suite repeats both after every release. The libraries in it
  are the ones in `src/code/`, from a release build of 2026-12-06.
- **Not yet:** two MACHINES have not found each other with it on the record, nothing has been
  found from or by another mDNS program (Avahi, Bonjour, a printer), and an IDE has made that one
  call and no more. Beyond the records above it is verified statically; needs an OXT pass.

## Building and testing

```sh
cmake -S . -B build -DLANXT_BUILD_TESTS=ON -DCMAKE_BUILD_TYPE=Release && cmake --build build -j && (cd build && ctest)
cmake -S . -B build-asan -DLANXT_BUILD_TESTS=ON -DLANXT_SANITIZE=address && cmake --build build-asan -j && (cd build-asan && ctest)
bash tools/run-gates.sh
```

A C compiler and CMake 3.22 are all it needs; nothing is fetched.
[docs/building.md](docs/building.md) has the details.

## Documentation

- [docs/getting-started.md](docs/getting-started.md) - announcing, browsing, events, TXT
  entries, the timer, what can go wrong on a real network.
- [docs/api-reference.md](docs/api-reference.md) - every `lan*` handler, generated from the
  binding's doc blocks.
- [docs/building.md](docs/building.md) - builds, sanitizers, the tests, the gates.
- [CLAUDE.md](CLAUDE.md) - rules and gotchas for anyone changing this member.

<!-- ==== SUITE RELATIONSHIP BEGIN (generated by tools/sync-member-readmes.py in the xTalk suite from tools/member-registry.py and the carried-copy registries; do not edit inside the markers) ==== -->

## Relationship to the xTalk suite

lanxt is developed in the **xTalk suite** monorepo at https://github.com/SethMorrowSoftware/xtalk-suite, as its
`lanxt/` member, and PUBLISHED from there into this repository,
https://github.com/SethMorrowSoftware/lanxt: once a change lands on the suite's `main` and
the suite's gates pass, the suite's `tools/publish-members.py` replays it
here as a commit carrying a `Suite-Commit:` trailer that names the suite
commit it came from. The suite is the source of truth; this repository is
its published copy, one commit for each change to `lanxt/` that landed on
the suite's `main`.

**Contributing.** Please open issues and pull requests at the suite. A pull
request opened here is not lost - the suite brings it home with
`python3 tools/publish-members.py port lanxt --ref pull/<n>/head`, keeping its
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

- `tools/check-livecodescript.py`, `tools/check-shim-coverage.py`, `tools/test-shim-coverage.py`: byte-identical copies of the family's unified tooling, held identical across members by the suite's `tools/check-checker-drift.py` and fixture-tested there by `tools/test-checker.py`.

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

## License

MIT (see [LICENSE](LICENSE)). mjansson/mdns is public domain (the Unlicense); its text is in
the same file.
