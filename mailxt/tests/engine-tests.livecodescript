script "mailxt-engine-tests"
-- engine-tests.livecodescript - mailxt's tests, run on a real engine.
--
-- tools/run-engine-tests.py starts the local servers (tools/mailservers.py),
-- then runs this file on OXT-Beyond's standalone engine with -ui:
--
--    standalone-community -ui tests/engine-tests.livecodescript
--
-- Each check writes one TAP-style line ("ok N - name" or "not ok N - name
-- # got ... want ...") to the file $MAILXT_OUT; the last line is
-- "SUMMARY passed failed". The runner holds that line to a floor, so a run
-- that stopped part way cannot pass. Ports and paths arrive in MAILXT_*
-- environment variables (an engine reads flags anywhere on its command line,
-- so nothing travels as an argument).
--
-- Nothing here reaches a real server: every host is 127.0.0.1 (or
-- "localhost", where a test needs a name the certificate does not carry),
-- and every recipient is in example.test, which the test SMTP server alone
-- accepts.

local sPassed, sFailed, sCount, sBrowserFile

on startup
   local tErr
   put 0 into sPassed
   put 0 into sFailed
   put 0 into sCount
   put $MAILXT_BROWSER into sBrowserFile
   if $MAILXT_EXPLICIT is "1" then set the explicitVariables to true
   -- The test servers' certificate is the only one trusted (the engine
   -- reads this when each TLS handshake starts).
   set the sslCertificates to $MAILXT_CA
   try
      start using stack $MAILXT_LIB
   catch tErr
      emit "not ok 0 - the library loads # " & line 1 of tErr
      emit "SUMMARY 0 1"
      quit 1
   end try
   try
      testPure
      testCompose
      testSmtp
      testImap
      testOAuth
      testLog
      testExample
   catch tErr
      add 1 to sFailed
      emit "not ok - the run threw: " & tErr
   end try
   emit "SUMMARY" && sPassed && sFailed
   quit 0
end startup

on emit pLine
   put pLine & return after url ("file:" & $MAILXT_OUT)
end emit

on check pCond, pName
   add 1 to sCount
   if pCond is true then
      add 1 to sPassed
      emit "ok" && sCount && "-" && pName
   else
      add 1 to sFailed
      emit "not ok" && sCount && "-" && pName
   end if
end check

on same pGot, pWant, pName
   add 1 to sCount
   if pGot is pWant then
      add 1 to sPassed
      emit "ok" && sCount && "-" && pName
   else
      add 1 to sFailed
      replace return with "\n" in pGot
      replace return with "\n" in pWant
      emit "not ok" && sCount && "-" && pName && "# got [" & char 1 to 300 of pGot & "] want [" & char 1 to 300 of pWant & "]"
   end if
end same

-- The result begins with pStart (an expected refusal).
on refused pResult, pStart, pName
   add 1 to sCount
   if pResult begins with pStart then
      add 1 to sPassed
      emit "ok" && sCount && "-" && pName
   else
      add 1 to sFailed
      emit "not ok" && sCount && "-" && pName && "# result [" & pResult & "] want it to begin [" & pStart & "]"
   end if
end refused

function utf8 pCodes
   local tOut
   repeat for each item tCode in pCodes
      put numToCodepoint(tCode) after tOut
   end repeat
   return tOut
end utf8

function smtpAccount pPort, pSecurity
   local tA
   put "127.0.0.1" into tA["host"]
   put pPort into tA["port"]
   put pSecurity into tA["security"]
   put "shop@example.test" into tA["user"]
   put "s3cret pass" into tA["password"]
   put 8000 into tA["timeout"]
   return tA
end smtpAccount

function baseMessage pSubject
   local tM
   put "Shop <shop@example.test>" into tM["from"]
   put "Ada Lovelace <ada@example.test>" into tM["to"]
   put pSubject into tM["subject"]
   put "Hello Ada," & return & "your invoice is attached." into tM["text"]
   return tM
end baseMessage

--------------------------------------------------------------------------

