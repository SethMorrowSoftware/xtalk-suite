# spellxt API reference

The 29 public handlers, from the doc blocks in `src/spellxt.lcb` (the IDE dictionary reads the
same blocks; `tools/build-api-reference.py` writes this file from them, and its `--check` is a
gate). Read [getting-started.md](getting-started.md) first: it has the dictionaries and their
licenses, checking a field as someone types, suggestions, personal words and the limits.

## The library

### `spellABIVersion`

`spellABIVersion() returns Integer`

Returns the ABI number of the native library that is loaded.

Returns: The ABI number; this binding needs 1.

### `spellLibraryVersion`

`spellLibraryVersion() returns String`

Returns the versions of spellxt and of Hunspell inside the library, and the version of Unicode its letter tables are from.

Returns: Such as "spellxt ABI 1; Hunspell 1.7.6; Unicode 15.1.0".

It throws if the library on disk has a different ABI from this binding, which means the two come from different releases.

```
put spellLibraryVersion() into field "status"
```

### `spellLastError`

`spellLastError() returns String`

Returns why the last refused call was refused.

Returns: The reason (a file that could not be opened, a .dic that is not one, a handle that is not open), or empty if the last call that could fail did not.

A call that cannot do what it was asked returns 0, -1, false or empty; it never throws. This says what was wrong. One success leaves a note here too: `spellCheckText` on a text with more than a million misspelled words keeps the first million and says so.

```
put spellOpen(tAff, tDic) into sSpeller
if sSpeller is 0 then
   answer "The dictionary did not open:" && spellLastError()
end if
```

## Spellers

### `spellOpen`

`spellOpen(in pAffFile as String, in pDicFile as String) returns Integer`

Opens a dictionary and returns a speller for it.

- pAffFile: The full path of the dictionary's .aff file (its rules).
- pDicFile: The full path of its .dic file (its words).

Returns: A speller handle, or 0 if the dictionary could not be opened (`spellLastError` says why).

Any Hunspell dictionary opens, whether it came from `spellDictionaryURL`, from LibreOffice, or from a system folder such as /usr/share/hunspell. Its two files may be written in UTF-8 or in one of the 8-bit encodings Hunspell reads; every word still goes in and comes out as the engine's own text. Opening takes a moment for a large dictionary, so open it once and keep the handle. Up to 64 spellers can be open at once, one a language, and two are independent of each other. Close a speller with `spellClose`.

Load only dictionaries you trust: a dictionary file is data Hunspell reads closely, and one made to harm is not something it promises to withstand.

```
put specialFolderPath("documents") & "/MyApp/dictionaries" into tFolder
put spellOpen(tFolder & "/en.aff", tFolder & "/en.dic") into sSpeller
put spellCheck(sSpeller, "recieve") into tRight   -- false
put spellSuggest(sSpeller, "recieve") into tWords -- receive, ...
```

### `spellClose`

`spellClose(in pSpeller as Integer) returns nothing`

Closes a speller.

- pSpeller: A speller handle from `spellOpen`.

The words added to it with `spellAddWord` go with it: a stack that wants to keep them saves them itself (see `spellAddWords`). Closing a handle that is not open does nothing. Call `spellCloseAll` when your stack closes.

```
spellClose sSpeller
put 0 into sSpeller
```

### `spellCloseAll`

`spellCloseAll() returns Integer`

Closes every open speller.

Returns: How many were open.

```
on closeStack
   get spellCloseAll()
   pass closeStack
end closeStack
```

### `spellOpenCount`

`spellOpenCount() returns Integer`

Returns how many spellers are open.

Returns: The number of open spellers, in the whole application.

### `spellIsOpen`

`spellIsOpen(in pSpeller as Integer) returns Boolean`

Says whether a handle is an open speller.

- pSpeller: A speller handle from `spellOpen`.

Returns: True if it is open; false for 0, for a closed handle and for any other number.

### `spellAddDictionary`

