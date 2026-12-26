# CLAUDE.md

Guidance for Claude Code in the spellxt member of the xtalk-suite monorepo (`spellxt/`).
Where anything disagrees, the code and this file win.

## What this is

**spellxt** is spell checking for OXT. Hunspell (MPL 1.1 / GPL 2.0+ / LGPL 2.1+, the choice
left open; the eleven `.cxx` files of its library, compiled UNCHANGED at the COMMIT of its
v1.7.6 tag) -> the C++ shim `src/spell_shim.cpp` (exports `spx_*`, **ABI 1**:
`SPX_ABI_VERSION` there equals the literal in `checkABI()` of the binding) ->
`spellxt.{so,dll,dylib}` (bare token, one file; `spellxt.a` for the web) -> the LCB binding
`src/spellxt.lcb` (`org.openxtalk.library.spellxt`, public `spell*`). jsxt is its ancestor
for the build and the shape of its tests, ocrxt for data a stack downloads; their CLAUDE.md
files hold the reasons behind the shared shape.

## The rules

1. **No dictionary in the library or the repository.** A stack downloads the ones it needs.
   `spx_dictionary_url` names each file at a PINNED commit of the catalog's repository
   (`tools/build-dictionary-catalog.py`: `COMMIT`, and `OLDER` for one that has a mistake
   there), and the shim carries each file's size and SHA-256; the shim itself downloads
   nothing. Every dictionary has its authors' own
   license (several are GPL or AGPL), so none is ever committed here or put in a package:
   the tests write small dictionaries of their own, and a real one reaches them through
   `tools/fetch-dictionary.py` and `SPELLXT_TEST_DICTIONARIES`. A second catalog source, or
   bundling a dictionary, is a decision to ask about first.
2. **Hunspell's files are compiled unchanged, and that is a license term.** Under any of
   its three licenses an unmodified Hunspell asks for its notices and for where its source
   is (`THIRD-PARTY-LICENSES.md`, which every package ships). A patched file would be a
   Modification whose source has to be published with every library. So never patch it from
   CMake: work around a problem in the shim, or move the pin. And keep the choice of
   license open in every text that names it: the MPL 1.1 does not go together with the GPL
   of OXT-Beyond, HyperXTalk and LiveCode Community, and Hunspell's GPL 2.0+ does.
   Hunspell's own CMake is not used; `CMakeLists.txt` lists the eleven files and stops if
   the folder holds another.
3. **No thread and no callback** (suite rule 1): every export runs to its end. Nothing here
   may call out of the library.
4. **The exception firewall.** Hunspell is C++ and so is the shim: every export's body runs
   inside `guard()`, which catches everything and returns the export's refusal value. A
   text result is a `const char *` into the one buffer the shim owns, measured by
   `spx_text_length`, declared `Pointer` in the binding and copied by `textOf()`; NEVER a
   `ZString` return. Text goes IN as UTF-8 bytes and is checked to be UTF-8 before a byte of
   it is used; a text to check goes in with its length, because it may hold a NUL.
5. **Generation-tagged integer handles** with a kind (only the speller here):
   `kind << 28 | generation << 16 | slot + 1`, up to 64 slots.
6. **A field's chars are the engine's to count.** `spx_check_text` answers in a field's own
   units, and which code units make one char differs between engines and versions. The shim
   never guesses: a line whose every unit is certain to be one char it sums itself, and for
   any other it leaves a JOB (`spx_check_jobs`, `spx_check_job_count`,
   `spx_check_job_step`) that the binding answers with the engine's own `char` chunks. Do
   not "simplify" this by teaching the shim grapheme rules. The smoke test plays four
   engines with different rules; `tests/engine-selftest.lc` is the proof on a real one.
7. **Never a backwards range.** `set the flaggedRanges of field ... to "5,2"` stopped the
   engine outright (OXT-Beyond 0.2.7-rc.6 and 0.2.10, Linux, 2026-12-26). Every range the
   shim returns has start <= end; the smoke and fuzz tests assert it.
8. **Names are mechanical.** `spx_check_text` is bound as `_spx_check_text` and wrapped by
   `spellCheckText`; `tools/check-shim-coverage.py` (fixture `tools/test-shim-coverage.py`)
   holds the shim, the smoke test, the binding and the engine self-test's sweep to one list.
