# CLAUDE.md

Guidance for Claude Code in the ocrxt member of the xtalk-suite monorepo (`ocrxt/`).
Where anything disagrees, the code and this file win.

## What this is

**ocrxt** is text recognition (OCR) for OXT. zlib, libpng, libjpeg-turbo, Leptonica and
Tesseract 5 (Apache 2.0 and permissive licences, each built from source at the COMMIT its
release tag names, by its own CMake through ExternalProject, static) -> the C++ shim
`src/ocr_shim.cpp` (exports `ocx_*`, **ABI 1**: `OCX_ABI_VERSION` there equals the literal in
`checkABI()` of the binding) -> `ocrxt.{so,dll,dylib}` (bare token, one file) -> the LCB
binding `src/ocrxt.lcb` (`org.openxtalk.library.ocrxt`, public `ocr*`). duckdbxt and mssqlxt
are its ancestors; their CLAUDE.md files hold the reasons behind the shared shape.

## The rules

1. **No language data in the library or the repository.** The owner's rule (2026-11-30): a
   stack downloads the `.traineddata` files it needs. `ocx_language_url` names them at a
   PINNED commit of `tessdata_fast` and `tessdata_best`, so an address never changes what it
   serves; the shim itself downloads nothing. Tests take a folder from
   `OCRXT_TEST_TESSDATA` (the native lane downloads `eng.traineddata` and checks its
   SHA-256).
2. **Never call script from a foreign thread.** `ocx_recognize_start` runs Tesseract on a
   thread of the shim's own; it touches only its engine and that engine's job, and its
   progress and cancel callback (`ETEXT_DESC`) only read and write atomics. Script polls
   with `ocx_recognize_step` from a timer. While a job runs, EVERY other call on that engine
   is refused as busy (`need_idle`); closing the engine cancels and joins the job first.
3. **The exception firewall.** Tesseract is C++ and so is the shim: every export's body runs
   inside `guard()`, which catches everything and returns the export's refusal value. A text
   result is a `const char *` into the one buffer the shim owns, measured by
   `ocx_text_length`, declared `Pointer` in the binding and copied by `textOf()`; NEVER a
   `ZString` return. Text goes IN as `ZStringUTF8`; pixels and file bytes go in as a
   `Pointer` and a length (`MCDataGetBytePtr`), after the binding refuses an empty `Data`
   (it has no byte pointer).
4. **Generation-tagged integer handles** with a kind (only the engine here):
   `kind << 28 | generation << 16 | slot + 1`, up to 4,095 slots.
5. **Quiet.** Tesseract prints to stderr and to `debug_file`; the shim sets `debug_file` to
   the null device through a throwaway `TessBaseAPI` before any engine opens (it is a global
   parameter), and Leptonica's messages go to `leptSetStderrHandler`, which records nothing.
   libpng's own message on a truncated PNG ("read error in memio_png_read_data") still
   reaches stderr: Leptonica gives libpng no error callback.
6. **Names are mechanical.** `ocx_set_page_mode` is bound as `_ocx_set_page_mode` and
   wrapped by `ocrSetPageMode`; nothing is renamed by hand (tokens `abi`, `hocr`, `tsv`,
   `alto`, `pdf` and `url` are upper-cased; `tools/check-lcb-signatures.py`, fixture
   `tools/test-lcb-signatures.py`). `ocx_text_length` is the one export with no public
   handler.
7. **Done means:** a shim change is green in `ocrxt_smoke` under
   `-DOCRXT_SANITIZE=address -DCMAKE_BUILD_TYPE=Debug` WITH language data
   (`OCRXT_TEST_TESSDATA`, `OCRXT_REQUIRE_TESSDATA=1`); a binding change passes
   `lc-compile -Werror` and `tests/engine-selftest.lc` on the server engine with data; all pass
   `bash tools/run-gates.sh`. An ABI change bumps `OCX_ABI_VERSION` and the literal in
   `checkABI()` together. Native-library changes refresh the committed binary through the
   suite's `release-binaries.yml`; `native-ocrxt.yml` never commits.

## Generated text: edit the source, then regenerate

