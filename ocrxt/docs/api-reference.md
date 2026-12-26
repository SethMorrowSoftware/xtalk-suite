# ocrxt API reference

The 36 public handlers, from the doc blocks in `src/ocrxt.lcb` (the IDE dictionary reads the
same blocks; `tools/build-api-reference.py` writes this file from them, and its `--check` is a
gate). Read [getting-started.md](getting-started.md) first: it has what is built in, how rows and
columns are counted, the limits every call is held to, and what a failed call looks like.

## The library

### `ocrABIVersion`

`ocrABIVersion() returns Integer`

Returns the ABI number of the native library that is loaded.

Returns: The ABI number; this binding needs 1.

### `ocrLibraryVersion`

`ocrLibraryVersion() returns String`

Returns the versions of ocrxt, Tesseract and Leptonica inside the library.

Returns: Such as "ocrxt ABI 1; tesseract 5.5.5; leptonica 1.87.0".

It throws if the library on disk has a different ABI from this binding, which means the two come from different releases.

```
put ocrLibraryVersion() into field "status"
```

### `ocrLastError`

`ocrLastError() returns String`

Returns why the last refused call was refused.

Returns: The reason (a missing language file, a picture that could not be read, a busy engine), or empty if the last call that could fail did not.

A call that cannot do what it was asked returns 0, -1, false or empty; it never throws. This says what was wrong.

### `ocrAvailableLanguages`

`ocrAvailableLanguages(in pFolder as String) returns String`

Lists the languages a folder holds.

- pFolder: A folder of language data.

Returns: Each NAME.traineddata file in the folder as NAME, one a line, sorted; empty if it holds none.

```
if "eng" is not among the lines of ocrAvailableLanguages(tFolder) then
-- download it first (ocrLanguageURL)
end if
```

## Language data

### `ocrLanguageURL`

`ocrLanguageURL(in pLanguage as String, in pKind as Integer) returns String`

Returns the address to download a language's data from.

- pLanguage: Tesseract's code for the language, such as eng, deu, fra, spa, chi_sim or jpn (the code is the file's name without .traineddata).
- pKind: 0 for the "fast" data (smaller and quicker; what most stacks want) or 1 for the "best" (larger and slower, a little more accurate).

Returns: An https address, or empty for a code that cannot be one.

Language data is not inside the library: a stack downloads the languages it needs, once, into a folder of its own, saving each as its code and .traineddata, and names that folder to `ocrOpen`. The address names a fixed commit of Tesseract's tessdata_fast or tessdata_best repository, so the file it gives never changes. English (fast) is about 4 MB. This only builds the address; nothing is downloaded.

```
put specialFolderPath("documents") & "/MyApp/tessdata" into tFolder
put URL ocrLanguageURL("eng", 0) into tData
put tData into URL ("binfile:" & tFolder & "/eng.traineddata")
```

## Engines

### `ocrOpen`

`ocrOpen(in pFolder as String, in pLanguages as String, in pOptions as String) returns Integer`

Opens a recognition engine for one or more languages.

- pFolder: The folder that holds the languages' .traineddata files.
- pLanguages: The languages, by code, joined with a plus sign: "eng", or "eng+deu" for text in either. Empty means eng.
- pOptions: Tesseract parameters, one "name=value" a line, or empty. This is where a parameter goes that only opening reads, such as load_system_dawg=0; others can also be set later with `ocrSetVariable`.

Returns: An engine handle, or 0 if it could not be opened (`ocrLastError` says why, and which languages the folder does hold).

An engine keeps one picture at a time and the text read from it. Opening one takes a moment (the language data is loaded), so open it once and use it for many pictures. Close it with `ocrClose`. Two engines are independent of each other, and both can recognize at once in the background.

```
put ocrOpen(tFolder, "eng", empty) into sOCR
get ocrSetImageFile(sOCR, tReceiptPhoto)
put ocrText(sOCR) into field "text"
```

### `ocrClose`

`ocrClose(in pEngine as Integer) returns nothing`

Closes an engine.

- pEngine: An engine handle from `ocrOpen`.

A recognition still running on it is cancelled first, and a PDF it began is finished, so the file is whole. Closing a handle that is not open does nothing. Call `ocrCloseAll` when your stack closes.

### `ocrCloseAll`

`ocrCloseAll() returns Integer`

Closes every open engine.

Returns: How many engines were open.

```
on closeStack
get ocrCloseAll()
end closeStack
```

