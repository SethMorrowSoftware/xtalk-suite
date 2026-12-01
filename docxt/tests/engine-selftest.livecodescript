script "docxtEngineSelfTest"
-- engine-selftest.livecodescript - docxt run on a real engine with no person
-- at it.
--
--    DOCXT_OUT=<an empty folder> \
--       <OXT-Beyond>/LiveCode-Community -ui tests/engine-selftest.livecodescript
--
-- It loads src/docxt.livecodescript beside it (DOCXT_LIB names another
-- copy), fills the templates of tests/fixtures/ (tools/build-test-docx.py
-- writes them), checks what the library says about each result, and saves
-- every result into DOCXT_OUT, where tools/verify-output.py then reads them
-- with Python's zipfile and XML parser: this test proves what docxt SAYS it
-- wrote, that one proves what is IN the files, and neither trusts the
-- other. Green needs an exit of 0 AND a last line "SUMMARY <passed> 0": an
-- engine that printed nothing must not read as a pass.
--
-- The same script runs in an IDE: paste it into a new stack's script, save
-- the stack into this tests/ folder (it finds the library and the fixtures
-- from where it is saved), then close it and open it again. It writes into
-- DOCXT_OUT if that is set, or a folder "docxt-selftest" in the temporary
-- folder, and puts its PASS and FAIL lines in the message box.

local sPassed, sFailed, sOut, sFixtures, sOutDir, sRan

command stCheck pOk, pLabel, pDetail
   if pOk is true then
      add 1 to sPassed
      put "PASS " & pLabel & return after sOut
   else
      add 1 to sFailed
      put "FAIL " & pLabel & "  [" & pDetail & "]" & return after sOut
   end if
end stCheck

-- Two texts the same, or a FAIL that shows the first line where they part.
command stSame pHave, pWant, pLabel
   local tI
   if pHave is pWant then
      stCheck true, pLabel
      exit stSame
   end if
   repeat with tI = 1 to max(the number of lines of pHave, the number of lines of pWant)
      if line tI of pHave is not line tI of pWant then
         stCheck false, pLabel, "line" && tI & ": have" && quote & line tI of pHave & quote & ", want" && quote & line tI of pWant & quote
         exit stSame
      end if
   end repeat
   stCheck false, pLabel, "the texts differ in case or in a trailing line"
end stSame

function stLines pText
   replace "|" with return in pText
   replace "~" with tab in pText
   return pText
end stLines

on startup
   stRun
   write sOut & "SUMMARY" && sPassed && sFailed & return to stdout
   if sFailed is 0 and sPassed > 0 then
      quit 0
   end if
   quit 1
end startup

-- In an IDE no startup message comes, so the run starts as the stack opens;
-- a run the engine started with startup is never repeated here.
on openStack
   if sRan is true or the environment is not "development" then pass openStack
   stRun
   put sOut & "SUMMARY" && sPassed && sFailed into msg
   pass openStack
end openStack

command stRun
   local tRoot, tLib
   put true into sRan
   put empty into sOut
   put 0 into sPassed
   put 0 into sFailed
   put the effective filename of me into tRoot
   set the itemDelimiter to "/"
   put item 1 to -3 of tRoot into tRoot
   set the itemDelimiter to comma
   put tRoot & "/tests/fixtures" into sFixtures
   put $DOCXT_LIB into tLib
   if tLib is empty then put tRoot & "/src/docxt.livecodescript" into tLib
   put $DOCXT_OUT into sOutDir
   if sOutDir is empty then
      put specialFolderPath("temporary") & "/docxt-selftest" into sOutDir
      if there is not a folder sOutDir then create folder sOutDir
   end if
   start using stack tLib
   stCheck the result is empty, "the library loads", the result
   stCheck docxVersion() begins with "docxt ", "docxVersion names the library", docxVersion()
   put "INFO" && docxVersion() && "on" && the platform && the version & return after sOut
   stRefusals
   stInvoice
   stMergeFields
   stSplitBraces
   stTwoDocuments
   stLetter
   stBroken
   stRoundTrip
   stVolume
   stCheck docxCloseAll() is 0, "every test closed what it opened", docxCloseAll()
