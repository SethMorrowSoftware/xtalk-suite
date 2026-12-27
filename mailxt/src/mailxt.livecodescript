script "mailxt"
-- mailxt.livecodescript - the mail kit: compose, send, read, sign in.
--
-- WHAT IT IS. One script library, pure LiveCodeScript, for the jobs a
-- business app has with email: compose a message (plain text, HTML or
-- both, with attachments and inline pictures), send it over SMTP, read a
-- mailbox over IMAP, take a received message apart, and sign in to Gmail
-- and Microsoft 365 with OAuth2, which both now prefer to passwords.
--
-- WHY ENGINE SOCKETS AND NOT CURLXT (decided 2026-11-30). The kit was asked
-- for "over curlxt". curlxt's libcurl is built with IMAP compiled out and
-- its option table has no XOAUTH2 bearer, so reading mail and OAuth2 sign-in
-- would have needed a native change, an ABI bump and a rebuild of every
-- committed curlxt library (and of OXT-Beyond, which ships it built in).
-- The engine's own sockets do everything here: plain TCP, implicit TLS
-- (`open secure socket`), STARTTLS (`secure socket`) with the host name
-- verified, binary-exact reads. They exist unchanged in OXT-Beyond,
-- HyperXTalk and LiveCode Community 9, so this one file works in all three
-- with no extension beside it. The probes behind that choice are in
-- docs/engine-findings.md.
--
-- THE ENGINE TRAPS IT IS BUILT AROUND (docs/engine-findings.md has each).
-- A BLOCKING `read from socket ... until crlf` never times out, so no read
-- here blocks on a condition: reads are the message form, and every wait is
-- `wait until ... with messages` against a deadline, so a silent server
-- costs one timeout and the app keeps running. TLS is always `secure socket
-- ... with verification for host` on a socket opened plain, and its
-- handshake is driven by a WRITE: with a message read pending the engine
-- drops a failed host-name check, and engines before OXT-Beyond 0.2.8 (so
-- HyperXTalk and LiveCode 9 too) hold back every write that follows a read
-- that found no data.
--
-- CONVENTIONS. Public names begin with "mail". Commands that talk to a
-- server return their value in `it` and an error in `the result` (text
-- beginning "mailxt:"); a command that succeeded leaves the result empty.
-- Functions do no I/O. Text crosses the API as text; files and attachment
-- data as binary. Passwords and tokens never reach the log (mailSetLog).
--
-- STATUS. Every path here has run on OXT-Beyond's standalone engine (Linux
-- x86-64) against the local SMTP, IMAP, OAuth2 and HTTPS servers of
-- tools/run-engine-tests.py: see docs/testing.md for what that proves and
-- what it does not. No run has reached Gmail or Microsoft 365 itself yet:
-- verified against local servers; needs a live-provider pass.

constant kMailVersion = "0.1.0"
-- How long one server answer may take before the connection is given up.
constant kMailTimeoutMs = 30000
-- OAuth2: how long the browser sign-in may take.
constant kMailSignInMs = 300000
constant kMailB64Chars = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/"
constant kMailHex = "0123456789ABCDEF"

-- sMailConn[id] - one open connection:
--   ["socket"] the engine socket name, ["buf"] bytes read and not yet used,
--   ["connected"] the socket connected, ["closed"] it closed or failed,
--   ["error"] the engine's error for it,
--   ["kind"] smtp | imap | http, ["host"], ["timeout"] in ms,
--   ["caps"] what the server said it can do, ["tag"] the IMAP tag counter,
--   ["secure"] TLS is on, ["selected"] the IMAP folder selected.
local sMailConn
-- sMailSock[socket name] - the id that owns that socket.
local sMailSock
local sMailNextId
local sMailLogOn
local sMailLog
-- sMailOAuth - the one sign-in in progress: ["state"], ["code"],
-- ["error"], ["done"], ["port"].
local sMailOAuth
-- Windows-1252's 0x80-0x9F, as Unicode code points (0 = unassigned). The
-- engine's textDecode knows CP1252 only on Windows, and that range is where
-- it differs from ISO-8859-1.
local sMailCp1252
-- True once a write on a TLS socket was held back (finding 8); the
-- open that met it is tried again.
local sMailHeld
-- "engine" when the engine's textDecode and textEncode know ISO-8859-1,
-- "script" when they do not (OXT-Beyond 0.2.7 on Windows throws), empty
-- until the first use asks.
local sMailLatin1

-- The library's own entry in the Dictionary: the first doc block, with the
-- first handler's right below it (tools/check-dictionary-docs.py, in the suite).
/**
Title: mailxt
Author: xTalk Suite
Description:
mailxt composes, sends and reads email. It builds standard messages
with plain text, HTML, attachments and inline pictures, sends them over
SMTP, reads a mailbox over IMAP, takes received messages apart, and
signs in to Gmail and Microsoft 365 with OAuth2.

It uses the engine's own sockets, so it needs no extension and works in
OXT-Beyond, HyperXTalk and LiveCode Community 9 on desktop and mobile.
It does not work in a web page, which has no sockets.

Commands that talk to a server put their answer in it, and an error,
which begins "mailxt:", in the result. Functions do no network work.

The library defines the engine's socketClosed, socketError and
socketTimeout messages for its own sockets and passes every other
socket's message on.

Tags: Networking, Email
*/

/**
Summary: Returns the mailxt name and version.

Returns: The text "mailxt" followed by a space and the version number.

Example:
put mailVersion() into field "Version"

Description:
Use <mailVersion> to check that the library is loaded.
*/
function mailVersion
   return "mailxt" && kMailVersion
end mailVersion

--------------------------------------------------------------------------
-- The log
--------------------------------------------------------------------------

/**
Summary: Turns the protocol log on or off.

pOn: true to start a new log, false to stop logging.

Example:
mailSetLog true
mailSend tAccount, tMessage
put mailLog() into field "Log"

Description:
The log records every line sent to and received from mail servers, so
you can see why a server refused something. Passwords, tokens and the
contents of a message are left out: a sign-in line is logged as
"[sign-in hidden]" and a message body as its size.
*/
command mailSetLog pOn
   put (pOn is true) into sMailLogOn
   if sMailLogOn then put empty into sMailLog
end mailSetLog

/**
Summary: Returns the protocol log.

Returns: The lines logged since <mailSetLog> was last turned on.

Example:
put mailLog() into field "Log"
*/
function mailLog
   return sMailLog
end mailLog

private command __mailLog pDir, pText
   if sMailLogOn is not true then exit __mailLog
   if the length of sMailLog > 2000000 then
      delete char 1 to 1000000 of sMailLog
   end if
   put pDir && pText & return after sMailLog
end __mailLog

--------------------------------------------------------------------------
-- Text and byte helpers
--------------------------------------------------------------------------

-- Bytes as text, one char per byte (code points 0-255), so the text
-- functions (lines, offset, matchText) work on a message whatever it
-- carries; __mailLatin1Bytes gives the exact bytes back.
-- ENGINE: textDecode and textEncode know only the host's own 8-bit charset,
-- so "ISO-8859-1" works on Linux and throws on Windows and macOS (seen on
-- CI, 2026-11-30; docs/engine-findings.md). The first use asks once, and an
-- engine that refuses it gets the same mapping in script: ISO-8859-1 is
-- byte N as code point N.
constant kMailAllBytes = "AAECAwQFBgcICQoLDA0ODxAREhMUFRYXGBkaGxwdHh8gISIjJCUmJygpKissLS4vMDEyMzQ1Njc4OTo7PD0+P0BBQkNERUZHSElKS0xNTk9QUVJTVFVWV1hZWltcXV5fYGFiY2RlZmdoaWprbG1ub3BxcnN0dXZ3eHl6e3x9fn+AgYKDhIWGh4iJiouMjY6PkJGSk5SVlpeYmZqbnJ2en6ChoqOkpaanqKmqq6ytrq+wsbKztLW2t7i5uru8vb6/wMHCw8TFxsfIycrLzM3Oz9DR0tPU1dbX2Nna29zd3t/g4eLj5OXm5+jp6uvs7e7v8PHy8/T19vf4+fr7/P3+/w=="

private command __mailProbeLatin1
   if sMailLatin1 is not empty then exit __mailProbeLatin1
   try
      if textDecode(textEncode("caf" & numToCodepoint(233), "ISO-8859-1"), "ISO-8859-1") \
            is "caf" & numToCodepoint(233) then
         put "engine" into sMailLatin1
      else
         put "script" into sMailLatin1
      end if
   catch tErr
      put "script" into sMailLatin1
   end try
end __mailProbeLatin1

private function __mailByteText pBytes
   local tOut
   __mailProbeLatin1
   if sMailLatin1 is "engine" then return textDecode(pBytes, "ISO-8859-1")
   put empty into tOut
   repeat for each byte tByte in pBytes
      put numToCodepoint(byteToNum(tByte)) after tOut
   end repeat
   return tOut
end __mailByteText

-- Byte chunks of a strictly binary string keep the result binary, which
-- numToByte joined with & does not (see the header).
private function __mailLatin1Bytes pText
   local tAll, tOut, tCode
   __mailProbeLatin1
   if sMailLatin1 is "engine" then return textEncode(pText, "ISO-8859-1")
   put base64Decode(kMailAllBytes) into tAll
   put byte 1 to 0 of tAll into tOut
   repeat for each codepoint tChar in pText
      put codepointToNum(tChar) into tCode
      if tCode > 255 then put 63 into tCode
      put byte tCode + 1 of tAll after tOut
   end repeat
   return tOut
end __mailLatin1Bytes

private function __mailUtf8 pText
   if pText is strictly a binary string then return pText
   return textEncode(pText, "UTF-8")
end __mailUtf8

-- Base64 on one line: the engine wraps base64Encode at 72 characters.
private function __mailB64 pBytes
   local tOut
   put base64Encode(pBytes) into tOut
   replace return with empty in tOut
   return tOut
end __mailB64

-- Base64 wrapped at 76 characters with CRLF, for a MIME part body.
private function __mailB64Lines pBytes
   local tOut
   put base64Encode(pBytes) into tOut
   -- The engine's lines are 72 characters, inside MIME's 76.
   replace return with crlf in tOut
   return tOut
end __mailB64Lines

private function __mailIsAscii pText
   if pText is strictly a binary string then
      put __mailByteText(pText) into pText
   end if
   return matchText(pText, "^[\x00-\x7F]*$")
end __mailIsAscii

-- CR and LF never reach a header value: a value carrying one could add a
-- header of its own (Bcc: everyone), the classic mail injection.
private function __mailOneLine pText
   replace crlf with space in pText
   replace return with space in pText
   replace numToChar(13) with space in pText
   return pText
end __mailOneLine

-- Lines ending CRLF, whatever ending the text came in with.
private function __mailCrlf pText
   replace crlf with numToChar(10) in pText
   replace numToChar(13) with numToChar(10) in pText
   replace numToChar(10) with crlf in pText
   return pText
end __mailCrlf

/**
Summary: Encodes text as quoted-printable.

pText: The text to encode. Text is encoded as UTF-8 first; binary data is
encoded as it is.

Returns: The quoted-printable text, with lines ending CRLF and no line
longer than 76 characters.

Example:
put mailEncodeQP("Caf" & numToCodepoint(233)) into tBody

Description:
Quoted-printable keeps text that is mostly ASCII readable while making it
safe for mail. Line breaks in the text become CRLF line breaks; long
lines are split with "soft" breaks that a reader removes.
*/
function mailEncodeQP pText
   local tBytes, tOut, tLine, tLen, tNum, tPiece, tNext, tIsLast
   if pText is strictly a binary string then
      put pText into tBytes
   else
      put textEncode(__mailCrlf(pText), "UTF-8") into tBytes
   end if
   -- Work in byte text: one char per byte.
   put __mailByteText(tBytes) into tBytes
   replace crlf with numToChar(10) in tBytes
   put empty into tOut
   put 0 into tLen
   put the number of chars of tBytes into tNext
   repeat with i = 1 to tNext
      put codepointToNum(char i of tBytes) into tNum
      if tNum is 10 then
         put crlf after tOut
         put 0 into tLen
         next repeat
      end if
      put (i is tNext) or (codepointToNum(char (i + 1) of tBytes) is 10) into tIsLast
      if (tNum >= 33 and tNum <= 126 and tNum is not 61) or \
            ((tNum is 32 or tNum is 9) and not tIsLast) then
         put char i of tBytes into tPiece
      else
         put "=" & char (tNum div 16 + 1) of kMailHex & char (tNum mod 16 + 1) of kMailHex into tPiece
      end if
      -- A soft break keeps the line at 76 with its trailing "=". The
      -- last piece of a line may use the 76th column itself.
      if tLen + the length of tPiece > 75 and not (tIsLast and tLen + the length of tPiece <= 76) then
         put "=" & crlf after tOut
         put 0 into tLen
      end if
      put tPiece after tOut
      add the length of tPiece to tLen
   end repeat
   return tOut
end mailEncodeQP

/**
Summary: Decodes quoted-printable text into the bytes it encodes.

pText: Quoted-printable text.

Returns: Binary data. Use textDecode with the part's charset to get text.

Example:
put textDecode(mailDecodeQP(tBody), "UTF-8") into field "Message"
*/
function mailDecodeQP pText
   local tOut, tLen, tChar, tHex, tPos
   if pText is strictly a binary string then put __mailByteText(pText) into pText
   -- Soft line breaks first, with any spaces before them that a gateway added.
   replace crlf with numToChar(10) in pText
   put replaceText(pText, "=[ \t]*\n", empty) into pText
   put empty into tOut
   put the number of chars of pText into tLen
   put 1 into tPos
   repeat while tPos <= tLen
      put char tPos of pText into tChar
      if tChar is "=" and tPos + 2 <= tLen then
         put char (tPos + 1) to (tPos + 2) of pText into tHex
         if matchText(tHex, "^[0-9A-Fa-f]{2}$") then
            put numToCodepoint(baseConvert(tHex, 16, 10)) after tOut
            add 3 to tPos
            next repeat
         end if
      end if
      if tChar is numToChar(10) then
         put crlf after tOut
      else
         put tChar after tOut
      end if
      add 1 to tPos
   end repeat
   return __mailLatin1Bytes(tOut)
end mailDecodeQP

-- One RFC 2047 encoded word per run of whole characters, each word at most
-- 75 characters: "=?UTF-8?B?" + 60 base64 chars (45 bytes) + "?=" is 72.
private function __mailEncodeWords pText
   local tOut, tChunk, tBytes, tCharBytes
   put empty into tOut
   put empty into tChunk
   repeat for each codepoint tChar in pText
      put textEncode(tChar, "UTF-8") into tCharBytes
      if the number of bytes of textEncode(tChunk, "UTF-8") + the number of bytes of tCharBytes > 45 then
         if tOut is not empty then put space after tOut
         put "=?UTF-8?B?" & __mailB64(textEncode(tChunk, "UTF-8")) & "?=" after tOut
         put empty into tChunk
      end if
      put tChar after tChunk
   end repeat
   if tChunk is not empty then
      if tOut is not empty then put space after tOut
      put "=?UTF-8?B?" & __mailB64(textEncode(tChunk, "UTF-8")) & "?=" after tOut
   end if
   return tOut
end __mailEncodeWords

/**
Summary: Encodes text for a mail header.

pText: The header text, such as a subject.

Returns: The text unchanged when it is plain ASCII, otherwise RFC 2047
encoded words that every mail reader decodes.

Example:
put "Subject:" && mailEncodeHeader(tSubject) into tLine
*/
function mailEncodeHeader pText
   put __mailOneLine(pText) into pText
   if __mailIsAscii(pText) and "=?" is not in pText then return pText
   return __mailEncodeWords(pText)
end mailEncodeHeader

-- Bytes in a named charset, as text. textDecode has no portable CP1252 and no
-- name aliases, so the common names are mapped here; an unknown charset
-- reads as ISO-8859-1, which never fails and keeps ASCII right.
private function __mailDecodeCharset pBytes, pCharset
   local tCs, tOut, tNum
   put toLower(pCharset) into tCs
   replace quote with empty in tCs
   if tCs is "utf-8" or tCs is "utf8" then
      if __mailValidUtf8(pBytes, tOut) then return tOut
      -- Mislabelled: most often it was Windows-1252.
      put "windows-1252" into tCs
   end if
   if tCs is "windows-1252" or tCs is "cp1252" or tCs is "x-cp1252" then
      __mailInitCp1252
      put empty into tOut
      repeat for each byte tByte in pBytes
         put byteToNum(tByte) into tNum
         if tNum >= 128 and tNum <= 159 and sMailCp1252[tNum] is not 0 then
            put numToCodepoint(sMailCp1252[tNum]) after tOut
         else
            put numToCodepoint(tNum) after tOut
         end if
      end repeat
      return tOut
   end if
   if tCs is "utf-16" or tCs is "utf-16be" or tCs is "utf-16le" then
      try
         return textDecode(pBytes, toUpper(tCs))
      catch tErr
      end try
   end if
   return __mailByteText(pBytes)
end __mailDecodeCharset

