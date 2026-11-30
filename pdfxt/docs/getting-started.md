# Getting started with pdfxt

pdfxt opens PDF files and gives a stack three things from them: pictures of their pages, their
text, and the ways to move around in them. This page is the handful of facts every call rests
on; [api-reference.md](api-reference.md) lists every handler. The demo stack,
`examples/pdfxt-demo.livecodescript`, is all of it in one window: paste it into a stack's script
and reopen the stack. It opens playing a short tour of what the library does, and any click
hands you the viewer.

## How things are counted

- **A document is a number.** `pdfOpen` returns a handle; 0 means it did not open. Keep the
  handle, pass it to every other call, and give it to `pdfClose` when you are done. A handle
  that was closed, or never existed, is safe to pass anywhere: getters return 0 or empty and
  actions do nothing.
- **A page is its number, and the first page is 1.** So is a character of a page.
- **Lengths are points.** A point is 1/72 inch: US Letter is 612 by 792. `pdfPageSize` returns
  "width,height" as the page is shown, so a page the file says to turn sideways comes back
  already turned.
- **Positions are measured from the top left of the page**, x to the right and y down, like a
  card. (PDF itself measures from the bottom left; pdfxt turns every rectangle and point over
  for you, rotation included.) To put a rectangle on your image, multiply by pixels per point.
- **A rectangle is "left,top,right,bottom".**

## Nothing throws; ask why

A call that cannot do what it was asked returns 0 or empty and does nothing. `pdfLastError()`
then says why in a short sentence: not a PDF, a password is needed, no such page, a drawing
that is too large, PDFium missing. The one exception is a pdfxt library on disk from a
different release than the binding, which throws on the first call.

```livecodescript
put pdfOpen(tPath, empty) into tDoc
if tDoc is 0 then
   if pdfLastError() contains "password" then
      ask password "This PDF is protected. Its password:"
      if it is not empty then put pdfOpen(tPath, it) into tDoc
   end if
end if
if tDoc is 0 then answer pdfLastError()
```

## Drawing a page

The short way: a BMP picture, which an image takes as its text and sizes itself to.

```livecodescript
on showPage pPage
   local tScale, tW, tH
   put 1.5 into tScale                                         -- pixels per point
   put round(pdfPageWidth(sDoc, pPage) * tScale) into tW
   put round(pdfPageHeight(sDoc, pPage) * tScale) into tH
   set the text of image "page" to pdfRenderPageBMP(sDoc, pPage, tW, tH, 0)
end showPage
```

The other way hands back raw pixels in the engine's `imageData` order, for an image you have
already sized, which is what you want when you draw often:

```livecodescript
set the width of image "page" to tW
set the height of image "page" to tH
set the imageData of image "page" to pdfRenderPage(sDoc, pPage, tW, tH, 0)
```

The page is stretched to exactly the width and height you give, so keep its proportions. For a
viewer zoomed far in, `pdfRenderPageRegion` draws only the window you can see: you say how
large the whole page would be at that zoom and which part of it you want.

The last argument is a sum of flags: 0 for a plain drawing, 1 to draw annotations and form
fields too, 8 for gray, 2048 as for print.

## Text, search and highlighting

```livecodescript
put pdfPageText(sDoc, 3) into field "text"

-- every place "invoice" appears on page 3: lines of "start,count"
repeat for each line tHit in pdfPageSearch(sDoc, 3, "invoice", 0)
   -- the rectangles that cover it, one per line, in points from the top left
   repeat for each line tRect in pdfPageTextRects(sDoc, 3, item 1 of tHit, item 2 of tHit)
      -- item 1 * tScale, item 2 * tScale, ... is where to draw the highlight on image "page"
   end repeat
end repeat
```

`pdfPageCharAt` answers "which character is under this point", and `pdfPageTextInRect` "what
text is inside this rectangle": the two halves of selecting text with the mouse. Search flags:
1 matches case, 2 whole words only.

A page that is a scan has no text: `pdfPageCharCount` is 0. pdfxt does no OCR.

## Finding your way

