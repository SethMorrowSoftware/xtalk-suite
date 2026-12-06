# Getting started with jsxt

jsxt runs JavaScript inside a stack. This page is what to know before the
[API reference](api-reference.md).

## The conventions

- **A context is a number.** `jsContextCreate()` makes one JavaScript world and returns its
  number; every other handler takes it first. Two contexts share nothing. Close each with
  `jsContextClose` (in `closeStack`, say): nothing closes it for you.
- **A value comes back as text.** `jsEval`, `jsCall` and `jsGet` return a string as it is, a
  number or `true`/`false` in JavaScript's spelling, an object or an array as JSON, and empty
  for `undefined` and `null`. `jsResultType` names the kind, `jsResultJSON` gives any value
  as JSON, and `jsResultData` gives the bytes of a typed array.
- **Nothing throws.** A script that throws an error is an ordinary event: the call returns
  empty, `jsFailed(tJS)` is true and `jsLastError()` has the message. The one exception is a
  native library from a different release than the binding: the first call throws and names
  the ABI it needs.
- **Every parameter is typed.** A context must be a number: empty is an engine error at the
  call, before jsxt sees it. A closed context, or 0, is harmless.
- **A script can reach nothing but what you give it.** There are no files, sockets or
  processes in a context. Data goes in with `jsSet`, `jsSetJSON` and `jsSetData` or as
  `jsCall` arguments, and comes out as results and events.

## Running a script

```livecodescript
local tJS
put jsContextCreate() into tJS
put jsEval(tJS, "[3, 1, 2].sort().join(', ')") into field "out"   -- 1, 2, 3
put jsEval(tJS, "({when: new Date(0).toISOString()})") into tJSON
-- {"when":"1970-01-01T00:00:00.000Z"}
jsContextClose tJS
```

What a script defines stays in its context, so the next call can use it:

```livecodescript
get jsEval(tJS, "let count = 0; function bump() { return ++count }")
put jsEval(tJS, "bump()") && jsEval(tJS, "bump()")   -- 1 2
```

## When a script fails

```livecodescript
put jsEvalNamed(tJS, field "script", "my-script.js") into tValue
if jsFailed(tJS) then
   answer jsLastError() & return & jsErrorStack(tJS)
end if
```

`jsLastError()` is the error as JavaScript words it (`TypeError: x is not a function`), and
`jsErrorStack` lists where it was thrown, naming the source as you named it in `jsEvalNamed`.
Check `jsFailed` rather than "is the result empty": a script may rightly return an empty
string.

## Using a JavaScript library

Most libraries that do not need a browser page (date and number formatting, parsers,
validators, template engines, maths, text tools) ship as one file that defines a global.
Evaluate the file once, then call it:

```livecodescript
on openStack
   put jsContextCreate() into sJS
   get jsEvalNamed(sJS, url ("file:" & specialFolderPath("resources") & "/marked.min.js"), "marked.min.js")
   if jsFailed(sJS) then answer "The library did not load:" && jsLastError()
end openStack

function markdownToHTML pText
   return jsCall(sJS, "marked.parse", JsonExport(pText))
end markdownToHTML
```

**Pass values as arguments, never inside source.** `jsCall` takes its arguments as a JSON
array, so text with quotes, line breaks or `</script>` in it arrives as data. Building source
by gluing a user's text into it is how a typed apostrophe becomes a syntax error, or worse.
In OXT, `JsonExport` of a numerically keyed array gives a JSON array; for one argument a
one-element list does it. Without a JSON library, `jsSet` the text into a global and name
the global in the script.

A library published as an **ES module** (its source says `export`) is registered by name and
imported:

```livecodescript
get jsModuleAdd(sJS, "nanoid", url ("file:" & tFolder & "/nanoid.js"))
get jsEvalModule(sJS, "import { nanoid } from 'nanoid'; globalThis.nanoid = nanoid", "main.js")
put jsCall(sJS, "nanoid", empty) into tId
```

A library that expects a browser (`document`, `window`, `fetch`) or Node (`require`, `fs`)
will not find them: a context has the language, `console`, the timers and `xtalk.post`, and
nothing else.

## Arrays and JSON

An xTalk array crosses as JSON:

```livecodescript
get jsSetJSON(tJS, "orders", JsonExport(tOrders))
get jsEval(tJS, "orders.filter(o => o.total > 100).map(o => o.id)")
put JsonImport(jsResultJSON(tJS)) into tBigOrders
```

`jsResultJSON` is always JSON (a string keeps its quotes), which is what a JSON library
wants. `jsEval`'s own return value is for reading: it gives a string bare.

## Binary data

```livecodescript
get jsSetData(tJS, "bytes", url ("binfile:" & tPath))        -- a Uint8Array in the script
get jsEval(tJS, "bytes.reduce((sum, b) => sum + b, 0)")       -- a checksum
get jsEval(tJS, "bytes.slice(0, 16)")
put jsResultData(tJS) into tFirstSixteen                      -- bytes, not text
```

## Timers and promises

JavaScript's `setTimeout`, `setInterval` and promises are there, but a context only runs
when the stack calls into it. `jsPump` runs the timers that are due. Drive it from a handler
that sends itself again while there is something to wait for:

```livecodescript
on runAsync
   get jsEval(sJS, "fetchLater()")        -- returns a promise that needs a timer
   pumpJS
end runAsync

on pumpJS
   get jsPump(sJS)
   readEvents
   if jsPromisePending(sJS) then
      send "pumpJS" to me in 20 milliseconds
   else if jsFailed(sJS) then
      answer jsLastError()
   else
      put jsResultText(sJS) into field "answer"
   end if
end pumpJS
```

A promise that is already settled when the call returns gives its value at once: `jsEval`
of an async function that awaits nothing slow simply returns its result.

## Hearing from a script

A script cannot call a handler of the stack. It leaves messages, and the stack collects
them when it chooses:

```livecodescript
get jsEval(sJS, "console.log('starting'); xtalk.post('progress', {done: 3, of: 10})")
repeat while jsEventCount(sJS) > 0
   put jsNextEvent(sJS) into tEvent
   if tEvent["kind"] is "post" then
      dispatch "jsPosted" with tEvent["name"], tEvent["text"]
   else
      put tEvent["kind"] & ":" && tEvent["text"] & return after field "console"
   end if
end repeat
```

The kinds are `log`, `info`, `warn`, `error` and `debug` (the console), `post`
(`xtalk.post(name, value)`: `name` and the value as text or JSON), and `rejection` (an error
nobody caught, in a timer or a promise).

## The limits

| Limit | A new context | Change it with |
|---|---|---|
| Time for one call | 10 seconds | `jsSetTimeLimit` (0 = none) |
| Memory | 256 MB | `jsSetMemoryLimit` (0 = none) |
| Stack (recursion depth) | 256 KB; 32 KB on the web | `jsSetStackLimit` (not above 32 KB on the web) |
| Open contexts | 64 | fixed |
| Unread events | 100000, 64 MB | fixed |
| Waiting timers | 10000 | fixed |

Past any of them the script gets an error and the context goes on working. The time limit
is the one a script cannot catch. On the web a script may nest about 95 calls deep, against
some thousands elsewhere: a browser keeps WebAssembly's calls on its own stack, and that is
what runs out.

## Where it runs

The same on Windows, macOS, Linux, Android and the web once its libraries are built for
each; see the README's Status for what has actually run where. There is no JIT compiler in
QuickJS: it is quick to start and small (about 1.3 MB), and several times slower than a
browser's engine on heavy number work. It suits libraries and logic, not video codecs.
