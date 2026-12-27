# render3dxt

**A textured 3D renderer for OpenXTalk / the xTalk family: a scene goes in, a picture comes out.**

render3dxt draws a 3D scene into an ordinary image control. A stack describes meshes,
materials, lights and a camera; one call returns the finished picture as `imageData`, and the
stack sets it on an image. There is no window of its own: the picture is made on the
processor, inside the library, on several threads, so it works wherever an OXT stack does and
looks the same everywhere. Since 0.2.0 a scene can ask for the graphics card instead
(`r3SceneSetRenderer sScene, "auto"`), which lights every pixel, smooths edges, filters
textures and adds shadows and normal maps, and hands back the same `imageData`. Since 0.3.0
a scene holds 32 lights (8 before), and the graphics card can add bloom, the glow of bright
and glowing things spreading past their edges (`r3SceneSetBloom`). Since 0.4.0 a scene can
have a sky: a panorama seen wherever nothing is drawn, on both renderers (`r3SceneSetSky`).

```
stb_image + fast_obj (pinned, compiled in)              pictures and models from files
   |- C shim   src/render3d_shim.c  ->  render3dxt.{so,dll,dylib}   (ABI: r3x_*, v4)
   |     + src/render3d_gpu.c: the GPU renderer, OpenGL 3.3 / OpenGL ES 3 / WebGL 2,
   |       every system library opened at run time (nothing more is linked)
        |- LCB binding  src/render3dxt.lcb     (org.openxtalk.library.renderthreed; public r3*)
```

It is the drawing half of a pair. [box3dxt](https://github.com/SethMorrowSoftware/box3dxt)
simulates and tells you where things are; render3dxt shows them. Neither needs the other, and
they are made to meet: the same world (y up, metres, a rotation as a quaternion), the same
transform text, the same camera numbers, and one call that carries a whole physics step to
the picture.

## What it can do

- **Models.** Wavefront OBJ files with their material files and the pictures those name
  (`r3MeshLoadObj`), or the same from text with nothing read from disk (`r3MeshParseObj`);
  boxes, planes, spheres, cylinders and capsules made to measure; a mesh built a vertex and a
  triangle at a time; a mesh from a list of triangles as text.
- **Textures.** PNG, JPEG, BMP and TGA from a file or from bytes, an image control's own
  `imageData`, or a checkerboard made on the spot. Smooth or sharp, repeating or clamped,
  with see-through cut-outs.
- **Materials.** Colour, texture, a highlight, glow, flat or smooth shading, one or two
  sides. A node can wear its own material over a shared mesh.
- **Lights and air.** Sun-like and lamp-like lights (eight a scene), ambient light, distance
  fog, a background colour.
- **A camera you can reason about.** An eye, a target and a field of view. `r3SceneProject`
  says where a point of the world lands in the picture and `r3SceneRay` says where a point of
  the picture leads into the world.
- **Clicking on things.** `r3ScenePick` returns the node under a point of the picture and
  `r3HitText` the exact place it was hit; `r3SceneRayCast` does the same along any ray.
- **Smooth edges.** One to four samples each way per pixel (`r3SceneSetSupersample`).
- **The graphics card, when asked.** `r3SceneSetRenderer` chooses `"cpu"` (the default,
  unchanged), `"gpu"` or `"auto"` (a real graphics card, else the processor). The GPU
  renderer is OpenGL 3.3 on Windows and macOS, OpenGL ES 3 through EGL on Linux and Android,
  and WebGL 2 in a browser, all opened at run time, so a machine without them simply draws
  on the processor. It lights every pixel rather than every corner (a lamp over the middle
  of a big floor lights it), multisamples edges, filters textures with mipmaps, and draws
  what the processor does not: shadows from the sun (`r3LightSetCastsShadows`,
  `r3NodeSetShadowCaster`, `r3SceneSetShadowDistance`) and normal maps
  (`r3MaterialSetNormalMap`). `r3GpuIsAvailable` and `r3GpuInfo` say what is there. A GPU
  that fails hands the scene back to the processor for good: asking for it never makes a
  picture fail.
- **Speed.** Everything per pixel is native and spread over the processor's cores. The
  picture is identical whatever the thread count. A picture can be begun and taken a frame
  later (`r3SceneRenderBegin`), so the engine's one script thread never waits for it.
- **The family's rules.** No thread ever runs script: a drawing thread lives for one
  picture and is joined, before `r3SceneRender` returns or, for a picture begun, by the next
  call that names a handle (rule 1). Every export checks its handles and numbers before
  it uses them, and a refused call returns 0 or empty with a reason in `r3LastError()`: a
  frame loop cannot be stopped by a bad number (rule 2). Results that are several numbers
  cross as one short text (rule 3). Every handle is a generation-tagged integer, and a stale
  one is a harmless no-op (rule 4).

## Quick taste

```livecodescript
local sScene, sCrate

on showCrate
   put r3SceneCreate() into sScene                    -- comes with a camera and a light
   put r3NodeCreate(sScene, r3MeshBox(0.5, 0.5, 0.5)) into sCrate
   r3NodeSetMaterial sCrate, r3MaterialCreate(200, 120, 60)
   r3SceneSetCamera sScene, 2, 2, 4,  0, 0, 0,  50    -- eye, target, field of view
   set the imageData of image "View" to r3SceneRender(sScene, 640, 480)
end showCrate
```

Image "View" must be 640 by 480. With box3dxt, a frame of a simulation is four lines:

```livecodescript
b3WorldStep sWorld, 1/60, 4
get b3WorldUpdateMoves(sWorld)
get r3SceneApplyMoves(sScene, b3MovesText())          -- every moved body's node follows it
set the imageData of image "View" to r3SceneRender(sScene, 640, 480)
```

[docs/getting-started.md](docs/getting-started.md) carries on from there, and
[examples/render3d-physics-demo.livecodescript](examples/render3d-physics-demo.livecodescript)
is that loop as a whole stack: crates, balls and a gem falling, a camera you drag, things
you click to kick.

## Status

Joined the suite on 2026-11-20. What has run, and where:

- **Natively**, on x86_64 Linux: the smoke test calls every export of the shim and checks
  the pictures by reading pixels back; it is clean under ASan/UBSan, and under TSan for the
  drawing threads. A random-call test (`tests/fuzz_test.c`) throws valid, stale and hostile
  arguments at every export. Both also pass as a 32-bit build and as WebAssembly under node.
- **On an engine**, the same day, OXT-Beyond's headless Linux server engine (9.7.1-OXT,
  x86_64) over locally built libraries, three tests: `tests/engine-selftest.lc` (the module
  loads, the ABI check passes, scenes built from script draw the pixels they should, every
  public handler is called); `tests/engine-interop.lc` (box3dxt loaded beside it: a Box3D
  simulation is drawn and the picture agrees with where Box3D says the bodies are); and
  `tests/engine-demo.lc` (the demo stack is opened and driven: its window's controls are
  built, its boot self-check is green, frames run on the timer, the buttons act, closing
  frees everything).