end stRun

command stRefusals
   local tDoc
   stCheck docxOpen("") is 0, "an empty path is refused"
   stCheck "no file" is in docxLastError(), "and the reason says so", docxLastError()
   stCheck docxOpen(sFixtures & "/no such file.docx") is 0, "a missing file is refused"
   stCheck docxOpenData("this is plain text, not a zip") is 0, "bytes that are not a zip are refused"
   stCheck "not a zip" is in docxLastError(), "and the reason says so", docxLastError()
   stCheck docxOpenData(numToByte(208) & numToByte(207) & numToByte(17) & numToByte(224) & "rest") is 0, "an old .doc is refused"
   stCheck ".doc" is in docxLastError(), "and the reason names .doc", docxLastError()
   stCheck docxClose(999) is false, "closing a handle that is not open is refused"
   stCheck docxFill(999, empty) is false, "filling a handle that is not open is refused"
   stCheck docxFields(0) is empty, "the fields of handle 0 are empty"
   stCheck docxText("x") is empty, "the text of a handle that is not a number is empty"
   stCheck docxSaveData(999) is empty, "saving a handle that is not open gives nothing"
   put docxOpen(sFixtures & "/invoice.docx") into tDoc
   stCheck docxFillAll(tDoc, empty) is false, "a merge with no records is refused"
   stCheck "records" is in docxLastError(), "and the reason names the records", docxLastError()
   stCheck docxClose(tDoc) and not docxClose(tDoc), "a handle closes once"
end stRefusals

-- The invoice: tags cut across runs, a row per item, a section over an
-- array, an inverted section, a comment, a loop over plain values, a value
-- of two lines, a header and a footer.
command stInvoice
   local tDoc, tData, tWant
   put docxOpen(sFixtures & "/invoice.docx") into tDoc
   stCheck tDoc > 0, "the invoice template opens", docxLastError()
   stSame docxFields(tDoc), stLines("number|date|customer.name|address|#items|description|qty|price|total|#paid|^paid|terms|notes|#tags|.|nobody|company"), "its fields, each once, in order, header last"
   put "INV-1042" into tData["number"]
   put "2026-11-30" into tData["date"]
   put "Acme & Sons <Ltd>" into tData["customer"]["name"]
   put "1 High Street" & return & "Springfield" into tData["address"]
   put "Widgets" into tData["items"][1]["description"]
   put 4 into tData["items"][1]["qty"]
   put "10.00" into tData["items"][1]["price"]
   put "Gaskets" into tData["items"][2]["description"]
   put 10 into tData["items"][2]["qty"]
   put "6.00" into tData["items"][2]["price"]
   put "Grommets" into tData["items"][3]["description"]
   put 20 into tData["items"][3]["qty"]
   put "1.00" into tData["items"][3]["price"]
   put "120.00" into tData["total"]
   put "2026-12-01" into tData["paid"]["date"]
   put 30 into tData["terms"]
   put "Thank you" & tab & "for your order" into tData["notes"]
   put "red" into tData["tags"][1]
   put "green" into tData["tags"][2]
   put "Morrow Supplies" into tData["company"]
   stCheck docxFill(tDoc, tData), "the invoice fills", docxLastError()
   put "Invoice INV-1042|Date: 2026-11-30|Bill to:|Acme & Sons <Ltd>|1 High Street|Springfield|" into tWant
   put "Description~Qty~Price|Widgets~4~10.00|Gaskets~10~6.00|Grommets~20~1.00|Total~~120.00|" after tWant
   put "Paid on 2026-12-01 with thanks.||Notes: Thank you~for your order|Tags: red; green; end|Unknown: []|Kept: a & b < c, {single braces}" after tWant
   stSame docxText(tDoc), stLines(tWant), "its text: a row per item, the paid section's own date, the inverted one gone"
   stSame docxMissingFields(tDoc), "nobody", "the one tag with no value is listed"
   stCheck docxSave(tDoc, sOutDir & "/invoice-filled.docx"), "the filled invoice saves", docxLastError()
   -- Again from the same template, unpaid and with no items: the template
   -- stays in the document.
   put "false" into tData["paid"]
   delete variable tData["items"]
   put "Nobody" into tData["nobody"]
   stCheck docxFill(tDoc, tData), "the same template fills again", docxLastError()
   put "Invoice INV-1042|Date: 2026-11-30|Bill to:|Acme & Sons <Ltd>|1 High Street|Springfield|" into tWant
   put "Description~Qty~Price|Total~~120.00|Please pay within 30 days.|Notes: Thank you~for your order|Tags: red; green; end|Unknown: [Nobody]|Kept: a & b < c, {single braces}" after tWant
   stSame docxText(tDoc), stLines(tWant), "unpaid: no item rows, the paid paragraphs gone, the inverted section shown"
   stSame docxMissingFields(tDoc), "items", "a missing section is listed, a false one is not"
   stCheck docxSave(tDoc, sOutDir & "/invoice-unpaid.docx"), "the unpaid invoice saves", docxLastError()
   get docxClose(tDoc)
