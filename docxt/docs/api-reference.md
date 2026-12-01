# docxt API reference

Every public handler of `src/docxt.livecodescript` (13), from the doc blocks in the source.
The IDE dictionary reads the same blocks; `tools/build-api-reference.py` writes this file
from them, and its `--check` is a gate. A function returns its answer; a call that fails
returns 0, false or empty and leaves the reason in `docxLastError()`.

## `docxVersion`

`docxVersion()`

Returns the docxt name and version.

Returns: The text "docxt" followed by a space and the version number.

```
put docxVersion() into field "Version"
```

Use `docxVersion` to check that the library is loaded and which version your stack is using.

## `docxLastError`

`docxLastError()`

Returns why the last docxt call that failed did not succeed.

Returns: A sentence, or empty when nothing has failed yet.

```
if not docxSave(tDoc, tPath) then answer docxLastError()
```

No docxt call stops your script with an error. A call that fails returns 0, false or empty, and records the reason, which `docxLastError` returns until the next call fails. Read it straight after the call that failed.

## `docxOpen`

`docxOpen(pPath)`

Opens a Word document or template file and returns a handle to it.

- pPath: The full path of a .docx, .docm, .dotx or .dotm file.

Returns: A document handle, a whole number above 0, or 0 if the file could not be opened, when `docxLastError` says why.

```
put docxOpen(specialFolderPath("documents") & "/Invoice template.docx") into tDoc
if tDoc is 0 then answer docxLastError()
```

The whole file is read into memory, so the file itself is not held open and you can save over it. Close the handle with `docxClose` when you are done with it.

## `docxOpenData`

`docxOpenData(pData)`

Opens a Word document held in a variable and returns a handle to it.

- pData: The bytes of a .docx file, such as URL "binfile:..." gives, or a download.

Returns: A document handle, or 0 if the bytes are not a Word document, when `docxLastError` says why.

```
put docxOpenData(URL ("binfile:" & tPath)) into tDoc
```

Use `docxOpenData` for a template your stack keeps in a custom property or receives over the network, so it never has to be a file.

## `docxClose`

`docxClose(pDocument)`

Closes a document and frees its memory.

- pDocument: A document handle from `docxOpen` or `docxOpenData`.

Returns: true, or false if the handle was not open.

```
get docxClose(tDoc)
```

Closing a handle twice, or a handle of 0, does no harm.

## `docxCloseAll`

`docxCloseAll()`

Closes every open document.

Returns: How many documents were closed.

```
put docxCloseAll() into tClosed
```

Call `docxCloseAll` in your stack's closeStack handler, so no document is left in memory.

## `docxFill`

`docxFill(pDocument, pData)`

Fills a template's tags from an array.

- pDocument: A document handle from `docxOpen` or `docxOpenData`.
- pData: An array whose keys are the tag names: pData["customer"] fills {{customer}}. A section's value is an array of arrays, keyed 1, 2, 3 and so on, one for each time the section repeats.

Returns: true, or false if the template's tags are not well formed, when `docxLastError` names the tag.

```
put "Acme Ltd" into tData["customer"]
put "INV-1042" into tData["number"]
put "Widgets" into tData["items"][1]["description"]
put 4 into tData["items"][1]["qty"]
put "Gaskets" into tData["items"][2]["description"]
put 10 into tData["items"][2]["qty"]
if docxFill(tDoc, tData) then get docxSave(tDoc, tOutPath)
```

Every tag in the document, its headers, footers, footnotes and endnotes is replaced by its value. A value with several lines becomes several lines in the document, in the tag's formatting.

