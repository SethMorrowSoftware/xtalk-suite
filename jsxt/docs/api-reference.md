# jsxt API reference

The 38 public handlers, from the doc blocks in `src/jsxt.lcb` (the IDE dictionary reads the
same blocks; `tools/build-api-reference.py` writes this file from them, and its `--check` is a
gate). Read [getting-started.md](getting-started.md) first: it has the conventions, the limits and
worked examples: loading a library, passing data, timers and events.

## The library

### `jsABIVersion`

`jsABIVersion() returns Integer`

Returns the ABI number of the native library that is loaded.

Returns: The ABI number; this binding needs 1.

### `jsLibraryVersion`

`jsLibraryVersion() returns String`

Returns the versions of the native library and of QuickJS-ng inside it.

Returns: Text such as "jsxt ABI 1; QuickJS-ng 0.18.0".

A good first call. It throws if the library on disk has a different ABI from this binding, which means the two come from different releases.

```
put jsLibraryVersion() into field "status"
```

### `jsLastError`

`jsLastError() returns String`

Returns why the last call failed.

Returns: The message of the error the last call met, or empty if it succeeded. For a script that threw, this is the error as JavaScript words it, such as "TypeError: x is not a function".

Every call that runs a script or sets a value clears the message first, so it is always about the most recent one. <jsFailed> asks the same question of one context, and <jsErrorStack> says where in the script the error was thrown.

```
get jsEval(tJS, field "script")
if jsLastError() is not empty then answer jsLastError()
```

## Contexts

### `jsContextCreate`

`jsContextCreate() returns Integer`

Makes a new JavaScript context.

Returns: The context, a whole number above 0, or 0 if one could not be made (64 can be open at once).

A context is one JavaScript world: its own global variables, its own functions, its own memory. Two contexts share nothing, so a library loaded into one cannot disturb another.

```
local sJS
on openStack
put jsContextCreate() into sJS
end openStack
```

### `jsContextClose`

`jsContextClose(in pContext as Integer) returns nothing`

Closes a JavaScript context and frees everything in it.

- pContext: A context from <jsContextCreate>.

Its globals, its timers, its unread events and its result are gone. Closing a context twice, or closing 0, does nothing.

```
jsContextClose sJS
```

### `jsContextIsValid`

`jsContextIsValid(in pContext as Integer) returns Boolean`

Tells whether a number is an open JavaScript context.

- pContext: A context from <jsContextCreate>.

Returns: True if it is open; false once it is closed, and for any number that never was one.

### `jsContextOpenCount`

`jsContextOpenCount() returns Integer`

Returns how many JavaScript contexts are open.

Returns: The number of contexts made and not yet closed.

Useful when a stack is closing: anything above 0 is a context somebody forgot to close.

## Limits

### `jsSetTimeLimit`

`jsSetTimeLimit(in pContext as Integer, in pMilliseconds as Integer) returns Boolean`

Sets how long one call into a context may run.

- pContext: A context from <jsContextCreate>.
- pMilliseconds: The limit in milliseconds, or 0 for no limit.

Returns: True, or false for a context that is not open or a negative limit.

A new context has a limit of 10000 (10 seconds). A script that runs past it is stopped where it is, the call fails, and <jsLastError> says so. The script cannot catch the stop, and the context can be used again afterwards.

```
get jsSetTimeLimit(tJS, 2000)
get jsEval(tJS, "while (true) {}")
-- two seconds later: jsFailed(tJS) is true
```

### `jsTimeLimit`

`jsTimeLimit(in pContext as Integer) returns Integer`

Returns how long one call into a context may run.

- pContext: A context from <jsContextCreate>.

Returns: The limit in milliseconds; 0 for no limit, and for a context that is not open.

### `jsSetMemoryLimit`

`jsSetMemoryLimit(in pContext as Integer, in pBytes as Number) returns Boolean`

Sets how much memory a context may hold.

- pContext: A context from <jsContextCreate>.
- pBytes: The limit in bytes, or 0 for no limit.

Returns: True, or false for a context that is not open or a negative limit.

