# CLAUDE.md

Guidance for Claude Code in the render3dxt member of the xtalk-suite monorepo
(`render3dxt/`). Where anything disagrees, the code and this file win.

## What this is

**render3dxt** is a software 3D renderer for OXT: a scene of textured, lit meshes is drawn on
the processor into a pixel buffer a stack sets as an image's `imageData`. Since ABI 2 a scene
may ask for the graphics card instead (`src/render3d_gpu.c`, included by the shim; see "The
GPU renderer" below), into the same buffer. The renderer is
this member's own C (`src/render3d_shim.c`, exports `r3x_*`, **ABI 4**: `R3X_ABI_VERSION`
there equals the literal in `checkABI()` of the binding); two single-file readers are compiled
in beside it (`src/render3d_thirdparty.c`: stb_image for pictures, fast_obj for OBJ models,
each FetchContent-pinned to a commit in `CMakeLists.txt`) -> ONE library
`render3dxt.{so,dll,dylib}` (bare token), or `render3dxt.a` for the web -> the LCB binding
`src/render3dxt.lcb` (`org.openxtalk.library.renderthreed`, public `r3*`). box3dxt is its
model and its partner; read that member's CLAUDE.md for the reasons behind the shared shape.

## The rules

1. **Never call script from a foreign thread.** The drawing threads are created for one
   picture and joined: by `r3x_scene_render` before it returns (`flush_queue`), or, for a
   picture begun with `r3x_scene_render_begin`, by the next call that looks a handle up
   (`settle`, called from every table's `_get`). There is no thread pool and no callback:
   the script asks whether a picture is ready, and takes it. While a begun picture draws,
   its threads read the scene's buffers, the queue, textures and materials, and `settle` in
   every lookup is what keeps any call from changing or freeing those under them: a new
   export that reaches an object without its table's `_get` must call `settle` itself.
2. **Nothing crosses the boundary but values.** The shim is C: there is no exception to
   firewall. Every export validates its handles and its numbers before it uses them, and a
   refused call returns 0 or empty and sets `r3x_last_error`. It never aborts and never
   prints.
3. **Several numbers cross as one text** (`"x,y,z"`), in a static buffer returned as a
   `const char *`. The binding declares those returns `Pointer` and copies them with
   `textOf()`. NEVER `ZStringNative`: the engine frees a returned C string, and freeing a
   static buffer killed box3dxt's first engine run. The picture crosses as `Data`
   (`MCDataCreateWithBytes` over the scene's own frame), copied once.
4. **Generation-tagged integer handles**, validated before use. A slot whose generation
   would wrap is retired, never reused, so a stale handle cannot come back to life.
5. **A file is hostile.** Models and pictures come from anywhere, so the readers are fenced:
   stb_image is built with only its PNG, JPEG, BMP and TGA decoders and a size limit, and
   EVERY index of an OBJ is checked against the model's own counts before it is used
   (`build_from_obj`: fast_obj does not do this). fast_obj's number parser overflows a signed
   int on a long digit run, so the readers' translation unit is compiled with `-fwrapv`. A
   new format or reader gets the same treatment and a hostile file in `tests/assets/`.
6. **Every allocation is bounded** by a stated limit (docs/getting-started.md has the
   table): a picture's side, the supersampled buffer, a texture, a mesh's vertices and
   triangles. No argument can ask for more memory than those allow.
7. **The contract with box3dxt is pinned on both sides.** y up, metres, right-handed; a
   transform is `"x,y,z,qx,qy,qz,qw"`; a move line is `"body,x,y,z,qx,qy,qz,qw,fellAsleep"`;
   the camera is `"ex,ey,ez,tx,ty,tz,fov"` (vertical field of view in degrees, up +y, world
   -z standing in when the view is within 0.999 of vertical); the near plane is 0.05 m;
   picture coordinates are continuous from the top left with a pixel's centre at +0.5; depth
   is view-space z in metres; a triangle line is `"x1,y1,z1,x2,y2,z2,x3,y3,z3"`,
   counter-clockwise from outside. `tests/smoke_test.c` pins this member's half and
   `tests/engine-interop.lc` pins the join over a real Box3D simulation. Change none of it
   without changing box3dxt in the same pull request.
8. **Names are mechanical.** `r3x_node_set_position` is bound as `_node_set_position` and
   wrapped by `r3NodeSetPosition`; nothing is renamed by hand, and each wrapper's whole body
   is derived (`tools/check-lcb-signatures.py`, fixture `tools/test-lcb-signatures.py`).
9. **Done means:** a shim change is green in `smoke` AND `fuzz` under
   `-DRENDER3DXT_SANITIZE=address -DCMAKE_BUILD_TYPE=Debug`, and, if it touches the drawing
   threads, under `-DRENDER3DXT_SANITIZE=thread` too; a binding change passes
   `lc-compile -Werror` and `tests/engine-selftest.lc` on the server engine; a demo change
   passes `tests/engine-demo.lc`; all pass `bash tools/run-gates.sh`. An ABI change bumps
   `R3X_ABI_VERSION` and the two literals in `checkABI()` together. Native-library changes
   refresh the committed binaries through the suite's `release-binaries.yml`;
   `native-render3dxt.yml` never commits.

## Generated text: edit the source, then regenerate

| What | Written by |
|---|---|
| the declaration blocks of both C tests and the fuzz call table | `tools/check-smoke-coverage.py --write` |
| `tests/test_assets.h` (the files of `tests/assets/`, carried inside the C tests) | `tools/build-test-assets.py` |
| `sweepEveryHandler` in `tests/engine-selftest.lc` | `tools/check-lcb-signatures.py --write` |
| `docs/api-reference.md` | `tools/build-api-reference.py` |
| the demo's `kRdScControls` | the suite's `tools/check-demo-control-lists.py --write` |

The demo carries the suite's UI kit and boot self-check blocks verbatim; their masters and
drift gates are the suite's.

## As built

- **The picture is the same for any thread count.** Triangles are set up in order on the
  calling thread into a queue; the picture is cut into bands, several a thread, and each band
  is cleared, drawn (queue order) and resolved by the ONE thread that takes it. A change to
  the fill loop must keep a row's values depending only on the row; the smoke test compares
  the bytes across thread counts.
- **A picture can be begun** (`r3x_scene_render_begin`): the setup, and every pass but the
  last when the queue overflows, run in the call; the last pass is left to threads that are
  all the library's own (`flush_queue_bg`), with their own copy of the frame (`s_bg`).
  `settle` joins them and books the picture and its statistics to the scene. One picture
  at a time, for all scenes: the queue is one. The smoke test holds a begun picture to the
  bytes of the one drawn at once, and destroys what the threads read while they draw.
- **The fill loop is one function made twelve times** (2026-11-27): `raster_core` is
  always inline and takes texture, lighting, highlight and fog as constant flags, and a
  switch picks the copy a triangle needs (a highlight or fog whose corners are all zero
  takes the copy without it). Every copy does the arithmetic the one loop did, in the same
  order, so the picture is the same to the byte: `test_unchanged_pictures` holds ten hashes
  taken before the change (checked on Linux x86_64 with GCC, where they were taken).
  A node whose bounding sphere lies wholly outside the view is skipped before its
  triangles are set up (`node_outside_view`); its margin is generous, so a node that
  touches the view is always drawn. And a point light whose range ends short of a node's
  bounding sphere is left out of that node's lighting loop (it would add nothing to any of
  its vertices): Orb Island's six lamps light only what is near them, and its picture's
  setup fell from about 4.7 to 2.9 ms. `test_unchanged_pictures` pins five more hashes,
  with short-range lamps among the nodes, taken from f6c0b1a's renderer; a cut 30% too
  eager fails fifteen checks.
- **Depth is stored as 1/depth** (0 is "nothing drawn"), and every attribute is interpolated
  divided by depth, stepping by a constant a pixel.
- **Lighting is per vertex** (Gouraud), cached per mesh vertex for each material and side;
  the highlight is added after the texture, so a texture never darkens it.
- **A texture's (0,0) is its top-left corner.** OBJ's v runs upward, so it is flipped at
  load.
- **The texture sampler has three paths** (repeating with power-of-two sides, clamped,
  repeating otherwise), the first two in fixed point. `test_texture_paths` walks all of them.
- **A mesh loaded from an OBJ owns the materials and textures its file made**, and takes
  them with it when destroyed, from whatever slot the script has moved them to or out of:
  both are listed apart from the slots (`ownedMat`, `ownedTex`), and one the script destroys
  first drops out of its list. A material or texture a script made is the script's.
- **Text results share ONE static buffer**: the next text call overwrites it. The binding
  copies at once. Numbers are printed with a `.` in every locale.
- **32-bit x86 is built with SSE2**, so the same scene rounds the same way as on 64-bit.
- **The web build** is single-threaded; `r3SetThreadCount` accepts a number and draws on one.
- **Only `r3x_*` is exported**: `src/render3dxt.map` for GNU ld and the same pattern for ld64.

## The GPU renderer (ABI 2, 2026-11-30)

`src/render3d_gpu.c`, `#include`d by the shim just above `render_scene` (so it sees the
shim's tables; it is not a second translation unit). OPT-IN, per scene: a scene starts on
`"cpu"` and the processor's pictures are byte for byte what they were
(`test_unchanged_pictures`; the GPU settings are ignored there, `test_gpu_settings`).

- **One renderer, four contexts, NOTHING linked.** OpenGL 3.3 core through WGL (Windows,
  `opengl32.dll`, a hidden window) and CGL (macOS, `OpenGL.framework`), OpenGL ES 3 through
  EGL (Linux and Android: `libEGL.so.1` and `libGLESv2.so.2`, Android's `libEGL.so` and
  `libGLESv3.so`), WebGL 2 on the web (an OffscreenCanvas registered as
  `specialHTMLTargets["!render3dxt"]`). Every system library is opened at run time and every
  GL function is looked up (`R3GL_FUNCS`, our own types and constants: no GL header), so a
  machine without them loads the library and draws on the processor. One shader source,
  with a `#version 300 es` or `#version 330 core` head.
- **Linux display order:** the default display when DISPLAY or WAYLAND_DISPLAY is set, then
  every EGL device (`EGL_EXT_platform_device`), then Mesa's surfaceless platform; a
  hardware device wins, else the first that works. Surfaceless contexts where offered, else
  a 1 x 1 pbuffer.
- **The host's context is saved and put back around every call** (`plat_begin`,
  `plat_end`): the engine may draw with GL itself (Android does). The pairs never nest: the
  web's device query began a second inside `gpu_start`'s until 2026-12-01, saved
  render3dxt's own context as the one to put back, and the page's never came back (the
  audit of 2026-12-01; the browser smoke test now holds a context of the page's own).
- **Readback is the picture's top row first, as 0,R,G,B**: the projection is flipped in y (so
  front faces are clockwise there, counter-clockwise for a mirrored node) and the fragment
  shader writes `vec4(0, r, g, b)`. A begun picture reads into a pixel-pack buffer behind a
  fence and is taken by `gpu_collect` from `r3x_scene_frame`, `_frame_length` and `_stats`;
  `r3x_scene_is_render_ready` asks the fence without waiting. **On the web a begun GPU
  picture is read back at once**, as every web picture is ready when its begin returns:
  WebGL 2 signals a fence only once the browser's event loop has turned, so a script asking
  in a loop would never have been answered (until 2026-12-01; the audit of that day). **A
  begun picture not taken is dropped by any picture of the scene drawn after it, on either
  renderer** (`gpu_drop_pending`): until 2026-12-01 only a GPU picture dropped it, so a
  processor picture drawn after one (a switch to "cpu", or "auto" on a software device) was
  overwritten by it at the next collect, its old pixels at the new length (the audit of
  2026-12-01; `test_gpu_begun_then_cpu`). OpenGL ES reads back through
  `glMapBufferRange` only: Mesa hands out a pointer for desktop GL's `glGetBufferSubData`
  that fails on an ES context (the first run's begun pictures all failed on it); WebGL 2,
  which maps nothing, uses `getBufferSubData`.
- **The lighting is the processor's arithmetic per pixel**: ambient, then diffuse times
  the texture times the colour, then the highlight added, then glow, then fog, with the
  same point-light falloff. On a flat face under a directional light the two renderers
  agree (the parity scene, mean difference 0.01 on llvmpipe); where the processor's
  per-vertex lighting misses a lamp inside a large triangle, or interpolates fog across one,
  the GPU is right and they differ, on purpose.
- **Supersampling becomes multisampling** (ss squared samples, capped at the card's),
  resolved by a blit. **A smooth texture gets mipmaps and up to 8x anisotropic filtering; a
  sharp one gets neither**: llvmpipe filters a nearest texture linearly once anisotropy is
  on (the parity scene's checker floor blurred, mean difference 4.07 until it was turned off
  for sharp textures).
- **Shadows**: one directional light (the first that is on and asks), a 2048 depth map with
  hardware comparison and 3 x 3 PCF, fitted around the bounding sphere of the view out to
  `shadowDist` and snapped to whole texels so it does not shimmer, depth extended toward
  the light for casters outside the view. Unlit materials and `noShadow` nodes cast none. A
  node out of the view is drawn into the shadow map only (`shadowOnly`): until 2026-12-01
  the mark was a negative radius that the casters' reorder made positive again, and the
  picture's pass drew and counted every caster out of view, 252 triangles for 12 in the
  audit's scene (`test_gpu_shadow_only`; the card clipped them, so no picture changed).
- **Normal maps** use tangents computed when a mesh is copied (`w` the handedness), OpenGL's
  convention (green up the picture). Drawn by the GPU only.
- **What the GPU holds follows the shim's objects**: a mesh carries a `version`
  (`s_meshVersion`, bumped by every vertex, triangle and normal write) and is copied again
  when it changes; destroying a mesh, texture or scene calls `gpu_forget_*`, which queues
  the GL objects on trash lists emptied the next time the context is current.
- **Failure is permanent and quiet**: a GL error after a picture, a lost context or a failed
  readback sets `R3X_GPU_FAILED` and every scene draws on the processor from then on;
  `r3x_gpu_info` is then empty and `r3x_last_error` says why. A picture begun before the
  failure is drawn by the processor when it is taken (`render_cpu` from `gpu_collect`): until
  2026-12-01 it was lost, empty with no error (the audit of 2026-12-01; ctest's
  `smoke_lost_picture`, through the test-only `RENDER3DXT_GPU_CANARY=fail-a-readback`).
  `RENDER3DXT_GPU=off` turns the GPU off in the process, read as the canary's setting is
  (`gpu_env`: the system's environment on Windows, whose library keeps its own C runtime's
  copy from when it loaded; with `getenv` until 2026-12-01, a stack that set it after its
  first r3 call was not heard there; ctest's `smoke_gpu_off`). `"auto"` refuses software devices (llvmpipe, softpipe,
  SwiftShader, Microsoft's GDI Generic and Basic Render Driver, Apple's software renderer,
  lavapipe).
- **A test picture before the GPU is taken** (`gpu_canary`, run once by `gpu_start`), drawn
  the way `gpu_render` draws a scene (the projection turned top to bottom, `FrontFace(CW)`,
  back faces culled, a depth buffer, the fallback textures bound, the lights sent with the
  count drawn), once as it is and once mirrored (`FrontFace(CCW)`, as a mirrored node is): an
  8 x 8 square lit by four lights of eight sent, one colour channel each (straight on, a lamp
  in front, one from behind, one at 60 degrees), two pixels checked against the same sums
  done in C, within 4 of 255. A picture that comes out wrong is drawn again with
  `gl_FrontFacing` turned over (`uFacingFlip`); if that one is right, every face drawn with
  that winding is turned over from then on (`s_facingFlip`, sent per node beside
  `FrontFace`). A driver that draws it wrong either way is refused as one with no GPU is
  (`r3x_gpu_info` empty, `r3x_last_error` naming what it drew and what was wanted), and the
  processor draws. Why: on release run 46533728764 (2026-11-30) the Android 5.0 emulator's
  driver (OpenGL ES 3.0, SwiftShader 4.0.0.1) drew every scene lit by its ambient light
  alone, 9 of the smoke test's checks failing in both x86 lanes; a first test picture with
  no flip, no culling and no textures passed there (native lane run 46536340216, the same
  day), and turning `gl_FrontFacing` over in the shader here, on llvmpipe, gave the same
  nine failures with the same numbers (parity mean 63.43 against the emulator's 63.20, the
  150-mesh scene 24.96 against 24.95). INFERRED, then: that driver's `gl_FrontFacing`
  disagrees with its culling; the correction has run only against that simulation (every
  face turned over, and clockwise faces only: 424/0 with `RENDER3DXT_REQUIRE_GPU=1`; with the
  per-node flip dropped, the nine failures again; with no second try, refused with the
  predicted 153,153,153). On the emulator it then ran: native lane run 46538204440
  (2026-11-30, 4fd17cc) drew the smoke test on that driver's GPU in both x86 lanes, parity
  mean 0.09, 424 checks and 409 with none failed, where the build before the correction
  had failed nine; which winding the test picture turned over there is not printed.
  **And a floor** (`gpu_canary_floor`, 2026-12-01): after the lit square, an 80 x 80
  picture of the smoke test's fog floor, seen from just above its near edge, drawn unlit
  and white through the same view code as a scene (`gpu_send_view`), four pixels of one
  column checked. Why: the macOS runner's Apple Software Renderer (OpenGL 4.1
  APPLE-21.1.1) left that floor's near triangle out, fog or no fog, while every other GPU
  picture there was right (parity 0.00; native lane runs 46538204440 and 46546654750, the
  second printing the column). A driver that leaves part of a triangle out is refused; the
  refusal says whether the floor came out right with culling off. OBSERVED, and not
  explained: on the next run (46564695438, 54f8b8a) that driver drew the test picture's
  floor right and then every smoke picture on its GPU, the fog floor included (409 checks,
  none failed, arm64 and x86_64 under Rosetta): once the test picture had drawn the floor,
  the scene's triangle was not dropped. The check is a guard that has not yet refused a
  real driver; only `smoke_canary_floor` has seen it refuse. ctest's `smoke_canary`
  (`render3dxt_smoke --canary`) sets `RENDER3DXT_GPU_CANARY=drop-a-light` in its own
  process (the Android and Rosetta runners pass a test's arguments, not ctest's
  environment), which leaves the blue light out, and `smoke_canary_floor` (`--canary
  drop-a-triangle`) the floor's near triangle; each checks the refusal: a check never seen
  to fail proves nothing. Windows asks the system for that setting, because a library with
  its own C runtime keeps its own copy of the environment.
- **32 lights (ABI 3, 2026-12-01; 8 before)**, on both renderers: `R3X_MAX_LIGHTS` sizes the
  scene's table, the processor's frame and the shader's light arrays and loop, which are
  written with it stringified (`R3X_STR`), so the two cannot disagree. 64 `vec4`s of
  lights stay well inside the 224 fragment uniform vectors OpenGL ES 3.0 and WebGL 2
  promise. A scene of up to 8 lights draws the bytes it drew before (`test_unchanged_pictures`).
  The test picture still sends eight lights: the limit's raise changed no driver's verdict.
- **Bloom (ABI 3, 2026-12-01)**, GPU only, off until `r3x_scene_set_bloom` gives a strength:
  the scene shader has a second output (`oGlow`: the material's emission plus whatever of
  a lit colour, before clipping, lies above the threshold, dimmed by fog as the colour is),
  drawn into a second colour buffer of the picture's framebuffer ONLY while a scene asks
  for bloom (`DrawBuffers` 2, that buffer cleared to 0 so the background gives off
  nothing); otherwise its draw buffer is none, and the picture is the bytes it was. Then
  `gpu_bloom`: the glow resolved by a blit from attachment 1 (the read buffer put back to
  attachment 0 at once, since an unsampled picture is read from the same framebuffer), a
  chain of half-size levels down (a 13-sample filter) and back up (a 3 x 3 tent, mixed by
  blending with a constant alpha), and added onto the resolved picture. Each wider level
  weighs twice the one above it: half (the first try) left an orb's halo too faint to see,
  and all alike whitened small glowing things before their halo showed. The levels are
  eight-bit, like every target here, because OpenGL ES 3.0 and WebGL 2 promise no
  floating-point one; the count is set by the spread (each reaches about 2^(k+1) pixels,
  none smaller than 2 x 2, none for a picture under 8 x 8). Its shaders are made the first
  time bloom is asked for; a driver that will not build them draws without bloom and stays
  on the GPU (bloom is an extra, never a reason to leave it).
- **A sky (ABI 4, 2026-12-04)**, on both renderers: `r3x_scene_set_sky` gives a scene a
  texture that is a panorama of the whole sky (equirectangular: its width once round the
  horizon, its top row straight up), a turn about the upright and a tint, and the picture
  shows it wherever nothing was drawn. A place of the panorama is `u = 0.5 +
  atan2(dx, -dz) / 2pi - turn`, `v = acos(dy) / pi`: with no turn its middle is seen
  looking along -z, and a turn of 90 puts that middle toward +x. Round the horizon it
  wraps and up and down it stops at its edge, whatever the texture's own repeat says. Fog
  is untouched (it fades to its own colour), and bloom gets nothing from a sky.
  - **The processor** does it where the samples become the picture (`resolve_rows_sky`,
    in place of `resolve_rows` for a scene with a sky), once a PIXEL and not once a
    sample: a pixel's empty samples (1/depth still 0) all take the one colour the sky has
    at the pixel, so a sky under 2 x 2 smoothing costs what it costs under none, and a
    cell that is all sky is not averaged at all (measured 2026-12-04 at 1280 x 720 with
    2 x 2 samples on one thread: a picture that is all sharp sky was drawn faster than
    the same picture with no sky). The arc tangent and arc cosine are taken at the
    corners of 8-pixel cells and carried across in fixed point; a cell with a corner near
    straight up or down is done pixel by pixel. The grid is laid from the picture's
    corner, so a pixel depends on where it is and on nothing else: the same for any
    thread count (`test_sky` draws it on 1 to 16).
  - **A scene with no sky draws the bytes it drew**: `resolve_rows` is the function it
    was, but for its three divisions a pixel, which are a multiply and a shift now
    (`resolve_inverse`: exact for every sum and every number of samples there is), and
    `lerp8` blends with two multiplies where it had four (the same bits for every pair
    of colours and every t, compared exhaustively by channel the day it changed).
    `test_unchanged_pictures` holds both.
  - **The GPU** draws one triangle over the cleared picture before the scene, into no
    depth (`gpu_sky`, `k_fs_sky`), reading the panorama with `texelFetch` and blending
    the four texels itself: a filter that chose its mipmap by how fast the place changes
    would read the smallest level along the seam, where the place jumps by the picture's
    whole width between two pixels, and draw a line there. Its second output is 0. A
    driver that will not build the shader draws the background colour and stays on the
    GPU, as with bloom.
  - `test_sky` holds the processor's to the texel a pixel should show, worked out for
    that pixel alone, over whole pictures (the cells' straight lines may differ along
    texel edges: under 1 pixel in 100), with the seam, both poles, the turn, the tint, a
    smooth texture and the refusals; `test_gpu_sky` holds the GPU's picture to the
    processor's.
- **Tests**: the smoke test's `test_gpu_settings` runs everywhere and `test_gpu_pictures`
  wherever a GPU can be had; `RENDER3DXT_REQUIRE_GPU=1` turns "no GPU" into a failure (the
  sanitize and engine jobs install Mesa's EGL and llvmpipe and set it). Node has no WebGL:
  `render3dxt_smoke_browser.js` is the smoke test built for a page, run in headless
  Chromium by `tests/web-browser-test.mjs`. A driver is not built with the sanitizers:
  `tests/lsan-drivers.supp` and `tests/tsan-mesa.supp` name driver libraries only.
- **A web link needs `-sMAX_WEBGL_VERSION=2`** (else `glFenceSync` and the other WebGL 2
  calls are undefined): the test links pass it, and so must OXT-Beyond's web engine link.
- **`windows.h` defines `near` and `far`** as nothing: no variable here may be called either.

## Gotchas

1. **A digit in a module's namespace component is a warning, and the Extension Builder runs
   `-Werror`**: the module is `...renderthreed`, not `...render3dxt`.
2. **An all-lowercase LCB handler or foreign name warns**: `_threads` did not compile; the
   exports are `r3x_set_thread_count` and `r3x_thread_count`.
3. **`r3x_text_length` takes `const void *`**, bound as `Pointer`: a text result is a
   Pointer on the script side, and a `ZStringUTF8` parameter refuses one.
4. **The engine compares text without case**: "0 failed" contains "fail". The engine tests
   count log lines by their first word.
5. **The C tests carry their files** (`tests/test_assets.h`) because on the Android emulator
   a test is one pushed binary. Add a file to `tests/assets/`, then run
   `tools/build-test-assets.py`.
6. **`set the imageData` compresses** as `the paintCompression` says, "png" on a desktop
   engine: 36.6 ms of the demo's 49 ms frame before the demo set "rle" around that line
   (OXT-Beyond 0.2.8-dp.2, 2026-11-20). The server engine starts with "rle", so no engine
   test here ever showed it; `tests/engine-demo.lc` now sets "png" first.
7. **`imageData` is not scaled**: the image control must be exactly the picture's size.

## Status

The audit of 2026-12-01's six GPU findings (above: the stale begun picture, the shadow-only
mark, the lost begun picture, the web's nested context, the web's readiness, Windows'
`RENDER3DXT_GPU`) are fixed, each with a test seen to fail without its fix: natively on
x86_64 Linux with llvmpipe under ASan/UBSan, and the two web ones in headless Chromium over
WebGL 2. `smoke_gpu_off` passes on Linux either way; the Windows half is verified statically;
needs a Windows run.

The sky (ABI 4, 2026-12-04): the processor's half verified natively on x86_64 Linux
(smoke and fuzz under ASan/UBSan, the smoke test under the thread sanitizer) and through
the binding on OXT-Beyond's Linux server engine (`tests/engine-selftest.lc`), with a
locally built library. The GPU's half (`gpu_sky`, `test_gpu_sky`) first drew in the
member's lanes that day (run 47417517616, from d5922f6): on llvmpipe with the GPU required,
plain and under ASan/UBSan and TSan, the smoke test again in headless Chromium over WebGL 2,
and `tests/engine-selftest.lc` on the Linux server engine. One real card has drawn it
(2026-12-05 UTC): that run's `x86_64-win32` library, installed in OXT-Beyond's Windows IDE,
drew the self-test's sky on an NVIDIA GeForce GTX 1650 SUPER (OpenGL 3.3.0) byte for byte as
the processor does, and Orb Island's skies in a hidden stack (README "Status"). OXT-Beyond
0.2.8's macOS server engine drew the self-test's sky on 2026-12-26, on the processor and, as
an Intel program, on Apple's Software Renderer (the published package, the suite's run
52027642081). The smoke test has not run on a real card, and no engine on Android or the web
has drawn a sky: verified statically; needs an OXT pass.

32 lights and bloom (ABI 3, 2026-12-01): verified natively on x86_64 Linux with llvmpipe
(smoke and fuzz under ASan/UBSan; `test_many_lights` and `test_gpu_lights_and_bloom`) and
through the binding on OXT-Beyond's Linux server engine (`tests/engine-selftest.lc`, the
demo through `tests/engine-demo.lc`, locally built library). No real graphics card, no
other platform and no web build has drawn bloom yet: verified statically; needs an OXT pass.