A section, {{#name}} ... {{/name}}, repeats for each element of a list, and inside it a tag looks first in that element and then outside it. Where its two tags sit decides what repeats: in one paragraph, the words between them; in two cells of one table row, the row; in two rows, those rows; in two paragraphs, those paragraphs. A paragraph or row that holds nothing but a section tag is left out of the result. A section whose value is not a list is shown once if the value is not empty or false, and {{^name}} ... {{/name}} is shown only when it is. In a list of plain values, {{.}} is the value itself. A tag such as {{customer.city}} reads pData["customer"]["city"]. {{! words }} is a note for whoever edits the template, and disappears.

Word's own mail merge fields are filled by their names too, and the result no longer asks Word for a data source when it opens.

The template stays in the document: call `docxFill` again with other data to make another document from it. A tag with no value is left empty, and `docxMissingFields` lists those.

## `docxFillAll`

`docxFillAll(pDocument, pRecords)`

Fills a template once for each record and makes one document of them all, a page each.

- pDocument: A document handle from `docxOpen` or `docxOpenData`.
- pRecords: An array of records keyed 1, 2, 3 and so on, each an array like the one `docxFill` takes.

Returns: true, or false if there are no records or the template's tags are not well formed, when `docxLastError` says why.

```
put "Grace" into tRecords[1]["name"]
put "Hedy" into tRecords[2]["name"]
put "Rosalind" into tRecords[3]["name"]
if docxFillAll(tDoc, tRecords) then get docxSave(tDoc, tLettersPath)
```

Use `docxFillAll` for a mail merge you will print: letters, labels on a page of their own, certificates. Each record fills the body of the template and starts on a new page. The headers and footers are filled from the first record.

To make a separate file for each record instead, call `docxFill` and `docxSave` once for each record.

## `docxFields`

`docxFields(pDocument)`

Lists the tags a template has.

- pDocument: A document handle from `docxOpen` or `docxOpenData`.

Returns: The tags, one per line, each once, in the order they first appear in the document and then its headers and footers: a value's name as it is, a section's with # or ^ before it. Empty if the document has no tags or could not be read, when `docxLastError` says why.

```
put docxFields(tDoc) into field "Tags"
```

Use `docxFields` to check a template before you fill it, or to build a form with a field for each value. Word's mail merge fields are listed by their names.

## `docxMissingFields`

`docxMissingFields(pDocument)`

Lists the tags the last fill of a document found no value for.

- pDocument: A document handle from `docxOpen` or `docxOpenData`.

Returns: The names, one per line, each once, or empty if every tag had a value.

```
get docxFill(tDoc, tData)
if docxMissingFields(tDoc) is not empty then answer "No value for:" && docxMissingFields(tDoc)
```

A tag with no value is left empty in the document. A section with no value is left out, and an inverted section {{^name}} with no value is shown; neither of those is listed here unless it is a {{#name}}.

Each document keeps its own list, so filling another document leaves it as it was. After `docxFillAll` it holds the tags any record lacked.

## `docxText`

`docxText(pDocument)`

Returns the words of a document's body as plain text.

- pDocument: A document handle from `docxOpen` or `docxOpenData`.

Returns: The text, one line for each paragraph and one for each table row, with a tab between the row's cells. Empty if the document could not be read, when `docxLastError` says why.

```
put docxText(tDoc) into field "Preview"
```

After `docxFill` or `docxFillAll` it reads the filled document, and before them the template. Headers, footers and notes are left out.

## `docxSave`

`docxSave(pDocument, pPath)`

Saves a document as a .docx file.

- pDocument: A document handle from `docxOpen` or `docxOpenData`.
- pPath: The full path of the file to write. A file already there is replaced.

Returns: true, or false if the file could not be written, when `docxLastError` says why.

```
put specialFolderPath("documents") & "/Invoice 1042.docx" into tPath
if not docxSave(tDoc, tPath) then answer docxLastError()
```

Saves the filled document, or the template as it came if it has not been filled. Give the file a name ending in .docx (or .docm if the template had macros), even when the template was a .dotx: a filled template is saved as a document.

## `docxSaveData`

`docxSaveData(pDocument)`

Returns a document as the bytes of a .docx file.

- pDocument: A document handle from `docxOpen` or `docxOpenData`.

Returns: The bytes, or empty if the handle is not open, when `docxLastError` says why.

```
put docxSaveData(tDoc) into tBytes
put tBytes into URL ("binfile:" & tPath)
```

Use `docxSaveData` to send a document over the network, attach it to an email or keep it in a database without writing a file.