| What | Written by |
|---|---|
| the declaration block of `tests/smoke_test.c` | `tools/check-smoke-coverage.py --write` |
| `sweepEveryHandler` in `tests/engine-selftest.lc` | `tools/check-lcb-signatures.py --write` |
| `docs/api-reference.md` | `tools/build-api-reference.py` |
| `tests/fixtures/receipt.{png,jpg}`, `tests/fixture_bits.h` | `tools/make-fixtures.py` (Pillow, DejaVu Sans) |

`tools/check-pins.py` holds the five pins and the two language-data commits to every file
that names them (CMakeLists.txt's table, THIRD-PARTY-LICENSES.md, the version the tests
expect, the doc block); `--source <build>/_deps` checks the fetched checkouts.

## As built

- **Two CMake projects.** The top `CMakeLists.txt` is a superbuild: each library is an
  ExternalProject installed into `ocr-deps/`, then `src/CMakeLists.txt` is configured against
  that prefix and finds `Tesseract::libtesseract` through Tesseract's own package. Never
  hard-code a library's file name: they differ on every platform.
- **`CMAKE_SYSTEM_NAME` is forwarded only when cross-compiling.** Forwarded natively, it
  sets `CMAKE_CROSSCOMPILING` in the stage and Leptonica's `try_run` fails; Leptonica also
  needs `-DLEPT_TIFF_RESULT=1` with TIFF off.
- **The default page mode is the API's 6** (one block), not the command line's 3; the shim
  sets 3 at open.
- **A picture with no resolution** is read at 300 ppi (`SetSourceResolution`), as Tesseract's
  command line does; without it Tesseract warns and guesses.
- **The text-layer font** is Tesseract's built-in `pdf.ttf` (`pdf_ttf.h`), so the PDF
  renderer needs nothing in the language folder.
- **Only `ocx_*` is exported**: `src/ocrxt.map` for GNU ld, the same pattern for ld64,
  `LC_API` on Windows; on Linux libstdc++ is linked in and kept private.

## Gotchas

1. **A rectangle as wide as the whole picture** across the fixture's TOTAL line, (0, 200,
   640, 50), read "oo" in testing; (20, 200, 600, 45) reads the line. Tesseract's layout
   analysis on a thin full-width strip; test with a margin.
2. **An all-lowercase LCB handler or variable name warns**, and the Extension Builder runs
   `-Werror`: the helper is `asInt`.
3. **`bitAnd` and `does not contain`**: in an engine test, `bitAnd` is an operator
   (`a bitAnd b`), and `not (a contains b)` is the portable spelling.
4. **The server engine exits 0 when a test script does not compile**; read its SUMMARY line.
5. **printf and strtod follow LC_NUMERIC**, and an engine built on GTK may leave the user's
   locale in place: `ocx_items` writes a confidence with a "." whatever the locale says
   (the smoke test runs it under de_DE where that locale is installed; the Linux lane
   installs it and sets `OCRXT_REQUIRE_COMMA_LOCALE`). A new decimal in a result needs the
   same.
6. **A picture file's size is read from its header before it is decoded**
   (`pixReadHeader`, `pixReadHeaderMem`): decoding is what allocates, so the 200 million
   pixel bound is asked first. A header Leptonica cannot read is left to `pixRead`, whose
   refusal says why.

## Status

Verified natively on x86_64 Linux (the smoke test 229/0 with English data, clean under
ASan/UBSan) and on the headless Linux server engine (`tests/engine-selftest.lc` 73/0 on
OXT-Beyond's 9.7.1-OXT, 2026-11-30, locally built library). Release run 46690429266
(2026-12-01) committed the six desktop and four Android libraries, and the committed
`x86_64-linux` one passed the engine self-test 73/0 that day. The published package
(`v2026.12.26.7`) passed the engine self-test on OXT-Beyond 0.2.8's server engines for Windows,
Linux (x86_64 and ARM) and macOS on 2026-12-26 (the suite's run 52027642081: 18 checks on each, no
language data there), and OXT-Beyond 0.2.10's IDE on Windows, macOS and Linux (x86_64 and ARM)
installed it and had one answer from it the next day (run 52034978284). A picture read on any of
those but Linux on x86_64, engines of 32 bits, Android, and more than that in an IDE: verified
statically; needs an OXT pass. Open work is in the suite's `docs/WORK-PLAN.md`.