A new context has a limit of 256 MB. A script that asks for more gets a JavaScript error ("out of memory"), which it may catch, and the context goes on. After such an error, and until the context is back under its limit, it may hold a little more than the limit (an eighth of it, and at least 256 KB), so that a script still has room to let go of what it holds.

```
get jsSetMemoryLimit(tJS, 64 * 1024 * 1024)
```

### `jsSetStackLimit`

`jsSetStackLimit(in pContext as Integer, in pBytes as Integer) returns Boolean`

Sets how deep a script in a context may recurse.

- pContext: A context from <jsContextCreate>.
- pBytes: The stack a script may use, in bytes: 32768 to 4194304 (to 524288 on Windows, whose programs have a smaller stack of their own).

Returns: True, or false for a context that is not open or a size out of range.

A new context has 262144 (256 KB), which is some thousands of nested calls. A function that calls itself without end gets a JavaScript error ("stack overflow") instead of crashing the program. Raise it only for a script that really recurses deeply: the stack is the program's own, and on Windows a program's main thread has 1 MB in all.

### `jsMemoryUsed`

`jsMemoryUsed(in pContext as Integer) returns Number`

Returns how much memory a context holds now.

- pContext: A context from <jsContextCreate>.

Returns: A number of bytes; 0 for a context that is not open.

### `jsCollectGarbage`

`jsCollectGarbage(in pContext as Integer) returns nothing`

Frees the memory a context no longer uses.

- pContext: A context from <jsContextCreate>.

The engine does this by itself as a script runs. Calling it is for a known quiet moment, such as after dropping a large value.

## Running a script

### `jsEval`

`jsEval(in pContext as Integer, in pCode as String) returns String`

Runs a script in a context and returns its value as text.

- pContext: A context from <jsContextCreate>.
- pCode: JavaScript source.

Returns: The value of the script's last expression: a string as it is; a number, true or false in JavaScript's spelling; an object or an array as JSON; empty for undefined, null and binary data. Empty too if the script threw: then <jsFailed> is true.

What the script defines stays in the context: its variables and functions are there for the next <jsEval> or <jsCall>. This is how a JavaScript library is loaded: evaluate its source once, then call it.

```
put jsEval(tJS, "6 * 7") into tAnswer -- 42
put jsEval(tJS, "({name: 'Ada', born: 1815})") into tJSON
-- {"name":"Ada","born":1815}
get jsEval(tJS, "function greet(who) { return 'Hello, ' + who }")
put jsCall(tJS, "greet", "[" & quote & "world" & quote & "]") into field "out"
```

### `jsEvalNamed`

`jsEvalNamed(in pContext as Integer, in pCode as String, in pName as String) returns String`

Runs a script under a name that its errors will show.

- pContext: A context from <jsContextCreate>.
- pCode: JavaScript source.
- pName: A name for the source, such as its file's name.

Returns: The script's value as text, as <jsEval> gives it.

The same as <jsEval>, except that an error's stack (<jsErrorStack>) names the source as pName and not by the default name. Worth it when several files are loaded into one context.

```
get jsEvalNamed(tJS, url ("file:" & tPath), "chart.js")
if jsFailed(tJS) then answer jsLastError() & return & jsErrorStack(tJS)
```

### `jsEvalModule`

`jsEvalModule(in pContext as Integer, in pCode as String, in pName as String) returns String`

Runs a script as a JavaScript module, which may import others.

- pContext: A context from <jsContextCreate>.
- pCode: JavaScript module source.
- pName: A name for the module, such as "main.js".

Returns: Empty: a module has no value. <jsFailed> tells whether it ran.

Module source may use import and export, and await at its top level. What it imports is found by name among the sources given to <jsModuleAdd>; there is no loading from disk or from the network.

```
get jsModuleAdd(tJS, "geometry", "export function area(r) { return Math.PI * r * r }")
get jsEvalModule(tJS, "import { area } from 'geometry'; globalThis.result = area(2)", "main.js")
put jsGet(tJS, "result") into field "area"
```