private command __mailInitCp1252
   local tList, tN
   if sMailCp1252 is an array then exit __mailInitCp1252
   put "8364,0,8218,402,8222,8230,8224,8225,710,8240,352,8249,338,0,381,0," & \
         "0,8216,8217,8220,8221,8226,8211,8212,732,8482,353,8250,339,0,382,376" into tList
   put 128 into tN
   repeat for each item tCode in tList
      put tCode into sMailCp1252[tN]
      add 1 to tN
   end repeat
end __mailInitCp1252

/**
Summary: Decodes a mail header into readable text.

pText: A header value as it arrived, which may hold RFC 2047 encoded
words such as =?UTF-8?B?...?=.

Returns: The text, with every encoded word decoded and folded lines joined.

Example:
put mailDecodeHeader(tRaw["subject"]) into field "Subject"
*/
function mailDecodeHeader pText
   local tOut, tStart, tLen, tWord, tCs, tEnc, tData, tBytes, tLastWasWord, tGap, tRest
   if pText is strictly a binary string then put __mailByteText(pText) into pText
   -- Unfold: a line break followed by white space is one space.
   put replaceText(pText, "\r?\n[ \t]+", space) into pText
   put empty into tOut
   put false into tLastWasWord
   repeat
      if not matchChunk(pText, "(=\?[^?\s]+\?[BbQq]\?[^?\s]*\?=)", tStart, tLen) then
         if pText is not empty then put __mailRawHeaderText(pText) after tOut
         exit repeat
      end if
      put char 1 to (tStart - 1) of pText into tGap
      put char tStart to tLen of pText into tWord
      put char (tLen + 1) to -1 of pText into tRest
      -- White space between two encoded words is not part of the text.
      if not (tLastWasWord and matchText(tGap, "^[ \t]*$")) then
         put __mailRawHeaderText(tGap) after tOut
      end if
      get matchText(tWord, "^=\?([^?*]+)(?:\*[^?]*)?\?([BbQq])\?(.*)\?=$", tCs, tEnc, tData)
      if toUpper(tEnc) is "B" then
         put base64Decode(tData) into tBytes
      else
         replace "_" with space in tData
         put mailDecodeQP(tData) into tBytes
      end if
      put __mailDecodeCharset(tBytes, tCs) after tOut
      put true into tLastWasWord
      put tRest into pText
   end repeat
   return tOut
end mailDecodeHeader

-- Header text that was not encoded: raw UTF-8 (RFC 6532) when it is valid
-- UTF-8, otherwise its bytes as ISO-8859-1.
private function __mailRawHeaderText pText
   local tBytes, tText
   if __mailIsAscii(pText) then return pText
   -- Byte text (one char per byte, as mailDecodeHeader makes of binary
   -- data) holds no character past 255.
   put __mailLatin1Bytes(pText) into tBytes
   if __mailByteText(tBytes) is pText then
      if __mailValidUtf8(tBytes, tText) then return tText
   end if
   -- Text joined from numToByte went through the NATIVE charset, which is
   -- Latin-1 only on Linux (MacRoman on macOS, CP1252 on Windows), so its
   -- bytes come back through "Native". Text that holds a character the
   -- native charset lacks was decoded already.
   put textEncode(pText, "Native") into tBytes
   if textDecode(tBytes, "Native") is not pText then return pText
   if __mailValidUtf8(tBytes, tText) then return tText
   return pText
end __mailRawHeaderText

-- ENGINE: textDecode(..., "UTF-8") does not throw on bytes that are not
-- UTF-8; it drops them. Valid means the text encodes back to the bytes.
private function __mailValidUtf8 pBytes, @rText
   set the caseSensitive to true
   put textDecode(pBytes, "UTF-8") into rText
   return textEncode(rText, "UTF-8") is pBytes
end __mailValidUtf8

--------------------------------------------------------------------------
-- Addresses
--------------------------------------------------------------------------

/**
Summary: Splits a list of email addresses.

pList: Addresses separated by commas, semicolons or line breaks. Each may
be a bare address or a name and an address, such as
"Ada Lovelace <ada@example.com>".

Returns: One line per address: the name, a tab, then the address.

Example:
set the itemDelimiter to tab
put line 1 of mailParseAddresses(field "To") into tFirst
put item 1 of tFirst into field "Name"
put item 2 of tFirst into field "Address"

Description:
Commas inside quotes or angle brackets do not split, so
"Lovelace, Ada" <ada@example.com> is one address.
*/
function mailParseAddresses pList
   local tOut, tCur, tQuoted, tAngle, tPrev
   put empty into tOut
   put empty into tCur
   put false into tQuoted
   put false into tAngle
   repeat for each char tChar in pList & ","
      if tChar is quote and tPrev is not "\" then
         put not tQuoted into tQuoted
      else if tChar is "<" and not tQuoted then
         put true into tAngle
      else if tChar is ">" and not tQuoted then
         put false into tAngle
      end if
      if (tChar is "," or tChar is ";" or tChar is return or tChar is numToChar(10)) \
            and not tQuoted and not tAngle then
         if word 1 to -1 of tCur is not empty then
            put __mailOneAddress(word 1 to -1 of tCur) & return after tOut
         end if
         put empty into tCur
      else
         put tChar after tCur
      end if
      put tChar into tPrev
   end repeat
   delete the last char of tOut
   return tOut
end mailParseAddresses

-- "Name <addr>" | "<addr>" | "addr" -> name & tab & addr
private function __mailOneAddress pText
   local tName, tAddr
   if matchText(pText, "^(.*)<([^<>]*)>\s*$", tName, tAddr) then
      put word 1 to -1 of tName into tName
      if char 1 of tName is quote and the last char of tName is quote then
         put char 2 to -2 of tName into tName
         replace "\" & quote with quote in tName
         replace "\\" with "\" in tName
      end if
   else
      put empty into tName
      put pText into tAddr
   end if
   return mailDecodeHeader(tName) & tab & word 1 to -1 of tAddr
end __mailOneAddress

/**
Summary: Returns the bare email address from a name and address.

pText: An address such as "Ada Lovelace <ada@example.com>".

Returns: The address alone, such as ada@example.com.

Example:
put mailAddressOf(tMessage["from"]) into tSender
*/
function mailAddressOf pText
   set the itemDelimiter to tab
   return item 2 of line 1 of mailParseAddresses(pText)
end mailAddressOf

-- An address the kit will put on the wire: something@something, nothing
-- that could end a command or a header.
private function __mailAddressOk pAddr
   return matchText(pAddr, "^[^\s<>()\[\],;:" & quote & "@]+@[A-Za-z0-9.\-]+$")
end __mailAddressOk

-- One address for a header: the name encoded or quoted as it needs.
private function __mailFormatAddress pName, pAddr
   put __mailOneLine(pName) into pName
   if pName is empty then return pAddr
   if not __mailIsAscii(pName) then
      return __mailEncodeWords(pName) && "<" & pAddr & ">"
   end if
   if matchText(pName, "^[A-Za-z0-9!#$%&'*+/=?^_`{|}~ .-]*$") and "=?" is not in pName then
      return pName && "<" & pAddr & ">"
   end if
   replace "\" with "\\" in pName
   replace quote with "\" & quote in pName
   return quote & pName & quote && "<" & pAddr & ">"
end __mailFormatAddress

-- A header line of addresses, folded so no line passes 78 characters.
-- "Name: value" as header lines that end CRLF, folded at spaces so each
-- line keeps to 78 characters where it can (RFC 5322 2.1.1). Folding puts
-- CRLF before a space that is already there, so unfolding gives the value
-- back exactly; an encoded word holds no space and is never cut. Empty
-- when one word would still pass 998 characters, the hard limit, which a
-- server may refuse a whole message for.
private function __mailFoldHeader pName, pValue
   local tOut, tLine, tRest, tPos, tPiece
   put empty into tOut
   put pName & ":" into tLine
   put pValue into tRest
   repeat
      put offset(space, tRest) into tPos
      if tPos is 0 then
         put tRest into tPiece
      else
         put char 1 to (tPos - 1) of tRest into tPiece
         delete char 1 to tPos of tRest
      end if
      -- The fold may come straight after the name: an encoded word is up
      -- to 75 characters, which "Subject: " would push past 78.
      if the length of tLine + 1 + the length of tPiece > 78 then
         put tLine & crlf after tOut
         put space & tPiece into tLine
      else
         put space & tPiece after tLine
      end if
      if the length of tLine > 998 then return empty
      if tPos is 0 then exit repeat
   end repeat
   return tOut & tLine & crlf
end __mailFoldHeader

private command __mailAddressHeader pField, pList, @rHeader, @rAddrs
   local tLine, tName, tAddr, tPiece, tCount
   put empty into rAddrs
   if pList is empty then
      put empty into rHeader
      return empty
   end if
   put pField & ":" into tLine
   put empty into rHeader
   put 0 into tCount
   set the itemDelimiter to tab
   repeat for each line tEntry in mailParseAddresses(pList)
      put item 1 of tEntry into tName
      put item 2 of tEntry into tAddr
      if not __mailAddressOk(tAddr) then
         return "mailxt: not an email address in" && pField & ":" && tAddr
      end if
      put tAddr & return after rAddrs
      put __mailFormatAddress(tName, tAddr) into tPiece
      if tCount > 0 then put "," after tLine
      if tCount > 0 and the length of tLine + 1 + the length of tPiece > 76 then
         put tLine & crlf after rHeader
         put space & tPiece into tLine
      else
         put space & tPiece after tLine
      end if
      add 1 to tCount
   end repeat
   put tLine & crlf after rHeader
   delete the last char of rAddrs
   return empty
end __mailAddressHeader

--------------------------------------------------------------------------
-- Composing a message
--------------------------------------------------------------------------

/**
Summary: Returns the MIME type for a file name.

pName: A file name or path, such as "invoice-1042.pdf".

Returns: The MIME type, such as application/pdf, or
application/octet-stream when the extension is not known.

Example:
put mailTypeOfFile("logo.png") into tType

Description:
mailxt knows the types a business app usually sends. For any other
extension it asks the MIME library (mimeTheMIMETypeOfExtension) when
that library is loaded.
*/
function mailTypeOfFile pName
   local tSuffix, tType
   set the itemDelimiter to "."
   if the number of items of pName < 2 then return "application/octet-stream"
   put toLower(the last item of pName) into tSuffix
   switch tSuffix
      case "pdf"
         return "application/pdf"
      case "png"
         return "image/png"
      case "jpg"
      case "jpeg"
         return "image/jpeg"
      case "gif"
         return "image/gif"
      case "webp"
         return "image/webp"
      case "svg"
         return "image/svg+xml"
      case "txt"
         return "text/plain"
      case "csv"
         return "text/csv"
      case "htm"
      case "html"
         return "text/html"
      case "ics"
         return "text/calendar"
      case "xml"
         return "application/xml"
      case "json"
         return "application/json"
      case "zip"
         return "application/zip"
      case "xlsx"
         return "application/vnd.openxmlformats-officedocument.spreadsheetml.sheet"
      case "docx"
         return "application/vnd.openxmlformats-officedocument.wordprocessingml.document"
      case "pptx"
         return "application/vnd.openxmlformats-officedocument.presentationml.presentation"
      case "odt"
         return "application/vnd.oasis.opendocument.text"
      case "ods"
         return "application/vnd.oasis.opendocument.spreadsheet"
      case "rtf"
         return "application/rtf"
      case "mp3"
         return "audio/mpeg"
      case "wav"
         return "audio/wav"
      case "mp4"
         return "video/mp4"
   end switch
   -- The MIME library (OXT-Beyond, LiveCode) knows the rest, when loaded.
   try
      put mimeTheMIMETypeOfExtension(tSuffix) into tType
   catch tErr
      put empty into tType
   end try
   if tType is empty then return "application/octet-stream"
   return tType
end mailTypeOfFile

/**
Summary: Adds a file to a message as an attachment.

xMessage: The message array, changed in place.

pPath: The file to attach.

pName: Optional. The file name the recipient sees; the file's own name
when empty.

pType: Optional. The MIME type; from the name when empty.

pContentId: Optional. Give a content id to show a picture inside the
HTML body, where the HTML refers to it as cid:<content id>.

Example:
mailAttachFile tMessage, specialFolderPath("documents") & "/invoice-1042.pdf"

Description:
The file is read when the command runs. The result is an error when the
file cannot be read.
*/
command mailAttachFile @xMessage, pPath, pName, pType, pContentId
   local tData
   if there is not a file pPath then
      return "mailxt: no file at" && pPath for error
   end if
   put url ("binfile:" & pPath) into tData
   if the result is not empty then
      return "mailxt: could not read" && pPath & ":" && the result for error
   end if
   if pName is empty then
      set the itemDelimiter to "/"
      put the last item of pPath into pName
   end if
   mailAttachData xMessage, tData, pName, pType, pContentId
   return the result for error
end mailAttachFile

/**
Summary: Adds data to a message as an attachment.

xMessage: The message array, changed in place.

pData: The attachment's bytes. For a text type (text/plain, text/csv,
...) text is sent as UTF-8; for any other type each character is one
byte, as numToByte makes them.

pName: The file name the recipient sees.

pType: Optional. The MIME type; from the name when empty.

pContentId: Optional. A content id, to show a picture inside the HTML.

Example:
mailAttachData tMessage, tCsv, "orders.csv"
*/
command mailAttachData @xMessage, pData, pName, pType, pContentId
   local tN
   put __mailOneLine(pName) into pName
   if pName is empty then put "attachment" into pName
   if pType is empty then put mailTypeOfFile(pName) into pType
   if not matchText(pType, "^[A-Za-z0-9!#$&^_.+-]+/[A-Za-z0-9!#$&^_.+-]+$") then
      return "mailxt: not a MIME type:" && pType for error
   end if
   put __mailOneLine(pContentId) into pContentId
   if pContentId is not empty and not matchText(pContentId, "^[A-Za-z0-9!#$%&'*+/=?^_`{|}~.@-]+$") then
      return "mailxt: a content id may not hold spaces or brackets:" && pContentId for error
   end if
   put the number of elements of xMessage["attachments"] + 1 into tN
   -- Text types are sent as UTF-8. Anything else is bytes: data built
   -- with numToByte and "&" is text to the engine (it is no longer
   -- strictly binary), but each of its characters is one byte.
   if pType begins with "text/" or pData is strictly a binary string then
      put __mailUtf8(pData) into xMessage["attachments"][tN]["data"]
   else
      -- Such text was made from bytes through the NATIVE charset (CP1252 on
      -- Windows, MacRoman on macOS), so "Native" gives those bytes back.
      put textEncode(pData, "Native") into xMessage["attachments"][tN]["data"]
   end if
   put pName into xMessage["attachments"][tN]["name"]
   put pType into xMessage["attachments"][tN]["type"]
   put pContentId into xMessage["attachments"][tN]["cid"]
   return empty
end mailAttachData

/**
Summary: Returns every address a message is sent to.

pMessage: A message array.

Returns: The To, Cc and Bcc addresses, one per line, each once.

Example:
put mailRecipients(tMessage) into tList
*/
function mailRecipients pMessage
   local tOut, tAddr
   put empty into tOut
   set the itemDelimiter to tab
   repeat for each line tField in "to" & return & "cc" & return & "bcc"
      repeat for each line tLine in mailParseAddresses(pMessage[tField])
         put item 2 of tLine into tAddr
         if tAddr is empty then next repeat
         if tAddr is not among the lines of tOut then put tAddr & return after tOut
      end repeat
   end repeat
   delete the last char of tOut
   return tOut
end mailRecipients

-- A boundary that the part bodies cannot contain: base64 and
-- quoted-printable never write "=_", and the check covers 7-bit text.
private function __mailBoundary pBodies
   local tB
   repeat
      put "=_mailxt_" & replaceText(uuid(), "-", empty) into tB
      if tB is not in pBodies then return tB
   end repeat
end __mailBoundary

-- The parts in order, joined as one multipart body. pParts[n] is a part
-- with its own headers; returns the Content-Type line too.
private function __mailMultipart pSubtype, @pParts, pExtra
   local tBody, tBoundary, tAll
   put empty into tAll
   repeat with tN = 1 to the number of elements of pParts
      put pParts[tN] after tAll
   end repeat
   put __mailBoundary(tAll) into tBoundary
   put "Content-Type: multipart/" & pSubtype & ";" & pExtra & crlf & \
         " boundary=" & quote & tBoundary & quote & crlf & crlf into tBody
   repeat with tN = 1 to the number of elements of pParts
      put "--" & tBoundary & crlf & pParts[tN] & crlf after tBody
   end repeat
   put "--" & tBoundary & "--" & crlf after tBody
   return tBody
end __mailMultipart

-- A text part. 7bit when it is short-lined ASCII, else quoted-printable.
private function __mailTextPart pSubtype, pText
   local tBody, tLong
   put __mailCrlf(pText) into tBody
   put false into tLong
   repeat for each line tLine in tBody
      if the length of tLine > 900 then
         put true into tLong
         exit repeat
      end if
   end repeat
   if __mailIsAscii(tBody) and not tLong and numToChar(0) is not in tBody then
      if the last char of tBody is not numToChar(10) then put crlf after tBody
      return "Content-Type: text/" & pSubtype & "; charset=" & quote & "utf-8" & quote & crlf & \
            "Content-Transfer-Encoding: 7bit" & crlf & crlf & tBody
   end if
   put mailEncodeQP(pText) into tBody
   if the last char of tBody is not numToChar(10) then put crlf after tBody
   return "Content-Type: text/" & pSubtype & "; charset=" & quote & "utf-8" & quote & crlf & \
         "Content-Transfer-Encoding: quoted-printable" & crlf & crlf & tBody