### `ocrOpenCount`

`ocrOpenCount() returns Integer`

Returns how many engines are open.

Returns: The number of open engine handles.

### `ocrIsOpen`

`ocrIsOpen(in pEngine as Integer) returns Boolean`

Says whether an engine handle is open.

- pEngine: An engine handle.

Returns: True if it is open.

### `ocrLanguages`

`ocrLanguages(in pEngine as Integer) returns String`

Returns the languages an engine loaded.

- pEngine: An engine handle from `ocrOpen`.

Returns: The language codes, one a line.

### `ocrSetVariable`

`ocrSetVariable(in pEngine as Integer, in pName as String, in pValue as String) returns Boolean`

Sets one of Tesseract's parameters on an engine.

- pEngine: An engine handle from `ocrOpen`.
- pName: The parameter, such as tessedit_char_whitelist.
- pValue: Its value, as text.

Returns: True if it was set; false for a name Tesseract does not have, or one only opening reads (give that to `ocrOpen`).

It applies to the next recognition. Tesseract has hundreds of parameters; its documentation lists them.

```
-- read only digits, a point and a comma
get ocrSetVariable(sOCR, "tessedit_char_whitelist", "0123456789.,")
```

### `ocrGetVariable`

`ocrGetVariable(in pEngine as Integer, in pName as String) returns String`

Returns one of Tesseract's parameters on an engine.

- pEngine: An engine handle from `ocrOpen`.
- pName: The parameter's name.

Returns: Its value as text, or empty for a name Tesseract does not have.

### `ocrSetPageMode`

`ocrSetPageMode(in pEngine as Integer, in pMode as Integer) returns Boolean`

Sets how the engine finds text on the page.

- pEngine: An engine handle from `ocrOpen`.
- pMode: Tesseract's page segmentation mode: 3 finds the blocks of a page by itself (the default), 4 reads one column of lines, 6 one block, 7 one line, 8 one word, 10 one character, 11 scattered text in no order, 12 the same with the page's orientation guessed, 13 a raw line. 1, 5 and 9 are the same as 3, 6 and 8 with orientation; 0 and 2 need Tesseract's legacy engine, which is not built in.

Returns: True if it was set.

A receipt or a page reads well in 3; one line of text cut out of a picture (a total, a serial number) reads better in 7.

### `ocrPageMode`

`ocrPageMode(in pEngine as Integer) returns Integer`

Returns the engine's page segmentation mode.

- pEngine: An engine handle from `ocrOpen`.

Returns: The mode (see `ocrSetPageMode`), or -1 for a handle that is not open.

## The picture

### `ocrSetImage`

`ocrSetImage(in pEngine as Integer, in pPixels as Data, in pWidth as Integer, in pHeight as Integer, in pFormat as Integer) returns Boolean`

Gives the engine a picture's pixels to read.

- pEngine: An engine handle from `ocrOpen`.
- pPixels: The pixels, row by row, with nothing between rows. The imageData of an image is format 0 as it is.
- pWidth: The picture's width in pixels.
- pHeight: Its height in pixels.
- pFormat: 0 for an image's imageData (4 bytes a pixel: one unused, then red, green, blue), 1 for gray (1 byte), 2 for RGB (3 bytes), 3 for RGBA (4 bytes; the alpha is ignored).

Returns: True if the engine took it; false if the number of bytes does not match the size and format.

This is how a picture already in your stack is read: an image control, a photo the camera took, or a PDF page pdfxt drew. The engine copies the pixels. A picture with no resolution is taken as 300 pixels an inch; say otherwise with `ocrSetResolution`.

```
get ocrSetImage(sOCR, the imageData of image "scan", the width of image "scan", the height of image "scan", 0)
put ocrText(sOCR) into field "text"
```

### `ocrSetImageFile`

`ocrSetImageFile(in pEngine as Integer, in pPath as String) returns Boolean`

Gives the engine a picture file to read.

- pEngine: An engine handle from `ocrOpen`.
- pPath: A PNG, JPEG, BMP or PNM file.

Returns: True if the file was read; false (and the reason) otherwise.

The file's own resolution is used when it records one. TIFF, GIF and WebP files are not read: open them in an image control and use `ocrSetImage`, or convert them.

```
answer file "Choose a scan"
if it is not empty then
get ocrSetImageFile(sOCR, it)
put ocrText(sOCR) into field "text"
end if
```

### `ocrSetImageBytes`

`ocrSetImageBytes(in pEngine as Integer, in pData as Data) returns Boolean`

