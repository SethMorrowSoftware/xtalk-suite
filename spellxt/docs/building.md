# Building spellxt

## Dependencies

CMake 3.22+, a C and C++14 compiler, and network access on the first configure: Hunspell is
fetched from its repository at the commit `CMakeLists.txt` pins (`SPELLXT_HUNSPELL_COMMIT`,
the commit of its v1.7.6 tag). To build with no network, clone Hunspell yourself, check that
commit out and pass `-DFETCHCONTENT_SOURCE_DIR_HUNSPELL=<path>`. Nothing else is needed on
any platform.

Hunspell's own build is not used. Its library is the eleven `.cxx` files of `src/hunspell`,
compiled here unchanged as an object library with the definitions its own CMake gives a
static build, and linked with the shim into ONE library. Its command-line tools and text
parsers are not compiled: the shim cuts a text into words itself. A file added to
`src/hunspell` upstream stops the configure, so a bump cannot leave one out silently, and so
does a pinned commit whose `hunversion.h` is not the version beside it.

No dictionary is built in or fetched by the build. The tests write small dictionaries of
their own, and ask a real one where a folder is named:

```sh
python3 tools/fetch-dictionary.py --into ~/dictionaries en
```

downloads the catalog's English dictionary (its three files, each checked against the size
and SHA-256 the library itself carries) into `~/dictionaries/en/`.

## Build and test

```sh
cmake -S . -B build -DSPELLXT_BUILD_TESTS=ON -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
SPELLXT_TEST_DICTIONARIES=~/dictionaries ctest --test-dir build --output-on-failure
```

That makes `build/spellxt.so` (`.dylib`, `.dll`) and runs two tests:

- `smoke` (`tests/smoke_test.c`) calls every export of the shim and checks the results:
  dictionaries in UTF-8 and in 8-bit encodings, words, suggestions, stems, a person's words,
  the options, texts of every kind, the catalog, every refusal and dead handles. For
  `spellCheckText` it plays the engine's part: it answers the shim's questions about a
  line's chars the way an engine would, under several different rules for what a char is,
  and the ranges must be right under each.
- `fuzz` (`tests/fuzz_test.c`) makes random calls on live and dead spellers: words and
  texts glued from fragments, random bytes, wrong lengths, and a text's questions answered
  rightly, wrongly, half or not at all. Then it opens copies of small dictionaries, each
  with a few random wounds (a byte changed, a line lost, a rule put in), and asks them
  things: every one must be refused or answer. `spellxt_fuzz <seed>` runs one seed, and
  `spellxt_fuzz <seed> <aff> <dic>` 200 damaged copies of a dictionary you name.

With `SPELLXT_TEST_DICTIONARIES` naming a folder that holds `en/`, the smoke test also asks
the real English dictionary; without it that part says it was skipped.
`SPELLXT_REQUIRE_DICTIONARIES=1` makes a missing folder a failure, which is how the lanes run.

Under the sanitizers (a shim change is done when this is green):

```sh
cmake -S . -B build-asan -DSPELLXT_BUILD_TESTS=ON -DSPELLXT_SANITIZE=address -DCMAKE_BUILD_TYPE=Debug
cmake --build build-asan -j
SPELLXT_TEST_DICTIONARIES=~/dictionaries ctest --test-dir build-asan --output-on-failure
```

The sanitizers cover Hunspell too, not only the shim: a bad read inside it on a hostile word
or a damaged dictionary is exactly what the run is for.

## 32-bit x86

`-DCMAKE_C_FLAGS=-m32 -DCMAKE_CXX_FLAGS=-m32` (with gcc's and g++'s multilib installed)
builds the 32-bit library.

## Windows and macOS

On Windows the compiler is MSVC (`-A x64` or `-A Win32`), and the library carries the C and
C++ runtimes, so a PC without the Visual C++ Redistributable loads it. A dictionary's path is
UTF-8 on every platform; on Windows the shim opens it through the wide-character API, so a
folder named in any alphabet works. Hunspell opens a path so only where MSVC built it: MinGW
builds a library too, and the configure warns that a dictionary in such a folder would open
there with no words.

On macOS, `-DCMAKE_OSX_ARCHITECTURES="arm64;x86_64"` builds both architectures in one pass
(Hunspell has no per-architecture source files) and the tests run the Intel half with
`arch -x86_64 build/spellxt_smoke`.

## The web (wasm32-emscripten)

```sh
emcmake cmake -S . -B build-web -DSPELLXT_BUILD_TESTS=ON
cmake --build build-web -j
SPELLXT_TEST_DICTIONARIES=~/dictionaries ctest --test-dir build-web --output-on-failure
```

