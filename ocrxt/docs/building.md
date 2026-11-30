# Building ocrxt

## What is built

`CMakeLists.txt` builds one library, `ocrxt.<ext>`, in two stages:

1. **The pinned libraries.** zlib, libpng, libjpeg-turbo, Leptonica and Tesseract, each
   fetched at the commit `CMakeLists.txt` pins and built by its OWN CMake through
   ExternalProject, in that order, static, always Release, and installed into one prefix,
   `ocr-deps/` in the build folder. Each finds the one before it there. Leptonica reads PNG,
   JPEG, BMP and PNM; Tesseract has only its LSTM recognizer, no OpenMP, curl, libarchive or
   training tools. libjpeg-turbo is built without its SIMD code, so no platform needs NASM.
2. **The shim.** `src/CMakeLists.txt`, a second project configured against `ocr-deps/`, finds
   Tesseract through its own CMake package and links it and everything under it into
   `ocrxt.<ext>`, which exports `ocx_*` and nothing else.

```sh
cmake -S . -B build -DOCRXT_BUILD_TESTS=ON -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
(cd build && ctest --output-on-failure)
```

Needs a C and C++ compiler (C++17), CMake 3.22 and git. The first build takes several minutes:
Tesseract is the large one.

- `-DFETCHCONTENT_SOURCE_DIR_<NAME>=<checkout>` (`ZLIB`, `LIBPNG`, `LIBJPEG`, `LEPTONICA`,
  `TESSERACT`) builds from a local checkout, which must be at the pinned commit.
- `-DOCRXT_DEPS=<folder>` reuses another build folder's finished `ocr-deps/`, so a second
  build of the shim (the sanitizer one) skips stage 1.

## The tests and language data

`tests/smoke_test.c` calls every export of the shim. Without language data it runs its
offline half (refusals, stale handles, pictures that are not pictures) and prints
`XTALK_TEST_PARTIAL:`; with it, it reads the receipt fixtures in `tests/fixtures/` and checks
the text, the words and their boxes, background reading and cancelling, and two PDFs.

```sh
mkdir -p ~/tessdata
curl -L -o ~/tessdata/eng.traineddata \
  https://raw.githubusercontent.com/tesseract-ocr/tessdata_fast/87416418657359cb625c412a48b6e1d6d41c29bd/eng.traineddata
echo "7d4322bd2a7749724879683fc3912cb542f19906c83bcc1a52132556427170b2  $HOME/tessdata/eng.traineddata" | sha256sum -c
OCRXT_TEST_TESSDATA=~/tessdata ctest --test-dir build --output-on-failure
```

`OCRXT_REQUIRE_TESSDATA=1` makes the missing data a failure instead of a partial pass (the
native lane sets it). `tools/make-fixtures.py` remakes the fixtures (it needs Pillow and the
DejaVu Sans font); they are committed, so no build needs it.

## Sanitizers

```sh
cmake -S . -B build-asan -DOCRXT_BUILD_TESTS=ON -DOCRXT_SANITIZE=address \
      -DCMAKE_BUILD_TYPE=Debug -DOCRXT_DEPS=$PWD/build/ocr-deps
cmake --build build-asan -j && OCRXT_TEST_TESSDATA=~/tessdata ctest --test-dir build-asan
```

ASan and UBSan instrument the shim and the test, not Tesseract or the libraries under it.

## On an engine

`tests/engine-selftest.lc` runs the binding on OXT-Beyond's headless server engine
(`server-community`, from the `-binaries` archive of a release):

```sh
lc-compile -Werror --modulepath <engine>/modules/lci --manifest /tmp/manifest.xml \
           --output /tmp/ocrxt.lcm src/ocrxt.lcb
OCRXT_TEST_TESSDATA=~/tessdata <engine>/server-community tests/engine-selftest.lc \
           /tmp/ocrxt.lcm $PWD/build/ocrxt /tmp $PWD/tests
```

The arguments are the module, the library without its extension, a folder it may write in,
and this `tests/` folder.

## The gates

```sh
bash tools/run-gates.sh
```

Compiler-free: the static gate, the smoke test's coverage of every export, every foreign
binding against its C definition (with the engine self-test's generated sweep), the pins said
the same way everywhere, and `docs/api-reference.md` generated from the doc blocks. Each gate
has a fixture test that runs first and proves it can fail.

## Platforms

- **Linux** (x86_64, arm64, x86): the C++ runtime is linked into the library, so it needs no
  particular libstdc++.
- **Windows** (x86_64, x86): MSVC, with its static runtime.
- **macOS**: one universal library, built as two slices and joined with `lipo`, because
  Tesseract's own CMake turns on x86 vector instructions that an arm64 slice cannot take.
  Floor 10.15 (11.0 for arm64).
- **Android** (arm64, armv7, x86_64, x86): the suite's `tools/build-android.sh ocrxt
  <abi>-android`, at API 21. There Tesseract's build also requires Google's cpu_features
  (its `ndk_compat` library), a sixth pinned stage that only an Android build fetches.
- **Web: not built.** A web engine links a member's archive into its own module, and Tesseract
  would add several megabytes and a language download to every web stack that loads it.
  The browser route would be tesseract.js (Tesseract compiled to WebAssembly) behind the same
  `ocr*` handlers, which is its own piece of work; the suite's `docs/WORK-PLAN.md` records it.