end __mailTextPart

-- RFC 2231: a parameter value that is not plain ASCII, percent-encoded.
private function __mailParam2231 pText
   local tOut, tNum
   put empty into tOut
   repeat for each byte tByte in textEncode(pText, "UTF-8")
      put byteToNum(tByte) into tNum
      if (tNum >= 48 and tNum <= 57) or (tNum >= 65 and tNum <= 90) or (tNum >= 97 and tNum <= 122) \
            or tNum is among the items of "33,35,36,38,43,45,46,94,95,96,124,126" then
         put numToChar(tNum) after tOut
      else
         put "%" & char (tNum div 16 + 1) of kMailHex & char (tNum mod 16 + 1) of kMailHex after tOut
      end if
   end repeat
   return "UTF-8''" & tOut
end __mailParam2231

private function __mailAttachmentPart pAtt
   local tName, tHead, tNameParam, tFileParam, tDisp
   put pAtt["name"] into tName
   if __mailIsAscii(tName) then
      replace "\" with "\\" in tName
      replace quote with "\" & quote in tName
      put "name=" & quote & tName & quote into tNameParam
      put "filename=" & quote & tName & quote into tFileParam
   else
      -- RFC 2231 for readers that follow it; the encoded-word form in
      -- name= for the many that read only that (Outlook among them).
      put "name=" & quote & __mailEncodeWords(tName) & quote into tNameParam
      put "filename*=" & __mailParam2231(tName) into tFileParam
   end if
   if pAtt["cid"] is not empty then
      put "inline" into tDisp
   else
      put "attachment" into tDisp
   end if
   put "Content-Type:" && pAtt["type"] & ";" & crlf & " " & tNameParam & crlf & \
         "Content-Transfer-Encoding: base64" & crlf & \
         "Content-Disposition:" && tDisp & ";" & crlf & " " & tFileParam & crlf into tHead
   if pAtt["cid"] is not empty then
      put "Content-ID: <" & pAtt["cid"] & ">" & crlf after tHead
   end if
   return tHead & crlf & __mailB64Lines(pAtt["data"]) & crlf
end __mailAttachmentPart

/**
Summary: Builds a message ready to send.

pMessage: An array. The keys it reads:
- "from": the sender, such as "Shop <orders@example.com>" (needed)
- "to", "cc", "bcc": addresses, separated by commas or line breaks
- "replyTo": where replies go
- "subject": the subject line
- "text": the plain-text body
- "html": the HTML body
- "attachments": added by <mailAttachFile> and <mailAttachData>
- "headers": an array of extra header names and values
- "date", "messageId": set for you when empty

Returns: The message in standard (RFC 5322 / MIME) form, with lines
ending CRLF, all in 7-bit ASCII. The result is an error when the message
cannot be built.

Example:
put "Shop <orders@example.com>" into tMessage["from"]
put "ada@example.com" into tMessage["to"]
put "Your invoice" into tMessage["subject"]
put "Thank you for your order." into tMessage["text"]
put mailCompose(tMessage) into tRaw

Description:
Bcc addresses are not written into the message: <mailSend> sends to
them, and no other recipient can see them. A message with both "text"
and "html" lets each reader show the form it prefers; with only "html",
readers that cannot show HTML show its source. Non-ASCII text is encoded
for you, in the subject and names too.
*/
function mailCompose pMessage
   local tHead, tLine, tAddrs, tErr, tFromAddr, tDomain, tBody, tAlt, tRel, tMixed
   local tInline, tFiles, tN, tKey, tValue, tCount, tTop
   if pMessage is not an array then return "mailxt: a message is an array" for error
   -- Date and From come first; readers show them as they are.
   if pMessage["date"] is empty then
      put "Date:" && the internet date & crlf into tHead
   else
      put "Date:" && __mailOneLine(pMessage["date"]) & crlf into tHead
   end if
   __mailAddressHeader "From", pMessage["from"], tLine, tAddrs
   if the result is not empty then return the result for error
   if tAddrs is empty then return "mailxt: the message has no From address" for error
   if the number of lines of tAddrs > 1 then return "mailxt: a message has one From address" for error
   put tAddrs into tFromAddr
   put tLine after tHead
   repeat for each item tField in "replyTo,to,cc"
      if tField is "replyTo" then
         __mailAddressHeader "Reply-To", pMessage[tField], tLine, tAddrs
      else
         __mailAddressHeader (toUpper(char 1 of tField) & char 2 of tField), pMessage[tField], tLine, tAddrs
      end if
      if the result is not empty then return the result for error
      put tLine after tHead
   end repeat
   -- Bcc is checked but never written.
   __mailAddressHeader "Bcc", pMessage["bcc"], tLine, tAddrs
   if the result is not empty then return the result for error
   if mailRecipients(pMessage) is empty then
      return "mailxt: the message has no recipients (to, cc or bcc)" for error
   end if
   put __mailFoldHeader("Subject", mailEncodeHeader(pMessage["subject"])) into tLine
   if tLine is empty then return "mailxt: the subject has a word too long for a mail line" for error
   put tLine after tHead
   set the itemDelimiter to "@"
   put item 2 of tFromAddr into tDomain
   if pMessage["messageId"] is empty then
      put "Message-ID: <" & replaceText(uuid(), "-", empty) & "@" & tDomain & ">" & crlf after tHead
   else
      put "Message-ID: <" & __mailOneLine(pMessage["messageId"]) & ">" & crlf after tHead
   end if
   put "MIME-Version: 1.0" & crlf after tHead
   put "X-Mailer: mailxt" && kMailVersion & crlf after tHead
   set the itemDelimiter to comma
   if pMessage["headers"] is an array then
      repeat for each key tKey in pMessage["headers"]
         if not matchText(tKey, "^[A-Za-z0-9-]+$") then
            return "mailxt: not a header name:" && tKey for error
         end if
         if toLower(tKey) is among the items of "from,to,cc,bcc,subject,date,message-id,mime-version,content-type,content-transfer-encoding" then
            return "mailxt: set" && tKey && "through its own key, not headers" for error
         end if
         put __mailFoldHeader(tKey, mailEncodeHeader(pMessage["headers"][tKey])) into tLine
         if tLine is empty then return "mailxt: the header" && tKey && "has a word too long for a mail line" for error
         put tLine after tHead
      end repeat
   end if

   -- The body: text and/or HTML, then pictures for the HTML, then files.
   put 0 into tCount
   if pMessage["text"] is not empty then
      add 1 to tCount
      put __mailTextPart("plain", pMessage["text"]) into tAlt[tCount]
   end if
   if pMessage["html"] is not empty then
      add 1 to tCount
      put __mailTextPart("html", pMessage["html"]) into tAlt[tCount]
   end if
   if tCount is 0 then
      put __mailTextPart("plain", empty) into tBody
   else if tCount is 1 then
      put tAlt[1] into tBody
   else
      put __mailMultipart("alternative", tAlt, empty) into tBody
   end if
   put 0 into tN
   put empty into tFiles
   put empty into tInline
   repeat with tN = 1 to the number of elements of pMessage["attachments"]
      if pMessage["attachments"][tN]["cid"] is not empty and pMessage["html"] is not empty then
         put tN & return after tInline
      else
         put tN & return after tFiles
      end if
   end repeat
   if tInline is not empty then
      put tBody into tRel[1]
      put 1 into tCount
      repeat for each line tIdx in tInline
         add 1 to tCount
         put __mailAttachmentPart(pMessage["attachments"][tIdx]) into tRel[tCount]
      end repeat
      put __mailMultipart("related", tRel, " type=" & quote & "multipart/alternative" & quote & ";") into tBody
      if pMessage["text"] is empty then
         put __mailMultipart("related", tRel, " type=" & quote & "text/html" & quote & ";") into tBody
      end if
   end if
   if tFiles is not empty then
      put tBody into tMixed[1]
      put 1 into tCount
      repeat for each line tIdx in tFiles
         add 1 to tCount
         put __mailAttachmentPart(pMessage["attachments"][tIdx]) into tMixed[tCount]
      end repeat
      put __mailMultipart("mixed", tMixed, empty) into tBody
   end if
   return tHead & tBody for value
end mailCompose

--------------------------------------------------------------------------
-- Connections: engine sockets, read with a deadline
--------------------------------------------------------------------------

-- Fills in what an account array leaves out. pKind is smtp, imap or http.
private function __mailNormalize pAccount, pKind
   local tSec
   if pAccount["provider"] is not empty and pAccount["host"] is empty then
      put mailAccount(pAccount["provider"], pKind, pAccount["user"], pAccount["password"], pAccount["token"]) into tSec
      repeat for each key tKey in tSec
         if pAccount[tKey] is empty then put tSec[tKey] into pAccount[tKey]
      end repeat
   end if
   put toLower(pAccount["security"]) into tSec
   if tSec is empty then
      if pKind is "smtp" and pAccount["port"] is 465 then
         put "tls" into tSec
      else if pKind is "imap" and pAccount["port"] is 143 then
         put "starttls" into tSec
      else if pKind is "imap" then
         put "tls" into tSec
      else if pAccount["port"] is 25 and pAccount["user"] is empty then
         put "none" into tSec
      else
         put "starttls" into tSec
      end if
   end if
   put tSec into pAccount["security"]
   if pAccount["port"] is empty then
      if pKind is "smtp" then
         if tSec is "tls" then
            put 465 into pAccount["port"]
         else
            put 587 into pAccount["port"]
         end if
      else
         if tSec is "tls" then
            put 993 into pAccount["port"]
         else
            put 143 into pAccount["port"]
         end if
      end if
   end if
   if pAccount["verify"] is empty then put true into pAccount["verify"]
   if pAccount["timeout"] is empty then put kMailTimeoutMs into pAccount["timeout"]
   if pAccount["user"] is empty then put mailAddressOf(pAccount["from"]) into pAccount["user"]
   return pAccount
end __mailNormalize

-- Opens a connection; rId is its id. The socket name carries the id, so
-- two connections to one server are two sockets.
--
-- TLS, implicit or STARTTLS, is always `secure socket ... with verification
-- for host`, on a socket opened plain: `open secure socket` checks the name
-- taken from the socket's own name, and refused a good certificate for an
-- IP address in the probes (docs/engine-findings.md).
private command __mailOpen pAccount, pKind, @rId
   local tSock, tId, tDeadline, tTry
   if the platform is "HTML5" then
      return "mailxt: a web page has no sockets, so it cannot reach a mail server"
   end if
   if pAccount["host"] is empty then return "mailxt: the account has no host"
   if pAccount["security"] is not among the items of "tls,starttls,none" then
      return "mailxt: security must be tls, starttls or none, not" && pAccount["security"]
   end if
   if not matchText(pAccount["host"], "^[A-Za-z0-9.\-]+$") then
      return "mailxt: not a host name:" && pAccount["host"]
   end if
   if not matchText(pAccount["port"], "^[0-9]+$") then
      return "mailxt: not a port:" && pAccount["port"]
   end if
   -- Two tries at connecting. ENGINE: what the socket thread's select()
   -- said of a socket closed a moment ago can reach a new socket given the
   -- same descriptor number, as "select error" or "Error 107 reading
   -- socket" before it has connected (docs/engine-findings.md). A second
   -- try costs a refused connection one more refusal.
   repeat with tTry = 1 to 2
      add 1 to sMailNextId
      put "m" & sMailNextId into tId
      put pAccount["host"] & ":" & pAccount["port"] & "|mailxt" & sMailNextId into tSock
      put tId into sMailSock[tSock]
      put tSock into sMailConn[tId]["socket"]
      put empty into sMailConn[tId]["buf"]
      put false into sMailConn[tId]["connected"]
      put false into sMailConn[tId]["closed"]
      put empty into sMailConn[tId]["error"]
      put pKind into sMailConn[tId]["kind"]
      put pAccount["host"] into sMailConn[tId]["host"]
      put pAccount["timeout"] into sMailConn[tId]["timeout"]
      put pAccount["verify"] is not false into sMailConn[tId]["verify"]
      put 0 into sMailConn[tId]["tag"]
      put false into sMailConn[tId]["secure"]
      put false into sMailConn[tId]["reading"]
      __mailLog "--", "connect" && pAccount["host"] & ":" & pAccount["port"] && pAccount["security"]
      open socket to tSock with message "mailSocketConnected"
      if the result is not empty then
         get the result
         __mailDrop tId
         return "mailxt: could not connect to" && pAccount["host"] & ":" && it
      end if
      put __mailDeadline(tId) into tDeadline
      wait until sMailConn[tId]["connected"] or sMailConn[tId]["closed"] \
            or the milliseconds > tDeadline with messages
      if sMailConn[tId]["connected"] then exit repeat
      if tTry is 1 and sMailConn[tId]["error"] is not empty then
         __mailDrop tId
         __mailLog "--", "connect again after a stale select error"
         next repeat
      end if
      return __mailStall(tId, "connecting")
   end repeat
   if pAccount["security"] is "tls" then
      __mailSecure tId, (pKind is "http")
      if the result is not empty then return the result
   end if
   put tId into rId
   return empty
end __mailOpen

/**
Summary: Notes that a mailxt socket has connected.

pSocket: The socket.

Description:
The engine sends this message when a socket mailxt opened connects. It
is not for you to call.
*/
on mailSocketConnected pSocket
   local tId
   put sMailSock[pSocket] into tId
   if tId is not empty and sMailConn[tId] is an array then
      put true into sMailConn[tId]["connected"]
   end if
end mailSocketConnected

private command __mailDrop pId
   local tSock
   if sMailConn[pId] is not an array then exit __mailDrop
   put sMailConn[pId]["socket"] into tSock
   delete variable sMailConn[pId]
   delete variable sMailSock[tSock]
   if tSock is among the lines of the openSockets then close socket tSock
   -- ENGINE: the socket thread may already have posted what select() said
   -- of this socket's descriptor. Let that be handled now, while no new
   -- socket can have been given the same number (docs/engine-findings.md).
   wait 0 milliseconds with messages
end __mailDrop

-- Takes what has arrived, waiting until something has or the deadline
-- passes.
--
-- WHY A MESSAGE READ, AND WHY ONLY AFTER THE HANDSHAKE
-- (docs/engine-findings.md). A BLOCKING read with a condition never times
-- out. A blocking read "until empty" polls, but each poll that finds
-- nothing makes engines before OXT-Beyond 0.2.8 hold back the next write
-- for good. A message read is safe once TLS is up: armed during a handshake
-- it would hide a failed name check, which is why __mailSecure finishes the
-- handshake with a write before anything is read.
private command __mailFill pId, pDeadline
   local tSock, tHad
   put sMailConn[pId]["socket"] into tSock
   put the length of sMailConn[pId]["buf"] into tHad
   -- Read only when something has arrived: a message read, never a
   -- blocking one, and never armed before a TLS handshake has ended
   -- (__mailSecure ends it with a write first).
   if not sMailConn[pId]["reading"] and not sMailConn[pId]["closed"] then
      put true into sMailConn[pId]["reading"]
      read from socket tSock with message "mailSocketRead"
   end if
   wait until the length of sMailConn[pId]["buf"] > tHad or sMailConn[pId]["closed"] \
         or the milliseconds > pDeadline with messages
end __mailFill

-- Starts TLS on an open socket: implicit TLS, or after STARTTLS.
private command __mailSecure pId, pClientFirst
   local tHost
   put sMailConn[pId]["host"] into tHost
   if sMailConn[pId]["verify"] then
      secure socket sMailConn[pId]["socket"] with verification for host tHost
   else
      secure socket sMailConn[pId]["socket"] without verification
   end if
   if the result is not empty then
      get the result
      __mailDrop pId
      return "mailxt: TLS with" && tHost && "failed:" && it
   end if
   put true into sMailConn[pId]["secure"]
   put 0 into sMailConn[pId]["tlsWrites"]
   -- The handshake is driven by a WRITE, never a read: a failed check is
   -- then reported (no message read is pending, finding 3). When the client
   -- speaks first (after STARTTLS, and for HTTPS) the caller's next write
   -- drives it, and is sent the moment the handshake ends: engines before
   -- OXT-Beyond 0.2.8 hold back every write that comes after a read that
   -- found no data, which a TLS 1.3 server's session tickets cause, so a
   -- write that waited would wait for ever (finding 8). When the server
   -- speaks first an empty write drives it; the greeting clears the hold.
   if pClientFirst is true then
      __mailLog "--", "TLS starting"
      return empty
   end if
   local tDeadline
   put false into sMailConn[pId]["written"]
   write empty to socket sMailConn[pId]["socket"] with message "mailSocketWritten"
   put __mailDeadline(pId) into tDeadline
   wait until sMailConn[pId]["written"] or sMailConn[pId]["closed"] \
         or the milliseconds > tDeadline with messages
   if not sMailConn[pId]["written"] or sMailConn[pId]["closed"] then
      return __mailStall(pId, "starting TLS")
   end if
   __mailLog "--", "TLS started"
   return empty
end __mailSecure

private function __mailDeadline pId
   return the milliseconds + sMailConn[pId]["timeout"]
end __mailDeadline