### `jsCall`

`jsCall(in pContext as Integer, in pFunction as String, in pArguments as String) returns String`

Calls a JavaScript function by name and returns its value as text.

- pContext: A context from <jsContextCreate>.
- pFunction: The function's name, or a dotted path to it such as "JSON.parse" or "app.model.save".
- pArguments: The arguments as a JSON array, such as [1, "two"]; empty for none.

Returns: The function's value as text, as <jsEval> gives it. Empty if the function threw, is not there or the arguments are not a JSON array: then <jsFailed> is true.

The safe way to pass values into a script: they travel as data, so text with quotes or line breaks in it needs no escaping into source. Build pArguments with a JSON library (JsonExport of a list, in OXT) or by hand for simple cases.

```
get jsEval(tJS, "function add(a, b) { return a + b }")
put jsCall(tJS, "add", "[2, 3]") into tSum -- 5
put jsCall(tJS, "Math.max", "[4, 9, 7]") into tMost -- 9
```

## The result

### `jsFailed`

`jsFailed(in pContext as Integer) returns Boolean`

Tells whether a context's last call ended in an error.

- pContext: A context from <jsContextCreate>.

Returns: True if the last script or function threw, was stopped by a limit, or could not be run; false if it gave a value.

The way to tell "the script returned an empty string" from "the script failed": both make <jsEval> return empty.

```
put jsEval(tJS, field "formula") into tValue
if jsFailed(tJS) then
put "Error: " & jsLastError() into field "status"
end if
```

### `jsResultType`

`jsResultType(in pContext as Integer) returns String`

Names the kind of value a context's last call gave.

- pContext: A context from <jsContextCreate>.

Returns: One of "undefined", "null", "boolean", "number", "string", "object", "array", "function", "data", "error", "bigint", "symbol" and "promise".

"data" is an ArrayBuffer, a typed array or a DataView (read its bytes with <jsResultData>). "promise" is a promise that has not settled yet (see <jsPump>). "error" is an Error object, thrown or returned: <jsFailed> tells which.

```
get jsEval(tJS, "[1, 2, 3]")
put jsResultType(tJS) -- array
```

### `jsResultText`

`jsResultText(in pContext as Integer) returns String`

Returns the value of a context's last call as text.

- pContext: A context from <jsContextCreate>.

Returns: What <jsEval>, <jsCall> or <jsGet> returned, or after a failure the error's message.

The result stays readable until the context's next call, so this reads it again without running anything. After <jsPump> has settled a promise, this is how its value is read.

### `jsResultJSON`

`jsResultJSON(in pContext as Integer) returns String`

Returns the value of a context's last call as JSON.

- pContext: A context from <jsContextCreate>.

Returns: JSON text; empty if the value has none (undefined, a function, an object that refers to itself).

<jsEval> returns a string as it is and an object as JSON, which reads well but cannot tell the string "[1,2]" from the array [1,2]. This is always JSON, so a JSON library turns it into the right xTalk value every time.

```
get jsEval(tJS, "'two words'")
put jsResultJSON(tJS) -- "two words", with its quotes
put JsonImport(jsResultJSON(tJS)) into tValue
```

### `jsResultData`

`jsResultData(in pContext as Integer) returns Data`

Returns the bytes of a context's last value, when it is binary data.

- pContext: A context from <jsContextCreate>.

Returns: The bytes of an ArrayBuffer, a typed array (its own part of its buffer) or a DataView; empty for any other value.

Binary data does not pass through text, so nothing is encoded or lost. <jsResultType> is "data" when there are bytes to read.

```
get jsSetData(tJS, "input", url ("binfile:" & tPath))
get jsEval(tJS, "input.map(b => 255 - b)")
put jsResultData(tJS) into url ("binfile:" & tPath & ".inverted")
```

### `jsErrorStack`

`jsErrorStack(in pContext as Integer) returns String`

Returns where in a script the last error was thrown.

- pContext: A context from <jsContextCreate>.

Returns: The error's stack: one line for each function that was running, innermost first, with the source's name and line. Empty if the last call did not fail, or threw something that was not an Error.

