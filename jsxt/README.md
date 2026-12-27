# jsxt

**JavaScript inside a stack, for OpenXTalk / the xTalk family.**

jsxt runs JavaScript, and libraries written in it, from xTalk script: no browser widget, no
network, the same on every platform. It binds [QuickJS-ng](https://github.com/quickjs-ng/quickjs)
(MIT), a small and complete JavaScript engine (ES2023: classes, modules, promises, async
functions, typed arrays, BigInt), behind the family's flat C shim and a thin LCB layer:

```
QuickJS-ng 0.18.0 (pinned to a commit, static)        the JavaScript engine
   |- C shim   src/js_shim.c  ->  jsxt.{so,dll,dylib}       (ABI: jsx_*, v1)
        |- LCB binding  src/jsxt.lcb       (org.openxtalk.library.jsxt; public js*)
```

## What it can do

- **Run scripts** in a context (one JavaScript world; up to 64 at once, sharing nothing).
  `jsEval` returns the value of the last expression as text: a string as it is, a number in
  JavaScript's spelling, an object or an array as JSON.
- **Use JavaScript libraries.** Evaluate a library's source once and call it with `jsCall`,
  passing arguments as a JSON array, so no value is ever pasted into source. Libraries
  published as ES modules are registered with `jsModuleAdd` and imported by name.
- **Move data both ways**: text (any Unicode, a NUL included), numbers, booleans, JSON, and
  binary data as a `Uint8Array` in and as bytes out.
- **Timers and promises.** `setTimeout`, `setInterval` and promises work; timers run when the
  stack calls `jsPump`, so nothing runs behind the stack's back.
- **Hear from a script.** `console.log` lines and `xtalk.post(name, value)` messages wait in
  the context until the stack takes them with `jsNextEvent`.
- **Stay in charge.** A script can reach nothing outside its context: there is no file,
  network or process access in it at all. One call may run for 10 seconds and a context may
  hold 256 MB unless you say otherwise, so `while (true) {}` is an error message, not a
  frozen IDE. A script that throws returns empty and sets `jsLastError()`; it never raises an
  xTalk error.
- **The family's rules.** Nothing runs off the caller's thread (rule 1). The shim is C, so
  nothing can throw across the boundary, and every buffer crosses with its length (rule 2).
  A context is a generation-tagged integer handle, and a stale one is a harmless no-op
  (rule 4).

## Quick taste

```livecodescript
local sJS

on openStack
   put jsContextCreate() into sJS
   -- load a library once: here, one written on the spot
   get jsEval(sJS, "function slug(s) { return s.toLowerCase().trim().replace(/[^a-z0-9]+/g, '-') }")
end openStack

on closeStack
   jsContextClose sJS
end closeStack

on mouseUp
   put jsCall(sJS, "slug", JsonExport(field "title")) into field "slug"
   if jsFailed(sJS) then answer jsLastError()
end mouseUp
```

[docs/getting-started.md](docs/getting-started.md) carries on from there.

## Status

Joined the suite on 2026-12-06. What has run, and where:

- **Natively**, on x86_64 Linux: the smoke test calls every export of the shim and checks what
  comes back (values both ways, errors, the three limits, modules, timers, promises, events,
  dead handles), clean under ASan/UBSan with no leak; a second test (`tests/fuzz_test.c`)
  makes random calls with random and damaged scripts. It found a use-after-free inside
  QuickJS-ng when a context is closed over a module that never finishes loading, which the
  shim now avoids and the smoke test keeps as a case.
- **On an engine**, the same day: `tests/engine-selftest.lc` ran on OXT-Beyond's headless
  Linux server engine (9.7.1-OXT, x86_64) over a locally built library: 92 checks, none
  failed. It loaded the module, passed the ABI check, moved text (beyond ASCII, with a NUL)
  and binary data both ways, ran modules, timers and promises, read events, and called every
  public handler once.
- **As people install it**, on 2026-12-26: the package from the suite's extensions site
  (`v2026.12.26.6`) passed the same self-test on OXT-Beyond 0.2.8's server engines for Linux
  (x86_64 and ARM), Windows and macOS (Apple silicon, and as an Intel program): 92 checks on
  each, none failed (the suite's `published-selftests.yml`, run 52009337041). On 2026-12-27
  OXT-Beyond 0.2.10's IDE on Windows, macOS and Linux (x86_64 and ARM) installed the next release's
  (`v2026.12.26.7`), and it loaded, answered one call and was there again after a restart (run
  52034978284). The suite repeats both after every release. The libraries in it are the ones in
  `src/code/`, from release builds of 2026-12-06 and 2026-12-25.
- **Not yet:** an IDE has made that one call and no more, and no engine on Android or the
  web has loaded it. Beyond the records above it is verified statically; needs an OXT pass.

## Building and testing

```sh
cmake -S . -B build -DJSXT_BUILD_TESTS=ON -DCMAKE_BUILD_TYPE=Release && cmake --build build -j && (cd build && ctest)
cmake -S . -B build-asan -DJSXT_BUILD_TESTS=ON -DJSXT_SANITIZE=address && cmake --build build-asan -j && (cd build-asan && ctest)
bash tools/run-gates.sh
```

A C compiler and CMake 3.22 are all it needs; QuickJS-ng is fetched at configure time.
[docs/building.md](docs/building.md) has the details.

## Documentation

- [docs/getting-started.md](docs/getting-started.md) - contexts, values, libraries, timers,
  events, the limits.
- [docs/api-reference.md](docs/api-reference.md) - every `js*` handler, generated from the
  binding's doc blocks.
- [docs/building.md](docs/building.md) - builds, sanitizers, the tests, the gates.
- [CLAUDE.md](CLAUDE.md) - rules and gotchas for anyone changing this member.

<!-- ==== SUITE RELATIONSHIP BEGIN (generated by tools/sync-member-readmes.py in the xTalk suite from tools/member-registry.py and the carried-copy registries; do not edit inside the markers) ==== -->

## Relationship to the xTalk suite

jsxt is developed in the **xTalk suite** monorepo at https://github.com/SethMorrowSoftware/xtalk-suite, as its
`jsxt/` member, and PUBLISHED from there into this repository,
https://github.com/SethMorrowSoftware/jsxt: once a change lands on the suite's `main` and
the suite's gates pass, the suite's `tools/publish-members.py` replays it
here as a commit carrying a `Suite-Commit:` trailer that names the suite
commit it came from. The suite is the source of truth; this repository is
its published copy, one commit for each change to `jsxt/` that landed on
the suite's `main`.

**Contributing.** Please open issues and pull requests at the suite. A pull
request opened here is not lost - the suite brings it home with
`python3 tools/publish-members.py port jsxt --ref pull/<n>/head`, keeping its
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

MIT (see [LICENSE](LICENSE)). QuickJS-ng is its authors', under the MIT license; its text is
in the same file.