-- The error for a read that ran out: the connection is closed, because a
-- read is still armed on it and its next bytes would be out of step.
private function __mailStall pId, pWhat
   local tHost, tSecure, tErr, tUntil
   put sMailConn[pId]["host"] into tHost
   put sMailConn[pId]["secure"] into tSecure
   -- A failed TLS check ends the read as a plain end of stream, and the
   -- engine's reason arrives just after as socketError: wait for it
   -- briefly, so the error says why.
   if sMailConn[pId]["closed"] and sMailConn[pId]["error"] is empty then
      put the milliseconds + 200 into tUntil
      wait until sMailConn[pId]["error"] is not empty or the milliseconds > tUntil with messages
   end if
   put sMailConn[pId]["error"] into tErr
   if tErr is not empty then
      __mailDrop pId
      return "mailxt: the connection to" && tHost && "failed while" && pWhat & ":" && tErr
   end if
   if sMailConn[pId]["closed"] then
      __mailDrop pId
      return "mailxt:" && tHost && "closed the connection while" && pWhat
   end if
   __mailDrop pId
   if tSecure then
      return "mailxt: no answer from" && tHost && "while" && pWhat && \
            "(a server whose TLS certificate is not trusted ends this way too)"
   end if
   return "mailxt: no answer from" && tHost && "while" && pWhat
end __mailStall

-- One line, without its CRLF, as bytes.
private command __mailReadLine pId, pWhat, @rLine
   local tPos, tDeadline
   if sMailConn[pId] is not an array then return "mailxt: that connection is closed"
   put __mailDeadline(pId) into tDeadline
   repeat
      put byteOffset(crlf, sMailConn[pId]["buf"]) into tPos
      if tPos > 0 then
         put byte 1 to (tPos - 1) of sMailConn[pId]["buf"] into rLine
         delete byte 1 to (tPos + 1) of sMailConn[pId]["buf"]
         return empty
      end if
      if sMailConn[pId]["closed"] or the milliseconds > tDeadline then
         return __mailStall(pId, pWhat)
      end if
      __mailFill pId, tDeadline
   end repeat
end __mailReadLine

-- Exactly pCount bytes.
private command __mailReadBytes pId, pCount, pWhat, @rData
   local tDeadline
   if sMailConn[pId] is not an array then return "mailxt: that connection is closed"
   put __mailDeadline(pId) into tDeadline
   put the number of bytes of sMailConn[pId]["buf"] into sMailConn[pId]["lastSize"]
   repeat
      if the number of bytes of sMailConn[pId]["buf"] >= pCount then
         put byte 1 to pCount of sMailConn[pId]["buf"] into rData
         delete byte 1 to pCount of sMailConn[pId]["buf"]
         return empty
      end if
      if sMailConn[pId]["closed"] or the milliseconds > tDeadline then
         return __mailStall(pId, pWhat)
      end if
      -- A long message is still arriving: progress moves the deadline.
      if the number of bytes of sMailConn[pId]["buf"] > sMailConn[pId]["lastSize"] then
         put the number of bytes of sMailConn[pId]["buf"] into sMailConn[pId]["lastSize"]
         put __mailDeadline(pId) into tDeadline
      end if
      __mailFill pId, tDeadline
   end repeat
end __mailReadBytes

-- Everything to the end of the stream (an HTTP answer without a length).
private command __mailReadAll pId, pWhat, @rData
   local tDeadline, tSize
   put __mailDeadline(pId) into tDeadline
   put -1 into tSize
   repeat
      if sMailConn[pId]["closed"] then
         put sMailConn[pId]["buf"] into rData
         return empty
      end if
      if the milliseconds > tDeadline then return __mailStall(pId, pWhat)
      if the number of bytes of sMailConn[pId]["buf"] > tSize then
         put the number of bytes of sMailConn[pId]["buf"] into tSize
         put __mailDeadline(pId) into tDeadline
      end if
      __mailFill pId, tDeadline
   end repeat
end __mailReadAll

private command __mailWrite pId, pData, pLogText
   if sMailConn[pId] is not an array then return "mailxt: that connection is closed"
   if sMailConn[pId]["closed"] then return __mailStall(pId, "sending")
   __mailLog ">", pLogText
   local tDeadline
   put false into sMailConn[pId]["written"]
   write pData to socket sMailConn[pId]["socket"] with message "mailSocketWritten"
   if the result is not empty then
      get the result
      __mailDrop pId
      return "mailxt: could not send to the server:" && it
   end if
   put __mailDeadline(pId) into tDeadline
   -- ENGINE (finding 8): before OXT-Beyond 0.2.8 the first small writes
   -- after a TLS handshake can be held back for good. Five seconds without
   -- a byte of a small write going out is that, not a slow network: the
   -- connection is dropped and the open that met it is tried again.
   local tHoldAt
   put 0 into tHoldAt
   if sMailConn[pId]["secure"] and sMailConn[pId]["tlsWrites"] < 3 and the length of pData < 65536 then
      put min(tDeadline, the milliseconds + 5000) into tHoldAt
   end if
   if sMailConn[pId]["secure"] then add 1 to sMailConn[pId]["tlsWrites"]
   wait until sMailConn[pId]["written"] or sMailConn[pId]["closed"] \
         or the milliseconds > tDeadline or (tHoldAt > 0 and the milliseconds > tHoldAt) with messages
   if not sMailConn[pId]["written"] and not sMailConn[pId]["closed"] and tHoldAt > 0 \
         and the milliseconds > tHoldAt and the milliseconds <= tDeadline then
      put true into sMailHeld
      __mailLog "--", "the engine held a TLS write back; trying again"
      get sMailConn[pId]["host"]
      __mailDrop pId
      return "mailxt: the engine held back a write to" && it && \
            "(an engine older than OXT-Beyond 0.2.8 can; try implicit TLS)"
   end if
   if not sMailConn[pId]["written"] then return __mailStall(pId, "sending")
   return empty
end __mailWrite

/**
Summary: Takes data that arrived on a mailxt socket.

pSocket: The socket.

pData: What arrived.

Description:
The engine sends this message when a read mailxt asked for completes.
It is not for you to call.
*/
on mailSocketRead pSocket, pData
   local tId
   put sMailSock[pSocket] into tId
   if tId is not empty and sMailConn[tId] is an array then
      put false into sMailConn[tId]["reading"]
      put pData after sMailConn[tId]["buf"]
   end if
end mailSocketRead

/**
Summary: Notes that a write on a mailxt socket has gone out.

pSocket: The socket.

Description:
The engine sends this message when a write mailxt made completes. It
is not for you to call.
*/
on mailSocketWritten pSocket
   local tId
   put sMailSock[pSocket] into tId
   if tId is not empty and sMailConn[tId] is an array then
      put true into sMailConn[tId]["written"]
   end if
end mailSocketWritten

-- STARTTLS: the plain connection becomes TLS in place. The command that
-- follows is a blocking write, which drives the handshake and reports a
-- failed certificate check.
private command __mailStartTls pId
   local tHost
   put sMailConn[pId]["host"] into tHost
   if sMailConn[pId]["reading"] then
      -- A message read armed while the handshake finishes would hide a
      -- failed name check (docs/engine-findings.md, finding 3).
      __mailDrop pId
      return "mailxt:" && tHost && "could not start TLS: a read was still waiting"
   end if
   if sMailConn[pId]["buf"] is not empty then
      -- Bytes after the go-ahead and before TLS: a man in the middle
      -- injecting commands (CVE-2011-0411 and its family). Refuse.
      __mailDrop pId
      return "mailxt:" && tHost && "sent data before TLS started; refused"
   end if
   __mailSecure pId, true
   return the result
end __mailStartTls

-- The engine's socket messages, for mailxt's sockets only. Each wrapper
-- asks the named function, which answers true when the socket was ours;
-- every other socket's message is passed on, so a stack that has sockets
-- of its own still gets its messages.

/**
Summary: Handles the close of a mailxt socket.

pSocket: The socket that closed.

Returns: true when the socket was one of mailxt's, otherwise false.

Description:
A stack that defines its own socketClosed handler can call this and pass
the message on only when it returns false.
*/
function mailSocketClosed pSocket
   local tId
   put sMailSock[pSocket] into tId
   if tId is empty then return false
   if sMailConn[tId] is an array then
      put true into sMailConn[tId]["closed"]
   end if
   return true
end mailSocketClosed

on socketClosed pSocket
   if mailSocketClosed(pSocket) then exit socketClosed
   pass socketClosed
end socketClosed

/**
Summary: Handles an error on a mailxt socket.

pSocket: The socket.

pError: The engine's error text.

Returns: true when the socket was one of mailxt's, otherwise false.
*/
function mailSocketError pSocket, pError
   local tId
   put sMailSock[pSocket] into tId
   if tId is empty then return false
   if sMailConn[tId] is an array then
      __mailLog "--", "socket error:" && pError
      put pError into sMailConn[tId]["error"]
      put true into sMailConn[tId]["closed"]
   end if
   return true
end mailSocketError

on socketError pSocket, pError
   if mailSocketError(pSocket, pError) then exit socketError
   pass socketError
end socketError

/**
Summary: Handles the engine's timeout message for a mailxt socket.

pSocket: The socket.

Returns: true when the socket was one of mailxt's, otherwise false.

Description:
mailxt keeps its own deadlines, so for its sockets the message is only
consumed.
*/
function mailSocketTimeout pSocket
   return sMailSock[pSocket] is not empty
end mailSocketTimeout

on socketTimeout pSocket
   if mailSocketTimeout(pSocket) then exit socketTimeout
   pass socketTimeout
end socketTimeout

--------------------------------------------------------------------------
-- SMTP
--------------------------------------------------------------------------

-- One reply, which may run over several lines ("250-..." then "250 ...").
-- rCode is the three-digit code, rText the lines' text.
private command __mailSmtpReply pId, pWhat, @rCode, @rText
   local tLine
   put empty into rText
   repeat
      __mailReadLine pId, pWhat, tLine
      if the result is not empty then return the result
      put __mailByteText(tLine) into tLine
      __mailLog "<", tLine
      if not matchText(tLine, "^[2-5][0-9][0-9]([ -]|$)") then
         __mailDrop pId
         return "mailxt: not an SMTP reply:" && char 1 to 80 of tLine
      end if
      put char 1 to 3 of tLine into rCode
      put char 5 to -1 of tLine & return after rText
      if char 4 of tLine is not "-" then exit repeat
   end repeat
   delete the last char of rText
   return empty
end __mailSmtpReply

-- Sends one command and reads its reply; refuses a reply whose code is
-- not one of pWant (a comma list of codes or first digits).
private command __mailSmtpCmd pId, pLine, pWant, pLogText, @rCode, @rText
   if pLogText is empty then put pLine into pLogText
   __mailWrite pId, pLine & crlf, pLogText
   if the result is not empty then return the result
   __mailSmtpReply pId, "waiting for the reply to" && word 1 of pLogText, rCode, rText
   if the result is not empty then return the result
   if rCode is not among the items of pWant and char 1 of rCode is not among the items of pWant then
      return "mailxt: the server refused" && word 1 to 2 of pLogText & ":" && rCode && line 1 of rText
   end if
   return empty
end __mailSmtpCmd

private command __mailEhlo pId, pName
   local tCode, tText
   __mailSmtpCmd pId, "EHLO" && pName, "250", , tCode, tText
   if the result is not empty then return the result
   -- The capabilities: every line after the greeting line, upper case.
   put toUpper(line 2 to -1 of tText) into sMailConn[pId]["caps"]
   return empty
end __mailEhlo

private function __mailSmtpHas pId, pWord
   repeat for each line tLine in sMailConn[pId]["caps"]
      if word 1 of tLine is pWord then return true
   end repeat
   return false
end __mailSmtpHas

private function __mailSmtpAuths pId
   repeat for each line tLine in sMailConn[pId]["caps"]
      if word 1 of tLine is "AUTH" or char 1 to 5 of tLine is "AUTH=" then
         replace "=" with space in tLine
         return word 2 to -1 of tLine
      end if
   end repeat
   return empty
end __mailSmtpAuths

/**
Summary: Returns the SASL XOAUTH2 sign-in string for an OAuth2 token.

pUser: The mailbox's address.

pToken: The OAuth2 access token.

Returns: The base64 string that SMTP's AUTH XOAUTH2 and IMAP's
AUTHENTICATE XOAUTH2 send.

Example:
put mailXOAuth2("ada@example.com", tTokens["access_token"]) into tSasl

Description:
You need it only to sign in to a server by hand: <mailSend> and
<mailImapOpen> build it from the account's "token".
*/
function mailXOAuth2 pUser, pToken
   return __mailB64(textEncode("user=" & pUser & numToChar(1) & "auth=Bearer " & pToken & \
         numToChar(1) & numToChar(1), "UTF-8"))
end mailXOAuth2

private command __mailSmtpAuth pId, pAccount
   local tAuths, tCode, tText, tJson
   if pAccount["token"] is empty and pAccount["password"] is empty then return empty
   if not sMailConn[pId]["secure"] and pAccount["allowInsecureAuth"] is not true then
      __mailDrop pId
      return "mailxt: refusing to send a password or token over a connection that is not encrypted " & \
            "(set the account's security to tls or starttls)"
   end if
   put __mailSmtpAuths(pId) into tAuths
   if pAccount["token"] is not empty then
      __mailWrite pId, "AUTH XOAUTH2" && mailXOAuth2(pAccount["user"], pAccount["token"]) & crlf, \
            "AUTH XOAUTH2 [sign-in hidden]"
      if the result is not empty then return the result
      __mailSmtpReply pId, "signing in", tCode, tText
      if the result is not empty then return the result
      if tCode is "334" then
         -- The server's error, base64 JSON; it waits for an empty line.
         put __mailByteText(base64Decode(tText)) into tJson
         __mailWrite pId, crlf, "(empty line)"
         if the result is not empty then return the result
         __mailSmtpReply pId, "signing in", tCode, tText
         if the result is not empty then return the result
         return "mailxt: the server refused the OAuth2 token:" && tCode && line 1 of tText && tJson
      end if
      if tCode is not "235" then
         return "mailxt: the server refused the OAuth2 token:" && tCode && line 1 of tText
      end if
      return empty
   end if
   if "PLAIN" is among the words of tAuths or tAuths is empty then
      __mailWrite pId, "AUTH PLAIN" && __mailB64(numToChar(0) & textEncode(pAccount["user"], "UTF-8") & \
            numToChar(0) & textEncode(pAccount["password"], "UTF-8")) & crlf, "AUTH PLAIN [sign-in hidden]"
      if the result is not empty then
         return the result
      end if
   else if "LOGIN" is among the words of tAuths then
      __mailSmtpCmd pId, "AUTH LOGIN", "334", , tCode, tText
      if the result is not empty then return the result
      __mailSmtpCmd pId, __mailB64(textEncode(pAccount["user"], "UTF-8")), "334", "[user name hidden]", tCode, tText
      if the result is not empty then return the result
      __mailWrite pId, __mailB64(textEncode(pAccount["password"], "UTF-8")) & crlf, "[password hidden]"
      if the result is not empty then
         return the result
      end if
   else
      return "mailxt: the server offers no password sign-in this kit knows (it offers:" && tAuths & ")"
   end if
   __mailSmtpReply pId, "signing in", tCode, tText
   if the result is not empty then return the result
   if tCode is not "235" then
      return "mailxt: the server refused the user name or password:" && tCode && line 1 of tText
   end if
   return empty
end __mailSmtpAuth

/**
Summary: Opens a connection to an SMTP server and signs in.

pAccount: An array: "host", "port", "security" (tls, starttls or none),
"user", and "password" or "token" (an OAuth2 access token). Or make one
with <mailAccount>.

Returns: The connection id in it, for <mailSmtpSend> and <mailSmtpClose>.

Example:
mailSmtpOpen mailAccount("gmail", "smtp", "me@gmail.com", tAppPassword)
if the result is not empty then answer the result
put it into tConnection

Description:
Open one connection to send many messages, such as a batch of invoices.
For one message, <mailSend> opens, sends and closes for you.

With security "starttls" the connection must become encrypted before
anything else is sent: a server that does not offer it is refused. A
password or token is never sent over a connection that is not encrypted
unless the account's "allowInsecureAuth" is true. Server certificates
are checked unless the account's "verify" is false.
*/
command mailSmtpOpen pAccount
   local tTry, tErr
   repeat with tTry = 1 to 3
      put false into sMailHeld
      __mailSmtpOpenOnce pAccount
      put the result into tErr
      if tErr is empty then return it for value
      if not sMailHeld then exit repeat
   end repeat
   return tErr for error
end mailSmtpOpen

