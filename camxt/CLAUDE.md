# CLAUDE.md - camxt

Rules and gotchas for changing this member. The suite root's `CLAUDE.md` holds what is true
across members; inside camxt this file wins.

## What this is

Webcams for Windows, macOS and Linux, plus a simulated camera that works everywhere and is
how the member is tested. Three layers:

- `src/third_party/openpnp-capture/` - openpnp-capture 0.0.30 (tag `v0.0.30`, commit
  7ed880177f3a48ddfa50d51971c6e8787191d726): its `common`, `linux`, `win` and `mac` sources
  and its public header, UNCHANGED. MIT. Never edit them: fix around them in the shim, or
  bump the whole vendored copy. Its tests, its Qt program and the old libjpeg-turbo it
  carries in `linux/contrib` are not vendored. `src/opc_config/version.h` is the one file
  its own CMake would have generated.
- `src/cam_shim.cpp` - the flat C ABI (`cmx_*`, `CMX_ABI_VERSION`), the handle table,
  every argument check, the picture code (layouts, mirror, flip, shrink) and the simulated
  camera. `src/cam_mac.mm` is the macOS privacy question and nothing else.
- `src/camxt.lcb` - the public `cam*` handlers. Its foreign block is one line per export.

On Linux a camera's Motion-JPEG frames are decoded by libjpeg-turbo, fetched by CMake at
the commit `CAMXT_LIBJPEG_COMMIT` names (ocrxt pins the same one) and linked in statically.

## Rules

1. **Nothing of ours runs on the camera's thread.** openpnp-capture receives frames on its
   own thread and keeps the newest under its own lock. The shim registers no callback: it
   asks (`Cap_hasNewFrame`) and copies (`Cap_captureFrame`) on the script's thread. Keep
   it that way; the shim's state has no lock because it has one thread.
2. **Both cameras take the same path to the refusal.** A handle is looked up, and an
   argument checked, BEFORE the `if (c->sim)` fork wherever the check does not depend on
   the camera. The picture code (`convert`) is one function for both, which is why testing
   it on the simulated camera says something about a real one.
3. **A format the Linux code cannot convert is refused, not opened.** openpnp-capture's
   Linux stream converts YUYV, NV12, MJPG and RGB3 and silently drops frames of any other
   packing, so such a camera would open and never show a picture. `format_usable` marks
   them, `cmx_format_find` skips them, `cmx_open` refuses them with a sentence.
4. **macOS closes an application that asks for a camera without a usage text**, and
   openpnp-capture's context asks the moment it is made, then WAITS, holding the
   application, until the person answers. So `context()` goes through `may_look` first
   and makes no context in any case but "granted": the cameras are not even listed until
   then. Do not remove that check to "simplify" the listing.
4a. **Windows: the context enters and leaves COM unconditionally.** `com_enter` and
   `com_leave` hold an entry of the shim's own around it so that the count balances
   whichever COM model the engine's thread is in. Neither is tested by anything but a
   run inside an engine on Windows.
5. **One getter per statement.** Text out shares one buffer; a frame handed out lives in
   its camera's own buffer until that camera's next `cmx_frame`. The binding copies at
   once (`textOf`, `frameOf`).
6. **The simulated camera's clock moves only when told**, unless it was opened live. That
   is what makes the tests exact. The test picture is described in words in
   `docs/getting-started.md` and written three times from those words (the shim, the smoke
   test, the engine test): change one, change all.
7. **A camera and a format are numbered from 1** at the C boundary too. openpnp-capture
   counts from 0; the subtraction happens in one place per call, in the shim.
8. **An all-lower-case private name warns** under `lc-compile -Werror`, so every foreign
   handler has an underscore inside its name (`_frame_grab`, not `_grab`).
9. **The library is C++ with its runtime inside** on Linux (`-static-libstdc++
   -static-libgcc`), and exports `cmx_*` alone (`src/camxt.map`): openpnp-capture's `Cap_*`
   and libjpeg-turbo's symbols stay in.

## Done means

- `bash tools/run-gates.sh` passes (the static gate, shim coverage, the generated API
  reference, the manifest).
- `ctest` passes in a build with `-DCAMXT_SANITIZE=address`, and so does the build with
  `-DCAMXT_SIMULATOR_ONLY=ON`.
- `tests/engine-selftest.lc` prints `SUMMARY n 0` on a real engine.
- A shim export change bumps `CMX_ABI_VERSION` in the shim and in `checkABI()` (number and
  sentence), and the suite's release dispatch rebuilds the committed libraries.
- `python3 tools/build-api-reference.py` after any doc-block change.

## Honesty

One real camera has been opened by this member: a Logitech C920 on Windows, in
OXT-Beyond's IDE, on 2026-12-06 (README.md, "Status", says what that run exercised). No
camera has been opened on macOS or Linux. Wherever status is stated, say exactly which
system and camera a record is of, and what the run exercised, and no more. The kernel's `vivid` device in the native lane is a
real Video4Linux2 capture device and is not a webcam: it proves the calls reach the kernel
and frames come back as pixels, not that a UVC camera's settings or its Motion-JPEG work.

## Not here

- Sound: a webcam's microphone is audioxt's (`auCaptureOpen`).
- Recording video to a file, or encoding it. A frame is pixels; writing a picture file is
  the engine's (`export image`) or webpxt's.
- Android and the web: openpnp-capture has code for neither.
- Screen capture, IP cameras, and camera hot-plug events (`camRefresh` looks again when
  asked).
