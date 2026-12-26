# Getting started with ocrxt

ocrxt reads the text in a picture: a scanned page, a photo of a receipt or an invoice, a
screenshot. It is Tesseract 5 inside your stack, so nothing is sent anywhere. This page goes
from nothing to text in a field, then covers the rest: languages, pictures from images,
words with their positions, reading in the background, and searchable PDFs.

Every handler is listed in [api-reference.md](api-reference.md).

## 1. Get the language data

ocrxt carries no language data: Tesseract needs a `.traineddata` file for each language it
reads, and a stack downloads the ones it needs, once, into a folder of its own.
`ocrLanguageURL` names the file to download. It is always the same file for a given release of
ocrxt (the address names a fixed commit of Tesseract's data repository), so it is safe to cache.

```livecodescript
function ocrDataFolder
   local tFolder
   put specialFolderPath("documents") & "/MyStack/tessdata" into tFolder
   if there is not a folder tFolder then
      create folder (specialFolderPath("documents") & "/MyStack")
      create folder tFolder
   end if
   return tFolder
end ocrDataFolder

command ocrFetchLanguage pCode
   local tFile
   put ocrDataFolder() & "/" & pCode & ".traineddata" into tFile
   if there is a file tFile then exit ocrFetchLanguage
   put url ocrLanguageURL(pCode, 0) into url ("binfile:" & tFile)
end ocrFetchLanguage
```

The folder is in the person's documents because every platform has those:
`specialFolderPath("support")` is empty on Linux, and a path that starts with it starts at
the root of the disk, where a stack may not write.

Kind `0` is Tesseract's "fast" model (English is about 4 MB): quick, and what most stacks want.
Kind `1` is the "best" model (English is about 15 MB): slower, a little more accurate on
hard pictures. Language codes are Tesseract's: `eng`, `deu`, `fra`, `spa`, `ita`, `por`,
`nld`, `chi_sim`, `jpn`, `ara` and about a hundred more.

`ocrAvailableLanguages(tFolder)` lists the languages a folder holds.

The files are under the Apache License 2.0. A standalone that ships them inside itself, instead
of downloading them, ships that license with them.

## 2. Open an engine and read a picture

```livecodescript
local sOCR

on openStack
   ocrFetchLanguage "eng"
   put ocrOpen(ocrDataFolder(), "eng", empty) into sOCR
   if sOCR is 0 then answer ocrLastError()
end openStack

on readReceipt pPath
   if not ocrSetImageFile(sOCR, pPath) then
      answer ocrLastError()
      exit readReceipt
   end if
   put ocrText(sOCR) into field "text"
   put ocrMeanConfidence(sOCR) into field "confidence"
end readReceipt

on closeStack
   get ocrCloseAll()
end closeStack
```

Opening an engine loads the language data, which takes a moment: open one when the stack opens
and use it for every picture. Several languages at once are joined with a plus sign
(`"eng+deu"`). Tesseract's own parameters go in the third argument, one `name=value` a line,
or later with `ocrSetVariable`.

`ocrText` reads the picture the first time anything asks for a result, so `ocrRecognize` is
needed only when you want to choose the moment.

## 3. Pictures

- **A file**: `ocrSetImageFile` reads PNG, JPEG, BMP and PNM files. (TIFF, GIF and WebP are not
  built in: convert them first, for example with an image object and `export`.)
- **Bytes**: `ocrSetImageBytes` takes the same formats already in memory, such as a download.
- **An image object**: `ocrSetImage` takes pixels, which is how a picture the stack drew, a
  snapshot or a camera frame gets in:

  ```livecodescript
  get ocrSetImage(sOCR, the imageData of image "scan", \
        the width of image "scan", the height of image "scan", 0)
  ```

  Format 0 is the imageData layout. 1 is one gray byte a pixel, 2 is RGB and 3 RGBA.

Tesseract reads text best at about 300 pixels per inch, with letters 20 to 40 pixels high.
A file says its resolution; for one that does not, and for pixels, the engine assumes 300.
Tell it the real one with `ocrSetResolution` when you know it (a phone photo of a receipt is
often nearer 150).

**Tips for receipts and invoices.** Crop to the paper. Larger is better than smaller: scale a
small picture up two or three times before reading it. Dark text on a light background reads
best. A photo taken at an angle reads worse than a flat one.

## 4. Part of a picture, and the page's layout

`ocrSetRectangle(sOCR, left, top, width, height)` reads only that part of the picture, which
helps when you know where a value is, as on a form. `ocrSetRectangle(sOCR, 0, 0, 0, 0)` goes
back to the whole picture; a new picture forgets it.

`ocrSetPageMode` says how the engine finds text: 3 (the default) works the layout out by
itself, 6 reads one block, 7 one line, 8 one word, 11 scattered text. One line cut out of a
picture (a total, a serial number) reads better in 7.

## 5. Words, their confidence and where they are

`ocrItems(sOCR, 4)` gives one line a word: the text, its confidence (0 to 100), and its box
(left, top, right, bottom in the picture's pixels), tab-delimited. Level 3 gives lines and 5
characters.

```livecodescript
-- the amount to the right of the word TOTAL
function receiptTotal
   local tWords, tLine, tTop
   put ocrItems(sOCR, 4) into tWords
   set the itemDelimiter to tab
   repeat for each line tLine in tWords
      if item 1 of tLine is "TOTAL" then put item 4 of tLine into tTop
   end repeat
   if tTop is empty then return empty
   repeat for each line tLine in tWords
      if abs(item 4 of tLine - tTop) < 10 and item 1 of tLine is a number then return item 1 of tLine
   end repeat
   return empty
end receiptTotal
```

For other programs: `ocrHOCR` (HTML with every word's box), `ocrTSV` (Tesseract's
tab-separated table) and `ocrALTO` (the library standard's XML), each for a page number you
give.

## 6. Reading in the background

A large page can take a few seconds. To keep the stack responsive, start the reading and look
in on it from a timer:

```livecodescript
on readLater pPath
   if ocrSetImageFile(sOCR, pPath) and ocrRecognizeStart(sOCR) then
      send "checkReading" to me in 100 milliseconds
   end if
end readLater

on checkReading
   switch ocrRecognizeStep(sOCR, 20)
      case 0
         set the thumbPosition of scrollbar "progress" to ocrRecognizeProgress(sOCR)
         send "checkReading" to me in 100 milliseconds
         break
      case 1
         put ocrText(sOCR) into field "text"
         break
      default
         answer ocrLastError()
   end switch
end checkReading
```

While it reads, every other call on that engine is refused as busy (other engines are free).
`ocrRecognizeCancel` stops it. No handler of yours is ever called from the reading itself: the
timer asks.

## 7. Searchable PDFs

```livecodescript
get ocrPDFBegin(sOCR, tFolder & "/scan.pdf", "Invoices, March", false)
repeat for each line tPage in tPageFiles
   if ocrSetImageFile(sOCR, tPage) then get ocrPDFAddPage(sOCR)
end repeat
get ocrPDFEnd(sOCR)
```

Each page is the picture with the text read from it laid invisibly over it, so the PDF can
be searched and its text selected. `true` as the last argument of `ocrPDFBegin` writes the
text alone, to lay over pictures another program places. pdfxt draws a PDF's pages into
images, so pdfxt and ocrxt together turn a scanned PDF into a searchable one.

## Errors

Nothing in ocrxt stops your script with an error, bar one: a binding and a library from
different releases (the message says so). A refused call returns false, 0, -1 or empty, and
`ocrLastError()` says why, including which languages a folder holds when one is missing.

## Limits

- A picture of up to 200 million pixels, and 65,535 pixels a side; an image file in memory up
  to 512 MB.
- Up to 4,095 engines open at once.
- Handwriting is not what Tesseract is for: it reads printed text.
- Tesseract's legacy engine is not built in (page modes 0 and 2, and the `tessdata` legacy
  models need it); the `tessdata_fast` and `tessdata_best` models do not.
- No web build yet (docs/building.md says what one would need).