```
get jsEvalNamed(tJS, tSource, "report.js")
if jsFailed(tJS) then
put jsLastError() & return & jsErrorStack(tJS) into field "problem"
end if
```

## Globals

### `jsGet`

`jsGet(in pContext as Integer, in pName as String) returns String`

Reads a global variable of a context as text.

- pContext: A context from <jsContextCreate>.
- pName: The variable's name, or a dotted path such as "app.settings.theme".

Returns: Its value as text, as <jsEval> gives it; empty for a name that is not defined.

Reading runs no script, apart from a getter the script itself defined. A path through something that is not there fails (<jsFailed>); a name that is simply not defined is undefined, which reads as empty.

```
get jsEval(tJS, "var total = 0; for (const n of [1, 2, 3]) total += n")
put jsGet(tJS, "total") -- 6
```

### `jsSet`

`jsSet(in pContext as Integer, in pName as String, in pText as String) returns Boolean`

Sets a global variable of a context to a string.

- pContext: A context from <jsContextCreate>.
- pName: The variable's name.
- pText: The text it will hold.

Returns: True, or false for a context that is not open or an empty name.

The value arrives as a JavaScript string, whatever it looks like: jsSet tJS, "n", 5 makes the string "5". Use <jsSetNumber> for a number, <jsSetBoolean> for true or false, and <jsSetJSON> for an object or an array. Any text is safe: it is never read as source.

```
get jsSet(tJS, "userName", field "name")
put jsEval(tJS, "userName.toUpperCase()") into field "shout"
```

### `jsSetNumber`

`jsSetNumber(in pContext as Integer, in pName as String, in pNumber as Number) returns Boolean`

Sets a global variable of a context to a number.

- pContext: A context from <jsContextCreate>.
- pName: The variable's name.
- pNumber: The number it will hold.

Returns: True, or false for a context that is not open or an empty name.

### `jsSetBoolean`

`jsSetBoolean(in pContext as Integer, in pName as String, in pFlag as Boolean) returns Boolean`

Sets a global variable of a context to true or false.

- pContext: A context from <jsContextCreate>.
- pName: The variable's name.
- pFlag: True or false.

Returns: True, or false for a context that is not open or an empty name.

### `jsSetJSON`

`jsSetJSON(in pContext as Integer, in pName as String, in pJSON as String) returns Boolean`

Sets a global variable of a context from JSON text.

- pContext: A context from <jsContextCreate>.
- pName: The variable's name.
- pJSON: JSON text: an object, an array, a string, a number, true, false or null.

Returns: True; false if the text is not JSON (<jsLastError> says where), for a context that is not open or an empty name.

How an xTalk array becomes a JavaScript object: export it as JSON, set it here, and the script has the real thing.

```
get jsSetJSON(tJS, "rows", JsonExport(tRowsArray))
put jsEval(tJS, "rows.filter(r => r.paid).length") into field "paid"
```

### `jsSetData`

`jsSetData(in pContext as Integer, in pName as String, in pData as Data) returns Boolean`

Sets a global variable of a context to binary data.

- pContext: A context from <jsContextCreate>.
- pName: The variable's name.
- pData: The bytes it will hold.

Returns: True, or false for a context that is not open or an empty name.

The script sees a Uint8Array holding a copy of the bytes. Read binary results back with <jsResultData>.

```
get jsSetData(tJS, "file", url ("binfile:" & tPath))
put jsEval(tJS, "file.length") into tSize
```

## Modules

### `jsModuleAdd`

`jsModuleAdd(in pContext as Integer, in pName as String, in pSource as String) returns Boolean`

Gives a context the source of a module that scripts may import.

- pContext: A context from <jsContextCreate>.
- pName: The name scripts will import it by, such as "utils" or "./utils.js".
- pSource: The module's JavaScript source.

Returns: True; false if the name is empty or already taken in this context, or the context is not open.

A library published as an ES module (one whose source says export) is used this way. Nothing is compiled until a script imports the name, with an import statement in <jsEvalModule> or with import("name") anywhere, so a mistake in the source shows up there.

