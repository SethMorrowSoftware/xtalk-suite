# pdfxt API reference

The 60 public handlers, from the doc blocks in `src/pdfxt.lcb` (the IDE dictionary reads the
same blocks; `tools/build-api-reference.py` writes this file from them, and its `--check` is a
gate). Read [getting-started.md](getting-started.md) first: it has how pages, characters and
coordinates are counted, the limits every call is held to, and what a failed call looks like.

## The library

### `pdfABIVersion`

`pdfABIVersion() returns Integer`

Returns the ABI number of the native library that is loaded.

Returns: The ABI number; this binding needs 2.

### `pdfLibraryVersion`

`pdfLibraryVersion() returns String`

Returns the versions of the native library and of the PDFium it was built for.

Returns: Text such as "pdfxt ABI 2; PDFium chromium/8165".

It throws if the library on disk has a different ABI from this binding, which means the two come from different releases. It does not load PDFium: `pdfIsLoaded` says whether that has happened.

```
put pdfLibraryVersion() into field "status"
```

### `pdfLastError`

`pdfLastError() returns String`

Returns why the last refused call was refused.

Returns: A short sentence, or empty if the last call that could be refused was not.

A call that cannot do what it was asked does nothing and returns 0 or empty; it never throws. This says what was wrong: a file that is not a PDF, a password that is needed, a page that is not there, a drawing that is too large, or the PDFium library missing from beside pdfxt.

### `pdfLoad`

`pdfLoad(in pFolder as String) returns Boolean`

Loads the PDFium library now, and says whether it is ready.

- pFolder: A folder that holds the PDFium library, or empty for the folder pdfxt itself is in.

Returns: True if PDFium is loaded and ready; false if not, and `pdfLastError` says where it was looked for.

You rarely need this: every call that needs PDFium loads it on first use from the folder pdfxt is in. Call it with empty to find out early whether PDFium is there (to tell the user, before they pick a file), or with a folder if you keep the PDFium library somewhere else. Once PDFium is loaded it stays loaded and pFolder is ignored.

```
if not pdfLoad(empty) then answer pdfLastError()
```

### `pdfIsLoaded`

`pdfIsLoaded() returns Boolean`

Says whether the PDFium library is loaded and running.

Returns: True once any call has loaded it; false before that and after `pdfShutdown`.

### `pdfShutdown`

`pdfShutdown() returns nothing`

Closes every document and shuts PDFium down.

Call it when your stack closes, since nothing else tells the library that you are done. It is safe to call twice, or when nothing was ever opened. Every document handle is dead afterwards. The next `pdfOpen` starts PDFium again. The PDFium library file itself stays loaded, since a library cannot safely be taken out of a running program: afterwards `pdfIsLoaded` is false, and `pdfLoad` answers true without looking in the folder it is given.

```
on closeStack
pdfShutdown
end closeStack
```

## Opening and closing

### `pdfOpen`

`pdfOpen(in pPath as String, in pPassword as String) returns Integer`

Opens a PDF file.

- pPath: The path of a PDF file.
- pPassword: The document's password, or empty if it has none.

Returns: A document handle, or 0 if the file could not be opened (`pdfLastError` says why).

The file stays open, and is read as pages are asked for, until `pdfClose`: a large document opens at once and costs little memory. A file larger than 2 GB is refused. PDFium loads on the first call. It throws only if the native library has a different ABI from this binding.

```
put pdfOpen(specialFolderPath("documents") & "/manual.pdf", empty) into tDoc
if tDoc is 0 then answer pdfLastError()
```

### `pdfOpenData`

`pdfOpenData(in pData as Data, in pPassword as String) returns Integer`

Opens a PDF held in memory.

- pData: The bytes of a PDF file.
- pPassword: The document's password, or empty if it has none.

Returns: A document handle, or 0 if the bytes are not a PDF that can be opened (`pdfLastError` says why).

For a PDF that came from somewhere other than a file: a download, a database, a custom property. The library keeps its own copy of the bytes until `pdfClose`, so the variable you passed can be reused at once.

```
put pdfOpenData(url ("binfile:" & tPath), empty) into tDoc
```

### `pdfClose`

`pdfClose(in pDocument as Integer) returns nothing`

Closes a document and frees what it holds.

- pDocument: A document handle from `pdfOpen` or `pdfOpenData`.

The handle is dead afterwards; using it again is harmless. Closing a handle that is not open does nothing.

### `pdfCloseAll`

`pdfCloseAll() returns Integer`

Closes every open document.

Returns: How many documents were open.

### `pdfOpenCount`

`pdfOpenCount() returns Integer`

Returns how many documents are open.

Returns: The count. At most 4095 can be open at once.

### `pdfIsOpen`

`pdfIsOpen(in pDocument as Integer) returns Boolean`

Says whether a number is the handle of an open document.

- pDocument: A number that may be a document handle.

Returns: True if it is; false for 0, for a closed handle, and for any other number.

## The document

### `pdfPageCount`

`pdfPageCount(in pDocument as Integer) returns Integer`

Returns how many pages a document has.

