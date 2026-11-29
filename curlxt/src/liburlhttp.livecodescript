script "liburlHttp"

-- liburlhttp.livecodescript - LiveCode Create Classic 11's liburlHttpRequest
-- calls, for scripts written against its LibURL HTTP Library, built on
-- curlxt.
--
-- WHAT THIS IS. LiveCode Create Classic 11 added a script library,
-- com.livecode.library.liburlhttp, with one general HTTP command,
-- liburlHttpRequest (URL, method, headers, body, a completion callback, a
-- progress callback and an array of settings), and two that stop requests,
-- liburlHttpRequestAbort and liburlHttpRequestDestroyAll. Stacks written for
-- it stop at the first call anywhere else. This library answers those three
-- calls with the same names, parameters, callback parameters and result
-- keys, over curlxt. It is original code written from LiveCode Ltd's PUBLIC
-- description of the library (the Create Classic 11 article that introduced
-- it, 2026-08-31) and from the public dictionary entry of its forerunner,
-- fetchUrl, whose seven callback parameters it shares; no LiveCode code was
-- seen or used.
--
-- WHERE IT MAY DIFFER, said plainly (docs/liburlhttp-compat.md has the full
-- table). What the article states is followed exactly; what it leaves open
-- is our choice, named here:
--   - The status words. "complete" is the article's (the transfer finished,
--     whatever HTTP status the server answered). The others are ours:
--     "error", "timeout" and "aborted" at the end, "uploading" and
--     "downloading" in a progress callback.
--   - timeout is in milliseconds, as tsNet's and the socketTimeoutInterval
--     are.
--   - send-abort: false makes liburlHttpRequestAbort silent for that
--     request (no completion callback); by default an aborted request's
--     callback arrives once, with the status "aborted".
--   - is-binary: without it the response is decoded from UTF-8 and a text
--     body is sent as UTF-8; with it both are bytes, untouched.
--   - Every other setting key is ignored rather than refused.
--   - It does not replace libURL: `get url`, `post`, `load url` and every
--     libURL* call behave exactly as they did.
--
-- Verified statically + headless run over the native library
-- (tools/check-script-vectors.py); needs an OXT pass.

constant kLhrxVersion = "1.0.0"
constant kLhrxTickMs = 250
constant kLhrxSyncSliceMs = 250
constant kLhrxCancelled = 1000
constant kLhrxTimedOut = 28

local sLhrxReq           -- array: request ID -> curlxt request handle
local sLhrxId            -- array: curlxt request handle -> request ID
local sLhrxUrl           -- array: request ID -> its URL
local sLhrxSent          -- array: request ID -> the request headers sent
local sLhrxTarget        -- array: request ID -> object to call back
local sLhrxDone          -- array: request ID -> completion callback
local sLhrxProgress      -- array: request ID -> progress callback, or empty
local sLhrxBinary        -- array: request ID -> true when is-binary
local sLhrxToFile        -- array: request ID -> true when download-file
local sLhrxQuietAbort    -- array: request ID -> true when send-abort is false
local sLhrxSerial        -- the last request ID this library made up
local sLhrxTicking       -- "true" while the progress timer runs


-- ------------------------------------------------------- the library calls

/**
Title: LibURL HTTP calls
Author: curlxt contributors
Description:
The liburlHttpRequest calls of LiveCode Create Classic 11's LibURL HTTP
Library (liburlHttpRequest, liburlHttpRequestAbort and
liburlHttpRequestDestroyAll), for stacks written for them, built on
curlxt. Put the liburlHttp stack in use (start using stack "liburlHttp")
and those scripts run unchanged. It does not touch libURL: the URL
keyword, post and load url behave as before.

Tags: Networking, Library
*/