`spellAddDictionary(in pSpeller as Integer, in pDicFile as String) returns Boolean`

Adds the words of one more .dic file to a speller.

- pSpeller: A speller handle from `spellOpen`.
- pDicFile: The full path of a .dic file: a list of names, the terms of a trade.

Returns: True if the file was read; false if it could not be (`spellLastError` says why).

The file is read with the rules of the speller's own .aff, so it must be written for the same language and in the same encoding. Like every .dic file, it begins with a line that holds its number of words. A stack that makes one encodes it with textEncode and puts it into url "binfile:", as the guide shows. What url "file:" writes is in the system's own encoding, and on a Mac its lines end in a way Hunspell cannot read; such a file is refused.

```
get spellAddDictionary(sSpeller, tFolder & "/medical.dic")
```

### `spellEncoding`

`spellEncoding(in pSpeller as Integer) returns String`

Returns the encoding a speller's dictionary is written in.

- pSpeller: A speller handle from `spellOpen`.

Returns: "UTF-8", or the name of an 8-bit encoding such as "ISO8859-1" or "KOI8-R"; empty for a handle that is not open.

This is only something to show. Whatever it says, you give and get ordinary text: spellxt converts on the way in and on the way out. A word with a letter that an 8-bit dictionary cannot write is simply not in that dictionary.

## One word

### `spellCheck`

`spellCheck(in pSpeller as Integer, in pWord as String) returns Boolean`

Says whether a word is spelled correctly.

- pSpeller: A speller handle from `spellOpen`.
- pWord: One word.

Returns: True if the dictionary accepts the word. False if it does not, and also if the call was refused: no word, a word longer than 256 bytes, a handle that is not open (then `spellLastError` is not empty).