The GPU renderer (2026-11-30): verified natively on x86_64 Linux through EGL with Mesa's
llvmpipe (smoke, fuzz, ASan/UBSan, TSan with driver suppressions), in headless Chromium over
WebGL 2 (SwiftShader), and through the binding on OXT-Beyond's Linux server engine
(`tests/engine-selftest.lc`, locally built library); the Windows build compiled with MinGW.
On CI the smoke test drew on the Android 5.0 emulator's GPU (SwiftShader 4.0.0.1), both x86
ABIs, once the facing correction was in (native lane run 46538204440, 2026-11-30); the
macOS runner's Apple Software Renderer drew every GPU picture right but the fog floor's
near triangle (runs 46538204440 and 46546654750); with the floor added to the test picture
on 2026-12-01 it drew that too, every smoke picture right on its GPU (run 46564695438), for
a reason not known (the GPU renderer bullet above). A real graphics card and a Windows
engine first ran it on 2026-12-03 (README, the GPU renderer bullet: a GeForce GTX 1650 SUPER
through WGL, Orb Island drawn on it in OXT-Beyond's IDE); and a macOS engine on 2026-12-26
(OXT-Beyond 0.2.8's server engine as an Intel program, on Apple's Software Renderer: the
published package's self-test, 93 checks, none failed, the suite's run 52027642081). The
smoke test has not run on a real card, no real card has drawn through the macOS context, and
no Android engine has run the GPU renderer: for those, verified statically; needs an OXT
pass.

Verified natively (smoke and fuzz; ASan/UBSan and TSan; 64-bit, 32-bit and wasm under node)
and on the headless Linux server engine (`tests/engine-selftest.lc`, `engine-interop.lc`
with box3dxt, `engine-demo.lc`; 2026-11-20, locally built libraries). One desktop IDE has
run it (OXT-Beyond 0.2.8-dp.2 on Linux x86_64, 2026-11-20, locally built libraries
installed as extensions): the demo's window was built, its boot self-check read 11 passed,
the picture was seen and recorded, and a real pointer dragged, kicked and pressed every
button; 57 pictures a second with nine things, 50 to 52 with about fifty. The demo's look was rebuilt on 2026-11-21 (its own painted buttons and toggles, a dark log, a sky, the wheel, pictures a second on the picture's corner) after a Windows pass under a dark theme showed white words on white: that look has run on the server engine (`tests/engine-demo.lc`), been seen offscreen on the Linux desktop engine, and been seen on Windows. One Windows engine has opened the demo (OXT-Beyond 0.2.8-dp.1, 64-bit, dark system appearance, a locally built library (from 3c66637 at the later runs, by their record), 2026-11-21 between 01:19 and 02:00 UTC; an earlier record dated the first screenshot 2026-11-20): a screenshot showed the scene drawn, nine things, 7.8 ms a picture on 6 threads, and the white words that the rebuilt look answers; then the rebuilt look (cd52080, then be477c8) was readable throughout, drew 16 pictures a second with two other 3D stacks running in the same engine, and showed the faults fixed in 5fabc82 and 904bb16 (the badge, the self-check printed twice after a quick reopen, the far floor). 904bb16's fixes, the wheel and the buttons' hover have not run there. Later on 2026-11-21 the demo as merged (fa0a07a) opened on that machine with its boot self-check green (12 passed, 0 failed, 0 skipped). One web engine has run it: a locally built OXT-Beyond web engine with the web archive linked (not a released engine), in Chromium, 2026-11-21, played OXT-Beyond's Render3D Tour at 59 to 60 pictures a second and the demo at 34 to 36 with its boot self-check green (the archive as merged, fa0a07a; the one rebuilt with 457c244's leak fix has run its own tests under node only). The published package (`v2026.12.26.7`) passed the engine self-test on OXT-Beyond 0.2.8's server engines for Windows, Linux (x86_64 and ARM) and macOS on 2026-12-26 (the suite's run 52027642081: 83 checks on each, 93 on a Mac as an Intel program), and OXT-Beyond 0.2.10's IDE on Windows, macOS and Linux (x86_64 and ARM) installed it and had one answer from it the next day (run 52034978284). No engine on
Android, and no released web engine, has loaded it: there, and for everything on Windows and macOS that those runs do not show, it is verified statically; needs
an OXT pass. Committed: the web archive (`src/code/wasm32-emscripten/render3dxt.a`, built by hand with emsdk 6.0.12, 2026-11-20, and rebuilt with 457c244's fix 2026-11-21, and again with the faster fill loop and the view cull 2026-11-27, after the tree before that change had rebuilt the committed archive byte for byte; and with the GPU renderer, ABI 2, 2026-11-30, its smoke test passing in headless Chromium over WebGL 2, rebuilt the same day with the GPU's test picture, and on 2026-12-01 with its floor) and the six desktop and four Android libraries (the first release dispatch, 2026-11-21, f6c0b1a; rebuilt at ABI 2 with the GPU renderer by release run 46564698994, 2026-12-01, 42ab2c1, and since); of the ABI 1 files only the x86_64-linux library has met an engine (OXT-Beyond 0.2.8-dp.1's Linux server engine, 2026-11-21: OXT-Beyond's Android functional test for render3dxt passed with it). Open work is in the suite's `docs/WORK-PLAN.md`.