A browser loads no library, so the web build is a static archive, `spellxt.a`, for
OXT-Beyond's web engine to link in: the shim, Hunspell, and a generated table of the symbols
the binding names (`spellxt_web_exports`). The two tests run against that archive under
node, with the real file system (`-sNODERAWFS=1`), since they write dictionaries and read
them back. No web engine has linked it yet. In a browser a dictionary's two files have to be
in the engine's own file system before `spellOpen` can read them.

## The engine tests

`tests/engine-selftest.lc` runs on OXT-Beyond's headless server engine over a built library:

```sh
lc-compile -Werror --modulepath <engine>/modules/lci --modulepath out --output out/spellxt.lcm src/spellxt.lcb
LC_ALL=C.UTF-8 SPELLXT_TEST_DICTIONARIES=~/dictionaries \
   server-community tests/engine-selftest.lc out/spellxt.lcm build/spellxt
```

The second argument is the library's path without its extension. It prints PASS and FAIL
lines and a `SUMMARY passed failed` line, and exits non-zero on any failure. It sets every
range `spellCheckText` gives as the flaggedRanges of a real field and reads it back, so it is
the test of the claim the native one can only play at: that the places are a field's own
chars. `LC_ALL=C.UTF-8` is for one check, a dictionary in a folder named in three alphabets:
on Linux the engine cannot make such a folder under the plain C locale, and the check says so.
On Windows and macOS the command is the same with the paths written with `/`, and the native
lane runs both tests there as well, on 64-bit Windows and on a Mac, over the library it has
just built.

`tests/engine-demo.lc` opens `examples/spellxt-demo.livecodescript` on the same engine and
drives it, with what a person does sent as the messages the engine would send:

```sh
server-community tests/engine-demo.lc examples/spellxt-demo.livecodescript \
   out/spellxt.lcm build/spellxt ~/dictionaries
```

With only the demo's path it opens the stack WITHOUT the extension, which must say what is
missing and throw nothing. With `SPELLXT_DEMO_DOWNLOAD=1` it also presses the stack's own
Download and use in an empty folder, from the internet.

No IDE carries the server engine. `tools/run-app-engine-tests.py` runs both tests in the
engine that apps run on, which every IDE has a copy of, without a window or, with `--window`,
with one:

```sh
python3 tools/run-app-engine-tests.py <engine>/standalone-community out/spellxt.lcm \
   build/spellxt.so --dictionaries ~/dictionaries
```

That is also how to try spellxt on another IDE's engine. LiveCode Community 9 and OpenXTalk
keep theirs below `Runtime`, in the folder of their platform, as a file called `Standalone`;
on Windows copy it and the `revsecurity.dll` beside it into a folder of your own and add
`.exe` to its name.

## The gates

```sh
bash tools/run-gates.sh
```

`tools/run-gates.sh` is the member's whole compiler-free list. Three files under `src/` and
two pages under `docs/` are generated; after changing what they are made from, run the tool
without `--check`:

| File | Tool | From |
|---|---|---|
| `src/spell_unicode.inc` | `tools/build-unicode-tables.py` | Python's `unicodedata` (its Unicode version is written in the file) |
| `src/spell_encodings.inc` | `tools/build-encoding-tables.py` | Python's codecs |
| `src/spell_catalog.inc`, `docs/dictionaries.md` | `tools/build-dictionary-catalog.py --source <clone>` | a clone of the dictionary collection (the tool's `COMMIT`, and those of its `OLDER`) |
| `docs/api-reference.md` | `tools/build-api-reference.py` | the doc blocks of `src/spellxt.lcb` |

`tools/check-pins.py` holds Hunspell's version and commit, the catalog's commits, the Unicode
version and the ABI number to every file that names them; with `--source build/_deps` it
also checks that the fetched Hunspell is at the pinned commit.

The letter table follows the Unicode version of the Python that wrote it (Unicode 15.1.0,
which is Python 3.13's), and only a Python with that version can write the same bytes again.
So `tools/build-unicode-tables.py --check` compares byte for byte under such a Python, and
under any other says in a NOTE that it could not, and holds the table to its shape and to
letters no version moves. `--check --exact` turns that NOTE into a failure: the native lane
runs it under Python 3.13, so the bytes are compared in one place at least. Regenerate the
table under that Python, or let the version move and change the pages that name it.

`tools/test-member-gates.py` runs first and breaks each of these gates on purpose: a copy of
the member with one file wrong must be refused by name, or the gate that should have refused
it is the bug.

## Release libraries

The desktop and Android libraries come from the suite's `release-binaries.yml` dispatch, never
from a developer's machine. The web archive is the exception every member shares: it is built
by hand with the Emscripten version OXT-Beyond's web engine is built with, placed in
`src/code/wasm32-emscripten/` by the build, and committed with its `MANIFEST.sha256` line.