end stInvoice

-- Word's own mail merge fields.
command stMergeFields
   local tDoc, tData
   put docxOpen(sFixtures & "/mergefields.docx") into tDoc
   stCheck tDoc > 0, "a template with Word's merge fields opens (every entry with a data descriptor)", docxLastError()
   stSame docxFields(tDoc), stLines("Title|FirstName|Last Name|order"), "its merge fields read as tags, the one inside an IF left alone"
   put "Dr" into tData["Title"]
   put "Ada" into tData["FirstName"]
   put "Lovelace" into tData["Last Name"]
   put "A-7" into tData["order"]
   stCheck docxFill(tDoc, tData), "it fills", docxLastError()
   stSame docxText(tDoc), stLines("Dr Ada Lovelace|Dear Ada,|Welcome back.|Your order A-7 has shipped."), "each field shows its value, the IF field its own result"
   stCheck docxMissingFields(tDoc) is empty, "nothing missing", docxMissingFields(tDoc)
   stCheck docxSave(tDoc, sOutDir & "/mergefields-filled.docx"), "it saves", docxLastError()
   get docxClose(tDoc)
end stMergeFields

-- Tags cut between their two opening braces, with no "{{" in any one run
-- of the document (0.1.1; before it, both were left unread).
command stSplitBraces
   local tDoc, tData
   put docxOpen(sFixtures & "/splitbraces.docx") into tDoc
   stCheck tDoc > 0, "a template whose tags are cut between their braces opens", docxLastError()
   stSame docxFields(tDoc), stLines("name|city"), "both tags are found, though no run holds a whole {{"
   put "Ada" into tData["name"]
   put "Leeds" into tData["city"]
   stCheck docxFill(tDoc, tData), "it fills", docxLastError()
   stSame docxText(tDoc), stLines("Dear Ada,|From Leeds."), "both tags show their values"
   stCheck docxMissingFields(tDoc) is empty, "nothing missing", docxMissingFields(tDoc)
   stCheck docxSave(tDoc, sOutDir & "/splitbraces-filled.docx"), "it saves", docxLastError()
   get docxClose(tDoc)
end stSplitBraces

