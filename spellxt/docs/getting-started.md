# Getting started with spellxt

spellxt checks spelling. It is Hunspell inside your stack, so nothing a person types is sent
anywhere. This page goes from nothing to a field whose misspelled words are underlined as
someone types, then covers the rest: suggestions, a person's own words, what counts as a
word, more than one language, and the limits.

Install the extension first: the [README](../README.md#install) says how. Every handler is
listed in [api-reference.md](api-reference.md), and `examples/spellxt-demo.livecodescript` is
everything on this page in one window.

## The conventions

- **A speller is a number.** `spellOpen` opens a dictionary and returns its number; the
  handlers that ask it something take that number first. Close it with `spellClose` (in
  `closeStack`, say): nothing closes it for you.
- **Nothing throws.** A call that cannot do what it was asked returns 0, -1, false or empty,
  and `spellLastError()` says why. The one exception is a native library from a different
  release than the binding: the first call throws and names the ABI it needs.
- **Every parameter is typed.** A speller must be a number: empty is an engine error at the
  call, before spellxt sees it. So keep `0` in a variable that holds no speller, not empty; 0
  and a closed speller are harmless everywhere. Do not count on `try` instead: LiveCode
  Community 9 and OpenXTalk throw such an error a second time, at your next call to any
  extension (OXT-Beyond does not).
- **Words and texts are ordinary text.** Whatever a dictionary's files are written in, you
  give and get the engine's own text.

## 1. Get a dictionary

spellxt carries no dictionary. Hunspell needs two files for a language, an `.aff` (its rules)
and a `.dic` (its words), and a stack downloads the ones it needs, once, into a folder of its
own. spellxt knows where 90 of them are, in the open collection at
github.com/wooorm/dictionaries, all in UTF-8: [dictionaries.md](dictionaries.md) lists them,
and `spellDictionaryList()` gives their tags to a script (`en`, `en-GB`, `de`, `fr`, `es`,
`pt`, `pt-PT`, `ru`, `uk`, ...).

```livecodescript
function dictionaryFolder
   local tFolder
   put specialFolderPath("documents") & "/MyStack dictionaries" into tFolder
   if there is not a folder tFolder then create folder tFolder
   return tFolder
end dictionaryFolder

-- Downloads one dictionary if it is not here yet. Empty when it is here now,
-- and why not otherwise.
function fetchDictionary pTag
   local tPart, tFile, tData
   if spellDictionaryName(pTag) is empty then return "No dictionary is tagged" && pTag
   repeat for each item tPart in "license,aff,dic"
      if spellDictionaryBytes(pTag, tPart) <= 0 then next repeat
      put dictionaryFolder() & "/" & pTag & "." & tPart into tFile
      if there is a file tFile then next repeat
      put url spellDictionaryURL(pTag, tPart) into tData
      if not spellDictionaryVerify(pTag, tPart, tData) then
         return "The" && pTag && "dictionary did not arrive whole:" && spellLastError()
      end if
      put tData into url ("binfile:" & tFile)
   end repeat
   return empty
end fetchDictionary
```

What matters in those lines:

- **The address never changes what it gives.** `spellDictionaryURL` names a fixed revision of
  the collection, so a file can be kept for good. It only builds the address; your script
  does the download, with `url` here or with curlxt or tsNet where you want progress.
- **Check every download before you save it.** spellxt carries the size and the SHA-256 of
  each file, and `spellDictionaryVerify` compares them. A download cut short still opens, as
  a dictionary with fewer words, and says nothing.
- **Keep the license beside the words.** Each dictionary has the license its authors gave it,
  which is not spellxt's: `spellDictionaryLicense("de")` names it, and the part `"license"`
  is its full text (two dictionaries, `et` and `eu`, have no license file where they come
  from, which is why the loop skips a part of 0 bytes). A stack that downloads a dictionary
  onto the computer it runs on passes nothing on. A standalone that carries a dictionary
  inside itself gives it to other people, so that dictionary's license applies to it: several
  are GPL, LGPL or AGPL. Read it first, and ship its text with the files.
- **`specialFolderPath("documents")`**, because `specialFolderPath("support")` is empty on
  Linux (seen on OXT-Beyond 0.2.7-rc.6 and 0.2.10, 2026-12-26), and a path built from it would
  begin at the root of the disk.
- **`spellDictionaryBytes`** tells how big a file is before you download it. English is
  about half a megabyte, nine dictionaries in ten are under six, and the largest (Greek and
  Mongolian) are 16 to 19.

Any other Hunspell dictionary works as well: `spellOpen` takes the paths of an `.aff` and a
`.dic` file from anywhere, LibreOffice's or the ones a Linux system keeps in
`/usr/share/hunspell`, in UTF-8 or in one of the 8-bit encodings Hunspell reads
(`spellEncoding` says which a speller's is). Where a publisher states a file's SHA-256,
`spellDataMatches` checks a download against it. One warning: Hunspell reads an `.aff` as far
as its first mistake and says nothing about it, so a dictionary that accepts "member" and
marks "members" probably has one. The ones spellxt downloads have none
([dictionaries.md](dictionaries.md) tells of two that did).

A stack can make a `.dic` of its own, the names of a club or the terms of a trade, and add it
to an open speller. The first line is the number of words, then one word a line:

```livecodescript
put (the number of lines of tNames) & return & tNames & return into tDic
put textEncode(tDic, "UTF-8") into url ("binfile:" & tFolder & "/names.dic")
get spellAddDictionary(sSpeller, tFolder & "/names.dic")
```

Write it with `binfile:`, never `file:`. `url "file:"` writes in the system's own encoding,
where accents go wrong, and on a Mac it ends a line in a way Hunspell cannot read: spellxt
refuses such a file and `spellLastError` says why.

## 2. Open it and ask about a word

```livecodescript
local sSpeller

on openStack
   local tWhy, tBase
   put 0 into sSpeller
   put fetchDictionary("en") into tWhy
   if tWhy is not empty then
      answer tWhy
      exit openStack
   end if
   put dictionaryFolder() & "/en" into tBase
   put spellOpen(tBase & ".aff", tBase & ".dic") into sSpeller
   if sSpeller is 0 then answer "The dictionary did not open:" && spellLastError()
end openStack

on closeStack
   spellClose sSpeller
   put 0 into sSpeller
end closeStack
```

```livecodescript
put spellCheck(sSpeller, "receive")       -- true
put spellCheck(sSpeller, "recieve")       -- false
put spellSuggest(sSpeller, "recieve")     -- receive, and more, one a line
```

Opening reads the whole dictionary, which takes a moment for a large one, so open it once
and keep the number. `spellCheck` asks about one word, with the help a person needs: a
typographic apostrophe matches a plain one, a letter with accents matches whether it was typed
as one character or as several, and capitals follow Hunspell's rules ("hello", "Hello" and
"HELLO" are right where the dictionary lists "hello"; "paris" is wrong where it lists
"Paris").

## 3. Check a field as someone types

`spellCheckText` checks a whole text and returns the places of its misspelled words, one
line each, `start,end`: the first and the last char of the word, counted as a field counts
them. That is exactly what a field's `flaggedRanges` takes, and the engine draws its own red
underline under each:

```livecodescript
local sPending

on textChanged   -- the engine sends it to a field that was typed in
   if the short name of the target is not "Body" then pass textChanged
   if sPending is not empty then cancel sPending
   send "checkBody" to me in 250 milliseconds
   put the result into sPending
end textChanged

on checkBody
   put empty into sPending
   set the defaultStack to the short name of this stack
   set the flaggedRanges of field "Body" to spellCheckText(sSpeller, the text of field "Body")
end checkBody
```

- **Wait until the keys rest.** Each key press takes back the check the one before it asked
  for, so a fast typist starts none; a quarter of a second after the last key is a good
  moment. The engine moves the underlines along with the text in the meantime.
- **A check is of the whole text, and that is cheap.** Words asked before are remembered, so
  checking a field again costs very little: a page takes a few milliseconds at most. On one
  machine (OXT-Beyond 0.2.7-rc.6's Linux server engine, 2026-12-26, each run three times)
  96,000 words of a repeated paragraph took 17 to 22 milliseconds, and 49,568 different
  words 52 to 59 the first time and 15 to 16 the next.
- **Thousands of underlines cost more than the check.** On the same runs the engine took 5
  milliseconds to take 120 ranges as a field's `flaggedRanges`, about 50 for 1,200 and about
  two seconds for 12,000. A text with thousands of mistakes is rare; where yours can be one,
  flag the lines in view, or the first few hundred ranges.
- **The places are right whatever the text holds**: emoji, flags, an accent typed as its own
  character, Korean typed letter by letter. spellxt asks the engine itself how a line with
  such characters counts.
- **`flaggedRanges` replaces** the underlines that were there, and empty takes them all away.
- **`textChanged` is not sent for a change a script makes.** After your own `put ... into
  field "Body"`, call `checkBody` yourself. `closeStack` should `cancel sPending`.
- **Pin the stack in a handler a timer calls.** `checkBody` arrives by `send ... in`, when
  another stack may be in front, so it sets `the defaultStack` before it names a field.
- **Never give `flaggedRanges` a range that runs backwards.** `set the flaggedRanges of
  field "Body" to "5,2"` stopped the engine outright (OXT-Beyond 0.2.7-rc.6 and 0.2.10,
  Linux, 2026-12-26). `spellCheckText` never returns one; take care if you build ranges
  yourself.

`spellMisspelledWords()` gives the misspelled words the last check found, each once, in the
order they appear: for a count, or a list beside the text.

## 4. Suggestions for the word the caret is in

The engine sends `selectionChanged` when the caret moves. `the selectedChunk of field "Body"`
is `char 9 to 8 of field 1` for a caret before char 9, and empty when the selection is in
another field, so its second word is where the caret is:

```livecodescript
local sFrom, sTo

on selectionChanged
   local tAt, tLine
   if the short name of the target is not "Body" then pass selectionChanged
   put 0 into sFrom
   put empty into field "Suggestions"
   put word 2 of the selectedChunk of field "Body" into tAt
   if tAt is not a number then exit selectionChanged
   repeat for each line tLine in the flaggedRanges of field "Body"
      -- a caret just after a word's last letter is still in the word
      if tAt >= item 1 of tLine and tAt <= item 2 of tLine + 1 then
         put item 1 of tLine into sFrom
         put item 2 of tLine into sTo
         put spellSuggest(sSpeller, char sFrom to sTo of field "Body") into field "Suggestions"
         exit repeat
      end if
   end repeat
end selectionChanged

on mouseUp   -- a click on a line of the list field "Suggestions" puts that word in
   local tLine
   if the short name of the target is not "Suggestions" then pass mouseUp
   put the hilitedLine of field "Suggestions" into tLine
   if sFrom is 0 or tLine is empty then exit mouseUp
   put line tLine of field "Suggestions" into char sFrom to sTo of field "Body"
   checkBody
end mouseUp
```

These handlers are in ONE script, the card's or the stack's, because they share `sSpeller`,
`sFrom` and `sTo`: a message a field does not handle goes on to them, and `the target` says
which field it was for.

Hunspell gives at most fifteen suggestions, the most likely first. For a long word in a large
dictionary that can take a moment, so ask when a person asks, as here, not for every wrong
word of a text.

Show several of them, not only the first. A word with a capital is taken for a name first: for
"teh" the list begins with "the", and for "Teh" it begins with "Te" and "Th", with "The" further
down. That is right for names and less so at the start of a sentence (measured with the English
dictionary, 2026-12-26: the right word was the first for 95 of 100 slips made in names, and
among 2,184 real slips in ordinary words for 87 of 100 written small and 82 with a capital; it
was among the first five for 94 or more of 100 in every case).

## 5. A person's own words

```livecodescript
command addToMyWords pWord
   local tFile, tHave
   if not spellAddWord(sSpeller, pWord) then exit addToMyWords
   put dictionaryFolder() & "/my-words.txt" into tFile
   if there is a file tFile then put textDecode(url ("binfile:" & tFile), "UTF-8") into tHave
   put pWord & return after tHave
   put textEncode(tHave, "UTF-8") into url ("binfile:" & tFile)
   checkBody
end addToMyWords
```

A word added lasts until the speller is closed; nothing is written to the dictionary's
files. So keep a person's words yourself, as above, and hand them all back after `spellOpen`:

```livecodescript
put dictionaryFolder() & "/my-words.txt" into tFile
if there is a file tFile then
   get spellAddWords(sSpeller, textDecode(url ("binfile:" & tFile), "UTF-8"))
end if
```

`spellAddWords` takes one word a line, in the form of a Hunspell personal dictionary, so a
list kept by another program can be read as it is: a line `blog/log` adds "blog" with the
endings the dictionary gives "log" (as `spellAddWordLike` does), and a line `*alot` makes
"alot" wrong (as `spellRemoveWord` does). Lines may end the Windows way or the old Mac way,
and a byte order mark at the start of the list is passed over.

## 6. What a check passes over

`spellCheckText` does not mark:

| What | Such as | Option | At first |
|---|---|---|---|
| a word with a digit in it | mp3, 3rd, B12, H₂O, 1º | `ignoreNumbers` | passed over |
| a web or a mail address | www.example.org, me@example.org | `ignoreAddresses` | passed over |
| a word all in capitals | NASA, HTML | `ignoreUppercase` | checked |

`get spellSetOption(sSpeller, "ignoreUppercase", true)` changes one, for that speller.
`spellCheck` always asks about the word it is given.

Turn `ignoreUppercase` on for Greek and Turkish. Greek in capitals leaves its accents out, so
its dictionary has "Αθήνα" and not "ΑΘΗΝΑ", and Hunspell does not find a Turkish name in
capitals that begins with İ ("İstanbul" is right, "İSTANBUL" is not).

Three more things are never marked, because no dictionary can say that they are wrong: a
single letter ("plan B", "J. S. Bach"), a Roman number in capitals ("Louis XIV"), and text in
a script written without spaces between words (section 7). To have one letter or number
marked all the same, make it wrong yourself: `get spellRemoveWord(sSpeller, "XIV")`.

## 7. What counts as a word

A text is cut into words by spellxt itself, with Unicode's own letter tables (Unicode
15.1.0), the same way on every platform:

- **A word is letters and the marks on them.** Everything else ends it: spaces, punctuation,
  symbols, emoji.
- **An apostrophe inside a word stays in it** ("don't", "l'eau"), plain or typographic, and
  either one matches a dictionary that lists the other. So does the one some Breton and
  Ukrainian texts have (ʼ, U+02BC), and Hebrew's own two marks (׳ and ״) match the ' and the "
  its dictionaries write.
- **Where a dictionary has no word with an apostrophe at all**, as the German, Spanish and
  Russian ones do not, it cannot know "geht's", so the parts on either side of the apostrophe
  are asked instead.
- **A hyphenated word is asked whole first**, because a dictionary may list it that way. If
  that is wrong its parts are asked one by one and only the wrong ones are marked:
  "well-knwon" underlines "knwon".
- **A word that is wrong by itself is asked with the hyphen or the apostrophe that touches
  it**, because a dictionary may list it only so: German "Schul-" in "Schul- und
  Kindergarten", the Hebrew abbreviations that end in a mark.
- **A full stop after a word is tried with it**, which is how "etc." is found, and letters
  joined by single dots are tried as one word ("e.g.", "U.S.A.").
- **A letter with accents matches however it is written**, as one character or as several, in
  the text and in the dictionary alike. Windows' Vietnamese keyboard types ộ in two, and the
  ancient Greek, Bengali, Assamese and Punjabi dictionaries write some letters in a way of
  their own.
- **A soft hyphen or a zero-width joiner inside a word is not seen.**
- **Text in a script written without spaces between words is passed over**: Chinese,
  Japanese, Thai, Lao, Khmer, Burmese, Tibetan. Hunspell cannot find where a word ends
  there, so spellxt never marks such text.
- **A dictionary's own word characters are kept** (the `WORDCHARS` of its `.aff`, such as
  Catalan's middle dot).

These are the rules of `spellCheckText`, which finds the words in a text. `spellCheck` cuts
nothing up: it asks about exactly the word it is given, so `spellCheck(sGerman, "Schul")` is
false, and `spellCheck(sGerman, "Schul-")` is true. The apostrophes, the soft hyphens and the
accents are the same in both.

## 8. More than one language

Up to 64 spellers can be open at once, and two share nothing. For a text in two languages,
check it with one and ask the other about what was marked:

```livecodescript
function wrongInBoth pText
   local tLine, tWord, tKeep
   repeat for each line tLine in spellCheckText(sEnglish, pText)
      -- with the char on either side of it: German has "Schul-" and not "Schul"
      put char (item 1 of tLine - 1) to (item 2 of tLine + 1) of pText into tWord
      if spellCheckText(sGerman, tWord) is not empty then put tLine & return after tKeep
   end repeat
   delete the last char of tKeep
   return tKeep
end wrongInBoth
```

## 9. Stems and analysis

`spellStem(sSpeller, "dictionaries")` gives "dictionary": the dictionary words a word is made
from, for a search that should find "run" in "running". `spellAnalyze` gives Hunspell's own
description of a word. How good either is depends on the dictionary: some describe their
language in depth and some only list words.

## The limits

Each is a refusal with a reason in `spellLastError()`, never a crash.

| What | Limit |
|---|---|
| spellers open at once | 64 |
| one word (`spellCheck`, `spellSuggest`, `spellAddWord`, ...) | 256 bytes of UTF-8 |
| one text for `spellCheckText` | 64 MB of UTF-8 |
| misspelled words kept from one text | the first 1,000,000 (and `spellLastError()` says so) |
| one list for `spellAddWords` | 16 MB |
| an `.aff` file, a `.dic` file | 256 MB, 1 GB |

There is no thread in spellxt: every call runs to its end before it returns.

**A dictionary is trusted.** spellxt refuses a file that is plainly not a dictionary (one
that is not text, or is too big). What a damaged one does was tried: 81,020 copies of 268
dictionaries, each with a few random wounds, were opened and asked things under memory
checkers (2026-12-26, on Linux), and every one was refused or answered, with no crash. That
is no promise about a file someone made to break a program: Hunspell's security policy covers
words checked against a dictionary installed the normal way, not that. Open dictionaries you
chose, and check a downloaded one with `spellDictionaryVerify` (or `spellDataMatches`) before
you open it.