/**
Summary: Make an HTTP request, and wait for it or be told when it ends.

pUrl: The URL: http or https (curlxt's other protocols work too).

pMethod: The method, such as GET, POST, PUT, DELETE or PATCH; empty is
GET.

pHeaders: The request headers, one "Name: value" per line, or an array of
header name to value, or empty.

pBody: The request body, or empty. Text is sent as UTF-8 unless the
is-binary setting is true.

pCallback: The completion message, or empty. Empty makes the request
synchronous; a message makes it asynchronous.

pProgressCallback: The progress message, or empty.

pSettings: An array of settings, or empty: timeout (milliseconds),
send-abort (false to abort silently), upload-file (send this file as the
body), download-file (write the response to this file), is-binary (true
to treat both bodies as bytes) and request-id (your own ID for the
request).

Description:
Without a completion message the command waits for the answer and puts
an array into it, with the keys status ("complete" when the transfer
finished, whatever the server answered; otherwise "error", "timeout" or
"aborted"), status-code (the HTTP status, 0 when none came), response
(the body, or empty when download-file wrote it), error-message,
request-headers and response-headers. The result is empty, or the reason
the request could not be sent at all.

With a completion message the command returns at once and puts the
request ID into it. When the request ends, the message is sent to the
object that made it, with seven parameters: the URL, the request ID, the
status, the status code, the response, the request headers and the
response headers. It arrives once for every request that started.

The progress message is sent about four times a second while the request
runs, with five parameters: the URL, the request ID, the status
("uploading" or "downloading"), the bytes processed and the total bytes
(0 when the server did not say).

References: liburlHttpRequestAbort (handler), liburlHttpRequestDestroyAll (handler), jsonDecode (handler)
*/
command liburlHttpRequest pUrl, pMethod, pHeaders, pBody, pCallback, pProgressCallback, pSettings
   local tPlan, tReq, tOut, tID, tTarget, tErr
   -- The messages go to the object that made the request. A script with no
   -- target (a server script run from the command line, measured on
   -- OXT-Beyond's server engine) throws on reading it: this card instead.
   put empty into tTarget
   try
      put the long id of the target into tTarget
   catch tErr
      put empty into tTarget
   end try
   if tTarget is empty then
      put the long id of this card into tTarget
   end if
   put lhrxPlan(pUrl, pMethod, pHeaders, pBody, pSettings) into tPlan
   if tPlan["error"] is not empty then
      return tPlan["error"] for error
   end if
   if pCallback is empty then
      put lhrxRunSync(tPlan, pProgressCallback, tTarget) into tOut
      if tOut is not an array then
         return tOut for error
      end if
      return tOut for value
   end if
   put lhrxPickId(pSettings) into tID
   if tID begins with "liburlhttp:" then
      return tID for error
   end if
   put lhrxStart(tPlan) into tReq
   if tReq is not an integer then
      return tReq for error
   end if
   put tReq into sLhrxReq[tID]
   put tID into sLhrxId[tReq]
   put pUrl into sLhrxUrl[tID]
   put tPlan["sent"] into sLhrxSent[tID]
   put tTarget into sLhrxTarget[tID]
   put pCallback into sLhrxDone[tID]
   put pProgressCallback into sLhrxProgress[tID]
   put tPlan["binary"] into sLhrxBinary[tID]
   put tPlan["toFile"] into sLhrxToFile[tID]
   put (lhrxSetting(pSettings, "send-abort") is false) into sLhrxQuietAbort[tID]
   cuWatch tReq, the long id of me, "lhrxEnded"
   if pProgressCallback is not empty then
      lhrxArmTick
   end if
   return tID for value
end liburlHttpRequest

/**
Summary: Cancel one request that is still running.

pRequestId: The ID that liburlHttpRequest put into it.

Description:
The request's completion message still arrives, once, with the status
"aborted", unless its send-abort setting was false. The result is empty,
or an error when no running request has that ID.

References: liburlHttpRequest (handler), liburlHttpRequestDestroyAll (handler)
*/
command liburlHttpRequestAbort pRequestId
   local tReq
   if pRequestId is empty or pRequestId is not among the keys of sLhrxReq then
      return "liburlhttp: no such request:" && pRequestId for error
   end if
   put sLhrxReq[pRequestId] into tReq
   if sLhrxQuietAbort[pRequestId] is true then
      lhrxForget pRequestId
      return empty for value
   end if
   get cuCancel(tReq)
   return empty for value
end liburlHttpRequestAbort

/**
Summary: Silently stop every request this library started.

Description:
No completion or progress message arrives for any of them afterwards.
Requests made with curlxt's own calls or with tsNet's are not touched.

References: liburlHttpRequestAbort (handler), liburlHttpRequest (handler)
*/
command liburlHttpRequestDestroyAll
   local tID
   repeat for each key tID in sLhrxReq
      lhrxForget tID
   end repeat
   put empty into sLhrxReq
   put empty into sLhrxId
   return empty for value
end liburlHttpRequestDestroyAll

/**
Summary: The version of this library.

Returns: "1.0.0".

Description:
Not one of LiveCode's calls: a stack can ask it to tell this library from
LiveCode's own. The native library underneath is named by
<cuLibraryVersion>.

References: cuLibraryVersion (handler)
*/
function liburlHttpVersion
   return kLhrxVersion
end liburlHttpVersion

-- ------------------------------------------------------------- internals

private function lhrxErr pText
   return "liburlhttp:" && pText
end lhrxErr

-- One setting, read without caring how the key's case was written.
private function lhrxSetting pSettings, pKey
   if pSettings is not an array then
      return empty
   end if
   return pSettings[pKey]
end lhrxSetting

-- Everything a request needs, worked out once: the method, the header
-- lines, the body bytes and curlxt's options. "error" is set when the
-- request cannot be made at all.
private function lhrxPlan pUrl, pMethod, pHeaders, pBody, pSettings
   local tPlan, tUp, tDown, tWait
   put empty into tPlan["error"]
   put pUrl into tPlan["url"]
   if pUrl is empty then
      put lhrxErr("no URL given") into tPlan["error"]
      return tPlan
   end if
   if pMethod is empty then
      put "GET" into tPlan["method"]
   else
      put toUpper(pMethod) into tPlan["method"]
   end if
   put (lhrxSetting(pSettings, "is-binary") is true) into tPlan["binary"]
   put lhrxHeaderLines(pHeaders) into tPlan["sent"]
   if tPlan["binary"] or pBody is empty then
      put pBody into tPlan["body"]
   else
      put textEncode(pBody, "UTF-8") into tPlan["body"]
   end if
   put 1 into tPlan["options"]["followRedirects"]
   put lhrxSetting(pSettings, "timeout") into tWait
   if tWait is not empty then
      if tWait is not an integer or tWait < 0 then
         put lhrxErr("timeout must be a whole number of milliseconds, not" && quote & tWait & quote) into tPlan["error"]
         return tPlan
      end if
      put tWait into tPlan["options"]["timeout"]
   end if
   put lhrxSetting(pSettings, "upload-file") into tUp
   if tUp is not empty then
      put tUp into tPlan["options"]["inputFile"]
      put empty into tPlan["body"]
   end if
   put lhrxSetting(pSettings, "download-file") into tDown
   put (tDown is not empty) into tPlan["toFile"]
   if tPlan["toFile"] then
      put tDown into tPlan["options"]["outputFile"]
   end if
   return tPlan
end lhrxPlan

-- Headers as lines: tolerate CRLF and blank lines, and take an array of
-- name to value as well.
private function lhrxHeaderLines pHeaders
   local tLine, tOut, tName
   put empty into tOut
   if pHeaders is an array then
      repeat for each key tName in pHeaders
         put tName & ":" && pHeaders[tName] & return after tOut
      end repeat
      return tOut
   end if
   replace numToChar(13) with empty in pHeaders
   repeat for each line tLine in pHeaders
      if tLine is not empty then
         put tLine & return after tOut
      end if
   end repeat
   return tOut
end lhrxHeaderLines

-- The request ID: the request-id setting, else one made up here. Returns
-- an error starting "liburlhttp:" when the given ID is running already.
private function lhrxPickId pSettings
   local tID
   put lhrxSetting(pSettings, "request-id") into tID
   if tID is not empty then
      if tID is among the keys of sLhrxReq then
         return lhrxErr("request-id" && tID && "is already in use")
      end if
      return tID
   end if
   repeat
      if sLhrxSerial is not an integer then
         put 0 into sLhrxSerial
      end if
      add 1 to sLhrxSerial
      put "liburlhttp-" & sLhrxSerial into tID
      if tID is not among the keys of sLhrxReq then
         exit repeat
      end if
   end repeat
   return tID
end lhrxPickId

-- Make and start one curlxt request. Returns its handle, or an error.
private function lhrxStart pPlan
   local tErr, tReq
   put cuHelpersInit() into tErr
   if tErr is not empty then
      return lhrxErr(tErr)
   end if
   put cuRequestNew(pPlan["method"], pPlan["url"]) into tReq
   if tReq is 0 then
      return lhrxErr(cuLastError())
   end if
   return lhrxStartMade(tReq, pPlan)
end lhrxStart

private function lhrxStartMade pReq, pPlan
   local tErr, tR
   put cuApplyRequest(pReq, pPlan["sent"], pPlan["body"], pPlan["options"]) into tErr
   if tErr is not empty then
      get cuFree(pReq)
      return lhrxErr(tErr)
   end if
   put cuStart(pReq) into tR
   if tR < 0 then
      put cuLastError() into tErr
      get cuFree(pReq)
      return lhrxErr(tErr)
   end if
   return pReq
end lhrxStartMade

-- A synchronous request: wait in short slices, sending the progress
-- message between them. Returns the result array, or an error as text.
-- A progress handler that throws still gets its error, but only after the
-- request is cancelled and freed: nothing else knows its handle, so
-- liburlHttpRequestDestroyAll could never reach it.
private function lhrxRunSync pPlan, pProgress, pTarget
   local tReq, tR, tOut, tThrown
   put lhrxStart(pPlan) into tReq
   if tReq is not an integer then
      return tReq
   end if
   put empty into tThrown
   repeat
      put cuWait(tReq, kLhrxSyncSliceMs) into tR
      if tR is not 0 then
         exit repeat
      end if
      if pProgress is not empty then
         try
            lhrxSendProgress tReq, pPlan["url"], "", pProgress, pTarget
         catch tThrown
         end try
         if tThrown is not empty then
            exit repeat
         end if
      end if
   end repeat
   if tThrown is not empty then
      get cuCancel(tReq)
      get cuFree(tReq)
      throw tThrown
   end if
   if tR < 0 then
      get cuCancel(tReq)
   end if
   put lhrxOutcome(tReq, pPlan["sent"], pPlan["binary"], pPlan["toFile"]) into tOut
   get cuFree(tReq)
   return tOut
end lhrxRunSync

private function lhrxStatusWord pReq
   local tResult
   if cuInfo(pReq, "state") is 1 then
      if cuInfo(pReq, "lengthUp") > cuInfo(pReq, "bytesUp") then
         return "uploading"
      end if
      return "downloading"
   end if
   put cuInfo(pReq, "result") into tResult
   if tResult is 0 then
      return "complete"
   else if tResult is kLhrxCancelled then
      return "aborted"
   else if tResult is kLhrxTimedOut then
      return "timeout"
   end if
   return "error"
end lhrxStatusWord

-- The result array of an ended request.
private function lhrxOutcome pReq, pSent, pBinary, pToFile
   local tA, tBody, tHead
   put lhrxStatusWord(pReq) into tA["status"]
   put cuInfo(pReq, "responseCode") into tA["status-code"]
   if tA["status"] is "complete" then
      put empty into tA["error-message"]
   else
      put cuText(pReq, "error") into tA["error-message"]
      if tA["error-message"] is empty then
         put tA["status"] into tA["error-message"]
      end if
   end if
   if pToFile is true then
      put empty into tA["response"]
   else
      put cuBody(pReq) into tBody
      if pBinary is true then
         put tBody into tA["response"]
      else
         put textDecode(tBody, "UTF-8") into tA["response"]
      end if
   end if
   put pSent into tA["request-headers"]
   put cuTextData(pReq, "headers") into tHead
   replace numToChar(13) with empty in tHead
   put tHead into tA["response-headers"]
   return tA
end lhrxOutcome

private command lhrxForget pID
   local tReq
   if pID is not among the keys of sLhrxReq then
      exit lhrxForget
   end if
   put sLhrxReq[pID] into tReq
   cuUnwatch tReq
   get cuFree(tReq)
   delete variable sLhrxId[tReq]
   delete variable sLhrxReq[pID]
   delete variable sLhrxUrl[pID]
   delete variable sLhrxSent[pID]
   delete variable sLhrxTarget[pID]
   delete variable sLhrxDone[pID]
   delete variable sLhrxProgress[pID]
   delete variable sLhrxBinary[pID]
   delete variable sLhrxToFile[pID]
   delete variable sLhrxQuietAbort[pID]
end lhrxForget

-- curlHelpers sends this when a watched request ends: free it, then send
-- the completion message with its seven parameters.
on lhrxEnded pReq
   local tID, tA, tUrl, tTarget, tMsg, tQuiet
   if pReq is not among the keys of sLhrxId then
      exit lhrxEnded
   end if
   put sLhrxId[pReq] into tID
   put lhrxOutcome(pReq, sLhrxSent[tID], sLhrxBinary[tID], sLhrxToFile[tID]) into tA
   put sLhrxUrl[tID] into tUrl
   put sLhrxTarget[tID] into tTarget
   put sLhrxDone[tID] into tMsg
   put sLhrxQuietAbort[tID] into tQuiet
   lhrxForget tID
   if tA["status"] is "aborted" and tQuiet is true then
      exit lhrxEnded
   end if
   if tMsg is not empty then
      dispatch tMsg to tTarget with tUrl, tID, tA["status"], tA["status-code"], \
            tA["response"], tA["request-headers"], tA["response-headers"]
   end if
end lhrxEnded

private command lhrxSendProgress pReq, pUrl, pID, pMsg, pTarget
   local tWord, tDone, tAll
   put lhrxStatusWord(pReq) into tWord
   if tWord is "uploading" then
      put cuInfo(pReq, "bytesUp") into tDone
      put max(0, cuInfo(pReq, "lengthUp")) into tAll
   else
      put cuInfo(pReq, "bytesDown") into tDone
      put max(0, cuInfo(pReq, "lengthDown")) into tAll
   end if
   dispatch pMsg to pTarget with pUrl, pID, tWord, tDone, tAll
end lhrxSendProgress

private command lhrxArmTick
   if sLhrxTicking is "true" then
      exit lhrxArmTick
   end if
   put "true" into sLhrxTicking
   send "lhrxTick" to me in kLhrxTickMs milliseconds
end lhrxArmTick

-- While an asynchronous request with a progress message runs, send it
-- every kLhrxTickMs milliseconds.
on lhrxTick
   local tID, tAny, tReq, tErr
   put "false" into sLhrxTicking
   put false into tAny
   repeat for each key tID in sLhrxReq
      put sLhrxReq[tID] into tReq
      if sLhrxProgress[tID] is not empty and cuInfo(tReq, "state") is 1 then
         put true into tAny
         try
            lhrxSendProgress tReq, sLhrxUrl[tID], tID, sLhrxProgress[tID], sLhrxTarget[tID]
         catch tErr
         end try
      end if
   end repeat
   if tAny then
      lhrxArmTick
   end if
end lhrxTick