private command __mailSmtpOpenOnce pAccount
   local tId, tCode, tText, tHelo
   put __mailNormalize(pAccount, "smtp") into pAccount
   __mailOpen pAccount, "smtp", tId
   if the result is not empty then return the result for error
   __mailSmtpReply tId, "waiting for the greeting", tCode, tText
   if the result is not empty then return the result for error
   if tCode is not "220" then
      __mailDrop tId
      return "mailxt: the server would not take mail:" && tCode && line 1 of tText for error
   end if
   put pAccount["helo"] into tHelo
   if tHelo is empty then put "[127.0.0.1]" into tHelo
   __mailEhlo tId, tHelo
   if the result is not empty then
      get the result
      __mailDrop tId
      return it for error
   end if
   if pAccount["security"] is "starttls" then
      if not __mailSmtpHas(tId, "STARTTLS") then
         __mailDrop tId
         return "mailxt:" && pAccount["host"] && "does not offer STARTTLS, so the connection " & \
               "cannot be encrypted; refused" for error
      end if
      __mailSmtpCmd tId, "STARTTLS", "220", , tCode, tText
      if the result is not empty then
         get the result
         __mailDrop tId
         return it for error
      end if
      __mailStartTls tId
      if the result is not empty then return the result for error
      -- After TLS the server's capabilities are asked again; the ones
      -- seen in the clear are forgotten (they could have been forged).
      __mailEhlo tId, tHelo
      if the result is not empty then
         get the result
         __mailDrop tId
         return it for error
      end if
   end if
   __mailSmtpAuth tId, pAccount
   if the result is not empty then
      get the result
      __mailDrop tId
      return it for error
   end if
   return tId for value
end __mailSmtpOpenOnce

-- DATA's body: CRLF lines, a line starting with "." doubled, ending CRLF.
private function __mailDotStuff pData
   put __mailCrlf(pData) into pData
   if char 1 of pData is "." then put "." before pData
   replace crlf & "." with crlf & ".." in pData
   if char -2 to -1 of pData is not crlf then put crlf after pData
   return pData
end __mailDotStuff

/**
Summary: Sends a message over an open SMTP connection.

pConnection: The id from <mailSmtpOpen>.

pMessage: A message array (see <mailCompose>), or a message already
composed. For a composed message, give the sender and recipients in
pFrom and pRecipients.

pFrom: Optional. The envelope sender; the message's From when empty.

pRecipients: Optional. The envelope recipients, one per line; the
message's To, Cc and Bcc when empty.

Returns: The server's acceptance line in it, which usually carries the
id it gave the message.

Example:
-- once for each customer, over the one connection
mailSmtpSend tConnection, tMessage
if the result is not empty then put tCustomer & tab & the result & return after tFailed

Description:
If the server refuses any recipient, nothing is sent and the result
names every refused address. The connection stays open for the next
message unless the server closed it.
*/
command mailSmtpSend pConnection, pMessage, pFrom, pRecipients
   local tData, tCode, tText, tRefused, tSize, tFromAddr, tLine
   if sMailConn[pConnection]["kind"] is not "smtp" then
      return "mailxt: not an open SMTP connection:" && pConnection for error
   end if
   if pMessage is an array then
      put mailCompose(pMessage) into tData
      if the result is not empty then return the result for error
      if pFrom is empty then put mailAddressOf(pMessage["from"]) into pFrom
      if pRecipients is empty then
         put mailRecipients(pMessage) into pRecipients
      end if
   else
      put pMessage into tData
   end if
   put mailAddressOf(pFrom) into tFromAddr
   if not __mailAddressOk(tFromAddr) then return "mailxt: not a sender address:" && pFrom for error
   if pRecipients is empty then return "mailxt: no recipients" for error
   put __mailDotStuff(tData) into tData
   put "MAIL FROM:<" & tFromAddr & ">" into tLine
   if __mailSmtpHas(pConnection, "SIZE") then
      put " SIZE=" & the number of bytes of tData after tLine
   end if
   __mailSmtpCmd pConnection, tLine, "250", , tCode, tText
   if the result is not empty then return the result for error
   put empty into tRefused
   repeat for each line tRcpt in pRecipients
      if word 1 to -1 of tRcpt is empty then next repeat
      put mailAddressOf(tRcpt) into tRcpt
      if not __mailAddressOk(tRcpt) then
         put tRcpt && "(not an address)" & return after tRefused
         next repeat
      end if
      __mailSmtpCmd pConnection, "RCPT TO:<" & tRcpt & ">", "250,251", , tCode, tText
      if the result is not empty then
         if sMailConn[pConnection] is not an array then return the result for error
         put tRcpt && "(" & tCode && line 1 of tText & ")" & return after tRefused
      end if
   end repeat
   if tRefused is not empty then
      delete the last char of tRefused
      __mailSmtpCmd pConnection, "RSET", "250", , tCode, tText
      replace return with ", " in tRefused
      return "mailxt: nothing was sent; the server refused:" && tRefused for error
   end if
   __mailSmtpCmd pConnection, "DATA", "354", , tCode, tText
   if the result is not empty then return the result for error
   __mailWrite pConnection, tData & "." & crlf, "(message," && the number of bytes of tData && "bytes)"
   if the result is not empty then return the result for error
   __mailSmtpReply pConnection, "waiting for the server to accept the message", tCode, tText
   if the result is not empty then return the result for error
   if tCode is not "250" then
      return "mailxt: the server did not accept the message:" && tCode && line 1 of tText for error
   end if
   return line 1 of tText for value
end mailSmtpSend

/**
Summary: Closes an SMTP connection.

pConnection: The id from <mailSmtpOpen>.

Example:
mailSmtpClose tConnection
*/
command mailSmtpClose pConnection
   local tCode, tText
   if sMailConn[pConnection] is not an array then return empty
   if not sMailConn[pConnection]["closed"] then
      -- QUIT politely, but a slow answer does not hold the app up.
      put 5000 into sMailConn[pConnection]["timeout"]
      __mailSmtpCmd pConnection, "QUIT", "2", , tCode, tText
   end if
   __mailDrop pConnection
   return empty
end mailSmtpClose

/**
Summary: Sends one message: connects, signs in, sends and disconnects.

pAccount: An SMTP account array (see <mailSmtpOpen> and <mailAccount>).

pMessage: A message array (see <mailCompose>).

Returns: The server's acceptance line in it.

Example:
put "Shop <orders@example.com>" into tMessage["from"]
put tCustomerEmail into tMessage["to"]
put "Invoice 1042" into tMessage["subject"]
put "Your invoice is attached. Thank you!" into tMessage["text"]
mailAttachFile tMessage, tInvoicePath
mailSend tAccount, tMessage
if the result is not empty then answer error the result
*/
command mailSend pAccount, pMessage
   local tId, tReply, tErr
   mailSmtpOpen pAccount
   if the result is not empty then return the result for error
   put it into tId
   mailSmtpSend tId, pMessage
   put the result into tErr
   put it into tReply
   mailSmtpClose tId
   if tErr is not empty then return tErr for error
   return tReply for value
end mailSend

--------------------------------------------------------------------------
-- IMAP
--------------------------------------------------------------------------

-- An IMAP quoted string. Line breaks cannot be quoted, so they are refused
-- by the callers that take text from a user.
private function __mailImapQuote pText
   replace "\" with "\\" in pText
   replace quote with "\" & quote in pText
   return quote & pText & quote
end __mailImapQuote

/**
Summary: Encodes a folder name the way IMAP spells it.

pName: A folder name as people read it, such as "Entw" & numToCodepoint(252) & "rfe".

Returns: The name in IMAP's modified UTF-7 (RFC 3501 section 5.1.3).

Description:
<mailImapSelect> and <mailImapMove> encode names for you. You need this
only for <mailImapCommand>.
*/
function mailImapEncodeFolder pName
   local tOut, tRun, tB64
   put empty into tOut
   put empty into tRun
   repeat for each codepoint tChar in pName & numToChar(1)
      if tChar is not numToChar(1) and (codepointToNum(tChar) < 32 or codepointToNum(tChar) > 126) then
         put tChar after tRun
         next repeat
      end if
      if tRun is not empty then
         put __mailB64(__mailUtf16Be(tRun)) into tB64
         replace "/" with "," in tB64
         replace "=" with empty in tB64
         put "&" & tB64 & "-" after tOut
         put empty into tRun
      end if
      if tChar is numToChar(1) then exit repeat
      if tChar is "&" then
         put "&-" after tOut
      else
         put tChar after tOut
      end if
   end repeat
   return tOut
end mailImapEncodeFolder

-- ENGINE: textEncode(..., "UTF-16BE") on Windows (OXT-Beyond 0.2.7)
-- writes 00 00 for U+00FC (CI, 2026-11-30): its byte swap loses the
-- character, while "UTF-16LE", which a little-endian host does not swap,
-- is right. So encode little-endian and swap each pair here.
private function __mailUtf16Be pText
   local tLe, tOut, tPos
   put textEncode(pText, "UTF-16LE") into tLe
   put byte 1 to 0 of tLe into tOut
   put 1 into tPos
   repeat while tPos < the number of bytes of tLe
      put byte (tPos + 1) of tLe after tOut
      put byte tPos of tLe after tOut
      add 2 to tPos
   end repeat
   return tOut
end __mailUtf16Be

/**
Summary: Decodes a folder name from IMAP's modified UTF-7.

pName: A folder name as the server sent it.

Returns: The name as people read it.
*/
function mailImapDecodeFolder pName
   local tOut, tPos, tEnd, tB64
   put empty into tOut
   repeat
      put offset("&", pName) into tPos
      if tPos is 0 then
         put pName after tOut
         exit repeat
      end if
      put char 1 to (tPos - 1) of pName after tOut
      delete char 1 to tPos of pName
      put offset("-", pName) into tEnd
      if tEnd is 0 then
         put "&" & pName after tOut
         exit repeat
      end if
      put char 1 to (tEnd - 1) of pName into tB64
      delete char 1 to tEnd of pName
      if tB64 is empty then
         put "&" after tOut
         next repeat
      end if
      replace "," with "/" in tB64
      repeat while the length of tB64 mod 4 is not 0
         put "=" after tB64
      end repeat
      try
         put textDecode(base64Decode(tB64), "UTF-16BE") after tOut
      catch tErr
         put "&" & tB64 & "-" after tOut
      end try
   end repeat
   return tOut
end mailImapDecodeFolder

-- One complete response "line": the text with every literal {n} taken
-- out into rLiterals[1..], in order, and "{n}" left in the text.
private command __mailImapReadResponse pId, pWhat, @rText, @rLiterals
   local tLine, tCount, tData, tN
   put empty into rText
   put empty into rLiterals
   put 0 into tN
   repeat
      __mailReadLine pId, pWhat, tLine
      if the result is not empty then return the result
      put __mailByteText(tLine) after rText
      if not matchText(tLine, "\{([0-9]+)\+?\}$", tCount) then exit repeat
      __mailReadBytes pId, tCount, pWhat, tData
      if the result is not empty then return the result
      add 1 to tN
      put tData into rLiterals[tN]
   end repeat
   return empty
end __mailImapReadResponse

-- Sends a tagged command and collects the untagged responses until its
-- own tagged reply. rUntagged[n]["text"] and rUntagged[n]["literals"].
-- The result is empty for OK, an error for NO, BAD or a lost connection.
private command __mailImapCmd pId, pCommand, pLogText, @rUntagged, @rStatus
   local tTag, tText, tLits, tN
   if sMailConn[pId]["kind"] is not "imap" then return "mailxt: not an open IMAP connection:" && pId
   add 1 to sMailConn[pId]["tag"]
   put "x" & sMailConn[pId]["tag"] into tTag
   if pLogText is empty then put pCommand into pLogText
   __mailWrite pId, tTag && pCommand & crlf, tTag && pLogText
   if the result is not empty then return the result
   put empty into rUntagged
   put 0 into tN
   repeat
      __mailImapReadResponse pId, "waiting for the reply to" && word 1 of pLogText, tText, tLits
      if the result is not empty then return the result
      if word 1 of tText is tTag then
         __mailLog "<", tText
         put word 2 to -1 of tText into rStatus
         if word 1 of rStatus is "OK" then return empty
         return "mailxt: the server refused" && word 1 to 2 of pLogText & ":" && rStatus
      end if
      if char 1 of tText is "+" then
         -- A continuation nothing here asked for: end the command.
         __mailLog "<", tText
         __mailWrite pId, crlf, "(empty line)"
         if the result is not empty then return the result
         next repeat
      end if
      if word 2 of tText is "FETCH" then
         __mailLog "<", word 1 to 3 of tText && "..."
      else
         __mailLog "<", char 1 to 200 of tText
      end if
      if word 1 to 2 of tText is "* BYE" then
         put true into sMailConn[pId]["bye"]
      end if
      add 1 to tN
      put tText into rUntagged[tN]["text"]
      put tLits into rUntagged[tN]["literals"]
   end repeat
end __mailImapCmd

private command __mailImapCaps pId
   local tUntagged, tStatus
   __mailImapCmd pId, "CAPABILITY", , tUntagged, tStatus
   if the result is not empty then return the result
   put empty into sMailConn[pId]["caps"]
   repeat with tN = 1 to the number of elements of tUntagged
      if word 2 of tUntagged[tN]["text"] is "CAPABILITY" then
         put toUpper(word 3 to -1 of tUntagged[tN]["text"]) into sMailConn[pId]["caps"]
      end if
   end repeat
   return empty
end __mailImapCaps

private function __mailImapHas pId, pCap
   return pCap is among the words of sMailConn[pId]["caps"]
end __mailImapHas

private command __mailImapAuth pId, pAccount
   local tUntagged, tStatus, tTag, tText, tLits
   if pAccount["token"] is empty and pAccount["password"] is empty then return empty
   if not sMailConn[pId]["secure"] and pAccount["allowInsecureAuth"] is not true then
      return "mailxt: refusing to send a password or token over a connection that is not encrypted " & \
            "(set the account's security to tls or starttls)"
   end if
   if pAccount["token"] is not empty then
      if __mailImapHas(pId, "SASL-IR") then
         __mailImapCmd pId, "AUTHENTICATE XOAUTH2" && mailXOAuth2(pAccount["user"], pAccount["token"]), \
               "AUTHENTICATE XOAUTH2 [sign-in hidden]", tUntagged, tStatus
         if the result is not empty then return "mailxt: the server refused the OAuth2 token:" && tStatus
         return empty
      end if
      -- Without SASL-IR the string follows the server's "+".
      add 1 to sMailConn[pId]["tag"]
      put "x" & sMailConn[pId]["tag"] into tTag
      __mailWrite pId, tTag && "AUTHENTICATE XOAUTH2" & crlf, tTag && "AUTHENTICATE XOAUTH2"
      if the result is not empty then return the result
      __mailImapReadResponse pId, "signing in", tText, tLits
      if the result is not empty then return the result
      __mailLog "<", tText
      if char 1 of tText is not "+" then return "mailxt: the server refused XOAUTH2:" && tText
      __mailWrite pId, mailXOAuth2(pAccount["user"], pAccount["token"]) & crlf, "[sign-in hidden]"
      if the result is not empty then return the result
      repeat
         __mailImapReadResponse pId, "signing in", tText, tLits
         if the result is not empty then return the result
         __mailLog "<", tText
         if char 1 of tText is "+" then
            -- The error detail (base64 JSON); an empty line ends it.
            __mailWrite pId, crlf, "(empty line)"
            if the result is not empty then return the result
            next repeat
         end if
         if word 1 of tText is tTag then exit repeat
      end repeat
      if word 2 of tText is not "OK" then return "mailxt: the server refused the OAuth2 token:" && word 2 to -1 of tText
      return empty
   end if
   if __mailImapHas(pId, "LOGINDISABLED") then
      return "mailxt: the server does not accept a password here (LOGINDISABLED)"
   end if
   if pAccount["user"] contains return or pAccount["password"] contains return \
         or pAccount["user"] contains numToChar(10) or pAccount["password"] contains numToChar(10) then
      return "mailxt: a user name or password cannot hold a line break"
   end if
   __mailImapCmd pId, "LOGIN" && __mailImapQuote(pAccount["user"]) && __mailImapQuote(pAccount["password"]), \
         "LOGIN [sign-in hidden]", tUntagged, tStatus
   if the result is not empty then return "mailxt: the server refused the user name or password:" && tStatus
   return empty
end __mailImapAuth

/**
Summary: Opens a connection to an IMAP server and signs in.

pAccount: An array: "host", "port", "security" (tls, starttls or none),
"user", and "password" or "token" (an OAuth2 access token). Or make one
with <mailAccount>.

Returns: The connection id in it.

Example:
mailImapOpen mailAccount("gmail", "imap", "me@gmail.com", , tTokens["access_token"])
if the result is not empty then answer error the result
put it into tImap
mailImapSelect tImap, "INBOX"
mailImapSearch tImap, "UNSEEN"
put it into tUids

Description:
Certificates are checked, STARTTLS is required when asked for, and a
password or token never crosses an unencrypted connection, as for
<mailSmtpOpen>. Close the connection with <mailImapClose>.
*/
command mailImapOpen pAccount
   local tTry, tErr
   repeat with tTry = 1 to 3
      put false into sMailHeld
      __mailImapOpenOnce pAccount
      put the result into tErr
      if tErr is empty then return it for value
      if not sMailHeld then exit repeat
   end repeat
   return tErr for error
end mailImapOpen

