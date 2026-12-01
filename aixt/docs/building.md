# Building aixt

## Dependencies

CMake 3.22+, a C++17 compiler (gcc 11, clang 14, Visual Studio 2022 or newer), git, and network
access on the first configure: llama.cpp and whisper.cpp are fetched from their repositories
by tag, shallow, and the commit each tag gave is then checked against the one
`CMakeLists.txt` pins (`AIXT_LLAMA_COMMIT`, `AIXT_WHISPER_COMMIT`): a moved tag stops the
build. To build with no network, clone both yourself at those commits and pass
`-DFETCHCONTENT_SOURCE_DIR_LLAMA=<path> -DFETCHCONTENT_SOURCE_DIR_WHISPER=<path>` (the commit
check still applies). Nothing else is needed on any platform: no BLAS, no OpenMP, no GPU SDK.

## Build and test

```sh
cmake -S . -B build -DAIXT_BUILD_TESTS=ON -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
(cd build && ctest --output-on-failure)
```

That makes `build/aixt.so` (`.dylib`, `.dll`) and runs two tests:

- `smoke` (`tests/smoke_test.c`) calls every export of the shim and checks the results over
  `tests/fixtures/tiny.gguf` and whisper.cpp's own test model and recording: loading, chat
  prompts in several templates, generation (length, seeds, stop texts, grammars, every option,
  a job cancelled, a job's model freed under it), embeddings, transcription, and every
  refusal.
- `fuzz` (`tests/fuzz_test.c`) makes random calls in random order with random arguments,
  leaves jobs running for other calls to meet, frees models under them, and loads damaged
  model files and noise as recordings. `aixt_fuzz <seed> <iterations>` runs one seed; a
  failure prints the seed and the call.

`tests/fixtures/tiny.gguf` is made by `tools/build-test-model.py` from nothing (Python's
standard library, a fixed seed): a llama network of two layers and 32 numbers a token with a
ChatML template. Its words are nonsense; every call through llama.cpp is real. Its `--check`
is a gate, so the committed file is what the script writes.

Under the sanitizers (a shim change is done when this is green):

```sh
cmake -S . -B build-asan -DAIXT_BUILD_TESTS=ON -DAIXT_SANITIZE=address
cmake --build build-asan -j && (cd build-asan && ctest --output-on-failure)
```

The sanitizers cover llama.cpp, ggml and whisper.cpp too, not only the shim. For a change to
jobs or loading, sweep the fuzz test over many seeds:
`for s in $(seq 1 150); do build-asan/aixt_fuzz $s 400 | tail -1; done`.

## A real model

The smoke test's REAL section runs where these name files, and is skipped (and says so)
otherwise:

```sh
AIXT_REAL_MODEL=stories15M-q4_0.gguf \
AIXT_REAL_EMBED=bge-small-en-v1.5-f16.gguf \
AIXT_REAL_SPEECH=ggml-tiny.en.bin AIXT_REAL_AUDIO=jfk.wav \
  build/aixt_smoke
```

It checks that a language model writes English, that an embedding model puts two sentences
that mean alike nearer than two that do not, and that a speech model hears "ask not what your
country can do for you" in whisper.cpp's sample. The native lane downloads the models, each
checked against a pinned hash.

## The engine self-test

```sh
lc-compile --modulepath <engine>/modules/lci --manifest /tmp/manifest.xml --output /tmp/aixt.lcm src/aixt.lcb
<engine>/server-community tests/engine-selftest.lc /tmp/aixt.lcm build/aixt tests/fixtures/tiny.gguf \
  <whisper.cpp>/models/for-tests-ggml-tiny.bin <whisper.cpp>/samples/jfk.wav
```

The library argument is the built file WITHOUT its extension. The two speech arguments are
optional (the speech checks are skipped without them). The exit status is the number of
failures.

## Speed, and why the library gives some up

The library is built for every computer of its kind, not for the one that built it
(`GGML_NATIVE` OFF). On x86 that means SSE4.2, which every 64-bit processor since 2008 has,
and no AVX2: about half the speed AVX2 would give on a processor that has it. ggml can choose
the best code at run time only by loading one of several libraries, and an extension is one
library. On an Apple processor the arm64 slice uses the dot-product and half-precision
instructions every Apple processor has. A model of 1 to 4 billion parameters, quantised to 4
bits, answers at reading speed on a recent laptop; larger models work, slower.

CPU only: a GPU backend (Metal, CUDA, Vulkan) would be a second library or a driver the
engine's process depends on.

## macOS

Build each architecture on its own and join them:

```sh
cmake -S . -B build-arm64 -DCMAKE_OSX_ARCHITECTURES=arm64 -DCMAKE_BUILD_TYPE=Release
cmake -S . -B build-x86_64 -DCMAKE_OSX_ARCHITECTURES=x86_64 -DCMAKE_BUILD_TYPE=Release
cmake --build build-arm64 -j && cmake --build build-x86_64 -j
lipo -create build-arm64/aixt.dylib build-x86_64/aixt.dylib -output aixt.dylib
```

A configure with both architectures at once is refused: ggml picks its SIMD code by one
architecture, so a two-slice build in one pass would compile neither slice's.

## The gates

`bash tools/run-gates.sh` runs this member's compiler-free gates: the static checker, the
shim coverage gate (with its fixture test first), the test model's `--check`, the API
reference's `--check` and the committed libraries' manifest. The suite's
`tools/build-all.sh --gates` runs the same script.

## Committing libraries

Never by hand: the suite's `release-binaries.yml` builds every platform, checks each library
(name, object format, architecture, exports, the macOS floor) and commits them with the
manifest. `tools/package-extension.py` is the step it uses to place one.