9. **Done means:** a shim change is green in `spellxt_smoke` and `spellxt_fuzz` under
   `-DSPELLXT_SANITIZE=address -DCMAKE_BUILD_TYPE=Debug` WITH the real English dictionary
   (`SPELLXT_TEST_DICTIONARIES`, `SPELLXT_REQUIRE_DICTIONARIES=1`); a binding change passes
   `lc-compile -Werror` and `tests/engine-selftest.lc` on the server engine; a change to
   the demo passes `tests/engine-demo.lc`, with and without the extension (both tests also
   pass in an app's engine: `tools/run-app-engine-tests.py`); all pass
   `bash tools/run-gates.sh`. An ABI change bumps `SPX_ABI_VERSION` and the literal in
   `checkABI()` together. Native-library changes refresh the committed binary through the
   suite's `release-binaries.yml`, and the web archive by hand (docs/building.md);
   `native-spellxt.yml` never commits.

## Generated text: edit the source, then regenerate

| What | Written by |
|---|---|
| `src/spell_unicode.inc` (letters, marks, digits, unspaced scripts; what an accented letter is made of, and the order of the marks) | `tools/build-unicode-tables.py` |
| `src/spell_encodings.inc` (the 8-bit encodings a dictionary may be written in) | `tools/build-encoding-tables.py` |
| `src/spell_catalog.inc`, `docs/dictionaries.md` | `tools/build-dictionary-catalog.py --source <clone that has COMMIT and those of OLDER>` |
| `docs/api-reference.md` | `tools/build-api-reference.py` |
| `examples/spellxt-demo.livecodescript`'s two carried blocks and its control list | the suite's masters and `tools/check-demo-control-lists.py --write` there |

Each tool's `--check` is a gate. `tools/check-pins.py` holds Hunspell's version and commit,
the catalog's commit and the Unicode version to every file that names them (fixtures:
`tools/test-member-gates.py`, which also breaks each generated file and requires its tool
to refuse it); `--source <build>/_deps` checks the fetched Hunspell.

## As built

- **Words are found by the shim**, not by Hunspell's text parsers (not compiled) and not by
  the engine's word chunk (it keeps punctuation): class tables from Unicode's
  General_Category, the same on every platform. `docs/getting-started.md` section 7 is the
  contract; the smoke test holds each rule.
