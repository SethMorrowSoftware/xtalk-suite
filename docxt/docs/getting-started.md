# Getting started with docxt

docxt fills Word templates from your stack. This page takes you from a template to a
finished document, then through tables, sections and a mail merge.

## 1. Load the library

docxt is one script library, `src/docxt.livecodescript`, a stack named `docxt`.

- **From the extensions site** (<https://sethmorrowsoftware.github.io/xtalk-suite/>), take
  `docxt.lce` and choose **Tools > Extension Manager > +** in OpenXTalk, HyperXTalk, OXT-Beyond
  or LiveCode Community 9.
- **By hand**, put the file beside your stack and load it before the first call:

  ```livecodescript
  on preOpenStack
     local tPath
     set the itemDelimiter to "/"
     put item 1 to -2 of the effective filename of this stack into tPath
     start using stack (tPath & "/docxt.livecodescript")
  end preOpenStack
  ```

  For a standalone, add the file in the Standalone Application Settings (Stacks), and
  `start using stack "docxt"` as it opens.

Check it is loaded: `put docxVersion()` in the message box answers `docxt 0.1.0`.

## 2. Make a template

Open Word (or LibreOffice Writer, or Google Docs and download it as `.docx`) and write the
document as it should look, with a tag wherever a value goes:

```
Invoice {{number}}                         Date: {{date}}

Bill to:
{{customer.name}}
{{address}}
```

A tag is a name between two pairs of braces. The name is yours to choose, spaces inside it
included; spaces just inside the braces are ignored, so `{{ date }}` is `{{date}}`. Single
braces are left alone, so `{this}` stays as it is. Format each tag as the value should look:
a bold `{{number}}` fills in bold. Save it as `.docx` (or as a Word template, `.dotx`).

You do not need to type a tag in one go. Word cuts text into pieces wherever a spelling mark
or a formatting change falls, so a tag you corrected half way through is several pieces
inside the file; docxt puts them back together before it looks.

## 3. Fill it

```livecodescript
local tDoc, tData
put docxOpen("/Users/me/Documents/Invoice template.docx") into tDoc
if tDoc is 0 then
   answer docxLastError()
   exit to top
end if
put "INV-1042" into tData["number"]
put the short date into tData["date"]
put "Acme Ltd" into tData["customer"]["name"]
put "1 High Street" & return & "Springfield" into tData["address"]
if not docxFill(tDoc, tData) then answer docxLastError()
if not docxSave(tDoc, "/Users/me/Documents/INV-1042.docx") then answer docxLastError()
get docxClose(tDoc)
```

- `{{customer.name}}` reads `tData["customer"]["name"]`: a dot goes one level into the array.
- A value with several lines (`return` between them) becomes several lines, in the tag's
  formatting. A tab in a value is a tab in the document.
- Text is text: `<`, `&` and quotes in a value come out as written, never as Word code.
- A tag with no value is left empty. `docxMissingFields(tDoc)` lists the names that had
  none, so a stack can warn before it saves.
- The template stays in the document. Call `docxFill` again with other data, and save
  again, to make the next document from the same handle.

## 4. A row for each line of a table

Put `{{#items}}` in the first cell of a table row and `{{/items}}` in its last cell, with the
line's tags in between:

| Description | Qty | Price |
|---|---|---|
| `{{#items}}{{description}}` | `{{qty}}` | `{{price}}{{/items}}` |

and give `items` a list: an array keyed 1, 2, 3 and so on, each element an array of the
row's values.

```livecodescript
put "Widgets" into tData["items"][1]["description"]
put 4 into tData["items"][1]["qty"]
put "10.00" into tData["items"][1]["price"]
put "Gaskets" into tData["items"][2]["description"]
put 10 into tData["items"][2]["qty"]
put "6.00" into tData["items"][2]["price"]
```

The row repeats once per element, and an empty list leaves no row at all. Inside a section a
tag looks first in that element and then outside it, so `{{currency}}` in the row can still
read `tData["currency"]`.

Where the two section tags sit decides what repeats:

- both in **one paragraph**: the words between them;
- in **two cells of one row**: the row;
- in **two different rows**: those rows, as a block;
- in **two paragraphs**: those paragraphs.

A paragraph or a row that holds nothing but a section tag is left out of the result, so you
can give `{{#items}}` and `{{/items}}` lines of their own and they leave no gap.

In a list of plain values (`tData["tags"][1]` is `"red"`), `{{.}}` is the value itself:
`{{#tags}}{{.}}; {{/tags}}` writes `red; green; `.

## 5. Show or hide a part

A section over a value that is not a list shows its contents once when the value is not
empty and not `false`, and not at all otherwise. Its inverted twin, `{{^name}}`, shows only
when the value is empty, `false` or an empty list:

```
{{#paid}}Paid on {{paid.date}} with thanks.{{/paid}}
{{^paid}}Please pay within {{terms}} days.{{/paid}}
```

`{{! anything }}` is a note for whoever edits the template, and disappears.

## 6. A mail merge

`docxFillAll` fills the template once per record and puts the results in one document, a
page each:

```livecodescript
local tRecords
repeat with i = 1 to the number of lines of field "Customers"
   put item 1 of line i of field "Customers" into tRecords[i]["name"]
   put item 2 of line i of field "Customers" into tRecords[i]["city"]
end repeat
if docxFillAll(tDoc, tRecords) then get docxSave(tDoc, tOutPath)
```

Pictures come along in each letter, with the ids Word needs kept unique. A bookmark marks
one place in a document, so it stays in the first letter only, and so do comments. A hundred
letters take about a sixth of a second (OXT-Beyond on Linux, 2026-11-30).

## 7. Word's own merge fields

A document made with Word's Mailings tab (Insert Merge Field) works as it is: each field
is filled by its name, as if it were a tag, and the result is an ordinary document that no
longer asks for a data source when Word opens it. `docxFields` lists the field names.

## 8. Build a form from a template

`docxFields(tDoc)` lists a template's tags, each once, in the order they appear, headers and
footers last. A section is listed as `#name`, an inverted one as `^name`, so a stack can
make a field for each plain tag and a list for each section, and the template decides the
form.

## 9. Read a document

`docxText(tDoc)` answers the words of the document, a paragraph a line, table cells
separated by tabs. It reads any `.docx`, not only templates, so it can index or search a
folder of documents.

## 10. In memory, and on the web

`docxOpenData(tBytes)` opens a document held in a variable (from `URL "binfile:..."`, a
database or a download), and `docxSaveData(tDoc)` answers the bytes of the result, to
attach to an email, upload or store, with no file written.

## Troubleshooting

- **"this is an old .doc file or a document with a password"**: save it from Word as a
  `.docx`, without a password.
- **"{{#items}} is never closed", "{{/items}} closes a section that was never opened"** or
  **"sections must close in the order they open"**: a section tag is missing its other
  half, or two sections cross (`{{#a}}...{{#b}}...{{/a}}...{{/b}}`). The message names the
  tag, and nothing is filled until the template is mended.
- **A tag shows in the result as written**: check the braces, two each side with nothing
  between the two (`{ {name}}` is text). `docxFields` lists what docxt reads as tags.
- **Word says the file has unreadable content**: please report it with the template;
  docxt's own tests check every result against what Word needs, and a template that
  breaks that is a bug.

[api-reference.md](api-reference.md) describes every handler.