on testPure
   local tT, tAddr, tFolder, tP, tA, tEnc
   refused mailVersion(), "mailxt 0.", "mailVersion"

   -- quoted-printable round trips: UTF-8, a long line, trailing spaces
   put "Caf" & utf8("233") & " costs 5 " & utf8("8364") & return & "trailing   " & return & \
         "a=b" & return & the format("%0200d", 7) into tT
   put mailEncodeQP(tT) into tEnc
   check (tEnc contains "Caf=C3=A9" and tEnc contains "=E2=82=AC"), "mailEncodeQP encodes UTF-8 bytes"
   check (tEnc contains "trailing  =20"), "mailEncodeQP protects a trailing space"
   check (tEnc contains "a=3Db"), "mailEncodeQP encodes ="
   check (maxLineLength(tEnc) <= 76), "mailEncodeQP keeps lines to 76"
   same textDecode(mailDecodeQP(tEnc), "UTF-8"), replaceAll(tT, return, crlf), "mailDecodeQP inverts mailEncodeQP"

   -- headers
   same mailEncodeHeader("Invoice 1042"), "Invoice 1042", "ASCII header text is unchanged"
   put "Gr" & utf8("252,223") & "e " & utf8("8364") & " " & the format("%080d", 1) into tT
   put mailEncodeHeader(tT) into tEnc
   check (tEnc begins with "=?UTF-8?B?" and tEnc is not tT), "non-ASCII header text is encoded"
   check (maxWordLength(tEnc) <= 75), "every encoded word fits in 75 characters"
   same mailDecodeHeader(tEnc), tT, "mailDecodeHeader inverts mailEncodeHeader"
   same mailDecodeHeader("=?iso-8859-1?Q?caf=E9?= =?utf-8?B?4oKs?="), "caf" & utf8("233,8364"), \
         "adjacent encoded words join without their space"
   same mailDecodeHeader("=?windows-1252?Q?=93q=94?="), utf8("8220") & "q" & utf8("8221"), "Windows-1252 quotes decode"
   same mailDecodeHeader("plain =?utf-8?q?a_b?= tail"), "plain a b tail", "Q encoding: _ is a space"
   same mailEncodeHeader("line1" & return & "Bcc: everyone@example.test"), "line1 Bcc: everyone@example.test", \
         "a line break cannot start a new header"

   -- addresses
   put mailParseAddresses(quote & "Lovelace, Ada" & quote & " <ada@example.test>, bob@example.test;" & return & "Cy <cy@example.test>") into tAddr
   same the number of lines of tAddr, 3, "mailParseAddresses splits on , ; and lines, not inside quotes"
   same line 1 of tAddr, "Lovelace, Ada" & tab & "ada@example.test", "a quoted name keeps its comma"
   same line 2 of tAddr, tab & "bob@example.test", "a bare address has no name"
   same mailAddressOf("Cy <cy@example.test>"), "cy@example.test", "mailAddressOf"
   same mailTypeOfFile("Invoice-1042.PDF"), "application/pdf", "mailTypeOfFile is case-blind"
   same mailTypeOfFile("noext"), "application/octet-stream", "mailTypeOfFile without an extension"

   -- IMAP folder names (RFC 3501 5.1.3 examples)
   put "Entw" & utf8("252") & "rfe" into tFolder
   same mailImapEncodeFolder(tFolder), "Entw&APw-rfe", "mailImapEncodeFolder"
   same mailImapDecodeFolder("Entw&APw-rfe"), tFolder, "mailImapDecodeFolder"
   -- A surrogate pair and a Latin-1 letter in one run (Windows' UTF-16BE
   -- encoder lost both; the library swaps UTF-16LE itself).
   same mailImapEncodeFolder("a" & numToCodepoint(128512) & utf8("233")), "a&2D3eAADp-", "mailImapEncodeFolder: an emoji"
   same mailImapDecodeFolder("a&2D3eAADp-"), "a" & numToCodepoint(128512) & utf8("233"), "mailImapDecodeFolder: an emoji"
   same mailImapEncodeFolder("A&B"), "A&-B", "& is spelled &-"
   same mailImapDecodeFolder("~peter/mail/&U,BTFw-/&ZeVnLIqe-"), "~peter/mail/" & utf8("21488,21271") & "/" & utf8("26085,26412,35486"), \
         "mailImapDecodeFolder: the RFC's example"

   -- XOAUTH2: Google's documented example string
   same mailXOAuth2("someuser@example.com", "ya29.vF9dft4qmTc2Nvb3RlckBhdHRhdmlzdGEuY29tCg"), \
         "dXNlcj1zb21ldXNlckBleGFtcGxlLmNvbQFhdXRoPUJlYXJlciB5YTI5LnZGOWRmdDRxbVRjMk52YjNSbGNrQmhkSFJoZG1semRHRXVZMjl0Q2cBAQ==", \
         "mailXOAuth2 matches Google's example"

   -- providers
   put mailProvider("Gmail") into tP
   same tP["smtpHost"] & ":" & tP["smtpPort"] & ":" & tP["smtpSecurity"], "smtp.gmail.com:465:tls", "gmail SMTP"
   same tP["scope"], "https://mail.google.com/", "gmail scope"
   put mailProvider("office365") into tP
   same tP["smtpHost"] & ":" & tP["smtpPort"] & ":" & tP["smtpSecurity"], "smtp.office365.com:587:starttls", "Microsoft 365 SMTP"
   check (tP["scope"] contains "SMTP.Send" and tP["scope"] contains "offline_access"), "Microsoft scope"
   put mailAccount("microsoft", "imap", "a@example.test", , "tok") into tA
   same tA["host"] & ":" & tA["port"] & ":" & tA["token"], "outlook.office365.com:993:tok", "mailAccount"
   same mailProvider("nosuch"), empty, "an unknown provider is empty"
   check (mailOAuthURL("gmail", "id 1", "http://127.0.0.1:5000/", "st", "ch") contains "client_id=id+1&redirect_uri=http%3A%2F%2F127.0.0.1%3A5000%2F"), \
         "mailOAuthURL encodes its parameters"