private command __mailImapOpenOnce pAccount
   local tId, tText, tLits, tUntagged, tStatus
   put __mailNormalize(pAccount, "imap") into pAccount
   __mailOpen pAccount, "imap", tId
   if the result is not empty then return the result for error
   __mailImapReadResponse tId, "waiting for the greeting", tText, tLits
   if the result is not empty then return the result for error
   __mailLog "<", tText
   if word 1 to 2 of tText is not "* OK" and word 1 to 2 of tText is not "* PREAUTH" then
      __mailDrop tId
      return "mailxt: the server would not open a session:" && tText for error
   end if
   __mailImapCaps tId
   if the result is not empty then
      get the result
      __mailDrop tId
      return it for error
   end if
   if pAccount["security"] is "starttls" then
      if not __mailImapHas(tId, "STARTTLS") then
         __mailDrop tId
         return "mailxt:" && pAccount["host"] && "does not offer STARTTLS, so the connection " & \
               "cannot be encrypted; refused" for error
      end if
      __mailImapCmd tId, "STARTTLS", , tUntagged, tStatus
      if the result is not empty then
         get the result
         __mailDrop tId
         return it for error
      end if
      __mailStartTls tId
      if the result is not empty then return the result for error
      __mailImapCaps tId
      if the result is not empty then
         get the result
         __mailDrop tId
         return it for error
      end if
   end if
   if word 2 of tText is not "PREAUTH" then
      __mailImapAuth tId, pAccount
      if the result is not empty then
         get the result
         __mailDrop tId
         return it for error
      end if
      -- Many servers send new capabilities with the sign-in; ask again.
      __mailImapCaps tId
      if the result is not empty then return the result for error
   end if
   return tId for value
end __mailImapOpenOnce

/**
Summary: Closes an IMAP connection.

pConnection: The id from <mailImapOpen>.
*/
command mailImapClose pConnection
   local tUntagged, tStatus
   if sMailConn[pConnection] is not an array then return empty
   if not sMailConn[pConnection]["closed"] then
      put 5000 into sMailConn[pConnection]["timeout"]
      __mailImapCmd pConnection, "LOGOUT", , tUntagged, tStatus
   end if
   __mailDrop pConnection
   return empty
end mailImapClose

-- Parses one IMAP atom-or-string list item at the start of pText;
-- rest returned in pText. Handles "quoted", NIL and atoms.
private function __mailImapToken @xText
   local tOut, tPos, tChar
   put word 1 to -1 of xText into xText
   if char 1 of xText is quote then
      put empty into tOut
      put 2 into tPos
      repeat while tPos <= the length of xText
         put char tPos of xText into tChar
         if tChar is "\" then
            add 1 to tPos
            put char tPos of xText after tOut
         else if tChar is quote then
            exit repeat
         else
            put tChar after tOut
         end if
         add 1 to tPos
      end repeat
      delete char 1 to tPos of xText
      return tOut
   end if
   put word 1 of xText into tOut
   delete word 1 of xText
   if tOut is "NIL" then return empty
   return tOut
end __mailImapToken

/**
Summary: Lists a mailbox's folders.

pConnection: The id from <mailImapOpen>.

Returns: In it, one line per folder: its name as people read it, a tab,
then its flags (such as \Sent or \Trash, which name the special folders
whatever their language).

Example:
mailImapFolders tImap
put it into field "Folders"
*/
command mailImapFolders pConnection
   local tUntagged, tStatus, tOut, tText, tFlags, tName, tDelim
   __mailImapCmd pConnection, "LIST" && quote & quote && quote & "*" & quote, , tUntagged, tStatus
   if the result is not empty then return the result for error
   put empty into tOut
   repeat with tN = 1 to the number of elements of tUntagged
      put tUntagged[tN]["text"] into tText
      if word 2 of tText is not "LIST" then next repeat
      if not matchText(tText, "^\* LIST \(([^)]*)\) (.*)$", tFlags, tText) then next repeat
      put __mailImapToken(tText) into tDelim
      if tUntagged[tN]["literals"][1] is not empty then
         put __mailByteText(tUntagged[tN]["literals"][1]) into tName
      else
         put __mailImapToken(tText) into tName
      end if
      put mailImapDecodeFolder(tName) & tab & tFlags & return after tOut
   end repeat
   delete the last char of tOut
   return tOut for value
end mailImapFolders

/**
Summary: Opens a folder, so that the commands that follow work in it.

pConnection: The id from <mailImapOpen>.

pFolder: The folder's name, such as INBOX. Empty means INBOX.

pReadOnly: Optional. true to open it without changing anything in it.

Returns: In it, the number of messages in the folder.

Example:
mailImapSelect tImap, "INBOX"
put it && "messages" into field "Status"
*/
command mailImapSelect pConnection, pFolder, pReadOnly
   local tUntagged, tStatus, tCount, tVerb
   if pFolder is empty then put "INBOX" into pFolder
   if pFolder contains return or pFolder contains numToChar(10) then
      return "mailxt: a folder name cannot hold a line break" for error
   end if
   if pReadOnly is true then
      put "EXAMINE" into tVerb
   else
      put "SELECT" into tVerb
   end if
   __mailImapCmd pConnection, tVerb && __mailImapQuote(mailImapEncodeFolder(pFolder)), , tUntagged, tStatus
   if the result is not empty then return the result for error
   put 0 into tCount
   repeat with tN = 1 to the number of elements of tUntagged
      if word 3 of tUntagged[tN]["text"] is "EXISTS" then put word 2 of tUntagged[tN]["text"] into tCount
   end repeat
   put pFolder into sMailConn[pConnection]["selected"]
   return tCount for value
end mailImapSelect

-- A UID set the kit sends: numbers, ranges, commas, *. Lines or commas in.
private function __mailUidSet pUids
   replace return with "," in pUids
   replace space with empty in pUids
   if char -1 of pUids is "," then delete char -1 of pUids
   if not matchText(pUids, "^[0-9*]+(:[0-9*]+)?(,[0-9*]+(:[0-9*]+)?)*$") then return empty
   return pUids
end __mailUidSet

/**
Summary: Finds messages in the open folder.

pConnection: The id from <mailImapOpen>.

pCriteria: IMAP search criteria, such as UNSEEN, ALL, SINCE 1-Nov-2026,
or FROM "billing@example.com". Empty means ALL.

Returns: In it, the matching messages' UIDs, one per line, oldest first.

Example:
mailImapSearch tImap, "UNSEEN"
put it into tUids
mailImapFetch tImap, line 1 of tUids
put mailParse(it) into tMail

Description:
A UID names a message in its folder for as long as it stays there, so
UIDs are what the other commands take. Text in the criteria is ASCII;
for other text, search with <mailImapCommand>.
*/
command mailImapSearch pConnection, pCriteria
   local tUntagged, tStatus, tOut
   if pCriteria is empty then put "ALL" into pCriteria
   if pCriteria contains return or pCriteria contains numToChar(10) then
      return "mailxt: search criteria cannot hold a line break" for error
   end if
   __mailImapCmd pConnection, "UID SEARCH" && pCriteria, , tUntagged, tStatus
   if the result is not empty then return the result for error
   put empty into tOut
   repeat with tN = 1 to the number of elements of tUntagged
      if word 2 of tUntagged[tN]["text"] is "SEARCH" then
         repeat for each word tWord in word 3 to -1 of tUntagged[tN]["text"]
            if tWord is an integer then put tWord & return after tOut
         end repeat
      end if
   end repeat
   delete the last char of tOut
   sort lines of tOut numeric
   return tOut for value
end mailImapSearch

/**
Summary: Lists messages: who sent them, the subject, the date.

pConnection: The id from <mailImapOpen>.

pUids: UIDs from <mailImapSearch>, one per line or separated by commas.

Returns: In it, an array numbered from 1 in the order of pUids, each
element with "uid", "flags", "size", "from", "to", "cc", "subject",
"date" and "messageId", decoded. A message gone from the folder is left
out.

Example:
mailImapSearch tImap, "ALL"
mailImapList tImap, line -20 to -1 of it
put it into tList
put tList[1]["from"] & tab & tList[1]["subject"] & return after field "Inbox"

Description:
It reads only the headers, and does not mark anything as read.
*/
command mailImapList pConnection, pUids
   local tSet, tUntagged, tStatus, tByUid, tText, tUid, tFlags, tSize, tHead, tParsed, tOut, tN
   put __mailUidSet(pUids) into tSet
   if tSet is empty then return "mailxt: not a list of UIDs:" && char 1 to 60 of pUids for error
   __mailImapCmd pConnection, "UID FETCH" && tSet && \
         "(UID FLAGS RFC822.SIZE BODY.PEEK[HEADER.FIELDS (FROM TO CC SUBJECT DATE MESSAGE-ID)])", , tUntagged, tStatus
   if the result is not empty then return the result for error
   repeat with i = 1 to the number of elements of tUntagged
      put tUntagged[i]["text"] into tText
      if word 3 of tText is not "FETCH" then next repeat
      if not matchText(tText, "UID ([0-9]+)", tUid) then next repeat
      get matchText(tText, "FLAGS \(([^)]*)\)", tFlags)
      get matchText(tText, "RFC822\.SIZE ([0-9]+)", tSize)
      put tUntagged[i]["literals"][1] into tHead
      put mailParse(tHead & crlf) into tParsed
      put tUid into tByUid[tUid]["uid"]
      put tFlags into tByUid[tUid]["flags"]
      put tSize into tByUid[tUid]["size"]
      repeat for each item tKey in "from,to,cc,subject,date,messageId"
         put tParsed[tKey] into tByUid[tUid][tKey]
      end repeat
   end repeat
   put 0 into tN
   replace "," with return in pUids
   repeat for each line tLine in pUids
      put word 1 of tLine into tUid
      if tByUid[tUid] is an array then
         add 1 to tN
         put tByUid[tUid] into tOut[tN]
         delete variable tByUid[tUid]
      end if
   end repeat
   -- A range ("1:*") names UIDs not in the list: add them in UID order.
   put the keys of tByUid into tText
   sort lines of tText numeric
   repeat for each line tUid in tText
      add 1 to tN
      put tByUid[tUid] into tOut[tN]
   end repeat
   return tOut for value
end mailImapList

/**
Summary: Downloads one whole message.

pConnection: The id from <mailImapOpen>.

pUid: The message's UID.

Returns: In it, the message as it is stored (binary); pass it to
<mailParse> to read it, or save it as an .eml file.

Example:
mailImapFetch tImap, tUid
put mailParse(it) into tMail
put tMail["subject"] into field "Subject"

Description:
It does not mark the message as read; use <mailImapSetFlags> for that.
*/
command mailImapFetch pConnection, pUid
   local tUntagged, tStatus, tText
   if pUid is not an integer then return "mailxt: not a UID:" && pUid for error
   __mailImapCmd pConnection, "UID FETCH" && pUid && "(UID BODY.PEEK[])", , tUntagged, tStatus
   if the result is not empty then return the result for error
   repeat with i = 1 to the number of elements of tUntagged
      put tUntagged[i]["text"] into tText
      if word 3 of tText is "FETCH" and matchText(tText, "UID " & pUid & "[^0-9]") then
         return tUntagged[i]["literals"][1] for value
      end if
   end repeat
   return "mailxt: no message with UID" && pUid && "in this folder" for error
end mailImapFetch

/**
Summary: Sets or clears flags on messages.

pConnection: The id from <mailImapOpen>.

pUids: The messages' UIDs.

pFlags: Flags such as \Seen, \Flagged or \Answered, separated by spaces.

pAdd: true to set the flags, false to clear them.

Example:
mailImapSetFlags tImap, tUid, "\Seen", true
*/
command mailImapSetFlags pConnection, pUids, pFlags, pAdd
   local tSet, tUntagged, tStatus, tSign
   put __mailUidSet(pUids) into tSet
   if tSet is empty then return "mailxt: not a list of UIDs:" && char 1 to 60 of pUids for error
   if not matchText(pFlags, "^\\?[A-Za-z$]+( \\?[A-Za-z$]+)*$") then
      return "mailxt: not a list of flags:" && pFlags for error
   end if
   if pAdd is false then
      put "-" into tSign
   else
      put "+" into tSign
   end if
   __mailImapCmd pConnection, "UID STORE" && tSet && tSign & "FLAGS.SILENT (" & pFlags & ")", , tUntagged, tStatus
   if the result is not empty then return the result for error
   return empty
end mailImapSetFlags

/**
Summary: Moves messages to another folder.

pConnection: The id from <mailImapOpen>.

pUids: The messages' UIDs.

pFolder: The folder to move them to, such as "Archive".

Description:
It uses the server's MOVE when it has one, and otherwise copies the
messages, marks them deleted and removes only those (UID EXPUNGE). A
server that has neither is refused rather than risk removing other
messages that were marked deleted.
*/
command mailImapMove pConnection, pUids, pFolder
   local tSet, tUntagged, tStatus, tTarget
   put __mailUidSet(pUids) into tSet
   if tSet is empty then return "mailxt: not a list of UIDs:" && char 1 to 60 of pUids for error
   if pFolder is empty or pFolder contains return or pFolder contains numToChar(10) then
      return "mailxt: not a folder name:" && pFolder for error
   end if
   put __mailImapQuote(mailImapEncodeFolder(pFolder)) into tTarget
   if __mailImapHas(pConnection, "MOVE") then
      __mailImapCmd pConnection, "UID MOVE" && tSet && tTarget, , tUntagged, tStatus
      if the result is not empty then return the result for error
      return empty
   end if
   if not __mailImapHas(pConnection, "UIDPLUS") then
      return "mailxt: this server can neither move messages nor remove only the moved ones; nothing was moved" for error
   end if
   __mailImapCmd pConnection, "UID COPY" && tSet && tTarget, , tUntagged, tStatus
   if the result is not empty then return the result for error
   __mailImapCmd pConnection, "UID STORE" && tSet && "+FLAGS.SILENT (\Deleted)", , tUntagged, tStatus
   if the result is not empty then return the result for error
   __mailImapCmd pConnection, "UID EXPUNGE" && tSet, , tUntagged, tStatus
   if the result is not empty then return the result for error
   return empty
end mailImapMove

/**
Summary: Sends any IMAP command and returns the server's answer.

pConnection: The id from <mailImapOpen>.

pCommand: The command without its tag, such as STATUS INBOX (UNSEEN).

Returns: In it, the server's untagged answer lines. Literal data in the
answer is put in place of its {n} marker.

Example:
mailImapCommand tImap, "STATUS INBOX (MESSAGES UNSEEN)"
put it into field "Status"

Description:
For anything the other commands do not cover. The command cannot hold a
line break, and passwords should not be sent this way: they would reach
the log.
*/
command mailImapCommand pConnection, pCommand
   local tUntagged, tStatus, tOut, tText, tLit, tStart, tEnd
   if pCommand contains return or pCommand contains numToChar(10) or pCommand contains numToChar(13) then
      return "mailxt: a command cannot hold a line break" for error
   end if
   __mailImapCmd pConnection, pCommand, , tUntagged, tStatus
   if the result is not empty then return the result for error
   put empty into tOut
   repeat with i = 1 to the number of elements of tUntagged
      put tUntagged[i]["text"] into tText
      repeat with j = 1 to the number of elements of tUntagged[i]["literals"]
         put __mailByteText(tUntagged[i]["literals"][j]) into tLit
         get matchChunk(tText, "(\{[0-9]+\+?\})", tStart, tEnd)
         if it then put tLit into char tStart to tEnd of tText
      end repeat
      put tText & return after tOut
   end repeat
   delete the last char of tOut
   return tOut for value
end mailImapCommand

--------------------------------------------------------------------------
-- Reading a message
--------------------------------------------------------------------------

-- Header block (byte text) -> array: lower-case name -> value (unfolded,
-- raw). A repeated header keeps its first value; Received and the like are
-- in "headers" whole.
private function __mailHeaders pBlock
   local tOut, tName, tValue
   replace crlf with numToChar(10) in pBlock
   put replaceText(pBlock, "\n[ \t]+", space) into pBlock
   repeat for each line tLine in pBlock
      if not matchText(tLine, "^([!-9;-~]+):[ \t]*(.*)$", tName, tValue) then next repeat
      put toLower(tName) into tName
      if tOut[tName] is empty then put word 1 to -1 of tValue into tOut[tName]
   end repeat
   return tOut
end __mailHeaders

-- Splits byte text into its header block and body.
private command __mailSplitHead pText, @rHead, @rBody
   local tCr, tLf
   -- The first empty line ends the headers, whichever line ending it uses.
   if char 1 to 2 of pText is crlf then
      put empty into rHead
      put char 3 to -1 of pText into rBody
      exit __mailSplitHead
   end if
   if char 1 of pText is numToChar(10) then
      put empty into rHead
      put char 2 to -1 of pText into rBody
      exit __mailSplitHead
   end if
   put offset(crlf & crlf, pText) into tCr
   put offset(numToChar(10) & numToChar(10), pText) into tLf
   if tCr is 0 and tLf is 0 then
      put pText into rHead
      put empty into rBody
   else if tLf is 0 or (tCr > 0 and tCr < tLf) then
      put char 1 to (tCr - 1) of pText into rHead
      put char (tCr + 4) to -1 of pText into rBody
   else
      put char 1 to (tLf - 1) of pText into rHead
      put char (tLf + 2) to -1 of pText into rBody
   end if
end __mailSplitHead