- pDocument: A document handle from `pdfOpen` or `pdfOpenData`.

Returns: The number of pages, or 0 for a handle that is not open.

### `pdfFileVersion`

`pdfFileVersion(in pDocument as Integer) returns Integer`

Returns the PDF version a file says it is.

- pDocument: A document handle from `pdfOpen` or `pdfOpenData`.

Returns: The version times ten: 14 for PDF 1.4, 17 for PDF 1.7. 0 if the file does not say.

### `pdfPermissions`

`pdfPermissions(in pDocument as Integer) returns Number`

Returns what a protected document allows.

- pDocument: A document handle from `pdfOpen` or `pdfOpenData`.

Returns: The permission bits of the PDF specification as one number. 4294967295 means everything is allowed.

Bit 3 (value 4) is printing, bit 4 (8) changing the document, bit 5 (16) copying text, bit 6 (32) adding notes. Test one with the bitAnd operator. These are the document's wishes: this library does not enforce them, and reads text and draws pages either way.

```
put ((pdfPermissions(tDoc) bitAnd 16) is not 0) into tMayCopy
```

### `pdfMetadata`

`pdfMetadata(in pDocument as Integer, in pTag as String) returns String`

Returns one entry of a document's information.

- pDocument: A document handle from `pdfOpen` or `pdfOpenData`.
- pTag: Which entry: Title, Author, Subject, Keywords, Creator, Producer, CreationDate or ModDate.

Returns: The entry's text, or empty if the document has none.

Dates come as the file wrote them, usually like "D:20261120153000Z".

```
put pdfMetadata(tDoc, "Title") into field "title"
```

### `pdfPageLabel`

`pdfPageLabel(in pDocument as Integer, in pPage as Integer) returns String`

Returns the label a page is known by.

- pDocument: A document handle from `pdfOpen` or `pdfOpenData`.
- pPage: The page number; 1 is the first page.

Returns: The label, such as "iv" or "A-3", or empty if the document gives the page none.

A book whose preface is numbered i, ii, iii has labels that differ from its page numbers. Show the label to people; pass the page number to this library.

### `pdfPageSize`

`pdfPageSize(in pDocument as Integer, in pPage as Integer) returns String`

Returns the size of a page.

- pDocument: A document handle from `pdfOpen` or `pdfOpenData`.
- pPage: The page number; 1 is the first page.

Returns: The width and height in points as text, "612,792", or empty if there is no such page.

A point is 1/72 inch, so 612,792 is US Letter and 595,842 is A4. The size is of the page as it is displayed: a page the document turns on its side reports its turned size. This does not load the page, so it is quick to ask of every page of a long document.

```
put item 1 of pdfPageSize(tDoc, 1) * 2 into tWidth -- twice life size
```

### `pdfPageWidth`

`pdfPageWidth(in pDocument as Integer, in pPage as Integer) returns Number`

Returns the width of a page.

- pDocument: A document handle from `pdfOpen` or `pdfOpenData`.
- pPage: The page number; 1 is the first page.

Returns: The width in points as displayed, or 0 if there is no such page.

### `pdfPageHeight`

`pdfPageHeight(in pDocument as Integer, in pPage as Integer) returns Number`

Returns the height of a page.

- pDocument: A document handle from `pdfOpen` or `pdfOpenData`.
- pPage: The page number; 1 is the first page.

Returns: The height in points as displayed, or 0 if there is no such page.

### `pdfPageRotation`

`pdfPageRotation(in pDocument as Integer, in pPage as Integer) returns Integer`

Returns how far the document turns a page for display.

- pDocument: A document handle from `pdfOpen` or `pdfOpenData`.
- pPage: The page number; 1 is the first page.

Returns: 0, 90, 180 or 270 degrees clockwise.

Every other call here already allows for it: sizes, drawings and rectangles are all of the page as displayed. This is for a viewer that wants to say so.

## Drawing pages

### `pdfRenderPage`

`pdfRenderPage(in pDocument as Integer, in pPage as Integer, in pWidth as Integer, in pHeight as Integer, in pFlags as Integer) returns Data`

Draws a whole page as the imageData of an image.

- pDocument: A document handle from `pdfOpen` or `pdfOpenData`.
- pPage: The page number; 1 is the first page.
- pWidth: The width of the drawing in pixels, 1 to 16384.
- pHeight: The height of the drawing in pixels, 1 to 16384.
- pFlags: 0 for a plain drawing, or a sum of: 1 draw annotations and form fields, 2 text sharpened for an LCD screen, 8 gray, 2048 as for print, 4096 / 8192 / 16384 no smoothing of text / images / lines.

Returns: pWidth x pHeight x 4 bytes in the engine's imageData order, or empty if the page could not be drawn (`pdfLastError` says why).

The page is stretched to exactly pWidth by pHeight, on white paper, so keep the page's own proportions (`pdfPageSize`). Size the image first, then set its imageData. A drawing may hold at most 40 million pixels. For one step that needs no image of the right size, use `pdfRenderPageBMP`.