end testPure

function maxLineLength pText
   local tMax
   put 0 into tMax
   replace crlf with return in pText
   repeat for each line tLine in pText
      put max(tMax, the length of tLine) into tMax
   end repeat
   return tMax
end maxLineLength

function maxWordLength pText
   local tMax
   put 0 into tMax
   repeat for each word tWord in pText
      put max(tMax, the length of tWord) into tMax
   end repeat
   return tMax
end maxWordLength

function repeatText pText, pCount
   local tOut
   repeat pCount times
      put pText after tOut
   end repeat
   return tOut
end repeatText

function replaceAll pText, pOld, pNew
   replace pOld with pNew in pText
   return pText
end replaceAll

--------------------------------------------------------------------------

on testCompose
   local tM, tRaw, tP, tPdf, tPic, tName, i
   put baseMessage("Invoice 1042") into tM
   put "Bcc Person <hidden@example.test>" into tM["bcc"]
   put "<p>Hello <b>Ada</b></p><img src=" & quote & "cid:logo1" & quote & ">" into tM["html"]
   put url ("binfile:" & $MAILXT_PDF) into tPdf
   mailAttachFile tM, $MAILXT_PDF
   same the result, empty, "mailAttachFile"
   put numToByte(137) & "PNG" & numToByte(0) & numToByte(255) into tPic
   mailAttachData tM, tPic, "logo.png", , "logo1"
   put "R" & utf8("233") & "sum" & utf8("233") & " " & utf8("8364") & ".txt" into tName
   mailAttachData tM, "text attachment " & utf8("8364"), tName
   put mailCompose(tM) into tRaw
   same the result, empty, "mailCompose builds a full message"
   check (__isAscii(tRaw)), "the composed message is 7-bit ASCII"
   check ("hidden@example.test" is not in tRaw), "Bcc is not written into the message"
   check (maxLineLength(tRaw) <= 78), "no composed line passes 78 characters"
   check (tRaw contains "multipart/mixed" and tRaw contains "multipart/related" and tRaw contains "multipart/alternative"), \
         "mixed > related > alternative"
   same mailRecipients(tM), "ada@example.test" & return & "hidden@example.test", "mailRecipients includes Bcc"

   put mailParse(tRaw) into tP
   same tP["subject"], "Invoice 1042", "parse: subject"
   same mailAddressOf(tP["from"]), "shop@example.test", "parse: from"
   same tP["text"], "Hello Ada," & return & "your invoice is attached." & return, "parse: text"
   check (tP["html"] contains "<b>Ada</b>"), "parse: html"
   same the number of elements of tP["attachments"], 3, "parse: three attachments"
   same tP["attachments"][1]["cid"], "logo1", "parse: the inline picture keeps its content id"
   same tP["attachments"][1]["data"], tPic, "parse: the inline picture's bytes"
   same tP["attachments"][2]["name"], "invoice.pdf", "parse: the file's name"
   check (tP["attachments"][2]["data"] is tPdf), "parse: the PDF's bytes are exact"
   same tP["attachments"][3]["name"], tName, "parse: a non-ASCII file name"
   same textDecode(tP["attachments"][3]["data"], "UTF-8"), "text attachment " & utf8("8364"), "parse: a text attachment is UTF-8"

   -- refusals
   delete variable tM["from"]
   get mailCompose(tM)
   refused the result, "mailxt: the message has no From", "no From is refused"
   put baseMessage("x") into tM
   put empty into tM["to"]
   get mailCompose(tM)
   refused the result, "mailxt: the message has no recipients", "no recipients is refused"
   put baseMessage("x") into tM
   put "ada@example.test" & return & "Bcc: evil@example.test" into tM["to"]
   get mailCompose(tM)
   refused the result, "mailxt: not an email address", "a header smuggled into To is refused"
   put baseMessage("x") into tM
   put "x" into tM["headers"]["Bcc"]
   get mailCompose(tM)
   refused the result, "mailxt: set Bcc", "Bcc cannot come in through headers"
   put baseMessage("x") into tM
   mailAttachFile tM, $MAILXT_TMP & "/no-such-file.pdf"
   refused the result, "mailxt: no file at", "a missing file is refused"

   -- only HTML; dot-stuffing material; a long unbroken line
   put baseMessage("Dots") into tM
   put empty into tM["text"]
   put "<p>a</p>" & return & ".hidden line" & return & "." & return & the format("%01200d", 3) into tM["html"]
   put mailParse(mailCompose(tM)) into tP
   same tP["html"], "<p>a</p>" & return & ".hidden line" & return & "." & return & the format("%01200d", 3) & return, \
         "an HTML-only message with dot lines and a 1200-character line survives"

   -- what this run's fixes keep fixed
   put "J" & utf8("252") & "rgen M" & utf8("252") & "ller" into tName
   same mailDecodeHeader(tName), tName, "decoded text passed to mailDecodeHeader again is kept"
   same mailParseAddresses(quote & tName & quote & " <j@example.test>"), tName & tab & "j@example.test", \
         "a decoded non-ASCII name is kept by mailParseAddresses"
   same mailDecodeHeader("caf" & numToByte(195) & numToByte(169)), "caf" & utf8("233"), "raw UTF-8 in a header is read as UTF-8"
   same mailDecodeHeader(textEncode("caf", "UTF-8") & numToByte(233)), "caf" & utf8("233"), "raw 8-bit that is not UTF-8 is read as Latin-1"
   -- bytes, as a message read with URL "binfile:" is
   put textEncode("Content-Type: text/plain; charset=utf-8" & crlf & "Content-Transfer-Encoding: 8bit" & crlf & crlf & "5 ", "UTF-8") \
         & numToByte(128) & textEncode(" caf", "UTF-8") & numToByte(233) into tRaw
   check (tRaw is strictly a binary string), "(the test's message is bytes)"
   put mailParse(tRaw) into tP
   same tP["text"], "5 " & utf8("8364") & " caf" & utf8("233"), "a body labelled UTF-8 that is not is read as Windows-1252, not dropped"
   put mailParse("Content-Type: application/octet-stream" & crlf & \
         "Content-Disposition: attachment; filename*0*=UTF-8''R%C3%A9; filename*1*=sum%C3%A9.txt" & crlf & crlf & "x") into tP
   same tP["attachments"][1]["name"], "R" & utf8("233") & "sum" & utf8("233") & ".txt", "RFC 2231 continuations are joined and decoded"
   put mailParse("Content-Type: text/plain; charset=" & quote & "us-ascii" & quote & "; format=flowed" & crlf & crlf & "plain") into tP
   same tP["text"], "plain", "a Content-Type with several parameters is still text/plain"
   put baseMessage("x") into tM
   put empty into tM["to"]
   put "c1@example.test, c2@example.test" into tM["cc"]
   same mailRecipients(tM), "c1@example.test" & return & "c2@example.test", "mailRecipients reads Cc alone"
   put baseMessage("x") into tM
   put numToByte(0) & numToByte(255) & "ab" & numToByte(128) into tPic
   mailAttachData tM, tPic, "blob.bin"
   put mailParse(mailCompose(tM)) into tP
   same base64Encode(tP["attachments"][1]["data"]), "AP9hYoA=", "bytes made with numToByte and & are sent as bytes"
   -- Long headers are folded at spaces and read back whole (Codex review)
   put baseMessage("x") into tM
   put empty into tName
   repeat with i = 1 to 60
      put "word" & i & space after tName
   end repeat
   put tName & "end" into tM["subject"]
   put mailCompose(tM) into tRaw
   check (maxLineLength(tRaw) <= 78), "a long ASCII subject is folded to 78"
   put mailParse(tRaw) into tP
   same tP["subject"], tName & "end", "and reads back whole"
   put "Gr" & utf8("252") & utf8("223") & "e " & tName into tM["subject"]
   put mailCompose(tM) into tRaw
   check (maxLineLength(tRaw) <= 78), "a long non-ASCII subject is folded to 78"
   put mailParse(tRaw) into tP
   same tP["subject"], "Gr" & utf8("252") & utf8("223") & "e " & tName, "and reads back whole"
   put "a" & the format("%01000d", 0) into tM["subject"]
   get mailCompose(tM)
   refused the result, "mailxt: the subject has a word too long", "a header word past 998 characters is refused"
   -- A 7bit part keeps its own CRLF lines (Codex review)
   put mailParse("Content-Type: multipart/mixed; boundary=b" & crlf & crlf & "--b" & crlf & \
         "Content-Type: message/rfc822" & crlf & "Content-Disposition: attachment; filename=f.eml" & crlf & crlf & \
         "Subject: x" & crlf & crlf & "body" & crlf & "--b--" & crlf) into tP
   same base64Encode(tP["attachments"][1]["data"]), "U3ViamVjdDogeA0KDQpib2R5", "a 7bit attachment keeps its CRLF lines"