- **In a desktop IDE:** OXT-Beyond 0.2.8-dp.2 on Linux x86_64, 2026-11-20, with locally
  built libraries installed as extensions. The demo's window was built, its boot self-check
  read 11 passed, the picture was seen and recorded, and a real pointer dragged the camera,
  kicked a thing and pressed every button. It showed 57 pictures a second with nine things
  falling and 50 to 52 with about fifty (20 before the demo stopped the engine encoding a
  PNG of every frame and began its pictures in the background).
- **On Windows:** OXT-Beyond 0.2.8-dp.1, 64-bit, under a dark system appearance, with a
  locally built library, 2026-11-21 (UTC). The demo first drew its scene (7.8 ms a
  picture on six threads) with its words white on white; its rebuilt look was then readable
  throughout, and the faults that run showed (the corner's badge, the self-check printed twice
  after a quick reopen, the far floor shimmering) were fixed after it. Those last fixes, the
  wheel and the painted buttons' hover have not run there. Later that day the demo as merged
  opened on the same machine with its boot self-check green (12 passed, 0 failed, 0 skipped).
- **In a browser:** a locally built OXT-Beyond web engine with the web archive linked (not a
  released engine), in Chromium, 2026-11-21. OXT-Beyond's Render3D Tour played at 59 to 60
  pictures a second (2.2 ms a picture, on the one thread the web build draws on) and the demo
  at 34 to 36 (about 10 ms a picture, textures on), its boot self-check green. That was the
  archive as first committed; the one committed now carries a fix that frees a model's
  material the script had moved out of its slot (nothing it draws changed), and has run its
  own tests under node.