-- A Content-Type or Content-Disposition value -> array: ["value"] and its
-- parameters by lower-case name, quotes removed, RFC 2231 decoded.
private function __mailParams pText
   local tOut, tName, tValue, tRest, tCs, tPieces
   set the itemDelimiter to ";"
   put toLower(word 1 to -1 of item 1 of (pText & ";")) into tOut["value"]
   put item 2 to -1 of pText into tRest
   repeat
      if not matchText(tRest, "^[\s;]*([^=\s;]+)\s*=\s*(" & quote & "(?:[^" & quote & "\\]|\\.)*" & quote & "|[^;]*)(.*)$", tName, tValue, tRest) then
         exit repeat
      end if
      put toLower(tName) into tName
      put word 1 to -1 of tValue into tValue
      if char 1 of tValue is quote then
         put char 2 to -2 of tValue into tValue
         replace "\" & quote with quote in tValue
         replace "\\" with "\" in tValue
      end if
      -- RFC 2231 continuations (name*0*, name*1*) are joined in order.
      if matchText(tName, "^([^*]+)\*([0-9]+)\*?$", tName, tCs) then
         put tValue into tPieces[tName][tCs]
         next repeat
      end if
      if char -1 of tName is "*" then
         delete char -1 of tName
         put __mailDecode2231(tValue) into tOut[tName]
         put true into tOut[tName & "*"]
      else if tOut[tName & "*"] is not true then
         put tValue into tOut[tName]
      end if
   end repeat
   repeat for each key tName in tPieces
      put empty into tValue
      repeat with tN = 0 to 99
         if tPieces[tName][tN] is empty then exit repeat
         put tPieces[tName][tN] after tValue
      end repeat
      if matchText(tValue, "^[A-Za-z0-9_.:-]*'[^']*'") then
         put __mailDecode2231(tValue) into tOut[tName]
         put true into tOut[tName & "*"]
      else
         put tValue into tOut[tName]
      end if
   end repeat
   return tOut
end __mailParams

-- charset'lang'percent-encoded -> text
private function __mailDecode2231 pText
   local tCs, tLang, tData, tBytes, tPos
   if not matchText(pText, "^([^']*)'([^']*)'(.*)$", tCs, tLang, tData) then return pText
   put empty into tBytes
   put 1 into tPos
   repeat while tPos <= the length of tData
      if char tPos of tData is "%" and matchText(char (tPos + 1) to (tPos + 2) of tData, "^[0-9A-Fa-f]{2}$") then
         put numToCodepoint(baseConvert(char (tPos + 1) to (tPos + 2) of tData, 16, 10)) after tBytes
         add 3 to tPos
      else
         put char tPos of tData after tBytes
         add 1 to tPos
      end if
   end repeat
   if tCs is empty then put "us-ascii" into tCs
   return __mailDecodeCharset(__mailLatin1Bytes(tBytes), tCs)
end __mailDecode2231

-- A part's body (byte text) decoded from its transfer encoding -> bytes.
private function __mailDecodeBody pBody, pEncoding
   switch toLower(pEncoding)
      case "base64"
         return base64Decode(pBody)
      case "quoted-printable"
         return mailDecodeQP(pBody)
      default
         return __mailLatin1Bytes(pBody)
   end switch
end __mailDecodeBody

-- Walks one part; fills xOut's text, html and attachments.
private command __mailWalk pHead, pBody, @xOut, pDepth, pDefaultType
   local tH, tType, tDisp, tBoundary, tInPart, tPart, tDelimLen, tAfter, tPartHead, tPartBody, tBytes, tName, tN, tDelim
   if pDepth > 20 then exit __mailWalk
   put __mailHeaders(pHead) into tH
   if tH["content-type"] is empty then
      put __mailParams(pDefaultType) into tType
   else
      put __mailParams(tH["content-type"]) into tType
   end if
   put __mailParams(tH["content-disposition"]) into tDisp
   if word 1 of tType["value"] begins with "multipart/" and tType["boundary"] is not empty then
      put "--" & tType["boundary"] into tDelim
      -- The parts are what lies between delimiter lines. Lines are split
      -- on LF and keep their CR: a part's bytes are its own, and a 7bit,
      -- 8bit or binary attachment (a forwarded message/rfc822 with CRLF
      -- lines) must come out as it went in.
      put empty into tPart
      put false into tInPart
      put the length of tDelim into tDelimLen
      repeat for each line tLine in pBody
         put char (tDelimLen + 1) to -1 of tLine into tAfter
         if char -1 of tAfter is numToChar(13) then delete char -1 of tAfter
         put word 1 to -1 of tAfter into tAfter
         if char 1 to tDelimLen of tLine is tDelim and (tAfter is empty or tAfter is "--") then
            if tInPart then
               -- The line break before a delimiter belongs to it.
               delete the last char of tPart
               if char -1 of tPart is numToChar(13) then delete char -1 of tPart
               __mailSplitHead tPart, tPartHead, tPartBody
               if word 1 of tType["value"] is "multipart/digest" then
                  __mailWalk tPartHead, tPartBody, xOut, pDepth + 1, "message/rfc822"
               else
                  __mailWalk tPartHead, tPartBody, xOut, pDepth + 1, "text/plain"
               end if
            end if
            if tAfter is "--" then exit repeat
            put true into tInPart
            put empty into tPart
            next repeat
         end if
         if tInPart then put tLine & numToChar(10) after tPart
      end repeat
      exit __mailWalk
   end if
   put __mailDecodeBody(pBody, word 1 of tH["content-transfer-encoding"]) into tBytes
   -- An RFC 2231 value is already text; any other may be encoded words.
   if tDisp["filename"] is not empty then
      put tDisp["filename"] into tName
      get tDisp["filename*"]
   else
      put tType["name"] into tName
      get tType["name*"]
   end if
   if it is not true then put mailDecodeHeader(tName) into tName
   if tDisp["value"] is not "attachment" and tName is empty then
      if tType["value"] is "text/plain" and xOut["text"] is empty then
         put __mailDecodeCharset(tBytes, tType["charset"]) into xOut["text"]
         replace crlf with return in xOut["text"]
         exit __mailWalk
      end if
      if tType["value"] is "text/html" and xOut["html"] is empty then
         put __mailDecodeCharset(tBytes, tType["charset"]) into xOut["html"]
         replace crlf with return in xOut["html"]
         exit __mailWalk
      end if
   end if
   put the number of elements of xOut["attachments"] + 1 into tN
   if tName is empty then
      if tType["value"] is "message/rfc822" then
         put "message.eml" into tName
      else
         put "part" & tN into tName
      end if
   end if
   put tName into xOut["attachments"][tN]["name"]
   put tType["value"] into xOut["attachments"][tN]["type"]
   put tBytes into xOut["attachments"][tN]["data"]
   put the number of bytes of tBytes into xOut["attachments"][tN]["size"]
   put tDisp["value"] into xOut["attachments"][tN]["disposition"]
   get tH["content-id"]
   if char 1 of it is "<" and char -1 of it is ">" then get char 2 to -2 of it
   put it into xOut["attachments"][tN]["cid"]
end __mailWalk

/**
Summary: Takes a received message apart.

pRaw: The message as it arrived: from <mailImapFetch>, or an .eml file
read with URL "binfile:...".

Returns: An array:
- "from", "to", "cc", "replyTo", "subject", "date", "messageId": decoded
  text ("to" and "cc" as they were written; use <mailParseAddresses> to
  split them)
- "text": the plain-text body, "html": the HTML body
- "attachments": numbered from 1, each with "name", "type", "data"
  (binary), "size", "disposition" and "cid" (for pictures the HTML shows)
- "headers": the header block as it arrived

Example:
put mailParse(URL ("binfile:" & tPath)) into tMail
put tMail["subject"] into field "Subject"
put tMail["text"] into field "Body"
put tMail["attachments"][1]["name"] into field "Attachment"
put tMail["attachments"][1]["data"] into URL ("binfile:" & tFolder & "/attachment-1")

Description:
Text is decoded from its character set (UTF-8, ISO-8859-1, Windows-1252
and others) and its transfer encoding. Lines end with return.
Attachment names come from the sender: clean one before you use it as
a file name, and never as a path.
*/
function mailParse pRaw
   local tText, tHead, tBody, tH, tOut
   if pRaw is strictly a binary string then
      put __mailByteText(pRaw) into tText
   else
      put __mailByteText(textEncode(pRaw, "UTF-8")) into tText
   end if
   __mailSplitHead tText, tHead, tBody
   put __mailHeaders(tHead) into tH
   put mailDecodeHeader(tH["from"]) into tOut["from"]
   put mailDecodeHeader(tH["to"]) into tOut["to"]
   put mailDecodeHeader(tH["cc"]) into tOut["cc"]
   put mailDecodeHeader(tH["reply-to"]) into tOut["replyTo"]
   put mailDecodeHeader(tH["subject"]) into tOut["subject"]
   put tH["date"] into tOut["date"]
   get tH["message-id"]
   if char 1 of it is "<" and char -1 of it is ">" then get char 2 to -2 of it
   put it into tOut["messageId"]
   put __mailRawHeaderText(tHead) into tOut["headers"]
   replace crlf with return in tOut["headers"]
   put empty into tOut["text"]
   put empty into tOut["html"]
   __mailWalk tHead, tBody, tOut, 0, "text/plain"
   return tOut
end mailParse

--------------------------------------------------------------------------
-- Providers and accounts
--------------------------------------------------------------------------

/**
Summary: Returns the settings of a well-known mail provider.

pName: gmail, microsoft (also outlook, office365 or microsoft365),
icloud, yahoo or fastmail.

Returns: An array with "smtpHost", "smtpPort", "smtpSecurity",
"imapHost", "imapPort", "imapSecurity" and, for providers that sign in
with OAuth2, "authURL", "tokenURL" and "scope". Empty for a name it does
not know.

Example:
put mailProvider("gmail") into tGmail
put tGmail["smtpHost"] into field "Server"
*/
function mailProvider pName
   local tP
   switch toLower(pName)
      case "gmail"
      case "google"
      case "googlemail"
         put "smtp.gmail.com" into tP["smtpHost"]
         put 465 into tP["smtpPort"]
         put "tls" into tP["smtpSecurity"]
         put "imap.gmail.com" into tP["imapHost"]
         put 993 into tP["imapPort"]
         put "tls" into tP["imapSecurity"]
         put "https://accounts.google.com/o/oauth2/v2/auth" into tP["authURL"]
         put "https://oauth2.googleapis.com/token" into tP["tokenURL"]
         put "https://mail.google.com/" into tP["scope"]
         put "127.0.0.1" into tP["redirectHost"]
         put "access_type=offline&prompt=consent" into tP["authExtra"]
         break
      case "microsoft"
      case "microsoft365"
      case "office365"
      case "outlook"
      case "hotmail"
         put "smtp.office365.com" into tP["smtpHost"]
         put 587 into tP["smtpPort"]
         put "starttls" into tP["smtpSecurity"]
         put "outlook.office365.com" into tP["imapHost"]
         put 993 into tP["imapPort"]
         put "tls" into tP["imapSecurity"]
         put "https://login.microsoftonline.com/common/oauth2/v2.0/authorize" into tP["authURL"]
         put "https://login.microsoftonline.com/common/oauth2/v2.0/token" into tP["tokenURL"]
         put "https://outlook.office.com/SMTP.Send https://outlook.office.com/IMAP.AccessAsUser.All offline_access" into tP["scope"]
         -- Microsoft registers desktop apps' redirect as http://localhost.
         put "localhost" into tP["redirectHost"]
         put empty into tP["authExtra"]
         break
      case "icloud"
         put "smtp.mail.me.com" into tP["smtpHost"]
         put 587 into tP["smtpPort"]
         put "starttls" into tP["smtpSecurity"]
         put "imap.mail.me.com" into tP["imapHost"]
         put 993 into tP["imapPort"]
         put "tls" into tP["imapSecurity"]
         break
      case "yahoo"
         put "smtp.mail.yahoo.com" into tP["smtpHost"]
         put 465 into tP["smtpPort"]
         put "tls" into tP["smtpSecurity"]
         put "imap.mail.yahoo.com" into tP["imapHost"]
         put 993 into tP["imapPort"]
         put "tls" into tP["imapSecurity"]
         break
      case "fastmail"
         put "smtp.fastmail.com" into tP["smtpHost"]
         put 465 into tP["smtpPort"]
         put "tls" into tP["smtpSecurity"]
         put "imap.fastmail.com" into tP["imapHost"]
         put 993 into tP["imapPort"]
         put "tls" into tP["imapSecurity"]
         break
      default
         return empty
   end switch
   return tP
end mailProvider

/**
Summary: Makes an account array for a well-known provider.

pProvider: A name <mailProvider> knows, such as gmail or microsoft.

pService: smtp (to send) or imap (to read).

pUser: The mailbox's address.

pPassword: Optional. The password, or an app password.

pToken: Optional. An OAuth2 access token, from <mailOAuthSignIn> or
<mailOAuthRefresh>. It is used in place of the password.

Returns: An array for <mailSend>, <mailSmtpOpen> or <mailImapOpen>.

Example:
put mailAccount("microsoft", "smtp", "sales@contoso.com", , tTokens["access_token"]) into tAccount
*/
function mailAccount pProvider, pService, pUser, pPassword, pToken
   local tP, tA, tS
   put mailProvider(pProvider) into tP
   if tP is not an array then return empty
   put toLower(pService) into tS
   if tS is not among the items of "smtp,imap" then put "smtp" into tS
   put tP[tS & "Host"] into tA["host"]
   put tP[tS & "Port"] into tA["port"]
   put tP[tS & "Security"] into tA["security"]
   put pUser into tA["user"]
   put pPassword into tA["password"]
   put pToken into tA["token"]
   return tA
end mailAccount

--------------------------------------------------------------------------
-- HTTPS for the token endpoints, and a little JSON
--------------------------------------------------------------------------

private function __mailB64Url pBytes
   local tOut
   put __mailB64(pBytes) into tOut
   replace "+" with "-" in tOut
   replace "/" with "_" in tOut
   replace "=" with empty in tOut
   return tOut
end __mailB64Url

private function __mailUrlEncode pText
   return urlEncode(__mailUtf8(pText))
end __mailUrlEncode

-- POST a form; rStatus is the HTTP status, rBody the answer's bytes.
private command __mailHttpPost pURL, pForm, @rStatus, @rBody
   local tTry, tErr
   repeat with tTry = 1 to 3
      put false into sMailHeld
      __mailHttpPostOnce pURL, pForm, rStatus, rBody
      put the result into tErr
      if tErr is empty or not sMailHeld then exit repeat
   end repeat
   return tErr
end __mailHttpPost

private command __mailHttpPostOnce pURL, pForm, @rStatus, @rBody
   local tScheme, tHost, tPort, tPath, tAcct, tId, tLine, tHead, tLength, tChunked, tSize, tData
   if not matchText(pURL, "^(https?)://([A-Za-z0-9.\-]+)(?::([0-9]+))?(/[^\s]*)?$", tScheme, tHost, tPort, tPath) then
      return "mailxt: not a web address:" && pURL
   end if
   if tPath is empty then put "/" into tPath
   put tHost into tAcct["host"]
   if tScheme is "https" then
      put "tls" into tAcct["security"]
      if tPort is empty then
         put 443 into tPort
      end if
   else
      put "none" into tAcct["security"]
      if tPort is empty then put 80 into tPort
   end if
   put tPort into tAcct["port"]
   put true into tAcct["verify"]
   put kMailTimeoutMs into tAcct["timeout"]
   __mailOpen tAcct, "http", tId
   if the result is not empty then return the result
   put textEncode(pForm, "UTF-8") into pForm
   __mailWrite tId, "POST" && tPath && "HTTP/1.1" & crlf & \
         "Host:" && tHost & crlf & \
         "Content-Type: application/x-www-form-urlencoded" & crlf & \
         "Accept: application/json" & crlf & \
         "User-Agent: mailxt/" & kMailVersion & crlf & \
         "Content-Length:" && the number of bytes of pForm & crlf & \
         "Connection: close" & crlf & crlf & pForm, \
         "POST" && tPath && "(" & the number of bytes of pForm && "bytes, not logged)"
   if the result is not empty then return the result
   __mailReadLine tId, "waiting for" && tHost, tLine
   if the result is not empty then return the result
   put __mailByteText(tLine) into tLine
   __mailLog "<", tLine
   if not matchText(tLine, "^HTTP/1\.[01] ([0-9]{3})", rStatus) then
      __mailDrop tId
      return "mailxt: not an HTTP answer from" && tHost
   end if
   put empty into tLength
   put false into tChunked
   repeat
      __mailReadLine tId, "reading the answer from" && tHost, tHead
      if the result is not empty then return the result
      put __mailByteText(tHead) into tHead
      if tHead is empty then exit repeat
      if matchText(tHead, "(?i)^content-length:\s*([0-9]+)", tSize) then put tSize into tLength
      if matchText(tHead, "(?i)^transfer-encoding:.*chunked") then put true into tChunked
   end repeat
   put empty into rBody
   if tChunked then
      repeat
         __mailReadLine tId, "reading the answer from" && tHost, tLine
         if the result is not empty then return the result
         put word 1 of __mailByteText(tLine) into tSize
         set the itemDelimiter to ";"
         put item 1 of tSize into tSize
         if not matchText(tSize, "^[0-9A-Fa-f]+$") then
            __mailDrop tId
            return "mailxt: a broken answer from" && tHost
         end if
         put baseConvert(tSize, 16, 10) into tSize
         if tSize is 0 then exit repeat
         __mailReadBytes tId, tSize, "reading the answer from" && tHost, tData
         if the result is not empty then return the result
         put tData after rBody
         __mailReadLine tId, "reading the answer from" && tHost, tLine
         if the result is not empty then return the result
      end repeat
   else if tLength is not empty then
      __mailReadBytes tId, tLength, "reading the answer from" && tHost, rBody
      if the result is not empty then
         return the result
      end if
   else
      __mailReadAll tId, "reading the answer from" && tHost, rBody
      if the result is not empty then return the result
   end if
   __mailDrop tId
   return empty