`pdfOutline` returns the bookmarks, one line each: level, tab, page, tab, title.
`pdfPageLinks` returns a page's links: rectangle, tab, page, tab, web address. A link inside
the document has a page; a web link has an address. **An address comes from the file, written
by whoever made it: show it before you open it.**

`pdfPageLabel` is the name a page goes by ("iv", "A-3"); show it to people, and keep passing
the page number to pdfxt.

## Making a PDF

Since 0.2.0 pdfxt writes PDFs too. The same rules hold: pages count from 1, and every
position is in points (1/72 inch) from the top left of the page as it is shown. US Letter is
612 by 792 points and A4 595 by 842.

### An invoice

```livecodescript
-- pLines: one line an item, "description<tab>quantity<tab>price"
on makeInvoice pPath, pNumber, pCustomer, pLines
   local tDoc, tFont, tBold, tY, tTotal, tRow, tHeight, tPrice
   put pdfNew() into tDoc
   get pdfPageAdd(tDoc, 0, 612, 792)
   put pdfFontStandard(tDoc, "Helvetica") into tFont
   put pdfFontStandard(tDoc, "Helvetica-Bold") into tBold

   -- a logo kept in an image of the stack, with its transparency
   get pdfAddImage(tDoc, 1, the imageData of image "logo" & the alphaData of image "logo", \
         the width of image "logo", the height of image "logo", 450, 40, 540, 90)
   get pdfAddText(tDoc, 1, tBold, 22, 72, 80, "Invoice" && pNumber, empty, 0)
   get pdfAddTextBox(tDoc, 1, tFont, 10, 72, 100, 250, 0, pCustomer, "90,90,90", 0, 0)

   -- the table: a header band, then one row an item, each as tall as its description
   get pdfAddRect(tDoc, 1, 72, 180, 540, 198, "0,90,160", empty, 0)
   get pdfAddText(tDoc, 1, tBold, 10, 78, 193, "Description", "255,255,255", 0)
   get pdfAddText(tDoc, 1, tBold, 10, 470, 193, "Amount", "255,255,255", 0)
   put 210 into tY
   set the itemDelimiter to tab
   repeat for each line tRow in pLines
      put max(14, pdfTextBoxHeight(tDoc, tFont, 10, 360, item 1 of tRow, 0)) into tHeight
      get pdfAddTextBox(tDoc, 1, tFont, 10, 78, tY, 360, 0, item 1 of tRow, empty, 0, 0)
      put format("%.2f", item 2 of tRow * item 3 of tRow) into tPrice
      -- right-aligned at 534
      get pdfAddText(tDoc, 1, tFont, 10, 534 - pdfTextWidth(tDoc, tFont, 10, tPrice), tY + 8, tPrice, empty, 0)
      add item 2 of tRow * item 3 of tRow to tTotal
      add tHeight + 6 to tY
      get pdfAddLine(tDoc, 1, 72, tY - 3, 540, tY - 3, "200,200,200", 0.5)
   end repeat
   put "Total" && format("%.2f", tTotal) into tPrice
   get pdfAddText(tDoc, 1, tBold, 12, 534 - pdfTextWidth(tDoc, tBold, 12, tPrice), tY + 16, tPrice, empty, 0)

   if not pdfSave(tDoc, pPath, 0) then answer pdfLastError()
   pdfClose tDoc
end makeInvoice
```

Text is placed by its **baseline**, the line the letters sit on. To place a line by its top,
add the font's ascent: `item 1 of pdfFontMetrics(tDoc, tFont, 10)`. `pdfAddTextBox` places
its first line that way itself, and hands back the text that did not fit, so a long letter
runs on to as many pages as it needs:

```livecodescript
put pdfAddTextBox(tDoc, tPage, tFont, 11, 72, 72, 468, 648, tLetter, empty, 0, 0) into tRest
repeat while tRest is not empty
   put pdfPageAdd(tDoc, 0, 612, 792) into tPage
   put pdfAddTextBox(tDoc, tPage, tFont, 11, 72, 72, 468, 648, tRest, empty, 0, 0) into tRest
end repeat
```

The 14 standard fonts (`Helvetica`, `Times-Roman`, `Courier`, their bold and italic faces,
`Symbol` and `ZapfDingbats`) cost nothing and cover Western European letters. For anything
else load a TrueType font with `pdfFontLoad`: it is stored in the PDF, so a customer's name
in Greek, Polish or Japanese shows the same on every computer.

