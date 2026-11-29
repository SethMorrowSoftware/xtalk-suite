# The liburlHttpRequest calls

`src/liburlhttp.livecodescript` (stack `liburlHttp`) answers the three calls of LiveCode
Create Classic 11's LibURL HTTP Library (`com.livecode.library.liburlhttp`) by name, built
on curlxt. Put `curlHelpers` and then `liburlHttp` in use, and a script written for those
calls runs as written. In OXT-Beyond both are built in.

It was written from LiveCode Ltd's PUBLIC description of the library (its Create Classic 11
article introducing it, dated 2026-08-31) and from the public dictionary entry of its
forerunner, `fetchUrl` (docs.livecode.com, read 2026-11-29), whose seven callback parameters
it shares. No LiveCode code was seen or used. The library's own dictionary entries were not
found on docs.livecode.com, so where the article leaves something open, the table below says
so, and the behaviour there is our reading.

It does not touch libURL. `get url`, `put ... into url`, `post`, `load url` and every
`libURL*` call behave exactly as they did, whether this stack is in use or not.

## The calls

| Call | Kind | Source |
|---|---|---|
| `liburlHttpRequest pUrl[, pMethod[, pHeaders[, pBody[, pCallback[, pProgressCallback[, pSettings]]]]]]` | command | the article |
| `liburlHttpRequestAbort pRequestId` | command | the article |
| `liburlHttpRequestDestroyAll` | command | the article ("silently aborts all requests") |
| `liburlHttpVersion()` | function | ours, not LiveCode's: answers `1.0.0`, so a stack can tell this library from LiveCode's |

**Synchronous** (no `pCallback`): `it` is an array with the keys `status`, `status-code`,
`response`, `error-message`, `request-headers` and `response-headers`, and the result is
empty. When the request could not be sent at all (no URL, a setting it cannot use, a URL
curlxt refuses), the result is the reason, starting `liburlhttp:`, and `it` is empty. A
transfer that failed on the way (a refused connection, a timeout) is not an error in the
result: `it["status"]` says what happened, as the article's example expects.

**Asynchronous** (a `pCallback`): `it` is the request ID and the result is empty. The
callback is sent once to the object that made the request with seven parameters: `pUrl`,
`pRequestId`, `pStatus`, `pStatusCode`, `pResponse`, `pRequestHeaders`,
`pResponseHeaders`. The progress callback gets five: `pUrl`, `pRequestId`, `pStatus`,
`pBytesProcessed`, `pTotalBytes`, about four times a second while the request runs (in a
synchronous request too, between waits).

**Settings** honoured: `timeout`, `send-abort`, `upload-file`, `download-file`,
`is-binary`, `request-id`. Any other key is ignored, not refused.

## Where it may differ from LiveCode's

- **Status words.** `complete` is the article's: the transfer finished, whatever HTTP status
  came back (a 404 is `complete` with `status-code` 404). The others are ours: `error`,
  `timeout` and `aborted` when a request ends, `uploading` and `downloading` in a progress
  callback.
- **`timeout`** is in milliseconds (the whole request), as tsNet's and the engine's
  `socketTimeoutInterval` are. The article does not give the unit.
- **`send-abort`.** The article says only "control abort behaviour while sending". Our
  reading: by default an aborted request still sends its completion callback, once, with
  the status `aborted`; with `send-abort` false, `liburlHttpRequestAbort` is silent for that
  request.
- **`is-binary`.** Without it the response is decoded from UTF-8 and a text body is sent as
  UTF-8. With it, both are bytes, untouched.
- **`upload-file`** replaces `pBody`. With POST it is the POST body; with PUT it is the
  upload.
- **`download-file`** writes the response to the file; `response` is then empty.
- **Headers.** `pHeaders` is lines of `Name: value` (CRLF and blank lines tolerated) or an
  array of name to value. `request-headers` is those lines as sent; `response-headers` is
  the server's header lines, with no CR.
- **Request IDs** made by this library look like `liburlhttp-1`. A `request-id` still
  running is refused in the result; a finished one may be used again at once.
- **Redirects** are followed.
- **Error wording.** Every `liburlhttp:` message and `error-message` is our own words.
- **The target.** Where a script has no target (a server script run from the command
  line), the callbacks go to this card instead.

## Status

Verified statically + headless run over the native library
(`tools/check-script-vectors.py`), and on OXT-Beyond 0.2.7-rc.6's headless Linux server
engine (`tests/engine-selftest.lc`, 2026-11-29: a synchronous GET with `it` and the result,
a 404, a refused call, an asynchronous request with its seven-parameter callback and its
progress messages, `request-id`, an abort, and `liburlHttpRequestDestroyAll`). The IDE,
HyperXTalk, LiveCode Community 9, Windows, macOS and Android need an OXT pass.