end testCompose

function __isAscii pText
   return matchText(pText, "^[\x00-\x7F]*$")
end __isAscii

--------------------------------------------------------------------------

on testSmtp
   local tA, tM, tId, tStart, tTrick, i
   -- implicit TLS, PLAIN, checked certificate
   put smtpAccount($MAILXT_SMTP_TLS, "tls") into tA
   put baseMessage("SMTP tls plain") into tM
   put "cc person <cc@example.test>" into tM["cc"]
   put "Secret <bcc@example.test>" into tM["bcc"]
   mailAttachFile tM, $MAILXT_PDF
   mailSend tA, tM
   same the result, empty, "mailSend over implicit TLS with PLAIN"
   check (it contains "queued as"), "mailSend gives the server's acceptance in it"

   -- STARTTLS, and the round-trip message the IMAP test reads back
   put smtpAccount($MAILXT_SMTP_STARTTLS, "starttls") into tA
   put baseMessage("Round trip " & utf8("8364")) into tM
   put "inbox@example.test" into tM["to"]
   put "<h1>Round</h1>" into tM["html"]
   mailAttachData tM, "a,b" & return & "1,2", "rows.csv"
   mailSend tA, tM
   same the result, empty, "mailSend over STARTTLS"

   -- AUTH LOGIN only
   put smtpAccount($MAILXT_SMTP_LOGINONLY, "starttls") into tA
   mailSend tA, baseMessage("SMTP login")
   same the result, empty, "AUTH LOGIN when that is all the server offers"

   -- XOAUTH2 with a good token and a bad one
   put smtpAccount($MAILXT_SMTP_TLS, "tls") into tA
   put empty into tA["password"]
   put "good-token" into tA["token"]
   mailSend tA, baseMessage("SMTP xoauth2")
   same the result, empty, "XOAUTH2 with a good token"
   put "expired-token" into tA["token"]
   mailSend tA, baseMessage("SMTP xoauth2 bad")
   refused the result, "mailxt: the server refused the OAuth2 token: 535", "XOAUTH2 with a bad token is refused, with the server's words"

   -- a wrong password
   put smtpAccount($MAILXT_SMTP_TLS, "tls") into tA
   put "wrong" into tA["password"]
   mailSend tA, baseMessage("SMTP wrong password")
   refused the result, "mailxt: the server refused the user name or password", "a wrong password is refused"

   -- a refused recipient: nothing is sent
   put smtpAccount($MAILXT_SMTP_TLS, "tls") into tA
   put baseMessage("SMTP partly refused") into tM
   put "ada@example.test, refuse-me@example.test" into tM["to"]
   mailSend tA, tM
   refused the result, "mailxt: nothing was sent; the server refused: refuse-me@example.test", "one refused recipient stops the send"

   -- a batch over one connection
   mailSmtpOpen smtpAccount($MAILXT_SMTP_TLS, "tls")
   same the result, empty, "mailSmtpOpen"
   put it into tId
   repeat with i = 1 to 3
      put baseMessage("Batch " & i) into tM
      put "customer" & i & "@example.test" into tM["to"]
      mailSmtpSend tId, tM
      same the result, empty, "batch message" && i
   end repeat
   mailSmtpClose tId
   same the result, empty, "mailSmtpClose"
   mailSmtpSend tId, baseMessage("after close")
   refused the result, "mailxt: not an open SMTP connection", "a closed connection is refused"

   -- the refusals that protect the password
   put smtpAccount($MAILXT_SMTP_PLAIN, "none") into tA
   mailSend tA, baseMessage("SMTP insecure")
   refused the result, "mailxt: refusing to send a password", "no password over an unencrypted connection"
   put smtpAccount($MAILXT_SMTP_NOSTARTTLS, "starttls") into tA
   mailSend tA, baseMessage("SMTP no starttls")
   refused the result, "mailxt: 127.0.0.1 does not offer STARTTLS", "a server without STARTTLS is refused when it was asked for"
   put smtpAccount($MAILXT_SMTP_INJECT, "starttls") into tA
   mailSend tA, baseMessage("SMTP inject")
   refused the result, "mailxt: 127.0.0.1 sent data before TLS started", "bytes injected before TLS are refused"

   -- certificates: untrusted, and the wrong name
   set the sslCertificates to empty
   put smtpAccount($MAILXT_SMTP_TLS, "tls") into tA
   put 3000 into tA["timeout"]
   put the milliseconds into tStart
   mailSend tA, baseMessage("SMTP untrusted")
   refused the result, "mailxt: the connection to 127.0.0.1 failed while starting TLS: -Error with certificate", "an untrusted certificate ends the connection"
   check (the milliseconds - tStart < 3000), "at once, not after the timeout"
   put smtpAccount($MAILXT_SMTP_STARTTLS, "starttls") into tA
   mailSend tA, baseMessage("SMTP starttls untrusted")
   refused the result, "mailxt:", "STARTTLS with an untrusted certificate"
   set the sslCertificates to $MAILXT_CA
   put smtpAccount($MAILXT_SMTP_TLS, "tls") into tA
   put "localhost" into tA["host"]
   put 3000 into tA["timeout"]
   mailSend tA, baseMessage("SMTP wrong name")
   refused the result, "mailxt: the connection to localhost failed", "a certificate for another name is refused"
   put smtpAccount($MAILXT_SMTP_STARTTLS, "starttls") into tA
   put "localhost" into tA["host"]
   put 3000 into tA["timeout"]
   mailSend tA, baseMessage("SMTP starttls wrong name")
   check (the result begins with "mailxt:"), "STARTTLS checks the certificate's name too"
   -- verify false is the explicit way to accept any certificate
   set the sslCertificates to empty
   put smtpAccount($MAILXT_SMTP_TLS, "tls") into tA
   put false into tA["verify"]
   mailSend tA, baseMessage("SMTP noverify")
   same the result, empty, "verify false accepts the certificate"
   set the sslCertificates to $MAILXT_CA

   -- a server that never answers, and one that is not there
   put smtpAccount($MAILXT_SMTP_SILENT, "none") into tA
   put empty into tA["password"]
   put 1500 into tA["timeout"]
   put the milliseconds into tStart
   mailSend tA, baseMessage("SMTP silent")
   refused the result, "mailxt: no answer from 127.0.0.1 while waiting for the greeting", "a silent server times out"
   check (the milliseconds - tStart < 6000), "within its timeout"
   put smtpAccount($MAILXT_DEAD_PORT, "none") into tA
   put empty into tA["password"]
   put 3000 into tA["timeout"]
   mailSend tA, baseMessage("SMTP dead")
   check (the result begins with "mailxt:"), "a closed port is an error, not a hang"

   -- ENGINE: refused connections, one after another, then a good one.
   -- A closed socket's descriptor, given straight to the next socket, once
   -- made that one fail as "select error" before it connected.
   repeat with i = 1 to 4
      put smtpAccount($MAILXT_SMTP_TLS, "tls") into tA
      put "wrong" into tA["password"]
      mailSend tA, baseMessage("SMTP refused" && i)
      refused the result, "mailxt: the server refused the user name or password", "refused connection" && i && "fails for its own reason"
   end repeat
   put smtpAccount($MAILXT_SMTP_TLS, "tls") into tA
   mailSend tA, baseMessage("SMTP after refusals")
   same the result, empty, "and the next connection works"

   -- bad input never reaches the wire
   put smtpAccount($MAILXT_SMTP_TLS, "tls") into tA
   put "127.0.0.1" & return & "evil" into tA["host"]
   mailSend tA, baseMessage("x")
   refused the result, "mailxt: not a host name", "a host with a line break is refused"
   put "mail.example.test" into tTrick
   put smtpAccount($MAILXT_SMTP_TLS, "bogus") into tA
   mailSend tA, baseMessage("x")
   refused the result, "mailxt: security must be", "an unknown security setting is refused"
