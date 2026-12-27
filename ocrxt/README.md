# ocrxt

**Text recognition (OCR) - Tesseract 5 - for OpenXTalk / the xTalk family.**

ocrxt reads the text in a picture: a scanned page, a photo of a receipt or an invoice, a
screenshot, a form. It is [Tesseract](https://github.com/tesseract-ocr/tesseract), the
open-source OCR engine, with [Leptonica](http://www.leptonica.org/) under it, built into one
library that runs inside the stack, so no picture is sent anywhere. It sits behind the family's
flat C shim and a thin LCB layer:

```
Tesseract 5.5.5 + Leptonica 1.87.0 + libpng, libjpeg-turbo, zlib (pinned commits, built from source)
   |- C++ shim   src/ocr_shim.cpp  ->  ocrxt.{so,dll,dylib}   (ABI: ocx_*, v1; all linked in)
        |- LCB binding  src/ocrxt.lcb     (org.openxtalk.library.ocrxt; public ocr*)
```

**Language data is downloaded, not bundled.** Tesseract needs a `.traineddata` file for each
language it reads (English is about 4 MB). A stack downloads the ones it needs, once, from the
address `ocrLanguageURL` gives, which names a fixed commit of Tesseract's own data, so the file
never changes under it.

## What it can do

- **Read a picture** from a PNG, JPEG, BMP or PNM file (`ocrSetImageFile`), from those bytes in
  memory (`ocrSetImageBytes`), or from an image object's pixels (`ocrSetImage` with its
  imageData), in about a hundred languages, several at once (`"eng+deu"`).
- **Text four ways.** Plain text (`ocrText`); every block, paragraph, line, word or character
  with its confidence and its box in the picture (`ocrItems`), to pick the amount beside TOTAL on
  a receipt or a field on a form; and hOCR, TSV and ALTO for other programs.
- **Part of a picture and its layout**: a rectangle to read (`ocrSetRectangle`), the page mode
  (`ocrSetPageMode`: a whole page, one block, one line, one word, scattered text), the
  resolution (`ocrSetResolution`) and any of Tesseract's own parameters (`ocrSetVariable`).
- **Searchable PDFs.** `ocrPDFBegin`, `ocrPDFAddPage` and `ocrPDFEnd` write the pictures with
  the text read from them laid invisibly over them, so the PDF can be searched; or the text
  layer alone. With pdfxt drawing a scanned PDF's pages, the two make it searchable.
- **Big pages without freezing the stack.** `ocrRecognizeStart` reads in the background;
  `ocrRecognizeStep`, called from a timer, says when it is done, with its progress
  (`ocrRecognizeProgress`); `ocrRecognizeCancel` stops it.
- **The family's rules.** No callback reaches script (rule 1): the background reading runs on a
  thread of the shim's own, and the script asks how it is going. Every export is wrapped so no
  C++ exception crosses the boundary (rule 2); a result crosses as one text (rule 3); every
  engine is a generation-tagged integer handle, and a stale one is a harmless no-op (rule 4).

What it does not do: handwriting (Tesseract reads printed text); TIFF, GIF or WebP files
(convert them first); Tesseract's legacy engine (the `fast` and `best` models do not need it);
or run in a browser yet.

## Quick taste

```livecodescript
local sOCR

on openStack
   local tFolder, tFile
   put specialFolderPath("documents") & "/MyStack" into tFolder
   if there is not a folder tFolder then create folder tFolder
   put tFolder & "/eng.traineddata" into tFile
   if there is not a file tFile then
      put url ocrLanguageURL("eng", 0) into url ("binfile:" & tFile)
   end if
   put ocrOpen(tFolder, "eng", empty) into sOCR
   if sOCR is 0 then answer ocrLastError()
end openStack

on readReceipt pPhoto
   if ocrSetImageFile(sOCR, pPhoto) then
      put ocrText(sOCR) into field "text"
   else
      answer ocrLastError()
   end if
end readReceipt

on closeStack
   get ocrCloseAll()
end closeStack
```

[docs/getting-started.md](docs/getting-started.md) carries on from there.

## Status

Joined the suite on 2026-11-30. What has run, and where:

- **Natively**, on x86_64 Linux: the smoke test (`tests/smoke_test.c`) calls every export of the
  shim, with English data: the receipt fixtures read as text, words with their confidence and
  boxes, hOCR, TSV and ALTO, a rectangle, every pixel format, a reading in the background and
  one cancelled, two searchable PDFs and a text-only one, refusals of every kind, stale handles.
  It passes 229/0, clean under ASan/UBSan.
- **On an engine**, the same day: `tests/engine-selftest.lc` ran on OXT-Beyond's headless Linux
  server engine (9.7.1-OXT, x86_64) over a locally built library and passed 73/0: the module
  loaded, the receipt was read through the binding, pixels a script built went in as bytes, a
  reading ran in the background polled from the script, PDFs were written, and every public
  handler was called.
- **Release libraries (2026-12-01):** release run 46690429266 built and committed the six
  desktop and four Android libraries under `src/code/`. The same day the committed
  `x86_64-linux` library passed `tests/engine-selftest.lc` 73/0 on the same server engine,
  with English data.
- **As people install it**: the package from the suite's extensions site
  (`v2026.12.26.7`) passed `tests/engine-selftest.lc` on OXT-Beyond 0.2.8's server
  engines for Windows, Linux (x86_64 and ARM) and macOS (Apple silicon, and as an Intel
  program), 2026-12-26: 18 checks on each, none failed, with no language data there, so
  nothing was read (the suite's run 52027642081). On 2026-12-27 OXT-Beyond 0.2.10's IDE
  on Windows, macOS and Linux (x86_64 and ARM) installed it, and it loaded, answered one
  call and was there again after a restart (run 52034978284). The suite repeats both
  after every release.
- **Not yet:** no engine but 64-bit Linux's has read a picture, none of 32 bits or on
  Android has loaded it, and no IDE has made more than that one call: there, it is
  verified statically; needs an OXT pass.

## Building and testing

```sh
cmake -S . -B build -DOCRXT_BUILD_TESTS=ON -DCMAKE_BUILD_TYPE=Release && cmake --build build -j
OCRXT_TEST_TESSDATA=~/tessdata ctest --test-dir build --output-on-failure
bash tools/run-gates.sh
```

A C and C++ compiler, CMake 3.22, git and Python 3. The first build compiles Tesseract and
the libraries under it (several minutes). [docs/building.md](docs/building.md) has the language
data download, the sanitizer build and the engine test.

## Documentation

- [docs/getting-started.md](docs/getting-started.md) - language data, pictures, words and their
  places, reading in the background, searchable PDFs, the limits.
- [docs/api-reference.md](docs/api-reference.md) - every `ocr*` handler, generated from the
  binding's doc blocks.
- [docs/building.md](docs/building.md) - builds, tests, the gates, each platform.
- [CLAUDE.md](CLAUDE.md) - rules and gotchas for anyone changing this member.

## License

ocrxt's own code is MIT (see [LICENSE](LICENSE)). Tesseract (Apache 2.0), Leptonica (BSD
2-clause), libjpeg-turbo (IJG and BSD), libpng and zlib are linked into its library, and its
Android libraries also carry Google's cpu_features (Apache 2.0);
[THIRD-PARTY-LICENSES.md](THIRD-PARTY-LICENSES.md) carries every notice in full. The language
data a stack downloads is under the Apache License 2.0.

<!-- ==== SUITE RELATIONSHIP BEGIN (generated by tools/sync-member-readmes.py in the xTalk suite from tools/member-registry.py and the carried-copy registries; do not edit inside the markers) ==== -->

## Relationship to the xTalk suite

ocrxt is developed in the **xTalk suite** monorepo at https://github.com/SethMorrowSoftware/xtalk-suite, as its
`ocrxt/` member, and PUBLISHED from there into this repository,
https://github.com/SethMorrowSoftware/ocrxt: once a change lands on the suite's `main` and
the suite's gates pass, the suite's `tools/publish-members.py` replays it
here as a commit carrying a `Suite-Commit:` trailer that names the suite
commit it came from. The suite is the source of truth; this repository is
its published copy, one commit for each change to `ocrxt/` that landed on
the suite's `main`.

**Contributing.** Please open issues and pull requests at the suite. A pull
request opened here is not lost - the suite brings it home with
`python3 tools/publish-members.py port ocrxt --ref pull/<n>/head`, keeping its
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