-- Two documents open at once: each keeps its own missing tags (0.1.1;
-- before it, the last fill of either answered for both).
command stTwoDocuments
   local tDocA, tDocB, tData
   put docxOpen(sFixtures & "/splitbraces.docx") into tDocA
   put docxOpen(sFixtures & "/splitbraces.docx") into tDocB
   stCheck tDocA > 0 and tDocB > 0 and tDocA is not tDocB, "the same template opens twice", docxLastError()
   put "Ada" into tData["name"]
   stCheck docxFill(tDocA, tData), "the first fills without a city", docxLastError()
   put "Leeds" into tData["city"]
   stCheck docxFill(tDocB, tData), "the second fills with one", docxLastError()
   stSame docxMissingFields(tDocA), "city", "the first still lists its missing city"
   stCheck docxMissingFields(tDocB) is empty, "the second lists nothing", docxMissingFields(tDocB)
   get docxClose(tDocA)
   stCheck docxMissingFields(tDocB) is empty, "closing the first leaves the second as it was", docxMissingFields(tDocB)
   get docxClose(tDocB)
end stTwoDocuments

-- A .dotx: paragraphs and rows repeated, tag paragraphs and rows dropped
-- (but not one with a picture in it), a table and a cell emptied by a
-- section over nothing; then a merge, which repeats the picture and the
-- bookmark (tools/verify-output.py holds their ids unique).
command stLetter
   local tDoc, tData, tWant, tRecords, tText, tCount, tLine, tData2
   put docxOpenData(URL ("binfile:" & sFixtures & "/letter.dotx")) into tDoc
   stCheck tDoc > 0, "a .dotx template opens from bytes", docxLastError()
   stSame docxFields(tDoc), stLines("name|#sig|sig|#lines|.|#people|role|#none|x|y|greeting"), "its fields"
   stSame docxText(tDoc), stLines("Dear {{name}},| {{#sig}}|Signed for {{sig}}|{{/sig}}|{{#lines}}|- {{.}}|{{/lines}}|Name~Role|{{#people}}~|{{name}}~{{role}}|{{/people}}~|Before the empty table.|{{#none}}{{x}}~{{y}}{{/none}}|{{#none}} {{x}} {{/none}}~kept|{{greeting}}|Yours,"), "before a fill, docxText reads the template"
   put "Grace" into tData["name"]
   put "one" into tData["lines"][1]
   put "two" into tData["lines"][2]
   put "Ann" into tData["people"][1]["name"]
   put "Chair" into tData["people"][1]["role"]
   put "Bob" into tData["people"][2]["name"]
   put "Clerk" into tData["people"][2]["role"]
   -- A value beyond ASCII (a smiling face, U+263A) and one with a control
   -- character XML cannot hold (BEL), which is left out.
   put "Best wishes" & space & numToCodepoint(9786) & numToChar(7) into tData["greeting"]
   put "G. Hopper" into tData["sig"]
   stCheck docxFill(tDoc, tData), "the letter fills", docxLastError()
   put "Dear Grace,| |Signed for G. Hopper|- one|- two|Name~Role|Ann~Chair|Bob~Clerk|Before the empty table.|~kept|Best wishes" && numToCodepoint(9786) & "|Yours," into tWant
   stSame docxText(tDoc), stLines(tWant), "paragraphs and rows repeated, their tag lines gone, the empty table gone, the emptied cell kept"
   stSame docxMissingFields(tDoc), "none", "the section over nothing is listed"
   stCheck docxSave(tDoc, sOutDir & "/letter-filled.docx"), "the filled template saves", docxLastError()
   -- A merge: three records, a page each.
   put tData into tRecords[1]
   put tData into tData2
   put "Hedy" into tData2["name"]
   put "three" into tData2["lines"][1]
   delete variable tData2["lines"][2]
   put tData2 into tRecords[2]
   put "Rosalind" into tData2["name"]
   put tData2 into tRecords[3]
   stCheck docxFillAll(tDoc, tRecords), "three records merge into one document", docxLastError()
   put docxText(tDoc) into tText
   put 0 into tCount
   repeat for each line tLine in tText
      if tLine begins with "Dear " then add 1 to tCount
   end repeat
   stCheck tCount is 3, "the merge holds three letters", tCount
   stCheck line 1 of tText is "Dear Grace," and "Dear Hedy," is among the lines of tText and line -1 of tText is "Yours,", "in record order", line 1 of tText
   stCheck docxSave(tDoc, sOutDir & "/letters-merged.docx"), "the merge saves", docxLastError()
   get docxClose(tDoc)