end testSmtp

--------------------------------------------------------------------------

on testImap
   local tA, tId, tFolders, tUids, tList, tRaw, tP, tN, tRound, tStatus
   put smtpAccount($MAILXT_IMAP_TLS, "tls") into tA
   mailImapOpen tA
   same the result, empty, "mailImapOpen over TLS with LOGIN"
   put it into tId

   mailImapFolders tId
   put it into tFolders
   check ("INBOX" & tab is in tFolders), "mailImapFolders lists INBOX"
   check (("Entw" & utf8("252") & "rfe" & tab) is in tFolders), "folder names are decoded"
   check ("[Gmail]/Sent Mail" & tab & "\HasNoChildren \Sent" is among the lines of tFolders), "special-use flags come with the name"

   mailImapSelect tId, "INBOX"
   same the result, empty, "mailImapSelect"
   put it into tN
   check (tN >= 4), "the folder's count (" & tN & ")"
   mailImapSearch tId, "ALL"
   put it into tUids
   same the number of lines of tUids, tN, "mailImapSearch ALL"
   mailImapSearch tId, "UNSEEN"
   same line 1 of it, 2, "mailImapSearch UNSEEN leaves out a seen message"
   mailImapSearch tId, "FROM " & quote & "billing@example.test" & quote
   same it, 1, "mailImapSearch FROM"

   mailImapList tId, tUids
   put it into tList
   same the result, empty, "mailImapList"
   same tList[1]["subject"], "Plain hello", "list: subject"
   same tList[1]["flags"], "\Seen", "list: flags"
   same tList[2]["subject"], "Gr" & utf8("252,223") & "e aus K" & utf8("246") & "ln " & utf8("8211") & " Rechnung " & utf8("8364") & " 42 " & repeatText("x", 60), \
         "list: a long non-ASCII subject, folded and encoded by Python"
   same mailAddressOf(tList[2]["from"]), "juergen@example.test", "list: from"
   same item 1 of mailParseAddresses(tList[2]["from"]), "J" & utf8("252") & "rgen M" & utf8("252") & "ller" & tab & "juergen@example.test", "list: a non-ASCII name"

   -- the Python-written multipart message
   mailImapFetch tId, 2
   put mailParse(it) into tP
   check (tP["text"] begins with "Gr" & utf8("252,223") & "e, das kostet 42 " & utf8("8364")), "fetch+parse: UTF-8 text"
   check (tP["html"] contains "<b>42 " & utf8("8364") & "</b>"), "fetch+parse: html"
   same tP["attachments"][1]["name"], "Rechnung M" & utf8("228") & "rz.pdf", "fetch+parse: Python's non-ASCII file name"
   check (tP["attachments"][1]["data"] is url ("binfile:" & $MAILXT_SEEDPDF)), "fetch+parse: the PDF bytes"

   -- the hand-written legacy message
   mailImapFetch tId, 3
   put mailParse(it) into tP
   same tP["from"], "Ren" & utf8("233") & " <rene@example.test>", "legacy: a Q-encoded name"
   same tP["subject"], "Quotes " & utf8("8220") & "here" & utf8("8221") & " and caf" & utf8("233"), "legacy: Windows-1252 and Latin-1 words"
   same tP["text"], "Price: 5 " & utf8("8364") & ", a long line that is soft-broken here.", "legacy: Windows-1252 quoted-printable (the line break before a boundary is the boundary's)"
   same tP["attachments"][1]["name"], "r" & utf8("233") & "sum" & utf8("233") & ".txt", "legacy: an RFC 2231 file name"
   same tP["attachments"][1]["data"], "caf" & numToByte(233), "legacy: an 8bit attachment"

   -- the message mailxt sent itself, over SMTP, read back
   mailImapSearch tId, "ALL"
   mailImapFetch tId, line -1 of it
   put mailParse(it) into tP
   same tP["subject"], "Round trip " & utf8("8364"), "round trip: subject"
   same tP["text"], "Hello Ada," & return & "your invoice is attached." & return, "round trip: text"
   same tP["html"], "<h1>Round</h1>" & return, "round trip: html"
   same tP["attachments"][1]["data"], "a,b" & return & "1,2", "round trip: the CSV attachment (text attachments are sent as UTF-8, lines as given)"

   -- flags and moving
   mailImapSetFlags tId, "2,3", "\Seen \Flagged", true
   same the result, empty, "mailImapSetFlags"
   mailImapSearch tId, "UNSEEN"
   check (2 is not among the lines of it and 3 is not among the lines of it), "the flags took"
   mailImapSetFlags tId, "2", "\Seen) (evil", true
   refused the result, "mailxt: not a list of flags", "a flag list with brackets is refused"
   mailImapMove tId, 1, "Archive"
   same the result, empty, "mailImapMove"
   mailImapSearch tId, "ALL"
   check (1 is not among the lines of it), "the moved message left the folder"
   mailImapSelect tId, "Archive"
   same it, 1, "and arrived in Archive"
   mailImapSelect tId, "Entw" & utf8("252") & "rfe"
   same the result, empty, "selecting a non-ASCII folder"
   mailImapList tId, "1; DELETE INBOX"
   refused the result, "mailxt: not a list of UIDs", "a UID list cannot carry a command"
   mailImapCommand tId, "STATUS INBOX (MESSAGES UNSEEN)"
   check (it begins with "* STATUS"), "mailImapCommand"
   mailImapCommand tId, "NOOP" & return & "x1 LOGOUT"
   refused the result, "mailxt: a command cannot hold a line break", "mailImapCommand refuses a line break"
   mailImapClose tId
   same the result, empty, "mailImapClose"

   -- STARTTLS and XOAUTH2
   put smtpAccount($MAILXT_IMAP_STARTTLS, "starttls") into tA
   put empty into tA["password"]
   put "good-token" into tA["token"]
   mailImapOpen tA
   same the result, empty, "mailImapOpen over STARTTLS with XOAUTH2"
   put it into tId
   mailImapSelect tId, "INBOX", true
   check (it > 0), "EXAMINE (read only)"
   mailImapClose tId
   put "bad-token" into tA["token"]
   mailImapOpen tA
   refused the result, "mailxt: the server refused the OAuth2 token", "IMAP XOAUTH2 with a bad token"
   put smtpAccount($MAILXT_IMAP_TLS, "tls") into tA
   put "nope" into tA["password"]
   mailImapOpen tA
   refused the result, "mailxt: the server refused the user name or password", "IMAP wrong password"
   put smtpAccount($MAILXT_IMAP_STARTTLS, "none") into tA
   put true into tA["allowInsecureAuth"]
   mailImapOpen tA
   refused the result, "mailxt: the server does not accept a password here (LOGINDISABLED)", "LOGINDISABLED is honoured"