```
put pdfPageWidth(tDoc, 1) * 2 into tW
put pdfPageHeight(tDoc, 1) * 2 into tH
set the width of image "page" to tW
set the height of image "page" to tH
set the imageData of image "page" to pdfRenderPage(tDoc, 1, tW, tH, 0)
```

### `pdfRenderPageRegion`

`pdfRenderPageRegion(in pDocument as Integer, in pPage as Integer, in pZoomWidth as Integer, in pZoomHeight as Integer, in pLeft as Integer, in pTop as Integer, in pWidth as Integer, in pHeight as Integer, in pFlags as Integer) returns Data`

Draws part of a page, at any zoom, as the imageData of an image.

- pDocument: A document handle from `pdfOpen` or `pdfOpenData`.
- pPage: The page number; 1 is the first page.
- pZoomWidth: The width in pixels the WHOLE page would have at this zoom, 1 to 1000000.
- pZoomHeight: The height in pixels the whole page would have at this zoom, 1 to 1000000.
- pLeft: The left edge of the part wanted, in pixels of the zoomed page.
- pTop: The top edge of the part wanted, in pixels of the zoomed page.
- pWidth: The width of the part wanted in pixels, 1 to 16384.
- pHeight: The height of the part wanted in pixels, 1 to 16384.
- pFlags: 0 for a plain drawing, or a sum of: 1 draw annotations and form fields, 2 text sharpened for an LCD screen, 8 gray, 2048 as for print, 4096 / 8192 / 16384 no smoothing of text / images / lines.

Returns: pWidth x pHeight x 4 bytes in the engine's imageData order, or empty if it could not be drawn.

What a viewer uses when zoomed in: say how large the whole page would be, and which window of it you can see, and only that window is drawn. Memory and time follow the window, not the zoom. A window that reaches past the page's edge is white there.

### `pdfRenderPageBMP`

`pdfRenderPageBMP(in pDocument as Integer, in pPage as Integer, in pWidth as Integer, in pHeight as Integer, in pFlags as Integer) returns Data`

Draws a whole page as a BMP picture file.

- pDocument: A document handle from `pdfOpen` or `pdfOpenData`.
- pPage: The page number; 1 is the first page.
- pWidth: The width of the drawing in pixels, 1 to 16384.
- pHeight: The height of the drawing in pixels, 1 to 16384.
- pFlags: 0 for a plain drawing, or a sum of: 1 draw annotations and form fields, 2 text sharpened for an LCD screen, 8 gray, 2048 as for print, 4096 / 8192 / 16384 no smoothing of text / images / lines.

Returns: The bytes of a BMP file, or empty if the page could not be drawn (`pdfLastError` says why).

The simplest way to show a page: the bytes are a complete picture, so an image takes them as its text and sizes itself. They can also be written to a file as they are.

```
set the text of image "page" to pdfRenderPageBMP(tDoc, 1, 612, 792, 0)
```

## Text

### `pdfPageCharCount`

`pdfPageCharCount(in pDocument as Integer, in pPage as Integer) returns Integer`

Returns how many characters of text a page has.

- pDocument: A document handle from `pdfOpen` or `pdfOpenData`.
- pPage: The page number; 1 is the first page.

Returns: The count, or 0.

Characters are counted as PDFium counts them, and the break between two lines counts as two. The numbers `pdfPageSearch` returns and `pdfPageTextRange` takes are positions in this count.

### `pdfPageText`

`pdfPageText(in pDocument as Integer, in pPage as Integer) returns String`

Returns all the text of a page.

- pDocument: A document handle from `pdfOpen` or `pdfOpenData`.
- pPage: The page number; 1 is the first page.

Returns: The text in reading order, one line of the page to a line, or empty.

A scanned page is a picture and has no text. Text comes out in the order the document stores it, which for most documents is reading order.

```
put pdfPageText(tDoc, 1) into field "text"
```

### `pdfPageTextRange`

`pdfPageTextRange(in pDocument as Integer, in pPage as Integer, in pStart as Integer, in pCount as Integer) returns String`

Returns part of the text of a page.

- pDocument: A document handle from `pdfOpen` or `pdfOpenData`.
- pPage: The page number; 1 is the first page.
- pStart: The position of the first character wanted; 1 is the first on the page.
- pCount: How many characters.

Returns: The characters, or empty. A range that runs past the end stops at the end.

### `pdfPageTextInRect`

`pdfPageTextInRect(in pDocument as Integer, in pPage as Integer, in pLeft as Number, in pTop as Number, in pRight as Number, in pBottom as Number) returns String`

Returns the text inside a rectangle of a page.

- pDocument: A document handle from `pdfOpen` or `pdfOpenData`.
- pPage: The page number; 1 is the first page.
- pLeft: The left edge, in points from the left of the page.
- pTop: The top edge, in points from the top of the page.
- pRight: The right edge.
- pBottom: The bottom edge.

Returns: The text, or empty.

What a viewer copies when the user drags out a box. The rectangle is in points from the top left of the page as displayed: divide a pixel position by your zoom.

### `pdfPageCharBox`