Gives the engine a picture file's bytes to read.

- pEngine: An engine handle from `ocrOpen`.
- pData: The whole file, as binary data: a PNG, JPEG, BMP or PNM.

Returns: True if the bytes were read as a picture.

The same as `ocrSetImageFile`, for a picture you have in memory (downloaded, or read from a database).

```
get ocrSetImageBytes(sOCR, URL ("binfile:" & tPath))
```

### `ocrImageWidth`

`ocrImageWidth(in pEngine as Integer) returns Integer`

Returns the width of the engine's picture.

- pEngine: An engine handle from `ocrOpen`.

Returns: The width in pixels, or 0 with no picture.

### `ocrImageHeight`

`ocrImageHeight(in pEngine as Integer) returns Integer`

Returns the height of the engine's picture.

- pEngine: An engine handle from `ocrOpen`.

Returns: The height in pixels, or 0 with no picture.

### `ocrSetResolution`

`ocrSetResolution(in pEngine as Integer, in pPPI as Integer) returns Boolean`

Tells the engine the picture's resolution.

- pEngine: An engine handle from `ocrOpen`.
- pPPI: Pixels an inch, 30 to 2400.

Returns: True if it was set.

Tesseract judges the size of text by it, and a PDF made with `ocrPDFAddPage` takes its page size from it. A file's own is used when it has one; otherwise 300 is assumed. Set it after the picture.

### `ocrSetRectangle`

`ocrSetRectangle(in pEngine as Integer, in pLeft as Integer, in pTop as Integer, in pWidth as Integer, in pHeight as Integer) returns Boolean`

Reads only a part of the picture.

- pEngine: An engine handle from `ocrOpen`.
- pLeft: The part's left edge, in pixels from the picture's left.
- pTop: Its top edge, in pixels from the picture's top.
- pWidth: Its width in pixels (0 with a height of 0: the whole picture again).
- pHeight: Its height in pixels.

Returns: True if it was set; false for a part outside the picture.

Useful when you know where a value is, as on a form. Giving the engine a new picture forgets it.

```
-- the total, at the bottom of the receipt
get ocrSetRectangle(sOCR, 0, ocrImageHeight(sOCR) - 120, ocrImageWidth(sOCR), 120)
put ocrText(sOCR) into tTotal
```

## Recognition

### `ocrRecognize`

`ocrRecognize(in pEngine as Integer) returns Boolean`

Reads the picture now.

- pEngine: An engine handle from `ocrOpen`.

Returns: True if it was read.

Your stack waits while it runs: about a second for a receipt, several for a dense page. `ocrRecognizeStart` reads in the background instead. You need not call either: `ocrText` and the other results read the picture on first ask.

### `ocrRecognizeStart`

`ocrRecognizeStart(in pEngine as Integer) returns Boolean`

Starts reading the picture in the background.

- pEngine: An engine handle from `ocrOpen`.

Returns: True if it started.

Your stack stays responsive. Step it from a timer with `ocrRecognizeStep` until it answers 1 or -1; meanwhile every other call on this engine is refused as busy (a second engine is free). Nothing is ever sent to your stack: you ask.

```
get ocrRecognizeStart(sOCR)
send "pollOCR" to me in 50 milliseconds
```

### `ocrRecognizeStep`

`ocrRecognizeStep(in pEngine as Integer, in pMilliseconds as Integer) returns Integer`

Waits a little for a background recognition and says how it stands.

- pEngine: An engine handle from `ocrOpen`.
- pMilliseconds: How long to wait for it to finish, 0 to 1000.

Returns: 0 while it runs, 1 once it has finished (the text is ready), or -1 if it failed or was cancelled (`ocrLastError` says which) or none was started.

### `ocrRecognizeProgress`

`ocrRecognizeProgress(in pEngine as Integer) returns Integer`

Returns how far a background recognition has come.

- pEngine: An engine handle from `ocrOpen`.

Returns: 0 to 100 (Tesseract counts in steps, so it jumps), 100 once the picture has been read, or -1 if none is running and the picture has not been read.

### `ocrRecognizeCancel`

`ocrRecognizeCancel(in pEngine as Integer) returns nothing`

Stops a background recognition.

- pEngine: An engine handle from `ocrOpen`.

It stops at Tesseract's next check, between words; the next `ocrRecognizeStep` answers -1.

## The results

### `ocrText`

`ocrText(in pEngine as Integer) returns String`

