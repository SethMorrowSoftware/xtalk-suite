# camxt

**Webcams, for OpenXTalk / the xTalk family.**

camxt lets xTalk script show a webcam's live picture in an image, take snapshots, change
the camera's settings (exposure, focus, brightness and the rest) and hand frames to
anything that reads a picture, such as a barcode or text reader. It comes with a
**simulated camera** that runs on every platform, so a stack can be written and tested on
a machine with no camera at all. It wraps
[openpnp-capture](https://github.com/openpnp/openpnp-capture) (MIT) behind the family's
flat C shim and a thin LCB layer:

```
openpnp-capture 0.0.30 (vendored)     Video4Linux2 / DirectShow / AVFoundation
   |- C++ shim   src/cam_shim.cpp  ->  camxt.{so,dll,dylib}     (ABI: cmx_*, v1)
        |- LCB binding  src/camxt.lcb    (org.openxtalk.library.camxt; public cam*)
```

## What it can do

- **List the cameras** of the computer, with each one's name, a text that tells it from
  another of the same model, and every picture size and frame rate it offers.
- **Open one** at the size nearest the one you want, several at once if you like.
- **Read frames** as an image's `imageData`, ready to set, or as RGB, RGBA or grey bytes.
- **Mirror, flip and shrink** the picture on the way out (a face expects a mirror; a
  smaller picture is much quicker to draw).
- **Settings**: exposure, focus, zoom, white balance, gain, brightness, contrast,
  saturation, gamma, hue, sharpness, backlight compensation and mains frequency, each with
  its range, its maker's default and its automatic, where the camera has them.
- **A simulated camera** with the same calls and the same refusals, on Windows, macOS and
  Linux. It shows a test picture, or any picture the stack feeds it, on a clock the stack
  moves (for exact tests) or the real one (for trying a stack at a desk).
- **The family's rules.** The camera's frames arrive on a thread of the native library,
  which keeps only the newest; the stack takes it from its own timer, so nothing calls
  script from another thread (rule 1). Nothing throws across the boundary (rule 2). A
  camera is a generation-tagged integer handle, and a stale one is a harmless no-op
  (rule 4).

## Quick taste

A live picture in an image named "view":

```livecodescript
local sCamera

on openStack
   if camCount() > 0 then
      put camOpen(1, camFindFormat(1, 640, 480, 30)) into sCamera
   else
      put camOpenSimulator(640, 480, 30, true) into sCamera -- no camera here: simulate one
   end if
   if sCamera is 0 then
      answer camLastError()
      exit openStack
   end if
   get camSetMirror(sCamera, true)
   set the width of image "view" to camWidth(sCamera)
   set the height of image "view" to camHeight(sCamera)
   send "showCamera" to me in 50 milliseconds
end openStack

on showCamera
   if camGrab(sCamera) then set the imageData of image "view" to camFrame(sCamera)
   send "showCamera" to me in 50 milliseconds
end showCamera

on closeStack
   get camCloseAll()
end closeStack
```

[docs/getting-started.md](docs/getting-started.md) carries on from there.

## Platforms

**Windows** (DirectShow), **macOS** (AVFoundation) and **Linux** (Video4Linux2), 64-bit
and, on Windows and Linux, 32-bit. Not Android (openpnp-capture has no camera code for
it) and not the web.

On a Mac the application must be allowed to use the camera, and must say why it wants it
(an `NSCameraUsageDescription` in its Info.plist): `camPermission()` says how that stands,
and until the answer is yes the library finds no camera, with a sentence saying why,
rather than let macOS close the application.

## Status

Joined the suite on 2026-12-06. What has run, and where:

- **Natively**, on x86_64 Linux: the smoke test calls every export of the shim on the
  simulated camera (frames on its clock, every pixel of the test picture in all four
  layouts, mirror, flip, shrink, settings, fed pictures, sixteen handles, every refusal,
  dead handles), 491 checks, clean under ASan/UBSan with no leak, in both builds: with
  openpnp-capture and libjpeg-turbo compiled in, and the simulated camera alone. A second
  test (`tests/fuzz_test.c`) makes random calls with random arguments.
- **On an engine**, the same day: `tests/engine-selftest.lc` ran on OXT-Beyond's headless
  Linux server engine (9.7.1-OXT, x86_64) over a locally built library: 69 checks, none
  failed. It loaded the module, passed the ABI check, read frames as binary data and
  compared every byte with the test picture, fed a picture in and read it back, read
  settings and camera information as arrays, and called every public handler once.
- **One real camera, on Windows.** 2026-12-06, in OXT-Beyond's IDE on Windows (engine 9.7.1-BeyondEngine, x86_64), with the `x86_64-win32` library of that day's release dispatch installed from `camxt-0.1.0.lce` and a Logitech HD Pro Webcam C920:
  the camera was listed by name with its 35 formats (YUY2 and Motion-JPEG, to 1920 by
  1080); it was opened at 320 by 240, 640 by 480 and 1280 by 720 (shrunk by 2) and its
  frames shown live in an image, 20 a second on screen of the 24 it sent at 1280 by 720;
  mirror and flip changed the picture; brightness was read (0 to 255, at 128) and changed;
  a frame was exported as a PNG; the camera was closed and opened again several times. A
  sample stack built that evening through the IDE did all of it. That run also found that
  an image in the IDE compresses each frame it is given unless `the paintCompression` is
  "rle" (docs/getting-started.md, "In the IDE").
- **Not yet.** Every other system and camera: no webcam has been opened on macOS or
  Linux, the macOS permission question has never been asked, and the 32-bit Windows
  library has been loaded by nothing. On Windows, not tried: two cameras at once, a camera
  another program holds, unplugging while open, and any setting but brightness. The native
  lane opens the Linux kernel's own test camera (`vivid`) where a CI machine can load it,
  which is a real Video4Linux2 device and not a webcam. Beyond the records above it is
  verified statically; needs an OXT pass with a camera on macOS and Linux.

## Building and testing

```sh
cmake -S . -B build -DCAMXT_BUILD_TESTS=ON -DCMAKE_BUILD_TYPE=Release && cmake --build build -j && (cd build && ctest)
cmake -S . -B build-asan -DCAMXT_BUILD_TESTS=ON -DCAMXT_SANITIZE=address && cmake --build build-asan -j && (cd build-asan && ctest)
bash tools/run-gates.sh
```

A C++17 compiler and CMake 3.22. On Linux the build fetches libjpeg-turbo at a pinned
commit; elsewhere nothing is fetched. [docs/building.md](docs/building.md) has the details.

## Documentation

- [docs/getting-started.md](docs/getting-started.md) - a live picture, snapshots, choosing
  a camera and a size, settings, reading barcodes, the simulated camera, what goes wrong.
- [docs/api-reference.md](docs/api-reference.md) - every `cam*` handler, generated from the
  binding's doc blocks.
- [docs/building.md](docs/building.md) - builds, sanitizers, the tests, the gates.
- [CLAUDE.md](CLAUDE.md) - rules and gotchas for anyone changing this member.

## License

MIT (see [LICENSE](LICENSE)). openpnp-capture is MIT, and the Linux library carries
libjpeg-turbo (the IJG License and the Modified BSD License):
[THIRD-PARTY-LICENSES.md](THIRD-PARTY-LICENSES.md) has their notices and texts.

<!-- ==== SUITE RELATIONSHIP BEGIN (generated by tools/sync-member-readmes.py in the xTalk suite from tools/member-registry.py and the carried-copy registries; do not edit inside the markers) ==== -->

## Relationship to the xTalk suite

camxt is developed in the **xTalk suite** monorepo at https://github.com/SethMorrowSoftware/xtalk-suite, as its
`camxt/` member, and PUBLISHED from there into this repository,
https://github.com/SethMorrowSoftware/camxt: once a change lands on the suite's `main` and
the suite's gates pass, the suite's `tools/publish-members.py` replays it
here as a commit carrying a `Suite-Commit:` trailer that names the suite
commit it came from. The suite is the source of truth; this repository is
its published copy, one commit for each change to `camxt/` that landed on
the suite's `main`.

**Contributing.** Please open issues and pull requests at the suite. A pull
request opened here is not lost - the suite brings it home with
`python3 tools/publish-members.py port camxt --ref pull/<n>/head`, keeping its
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
