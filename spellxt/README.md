# spellxt

**Spell checking - Hunspell - for OpenXTalk / the xTalk family.**

spellxt says which words of a field are not in the dictionary, and what each might have been.
It is [Hunspell](https://github.com/hunspell/hunspell), the spell checker of LibreOffice,
Firefox and Chrome, built into one library that runs inside the stack, so nothing a person
types is sent anywhere. It sits behind the family's flat C shim and a thin LCB layer:

```
Hunspell 1.7.6 (a pinned commit, built from source, its files unchanged)
   |- C++ shim   src/spell_shim.cpp  ->  spellxt.{so,dll,dylib}   (ABI: spx_*, v1; Hunspell linked in)
        |- LCB binding  src/spellxt.lcb     (org.openxtalk.library.spellxt; public spell*)
```

**Dictionaries are downloaded, not bundled.** Hunspell needs two files for each language, an
`.aff` and a `.dic`. spellxt knows where to download 90 of them
([docs/dictionaries.md](docs/dictionaries.md)), each at a fixed revision, and the size and
SHA-256 of every file, so a stack can refuse a download that is not the file. Any other
Hunspell dictionary opens too: LibreOffice's, or the ones a Linux system keeps in
`/usr/share/hunspell`. **Each dictionary has a license of its own**, which is not spellxt's;
`spellDictionaryLicense` names it and its text is downloaded with the words.

## What it can do

- **Mark the misspelled words of a field** with the engine's own red underline, in one line:
  `set the flaggedRanges of field "Body" to spellCheckText(sSpeller, the text of field "Body")`.
  The places come back as the field counts its chars, whatever the text holds: emoji, flags,
  accents typed as their own characters, Korean typed letter by letter.
- **Say what a word might have been** (`spellSuggest`), whether one word is right
  (`spellCheck`), and which dictionary words it is made from (`spellStem`, `spellAnalyze`).
- **Any language Hunspell has a dictionary for**, several open at once. A dictionary may be
  written in UTF-8 or in one of the 8-bit encodings Hunspell reads; words go in and come out
  as the engine's own text either way.
- **A person's own words**: `spellAddWord` makes a word right, `spellAddWordLike` gives it
  the endings of a word the dictionary has, `spellRemoveWord` makes one wrong, and
  `spellAddWords` takes a whole list, in the form of a Hunspell personal dictionary.
- **What a check passes over**: words with digits in them, web and mail addresses, and words
  all in capitals if you ask (`spellSetOption`).
- **The words of a text as a person means them.** A typographic apostrophe matches a plain
  one, and a letter with accents matches however the text and the dictionary write it, as one
  character or as several; "well-knwon" underlines only "knwon"; "etc." and "e.g." are found
  with their dots, and German "Schul-" with its hyphen; a soft hyphen inside a word is not
  seen. What no dictionary can judge is left alone: a single letter, a Roman number.
- **The family's rules.** Nothing calls into script and there is no thread (rule 1): every
  call runs to its end. Every export is wrapped so no C++ exception crosses the boundary
  (rule 2); a result crosses as one text (rule 3); a speller is a generation-tagged integer
  handle, and a stale one is a harmless no-op (rule 4).

What it does not do: grammar; languages written without spaces between words (Chinese,
Japanese, Thai and their kin: Hunspell cannot find where a word ends there, so such text is
passed over, never marked); guess which language a text is in; or correct anything by itself.

## Install

1. Download the spellxt package (`.lce`) from the suite's extensions page,
   <https://sethmorrowsoftware.github.io/xtalk-suite/>.
2. In OXT-Beyond, OpenXTalk, HyperXTalk or LiveCode Community 9, open **Tools > Extension
   Manager**, click **+** and choose the file.
3. Ask for its version in the message box:

   ```
   put spellLibraryVersion()
   -- spellxt ABI 1; Hunspell 1.7.6; Unicode 15.1.0
   ```

## Quick taste

```livecodescript
local sSpeller

on openStack
   local tFolder, tPart
   put specialFolderPath("documents") & "/MyStack dictionaries" into tFolder
   if there is not a folder tFolder then create folder tFolder
   repeat for each item tPart in "aff,dic,license"
      fetchPart tFolder, "en", tPart
   end repeat
   put spellOpen(tFolder & "/en.aff", tFolder & "/en.dic") into sSpeller
   if sSpeller is 0 then answer spellLastError()
end openStack

command fetchPart pFolder, pTag, pPart
   local tFile, tData
   put pFolder & "/" & pTag & "." & pPart into tFile
   if there is a file tFile then exit fetchPart
   put url spellDictionaryURL(pTag, pPart) into tData
   if spellDictionaryVerify(pTag, pPart, tData) then
      put tData into url ("binfile:" & tFile)
   end if
end fetchPart

on textChanged   -- the engine sends it to a field that was typed in
   if the short name of the target is "Body" then
      set the flaggedRanges of field "Body" to spellCheckText(sSpeller, the text of field "Body")
   end if
end textChanged

on closeStack
   spellClose sSpeller
end closeStack
```

[docs/getting-started.md](docs/getting-started.md) carries on from there, and
`examples/spellxt-demo.livecodescript` is all of it in one window: a field checked as you
type, the suggestions for the word the caret is in, your own words, and a dictionary chosen
from the list and downloaded.

## Status

Joined the suite on 2026-12-26. What has run, and where:

- **Natively**, on x86_64 Linux: the smoke test (`tests/smoke_test.c`) calls every export of
  the shim: dictionaries in UTF-8 and in 8-bit encodings, words, suggestions, a person's
  words, the options, texts of every kind with a test playing the engine's part in counting
  chars, the catalog, refusals of every kind, stale handles. With the real English dictionary
  it passes 14621/0, clean under ASan/UBSan. The fuzz test (`tests/fuzz_test.c`: random
  calls on live and dead spellers, with words and texts glued from fragments, random bytes
  and wrong lengths, and dictionaries opened after a few random wounds) is clean under
  ASan/UBSan too. Built as 32-bit x86 on the same machine (`-m32`), both tests passed with
  the same counts, and so they did in the native lane's first run that day on every desktop
  platform: Linux on x86_64, x86 and ARM, Windows on x64 and x86, and macOS on both of its
  architectures. On Android they passed in the lane's second run, for both x86 ABIs on an
  Android 5.0 emulator (12585/0: no real dictionary is put on the device); the two ARM ABIs
  are built and not run.
- **On an engine**, the same day: `tests/engine-selftest.lc` ran on OXT-Beyond 0.2.7-rc.6's
  headless Linux server engine (9.7.1-OXT, x86_64) over a locally built library and passed
  227/0: the module loaded, every range `spellCheckText` gave was set as a real field's
  flaggedRanges, read back the same and held the misspelled word (with emoji, flags, typed
  accents, jamo, Devanagari and Thai in the text), dictionaries opened from a folder named in
  three alphabets, and every public handler was called. 0.2.10's server engine
  (9.7.1-BeyondEngine), released that day, gave the same 227/0.
- **The demo**, the same day: `tests/engine-demo.lc` opened
  `examples/spellxt-demo.livecodescript` on that server engine and passed 159/0, and 165/0 with
  the stack's own download of the English dictionary from the internet. On the same release's
  DESKTOP engine, on a virtual screen (Xvfb, no window manager), the window was drawn and
  looked at in a snapshot, and it was typed into and clicked with real key and mouse events
  sent through X: the underlines came after the keys rested, a click in a word listed its
  suggestions, a click on one replaced the word, and Add kept a word. On 0.2.10's two engines
  the demo did the same: 159/0 and 165/0, and the same keys and clicks on the virtual screen,
  where the word added in the earlier run was still known. The real pointer also found a fault,
  on both releases, that no message sent by a script shows: after a click in the list of
  languages an EMPTY text took no more keys. The stack now puts the caret back after every
  click in a list.
- **The Windows engine**, the same day, in the native lane (run 51925070005): OXT-Beyond
  0.2.7-rc.6's 64-bit Windows server engine, on GitHub's Windows machine and over the library
  as Visual C++ builds it, passed the self-test 225/0, the folder named in three alphabets
  included, and the demo 75/0. A server engine draws no window, so nobody has seen one there.
- **The Mac's engine**, the same day: 0.2.7-rc.6's server engine on GitHub's Apple silicon Mac
  passed the self-test and the demo over the library the lane built, and the self-test again as
  an Intel program (run 51932308128: 227/0, 76/0 and 227/0). The run before had passed the
  first of them (225/0 then) and stopped, because the lane misread the engine's line ends, a CR
  alone.
- **The Windows engine, under Wine**, the same day: the 64-bit Windows server engines of both
  releases ran on Linux over a MinGW build of the library. The demo passed 76/0, and pressed
  its own download. The self-test passed 226 of 227: Hunspell opens a path as UTF-8 only
  where MSVC built it (as the released libraries are), so the folder named in three alphabets
  failed, and with a file opening that reads UTF-8 put into that build it was 227/0. On
  0.2.7-rc.6's Windows DESKTOP engine the demo's window was drawn, typed into and clicked with
  the same real keys and pointer as on Linux, with the same results. This is not a real
  Windows.
- **In the engine of an app**, the same day: both tests ran in the engine that apps and IDEs
  run on (`tools/run-app-engine-tests.py`), OXT-Beyond 0.2.7-rc.6's and 0.2.10's on Linux,
  without a window and with one on a virtual screen: 227/0, 159/0 and, without the extension,
  8/0 each time. The native lane does the same on 0.2.7-rc.6's for Linux, Windows and macOS.
- **On a Windows 11 PC**, the same day, in the app engines of three IDEs, over the libraries in
  `src/code/`: OXT-Beyond 0.2.9's and LiveCode Community 9.6.3's, 64-bit and 32-bit, and
  OpenXTalk Lite 1.15's (9.7.1-OXT, 64-bit) gave the same 227/0, 159/0 and 8/0. The first run
  of the self-test had ended early in the last two: they throw a caught conversion error a
  second time ([docs/getting-started.md](docs/getting-started.md), the conventions), and the
  test now expects it.
- **In the IDE**, the same day: OXT-Beyond 0.2.10's Linux IDE, on a virtual screen with a
  window manager, installed the package (made as the suite makes it, over locally built
  libraries), loaded it, and loaded it again by itself after a restart. Its Dictionary showed
  the handlers' pages, and the Extension Manager listed it and uninstalled it. The demo,
  pasted into a stack, saved and opened again, downloaded English by its button, underlined
  the wrong words, listed suggestions for the one clicked and put in the one chosen, let the
  typing go on, showed the dictionary's license, and still knew an added word when it was
  opened once more.
- **For the web**, the same day: the archive OXT-Beyond's web engine would link
  (`src/code/wasm32-emscripten/spellxt.a`, built with Emscripten 6.0.12) passed the same two
  tests under node, the smoke test 14621/0 with the real English dictionary. Three builds of
  it, in different folders and from a fresh download of Hunspell, gave the same bytes.
- **The libraries in `src/code/`** are the suite's release run 51964033903's, of the same day
  (six desktop platforms and four Android ABIs), and the web archive above. Over them the
  self-test passed 227/0 and the demo 159/0 again: on both releases' 64-bit Linux engines, the
  server's and the app's; on 0.2.10's 32-bit Linux app engine; and on 0.2.7-rc.6's two 64-bit
  Windows engines under Wine, the folder named in three alphabets included. Their package, made
  as the suite makes it, was installed, loaded and asked by the suite's own check.
- **The package from the extensions page** (`v2026.12.26.5`), the same day: its self-test passed
  212/0 on each of OXT-Beyond 0.2.8's five desktop server engines: Linux on x86_64 and on ARM,
  Windows, and macOS on Apple silicon and as an Intel program (run 51978036417; the other 15
  checks want the real English dictionary, which that run does not download). In 0.2.10's Linux
  IDE, on the virtual screen, it was installed, and the demo downloaded German by its button; a
  mistake typed with real keys was underlined, and the suggestion clicked took its place. After
  the IDE was quit and started again the library loaded by itself, the saved demo opened with
  German still chosen, and the suite's `start-here` opened the demo from its row.
- **As people install it**, on 2026-12-27: OXT-Beyond 0.2.10's IDE on Windows, macOS and
  Linux (x86_64 and ARM) installed the package from the suite's extensions site
  (`v2026.12.26.7`), and it loaded, answered one call and was there again after a restart (the
  suite's run 52034978284, repeated after every release).
- **Not yet:** an IDE on Windows or macOS has made that one call and no more; LiveCode
  Community's and OpenXTalk's own have not loaded it, nor has an engine on Android or the web,
  HyperXTalk was not tried, and no person has used it at a real screen: there, it is verified
  statically; needs an OXT pass.

## Building and testing

```sh
cmake -S . -B build -DSPELLXT_BUILD_TESTS=ON -DCMAKE_BUILD_TYPE=Release && cmake --build build -j
python3 tools/fetch-dictionary.py --into ~/dictionaries en
SPELLXT_TEST_DICTIONARIES=~/dictionaries ctest --test-dir build --output-on-failure
bash tools/run-gates.sh
```

A C and C++ compiler, CMake 3.22, git and Python 3. The first configure fetches Hunspell at
its pinned commit; the build takes less than a minute. [docs/building.md](docs/building.md) has
the sanitizer build, the engine tests and each platform.

## Documentation

- [docs/getting-started.md](docs/getting-started.md) - dictionaries and their licenses,
  checking a field as someone types, suggestions, a person's own words, what counts as a
  word, the limits.
- [docs/dictionaries.md](docs/dictionaries.md) - the dictionaries spellxt can download, with
  the license of each, generated from the library's own table.
- [docs/api-reference.md](docs/api-reference.md) - every `spell*` handler, generated from the
  binding's doc blocks.
- [docs/building.md](docs/building.md) - builds, tests, the gates, each platform.
- [CLAUDE.md](CLAUDE.md) - rules and gotchas for anyone changing this member.

## License

spellxt's own code is MIT (see [LICENSE](LICENSE)). Hunspell is linked into its library, its
files unchanged. Its authors offer it under the MPL 1.1, the GPL 2.0 or later, or the LGPL 2.1
or later, and the library is passed on with all three choices open: by itself it is used under
the MPL 1.1, and together with a program under the GPL (OXT-Beyond, HyperXTalk, LiveCode
Community, an app built with one of them) under the GPL 2.0 or later.
[THIRD-PARTY-LICENSES.md](THIRD-PARTY-LICENSES.md) says where its source is and carries every
notice in full, with the Unicode license of the letter tables. A dictionary is not part of
spellxt: each one has the license its authors gave it.

<!-- ==== SUITE RELATIONSHIP BEGIN (generated by tools/sync-member-readmes.py in the xTalk suite from tools/member-registry.py and the carried-copy registries; do not edit inside the markers) ==== -->

## Relationship to the xTalk suite

spellxt is developed in the **xTalk suite** monorepo at https://github.com/SethMorrowSoftware/xtalk-suite, as its
`spellxt/` member, and PUBLISHED from there into this repository,
https://github.com/SethMorrowSoftware/spellxt: once a change lands on the suite's `main` and
the suite's gates pass, the suite's `tools/publish-members.py` replays it
here as a commit carrying a `Suite-Commit:` trailer that names the suite
commit it came from. The suite is the source of truth; this repository is
its published copy, one commit for each change to `spellxt/` that landed on
the suite's `main`.

**Contributing.** Please open issues and pull requests at the suite. A pull
request opened here is not lost - the suite brings it home with
`python3 tools/publish-members.py port spellxt --ref pull/<n>/head`, keeping its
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

- The demo UI kit (`tools/ui-kit.livecodescript`; gate `tools/check-ui-kit-drift.py`) in `examples/spellxt-demo.livecodescript`.
- The boot self-check block (`tools/demo-selfcheck.livecodescript`; gate `tools/check-demo-selfcheck-drift.py`) in `examples/spellxt-demo.livecodescript`.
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