Returns the text read from the picture.

- pEngine: An engine handle from `ocrOpen`.

Returns: The text, as lines; a blank line between blocks. Empty if there is no picture or it could not be read.

```
get ocrSetImageFile(sOCR, tPath)
put ocrText(sOCR) into field "text"
```

### `ocrHOCR`

`ocrHOCR(in pEngine as Integer, in pPage as Integer) returns String`

Returns the text read from the picture as hOCR.

- pEngine: An engine handle from `ocrOpen`.
- pPage: The page number written into it (1 for the first).

Returns: hOCR: HTML with every block, line and word in its own element, with its box and confidence in the title attribute.

### `ocrTSV`

`ocrTSV(in pEngine as Integer, in pPage as Integer) returns String`

Returns the text read from the picture as Tesseract's TSV table.

- pEngine: An engine handle from `ocrOpen`.
- pPage: The page number written into it (1 for the first).

Returns: One line an item (page, block, paragraph, line, word), tab-delimited: level, page, block, paragraph, line and word numbers, left, top, width, height, confidence and text.

### `ocrALTO`

`ocrALTO(in pEngine as Integer, in pPage as Integer) returns String`

Returns the text read from the picture as ALTO XML.

- pEngine: An engine handle from `ocrOpen`.
- pPage: The page number written into it (1 for the first).

Returns: ALTO XML, the format libraries and archives keep scanned text in.

### `ocrMeanConfidence`

`ocrMeanConfidence(in pEngine as Integer) returns Integer`

Returns how sure the engine is of the text, on average.

- pEngine: An engine handle from `ocrOpen`.

Returns: 0 to 100, the mean of the words' confidences, or -1 with no picture.

Below about 60 the text is likely to be wrong: a blurred or skewed photo, a picture too small (text should be 20 pixels high or more), or the wrong language.

### `ocrItems`

`ocrItems(in pEngine as Integer, in pLevel as Integer) returns String`

Returns the words (or lines, characters...) read, each with its confidence and place.

- pEngine: An engine handle from `ocrOpen`.
- pLevel: 1 for blocks, 2 for paragraphs, 3 for lines, 4 for words, 5 for characters.

Returns: One line an item, tab-delimited: its text, its confidence (0 to 100), and its box as left, top, right and bottom in the picture's pixels. A tab or return inside the text is a space.

With the boxes you can draw over the picture where each word is, or pick the value to the right of a label (the number beside TOTAL).

```
set the itemDelimiter to tab
repeat for each line tLine in ocrItems(sOCR, 4)
if item 2 of tLine < 60 then put item 1 of tLine & return after tUnsure
end repeat
```

## Searchable PDF

### `ocrPDFBegin`

`ocrPDFBegin(in pEngine as Integer, in pPath as String, in pTitle as String, in pTextOnly as Boolean) returns Boolean`

Begins a searchable PDF.

- pEngine: An engine handle from `ocrOpen`.
- pPath: The PDF file to write; it must end in .pdf.
- pTitle: The document's title, or empty.
- pTextOnly: False for pages that show the picture with its text laid invisibly over it; true for pages that hold the text layer alone (to lay over the pages of another copy of the document).

Returns: True if the file was begun.

Each `ocrPDFAddPage` adds the engine's picture as a page, its text recognized and laid over it, so the PDF can be searched and its text copied, as from a scanner's "searchable PDF". A page's size comes from the picture's resolution. Finish with `ocrPDFEnd`.

```
get ocrPDFBegin(sOCR, tFolder & "/scan.pdf", "Scanned letter", false)
repeat for each line tPage in tPageFiles
get ocrSetImageFile(sOCR, tPage)
get ocrPDFAddPage(sOCR)
end repeat
get ocrPDFEnd(sOCR)
```

### `ocrPDFAddPage`

`ocrPDFAddPage(in pEngine as Integer) returns Integer`

Adds the engine's picture, with its text, as the PDF's next page.

- pEngine: An engine handle from `ocrOpen`.

Returns: The page's number (1 for the first), or 0 if it could not be added.

The picture is read first if it has not been. A JPEG file given by `ocrSetImageFile` goes in as it is; other pictures are compressed as JPEG (colour or gray) or losslessly (a few colours).

### `ocrPDFEnd`

`ocrPDFEnd(in pEngine as Integer) returns Boolean`

Finishes the PDF and closes its file.

- pEngine: An engine handle from `ocrOpen`.

Returns: True if the file was finished.