`pdfPageCharBox(in pDocument as Integer, in pPage as Integer, in pIndex as Integer) returns String`

Returns where one character is on its page.

- pDocument: A document handle from `pdfOpen` or `pdfOpenData`.
- pPage: The page number; 1 is the first page.
- pIndex: The position of the character; 1 is the first on the page.

Returns: Its rectangle as text, "left,top,right,bottom" in points from the top left of the page, or empty.

### `pdfPageCharAt`

`pdfPageCharAt(in pDocument as Integer, in pPage as Integer, in pX as Number, in pY as Number, in pTolerance as Number) returns Integer`

Returns which character is at a point of a page.

- pDocument: A document handle from `pdfOpen` or `pdfOpenData`.
- pPage: The page number; 1 is the first page.
- pX: Points from the left of the page.
- pY: Points from the top of the page.
- pTolerance: How far from a character still counts, in points.

Returns: The character's position, or 0 if none is that near.

What a viewer asks when the user clicks on text.

### `pdfPageSearch`

`pdfPageSearch(in pDocument as Integer, in pPage as Integer, in pNeedle as String, in pFlags as Integer) returns String`

Finds every place some text occurs on a page.

- pDocument: A document handle from `pdfOpen` or `pdfOpenData`.
- pPage: The page number; 1 is the first page.
- pNeedle: The text to find.
- pFlags: 0, or a sum of: 1 capitals must match, 2 whole words only.

Returns: One line for each match in reading order, "start,count": the position of its first character and how many characters it covers. Empty if there is none.

Pass a match to `pdfPageTextRects` to learn where to draw a highlight.

```
repeat for each line tMatch in pdfPageSearch(tDoc, tPage, "invoice", 0)
put pdfPageTextRects(tDoc, tPage, item 1 of tMatch, item 2 of tMatch) & return after tRects
end repeat
```

### `pdfPageTextRects`

`pdfPageTextRects(in pDocument as Integer, in pPage as Integer, in pStart as Integer, in pCount as Integer) returns String`

Returns the rectangles a run of text covers.

- pDocument: A document handle from `pdfOpen` or `pdfOpenData`.
- pPage: The page number; 1 is the first page.
- pStart: The position of the first character; 1 is the first on the page.
- pCount: How many characters.

Returns: One line for each rectangle, "left,top,right,bottom" in points from the top left of the page. Empty if there is no such text.

A run within one line covers one rectangle; a run that wraps covers one for each line. Multiply by your zoom and draw them to highlight the text.

## Outline and links

### `pdfOutline`

`pdfOutline(in pDocument as Integer) returns String`

Returns a document's outline: its bookmarks.

- pDocument: A document handle from `pdfOpen` or `pdfOpenData`.

Returns: One line for each entry in reading order: its level, a tab, the page it leads to, a tab, its title. Empty if the document has no outline.

Level 1 is a top entry, 2 an entry inside it, and so on. The page is 0 for an entry that leads nowhere in this document. At most 100000 entries, 64 levels deep, are returned.

```
set the itemDelimiter to tab
repeat for each line tEntry in pdfOutline(tDoc)
put item 3 of tEntry && "- page" && item 2 of tEntry & return after tList
end repeat
```

### `pdfPageLinks`

`pdfPageLinks(in pDocument as Integer, in pPage as Integer) returns String`

Returns the links on a page.

- pDocument: A document handle from `pdfOpen` or `pdfOpenData`.
- pPage: The page number; 1 is the first page.

Returns: One line for each link: its rectangle "left,top,right,bottom" in points from the top left of the page, a tab, the page it leads to, a tab, its web address. Empty if the page has none.

A link inside the document has a page and no address; a web link has an address and page 0. The address is what the document says, written by a stranger: show it to the user before opening it.

### `pdfNew`

`pdfNew() returns Integer`

Makes a new, empty PDF document.

Returns: A document handle, or 0 if PDFium could not be started (`pdfLastError` says why).

The document has no pages until you add one with `pdfPageAdd` or copy some in with `pdfPageImport`. Everything the other calls can do to an opened document they can do to a new one. Close it with `pdfClose` when you are done; nothing is written to disk until `pdfSave`. It throws only if the native library has a different ABI from this binding.

```
put pdfNew() into tDoc
put pdfPageAdd(tDoc, 0, 612, 792) into tPage -- US Letter
put pdfFontStandard(tDoc, "Helvetica") into tFont
get pdfAddText(tDoc, tPage, tFont, 24, 72, 100, "Invoice 1042", empty, 0)
get pdfSave(tDoc, specialFolderPath("documents") & "/invoice-1042.pdf", 0)
pdfClose tDoc
```

### `pdfPageAdd`

`pdfPageAdd(in pDocument as Integer, in pAt as Integer, in pWidth as Number, in pHeight as Number) returns Integer`

Adds a blank page to a document.

- pDocument: A document handle from `pdfNew`, `pdfOpen` or `pdfOpenData`.
- pAt: The number of the page to put the new one before, or 0 to add it at the end.
- pWidth: The page's width in points (1/72 inch), from 1 to 14400.
- pHeight: The page's height in points, from 1 to 14400.