- **A word is tried several ways before it is called wrong** (`forms_of`, `word_ok`): as
  typed, with each kind of apostrophe (`k_apostrophes`: ', U+2019 and U+02BC, which is a letter
  to Unicode and not in our table; Hebrew's own two marks as ' and "), without zero-width
  joiners and soft hyphens, with its accents written another way (next), and with these
  together, because one word can need two of them. A plain word that is right costs one
  question.
- **An accented letter is one character or several, and Hunspell compares bytes.** `rewritten`
  gives a text in one of three ways: NFC, NFD, and `WAY_JOINED`, which also makes the one
  character that NFC keeps apart (Bengali, Assamese and Punjabi dictionaries have it) or
  replaces (ancient Greek's). It is Unicode's algorithm over generated tables, and gave what
  Python gives on 1.7 million texts. NFC is always tried, the other two only in a dictionary
  that has a word written so (`Ways`, counted by `read_spelling` when it opens): elsewhere
  they could take a mark the dictionary IGNOREs off its letter and make a wrong word right.
- **In a text more is tried, and less is marked** (`in_text`, `judge_word`, `judge`,
  `judge_run`). A wrong word is asked again with the full stop, the hyphen or the apostrophe
  that touches it. One letter and a Roman number in capitals are left alone. Where no word of
  the dictionary has an apostrophe (`read_spelling` reads the two files to find out, because
  Hunspell does not say), what stands between the apostrophes is judged instead. A word a stack
  REMOVED is marked through all of this (`A_FORBIDDEN`, from Hunspell's `SPELL_FORBIDDEN`).
  Each rule ended false underlines in correct text: up to 3,000 words of each dictionary of
  the collection, 91 sentences in 26 languages, and the Universal Declaration of Human Rights
  in 55 languages went through `spx_check_text` before and after (2026-12-26). A new rule is
  measured the same way, and against misspelled words, so that it hides none.
- **Suggestions are asked for with the dictionary's apostrophe and given back with the typed
  one** (`dictionary_form`, `with_apostrophes_of`): asked as typed, Italian "dell’acqa" gave
  "acquarella" and no "dell’acqua".
- **An 8-bit dictionary** is asked in its own bytes through the generated tables (17
  encodings under Hunspell's names). A word it cannot write as typed is given to it as it
  can: without its joiners, and with the plain apostrophe where none of its own words has
  one (`dictionary_form`). Until 2026-12-26 "geht’s", typed with the apostrophe a phone
  puts there, could not be added to a German dictionary in ISO 8859-1. ISCII is refused by
  name: Python has no codec to generate it from.
- **Answers are remembered** per speller (`SPX_CACHE_WORDS`), and forgotten whenever that
  speller's words change.
- **Both files are looked at before Hunspell reads them** (`look_at_file`, `dic_has_count`),
  because its constructor cannot fail: it only ends up knowing no words. A file that is
  missing, too big, not text or has no count line is refused there with a reason, and an
  encoding the shim cannot convert just after.
- **A mistake INSIDE an `.aff` is not seen by the shim.** Hunspell stops reading there, says so
  on stderr only, and skips its last step, without which it finds hardly any ending: words
  that are right are refused. So no such dictionary gets into the catalog: `aff_mistake` in
  `tools/build-dictionary-catalog.py` is Hunspell's reader over again, and refuses one
  (`en-ZA` is taken from an older commit for it, and `hy` is left out). It refuses one of
  hardly any words too (`rw`, 62 verbs, marked 87 words in 100 of an ordinary text).
- **Only `spx_*` is exported**: `src/spellxt.map` for GNU ld, the same pattern for ld64,
  `SPX_API` on Windows. On Linux libstdc++ is linked in and kept private; the Windows DLL
  carries the static CRT.
- **The web archive** is one relocatable object (shim + Hunspell, `-fexceptions`) and a
  generated table of the symbols the binding names, compiled as ONE unit with the shim.
  Built with Emscripten 6.0.12 it is the same bytes in any folder (measured 2026-12-26).

## Gotchas

1. **A type named like an export breaks the web build only.** The export table is compiled
   in one translation unit with the shim, so `struct spx_encoding` beside the function
   `spx_encoding` was an ambiguous name there and nowhere else (2026-12-26). Give tables'
   types a name no export has (`spx_encoding_row`).
2. **`specialFolderPath("support")` is empty on Linux** (seen on the server and desktop
   engines of OXT-Beyond 0.2.7-rc.6 and 0.2.10), as are "cache" and "preferences". The demo
   and the docs keep dictionaries under "documents".
3. **The engine cannot create a file with a name outside ASCII under the C locale.** The
   engine self-test's path check needs `LC_ALL=C.UTF-8` and says so when it is missing.
4. **`textChanged` and `selectionChanged` are not sent for what a script does.** The engine
   tests send them; on the desktop engine real keys and clicks sent them (2026-12-26).
5. **`lineOffset` finds a tag inside another** ("en" is in "en-GB") unless `the
   wholeMatches` is true, and that property is the handler's own.
6. **`the selectedChunk` is the application's; `the selectedChunk of field "x"` is that
   field's**, empty when the selection is elsewhere. The demo uses the second.
7. **What a dictionary says is not a bug here.** `en` is American, lists "WiFi" and not
   "Wi-Fi", and calls "café" wrong. Test rules with the tests' own dictionaries, and a real
   one only for what is true of it.
8. **`tools/build-unicode-tables.py --check` compares byte for byte only under a Python
   whose `unicodedata` is the table's** (Unicode 15.1.0: Python 3.13); under another it prints
   a NOTE and holds the shape and the anchors, which cannot see a range nobody named. The
   native lane runs `--check --exact` under Python 3.13, the one place the bytes are compared
   in CI. Regenerate under that Python, or the table's version, the docs and `check-pins.py`
   move together.
9. **An all-lowercase LCB handler or variable name warns**, and the Extension Builder runs
   `-Werror`.
10. **The server engine exits 0 when a test script does not compile**; read its SUMMARY line.
11. **A native test's files carry its process number, and its output is unbuffered.** Two
    runs that shared a temp folder removed each other's dictionaries (two build folders
    tested at once, 2026-12-26), and under ASan the leak checker ended a failed run before
    stdio was flushed, so the failure's own line never arrived. A new test keeps both.
12. **On x86_64 Android 5.0 and 5.1 `memchr` finds no char past ASCII** (it does not make
    its int an unsigned char, and a char is signed there), so `std::string::find` of a
    typographic apostrophe said there was none, in the shim and in Hunspell. On Android every
    `memchr` of the library goes through the shim's `__wrap_memchr` (CMakeLists.txt says how
    to see it at work on Linux). Found by the lane's first run on the emulator, 2026-12-26.
13. **A click in a list takes the keys from the text field, and an EMPTY one never gets them
    back from a click.** The engine makes the list its active field though the list's
    `traversalOn` is false, and makes a focused field active again only when a click puts the
    caret between its chars (the suite's engine note 5.26). So the demo ends every click in a
    list with `spBackToText` (`mouseUp` and `mouseRelease`). No message sent by a script shows
    it: a real pointer does, or `click at`, on a desktop engine (seen on 0.2.7-rc.6 and
    0.2.10, 2026-12-26). And `textEncode` knows "ISO-8859-1" on Linux alone: a test that needs
    such bytes makes them itself.
14. **`url "file:"` on a Mac ends a line with a CR alone** (the suite's engine note 6.25), and
    Hunspell ends one at a line feed: a `.dic` written so was ONE line to it, opened without a
    word and knew nothing. `look_at_file` refuses such a file with the reason, `spx_add_words`
    takes such a list, and everything here writes with `binfile:`. The server engine ends what
    it prints the same way there, so the native lane makes a CR a line's end; it used to drop
    CRs, and read 225 passing checks as one line.
15. **A test that passes a wrong value on purpose makes one more call after it, in a `try` of
    its own.** The engines of LiveCode Community 9 and OpenXTalk throw a caught conversion
    error once more at the next call into an extension (the suite's engine note 6.26). The
    self-test ended there at 151 of its 227 checks, on a check with nothing wrong in it, until
    `testTypedBoundary` took the second error (2026-12-26).

## Status

Verified natively on x86_64 Linux (the smoke test 14621/0 with the real English dictionary,
and the fuzz test, both clean under ASan/UBSan; the same counts built as 32-bit x86 there),
as the wasm32 archive under node (the same 14621/0), and on OXT-Beyond 0.2.7-rc.6's
headless Linux server engine (`tests/engine-selftest.lc` 227/0 and `tests/engine-demo.lc`
159/0, 2026-12-26, locally built library). The demo was also drawn, typed into and clicked
on that release's desktop engine on a virtual screen that day, and 0.2.10's two engines
gave the same results; 0.2.10's Linux IDE installed a package of local builds there, ran
the demo and uninstalled it. The native lane ran the self-test and the demo on 0.2.7-rc.6's
Windows server engine, on a real Windows, over Visual C++'s build, and on its macOS one, on
Apple silicon (227/0 and 76/0 on each; the self-test there as an Intel program too), and
the native tests on all six desktop platforms and, for the two x86 ABIs, on an Android 5.0
emulator. The desktop and Android libraries are the suite's release run 51964033903's, of
that day, and both tests passed again over them on both releases' Linux engines, the
server's and the app's, on 0.2.10's 32-bit Linux app engine, and on a Windows 11 PC on the
app engines of OXT-Beyond 0.2.9 and LiveCode Community 9.6.3 (64-bit and 32-bit) and of
OpenXTalk Lite 1.15; the lane runs both tests in an app's engine on Linux, Windows and macOS.
The package from the extensions page passed its self-test that day (212/0, the checks that
want no real dictionary) on 0.2.8's server engines for Linux, on x86_64 and ARM, for Windows
and for macOS, on Apple silicon and as an Intel program, and was installed and used in
0.2.10's Linux IDE, with a restart in between.
The web archive was placed by hand, and no web engine has linked it. On every other
platform, it is verified statically; needs an OXT pass. Open work is in the
suite's `docs/WORK-PLAN.md`.