### Filling in a form

A tax form, an application, a delivery note: many PDFs come with fields to fill in.

```livecodescript
put pdfOpen(tFormPath, empty) into tDoc
set the itemDelimiter to tab
repeat for each line tField in pdfFormFields(tDoc)
   -- name, type, value, page, rectangle, on-value
   put item 1 of tField && "is a" && item 2 of tField & return after tReport
end repeat
get pdfFormSet(tDoc, "customer", "Acme Ltd")
get pdfFormSet(tDoc, "paid", true)              -- a check box
get pdfFormSet(tDoc, "ship", "air")             -- a radio group: the on-value of a button
get pdfFormSet(tDoc, "terms", "Net 60")         -- a combo box: one of pdfFormFieldOptions
repeat with tPage = 1 to pdfPageCount(tDoc)
   get pdfPageFlatten(tDoc, tPage)              -- so nobody can change it afterwards
end repeat
get pdfSave(tDoc, tFilledPath, 0)
pdfClose tDoc
```

A value is set the way a person typing would set it, so the field looks right in every PDF
reader. A field's own scripts (some forms calculate totals) do not run: pdfxt runs no
JavaScript.

### Merging, splitting and stamping

```livecodescript
-- one file of every statement of the month
put pdfNew() into tAll
repeat for each line tPath in tStatements
   put pdfOpen(tPath, empty) into tPart
   get pdfPageImport(tAll, tPart, empty, 0)
   pdfClose tPart
end repeat
-- a page number and a stamp on every page
put pdfFontStandard(tAll, "Helvetica") into tFont
repeat with tPage = 1 to pdfPageCount(tAll)
   get pdfAddText(tAll, tPage, tFont, 9, 290, pdfPageHeight(tAll, tPage) - 20, tPage & "/" & pdfPageCount(tAll), empty, 0)
   get pdfAddText(tAll, tPage, tFont, 60, 150, 450, "COPY", "200,0,0,64", 35)
end repeat
get pdfSave(tAll, tMergedPath, 0)
```

`pdfPageImport(tNew, tDoc, "3-5", 0)` into a new document splits pages out. Save under a new
name rather than over the file a document was opened from: Windows will not replace a file
that is still open, and pdfxt says so instead.

### Attachments

```livecodescript
get pdfAttachmentAdd(tDoc, "invoice.xml", textEncode(tXml, "UTF-8"))
put pdfAttachments(tDoc) into tNames                -- one name a line
put pdfAttachmentData(tDoc, 1) into tBytes          -- the first one's bytes
```

## Limits every call is held to

| What | Limit |
|---|---|
| documents open at once | 4095 |
| a file | 2 GB |
| one side of a drawing | 16384 pixels |
| a whole drawing | 40 million pixels (160 MB of imageData) |
| the zoomed page of `pdfRenderPageRegion` | 1000000 pixels a side |
| one text result | 64 MB |
| the outline | 100000 entries, 64 levels deep |
| a new page | 1 to 14400 points a side (200 inches) |
| fonts | 256 a document; a font file up to 32 MB |
| a size of text | 0.1 to 10000 points |
| a line's width | 0 to 1000 points |
| text to place in one call | 1 MB |
| an attachment's name | 1024 bytes |

Past a limit the call is refused with a reason; nothing is cut short silently except the
outline, which stops at its limits.

## What a PDF may ask, and what pdfxt does

`pdfPermissions` reports what a protected document allows (printing, copying, changing). They
are the document's wishes: pdfxt does not enforce them. It runs no JavaScript from a PDF, opens
no network connection, and never writes to a file unless your script calls `pdfSave`.

## Shipping a stack

The standalone builder copies the extension's two libraries, `pdfxt` and `pdfium`, into the
app. PDFium needs macOS 13, Android 6.0 or glibc 2.16; on an older system `pdfLoad(empty)`
returns false and you can say so before the user picks a file:

```livecodescript
if not pdfLoad(empty) then answer "PDF support is not available here:" && pdfLastError()
```