Returns: The new page's number, or 0 if it was refused.

US Letter is 612 by 792 points and A4 595 by 842; turn a page to landscape by swapping the two. The pages after the new one move up by one.

```
put pdfPageAdd(tDoc, 0, 595, 842) into tPage -- A4
```

### `pdfPageDelete`

`pdfPageDelete(in pDocument as Integer, in pPage as Integer) returns Boolean`

Deletes a page from a document.

- pDocument: A document handle from `pdfNew`, `pdfOpen` or `pdfOpenData`.
- pPage: The page number; 1 is the first page.

Returns: True if the page was deleted.

The pages after it move down by one. The file on disk is not changed until you save the document with `pdfSave`.

### `pdfPageSetRotation`

`pdfPageSetRotation(in pDocument as Integer, in pPage as Integer, in pDegrees as Integer) returns Boolean`

Turns a page.

- pDocument: A document handle from `pdfNew`, `pdfOpen` or `pdfOpenData`.
- pPage: The page number; 1 is the first page.
- pDegrees: 0, 90, 180 or 270: how far the page is turned clockwise when it is shown.

Returns: True if the page was turned.

This sets the page's own turn, which `pdfPageRotation` reads; it is not added to the turn the page had. Text and shapes added to a turned page afterwards are placed as the page is shown, so they read upright.

### `pdfPageImport`

`pdfPageImport(in pDocument as Integer, in pSource as Integer, in pPages as String, in pAt as Integer) returns Integer`

Copies pages from one document into another.

- pDocument: The document to copy the pages into.
- pSource: The document to copy them from: another handle, not pDocument.
- pPages: Which pages, such as "1-3,5", or empty for every page.
- pAt: The number of the page to put them before, or 0 to add them at the end.

Returns: How many pages were added, or 0 if it was refused.

This is how documents are merged and split: copy every page of several documents into a new one, or some pages of one document into a new one. Each page keeps its size, its turn, its text and its pictures. The source document is not changed.

```
-- merge two files into a third
put pdfNew() into tAll
repeat for each item tPath in tFiles
put pdfOpen(tPath, empty) into tPart
get pdfPageImport(tAll, tPart, empty, 0)
pdfClose tPart
end repeat
get pdfSave(tAll, tMergedPath, 0)
```

### `pdfPageFlatten`

`pdfPageFlatten(in pDocument as Integer, in pPage as Integer) returns Boolean`

Makes a page's form fields and notes part of the page.

- pDocument: A document handle from `pdfNew`, `pdfOpen` or `pdfOpenData`.
- pPage: The page number; 1 is the first page.

Returns: True if the page was flattened, or had nothing to flatten.

Fill in a form with `pdfFormSet`, then flatten its pages before you send it on: every field is then drawn into the page as it looks, and nobody can change it. A flattened page has no form fields left.

### `pdfSave`

`pdfSave(in pDocument as Integer, in pPath as String, in pFlags as Integer) returns Boolean`

Saves a document to a file.

- pDocument: A document handle from `pdfNew`, `pdfOpen` or `pdfOpenData`.
- pPath: Where to write the file.
- pFlags: 0 to write the whole file, or 1 to add your changes to the end of the original file (the way a signed PDF keeps its signature).

Returns: True if the file was written; false if not, and `pdfLastError` says why.

The file is written next to its name first and then moved into place, so if anything goes wrong a file that was already there is left as it was. Save under a new name, not over the file the document was opened from, since Windows refuses to replace a file that is still open.

```
if not pdfSave(tDoc, tPath, 0) then answer pdfLastError()
```

### `pdfSaveData`

`pdfSaveData(in pDocument as Integer, in pFlags as Integer) returns Data`

Returns a document as the bytes of a PDF file.

- pDocument: A document handle from `pdfNew`, `pdfOpen` or `pdfOpenData`.
- pFlags: 0 to write the whole file, or 1 to add your changes to the end of the original.

Returns: The bytes of the PDF, or empty if it was refused.

For a PDF that goes somewhere other than a file: an email attachment, an upload, a database.

```
put pdfSaveData(tDoc, 0) into url ("binfile:" & tPath)
```

### `pdfFontStandard`

`pdfFontStandard(in pDocument as Integer, in pName as String) returns Integer`

Gives a document one of the 14 fonts every PDF reader has.

- pDocument: A document handle from `pdfNew`, `pdfOpen` or `pdfOpenData`.
- pName: Helvetica, Helvetica-Bold, Helvetica-Oblique, Helvetica-BoldOblique, Times-Roman, Times-Bold, Times-Italic, Times-BoldItalic, Courier, Courier-Bold, Courier-Oblique, Courier-BoldOblique, Symbol or ZapfDingbats.

Returns: The font's number in this document, for `pdfAddText` and the other text calls, or 0 if the name is not one of them.

These fonts are not stored in the file, so they add nothing to its size, and they cover the letters of Western European languages. For any other letters (Greek, Cyrillic, Chinese, ...) load a TrueType font with `pdfFontLoad`. A font belongs to one document: ask again for each document.

