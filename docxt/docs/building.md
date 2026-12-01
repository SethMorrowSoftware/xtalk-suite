# Building and testing docxt

There is nothing to build: docxt is one script file, `src/docxt.livecodescript`. What there
is, is a way to know it works.

## The tests, in the order they trust each other

1. **The templates** in `tests/fixtures/` are written by `tools/build-test-docx.py`, never by
   Word, so every part of every template is known: an invoice with tags cut across runs, a
   table row per item and a header and footer; a document of Word's own merge fields, simple
   and complex, one inside an IF field, every entry with a zip data descriptor; a `.dotx`
   letter with a picture, a bookmark, sections over paragraphs, rows, an emptied table and an
   emptied cell; and two broken ones. `--check` (a gate) regenerates them in memory and
   compares.
2. **The engine self-test**, `tests/engine-selftest.livecodescript`, loads the library into
   a real engine, fills each template, checks what docxt says about the result
   (`docxText`, `docxFields`, `docxMissingFields`, the refusals) and saves every result into
   the folder `DOCXT_OUT` names. It ends with `SUMMARY <passed> <failed>`.
3. **`tools/verify-output.py`** reads those files with Python's `zipfile` and XML parser,
   which share no code with docxt: every CRC checks, every part parses, no tag is left, every
   table has a row and every cell a paragraph, picture and bookmark ids are unique, a filled
   `.dotx` says it is a document, each body reads as expected (by this file's own rules), and
   every part a fill does not write is byte for byte the template's.
4. **`tools/test-verify-output.py`** breaks a copy of those documents fifteen ways, one at a
   time, and requires the verifier to refuse each by name. The unbroken documents must pass
   first, so a verifier that refuses everything fails too.
5. **LibreOffice** converts every document to text, and the lines must be the ones the
   verifier expects: a second program that reads `.docx`, written by other people.

`tools/run-engine-selftest.py` runs 2 to 5 as one command:

```sh
python3 tools/run-engine-selftest.py --oxt-bin <folder with OXT-Beyond's engine> --libreoffice
```

It finds the standalone engine beside `lc-compile` (or `--engine <path>`), runs the self-test
with `-ui` and no display, and fails on a non-zero exit, a missing `SUMMARY`, any failed check
or fewer checks than `--min-passed` (50): an engine that printed nothing is not a pass. A
compile error in the library makes the engine wait rather than exit, so the run has a
timeout (`--timeout`, 300 s). Leave out `--libreoffice` where `soffice` is not installed.

The suite's `native-docxt.yml` runs it on OXT-Beyond's Linux, Windows and macOS engines, with
LibreOffice on Linux.

## In an IDE

Paste `tests/engine-selftest.livecodescript` into a new stack's script, save the stack into
`tests/`, close it and open it again: the run starts as it opens and puts its PASS and FAIL
lines in the message box. It writes into `DOCXT_OUT`, or a folder `docxt-selftest` in the
temporary folder.

## The gates

`bash tools/run-gates.sh` runs the compiler-free gates: the suite's LiveCodeScript static
checker (`tools/check-livecodescript.py`, a byte-identical copy), the templates' `--check`
and the API reference's `--check` (`tools/build-api-reference.py` writes
`docs/api-reference.md` from the library's doc blocks). The suite runs it on every pull
request that touches docxt.
