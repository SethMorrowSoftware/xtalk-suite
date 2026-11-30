script "send-invoices"
-- send-invoices.livecodescript - email each customer their invoice PDF.
--
-- HOW TO USE IT. Paste this file into a stack's script and apply it, with
-- mailxt in use (start using the library, or put mailxt.livecodescript in
-- the same folder as the stack: this script starts it from there). Make a
-- folder holding the PDFs and a file customers.csv, one customer a line:
--
--    name,email,invoice
--    Ada Lovelace,ada@example.com,invoice-1042.pdf
--
-- then call
--
--    sendInvoices "/path/to/that/folder"
--
-- DRY RUN FIRST. As shipped, kDryRun is true: every message is built and
-- written beside the PDFs as an .eml file, which any mail program opens,
-- and NOTHING is sent. Read a few. Only then fill in the account below and
-- set kDryRun to false. Nothing in this file ever sends on its own.

constant kDryRun = true
constant kFrom = "Your Shop <shop@example.com>"
constant kSubject = "Your invoice"

-- The account to send with: see mailxt's docs/getting-started.md. An app
-- password here; OAuth2 is better for an app you hand to others.
function invoiceAccount
   return mailAccount("gmail", "smtp", "shop@example.com", "app password here")
end invoiceAccount

command sendInvoices pFolder
   local tRows, tRow, tName, tEmail, tFile, tMessage, tSmtp, tSent, tFailed, tLineNo
   if not __invoicesLibraryReady() then
      answer error "mailxt is not in use: put mailxt.livecodescript beside this stack, or start using it."
      exit sendInvoices
   end if
   if char -1 of pFolder is "/" then delete char -1 of pFolder
   put url ("file:" & pFolder & "/customers.csv") into tRows
   if tRows is empty then
      answer error "No customers.csv in" && pFolder
      exit sendInvoices
   end if
   if not kDryRun then
      mailSmtpOpen invoiceAccount()
      if the result is not empty then
         answer error the result
         exit sendInvoices
      end if
      put it into tSmtp
   end if
   put 0 into tSent
   put empty into tFailed
   put 0 into tLineNo
   set the itemDelimiter to comma
   repeat for each line tRow in tRows
      add 1 to tLineNo
      if tLineNo is 1 and item 2 of tRow is "email" then next repeat
      if word 1 to -1 of tRow is empty then next repeat
      put word 1 to -1 of item 1 of tRow into tName
      put word 1 to -1 of item 2 of tRow into tEmail
      put word 1 to -1 of item 3 of tRow into tFile
      put invoiceMessage(tName, tEmail) into tMessage
      mailAttachFile tMessage, pFolder & "/" & tFile
      if the result is not empty then
         put tLineNo & ":" && the result & return after tFailed
         next repeat
      end if
      if kDryRun then
         put mailCompose(tMessage) into url ("binfile:" & pFolder & "/" & tFile & ".eml")
      else
         mailSmtpSend tSmtp, tMessage
      end if
      if the result is not empty then
         put tLineNo & ":" && tEmail && "-" && the result & return after tFailed
      else
         add 1 to tSent
      end if
   end repeat
   if not kDryRun then mailSmtpClose tSmtp
   if kDryRun then
      put tSent && "messages written as .eml files in" && pFolder & "; nothing was sent." into tRow
   else
      put tSent && "invoices sent." into tRow
   end if
   if tFailed is not empty then put return & "These did not go:" & return & tFailed after tRow
   answer tRow
end sendInvoices

function invoiceMessage pName, pEmail
   local tMessage
   put kFrom into tMessage["from"]
   if pName is empty then
      put pEmail into tMessage["to"]
   else
      put quote & pName & quote && "<" & pEmail & ">" into tMessage["to"]
   end if
   put kSubject into tMessage["subject"]
   put "Hello" && pName & "," & return & return & \
         "your invoice is attached. Thank you for your order." & return into tMessage["text"]
   return tMessage
end invoiceMessage

private function __invoicesLibraryReady
   local tPath
   try
      get mailVersion()
      return true
   catch tErr
   end try
   put the effective filename of this stack into tPath
   set the itemDelimiter to "/"
   put "mailxt.livecodescript" into the last item of tPath
   if there is a file tPath then
      try
         start using stack tPath
         return true
      catch tErr
      end try
   end if
   return false
end __invoicesLibraryReady