end testImap

--------------------------------------------------------------------------

on openInFakeBrowser pURL
   put pURL into url ("file:" & sBrowserFile)
end openInFakeBrowser

on testOAuth
   local tOpt, tTokens, tStart, tA
   put $MAILXT_AUTH_URL into tOpt["authURL"]
   put $MAILXT_TOKEN_URL into tOpt["tokenURL"]
   put "mail" into tOpt["scope"]
   put "openInFakeBrowser" into tOpt["openWith"]
   put the long id of me into tOpt["target"]
   put 20000 into tOpt["timeout"]
   put "ada@example.test" into tOpt["loginHint"]
   mailOAuthSignIn empty, "test-client.apps.example.test", "test-secret", tOpt
   put it into tTokens
   same the result, empty, "mailOAuthSignIn end to end (PKCE, state, loopback, TLS token endpoint, chunked answer)"
   same tTokens["access_token"], "good-token", "the access token"
   same tTokens["refresh_token"], "refresh-1", "the refresh token"
   check (tTokens["expires_at"] > the seconds + 3500), "expires_at"
   check (tTokens["id_token_claims"] is empty), "a nested JSON value is skipped, not misread"

   mailOAuthRefresh empty, "test-client.apps.example.test", "test-secret", tTokens["refresh_token"], tOpt
   same the result, empty, "mailOAuthRefresh"
   same it["access_token"], "good-token-2", "a new access token"
   same it["refresh_token"], "refresh-1", "the old refresh token is kept when none comes back"
   mailOAuthRefresh empty, "test-client.apps.example.test", "test-secret", "revoked", tOpt
   refused the result, "mailxt: sign-in refused: invalid_grant Token has been expired or revoked.", "a revoked refresh token"

   -- the token from the sign-in, used for real
   put smtpAccount($MAILXT_SMTP_TLS, "tls") into tA
   put empty into tA["password"]
   put tTokens["access_token"] into tA["token"]
   mailSend tA, baseMessage("SMTP after sign-in")
   same the result, empty, "the signed-in token sends mail"

   -- the person says no
   put "deny" into url ("file:" & $MAILXT_CONTROL)
   mailOAuthSignIn empty, "test-client.apps.example.test", "test-secret", tOpt
   refused the result, "mailxt: sign-in failed: access_denied", "a refused sign-in"
   put "allow" into url ("file:" & $MAILXT_CONTROL)

   -- nobody comes back
   put "openNowhere" into tOpt["openWith"]
   put 1500 into tOpt["timeout"]
   put the milliseconds into tStart
   mailOAuthSignIn empty, "test-client.apps.example.test", "test-secret", tOpt
   refused the result, "mailxt: sign-in failed: the sign-in was not finished in time", "a sign-in that times out"
   check (the milliseconds - tStart < 6000), "within its timeout"
   mailOAuthSignIn empty, empty, empty, tOpt
   refused the result, "mailxt: a client id is needed", "a client id is needed"
