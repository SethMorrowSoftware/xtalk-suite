# docxt

**Word documents filled in from your stack, for OpenXTalk / the xTalk family (and LiveCode 9).**

docxt turns a Word template into finished documents: invoices, quotes, contracts, letters,
certificates, reports. Someone designs the template in Word, with tags in double braces where
the words should go, and a script fills it from an array and saves a new `.docx`. Every font,
table, picture, header and footer of the template is kept, because docxt changes only the
words. It also reads the mail merge fields Word itself puts in a document (Mailings, Insert
Merge Field), so a template made for Word's own mail merge works too.

It is pure LiveCode Script, one file with no native library: a `.docx` is a zip of XML, and
docxt reads and writes it with the engine's own `compress`, `decompress` and text handling.
There is nothing to build, sign or install per platform.

```
(no native code)
   |- script library  src/docxt.livecodescript   (stack "docxt"; public docx*)
```

## What it can do

- **Fill a template.** `{{customer}}` takes the value of `tData["customer"]`, in the tag's
  own font. `{{customer.city}}` reads `tData["customer"]["city"]`. A value of several lines
  becomes several lines. A tag Word cut into pieces as it was typed (it does, wherever a
  spelling mark or a formatting change falls) is found whole.
- **Repeat a section.** `{{#items}} ... {{/items}}` repeats for each element of a list:
  put the two tags in the first and last cells of a table row, and the row repeats once per
  invoice line; put them in two paragraphs, and the paragraphs repeat. `{{^items}} ...
  {{/items}}` shows only when the list is empty, or the value is empty or false, so one
  template says "Paid with thanks" or "Please pay within 30 days".
- **Mail merge.** `docxFillAll` makes one document of many records, a page each, ready to
  print: a hundred letters merge in under a fifth of a second on the test machine.
- **Word's own merge fields** are filled by their names, and the result no longer asks Word
  for a data source when it opens.
- **Read a document.** `docxFields` lists a template's tags (so a stack can build its form
  from the template), `docxMissingFields` the ones a fill had no value for, and `docxText`
  the words of a document, a paragraph a line.
- **Templates of every kind Word saves:** `.docx`, `.docm`, `.dotx` and `.dotm` (a filled
  template is saved as a document), from a file or from bytes in a variable.
- **The family's rule:** nothing stops your script with an error. A call that fails returns
  0, false or empty, and `docxLastError()` says why.

What it does not do: write a document from nothing (start from a template made in Word or
LibreOffice), put a picture where a tag was, read an old `.doc` or a document with a
password, or turn a document into a PDF (pdfxt makes PDFs).

## Quick taste

```livecodescript
-- with the docxt library in use (start using stack "docxt")
on mouseUp
   local tDoc, tData
   put docxOpen(specialFolderPath("documents") & "/Invoice template.docx") into tDoc
   if tDoc is 0 then
      answer docxLastError()
      exit mouseUp
   end if
   put "INV-1042" into tData["number"]
   put "Acme Ltd" into tData["customer"]
   put "Widgets" into tData["items"][1]["description"]
   put 4 into tData["items"][1]["qty"]
   if docxFill(tDoc, tData) and docxSave(tDoc, specialFolderPath("documents") & "/INV-1042.docx") then
      launch document specialFolderPath("documents") & "/INV-1042.docx"
   else
      answer docxLastError()
   end if
   get docxClose(tDoc)
end mouseUp
```

[docs/getting-started.md](docs/getting-started.md) carries on from there.

## Status

Joined the suite on 2026-11-30. What has run, and where:

- **On an engine**, OXT-Beyond 0.2.7-rc.6's standalone engine on Linux (x86_64), with
  `-ui`: `tests/engine-selftest.livecodescript` fills six templates made to be hard (tags
  cut across runs, rows and paragraphs that repeat, a section inside a table, a merge of a
  letter that holds a picture and a bookmark, Word's merge fields, a `.dotx`, a hundred-letter
  merge, broken templates that must be refused) and checks what docxt says about each.
- **With no engine:** `tools/verify-output.py` opens every document that run wrote with
  Python's zip and XML readers, which share no code with docxt, and holds each to what Word
  needs to open it; `tools/test-verify-output.py` breaks a copy fifteen ways and requires
  the verifier to refuse each, so the verifier is known to be able to fail. LibreOffice then
  reads every document and must see the expected words, line for line.
- **On Windows and macOS engines**, 2026-12-01: the suite's engine lane ran 0.1.0's self-test
  on OXT-Beyond's standalone engines for 64-bit Windows and for macOS (pull request 238's CI):
  59 checks on each, none failed, and every document it wrote passed the verifier.
- **0.1.1 (2026-12-01)** fixes two faults a review of 0.1.0 found, each with checks that
  0.1.0 fails (68 passed, 3 failed) and 0.1.1 passes (71, none failed, LibreOffice reading
  every document): a tag Word cut between its two opening braces was left unread when no run
  in the whole document held a "{{" (`tests/fixtures/splitbraces.docx`); and with two
  documents open, `docxMissingFields` answered for whichever was filled last. Each document
  now keeps its own list.
- **As people install it**, on 2026-12-27: OXT-Beyond 0.2.10's IDE on Windows, macOS and
  Linux (x86_64 and ARM) installed the package from the suite's extensions site
  (`v2026.12.26.7`), and it loaded, answered one call and was there again after a restart (the
  suite's run 52034978284, repeated after every release).
- **Not yet:** no template has been filled in an IDE, and no copy of Microsoft Word has opened
  its documents: there it is verified statically; needs an OXT pass.

## Building and testing

There is nothing to build. To test:

```sh
python3 tools/run-engine-selftest.py --oxt-bin <OXT-Beyond binaries folder> --libreoffice
bash tools/run-gates.sh
```

[docs/building.md](docs/building.md) has the details.

## Documentation

- [docs/getting-started.md](docs/getting-started.md) - install, make a template, fill it,
  tables, sections, mail merge, troubleshooting.
- [docs/api-reference.md](docs/api-reference.md) - every `docx*` handler, generated from
  the library's doc blocks.
- [docs/building.md](docs/building.md) - the tests and the gates.
- [CLAUDE.md](CLAUDE.md) - rules and gotchas for anyone changing this member.

## License

MIT (see [LICENSE](LICENSE)). docxt contains no third-party code.

<!-- ==== SUITE RELATIONSHIP BEGIN (generated by tools/sync-member-readmes.py in the xTalk suite from tools/member-registry.py and the carried-copy registries; do not edit inside the markers) ==== -->

## Relationship to the xTalk suite

docxt is developed in the **xTalk suite** monorepo at https://github.com/SethMorrowSoftware/xtalk-suite, as its
`docxt/` member, and PUBLISHED from there into this repository,
https://github.com/SethMorrowSoftware/docxt: once a change lands on the suite's `main` and
the suite's gates pass, the suite's `tools/publish-members.py` replays it
here as a commit carrying a `Suite-Commit:` trailer that names the suite
commit it came from. The suite is the source of truth; this repository is
its published copy, one commit for each change to `docxt/` that landed on
the suite's `main`.

**Contributing.** Please open issues and pull requests at the suite. A pull
request opened here is not lost - the suite brings it home with
`python3 tools/publish-members.py port docxt --ref pull/<n>/head`, keeping its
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