```
put pdfFontStandard(tDoc, "Helvetica-Bold") into tBold
```

### `pdfFontLoad`

`pdfFontLoad(in pDocument as Integer, in pPath as String) returns Integer`

Gives a document a TrueType font from a file.

- pDocument: A document handle from `pdfNew`, `pdfOpen` or `pdfOpenData`.
- pPath: A TrueType font file (.ttf), up to 32 MB.

Returns: The font's number in this document, or 0 if the file could not be read as a font.

The whole font is stored in the PDF, so every letter it has can be written and every reader shows the text as you meant it, on any computer. That makes the file bigger by about the size of the font file. Check that the font's licence lets you embed it. Many fonts draw two letters with one shape: a space and a no-break space, or the Greek capital omega and the ohm sign. A reader can file such a shape under only one letter, so pdfxt writes the first of the two (the space, the omega) whichever you gave it. The page looks the same, and its text reads back, and copies, as the plain letter.

```
put pdfFontLoad(tDoc, tFolder & "/NotoSans-Regular.ttf") into tFont
```

### `pdfFontLoadData`

`pdfFontLoadData(in pDocument as Integer, in pData as Data) returns Integer`

Gives a document a TrueType font from its bytes.

- pDocument: A document handle from `pdfNew`, `pdfOpen` or `pdfOpenData`.
- pData: The bytes of a TrueType font file.

Returns: The font's number in this document, or 0 if the bytes could not be read as a font.

The same as `pdfFontLoad`, for a font kept in a custom property or downloaded rather than in a file.

### `pdfFontMetrics`

`pdfFontMetrics(in pDocument as Integer, in pFont as Integer, in pSize as Number) returns String`

Returns how far a font's letters reach above and below the line.

- pDocument: A document handle from `pdfNew`, `pdfOpen` or `pdfOpenData`.
- pFont: A font number from `pdfFontStandard` or `pdfFontLoad`.
- pSize: The size of the text in points.

Returns: "ascent,descent" in points, both positive, or empty if refused.

`pdfAddText` places text by its baseline, the line the letters sit on. Add the ascent to the top of where you want a line of text to find its baseline.

```
put item 1 of pdfFontMetrics(tDoc, tFont, 12) into tAscent
-- text whose top is at tTop has its baseline at tTop + tAscent
```

### `pdfTextWidth`

`pdfTextWidth(in pDocument as Integer, in pFont as Integer, in pSize as Number, in pText as String) returns Number`

Returns how wide a line of text is in a font.

- pDocument: A document handle from `pdfNew`, `pdfOpen` or `pdfOpenData`.
- pFont: A font number from `pdfFontStandard` or `pdfFontLoad`.
- pSize: The size of the text in points.
- pText: One line of text.

Returns: Its width in points, or 0 if refused.

Use it to right-align or centre a line, or to size a column.

```
-- a price right-aligned at x 540
put pdfTextWidth(tDoc, tFont, 10, tPrice) into tWidth
get pdfAddText(tDoc, tPage, tFont, 10, 540 - tWidth, tY, tPrice, empty, 0)
```

### `pdfAddText`

`pdfAddText(in pDocument as Integer, in pPage as Integer, in pFont as Integer, in pSize as Number, in pX as Number, in pY as Number, in pText as String, in pColor as String, in pAngle as Number) returns Boolean`

Writes text on a page.

- pDocument: A document handle from `pdfNew`, `pdfOpen` or `pdfOpenData`.
- pPage: The page number; 1 is the first page.
- pFont: A font number from `pdfFontStandard` or `pdfFontLoad`.
- pSize: The size of the text in points, from 0.1 to 10000.
- pX: Where the line starts, in points from the left of the page.
- pY: Where the line's baseline is, in points from the top of the page.
- pText: The text. A line break starts a new line, 1.2 sizes lower.
- pColor: "red,green,blue" or "red,green,blue,alpha", each from 0 to 255, or empty for black.
- pAngle: How far to turn the text counter-clockwise, in degrees; 0 for level text.

Returns: True if the text was written.

The baseline is the line letters sit on; use `pdfFontMetrics` to place text by its top instead, `pdfTextWidth` to align it, and `pdfAddTextBox` for text that should wrap.

```
get pdfAddText(tDoc, tPage, tFont, 48, 150, 500, "PAID", "200,0,0,96", 30)
```

### `pdfAddTextBox`

`pdfAddTextBox(in pDocument as Integer, in pPage as Integer, in pFont as Integer, in pSize as Number, in pLeft as Number, in pTop as Number, in pWidth as Number, in pHeight as Number, in pText as String, in pColor as String, in pAlign as Integer, in pLeading as Number) returns String`

Writes text in a box, wrapped to its width.

