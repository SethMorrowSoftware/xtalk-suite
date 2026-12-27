# CLAUDE.md

Guidance for Claude Code in the docxt member of the xtalk-suite monorepo (`docxt/`). Where
anything disagrees, the code and this file win.

## What this is

**docxt** fills Word `.docx` templates from LiveCode Script: `src/docxt.livecodescript`, a
script-only stack named `docxt`, public handlers `docx*`, private ones `dx*`. It is pure
script with no native library, no `src/code/` and nothing built or committed per platform:
a `.docx` is a zip of XML, read and written with the engine's own `compress`, `decompress`,
`textEncode`/`textDecode` and chunk expressions. So it runs wherever an xTalk engine runs.

The library's header comment says why it is shaped as it is (run normalising, scope from
where the section tags sit, a walk by "<" chunks with no XML tree, the repairs that keep a
result openable in Word). Read it before changing the library.

## The rules

1. **Nothing throws to the caller.** Internally a failure is `throw "DX:" & a sentence`;
   every public handler catches, records the sentence for `docxLastError()` (`dxFailed`
   cuts the "DX:" off, and words an engine error as "an unexpected error in docxt:" and its
   first line) and returns 0, false or empty. The reason stays until the next call fails.
2. **A result must open in Word.** A table with no row, a cell with no paragraph, a repeated
   `wp:docPr` id or bookmark id, a `.dotx` content type on a filled document, a `w:mailMerge`
   left in the settings: each makes Word say "unreadable content" or ask for a data source,
   and each is checked by `tools/verify-output.py` and broken on purpose by
   `tools/test-verify-output.py`.
3. **What a fill does not write goes out as it came in.** An entry docxt does not change is
   copied as its compressed bytes with its own CRC, never re-deflated; the verifier holds
   every such part byte for byte to the template's.
4. **The XML is walked, never parsed into a tree**, one pass per question, as the text
   between one "<" and the next (`repeat for each item` with the itemDelimiter "<", the one
   linear way to walk a long string in script). A place is a character position fixed before
   anything moves, and edits are made from the last to the first.
5. **Done means:** `bash tools/run-gates.sh` passes, and so does
   `python3 tools/run-engine-selftest.py --oxt-bin <OXT bin> --libreoffice`. New behaviour
   gets a case in a template (`tools/build-test-docx.py`, never Word), a check in
   `tests/engine-selftest.livecodescript`, and the words it should leave in `EXPECT` of
   `tools/verify-output.py`; a new verifier check gets a break in
   `tools/test-verify-output.py` that it must refuse. A fix gets the case that would have
   caught it.

## Gotchas (each cost a run on the engine, 2026-11-30)

1. **A one-line `if ... then stmt` followed by `else if` binds the else to the inner if.**
   Write every if with an else as a block.
2. **`word 1 of char a to b of x` does not compile** (chunks go from small to large:
   `char a to b of word 1 of x` is the legal order). Put the slice in a variable first.
3. **The itemDelimiter is the handler's.** A walk sets it to "<"; every later `item` in the
   same handler, `dxOneOf`'s comma lists included, then splits on "<". Set it back to comma
   straight after each walk.
4. **Names are case-blind**, so `pI` is the constant `pi`, `tO` is `to` and `tHere` is
   `there`: each fails to compile or, worse, compiles as the keyword. The suite's checker
   catches the k/p/s/t shadows it knows; choose names that are not words.
5. **An undeclared variable evaluates to its own name**, not empty (the suite's engine note
   2.1).
6. **A compile error in a stack started with `-ui` makes the engine wait forever** with no
   output, so every engine run has a timeout. To find the line, load the library from a
   second stack (`start using` reports the compile error in `the result`).
7. **`item 1 to -3 of the effective filename of me` did not compile** in the self-test: put
   the filename in a variable, then take its items.
8. **`decompress()` does not check the CRC**, and `compress()` writes a gzip header with no
   flags (both OBSERVED on OXT-Beyond's Linux engine). `dxDeflate` still skips the optional
   gzip fields rather than assume them absent.
9. **LibreOffice refuses a stored entry followed by a data descriptor.** docxt never writes
   one (the sizes go in the local header), and only the merge-field template is written with
   descriptors, all deflated, to prove docxt reads them.
10. **Character 1 is the blank a removed tag leaves** while a plan is rendered; none may
    reach a file (the verifier refuses one), and XML cannot hold it anyway.

## Status

Run on OXT-Beyond 0.2.7-rc.6's engine on Linux x86_64 (2026-11-30): the self-test, the
verifier and its breaks, and LibreOffice reading every result; and by the engine lane on
OXT-Beyond's Windows and macOS standalone engines (2026-12-01, 59 checks each, none failed).
0.1.1 (2026-12-01) fixed a tag cut between its opening braces and the missing-tags list of
two open documents (71 checks on Linux). OXT-Beyond 0.2.10's IDE on Windows, macOS and Linux
(x86_64 and ARM) installed the published package and had one answer from it on 2026-12-27 (the
suite's run 52034978284). No template has been filled in an IDE, and no copy of Microsoft Word has
opened its documents: verified statically; needs an OXT pass. Open work is in the suite's
`docs/WORK-PLAN.md`.