- **The GPU renderer** (0.2.0, ABI 2, 2026-11-30), on x86_64 Linux through EGL with Mesa's
  llvmpipe (a processor standing in for a graphics card): the smoke test draws the same
  scene on both renderers and they agree to a mean of 0.01 per channel, then checks
  per-pixel lamps and fog, shadows, normal maps, multisampled edges, begun pictures, meshes
  edited after the GPU copied them and everything freed; clean under ASan/UBSan and TSan
  (driver libraries suppressed), and in the random-call test. In headless Chromium
  (WebGL 2 over SwiftShader) the web build of the smoke test passed, the renderers agreeing
  to 0.09. On OXT-Beyond's Linux server engine `tests/engine-selftest.lc` drew a GPU
  picture through the binding. The Windows (WGL) and macOS (CGL) contexts are compiled by
  the native lanes. A real graphics card first drew through the Windows one on 2026-12-03:
  in OXT-Beyond's IDE on 64-bit Windows (9.7.1-BeyondEngine), with the `x86_64-win32`
  library of the suite's v2026.12.01.5 package (the committed one, byte for byte) installed
  over 0.1.0 without a restart, `r3GpuInfo()` answered OpenGL 3.3.0 NVIDIA 610.88, NVIDIA
  GeForce GTX 1650 SUPER, hardware, and box3dxt's Orb Island drew its first island on the
  card with the sun's shadows: a picture of 768 by 456 in 7.3 ms against 18.8 on the
  processor (thirty of each, drawn at once with the screen locked). An engine first drew
  through the macOS one on 2026-12-26: OXT-Beyond 0.2.8's server engine, as an Intel
  program on a GitHub Mac, with the published package's library and Apple's Software
  Renderer in place of a card (`tests/engine-selftest.lc`: 93 checks, none failed, the
  suite's run 52027642081). The smoke test's own checks have not run on a real card, and no
  real card has drawn through the macOS context: for those, verified statically; needs an
  OXT pass.
- **32 lights and bloom** (0.3.0, ABI 3, 2026-12-01), on the same machine: the smoke test
  lights a face by the 32nd of 32 lights on both renderers and 32 patches of floor by 32
  lamps on the GPU, and holds bloom to what it must do (light spreading past a glowing box's
  edge, in its colour, fading, farther with a wider spread, from a multisampled picture and
  a begun one) and must not (the corner untouched; strength 0, a glow lost in fog, or a
  surface under the threshold giving the picture without bloom to the byte; the processor's
  picture unchanged by it); clean under ASan/UBSan. `tests/engine-selftest.lc` drew a bloom
  through the binding on the Linux server engine. No real graphics card has run either:
  verified statically; needs an OXT pass.
- **A sky** (0.4.0, ABI 4, 2026-12-04), the processor's half, on x86_64 Linux with a
  library built there (its two readers stood in for by libpng and a small OBJ reader, since
  the real ones are fetched at configure time and were not): the smoke test holds a sky to
  what it must do (the pixel a direction should show, from every bearing and height and
  straight up and down, where the camera's frame turns over; turned; tinted; wrapped round
  the horizon without a seam; sharp and smooth; behind everything that is drawn and under
  no fog; through smoothed edges, a begun picture and every thread count) and must not (a
  scene with no sky, or one whose sky's texture was destroyed, is its old picture to the
  byte; a refused call leaves the sky as it was); clean under ASan/UBSan and TSan, and in
  the random-call test. `tests/engine-selftest.lc` drew a sky through the binding on
  OXT-Beyond's Linux server engine. A 1280 by 720 picture that is all sky, smoothed four
  samples a pixel, took about 3 ms on four threads of a 2.1 GHz virtual machine, which is
  less than the same picture took with no sky before this version (two exact speed-ups of
  the step that averages a pixel's samples came with it; no picture's bytes changed). The
  GPU's half first drew in the member's own lanes that day (run 47417517616, from
  d5922f6), on Mesa's llvmpipe and in a browser: the smoke test with the GPU required,
  plain and under ASan/UBSan and TSan, and again in headless Chromium over WebGL 2, and
  `tests/engine-selftest.lc`'s sky through the binding on OXT-Beyond 0.2.7-rc.6's Linux
  server engine. One real graphics card has drawn it (2026-12-05 UTC): the `x86_64-win32`
  library that run built, installed as an extension in OXT-Beyond's IDE on Windows (engine
  9.7.1), drew the self-test's sky on an NVIDIA GeForce GTX 1650 SUPER (OpenGL 3.3.0, driver
  610.88) with none of the picture's 12,288 bytes different from the processor's, twenty
  skies of 1280 by 720 in 74 ms, and then Orb Island's painted skies behind its isles, in
  a hidden stack whose pictures were kept (box3dxt's README, "Status"). An engine on macOS
  drew that sky on 2026-12-26, on the processor and on Apple's Software Renderer (the
  package, below). The smoke test's own checks have not run on a real card, and no engine on
  Android or the web has drawn a sky: for those, verified statically; needs an OXT pass.