end __mailHttpPostOnce

-- The top level of a JSON object -> array. Strings, numbers, true, false
-- and null are kept (as text); nested objects and arrays are skipped.
-- Enough for an OAuth2 token answer, which is all it reads.
private function __mailJsonTop pText
   local tOut, tPos, tLen, tKey, tValue, tDepth, tChar, tInStr
   if pText is strictly a binary string then
      try
         put textDecode(pText, "UTF-8") into pText
      catch tErr
         put __mailByteText(pText) into pText
      end try
   end if
   put the length of pText into tLen
   put offset("{", pText) into tPos
   if tPos is 0 then return empty
   add 1 to tPos
   repeat
      -- the key
      repeat while tPos <= tLen and char tPos of pText is not quote and char tPos of pText is not "}"
         add 1 to tPos
      end repeat
      if tPos > tLen or char tPos of pText is "}" then exit repeat
      put __mailJsonString(pText, tPos) into tKey
      repeat while tPos <= tLen and char tPos of pText is not ":"
         add 1 to tPos
      end repeat
      add 1 to tPos
      repeat while tPos <= tLen and char tPos of pText is among the items of " ," & tab & "," & return & "," & numToChar(13)
         add 1 to tPos
      end repeat
      put char tPos of pText into tChar
      if tChar is quote then
         put __mailJsonString(pText, tPos) into tValue
         put tValue into tOut[tKey]
      else if tChar is "{" or tChar is "[" then
         -- skip the nested value, strings and all
         put 0 into tDepth
         put false into tInStr
         repeat while tPos <= tLen
            put char tPos of pText into tChar
            if tInStr then
               if tChar is "\" then
                  add 1 to tPos
               else if tChar is quote then
                  put false into tInStr
               end if
            else if tChar is quote then
               put true into tInStr
            else if tChar is "{" or tChar is "[" then
               add 1 to tDepth
            else if tChar is "}" or tChar is "]" then
               subtract 1 from tDepth
               if tDepth is 0 then
                  add 1 to tPos
                  exit repeat
               end if
            end if
            add 1 to tPos
         end repeat
      else
         put empty into tValue
         repeat while tPos <= tLen and char tPos of pText is not "," and char tPos of pText is not "}"
            put char tPos of pText after tValue
            add 1 to tPos
         end repeat
         put word 1 to -1 of tValue into tOut[tKey]
      end if
   end repeat
   return tOut
end __mailJsonTop

-- The JSON string starting at xPos (its opening quote); xPos ends after
-- the closing quote.
private function __mailJsonString pText, @xPos
   local tOut, tChar, tHex, tLen
   put empty into tOut
   put the length of pText into tLen
   add 1 to xPos
   repeat while xPos <= tLen
      put char xPos of pText into tChar
      if tChar is quote then
         add 1 to xPos
         exit repeat
      end if
      if tChar is "\" then
         add 1 to xPos
         put char xPos of pText into tChar
         switch tChar
            case "n"
               put numToChar(10) after tOut
               break
            case "t"
               put tab after tOut
               break
            case "r"
               put numToChar(13) after tOut
               break
            case "b"
               put numToChar(8) after tOut
               break
            case "f"
               put numToChar(12) after tOut
               break
            case "u"
               put char (xPos + 1) to (xPos + 4) of pText into tHex
               if matchText(tHex, "^[0-9A-Fa-f]{4}$") then
                  put numToCodepoint(baseConvert(tHex, 16, 10)) after tOut
                  add 4 to xPos
               end if
               break
            default
               put tChar after tOut
         end switch
      else
         put tChar after tOut
      end if
      add 1 to xPos
   end repeat
   return tOut
end __mailJsonString

--------------------------------------------------------------------------
-- OAuth2 sign-in (authorization code with PKCE, loopback redirect)
--------------------------------------------------------------------------

-- The provider's endpoints with any the caller gave in pOptions on top.
private function __mailOAuthSettings pProvider, pOptions
   local tP
   put mailProvider(pProvider) into tP
   repeat for each item tKey in "authURL,tokenURL,scope,redirectHost,authExtra"
      if pOptions[tKey] is not empty then put pOptions[tKey] into tP[tKey]
   end repeat
   if pOptions["tenant"] is not empty and tP["authURL"] contains "/common/" then
      replace "/common/" with "/" & pOptions["tenant"] & "/" in tP["authURL"]
      replace "/common/" with "/" & pOptions["tenant"] & "/" in tP["tokenURL"]
   end if
   if tP["redirectHost"] is empty then put "127.0.0.1" into tP["redirectHost"]
   return tP
end __mailOAuthSettings

/**
Summary: Builds the address of a provider's OAuth2 sign-in page.

pProvider: gmail or microsoft, or empty with "authURL" in pOptions.

pClientID: Your app's client id from the provider's developer console.

pRedirect: The address the sign-in page sends the browser back to.

pState: A random value that comes back with the answer.

pChallenge: The PKCE code challenge (S256).

pOptions: Optional. "scope", "authURL", "loginHint" (the address to
sign in as) and "tenant" (Microsoft) override the provider's values.

Returns: The address to open in a browser.

Description:
<mailOAuthSignIn> builds and opens this for you; this function is for
an app that shows the page some other way.
*/
function mailOAuthURL pProvider, pClientID, pRedirect, pState, pChallenge, pOptions
   local tP, tURL
   put __mailOAuthSettings(pProvider, pOptions) into tP
   put tP["authURL"] & "?response_type=code" & \
         "&client_id=" & __mailUrlEncode(pClientID) & \
         "&redirect_uri=" & __mailUrlEncode(pRedirect) & \
         "&scope=" & __mailUrlEncode(tP["scope"]) & \
         "&state=" & __mailUrlEncode(pState) & \
         "&code_challenge=" & __mailUrlEncode(pChallenge) & \
         "&code_challenge_method=S256" into tURL
   if pOptions["loginHint"] is not empty then
      put "&login_hint=" & __mailUrlEncode(pOptions["loginHint"]) after tURL
   end if
   if tP["authExtra"] is not empty then put "&" & tP["authExtra"] after tURL
   return tURL
end mailOAuthURL

-- The token endpoint's answer -> the token array, or an error.
private command __mailTokenCall pURL, pForm, pOldRefresh
   local tStatus, tBody, tJson
   __mailHttpPost pURL, pForm, tStatus, tBody
   if the result is not empty then return the result for error
   put __mailJsonTop(tBody) into tJson
   if tStatus is not 200 or tJson["access_token"] is empty then
      if tJson["error"] is not empty then
         return "mailxt: sign-in refused:" && tJson["error"] && tJson["error_description"] for error
      end if
      return "mailxt: sign-in refused: HTTP" && tStatus for error
   end if
   if tJson["refresh_token"] is empty then put pOldRefresh into tJson["refresh_token"]
   if tJson["expires_in"] is an integer then
      put the seconds + tJson["expires_in"] into tJson["expires_at"]
   end if
   return tJson for value
end __mailTokenCall

/**
Summary: Signs in to Gmail or Microsoft 365 in the browser, with OAuth2.

pProvider: gmail or microsoft (or empty, with "authURL", "tokenURL" and
"scope" in pOptions, for another OAuth2 mail provider).

pClientID: Your app's client id. Register the app as a desktop app in the
Google Cloud console or the Microsoft Entra admin center.

pClientSecret: Your app's client secret, if the provider gave you one
(Google does for desktop apps; Microsoft public apps have none).

pOptions: Optional array:
- "loginHint": the address to sign in as
- "port": the loopback port for the redirect (random when empty)
- "tenant": a Microsoft tenant in place of "common"
- "timeout": how long to wait for the person, in milliseconds (5 minutes)
- "openWith" and "target": a handler and object to open the page, in
  place of the system browser (it gets the address as its parameter)

Returns: In it, an array of tokens: "access_token" (for an account's
"token"), "refresh_token" (keep it safe: <mailOAuthRefresh> turns it into
a new access token without asking the person again), "expires_in" and
"expires_at" (the seconds when the access token runs out).

Example:
mailOAuthSignIn "gmail", kClientID, kClientSecret
if the result is not empty then exit mouseUp
put it into tTokens
put mailAccount("gmail", "smtp", "me@gmail.com", , tTokens["access_token"]) into tAccount

Description:
It opens the provider's sign-in page in the system browser (Google
refuses sign-in inside an app's own web view) and waits for the page to
send the browser back to a one-time listener on 127.0.0.1. The exchange
uses PKCE and a random state, so the code is useless to anything else
running there. The app keeps running while it waits;
<mailOAuthCancel> stops the wait.
*/
command mailOAuthSignIn pProvider, pClientID, pClientSecret, pOptions
   local tP, tVerifier, tChallenge, tState, tPort, tRedirect, tURL, tDeadline, tTimeout, tTry, tForm, tOldIface, tErr, tCode
   if the platform is "HTML5" then return "mailxt: a web page cannot listen for the sign-in" for error
   if sMailOAuth["port"] is not empty then return "mailxt: a sign-in is already waiting" for error
   put __mailOAuthSettings(pProvider, pOptions) into tP
   if tP["authURL"] is empty or tP["tokenURL"] is empty then
      return "mailxt: no OAuth2 settings for" && pProvider for error
   end if
   if pClientID is empty then return "mailxt: a client id is needed (from the provider's developer console)" for error
   put __mailB64Url(randomBytes(32)) into tVerifier
   put __mailB64Url(messageDigest(tVerifier, "SHA-256")) into tChallenge
   put __mailB64Url(randomBytes(18)) into tState
   -- The listener is on 127.0.0.1 only: nothing off this machine can
   -- reach it.
   put the defaultNetworkInterface into tOldIface
   set the defaultNetworkInterface to "127.0.0.1"
   put empty into tPort
   repeat with tTry = 1 to 20
      if pOptions["port"] is not empty then
         put pOptions["port"] into tPort
      else
         put 49152 + random(16000) into tPort
      end if
      accept connections on port tPort with message "mailOAuthConnection"
      if the result is empty then exit repeat
      put empty into tPort
      if pOptions["port"] is not empty then exit repeat
   end repeat
   set the defaultNetworkInterface to tOldIface
   if tPort is empty then return "mailxt: could not listen on 127.0.0.1 for the sign-in" for error
   put empty into sMailOAuth
   put tPort into sMailOAuth["port"]
   put tState into sMailOAuth["state"]
   put false into sMailOAuth["done"]
   put "http://" & tP["redirectHost"] & ":" & tPort & "/" into tRedirect
   put mailOAuthURL(pProvider, pClientID, tRedirect, tState, tChallenge, pOptions) into tURL
   __mailLog "--", "sign-in page opened; waiting on port" && tPort
   if pOptions["openWith"] is not empty then
      if pOptions["target"] is empty then
         dispatch pOptions["openWith"] to this card of the topStack with tURL
      else
         dispatch pOptions["openWith"] to pOptions["target"] with tURL
      end if
   else
      launch url tURL
      if the result is not empty and the result is not "launched" then
         put the result into tErr
      end if
   end if
   put pOptions["timeout"] into tTimeout
   if tTimeout is not an integer then put kMailSignInMs into tTimeout
   put the milliseconds + tTimeout into tDeadline
   if tErr is empty then
      wait until sMailOAuth["done"] is true or the milliseconds > tDeadline with messages
   end if
   close socket tPort
   put sMailOAuth["code"] into tCode
   if tErr is empty then put sMailOAuth["error"] into tErr
   if tErr is empty and tCode is empty then put "the sign-in was not finished in time" into tErr
   put empty into sMailOAuth
   if tErr is not empty then return "mailxt: sign-in failed:" && tErr for error
   put "grant_type=authorization_code" & \
         "&code=" & __mailUrlEncode(tCode) & \
         "&redirect_uri=" & __mailUrlEncode(tRedirect) & \
         "&client_id=" & __mailUrlEncode(pClientID) & \
         "&code_verifier=" & __mailUrlEncode(tVerifier) into tForm
   if pClientSecret is not empty then
      put "&client_secret=" & __mailUrlEncode(pClientSecret) after tForm
   end if
   __mailTokenCall tP["tokenURL"], tForm, empty
   if the result is not empty then return the result for error
   return it for value
end mailOAuthSignIn

/**
Summary: Stops a sign-in that is waiting for the browser.

Example:
mailOAuthCancel -- in the Cancel button of a "Signing in..." window
*/
command mailOAuthCancel
   if sMailOAuth["port"] is empty then exit mailOAuthCancel
   put "cancelled" into sMailOAuth["error"]
   put true into sMailOAuth["done"]
end mailOAuthCancel

/**
Summary: Accepts the browser's connection after a sign-in.

pSocket: The browser's socket.

Description:
The engine sends this message to mailxt during <mailOAuthSignIn>. It is
not for you to call.
*/
on mailOAuthConnection pSocket
   read from socket pSocket until crlf & crlf with message "mailOAuthRequest"
end mailOAuthConnection

/**
Summary: Reads the browser's request after a sign-in.

pSocket: The browser's socket.

pData: What the browser sent.

Description:
The engine sends this message to mailxt during <mailOAuthSignIn>. It is
not for you to call.
*/
on mailOAuthRequest pSocket, pData
   local tPath, tQuery, tParams, tPair, tName, tValue, tPage, tStatus
   put word 2 of line 1 of __mailByteText(pData) into tPath
   put empty into tParams
   if "?" is in tPath then
      set the itemDelimiter to "?"
      put item 2 to -1 of tPath into tQuery
      set the itemDelimiter to "&"
      repeat for each item tPair in tQuery
         set the itemDelimiter to "="
         put urlDecode(item 1 of tPair) into tName
         put urlDecode(item 2 to -1 of tPair) into tValue
         put tValue into tParams[tName]
         set the itemDelimiter to "&"
      end repeat
   end if
   if sMailOAuth["state"] is not empty and tParams["state"] is sMailOAuth["state"] and not sMailOAuth["done"] then
      if tParams["code"] is not empty then
         put tParams["code"] into sMailOAuth["code"]
         put "You are signed in. You can close this tab and go back to the app." into tPage
      else
         put tParams["error"] && tParams["error_description"] into sMailOAuth["error"]
         if word 1 to -1 of sMailOAuth["error"] is empty then put "no code came back" into sMailOAuth["error"]
         put "The sign-in did not finish. You can close this tab and go back to the app." into tPage
      end if
      put true into sMailOAuth["done"]
      put "200 OK" into tStatus
   else
      -- Anything else (a favicon, a stale or forged state) is ignored.
      put "404 Not Found" into tStatus
      put "Not found." into tPage
   end if
   put "<!doctype html><meta charset=utf-8><title>mailxt</title>" & \
         "<p style=" & quote & "font:16px sans-serif;margin:3em" & quote & ">" & tPage & "</p>" into tPage
   write "HTTP/1.1" && tStatus & crlf & "Content-Type: text/html; charset=utf-8" & crlf & \
         "Content-Length:" && the number of bytes of tPage & crlf & "Connection: close" & crlf & crlf & tPage to socket pSocket
   close socket pSocket
end mailOAuthRequest

/**
Summary: Gets a new access token with a refresh token.

pProvider: gmail or microsoft (or empty, with "tokenURL" in pOptions).

pClientID: Your app's client id.

pClientSecret: Your app's client secret, if it has one.

pRefreshToken: The "refresh_token" from <mailOAuthSignIn>.

pOptions: Optional. "tokenURL", "tenant" and "scope" as for
<mailOAuthSignIn>.

Returns: In it, a token array as from <mailOAuthSignIn>. When the
provider sends no new refresh token, the old one is kept in it.

Example:
mailOAuthRefresh "microsoft", kClientID, empty, tTokens["refresh_token"]
if the result is empty then put it into tTokens

Description:
Access tokens last about an hour. Refresh before a batch of mail when
the seconds are close to the "expires_at" of the token array.
If the person withdrew the app's access, the result is an error and the
person must sign in again.
*/
command mailOAuthRefresh pProvider, pClientID, pClientSecret, pRefreshToken, pOptions
   local tP, tForm
   put __mailOAuthSettings(pProvider, pOptions) into tP
   if tP["tokenURL"] is empty then return "mailxt: no OAuth2 settings for" && pProvider for error
   if pRefreshToken is empty then return "mailxt: no refresh token; sign in again" for error
   put "grant_type=refresh_token" & \
         "&refresh_token=" & __mailUrlEncode(pRefreshToken) & \
         "&client_id=" & __mailUrlEncode(pClientID) into tForm
   if pClientSecret is not empty then
      put "&client_secret=" & __mailUrlEncode(pClientSecret) after tForm
   end if
   __mailTokenCall tP["tokenURL"], tForm, pRefreshToken
   if the result is not empty then return the result for error
   return it for value
end mailOAuthRefresh