end testOAuth

on openNowhere pURL
end openNowhere

on testLog
   local tA, tLog
   mailSetLog true
   put smtpAccount($MAILXT_SMTP_TLS, "tls") into tA
   mailSend tA, baseMessage("SMTP logged")
   put smtpAccount($MAILXT_SMTP_TLS, "tls") into tA
   put empty into tA["password"]
   put "good-token" into tA["token"]
   mailSend tA, baseMessage("SMTP logged token")
   put mailLog() into tLog
   mailSetLog false
   check (tLog contains "> MAIL FROM:<shop@example.test>"), "the log records the conversation"
   check (tLog contains "[sign-in hidden]"), "sign-in lines are hidden"
   check ("s3cret" is not in tLog and "good-token" is not in tLog and mailXOAuth2("shop@example.test", "good-token") is not in tLog), \
         "no password or token reaches the log"
   check ("your invoice is attached" is not in tLog), "message bodies do not reach the log"
end testLog

--------------------------------------------------------------------------

-- The example's message, without its dialogs: the customer's name is
-- quoted, and the message composes.
on testExample
   local tPath, tM, tRaw
   put $MAILXT_LIB into tPath
   replace "/src/mailxt.livecodescript" with "/examples/send-invoices.livecodescript" in tPath
   start using stack tPath
   same the result, empty, "the example loads"
   put invoiceMessage("Lovelace, Ada", "ada@example.test") into tM
   same mailRecipients(tM), "ada@example.test", "the example's To is one address, comma and all"
   put mailCompose(tM) into tRaw
   same the result, empty, "the example's message composes"
   check (tRaw contains "To: " & quote & "Lovelace, Ada" & quote & " <ada@example.test>"), "with the name quoted"
end testExample