The dictionary is asked about exactly this word, with the help a person needs: a typographic apostrophe matches a plain one and the other way round (and Hebrew's own two marks match the plain ones its dictionaries use), a letter with accents matches whether it was typed as one character or as several, a soft hyphen or a zero-width joiner inside the word is not seen, and the typographic hyphens are the hyphen. Capitals follow Hunspell's rules: "hello", "Hello" and "HELLO" are right where the dictionary lists "hello", and "paris" is wrong where it lists "Paris".

To check a sentence or a field, use `spellCheckText`, which also knows what is a word, what is not, and what no dictionary can judge.

```
if not spellCheck(sSpeller, the selectedText) then
   put spellSuggest(sSpeller, the selectedText) into field "suggestions"
end if
```

### `spellSuggest`

`spellSuggest(in pSpeller as Integer, in pWord as String) returns String`

Returns the words Hunspell suggests for a misspelled word.

- pSpeller: A speller handle from `spellOpen`.
- pWord: One word.

Returns: The suggestions, one a line, the most likely first; empty if there is none.

Hunspell gives at most fifteen. They are written with the kind of apostrophe the word was typed with. A word with a capital is taken for a name first: for "Teh" the list begins with "Te", and "The" is further down. For a long word in a large dictionary this can take a moment, so ask when a person asks (a right-click on a marked word), not for every wrong word of a text.

```
put spellSuggest(sSpeller, the selectedText) into field "suggestions"
get line 1 of spellSuggest(sSpeller, "recieve")   -- receive
```

### `spellStem`

`spellStem(in pSpeller as Integer, in pWord as String) returns String`

Returns the stems of a word: the dictionary words it is made from.

- pSpeller: A speller handle from `spellOpen`.
- pWord: One word.

Returns: The stems, one a line ("dogs" gives "dog"); empty for a word the dictionary does not know.

Useful for a search that should find "run" in "running". How good the answer is depends on the dictionary: some describe their language in depth and some only list words.

```
put spellStem(sSpeller, "dictionaries")   -- dictionary
```

### `spellAnalyze`

`spellAnalyze(in pSpeller as Integer, in pWord as String) returns String`

Returns Hunspell's analysis of a word.

- pSpeller: A speller handle from `spellOpen`.
- pWord: One word.

Returns: One reading a line, in Hunspell's own notation, such as " st:dog fl:S" (the stem "dog", with the ending the dictionary calls S); empty for a word the dictionary does not know.

What a reading holds is the dictionary's business: the stem (st:), the rules applied (fl:), and for rich dictionaries the part of speech (po:) and more.

## A person's own words

### `spellAddWord`

`spellAddWord(in pSpeller as Integer, in pWord as String) returns Boolean`

Adds a word to a speller, so that it is right from now on.

- pSpeller: A speller handle from `spellOpen`.
- pWord: The word to accept.

Returns: True if it was added.

The word lasts until the speller is closed: nothing is written to the dictionary's files. Keep a person's words yourself (in a file, in a custom property) and hand them all back with `spellAddWords` after `spellOpen`. The word is accepted in the capitals Hunspell's rules allow: add "blog" and "Blog" and "BLOG" are right too. It is right with a plain and with a typographic apostrophe, whichever you add it with.

```
get spellAddWord(sSpeller, "OpenXTalk")
put "OpenXTalk" & return after sMyWords   -- keep it for next time
```

### `spellAddWordLike`

`spellAddWordLike(in pSpeller as Integer, in pWord as String, in pModel as String) returns Boolean`

Adds a word that takes the endings of a word the dictionary has.

- pSpeller: A speller handle from `spellOpen`.
- pWord: The word to accept.
- pModel: A word of the dictionary whose forms the new word should have.

Returns: True if it was added; false if the model is not a word of the dictionary.

With "log" as its model, "blog" is accepted with every ending and prefix the dictionary gives "log".

```
get spellAddWordLike(sSpeller, "blog", "log")
put spellCheck(sSpeller, "blogs")   -- true, as "logs" is
```

### `spellRemoveWord`

`spellRemoveWord(in pSpeller as Integer, in pWord as String) returns Boolean`

Makes a word wrong from now on, whatever the dictionary says.

- pSpeller: A speller handle from `spellOpen`.
- pWord: The word to refuse.

Returns: True if the call was taken.

Like an added word, this lasts until the speller is closed. The word is wrong with either kind of apostrophe, and `spellCheckText` marks it even if it is a single letter or a Roman number, which are left alone otherwise. Adding the word again with `spellAddWord` undoes it.

```
get spellRemoveWord(sSpeller, "alot")
```

### `spellAddWords`

`spellAddWords(in pSpeller as Integer, in pWords as String) returns Integer`

Adds a whole list of words to a speller.

- pSpeller: A speller handle from `spellOpen`.
- pWords: The words, one a line. A line "word" adds the word; "word/model" adds it with the endings of the model, as `spellAddWordLike` does; "*word" makes the word wrong, as `spellRemoveWord` does.

Returns: The number of lines taken; -1 if the list itself was refused.

This is the form of a Hunspell personal dictionary, so a list kept by another program can be read as it is. Empty lines are skipped. A line that cannot be taken (a model that is not a word) is skipped too, and `spellLastError` then names the first such line.

```
put spellOpen(tAff, tDic) into sSpeller
get spellAddWords(sSpeller, textDecode(url ("binfile:" & tFolder & "/my-words.txt"), "UTF-8"))
```

## What a text's check passes over

### `spellSetOption`

`spellSetOption(in pSpeller as Integer, in pName as String, in pValue as Boolean) returns Boolean`

Sets what `spellCheckText` passes over.

- pSpeller: A speller handle from `spellOpen`.
- pName: "ignoreNumbers" (words with a digit in them, such as "mp3" and "3rd"; on at first), "ignoreUppercase" (words all in capitals, such as "NASA"; off at first) or "ignoreAddresses" (web and mail addresses; on at first).
- pValue: True to pass them over, false to check them.

Returns: True if the option was set; false for a name that is not one.

An option belongs to one speller and changes only what `spellCheckText` does. `spellCheck` always asks about the word it is given. The small lowered digits of a chemical formula count as digits, and so do the ordinal signs of Spanish, Italian and Portuguese (a small raised a or o). A small raised digit does not: it is a footnote's.

```
get spellSetOption(sSpeller, "ignoreUppercase", true)
```

### `spellOption`

`spellOption(in pSpeller as Integer, in pName as String) returns Boolean`

Returns one of a speller's options.

- pSpeller: A speller handle from `spellOpen`.
- pName: "ignoreNumbers", "ignoreUppercase" or "ignoreAddresses".

Returns: True if that kind of word is passed over; false if it is checked, and also for a name that is not an option (then `spellLastError` is not empty).

## A whole text

### `spellCheckText`

`spellCheckText(in pSpeller as Integer, in pText as String) returns String`

Checks a text and returns the places of its misspelled words.

- pSpeller: A speller handle from `spellOpen`.
- pText: The text: of a field, as a rule.

Returns: One line for each misspelled word, "start,end": its first and its last char, counted as a field counts them. Empty if nothing is wrong, and also if the call was refused (then `spellLastError` is not empty).

What comes back is what a field's flaggedRanges takes, so one line marks every misspelled word with the engine's own red underline. Run it again after the text has changed: a short while after the last key pressed is a good moment. Words asked before are remembered, so checking the same field again costs very little.

It knows what a word is. A word with a hyphen is asked whole and then part by part, and only the wrong part is marked, so "well-knwon" marks "knwon". An abbreviation is asked with its stop ("etc.", "e.g."), and a word with the hyphen or the apostrophe that touches it, because some dictionaries list words that way (German "Schul-", as in "Schul- und Kindergarten"). Apostrophes, soft hyphens and accents are handled as in `spellCheck`. Where a dictionary has no word with an apostrophe at all (German's, Spanish's and Russian's do not), the parts on either side of one are asked instead.

It marks nothing that no dictionary can judge: a single letter ("plan B"), a Roman number in capitals ("XIV"), a number, and text in scripts written without spaces between words (Chinese, Japanese, Thai and others), whose words Hunspell has no way to find. Words with digits, web addresses and mail addresses are passed over unless `spellSetOption` says otherwise.

The places are right in every engine and for any text, with emoji and combined characters too: where a line holds more than plain characters, this handler counts its chars with the engine's own rules. `spellMisspelledWords` then lists the words themselves. A text of up to 64 MB is taken.

```
on checkBody
   set the flaggedRanges of field "Body" to spellCheckText(sSpeller, the text of field "Body")
end checkBody
```

### `spellMisspelledWords`

`spellMisspelledWords() returns String`

Returns the misspelled words the last `spellCheckText` found.

Returns: Each different misspelled word once, one a line, in the order they first appear in the text; empty if there was none.

It answers for the most recent `spellCheckText`, whichever speller that was for.

```
get spellCheckText(sSpeller, the text of field "Body")
put the number of lines of spellMisspelledWords() && "words to look at" into field "status"
```

## The dictionaries a stack can download

### `spellDictionaryList`

`spellDictionaryList() returns String`

Lists the dictionaries spellxt knows where to download.

Returns: Their tags, one a line: a language code such as en, de or fr, sometimes with a region (en-GB, pt-PT) or a variant.

These are the dictionaries of the open collection at github.com/wooorm/dictionaries, all in UTF-8, each at a fixed revision. No dictionary is inside spellxt: a stack downloads the ones it needs with `spellDictionaryURL`. Any other Hunspell dictionary works as well; this list is only the ones spellxt can name and verify.

```
repeat for each line tTag in spellDictionaryList()
   put tTag & tab & spellDictionaryName(tTag) & tab & spellDictionaryLicense(tTag) & return after tMenu
end repeat
```

### `spellDictionaryName`

`spellDictionaryName(in pTag as String) returns String`

Returns the language of a dictionary in the list, in English.

- pTag: A tag from `spellDictionaryList`, in any case, such as "en-GB".

Returns: Such as "English (United Kingdom)"; empty for a tag that is not in the list.

The tag "en" is American English, and "pt" is Brazilian Portuguese ("pt-PT" is European).

### `spellDictionaryLicense`

`spellDictionaryLicense(in pTag as String) returns String`

Returns the license of a dictionary in the list.

- pTag: A tag from `spellDictionaryList`.

Returns: The license its authors gave it, as an SPDX expression such as "MPL-2.0" or "(GPL-2.0 OR LGPL-2.1)"; empty for a tag that is not in the list.

Each dictionary has a license of its own, and it is not spellxt's. Downloading one for a person to use asks nothing of you. If you ship a dictionary inside an application, its license applies to that copy: read it first (`spellDictionaryURL` with the part "license" gives its full text), and ship that text with the dictionary.

```
put spellDictionaryLicense("de")   -- (GPL-2.0 OR GPL-3.0)
```

### `spellDictionaryURL`

`spellDictionaryURL(in pTag as String, in pPart as String) returns String`

Returns the address to download one file of a dictionary from.

- pTag: A tag from `spellDictionaryList`.
- pPart: "aff" for the dictionary's rules, "dic" for its words, or "license" for the text of its license.

Returns: An https address; empty for a tag or a part that does not exist (two dictionaries have no license file where they come from).

A dictionary is its "aff" and its "dic" file: download both, once, into a folder of your own, and keep its license text beside them. The address names a fixed revision, so the file it gives never changes. This only builds the address; nothing is downloaded. `spellDictionaryBytes` tells how big the file is.

```
put spellDictionaryURL("en", "aff") into tAddress
put url tAddress into tData
if spellDictionaryVerify("en", "aff", tData) then
   put tData into url ("binfile:" & tFolder & "/en.aff")
end if
```

### `spellDictionaryBytes`

`spellDictionaryBytes(in pTag as String, in pPart as String) returns Integer`

Returns the size of one file of a dictionary.

- pTag: A tag from `spellDictionaryList`.
- pPart: "aff", "dic" or "license".

Returns: The file's size in bytes; 0 for a license file that does not exist, and -1 for a tag or a part that does not.

```
put spellDictionaryBytes("de", "aff") + spellDictionaryBytes("de", "dic") into tBytes
answer "German is a download of" && round(tBytes / 1048576, 1) && "MB."
```

### `spellDictionaryVerify`

`spellDictionaryVerify(in pTag as String, in pPart as String, in pData as Data) returns Boolean`

Says whether downloaded data is the file of the list that it should be.

- pTag: A tag from `spellDictionaryList`.
- pPart: "aff", "dic" or "license".
- pData: The data that was downloaded.

Returns: True if it is that file, whole and unchanged. False if it is not (`spellLastError` says whether its size or its content differs), and for a tag or a part that does not exist.

spellxt carries the size and the SHA-256 of every file in its list. Check each download before you save it: a download cut short opens as a dictionary with fewer words, and says nothing.

```
put url spellDictionaryURL("fr", "dic") into tData
if not spellDictionaryVerify("fr", "dic", tData) then
   answer "The download did not arrive whole. Please try again."
   exit mouseUp
end if
put tData into url ("binfile:" & tFolder & "/fr.dic")
```

### `spellDataMatches`

`spellDataMatches(in pData as Data, in pSHA256 as String) returns Boolean`

Says whether data has a given SHA-256.

- pData: The data: a file that was downloaded, as a rule.
- pSHA256: The SHA-256 its publisher gives for it, as 64 hex digits in either case.

Returns: True if the data has that SHA-256. False if it has not, and also if pSHA256 is not 64 hex digits (then `spellLastError` is not empty).

For a dictionary from somewhere else whose publisher states its checksum. The comparison is made on the bytes: comparing two checksums as text in script can call different ones equal, because the engine reads some of them as numbers.

```
put url ("binfile:" & tFile) into tData
if not spellDataMatches(tData, tPublishedSum) then
   answer "This is not the file its publisher made."
end if
```