- pDocument: A document handle from `pdfNew`, `pdfOpen` or `pdfOpenData`.
- pPage: The page number; 1 is the first page.
- pFont: A font number from `pdfFontStandard` or `pdfFontLoad`.
- pSize: The size of the text in points.
- pLeft: The box's left edge, in points from the left of the page.
- pTop: The box's top edge, in points from the top of the page.
- pWidth: The box's width in points.
- pHeight: The box's height in points, or 0 for no limit.
- pText: The text. Each line break starts a new paragraph.
- pColor: "red,green,blue" or "red,green,blue,alpha", or empty for black.
- pAlign: 0 to align left, 1 to centre, 2 to align right.
- pLeading: The space from one line to the next, in sizes; 0 for 1.2.

Returns: The text that did NOT fit in the box, or empty when all of it did.

Lines break at spaces; a word wider than the box is broken between letters. Spaces between words are written as one. What does not fit is handed back, so a long text can run on to the next page. Use `pdfTextBoxHeight` to know how tall the box must be beforehand. If the call is refused it also returns empty: check `pdfLastError`.

```
put pdfAddTextBox(tDoc, tPage, tFont, 11, 72, 72, 468, 648, tLetter, empty, 0, 0) into tRest
repeat while tRest is not empty
put pdfPageAdd(tDoc, 0, 612, 792) into tPage
put pdfAddTextBox(tDoc, tPage, tFont, 11, 72, 72, 468, 648, tRest, empty, 0, 0) into tRest
end repeat
```

### `pdfTextBoxHeight`

`pdfTextBoxHeight(in pDocument as Integer, in pFont as Integer, in pSize as Number, in pWidth as Number, in pText as String, in pLeading as Number) returns Number`

Returns how tall a box must be to hold some text.

- pDocument: A document handle from `pdfNew`, `pdfOpen` or `pdfOpenData`.
- pFont: A font number from `pdfFontStandard` or `pdfFontLoad`.
- pSize: The size of the text in points.
- pWidth: The box's width in points.
- pText: The text, wrapped the way `pdfAddTextBox` wraps it.
- pLeading: The space from one line to the next, in sizes; 0 for 1.2.

Returns: The height in points from the box's top to the bottom of its last line, or 0 for no text or a refusal.

Use it to lay out a table whose cells wrap, or to start a new page before a paragraph that would not fit.

```
-- a table row as tall as its tallest cell
put max(pdfTextBoxHeight(tDoc, tFont, 10, 250, tDescription, 0), 14) into tRowHeight
```

### `pdfAddRect`

`pdfAddRect(in pDocument as Integer, in pPage as Integer, in pLeft as Number, in pTop as Number, in pRight as Number, in pBottom as Number, in pFill as String, in pStroke as String, in pLineWidth as Number) returns Boolean`

Draws a rectangle on a page.

- pDocument: A document handle from `pdfNew`, `pdfOpen` or `pdfOpenData`.
- pPage: The page number; 1 is the first page.
- pLeft: The left edge, in points from the left of the page.
- pTop: The top edge, in points from the top of the page.
- pRight: The right edge.
- pBottom: The bottom edge.
- pFill: The colour inside, "red,green,blue" or "red,green,blue,alpha", or empty for none.
- pStroke: The colour of its outline, or empty for none.
- pLineWidth: The outline's width in points.

Returns: True if it was drawn.

Give a fill, an outline or both. An alpha below 255 lets what is under the rectangle show through.

```
-- a light grey band behind a table's header
get pdfAddRect(tDoc, tPage, 72, 200, 540, 220, "230,230,230", empty, 0)
```

### `pdfAddLine`

`pdfAddLine(in pDocument as Integer, in pPage as Integer, in pX1 as Number, in pY1 as Number, in pX2 as Number, in pY2 as Number, in pColor as String, in pLineWidth as Number) returns Boolean`

Draws a straight line on a page.

- pDocument: A document handle from `pdfNew`, `pdfOpen` or `pdfOpenData`.
- pPage: The page number; 1 is the first page.
- pX1: Where the line starts, in points from the left of the page.
- pY1: Where it starts, in points from the top of the page.
- pX2: Where it ends, from the left.
- pY2: Where it ends, from the top.
- pColor: "red,green,blue" or "red,green,blue,alpha", or empty for black.
- pLineWidth: Its width in points.

Returns: True if it was drawn.

### `pdfAddImage`

`pdfAddImage(in pDocument as Integer, in pPage as Integer, in pData as Data, in pPixelWidth as Integer, in pPixelHeight as Integer, in pLeft as Number, in pTop as Number, in pRight as Number, in pBottom as Number) returns Boolean`

Puts a picture from an image on a page.

- pDocument: A document handle from `pdfNew`, `pdfOpen` or `pdfOpenData`.
- pPage: The page number; 1 is the first page.
- pData: The image's imageData, or its imageData followed by its alphaData to keep its see-through parts.
- pPixelWidth: The image's width in pixels.
- pPixelHeight: The image's height in pixels.
- pLeft: The left edge of where it goes, in points from the left of the page.
- pTop: The top edge, in points from the top of the page.
- pRight: The right edge.
- pBottom: The bottom edge.

Returns: True if it was placed.

Any picture the engine can show can go into a PDF this way: show it in an image, then pass its imageData. The picture is stretched to the rectangle you give. For photos, `pdfAddJPEG` keeps the file smaller.