- **As people install it**: the package from the suite's extensions site (`v2026.12.26.7`)
  passed `tests/engine-selftest.lc` on OXT-Beyond 0.2.8's server engines for Windows, Linux
  (x86_64 and ARM) and macOS (Apple silicon, and as an Intel program), 2026-12-26: 83 checks
  on each, and 93 as the Intel program, to which Apple's Software Renderer gave a GPU to
  draw on; none failed (the suite's run 52027642081). On 2026-12-27 OXT-Beyond 0.2.10's IDE
  on Windows, macOS and Linux (x86_64 and ARM) installed it, and it loaded, answered one
  call and was there again after a restart (run 52034978284). The suite repeats both after
  every release.
- **Not yet:** no engine on Android, and no released web engine, has run it, and on macOS it
  has drawn in no window: on those it is verified statically; needs an OXT pass. The
  libraries under `src/code/` (six desktop platforms and four Android ABIs from the suite's
  release-binaries dispatch, 2026-11-21, and the web archive) were tested where they were
  built, and no engine has loaded the 32-bit or the Android ones. The x86_64-linux library
  was the first to meet one: OXT-Beyond 0.2.8-dp.1's Linux server engine loaded it on
  2026-11-21 and passed OXT-Beyond's Android functional test for render3dxt with it (a
  model, its MTL and a TGA read from disk, drawn, clicked and freed).

How fast it is depends on the machine. As one measure: a 624 by 468 picture of the demo's
scene with smooth edges took about 8 ms on four threads of a 2.1 GHz virtual machine, and a
640 by 480 picture of a 45,000-triangle model about 15 ms. `r3SceneStats` reports the time
of the last picture on yours.

## Building and testing

```sh
cmake -S . -B build -DRENDER3DXT_BUILD_TESTS=ON && cmake --build build -j && (cd build && ctest)
cmake -S . -B build-asan -DRENDER3DXT_BUILD_TESTS=ON -DRENDER3DXT_SANITIZE=address -DCMAKE_BUILD_TYPE=Debug && cmake --build build-asan -j && (cd build-asan && ctest)
bash tools/run-gates.sh
```

A C11 compiler and CMake 3.22 are all it needs; the two readers are fetched at configure
time. [docs/building.md](docs/building.md) has the details.

## Documentation

- [docs/getting-started.md](docs/getting-started.md) - the conventions, a first picture, a
  frame loop with box3dxt, models and textures, the limits every call is held to.
- [docs/api-reference.md](docs/api-reference.md) - every `r3*` handler, generated from the
  binding's doc blocks.
- [docs/building.md](docs/building.md) - builds, sanitizers, the tests, the gates.
- [CLAUDE.md](CLAUDE.md) - rules and gotchas for anyone changing this member.

<!-- ==== SUITE RELATIONSHIP BEGIN (generated by tools/sync-member-readmes.py in the xTalk suite from tools/member-registry.py and the carried-copy registries; do not edit inside the markers) ==== -->

## Relationship to the xTalk suite

render3dxt is developed in the **xTalk suite** monorepo at https://github.com/SethMorrowSoftware/xtalk-suite, as its
`render3dxt/` member, and PUBLISHED from there into this repository,
https://github.com/SethMorrowSoftware/render3dxt: once a change lands on the suite's `main` and
the suite's gates pass, the suite's `tools/publish-members.py` replays it
here as a commit carrying a `Suite-Commit:` trailer that names the suite
commit it came from. The suite is the source of truth; this repository is
its published copy, one commit for each change to `render3dxt/` that landed on
the suite's `main`.

**Contributing.** Please open issues and pull requests at the suite. A pull
request opened here is not lost - the suite brings it home with
`python3 tools/publish-members.py port render3dxt --ref pull/<n>/head`, keeping its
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

- The demo UI kit (`tools/ui-kit.livecodescript`; gate `tools/check-ui-kit-drift.py`) in `examples/render3d-physics-demo.livecodescript`.
- The boot self-check block (`tools/demo-selfcheck.livecodescript`; gate `tools/check-demo-selfcheck-drift.py`) in `examples/render3d-physics-demo.livecodescript`.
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

## License

MIT (see [LICENSE](LICENSE)). stb_image (Sean Barrett) and fast_obj (thisistherk) are
compiled in, both under the MIT license; their notices are in the same file.
