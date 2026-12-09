script "docxt"
-- docxt.livecodescript - the docxt library: Word .docx templates filled in
-- from script, one document or a whole mail merge.
--
-- docxt is PURE LiveCodeScript, with no native library: a .docx is a zip of
-- XML parts, and everything here is the engine's own compress, decompress,
-- textEncode and chunk expressions. So it runs wherever an xTalk engine runs
-- (OpenXTalk, HyperXTalk and LiveCode Community 9, on every desktop, on
-- Android and iOS, and in a browser), and nothing has to be built, signed or
-- committed per platform.
--
-- WHAT IT DOES. A person makes a template in Word (or LibreOffice, or
-- Google Docs exported as .docx) with tags in double braces:
--     Dear {{name}},             a value
--     {{#items}} ... {{/items}}  a section: repeated once per element of a
--                                list, shown once for anything else that
--                                is not empty or "false"
--     {{^paid}} ... {{/paid}}    an inverted section: shown only when the
--                                value is empty, "false" or an empty list
--     {{! a note }}              a comment, which disappears
-- and Word's own mail merge fields (Mailings > Insert Merge Field) are read
-- as tags of the same name. A script fills it from an array:
--     put docxOpen(tTemplate) into tDoc
--     get docxFill(tDoc, tCustomer)
--     get docxSave(tDoc, tOutPath)
--
-- WHY IT IS SHAPED LIKE THIS (each paid for by a real template):
--  * Word cuts text into runs wherever formatting, a spelling mark or a
--    revision mark changes, so "{{name}}" typed in one go is often three
--    runs. Before anything else, every paragraph's text is read across its
--    runs and each tag is gathered into the run where it starts (the other
--    runs lose its characters, never their formatting): dxNormalize.
--  * A section's SCOPE comes from where its two tags sit, not from a
--    keyword: both in one paragraph repeats the text between them; in two
--    cells of one table row repeats the row; in two rows repeats those
--    rows; in two paragraphs repeats the paragraphs. A row or paragraph that
--    holds nothing but a section tag is dropped from the result, so a
--    template can give each tag a line of its own. dxPlan.
--  * The XML is never parsed into a tree. It is walked once per pass as a
--    run of "<"-separated chunks (repeat for each item, the one O(n) way to
--    walk a long string in script), and everything is cut and joined by
--    position. A tag's place is fixed before anything moves.
--  * A result must open in Word, so a table left with no rows is removed
--    and a cell left with no paragraph gets an empty one (dxRepair): Word
--    calls either "unreadable content".
--  * Nothing here throws to the caller. A public handler that fails returns
--    0, false or empty, and docxLastError() says why.
--
-- STATUS: run on OXT-Beyond's Linux engine by tests/engine-selftest, whose
-- results tools/verify-output.py reads with Python's zipfile and XML parser
-- (a reader that shares no code with this file). Everything else is
-- verified statically; needs an OXT pass.
--
-- Conventions: public handlers docxPascalCase, private ones dx...; locals
-- t..., parameters p..., script locals s..., constants k...

constant kDxVersion = "0.1.1"
-- Where a merge renumbers the drawings of its records from (a drawing's
-- wp:docPr id must be unique in the document, and a header's are small).
constant kDxDocPrBase = 1000000

local sDxDocs        -- [handle] -> one open document (see dxReadZip)
local sDxNext        -- the last handle given out; never reused
local sDxError       -- the reason the last failing call gave

-- The render state, set by dxFillPart for the length of one fill: the plan
-- being rendered, its XML, the context stack and the names not found.
local sDxR, sDxXml, sDxCtx, sDxDepth, sDxMissing

-- ==========================================================================
-- Version and errors.
-- ==========================================================================

/**
Title: docxt
Author: xTalk Suite contributors
Description:
docxt fills in Word documents from your stack. Make a template in Word
with tags in double braces where the words should go, such as
{{customer}} or {{total}}, and docxt writes a new .docx with your values
in their place, keeping every font, table, picture, header and footer of
the template. It also reads the mail merge fields Word puts in a document
(Mailings, Insert Merge Field).

Open a template with <docxOpen>, fill it with <docxFill> from an array,
and save the result with <docxSave>. A section, {{#items}} ... {{/items}},
repeats for each element of a list, so a table row becomes one row per
invoice line; {{^items}} ... {{/items}} shows only when the list is empty.
<docxFillAll> makes one document of many records, a page each, for
letters to print. <docxFields> lists the tags a template has, and
<docxText> reads a document's words.

docxt is written in script and needs no other file, so it works on every
platform the engine runs on. Nothing here stops your script with an error:
a call that fails returns 0, false or empty, and <docxLastError> says why.

Tags: Documents, Word, Mail merge
*/

/**
Summary: Returns the docxt name and version.

Returns: The text "docxt" followed by a space and the version number.

Example:
put docxVersion() into field "Version"

Description:
Use <docxVersion> to check that the library is loaded and which version
your stack is using.
*/
function docxVersion
   return "docxt" && kDxVersion
end docxVersion

/**
Summary: Returns why the last docxt call that failed did not succeed.

Returns: A sentence, or empty when nothing has failed yet.

Example:
if not docxSave(tDoc, tPath) then answer docxLastError()

Description:
No docxt call stops your script with an error. A call that fails returns
0, false or empty, and records the reason, which <docxLastError> returns
until the next call fails. Read it straight after the call that failed.
*/
function docxLastError
   return sDxError
end docxLastError

-- Every public handler runs its work inside try and hands what it caught to
-- this: a reason this file threw ("DX:" and a sentence) is kept as it is;
-- anything else is the engine's, and its first line is the most a person
-- can use.
private command dxFailed pError
   if char 1 to 3 of pError is "DX:" then
      put char 4 to -1 of pError into sDxError
   else
      put "an unexpected error in docxt:" && line 1 of pError into sDxError
   end if
end dxFailed

-- ==========================================================================
-- Opening and closing.
-- ==========================================================================

/**
Summary: Opens a Word document or template file and returns a handle to it.

pPath: The full path of a .docx, .docm, .dotx or .dotm file.

Returns: A document handle, a whole number above 0, or 0 if the file could
not be opened, when <docxLastError> says why.

Example:
put docxOpen(specialFolderPath("documents") & "/Invoice template.docx") into tDoc
if tDoc is 0 then answer docxLastError()

Description:
The whole file is read into memory, so the file itself is not held open
and you can save over it. Close the handle with <docxClose> when you are
done with it.
*/
function docxOpen pPath
   local tError
   local tData
   try
      if pPath is empty or there is not a file pPath then
         throw "DX:there is no file at" && quote & pPath & quote
      end if
      put URL ("binfile:" & pPath) into tData
      if the result is not empty then
         throw "DX:the file could not be read:" && the result
      end if
      return dxOpenBytes(tData)
   catch tError
      dxFailed tError
      return 0
   end try
end docxOpen

/**
Summary: Opens a Word document held in a variable and returns a handle to it.

pData: The bytes of a .docx file, such as URL "binfile:..." gives, or a
download.

Returns: A document handle, or 0 if the bytes are not a Word document,
when <docxLastError> says why.

Example:
put docxOpenData(URL ("binfile:" & tPath)) into tDoc

Description:
Use <docxOpenData> for a template your stack keeps in a custom property
or receives over the network, so it never has to be a file.
*/
function docxOpenData pData
   local tError
   try
      return dxOpenBytes(pData)
   catch tError
      dxFailed tError
      return 0
   end try
end docxOpenData

/**
Summary: Closes a document and frees its memory.

pDocument: A document handle from <docxOpen> or <docxOpenData>.

Returns: true, or false if the handle was not open.

Example:
get docxClose(tDoc)

Description:
Closing a handle twice, or a handle of 0, does no harm.
*/
function docxClose pDocument
   if not dxIsOpen(pDocument) then
      put "no document is open with handle" && pDocument into sDxError
      return false
   end if
   delete variable sDxDocs[pDocument]
   return true
end docxClose

/**
Summary: Closes every open document.

Returns: How many documents were closed.

Example:
put docxCloseAll() into tClosed

Description:
Call <docxCloseAll> in your stack's closeStack handler, so no document
is left in memory.
*/
function docxCloseAll
   local tCount
   put the number of lines of (the keys of sDxDocs) into tCount
   put empty into sDxDocs
   return tCount
end docxCloseAll

private function dxIsOpen pDocument
   if pDocument is not an integer or pDocument < 1 then
      return false
   end if
   return pDocument is among the lines of (the keys of sDxDocs)
end dxIsOpen

private command dxNeedOpen pDocument
   if not dxIsOpen(pDocument) then
      throw "DX:no document is open with handle" && pDocument
   end if
end dxNeedOpen

-- Reads the zip, finds the Word parts through [Content_Types].xml, and
-- keeps the result under a new handle. Throws on anything that is not a
-- Word document.
private function dxOpenBytes pData
   local tDoc, tHandle
   if byteToNum(byte 1 of pData) is 208 and byteToNum(byte 2 of pData) is 207 then
      -- D0 CF: an OLE compound file. Word writes one for an old .doc and
      -- for a .docx with a password, and both look the same from outside.
      throw "DX:this is an old .doc file or a document with a password; save it from Word as a .docx without a password"
   end if
   put dxReadZip(pData) into tDoc
   dxFindParts tDoc
   add 1 to sDxNext
   put sDxNext into tHandle
   put tDoc into sDxDocs[tHandle]
   return tHandle
end dxOpenBytes

-- ==========================================================================
-- The zip container. A .docx is an ordinary zip: entries deflated or
-- stored, perhaps written with data descriptors. The engine's compress()
-- makes a gzip stream, which is a deflate stream between a 10-byte header
-- and an 8-byte trailer holding the CRC-32 and the size, so it gives both
-- halves of a zip entry; decompress() reads a deflate stream once it is
-- given that header and trailer back. (decompress does not check the CRC:
-- OBSERVED on OXT-Beyond's Linux engine, 2026-11-30, so a damaged entry is
-- caught only if its deflate stream breaks.)
-- ==========================================================================

private function dxU16 pData, pAt
   return byteToNum(byte pAt of pData) + 256 * byteToNum(byte pAt + 1 of pData)
end dxU16

private function dxU32 pData, pAt
   return dxU16(pData, pAt) + 65536 * dxU16(pData, pAt + 2)
end dxU32

private function dxLe16 pNumber
   local tLow
   put pNumber mod 256 into tLow
   return numToByte(tLow) & numToByte((pNumber - tLow) / 256)
end dxLe16

private function dxLe32 pNumber
   local tLow
   put pNumber mod 65536 into tLow
   return dxLe16(tLow) & dxLe16((pNumber - tLow) / 65536)
end dxLe32

-- Is there the signature "PK" pThird pFourth at byte pAt? Compared as
-- numbers: `is` compares text without regard to case.
private function dxSig pData, pAt, pThird, pFourth
   if byteToNum(byte pAt of pData) is not 80 then return false
   if byteToNum(byte pAt + 1 of pData) is not 75 then return false
   if byteToNum(byte pAt + 2 of pData) is not pThird then return false
   return byteToNum(byte pAt + 3 of pData) is pFourth
end dxSig

private function dxReadZip pData
   local tLen, tAt, tStop, tCount, tCdAt, tI, tN, tExtra, tComment
   local tFlags, tMethod, tLocal, tDataAt, tDoc, tName
   put the number of bytes of pData into tLen
   if tLen < 22 then
      throw "DX:this is not a Word document (it is too short to be a .docx)"
   end if
   -- The end of central directory record is the last 22 bytes unless the
   -- zip has a comment, which can be up to 65535 bytes long.
   put tLen - 21 into tAt
   put max(1, tLen - 21 - 65535) into tStop
   repeat while tAt >= tStop
      if dxSig(pData, tAt, 5, 6) then exit repeat
      subtract 1 from tAt
   end repeat
   if tAt < tStop then
      throw "DX:this is not a Word document (it is not a zip file)"
   end if
   put dxU16(pData, tAt + 10) into tCount
   put dxU32(pData, tAt + 16) into tCdAt
   if tCount is 65535 or tCdAt is 4294967295 then
      throw "DX:this file is a ZIP64 archive, which docxt does not read"
   end if
   put tCdAt + 1 into tAt
   repeat with tI = 1 to tCount
      if not dxSig(pData, tAt, 1, 2) then
         throw "DX:the file's zip directory is damaged (entry" && tI && "of" && tCount & ")"
      end if
      put dxU16(pData, tAt + 8) into tFlags
      put dxU16(pData, tAt + 10) into tMethod
      put dxU16(pData, tAt + 28) into tN
      put dxU16(pData, tAt + 30) into tExtra
      put dxU16(pData, tAt + 32) into tComment
      put byte tAt + 46 to tAt + 45 + tN of pData into tName
      if (tFlags bitAnd 1) is not 0 then
         throw "DX:the file's entries are encrypted"
      end if
      put tName into tDoc["e"][tI]["name"]
      put tFlags bitAnd 2048 into tDoc["e"][tI]["flags"]
      put tMethod into tDoc["e"][tI]["method"]
      put dxU16(pData, tAt + 12) into tDoc["e"][tI]["time"]
      put dxU16(pData, tAt + 14) into tDoc["e"][tI]["date"]
      put byte tAt + 16 to tAt + 19 of pData into tDoc["e"][tI]["crc"]
      put dxU32(pData, tAt + 20) into tDoc["e"][tI]["csize"]
      put dxU32(pData, tAt + 24) into tDoc["e"][tI]["usize"]
      put dxU32(pData, tAt + 42) + 1 into tLocal
      if not dxSig(pData, tLocal, 3, 4) then
         throw "DX:the file's zip entry" && quote & tName & quote && "is damaged"
      end if
      -- The local header's own name and extra lengths: they may differ from
      -- the central directory's, and the data starts after THESE.
      put tLocal + 30 + dxU16(pData, tLocal + 26) + dxU16(pData, tLocal + 28) into tDataAt
      put byte tDataAt to tDataAt + tDoc["e"][tI]["csize"] - 1 of pData into tDoc["e"][tI]["data"]
      put tI into tDoc["index"][tName]
      put tAt + 46 + tN + tExtra + tComment into tAt
   end repeat
   put tCount into tDoc["count"]
   return tDoc
end dxReadZip

-- The bytes of entry pI, inflated.
private function dxEntryBytes @pDoc, pIndex
   local tHeader
   if pDoc["e"][pIndex]["method"] is 0 then
      return pDoc["e"][pIndex]["data"]
   end if
   if pDoc["e"][pIndex]["method"] is not 8 then
      throw "DX:the part" && quote & pDoc["e"][pIndex]["name"] & quote && "is compressed in a way docxt does not read (method" && pDoc["e"][pIndex]["method"] & ")"
   end if
   -- A gzip header (deflate, no name, no time, unknown system), the entry's
   -- deflate stream, and its CRC-32 and size, both little-endian, as the
   -- zip's directory holds them.
   put numToByte(31) & numToByte(139) & numToByte(8) & numToByte(0) & numToByte(0) & numToByte(0) & numToByte(0) & numToByte(0) & numToByte(0) & numToByte(255) into tHeader
   return decompress(tHeader & pDoc["e"][pIndex]["data"] & pDoc["e"][pIndex]["crc"] & dxLe32(pDoc["e"][pIndex]["usize"]))
end dxEntryBytes

-- The text of the entry named pName (UTF-8, as every part of a .docx is),
-- or empty if there is no such entry.
private function dxEntryText @pDoc, pName
   if pName is not among the lines of (the keys of pDoc["index"]) then
      return empty
   end if
   return textDecode(dxEntryBytes(pDoc, pDoc["index"][pName]), "UTF-8")
end dxEntryText

-- One entry deflated by the engine: its deflate stream into pRaw, its CRC
-- into pCrc. compress() writes a bare gzip header (OBSERVED: flags 0), but
-- the optional fields are skipped here anyway rather than assumed absent.
private command dxDeflate pBytes, @pRaw, @pCrc
   local tZ, tFlags, tAt
   put compress(pBytes) into tZ
   if byteToNum(byte 1 of tZ) is not 31 or byteToNum(byte 2 of tZ) is not 139 then
      throw "DX:the engine's compress did not write a gzip stream"
   end if
   put byteToNum(byte 4 of tZ) into tFlags
   put 11 into tAt
   if (tFlags bitAnd 4) is not 0 then
      put tAt + 2 + dxU16(tZ, tAt) into tAt
   end if
   if (tFlags bitAnd 8) is not 0 then
      repeat while byteToNum(byte tAt of tZ) is not 0
         add 1 to tAt
      end repeat
      add 1 to tAt
   end if
   if (tFlags bitAnd 16) is not 0 then
      repeat while byteToNum(byte tAt of tZ) is not 0
         add 1 to tAt
      end repeat
      add 1 to tAt
   end if
   if (tFlags bitAnd 2) is not 0 then
      add 2 to tAt
   end if
   put byte tAt to -9 of tZ into pRaw
   put byte -8 to -5 of tZ into pCrc
end dxDeflate

-- The document as a zip: every entry in its first order, each part a fill
-- changed deflated afresh, every other entry's bytes copied as they came.
private function dxWriteZip @pDoc
   local tOut, tDir, tI, tName, tFlags, tMethod, tCrc, tRaw, tUsize, tBytes
   local tTime, tDate, tAt, tCount
   put 0 into tAt
   put pDoc["count"] into tCount
   repeat with tI = 1 to tCount
      put pDoc["e"][tI]["name"] into tName
      put pDoc["e"][tI]["flags"] into tFlags
      put pDoc["e"][tI]["time"] into tTime
      put pDoc["e"][tI]["date"] into tDate
      if tName is among the lines of (the keys of pDoc["out"]) then
         put textEncode(pDoc["out"][tName], "UTF-8") into tBytes
         dxDeflate tBytes, tRaw, tCrc
         put 8 into tMethod
         put the number of bytes of tBytes into tUsize
      else
         put pDoc["e"][tI]["method"] into tMethod
         put pDoc["e"][tI]["crc"] into tCrc
         put pDoc["e"][tI]["data"] into tRaw
         put pDoc["e"][tI]["usize"] into tUsize
      end if
      -- Local header: the sizes are written here, so no data descriptor
      -- follows and bit 3 is never set.
      put numToByte(80) & numToByte(75) & numToByte(3) & numToByte(4) & dxLe16(20) & dxLe16(tFlags) & dxLe16(tMethod) & dxLe16(tTime) & dxLe16(tDate) & tCrc & dxLe32(the number of bytes of tRaw) & dxLe32(tUsize) & dxLe16(the number of bytes of tName) & dxLe16(0) & tName after tOut
      put numToByte(80) & numToByte(75) & numToByte(1) & numToByte(2) & dxLe16(20) & dxLe16(20) & dxLe16(tFlags) & dxLe16(tMethod) & dxLe16(tTime) & dxLe16(tDate) & tCrc & dxLe32(the number of bytes of tRaw) & dxLe32(tUsize) & dxLe16(the number of bytes of tName) & dxLe16(0) & dxLe16(0) & dxLe16(0) & dxLe16(0) & dxLe32(0) & dxLe32(tAt) & tName after tDir
      put tRaw after tOut
      put the number of bytes of tOut into tAt
   end repeat
   put tDir after tOut
   put numToByte(80) & numToByte(75) & numToByte(5) & numToByte(6) & dxLe16(0) & dxLe16(0) & dxLe16(tCount) & dxLe16(tCount) & dxLe32(the number of bytes of tDir) & dxLe32(tAt) & dxLe16(0) after tOut
   return tOut
end dxWriteZip

-- The Word parts, from [Content_Types].xml: the main document first, then
-- its headers, footers, footnotes and endnotes, in the order listed. The
-- main part is not assumed to be word/document.xml: the content type says
-- which part it is.
private command dxFindParts @pDoc
   local tTypes, tSkip, tAt, tTag, tEnd, tPart, tType, tMain, tOthers
   put dxEntryText(pDoc, "[Content_Types].xml") into tTypes
   if tTypes is empty then
      throw "DX:this is not a Word document (it has no [Content_Types].xml)"
   end if
   put 0 into tSkip
   repeat
      put offset("<Override ", tTypes, tSkip) into tAt
      if tAt is 0 then exit repeat
      add tAt to tSkip
      put offset(">", tTypes, tSkip) into tEnd
      put char tSkip to tSkip + tEnd of tTypes into tTag
      put dxAttr(tTag, "PartName") into tPart
      put dxAttr(tTag, "ContentType") into tType
      if char 1 of tPart is "/" then delete char 1 of tPart
      if tType ends with "main+xml" and ("wordprocessingml" is in tType or "ms-word" is in tType) then
         put tPart into tMain
         put tType into pDoc["mainType"]
      else if tType ends with "wordprocessingml.header+xml" or tType ends with "wordprocessingml.footer+xml" or tType ends with "wordprocessingml.footnotes+xml" or tType ends with "wordprocessingml.endnotes+xml" then
         put tPart & return after tOthers
      else if tType ends with "wordprocessingml.settings+xml" then
         put tPart into pDoc["settings"]
      end if
   end repeat
   if tMain is empty then
      throw "DX:this is not a Word document (it has no main document part)"
   end if
   if tMain is not among the lines of (the keys of pDoc["index"]) then
      throw "DX:the document's main part" && quote & tMain & quote && "is missing"
   end if
   put tMain into pDoc["main"]
   put tMain & return & tOthers into pDoc["parts"]
   if last char of pDoc["parts"] is return then delete last char of pDoc["parts"]
end dxFindParts

-- The value of attribute pName in a tag's text, or empty. Raw: entities
-- are left as written.
private function dxAttr pTag, pName
   local tAt, tFrom, tEnd
   put offset(" " & pName & "=" & quote, pTag) into tAt
   if tAt is 0 then return empty
   put tAt + the length of pName + 3 into tFrom
   put offset(quote, pTag, tFrom - 1) into tEnd
   if tEnd is 0 then return empty
   return char tFrom to tFrom + tEnd - 2 of pTag
end dxAttr

-- ==========================================================================
-- Reading XML. Text in a part is escaped; these turn it into what a person
-- typed and back.
-- ==========================================================================

private function dxUnescape pText
   local tAt, tEnd, tRef, tCode
   if "&" is not in pText then return pText
   replace "&lt;" with "<" in pText
   replace "&gt;" with ">" in pText
   replace "&quot;" with quote in pText
   replace "&apos;" with "'" in pText
   repeat
      put offset("&#", pText) into tAt
      if tAt is 0 then exit repeat
      put offset(";", pText, tAt) into tEnd
      if tEnd is 0 or tEnd > 9 then exit repeat
      put char tAt + 2 to tAt + tEnd - 1 of pText into tRef
      if char 1 of tRef is "x" then
         put baseConvert(char 2 to -1 of tRef, 16, 10) into tCode
      else
         put tRef into tCode
      end if
      if tCode is not an integer then exit repeat
      put numToCodepoint(tCode) into char tAt to tAt + tEnd of pText
   end repeat
   replace "&amp;" with "&" in pText
   return pText
end dxUnescape

private function dxEscape pText
   replace "&" with "&amp;" in pText
   replace "<" with "&lt;" in pText
   replace ">" with "&gt;" in pText
   return pText
end dxEscape

-- Where a tag's head ends in a chunk (the chunk is the text after one "<"):
-- the first ">" that is not inside a quoted attribute value. XML lets a
-- value hold ">" unescaped (a field instruction "IF a > b" may), and a
-- split there would read the rest of the tag as text.
private function dxTagEnd pChunk
   local tGt, tHead, tQuotes, tOdd, tNext
   put offset(">", pChunk) into tGt
   if tGt is 0 then return 0
   if quote is not in char 1 to tGt of pChunk then return tGt
   repeat
      put char 1 to tGt - 1 of pChunk into tHead
      put the length of tHead into tQuotes
      replace quote with empty in tHead
      put tQuotes - the length of tHead into tQuotes
      put tQuotes mod 2 into tOdd
      if tOdd is 0 then return tGt
      put offset(">", pChunk, tGt) into tNext
      if tNext is 0 then return 0
      add tNext to tGt
   end repeat
end dxTagEnd

-- Is pValue one of the comma-separated pList? Its own handler, so the
-- comma is the delimiter even inside a walk that set it to "<" (the item
-- delimiter is local to the handler that sets it: engine note 2.3).
private function dxOneOf pValue, pList
   return pValue is among the items of pList
end dxOneOf

-- The element name of a closing tag's head ("/w:p"). (Not `word 1 of
-- char 2 to -1 of`: a chunk must name the larger unit first, and the
-- engine refuses to compile a word of a char range.)
private function dxCloseName pHead
   delete char 1 of pHead
   return word 1 of pHead
end dxCloseName

-- The element name of a tag head ("w:p w:rsidR=..." or "w:br/"), without
-- a trailing "/".
private function dxTagName pHead
   local tName
   put word 1 of pHead into tName
   if last char of tName is "/" then delete last char of tName
   return tName
end dxTagName

-- ==========================================================================
-- Word's own mail merge fields become tags. A MERGEFIELD is either one
-- element, <w:fldSimple w:instr=" MERGEFIELD Name ">, or a "complex field":
-- runs holding a fldChar begin, the instruction in instrText (often cut
-- across runs), a fldChar separate, the shown result and a fldChar end.
-- Each plain MERGEFIELD becomes one run with {{Name}}, in the formatting of
-- the result Word showed. A field inside another field (a MERGEFIELD in an
-- IF) is left as it is: it is the outer field's instruction, not text.
-- ==========================================================================

private function dxMergeName pInstr
   local tName
   put dxUnescape(pInstr) into pInstr
   replace tab with space in pInstr
   if word 1 of pInstr is not "MERGEFIELD" then return empty
   put word 2 to -1 of pInstr into pInstr
   if char 1 of pInstr is quote then
      delete char 1 of pInstr
      put char 1 to offset(quote, pInstr) - 1 of pInstr into tName
   else
      put word 1 of pInstr into tName
   end if
   if "{" is in tName or "}" is in tName then return empty
   return tName
end dxMergeName

-- The attribute that keeps a w:t's spaces, which every w:t this library
-- writes or touches carries. (A function, not a constant: a script literal
-- cannot hold a quote.)
private function dxPreserve
   return " xml:space=" & quote & "preserve" & quote
end dxPreserve

-- The paragraph that ends a page between two records of a merge.
private function dxPageBreak
   return "<w:p><w:r><w:br w:type=" & quote & "page" & quote & "/></w:r></w:p>"
end dxPageBreak

private function dxMergeRun pRunProps, pName
   return "<w:r>" & pRunProps & "<w:t" & dxPreserve() & ">{{" & dxEscape(pName) & "}}</w:t></w:r>"
end dxMergeRun

private function dxMergeFields pXml
   local tChunk, tLt, tGt, tHead, tName, tSelf, tFirst, tEnd, tK, tOut, tPos
   local tInRun, tRunStart, tRunProps, tPropsAt, tPropsDepth
   local tDepth, tFieldStart, tFieldInstr, tFieldProps, tFieldSeen, tFieldOk, tPhase, tPending
   local tSimpleStart, tSimpleInstr, tSimpleProps, tSimpleSeen
   local tRepStart, tRepEnd, tRepXml, tRepCount, tType
   if "MERGEFIELD" is not in pXml then return pXml
   replace "&#10;" with empty in pXml
   put 0 into tRepCount
   put 0 into tDepth
   put 0 into tSimpleStart
   put false into tInRun
   put 0 into tPropsDepth
   put true into tFirst
   put 0 into tLt
   set the itemDelimiter to "<"
   repeat for each item tChunk in pXml
      if tFirst then
         put false into tFirst
         put the length of tChunk + 1 into tLt
         next repeat
      end if
      put dxTagEnd(tChunk) into tGt
      if tGt is 0 then return pXml
      put char 1 to tGt - 1 of tChunk into tHead
      put tLt + tGt + 1 into tEnd
      if char 1 of tHead is "/" then
         put dxCloseName(tHead) into tName
         if tName is "w:r" then
            put false into tInRun
            if tPending then
               add 1 to tRepCount
               put tFieldStart into tRepStart[tRepCount]
               put tEnd into tRepEnd[tRepCount]
               put dxMergeRun(tFieldProps, dxMergeName(tFieldInstr)) into tRepXml[tRepCount]
               put false into tPending
            end if
         else if tName is "w:rPr" and tInRun then
            subtract 1 from tPropsDepth
            if tPropsDepth is 0 then
               put char tPropsAt to tEnd - 1 of pXml into tRunProps
            end if
         else if tName is "w:p" and tDepth > 0 then
            put false into tFieldOk
         else if tName is "w:fldSimple" and tSimpleStart > 0 then
            if dxMergeName(tSimpleInstr) is not empty then
               add 1 to tRepCount
               put tSimpleStart into tRepStart[tRepCount]
               put tEnd into tRepEnd[tRepCount]
               put dxMergeRun(tSimpleProps, dxMergeName(tSimpleInstr)) into tRepXml[tRepCount]
            end if
            put 0 into tSimpleStart
         end if
      else if char 1 of tHead is not "?" and char 1 of tHead is not "!" then
         put dxTagName(tHead) into tName
         put last char of tHead is "/" into tSelf
         switch tName
            case "w:r"
               if not tSelf then
                  put true into tInRun
                  put tLt into tRunStart
                  put empty into tRunProps
                  put 0 into tPropsDepth
               end if
               break
            case "w:rPr"
               if tInRun and not tSelf then
                  if tPropsDepth is 0 then put tLt into tPropsAt
                  add 1 to tPropsDepth
               end if
               break
            case "w:fldChar"
               put dxAttr(" " & tHead, "w:fldCharType") into tType
               if tType is "begin" then
                  if tDepth is 0 then
                     put tRunStart into tFieldStart
                     put empty into tFieldInstr
                     put tRunProps into tFieldProps
                     put false into tFieldSeen
                     put tInRun into tFieldOk
                     put "instr" into tPhase
                  else
                     put false into tFieldOk
                  end if
                  add 1 to tDepth
               else if tType is "separate" then
                  if tDepth is 1 then
                     put "result" into tPhase
                  end if
               else if tType is "end" and tDepth > 0 then
                  subtract 1 from tDepth
                  if tDepth is 0 and tFieldOk and tInRun and dxMergeName(tFieldInstr) is not empty then
                     put true into tPending
                  end if
               end if
               break
            case "w:instrText"
               if not tSelf and tDepth is 1 and tPhase is "instr" then
                  put char tGt + 1 to -1 of tChunk after tFieldInstr
               end if
               break
            case "w:t"
               if tDepth is 1 and tPhase is "result" and not tFieldSeen then
                  put tRunProps into tFieldProps
                  put true into tFieldSeen
               end if
               if tSimpleStart > 0 and not tSimpleSeen then
                  put tRunProps into tSimpleProps
                  put true into tSimpleSeen
               end if
               break
            case "w:fldSimple"
               if tSelf then
                  if dxMergeName(dxAttr(" " & tHead, "w:instr")) is not empty then
                     add 1 to tRepCount
                     put tLt into tRepStart[tRepCount]
                     put tEnd into tRepEnd[tRepCount]
                     put dxMergeRun(empty, dxMergeName(dxAttr(" " & tHead, "w:instr"))) into tRepXml[tRepCount]
                  end if
               else if tSimpleStart is 0 and tDepth is 0 then
                  put tLt into tSimpleStart
                  put dxAttr(" " & tHead, "w:instr") into tSimpleInstr
                  put empty into tSimpleProps
                  put false into tSimpleSeen
               end if
               break
         end switch
      end if
      add the length of tChunk + 1 to tLt
   end repeat
   set the itemDelimiter to comma
   if tRepCount is 0 then return pXml
   -- The replacements are in document order and never overlap (a field at
   -- depth 0 cannot hold another at depth 0), but a fldSimple inside a
   -- complex field's result would; anything that starts inside the last
   -- one kept is dropped.
   put 1 into tPos
   repeat with tK = 1 to tRepCount
      if tRepStart[tK] >= tPos then
         put char tPos to tRepStart[tK] - 1 of pXml & tRepXml[tK] after tOut
         put tRepEnd[tK] into tPos
      end if
   end repeat
   put char tPos to -1 of pXml after tOut
   return tOut
end dxMergeFields

-- ==========================================================================
-- Pass 1: every tag gathered into one run. For each paragraph, the text of
-- its w:t elements is joined; each "{{...}}" found in the joined text that
-- spans several w:t is moved whole into the first of them, and the others
-- lose its characters. Text elsewhere is not moved, so no formatting
-- changes but that of the tag itself, which takes its first run's.
-- ==========================================================================

private function dxNormalize pXml
   local tChunk, tLt, tGt, tHead, tName, tFirst, tParaCount, tDepth, tStack
   local tN, tNodeStart, tNodeLen, tNodeText, tParaNodes, tPara, tNodes, tJoined
   local tCum, tK, tFrom, tAt, tClose, tInner, tMatches, tM, tA, tB, tI, tJ, tNode
   local tChanged, tOut, tPos, tList
   replace "<w:t>" with "<w:t" & dxPreserve() & ">" in pXml
   -- One "{", not "{{": Word can cut a tag between its two opening braces,
   -- and then no "{{" is in the XML at all (review of PR 238, 2026-12-01:
   -- a template whose only tag was cut so filled nothing and said so).
   if "{" is not in pXml then return pXml
   put 0 into tParaCount
   put 0 into tDepth
   put 0 into tN
   put true into tFirst
   set the itemDelimiter to "<"
   repeat for each item tChunk in pXml
      if tFirst then
         put false into tFirst
         put the length of tChunk + 1 into tLt
         next repeat
      end if
      put dxTagEnd(tChunk) into tGt
      if tGt is 0 then
         throw "DX:a part of the document is not well-formed XML"
      end if
      put char 1 to tGt - 1 of tChunk into tHead
      if char 1 of tHead is "/" then
         if dxCloseName(tHead) is "w:p" and tDepth > 0 then
            subtract 1 from tDepth
         end if
      else if last char of tHead is not "/" then
         put dxTagName(tHead) into tName
         if tName is "w:p" then
            add 1 to tParaCount
            add 1 to tDepth
            put tParaCount into tStack[tDepth]
         else if tName is "w:t" and tDepth > 0 then
            add 1 to tN
            put tLt + tGt + 1 into tNodeStart[tN]
            put char tGt + 1 to -1 of tChunk into tNodeText[tN]
            put the length of tNodeText[tN] into tNodeLen[tN]
            put tN & comma after tParaNodes[tStack[tDepth]]
         end if
      end if
      add the length of tChunk + 1 to tLt
   end repeat
   set the itemDelimiter to comma
   -- Each paragraph whose joined text holds a tag across w:t elements.
   repeat for each key tPara in tParaNodes
      put tParaNodes[tPara] into tNodes
      if the number of items of tNodes < 2 then next repeat
      put empty into tJoined
      repeat for each item tNode in tNodes
         put the length of tJoined into tCum[tNode]
         put tNodeText[tNode] after tJoined
      end repeat
      if "{{" is not in tJoined then next repeat
      -- The tags, each "{{" to the first "}}" after it, restarting at a
      -- later "{{" that comes first ("{{a {{b}}" is text, then a tag).
      put 0 into tM
      put 0 into tFrom
      repeat
         put offset("{{", tJoined, tFrom) into tAt
         if tAt is 0 then exit repeat
         add tFrom to tAt
         put offset("}}", tJoined, tAt + 1) into tClose
         if tClose is 0 then exit repeat
         add tAt + 1 to tClose
         put char tAt + 2 to tClose - 1 of tJoined into tInner
         if "{{" is in tInner then
            put tAt + offset("{{", tInner) into tFrom
            next repeat
         end if
         add 1 to tM
         put tAt into tMatches[tM]["a"]
         put tClose + 1 into tMatches[tM]["b"]
         put tClose + 1 into tFrom
      end repeat
      -- Last first, so a change to a node never moves a later tag's place.
      repeat with tK = tM down to 1
         put tMatches[tK]["a"] into tA
         put tMatches[tK]["b"] into tB
         put empty into tI
         put empty into tJ
         repeat for each item tNode in tNodes
            if tI is empty and tA > tCum[tNode] and tA <= tCum[tNode] + tNodeLen[tNode] then put tNode into tI
            if tB > tCum[tNode] and tB <= tCum[tNode] + tNodeLen[tNode] then put tNode into tJ
         end repeat
         if tI is empty or tJ is empty or tI is tJ then next repeat
         repeat for each item tNode in tNodes
            if tNode is tI then
               put char 1 to tA - tCum[tNode] - 1 of tNodeText[tNode] & char tA to tB of tJoined into tNodeText[tNode]
               put true into tChanged[tNode]
            else if tNode is tJ then
               put char tB - tCum[tNode] + 1 to -1 of tNodeText[tNode] into tNodeText[tNode]
               put true into tChanged[tNode]
            else if tNode > tI and tNode < tJ then
               put empty into tNodeText[tNode]
               put true into tChanged[tNode]
            end if
         end repeat
      end repeat
   end repeat
   put the keys of tChanged into tList
   if tList is empty then return pXml
   sort lines of tList numeric
   put 1 into tPos
   repeat for each line tNode in tList
      put char tPos to tNodeStart[tNode] - 1 of pXml & tNodeText[tNode] after tOut
      put tNodeStart[tNode] + tNodeLen[tNode] into tPos
   end repeat
   put char tPos to -1 of pXml after tOut
   return tOut
end dxNormalize

-- ==========================================================================
-- Pass 2: the plan. The normalized XML is walked once with a stack of open
-- elements; each element's start, end and parent, and each tag in a w:t,
-- are recorded. Sections are paired, their scope worked out from where
-- their tags sit, and every tag is put under the innermost section whose
-- repeated range holds it. A plan is made once per part and kept, so a
-- merge of a thousand records reads the template once.
--
-- A plan is an array:
--   ["xml"]               the normalized XML, with each tag that a section
--                         consumes but does not remove blanked to char 1s
--   ["kind"][n]           "root", "block", "var" or "note"
--   ["name"][n] ["sect"][n]   the tag's name, and "#" or "^" for a block
--   ["os"][n] ["oe"][n]   the range the node replaces (end exclusive)
--   ["is"][n] ["ie"][n]   a block's (or the root's) repeated range
--   ["items"][n]          its children, a line each, "start,id", in order
--   ["fields"]            the tags, a line each, for docxFields
--   ["bodyS"] ["sectS"]   the main part's body content: where it starts,
--                         and where its last w:sectPr starts
-- ==========================================================================

-- Does the element (the range pStart to pEnd) hold nothing but the tag
-- pTag in its text, and no picture? Then a section can drop it.
private function dxOnlyTag pXml, pStart, pEnd, pTag
   local tSlice, tText, tChunk, tFirst, tGt
   put char pStart to pEnd - 1 of pXml into tSlice
   if "<w:drawing" is in tSlice or "<w:pict" is in tSlice or "<w:object" is in tSlice then
      return false
   end if
   put true into tFirst
   set the itemDelimiter to "<"
   repeat for each item tChunk in tSlice
      if tFirst then
         put false into tFirst
         next repeat
      end if
      if char 1 to 4 of tChunk is "w:t>" or char 1 to 4 of tChunk is "w:t " then
         put dxTagEnd(tChunk) into tGt
         put char tGt + 1 to -1 of tChunk after tText
      end if
   end repeat
   set the itemDelimiter to comma
   return word 1 to -1 of tText is pTag
end dxOnlyTag

private function dxPlan pXml
   local tChunk, tLt, tGt, tHead, tName, tFirst, tSelf, tEnd, tText
   local tEl, tElName, tElStart, tElEnd, tElParent, tStack, tDepth, tId
   local tTags, tT, tFrom, tAt, tClose, tInner, tKind, tTagName
   local tPlan, tOpen, tOpenCount, tB, tOpenTag, tCloseTag, tChainO, tSet, tA, tWalk, tInline
   local tFo, tLc, tParentOf, tNode, tBest, tLine, tList, tI, tPrev, tSeen, tField
   local tBlank, tLen, tBodyId
   put 0 into tEl
   put 0 into tDepth
   put 0 into tT
   put 0 into tBodyId
   put true into tFirst
   set the itemDelimiter to "<"
   repeat for each item tChunk in pXml
      if tFirst then
         put false into tFirst
         put the length of tChunk + 1 into tLt
         next repeat
      end if
      put dxTagEnd(tChunk) into tGt
      if tGt is 0 then
         throw "DX:a part of the document is not well-formed XML"
      end if
      put char 1 to tGt - 1 of tChunk into tHead
      put tLt + tGt + 1 into tEnd
      if char 1 of tHead is "/" then
         put dxCloseName(tHead) into tName
         if tDepth is 0 or tElName[tStack[tDepth]] is not tName then
            throw "DX:a part of the document is not well-formed XML (</" & tName & "> closes nothing open)"
         end if
         put tEnd into tElEnd[tStack[tDepth]]
         subtract 1 from tDepth
      else if char 1 of tHead is not "?" and char 1 of tHead is not "!" then
         put dxTagName(tHead) into tName
         put last char of tHead is "/" into tSelf
         if tName is "w:sectPr" and tDepth > 0 and tStack[tDepth] is tBodyId and tBodyId > 0 then
            put tLt into tPlan["sectS"]
         end if
         if not tSelf then
            add 1 to tEl
            put tName into tElName[tEl]
            put tLt into tElStart[tEl]
            if tDepth > 0 then put tStack[tDepth] into tElParent[tEl]
            else put 0 into tElParent[tEl]
            add 1 to tDepth
            put tEl into tStack[tDepth]
            if tName is "w:body" then
               put tEl into tBodyId
               put tEnd into tPlan["bodyS"]
            end if
            if tName is "w:t" then
               put char tGt + 1 to -1 of tChunk into tText
               put 0 into tFrom
               repeat
                  put offset("{{", tText, tFrom) into tAt
                  if tAt is 0 then exit repeat
                  add tFrom to tAt
                  put offset("}}", tText, tAt + 1) into tClose
                  if tClose is 0 then exit repeat
                  add tAt + 1 to tClose
                  put char tAt + 2 to tClose - 1 of tText into tInner
                  if "{{" is in tInner then
                     put tAt + offset("{{", tInner) into tFrom
                     next repeat
                  end if
                  put tClose + 1 into tFrom
                  put word 1 to -1 of dxUnescape(tInner) into tInner
                  put char 1 of tInner into tKind
                  if dxOneOf(tKind, "#,^,/,!") then
                     put char 2 to -1 of tInner into tTagName
                     put word 1 to -1 of tTagName into tTagName
                  else
                     put "var" into tKind
                     put tInner into tTagName
                  end if
                  if tTagName is empty and tKind is not "!" then next repeat
                  add 1 to tT
                  put tLt + tGt + tAt into tTags[tT]["s"]
                  put tLt + tGt + tClose + 2 into tTags[tT]["e"]
                  put tKind into tTags[tT]["kind"]
                  put tTagName into tTags[tT]["name"]
                  put tEl into tTags[tT]["el"]
               end repeat
            end if
         end if
      end if
      add the length of tChunk + 1 to tLt
   end repeat
   set the itemDelimiter to comma
   if tDepth is not 0 then
      throw "DX:a part of the document is not well-formed XML (<" & tElName[tStack[tDepth]] & "> is never closed)"
   end if
   put the length of pXml into tLen
   if tPlan["sectS"] is empty then put tLen + 1 into tPlan["sectS"]
   if tPlan["bodyS"] is empty then put 1 into tPlan["bodyS"]
   put pXml into tBlank
   -- The root: the whole part.
   put "root" into tPlan["kind"][0]
   put 1 into tPlan["is"][0]
   put tLen + 1 into tPlan["ie"][0]
   put 0 into tNode
   -- Sections, paired in order.
   put 0 into tOpenCount
   repeat with tI = 1 to tT
      put tTags[tI]["kind"] into tKind
      if tKind is "#" or tKind is "^" then
         add 1 to tOpenCount
         put tI into tOpen[tOpenCount]
      else if tKind is "/" then
         if tOpenCount is 0 then
            throw "DX:{{/" & tTags[tI]["name"] & "}} closes a section that was never opened"
         end if
         put tOpen[tOpenCount] into tOpenTag
         put tI into tCloseTag
         if tTags[tOpenTag]["name"] is not tTags[tCloseTag]["name"] then
            throw "DX:{{/" & tTags[tCloseTag]["name"] & "}} closes {{" & tTags[tOpenTag]["kind"] & tTags[tOpenTag]["name"] & "}}: sections must close in the order they open"
         end if
         subtract 1 from tOpenCount
         add 1 to tNode
         put "block" into tPlan["kind"][tNode]
         put tTags[tOpenTag]["name"] into tPlan["name"][tNode]
         put tTags[tOpenTag]["kind"] into tPlan["sect"][tNode]
         put tNode into tTags[tOpenTag]["node"]
         if tOpenCount > 0 then put tOpen[tOpenCount] into tParentOf[tNode]
         else put 0 into tParentOf[tNode]
         -- The deepest element holding both tags.
         put empty into tSet
         put tTags[tOpenTag]["el"] into tWalk
         repeat while tWalk > 0
            put true into tSet[tWalk]
            put tElParent[tWalk] into tWalk
         end repeat
         put tTags[tCloseTag]["el"] into tA
         repeat while tA > 0 and tSet[tA] is not true
            put tElParent[tA] into tA
         end repeat
         -- Inside one paragraph, or not? The first paragraph or container
         -- found going up from there decides.
         put false into tInline
         put tA into tWalk
         repeat while tWalk > 0
            if tElName[tWalk] is "w:p" then
               put true into tInline
               exit repeat
            end if
            if dxOneOf(tElName[tWalk], "w:tr,w:tc,w:tbl,w:body,w:txbxContent,w:hdr,w:ftr,w:footnote,w:endnote,w:comment") then
               exit repeat
            end if
            put tElParent[tWalk] into tWalk
         end repeat
         if tInline or tA is 0 then
            put tTags[tOpenTag]["s"] into tPlan["os"][tNode]
            put tTags[tOpenTag]["e"] into tPlan["is"][tNode]
            put tTags[tCloseTag]["s"] into tPlan["ie"][tNode]
            put tTags[tCloseTag]["e"] into tPlan["oe"][tNode]
         else
            if tElName[tA] is "w:tr" then
               put tA into tFo
               put tA into tLc
            else
               put tTags[tOpenTag]["el"] into tFo
               repeat while tElParent[tFo] is not tA
                  put tElParent[tFo] into tFo
               end repeat
               put tTags[tCloseTag]["el"] into tLc
               repeat while tElParent[tLc] is not tA
                  put tElParent[tLc] into tLc
               end repeat
            end if
            put tElStart[tFo] into tPlan["os"][tNode]
            put tElEnd[tLc] into tPlan["oe"][tNode]
            if tFo is not tLc and dxOnlyTag(pXml, tElStart[tFo], tElEnd[tFo], char tTags[tOpenTag]["s"] to tTags[tOpenTag]["e"] - 1 of pXml) then
               put tElEnd[tFo] into tPlan["is"][tNode]
            else
               put tElStart[tFo] into tPlan["is"][tNode]
               put dxBlanks(tTags[tOpenTag]["e"] - tTags[tOpenTag]["s"]) into char tTags[tOpenTag]["s"] to tTags[tOpenTag]["e"] - 1 of tBlank
            end if
            if tFo is not tLc and dxOnlyTag(pXml, tElStart[tLc], tElEnd[tLc], char tTags[tCloseTag]["s"] to tTags[tCloseTag]["e"] - 1 of pXml) then
               put tElStart[tLc] into tPlan["ie"][tNode]
            else
               put tElEnd[tLc] into tPlan["ie"][tNode]
               put dxBlanks(tTags[tCloseTag]["e"] - tTags[tCloseTag]["s"]) into char tTags[tCloseTag]["s"] to tTags[tCloseTag]["e"] - 1 of tBlank
            end if
         end if
      end if
   end repeat
   if tOpenCount > 0 then
      throw "DX:{{" & tTags[tOpen[tOpenCount]]["kind"] & tTags[tOpen[tOpenCount]]["name"] & "}} is never closed"
   end if
   -- Each section inside the one it was opened in.
   repeat with tB = 1 to tNode
      if tParentOf[tB] > 0 then put tTags[tParentOf[tB]]["node"] into tParentOf[tB]
      put tParentOf[tB] into tA
      if tPlan["os"][tB] < tPlan["is"][tA] or tPlan["oe"][tB] > tPlan["ie"][tA] then
         throw "DX:{{" & tPlan["sect"][tB] & tPlan["name"][tB] & "}} reaches outside {{" & tPlan["sect"][tA] & tPlan["name"][tA] & "}}, which holds it: keep a section's rows or paragraphs inside the section around it"
      end if
      put tPlan["os"][tB] & comma & tB & return after tPlan["items"][tA]
   end repeat
   -- Values and notes, each under the innermost section that repeats it.
   repeat with tI = 1 to tT
      put tTags[tI]["kind"] into tKind
      if tKind is not "var" and tKind is not "!" then next repeat
      put 0 into tBest
      repeat with tB = 1 to tNode
         if tPlan["is"][tB] <= tTags[tI]["s"] and tTags[tI]["e"] <= tPlan["ie"][tB] then
            if tBest is 0 or tPlan["is"][tB] >= tPlan["is"][tBest] then put tB into tBest
         end if
      end repeat
      add 1 to tNode
      if tKind is "!" then put "note" into tPlan["kind"][tNode]
      else put "var" into tPlan["kind"][tNode]
      put tTags[tI]["name"] into tPlan["name"][tNode]
      put tTags[tI]["s"] into tPlan["os"][tNode]
      put tTags[tI]["e"] into tPlan["oe"][tNode]
      put tTags[tI]["s"] & comma & tNode & return after tPlan["items"][tBest]
   end repeat
   -- Each node's children in order, none overlapping the next.
   repeat for each key tA in tPlan["kind"]
      put tPlan["items"][tA] into tList
      if tList is empty then next repeat
      sort lines of tList numeric by item 1 of each
      put 0 into tPrev
      repeat for each line tLine in tList
         put item 2 of tLine into tB
         if tPrev > 0 and tPlan["os"][tB] < tPlan["oe"][tPrev] then
            throw "DX:" & dxTagText(tPlan, tPrev) && "and" && dxTagText(tPlan, tB) && "overlap: two sections cannot share a table row or paragraph unless one is inside the other"
         end if
         put tB into tPrev
      end repeat
      put tList into tPlan["items"][tA]
   end repeat
   -- The fields, for docxFields: each name once, in the order first met.
   repeat with tI = 1 to tT
      put tTags[tI]["kind"] into tKind
      if tKind is "var" then put tTags[tI]["name"] into tField
      else if tKind is "#" or tKind is "^" then put tKind & tTags[tI]["name"] into tField
      else next repeat
      if tSeen[tField] is not true then
         put true into tSeen[tField]
         put tField & return after tPlan["fields"]
      end if
   end repeat
   put tBlank into tPlan["xml"]
   return tPlan
end dxPlan

private function dxBlanks pCount
   local tOut
   repeat pCount times
      put numToChar(1) after tOut
   end repeat
   return tOut
end dxBlanks

private function dxTagText pPlan, pNode
   if pPlan["kind"][pNode] is "block" then
      return "{{" & pPlan["sect"][pNode] & pPlan["name"][pNode] & "}}"
   end if
   return "{{" & pPlan["name"][pNode] & "}}"
end dxTagText

-- The plan of a part, made the first time it is asked for.
private function dxPartPlan pDocument, pPart
   local tError
   local tXml
   if pPart is not among the lines of (the keys of sDxDocs[pDocument]["plan"]) then
      put dxEntryText(sDxDocs[pDocument], pPart) into tXml
      put dxNormalize(dxMergeFields(tXml)) into tXml
      try
         put dxPlan(tXml) into sDxDocs[pDocument]["plan"][pPart]
      catch tError
         if char 1 to 3 of tError is "DX:" then
            put "DX:" & pPart & ":" && char 4 to -1 of tError into tError
         end if
         dxRethrow tError
      end try
   end if
   return sDxDocs[pDocument]["plan"][pPart]
end dxPartPlan

-- A throw cannot be written inside a catch block (the static gate's check
-- 9: on some engines it never reaches the caller), so it is made here.
private command dxRethrow pError
   throw pError
end dxRethrow

-- ==========================================================================
-- Rendering a plan against data.
-- ==========================================================================

-- A name's value: the innermost context that has it wins, so inside
-- {{#items}} "{{date}}" is the item's date if it has one and the
-- document's otherwise. "a.b" reaches into arrays; "." is the current
-- element itself (in a section over a list of plain values).
private function dxLookup pName, pReport
   local tI, tFirstName, tRest, tValue, tFound
   if pName is "." then
      if sDxDepth > 1 then return sDxCtx[sDxDepth]
      return empty
   end if
   repeat with tI = sDxDepth down to 1
      if sDxCtx[tI] is an array then
         if pName is among the lines of (the keys of sDxCtx[tI]) then
            return sDxCtx[tI][pName]
         end if
      end if
   end repeat
   if "." is in pName then
      set the itemDelimiter to "."
      put item 1 of pName into tFirstName
      put item 2 to -1 of pName into tRest
      put false into tFound
      repeat with tI = sDxDepth down to 1
         if sDxCtx[tI] is an array then
            if tFirstName is among the lines of (the keys of sDxCtx[tI]) then
               put sDxCtx[tI][tFirstName] into tValue
               put true into tFound
               exit repeat
            end if
         end if
      end repeat
      if tFound then
         repeat for each item tFirstName in tRest
            if tValue is not an array then
               put false into tFound
               exit repeat
            end if
            if tFirstName is not among the lines of (the keys of tValue) then
               put false into tFound
               exit repeat
            end if
            put tValue[tFirstName] into tValue
         end repeat
         if tFound then return tValue
      end if
   end if
   if pReport and pName is not among the lines of sDxMissing then
      put pName & return after sDxMissing
   end if
   return empty
end dxLookup

-- A value as the XML of a run's text: escaped, characters XML cannot hold
-- left out, each line break a w:br and each tab a w:tab.
private function dxValueXml pValue
   local tI
   if pValue is an array then return empty
   replace crlf with return in pValue
   replace numToChar(13) with return in pValue
   repeat with tI = 0 to 31
      if tI is not 9 and tI is not 10 then
         replace numToChar(tI) with empty in pValue
      end if
   end repeat
   put dxEscape(pValue) into pValue
   replace return with "</w:t><w:br/><w:t" & dxPreserve() & ">" in pValue
   replace tab with "</w:t><w:tab/><w:t" & dxPreserve() & ">" in pValue
   return pValue
end dxValueXml

-- Shown or not: an empty value, "false" and an empty array are not.
private function dxTruthy pValue
   if pValue is an array then
      return the keys of pValue is not empty
   end if
   return pValue is not empty and pValue is not "false"
end dxTruthy

-- A list: an array keyed 1, 2, 3 ... with no gap.
private function dxIsList pValue
   local tKeys, tKey, tCount
   put the keys of pValue into tKeys
   if tKeys is empty then return false
   put 0 into tCount
   repeat for each line tKey in tKeys
      if tKey is not an integer or tKey < 1 then return false
      add 1 to tCount
   end repeat
   sort lines of tKeys numeric
   return line -1 of tKeys is tCount
end dxIsList

private command dxPush pValue
   add 1 to sDxDepth
   put pValue into sDxCtx[sDxDepth]
end dxPush

private command dxPop
   delete variable sDxCtx[sDxDepth]
   subtract 1 from sDxDepth
end dxPop

-- The XML of node pNode's repeated range, clipped to pFrom..pTo (a merge
-- renders the body alone): the text between its children as it is, and
-- each child rendered.
private function dxRenderNode pNode, pFrom, pTo
   local tOut, tPos, tEnd, tLine, tId, tAt
   put max(sDxR["is"][pNode], pFrom) into tPos
   put min(sDxR["ie"][pNode], pTo) into tEnd
   repeat for each line tLine in sDxR["items"][pNode]
      put item 2 of tLine into tId
      if sDxR["oe"][tId] <= tPos or sDxR["os"][tId] >= tEnd then next repeat
      put sDxR["os"][tId] into tAt
      put char tPos to tAt - 1 of sDxXml after tOut
      switch sDxR["kind"][tId]
         case "var"
            put dxValueXml(dxLookup(sDxR["name"][tId], true)) after tOut
            break
         case "block"
            put dxRenderBlock(tId) after tOut
            break
      end switch
      put sDxR["oe"][tId] into tPos
   end repeat
   if tPos < tEnd then put char tPos to tEnd - 1 of sDxXml after tOut
   return tOut
end dxRenderNode

private function dxRenderBlock pNode
   local tValue, tOut, tI, tCount
   put dxLookup(sDxR["name"][pNode], sDxR["sect"][pNode] is "#") into tValue
   if sDxR["sect"][pNode] is "^" then
      if dxTruthy(tValue) then return empty
      return dxRenderNode(pNode, 0, infinity)
   end if
   if not dxTruthy(tValue) then return empty
   if tValue is an array and dxIsList(tValue) then
      put the number of lines of (the keys of tValue) into tCount
      repeat with tI = 1 to tCount
         dxPush tValue[tI]
         put dxRenderNode(pNode, 0, infinity) after tOut
         dxPop
      end repeat
      return tOut
   end if
   dxPush tValue
   put dxRenderNode(pNode, 0, infinity) into tOut
   dxPop
   return tOut
end dxRenderBlock

private command dxBegin pPlan, pData
   put pPlan into sDxR
   put pPlan["xml"] into sDxXml
   put empty into sDxCtx
   put 0 into sDxDepth
   dxPush pData
end dxBegin

-- A filled part, finished: the blanked tags gone and the tables and cells a
-- section emptied made whole again.
private function dxFinish pXml
   replace numToChar(1) with empty in pXml
   return dxRepair(pXml)
end dxFinish

-- Word refuses a table with no row and a cell with no paragraph, and a
-- section over nothing makes both. A table left with no row is removed; a
-- cell left with nothing is given an empty paragraph.
private function dxRepair pXml
   local tChunk, tLt, tGt, tHead, tName, tFirst, tEnd, tDepth, tStack, tName2
   local tStart, tRows, tContent, tEdits, tE, tOut, tPos, tList, tLine, tParent, tAt
   if "<w:tbl" is not in pXml and "<w:tc" is not in pXml then return pXml
   put 0 into tDepth
   put 0 into tE
   put true into tFirst
   set the itemDelimiter to "<"
   repeat for each item tChunk in pXml
      if tFirst then
         put false into tFirst
         put the length of tChunk + 1 into tLt
         next repeat
      end if
      put dxTagEnd(tChunk) into tGt
      put char 1 to tGt - 1 of tChunk into tHead
      put tLt + tGt + 1 into tEnd
      if char 1 of tHead is "/" then
         put dxCloseName(tHead) into tName
         if tDepth > 0 then
            if tDepth > 1 then put tStack[tDepth - 1]["name"] into tParent
            else put empty into tParent
            if tName is "w:tbl" and tStack[tDepth]["rows"] is 0 then
               add 1 to tE
               put tStack[tDepth]["start"] & comma & tEnd & comma & "cut" into tEdits[tE]
            else
               if tName is "w:tc" and tStack[tDepth]["content"] is not true then
                  add 1 to tE
                  put tLt & comma & tLt & comma & "para" into tEdits[tE]
               end if
               -- What a table and a cell count, once it is known to stay.
               if tParent is "w:tbl" and dxOneOf(tName, "w:tr,w:sdt,w:customXml") then
                  add 1 to tStack[tDepth - 1]["rows"]
               end if
               if tParent is "w:tc" and dxOneOf(tName, "w:p,w:tbl,w:sdt,w:customXml") then
                  put true into tStack[tDepth - 1]["content"]
               end if
            end if
            delete variable tStack[tDepth]
            subtract 1 from tDepth
         end if
      else if char 1 of tHead is not "?" and char 1 of tHead is not "!" then
         put dxTagName(tHead) into tName
         if last char of tHead is "/" then
            if tName is "w:p" and tDepth > 0 and tStack[tDepth]["name"] is "w:tc" then
               put true into tStack[tDepth]["content"]
            end if
         else
            add 1 to tDepth
            put tName into tStack[tDepth]["name"]
            put tLt into tStack[tDepth]["start"]
            put 0 into tStack[tDepth]["rows"]
         end if
      end if
      add the length of tChunk + 1 to tLt
   end repeat
   set the itemDelimiter to comma
   if tE is 0 then return pXml
   repeat with tPos = 1 to tE
      put tEdits[tPos] & return after tList
   end repeat
   sort lines of tList numeric by item 1 of each
   put 1 into tPos
   repeat for each line tLine in tList
      put item 1 of tLine into tAt
      if tAt < tPos then next repeat
      put char tPos to tAt - 1 of pXml after tOut
      if item 3 of tLine is "para" then put "<w:p/>" after tOut
      put item 2 of tLine into tPos
   end repeat
   put char tPos to -1 of pXml after tOut
   return tOut
end dxRepair

-- Every part filled from one array; then the document stops being a
-- template or a mail merge main document (see dxAfterFill).
private command dxFillDocument pDocument, pData
   local tPart, tPlan
   put empty into sDxMissing
   put empty into sDxDocs[pDocument]["missing"]
   repeat for each line tPart in sDxDocs[pDocument]["parts"]
      put dxPartPlan(pDocument, tPart) into tPlan
      dxBegin tPlan, pData
      put dxFinish(dxRenderNode(0, 0, infinity)) into sDxDocs[pDocument]["out"][tPart]
   end repeat
   dxAfterFill pDocument
   -- Kept with the document, so filling another one does not change what
   -- docxMissingFields says about this one (review of PR 238).
   put sDxMissing into sDxDocs[pDocument]["missing"]
end dxFillDocument

-- A filled document is a document: a template's content type becomes a
-- document's (Word will not open a .docx that says it is a .dotx), and the
-- mail merge settings go (Word would ask for the data source again, and
-- run its query, each time the result is opened).
private command dxAfterFill pDocument
   local tTypes, tSettings, tAt, tEnd, tName
   put sDxDocs[pDocument]["mainType"] into tName
   if "template.main+xml" is in tName or "macroEnabledTemplate.main+xml" is in tName then
      put dxEntryText(sDxDocs[pDocument], "[Content_Types].xml") into tTypes
      replace "wordprocessingml.template.main+xml" with "wordprocessingml.document.main+xml" in tTypes
      replace "ms-word.template.macroEnabledTemplate.main+xml" with "ms-word.document.macroEnabled.main+xml" in tTypes
      put tTypes into sDxDocs[pDocument]["out"]["[Content_Types].xml"]
   end if
   put sDxDocs[pDocument]["settings"] into tName
   if tName is not empty then
      put dxEntryText(sDxDocs[pDocument], tName) into tSettings
      put offset("<w:mailMerge", tSettings) into tAt
      if tAt > 0 then
         put offset("</w:mailMerge>", tSettings, tAt) into tEnd
         if tEnd > 0 then
            delete char tAt to tAt + tEnd + 13 of tSettings
         else
            put offset("/>", tSettings, tAt) into tEnd
            delete char tAt to tAt + tEnd + 1 of tSettings
         end if
         put tSettings into sDxDocs[pDocument]["out"][tName]
      end if
   end if
   put true into sDxDocs[pDocument]["filled"]
end dxAfterFill

-- ==========================================================================
-- Filling.
-- ==========================================================================

/**
Summary: Fills a template's tags from an array.

pDocument: A document handle from <docxOpen> or <docxOpenData>.

pData: An array whose keys are the tag names: pData["customer"] fills
{{customer}}. A section's value is an array of arrays, keyed 1, 2, 3 and
so on, one for each time the section repeats.

Returns: true, or false if the template's tags are not well formed, when
<docxLastError> names the tag.

Example:
put "Acme Ltd" into tData["customer"]
put "INV-1042" into tData["number"]
put "Widgets" into tData["items"][1]["description"]
put 4 into tData["items"][1]["qty"]
put "Gaskets" into tData["items"][2]["description"]
put 10 into tData["items"][2]["qty"]
if docxFill(tDoc, tData) then get docxSave(tDoc, tOutPath)

Description:
Every tag in the document, its headers, footers, footnotes and endnotes
is replaced by its value. A value with several lines becomes several
lines in the document, in the tag's formatting.

A section, {{#name}} ... {{/name}}, repeats for each element of a list,
and inside it a tag looks first in that element and then outside it.
Where its two tags sit decides what repeats: in one paragraph, the words
between them; in two cells of one table row, the row; in two rows, those
rows; in two paragraphs, those paragraphs. A paragraph or row that holds
nothing but a section tag is left out of the result. A section whose
value is not a list is shown once if the value is not empty or false, and
{{^name}} ... {{/name}} is shown only when it is. In a list of plain
values, {{.}} is the value itself. A tag such as {{customer.city}} reads
pData["customer"]["city"]. {{! words }} is a note for whoever edits the
template, and disappears.

Word's own mail merge fields are filled by their names too, and the
result no longer asks Word for a data source when it opens.

The template stays in the document: call <docxFill> again with other
data to make another document from it. A tag with no value is left
empty, and <docxMissingFields> lists those.
*/
function docxFill pDocument, pData
   local tError
   try
      dxNeedOpen pDocument
      dxFillDocument pDocument, pData
      return true
   catch tError
      dxFailed tError
      return false
   end try
end docxFill

/**
Summary: Fills a template once for each record and makes one document of them all, a page each.

pDocument: A document handle from <docxOpen> or <docxOpenData>.

pRecords: An array of records keyed 1, 2, 3 and so on, each an array like
the one <docxFill> takes.

Returns: true, or false if there are no records or the template's tags are
not well formed, when <docxLastError> says why.

Example:
put "Grace" into tRecords[1]["name"]
put "Hedy" into tRecords[2]["name"]
put "Rosalind" into tRecords[3]["name"]
if docxFillAll(tDoc, tRecords) then get docxSave(tDoc, tLettersPath)

Description:
Use <docxFillAll> for a mail merge you will print: letters, labels on a
page of their own, certificates. Each record fills the body of the
template and starts on a new page. The headers and footers are filled
from the first record.

To make a separate file for each record instead, call <docxFill> and
<docxSave> once for each record.
*/
function docxFillAll pDocument, pRecords
   local tError
   local tMain, tPlan, tCount, tI, tBody, tOut, tPart
   try
      dxNeedOpen pDocument
      if pRecords is not an array or not dxIsList(pRecords) then
         throw "DX:the records must be an array keyed 1, 2, 3 and so on, with at least one record"
      end if
      put the number of lines of (the keys of pRecords) into tCount
      -- Headers, footers and the rest from the first record, as one fill.
      dxFillDocument pDocument, pRecords[1]
      put sDxDocs[pDocument]["main"] into tMain
      put dxPartPlan(pDocument, tMain) into tPlan
      dxBegin tPlan, pRecords[1]
      put dxRenderNode(0, 0, tPlan["bodyS"]) into tOut
      repeat with tI = 1 to tCount
         dxBegin tPlan, pRecords[tI]
         put dxRenderNode(0, tPlan["bodyS"], tPlan["sectS"]) into tBody
         if tI > 1 then
            put dxWithoutMarks(tBody) into tBody
            put dxPageBreak() after tOut
         end if
         put tBody after tOut
      end repeat
      dxBegin tPlan, pRecords[1]
      put dxRenderNode(0, tPlan["sectS"], infinity) after tOut
      put dxFinish(dxRenumberDrawings(tOut)) into sDxDocs[pDocument]["out"][tMain]
      -- every record's missing tags, not only the first record's
      put sDxMissing into sDxDocs[pDocument]["missing"]
      return true
   catch tError
      dxFailed tError
      return false
   end try
end docxFillAll

-- A record after the first loses its bookmarks and comment ranges, whose
-- names and ids must be unique in a document (the first record keeps its).
private function dxWithoutMarks pXml
   local tTag, tAt, tEnd
   repeat for each item tTag in "<w:bookmarkStart ,<w:bookmarkEnd ,<w:commentRangeStart ,<w:commentRangeEnd ,<w:commentReference "
      repeat
         put offset(tTag, pXml) into tAt
         if tAt is 0 then exit repeat
         put offset("/>", pXml, tAt) into tEnd
         if tEnd is 0 then exit repeat
         delete char tAt to tAt + tEnd + 1 of pXml
      end repeat
   end repeat
   return pXml
end dxWithoutMarks

-- Each drawing's wp:docPr id, numbered afresh from kDxDocPrBase: a merge
-- repeats a template's pictures, and Word wants each id once.
private function dxRenumberDrawings pXml
   local tOut, tPos, tAt, tEnd, tId, tMark
   put "<wp:docPr id=" & quote into tMark
   if tMark is not in pXml then return pXml
   put kDxDocPrBase into tId
   put 1 into tPos
   repeat
      put offset(tMark, pXml, tPos - 1) into tAt
      if tAt is 0 then exit repeat
      put tAt + tPos - 1 + the length of tMark into tAt
      put offset(quote, pXml, tAt - 1) into tEnd
      if tEnd is 0 then exit repeat
      add 1 to tId
      put char tPos to tAt - 1 of pXml & tId after tOut
      put tAt + tEnd - 1 into tPos
   end repeat
   put char tPos to -1 of pXml after tOut
   return tOut
end dxRenumberDrawings

/**
Summary: Lists the tags a template has.

pDocument: A document handle from <docxOpen> or <docxOpenData>.

Returns: The tags, one per line, each once, in the order they first appear
in the document and then its headers and footers: a value's name as it
is, a section's with # or ^ before it. Empty if the document has no tags
or could not be read, when <docxLastError> says why.

Example:
put docxFields(tDoc) into field "Tags"

Description:
Use <docxFields> to check a template before you fill it, or to build a
form with a field for each value. Word's mail merge fields are listed by
their names.
*/
function docxFields pDocument
   local tError
   local tPart, tPlan, tOut, tSeen, tLine
   try
      dxNeedOpen pDocument
      repeat for each line tPart in sDxDocs[pDocument]["parts"]
         put dxPartPlan(pDocument, tPart) into tPlan
         repeat for each line tLine in tPlan["fields"]
            if tSeen[tLine] is not true then
               put true into tSeen[tLine]
               put tLine & return after tOut
            end if
         end repeat
      end repeat
      delete last char of tOut
      return tOut
   catch tError
      dxFailed tError
      return empty
   end try
end docxFields

/**
Summary: Lists the tags the last fill of a document found no value for.

pDocument: A document handle from <docxOpen> or <docxOpenData>.

Returns: The names, one per line, each once, or empty if every tag had a
value.

Example:
get docxFill(tDoc, tData)
if docxMissingFields(tDoc) is not empty then answer "No value for:" && docxMissingFields(tDoc)

Description:
A tag with no value is left empty in the document. A section with no
value is left out, and an inverted section {{^name}} with no value is
shown; neither of those is listed here unless it is a {{#name}}.

Each document keeps its own list, so filling another document leaves
it as it was. After <docxFillAll> it holds the tags any record lacked.
*/
function docxMissingFields pDocument
   local tMissing
   if not dxIsOpen(pDocument) then return empty
   put sDxDocs[pDocument]["missing"] into tMissing
   if last char of tMissing is return then return char 1 to -2 of tMissing
   return tMissing
end docxMissingFields

/**
Summary: Returns the words of a document's body as plain text.

pDocument: A document handle from <docxOpen> or <docxOpenData>.

Returns: The text, one line for each paragraph and one for each table row,
with a tab between the row's cells. Empty if the document could not be
read, when <docxLastError> says why.

Example:
put docxText(tDoc) into field "Preview"

Description:
After <docxFill> or <docxFillAll> it reads the filled document, and
before them the template. Headers, footers and notes are left out.
*/
function docxText pDocument
   local tError
   local tXml, tMain
   try
      dxNeedOpen pDocument
      put sDxDocs[pDocument]["main"] into tMain
      if tMain is among the lines of (the keys of sDxDocs[pDocument]["out"]) then
         put sDxDocs[pDocument]["out"][tMain] into tXml
      else
         put dxEntryText(sDxDocs[pDocument], tMain) into tXml
      end if
      return dxPlainText(tXml)
   catch tError
      dxFailed tError
      return empty
   end try
end docxText

private function dxPlainText pXml
   local tChunk, tLt, tGt, tHead, tName, tFirst, tOut, tPara, tRun, tTable
   local tRow, tCell, tCells, tFields, tFieldDepth, tHidden, tType
   put 0 into tFieldDepth
   put 0 into tHidden
   put 0 into tRun
   put 0 into tTable
   put true into tFirst
   set the itemDelimiter to "<"
   repeat for each item tChunk in pXml
      if tFirst then
         put false into tFirst
         next repeat
      end if
      put dxTagEnd(tChunk) into tGt
      put char 1 to tGt - 1 of tChunk into tHead
      if char 1 of tHead is "/" then
         put dxCloseName(tHead) into tName
         switch tName
            case "w:r"
               subtract 1 from tRun
               break
            case "w:p"
               if tTable > 0 then
                  if tCell[tTable] is not empty and tPara is not empty then put space after tCell[tTable]
                  put tPara after tCell[tTable]
               else
                  put tPara & return after tOut
               end if
               put empty into tPara
               break
            case "w:tc"
               if tTable > 0 then
                  add 1 to tCells[tTable]
                  if tCells[tTable] > 1 then put tab after tRow[tTable]
                  put tCell[tTable] after tRow[tTable]
               end if
               break
            case "w:tr"
               if tTable is 1 then
                  put tRow[1] & return after tOut
               else if tTable > 1 then
                  if tCell[tTable - 1] is not empty then put space after tCell[tTable - 1]
                  put tRow[tTable] after tCell[tTable - 1]
               end if
               break
            case "w:tbl"
               if tTable > 0 then subtract 1 from tTable
               break
         end switch
      else if char 1 of tHead is not "?" and char 1 of tHead is not "!" then
         put dxTagName(tHead) into tName
         switch tName
            case "w:r"
               if last char of tHead is not "/" then add 1 to tRun
               break
            case "w:t"
               if last char of tHead is not "/" and tHidden is 0 then
                  put dxUnescape(char tGt + 1 to -1 of tChunk) after tPara
               end if
               break
            case "w:fldChar"
               -- A field's instruction (begin to separate) is not text a
               -- reader sees, even where it holds another field's result.
               put dxAttr(" " & tHead, "w:fldCharType") into tType
               if tType is "begin" then
                  add 1 to tFieldDepth
                  put "instr" into tFields[tFieldDepth]
                  add 1 to tHidden
               else if tType is "separate" and tFieldDepth > 0 then
                  if tFields[tFieldDepth] is "instr" then
                     subtract 1 from tHidden
                  end if
                  put "result" into tFields[tFieldDepth]
               else if tType is "end" and tFieldDepth > 0 then
                  if tFields[tFieldDepth] is "instr" then
                     subtract 1 from tHidden
                  end if
                  subtract 1 from tFieldDepth
               end if
               break
            case "w:tab"
               if tRun > 0 and tHidden is 0 then put tab after tPara
               break
            case "w:br"
            case "w:cr"
               if tHidden is 0 then
                  if tTable > 0 then
                     put space after tPara
                  else
                     put return after tPara
                  end if
               end if
               break
            case "w:tbl"
               add 1 to tTable
               break
            case "w:tr"
               put empty into tRow[tTable]
               put 0 into tCells[tTable]
               break
            case "w:tc"
               put empty into tCell[tTable]
               break
         end switch
      end if
   end repeat
   set the itemDelimiter to comma
   if last char of tOut is return then delete last char of tOut
   return tOut
end dxPlainText

-- ==========================================================================
-- Saving.
-- ==========================================================================

/**
Summary: Saves a document as a .docx file.

pDocument: A document handle from <docxOpen> or <docxOpenData>.

pPath: The full path of the file to write. A file already there is
replaced.

Returns: true, or false if the file could not be written, when
<docxLastError> says why.

Example:
put specialFolderPath("documents") & "/Invoice 1042.docx" into tPath
if not docxSave(tDoc, tPath) then answer docxLastError()

Description:
Saves the filled document, or the template as it came if it has not been
filled. Give the file a name ending in .docx (or .docm if the template
had macros), even when the template was a .dotx: a filled template is
saved as a document.
*/
function docxSave pDocument, pPath
   local tError
   local tData
   try
      dxNeedOpen pDocument
      put dxWriteZip(sDxDocs[pDocument]) into tData
      put tData into URL ("binfile:" & pPath)
      if the result is not empty then
         throw "DX:the file could not be written:" && the result
      end if
      return true
   catch tError
      dxFailed tError
      return false
   end try
end docxSave

/**
Summary: Returns a document as the bytes of a .docx file.

pDocument: A document handle from <docxOpen> or <docxOpenData>.

Returns: The bytes, or empty if the handle is not open, when
<docxLastError> says why.

Example:
put docxSaveData(tDoc) into tBytes
put tBytes into URL ("binfile:" & tPath)

Description:
Use <docxSaveData> to send a document over the network, attach it to an
email or keep it in a database without writing a file.
*/
function docxSaveData pDocument
   local tError
   try
      dxNeedOpen pDocument
      return dxWriteZip(sDxDocs[pDocument])
   catch tError
      dxFailed tError
      return empty
   end try
end docxSaveData