```
get jsModuleAdd(tJS, "utils", url ("file:" & tFolder & "/utils.mjs"))
get jsEvalModule(tJS, "import { tidy } from 'utils'; globalThis.tidy = tidy", "main.js")
put jsCall(tJS, "tidy", JsonExport(tList)) into tTidied
```

### `jsModuleCount`

`jsModuleCount(in pContext as Integer) returns Integer`

Returns how many module sources a context has been given.

- pContext: A context from <jsContextCreate>.

Returns: The number of modules added with <jsModuleAdd>.

## Timers and promises

### `jsPump`

`jsPump(in pContext as Integer) returns Integer`

Runs the timers of a context that are due.

- pContext: A context from <jsContextCreate>.

Returns: How many timers are still waiting; -1 for a context that is not open.

JavaScript's setTimeout and setInterval do not run by themselves: nothing in a context happens unless the stack calls into it. jsPump runs every timer whose time has come, in order, and then the promise work they made ready. Call it from a handler that sends itself again, as above; <jsTimerDelay> says how long the next one can wait.

```
on pumpJS
get jsPump(sJS)
repeat while jsEventCount(sJS) > 0
handleEvent jsNextEvent(sJS)
end repeat
if jsTimerCount(sJS) > 0 or jsPromisePending(sJS) then
send "pumpJS" to me in 20 milliseconds
end if
end pumpJS
```

### `jsTimerCount`

`jsTimerCount(in pContext as Integer) returns Integer`

Returns how many timers of a context are waiting.

- pContext: A context from <jsContextCreate>.

Returns: The number of setTimeout and setInterval timers not yet run or cleared.

### `jsTimerDelay`

`jsTimerDelay(in pContext as Integer) returns Integer`

Returns how long until a context's next timer is due.

- pContext: A context from <jsContextCreate>.

Returns: Milliseconds until the soonest timer should run (0 if one is due now), or -1 if none is waiting.

```
put jsTimerDelay(sJS) into tWait
if tWait >= 0 then send "pumpJS" to me in tWait milliseconds
```

### `jsPromisePending`

`jsPromisePending(in pContext as Integer) returns Boolean`

Tells whether a context's result is a promise that has not settled.

- pContext: A context from <jsContextCreate>.

Returns: True while the last call's value is a promise still waiting.

An async function, or anything else that returns a promise, may need timers to run before it has its answer. Keep calling <jsPump> until this is false, then read the result.

```
get jsEval(sJS, "new Promise(done => setTimeout(() => done('ready'), 500))")
-- jsPromisePending(sJS) is true; after half a second of pumping:
-- jsPromisePending(sJS) is false and jsResultText(sJS) is "ready"
```

## Events

### `jsEventCount`

`jsEventCount(in pContext as Integer) returns Integer`

Returns how many events of a context are waiting to be read.

- pContext: A context from <jsContextCreate>.

Returns: The number of console lines, posts and rejections not yet taken with <jsNextEvent>.

### `jsNextEvent`

`jsNextEvent(in pContext as Integer) returns Array`

Takes the oldest waiting event of a context.

- pContext: A context from <jsContextCreate>.

Returns: An array with the keys "kind", "name" and "text", or an empty array if no event is waiting.

A script talks to the stack through events, which wait in the context until the stack takes them:

```
repeat while jsEventCount(sJS) > 0
put jsNextEvent(sJS) into tEvent
switch tEvent["kind"]
case "post"
dispatch "jsPosted" with tEvent["name"], tEvent["text"]
break
case "error"
case "rejection"
put tEvent["text"] & return after field "problems"
break
default
put tEvent["text"] & return after field "console"
end switch
end repeat
```

### `jsEventsDropped`

`jsEventsDropped(in pContext as Integer) returns Number`

Returns how many events a context has lost.

- pContext: A context from <jsContextCreate>.

Returns: The number of console lines and rejections that were not kept because 100000 events were already waiting; 0 in a stack that reads its events.