```
-- a logo, 1 inch wide, with its transparency
put the imageData of image "logo" & the alphaData of image "logo" into tPixels
get pdfAddImage(tDoc, tPage, tPixels, the width of image "logo", \
the height of image "logo", 72, 50, 144, 50 + 72 * the height of image "logo" / the width of image "logo")
```

### `pdfAddJPEG`

`pdfAddJPEG(in pDocument as Integer, in pPage as Integer, in pData as Data, in pLeft as Number, in pTop as Number, in pRight as Number, in pBottom as Number) returns Boolean`

Puts a JPEG photo on a page.

- pDocument: A document handle from `pdfNew`, `pdfOpen` or `pdfOpenData`.
- pPage: The page number; 1 is the first page.
- pData: The bytes of a JPEG file.
- pLeft: The left edge of where it goes, in points from the left of the page.
- pTop: The top edge, in points from the top of the page.
- pRight: The right edge.
- pBottom: The bottom edge.

Returns: True if it was placed.

The JPEG is stored as it is, so a photo adds only its own size to the PDF. It is stretched to the rectangle you give.

```
get pdfAddJPEG(tDoc, tPage, url ("binfile:" & tPhotoPath), 72, 300, 540, 650)
```

### `pdfFormFields`

`pdfFormFields(in pDocument as Integer) returns String`

Returns a document's form fields.

- pDocument: A document handle from `pdfNew`, `pdfOpen` or `pdfOpenData`.

Returns: One line for each field (one for each button of a radio group): its name, its type, its value, its page, its rectangle "left,top,right,bottom" and its on-value, separated by tabs. Empty if the document has no form.

The type is text, checkbox, radio, combobox, listbox, button or signature. A check box's or radio button's value is true or false, and its on-value is what `pdfFormSet` takes to choose that radio button.

```
set the itemDelimiter to tab
repeat for each line tField in pdfFormFields(tDoc)
put item 1 of tField && "(" & item 2 of tField & ")" && item 3 of tField & return after tList
end repeat
```

### `pdfFormFieldOptions`

`pdfFormFieldOptions(in pDocument as Integer, in pName as String) returns String`

Returns the choices of a combo box or list box.

- pDocument: A document handle from `pdfNew`, `pdfOpen` or `pdfOpenData`.
- pName: The field's name, as `pdfFormFields` gives it.

Returns: One choice a line, in order.

### `pdfFormSet`

`pdfFormSet(in pDocument as Integer, in pName as String, in pValue as String) returns Boolean`

Fills in a form field.

- pDocument: A document handle from `pdfNew`, `pdfOpen` or `pdfOpenData`.
- pName: The field's name, as `pdfFormFields` gives it.
- pValue: Text for a text field; true or false for a check box; the on-value of the button to choose for a radio group; one of the choices for a combo box or list box.

Returns: True if the field was filled in; false if not, and `pdfLastError` says why.

The field is filled in the way a person typing would fill it in, so it looks right in every PDF reader. Flatten the pages with `pdfPageFlatten` to stop anyone changing the values afterwards. A field's own scripts do not run.

```
put pdfOpen(tFormPath, empty) into tDoc
get pdfFormSet(tDoc, "customer", field "Customer")
get pdfFormSet(tDoc, "paid", the hilite of button "Paid")
get pdfSave(tDoc, tFilledPath, 0)
```

### `pdfAttachmentAdd`

`pdfAttachmentAdd(in pDocument as Integer, in pName as String, in pData as Data) returns Boolean`

Attaches a file to a document.

- pDocument: A document handle from `pdfNew`, `pdfOpen` or `pdfOpenData`.
- pName: The attachment's file name, as a reader will show it.
- pData: The file's bytes.

Returns: True if it was attached; false if the document already has an attachment of that name.

A PDF can carry other files inside it, as an email carries attachments. A report can carry a spreadsheet of its figures, or an electronic invoice its XML.

```
get pdfAttachmentAdd(tDoc, "factur-x.xml", textEncode(tInvoiceXml, "UTF-8"))
```

### `pdfAttachments`

`pdfAttachments(in pDocument as Integer) returns String`

Returns the names of the files attached to a document.

- pDocument: A document handle from `pdfNew`, `pdfOpen` or `pdfOpenData`.

Returns: One name a line, in order, or empty when it has none.

Read one with `pdfAttachmentData`, by its line number.

### `pdfAttachmentData`

`pdfAttachmentData(in pDocument as Integer, in pIndex as Integer) returns Data`

Returns the bytes of a file attached to a document.

- pDocument: A document handle from `pdfNew`, `pdfOpen` or `pdfOpenData`.
- pIndex: Its number, 1 for the first: its line in `pdfAttachments`.

Returns: The file's bytes, or empty if there is no such attachment.

An attachment was put there by whoever made the PDF: treat its bytes as you would any file a stranger sends.

```
put pdfAttachmentData(tDoc, 1) into url ("binfile:" & tFolder & "/" & line 1 of pdfAttachments(tDoc))
```