end stLetter

-- Templates whose tags do not pair are refused by name, never guessed at.
command stBroken
   local tDoc
   put docxOpen(sFixtures & "/unclosed.docx") into tDoc
   stCheck tDoc > 0, "a template with an unclosed section still opens", docxLastError()
   stCheck docxFields(tDoc) is empty, "its fields are refused"
   stCheck "{{#items}} is never closed" is in docxLastError(), "and the reason names the section", docxLastError()
   stCheck docxFill(tDoc, empty) is false, "filling it is refused"
   get docxClose(tDoc)
   put docxOpen(sFixtures & "/crossed.docx") into tDoc
   stCheck docxFill(tDoc, empty) is false, "sections that cross are refused"
   stCheck "{{/a}} closes {{#b}}" is in docxLastError(), "and the reason names both", docxLastError()
   get docxClose(tDoc)
end stBroken

-- A mail merge of a size people make: a hundred letters into one document,
-- and fifty invoices filled one after another from one template. The times
-- are printed, not held to a bound (a CI runner's speed is nobody's).
command stVolume
   local tDoc, tRecords, tI, tStart, tText, tCount, tLine, tData
   put docxOpen(sFixtures & "/letter.dotx") into tDoc
   repeat with tI = 1 to 100
      put "Customer" && tI into tRecords[tI]["name"]
      put "line" && tI into tRecords[tI]["lines"][1]
      put "Ann" into tRecords[tI]["people"][1]["name"]
      put "Chair" into tRecords[tI]["people"][1]["role"]
   end repeat
   put the milliseconds into tStart
   stCheck docxFillAll(tDoc, tRecords), "a hundred records merge", docxLastError()
   put "INFO a merge of 100 letters took" && the milliseconds - tStart && "ms" & return after sOut
   put docxText(tDoc) into tText
   put 0 into tCount
   repeat for each line tLine in tText
      if tLine begins with "Dear Customer " then add 1 to tCount
   end repeat
   stCheck tCount is 100, "and hold a hundred letters", tCount
   stCheck docxSave(tDoc, sOutDir & "/letters-100.docx"), "and save", docxLastError()
   get docxClose(tDoc)
   put docxOpen(sFixtures & "/invoice.docx") into tDoc
   put "Widgets" into tData["items"][1]["description"]
   put the milliseconds into tStart
   repeat with tI = 1 to 50
      put "INV-" & tI into tData["number"]
      get docxFill(tDoc, tData)
      get docxSaveData(tDoc)
   end repeat
   put "INFO 50 invoices filled and saved one by one took" && the milliseconds - tStart && "ms" & return after sOut
   stCheck "INV-50" is in docxText(tDoc), "and the last of fifty invoices is the fiftieth", line 1 of docxText(tDoc)
   get docxClose(tDoc)
end stVolume

-- A document saved without a fill holds what it came with, and bytes that
-- docxt wrote open again in docxt.
command stRoundTrip
   local tDoc, tAgain, tBytes
   put docxOpen(sFixtures & "/invoice.docx") into tDoc
   stCheck docxSave(tDoc, sOutDir & "/invoice-unchanged.docx"), "an unfilled document saves", docxLastError()
   put docxSaveData(tDoc) into tBytes
   stCheck the number of bytes of tBytes > 1000, "and gives its bytes", the number of bytes of tBytes
   put docxOpenData(tBytes) into tAgain
   stCheck tAgain > 0, "bytes docxt wrote open in docxt", docxLastError()
   stSame docxText(tAgain), docxText(tDoc), "with the same text"
   get docxClose(tAgain)
   get docxClose(tDoc)
end stRoundTrip
