# OXT-ENGINE-NOTES.md - what the engine actually does

Every entry is a fact about the OpenXTalk engine that cost this project
something to learn: the symptom verbatim, what it broke, the rule, and the gate
(if any) that holds it. The suite's static gates cannot compile or run
`.livecodescript` or `.lcb`, so each stands in for a compiler; this file lists
what no stand-in predicted. (Since 2026-11-21 oscxt, midixt and artnetxt also
compile and run theirs in a real engine with no window, through each member's
`tools/run-lcb-tests.py` and `tools/run-lcs-tests.py`; what those runs see is
OBSERVED like any engine session's.) Entry NUMBERS are stable and cited
across the tree ("engine notes 5.3"): never renumber, merge or delete one; a
resolved entry stays as a stub (6.6).

## THE EVIDENCE RULE

Each entry carries a class, and the class is the point:

- **OBSERVED** - seen on a real engine, on a dated run.
- **INFERRED** - derived from an observed failure, not directly seen; weaker.
- **DOCUMENTED** - from the LiveCode/OXT reference (or engine source), never
  confirmed here. A claim, not a fact.
- **UNEVIDENCED** (added 2026-08-19) - a rule kept for HYGIENE, with no engine
  observation and no reference behind it.

**Do not promote an entry between classes without a dated run**; an unexecuted
line is not evidence in either direction. **Dates** are those of the COMMIT
that recorded an entry (UTC): the session behind 1.7, 5.3, 6.4, 6.5 and 6.7 ran
2026-08-18 20:54 to 2026-08-19 01:27 UTC, so one evening carries both dates.
6.8 is the exception, dated by the run.

## 1. Parsing and scope

### 1.1 A second `script "Name"` line inside an assembled script
**UNEVIDENCED** (filed OBSERVED 2026-08-17, then INFERRED; reclassified
2026-08-19). It was blamed for enet-lan-chat's
`Chunk: error in object expression` (a demo with its own `script "EnetLanChat"`
and an embedded `script "enetHelpers"`), which was really the argument spelling
(1.7, commit 61c14ea); the companion `sPolling` error was a duplicate
declaration (1.6, commit de91770). No dated run separates the two mechanisms.
**Rule:** exactly one `script "..."` line per script, as its first line; strip
it from every embedded part. It stands on structure alone: a script-name line
inside a fragment names a stack that is not there.
**Gate:** `tools/sync-demo-embeds.py` strips it (`strip_script_header`) and
asserts none survived.

### 1.2 Script-level declarations resolve by LEXICAL POSITION
**OBSERVED** on the folded-harness engine passes (the root record carries no
date, so none is asserted). `add pPassed to sPassed` in `stMergeCounted` died
with `add: error in source expression`: the handler sat about a thousand lines
ABOVE the `local` it read, so the name was undeclared there (2.1); 106 folded
declarations were below their first reader. Declared is not in scope.
**Rule:** a script-level `local`/`constant` sits above every handler that reads
it; generators hoist. **Gate:** `tools/check-suite-selftest.py`.

### 1.3 Constants must be literal, and declared before first use
**OBSERVED** (the 1.2 failure class). A forward-referenced constant evaluates
to nothing rather than erroring. **Gate:** `check_constants_before_use`, both
dialects.

### 1.4 Smart quotes fail compilation anywhere, including comments
**OBSERVED.** U+201C/201D/2018/2019 break the compile even inside a comment or
a string. ASCII `"` and `'` only. **Gate:** the static checker enforces zero.

### 1.5 A prefixed name whose full spelling IS a reserved token is the token
**OBSERVED.** `tExt` (a `t`-prefixed "extension") lowercases to `text`, the
keyword: it compiles and silently misbehaves. **Gate:** the `k`/`p`/`s`/`t`
shadow-trap check.

### 1.6 Two script-level declarations of one name is a HARD compile error
**OBSERVED 2026-08-18**, on `datachannel-dht-chat` once it was made
self-contained:

    stack "Untitled 1": compilation error at line 291 (local: name shadows
    another variable or constant) near "sPolling", char 1

The demo and the embedded `datachannel-helpers` each declared `local sPolling`
(two different flags), and the embed put both in one script. The counterpart
to 2.1: a missing declaration is silent, a duplicate stops the compile at paste
time.
**Rule:** when a script is assembled from more than one source (an embed, a
fold, a paste), the union of column-0 `local`/`constant` names must be unique.
Rename at the source; never merge two declarations.
**Gate:** `tools/sync-demo-embeds.py` refuses a colliding embed,
`tools/build-suite-selftest.py` prefixes every folded name, and
`tools/test-demo-embeds.py` pins the trailing-comment blind spot that let this
one reach an engine (`tools/check-cross-library-names.py` holds the library
corpus disjoint).

### 1.7 `the number of keys of X` does not parse
**OBSERVED 2026-08-18** (filed as `1.5b`, the number commit 61c14ea cites;
renumbered 2026-08-19). enet-lan-chat's once-a-second dashboard:

    Chunk: error in object expression
    Line: uiStatus "Hosting on port" && kEcPort && "-" && the number of keys of sPeers && "peer(s)", "ok"

`keys` is not a CHUNK, so the engine reads `keys of sPeers` as an OBJECT
expression and fails. Correct: `the number of lines of the keys of sPeers`.
Both spellings coexisted: the correct one in 15 files (three of them
engine-green harnesses), the broken one in 9 places across 3 demos no run had
reached. **Lesson:** two idioms for one job, one with evidence and one without,
are worth hunting for deliberately.
**Gate:** the unified `check-livecodescript.py` antipattern set,
fixture-tested in `tools/test-checker.py` against both spellings.

### 1.8 `the detailedFiles` is a misspelling: the property is `the detailed files`, two words
**Corrected 2026-11-25** (Bill Milby's report on the OpenXTalk forum, the
same day). This entry said that `the detailedFiles` failing to compile was a
LiveCode/OXT divergence. It is not: the spelling is wrong. The property is
`the detailed files` (two words), or `files(pFolder, "detailed")`;
`detailedFiles` is no keyword, so `the detailedFiles` is a "bad factor" on
LiveCode too (LiveCode 11 flags it in a script, by the reporter's account).
**OBSERVED 2026-11-25** on OXT-Beyond's Linux server engine
(9.7.1-BeyondEngine, x86-64), each line set as a handler's script with
`set the script`: `put the detailedFiles into x` was refused (`the result`
began `117,3,5`, 117 being "Expression: bad factor" in the engine's
parse-error list, then `301`, `166` and `165` lines), while
`put the detailed files into x`, `put files(tFolder, "detailed") into x`,
`put the long files into x` and `put the files into x` compiled and each
listed the folder's two files. OXT-Beyond's own scripts use
`the detailed files` (the IDE's `revidelibrary.8.livecodescript`, its
libURL, its diff library), and its test suite asserts both spellings
(`tests/lcs/core/files/folders.livecodescript`).
The original record (OBSERVED, undated: the family's living-gotcha log in
`onionxt/templates/CLAUDE.md` section 16, byte-identical in
`coinxt/templates/`, promoted here 2026-09-24) saw a real error; only its
cause was wrong.
**The names in the detailed list lose letters. OBSERVED 2026-12-24** on
OXT-Beyond 0.2.9's Linux engine: each name is written URL-encoded in the
system's own character set, so a letter it has none for is `%3F`, a "?" (a
Chinese name, an emoji, the euro sign), while plain `files(pFolder)` listed the
same names whole. The two lists came in the same order there. And
`files(<a file>, "detailed")` and `files(<a pattern>, "detailed")` answered
empty, so one file's size or date is not to be had this way.
**Rule:** take names from `files(pFolder)` and only sizes and dates from the
detailed list. Write `the detailed files` or `files(pFolder, "detailed")` when a
listing's sizes and dates are wanted; `the files` and `the folders` stay
fine. **Gate:** none (no tree file uses the one-word spelling in code).
**Does NOT mean:** that the tree's scripts must change: they list folders with
`the files` / `the folders` and fetch detail separately, which is correct, only
more work than it needs to be.

### 1.9 A bitwise call `bitAnd(x, y)`, or `^` inside a compound expression, is "double binary operator"
**OBSERVED, undated**: the family's living-gotcha log (`onionxt/templates/CLAUDE.md` section 16, byte-identical in `coinxt/templates/`), whose seed entries are "confirmed on-engine in the family" from before the suite existed; this tree has carried them since its assembly (327235a, 2026-08-07) and no run date survives, so none is asserted. Promoted here 2026-09-24; the call form was hit again as holde-em's H7
(`bitXor` threw at v0.4.1, in that repository's pre-fold passes, recorded in
`holde-em/CLAUDE.md`). `bitAnd` / `bitOr` / `bitXor` / `bitNot` are OPERATORS
in LiveCodeScript, so the function-call spelling reads as two operators in a
row; `2 ^ n` inside a larger expression drew the same "double binary operator"
(or "bad expression") on some parsers.
**Rule:** `x bitAnd y`; factor a power into its own statement or a `pow2(n)`
helper. **Gate:** the unified checker's check 13 refuses the two-argument call
form (fixture-tested in `tools/test-checker.py`); nothing gates `^`.
**Does NOT mean:** the OPERATOR form is fine and engine-passed across box2dxt,
nocloud, torrentxt and sodiumxt's examples (`a bitXor b`,
`tM bitAnd (bitNot 255)`); holde-em's no-bitwise-at-all rule is that member's
own law.
**2026-12-05, the call form OBSERVED and the `^` half not reproduced**, on
OXT-Beyond 0.2.7 and 0.2.8-dp.4 (their Linux x86-64 release archives' server
engines, both reporting 9.7.1-BeyondEngine build 25923): `put bitAnd(5, 3)` was
refused on both, `Expression: double binary operator (bitAnd)`; with n = 2,
`1 + 2 ^ n * 3` gave 13, `2^n + 2^(n+1)` 12, `(2 ^ n) - 1` 3 and `3 * 2 ^ n + 1`
13, each compiling. So the `^` half rests on the undated seed alone (which
parser drew it is not recorded); its rule costs nothing and stays as hygiene.

### 1.10 A larger chunk of a smaller one (`word ... of char ...`) does not compile: chunks go from small to large
(Title until 2026-12-05: "A chunk inside a chunk, with a sum for its start,
does not compile". The sum was not the cause; see the correction below.)
**OBSERVED 2026-11-21** on OXT-Beyond 0.2.7-rc.6's desktop engine
(9.7.1-OXT, Linux x86-64). In curlxt's desktop demo the line
`put word 1 to -1 of char tColon + 1 to -1 of tLine into tValue` made
`set the script` fail; `the result` began `37,3737,27,char` (error 37 at
line 3737, column 27, near `char`), and nothing in the 4,400-line script ran.
Written `word 1 to -1 of (char (tColon + 1) to -1 of tLine)` it compiled, and
the script ran.
**Rule:** when a chunk sits inside another chunk, parenthesize the inner one
and any bound of it that is a sum. Parenthesizing a computed bound is
harmless anywhere. **Gate:** none (the checker does not model chunk grammar);
an engine run is the judge.
**Does NOT mean:** that a single chunk with a computed end fails:
`char 1 to tAt - 1 of tRaw` compiled in the same script.
**Corrected 2026-12-05** on OXT-Beyond 0.2.7 and 0.2.8-dp.4 (their Linux x86-64
release archives' server engines, both reporting 9.7.1-BeyondEngine build
25923): the cause is the ORDER of the chunks, not the sum. `put word 1 to -1 of
char 6 to -1 of tLine into tV`, with no sum, was refused on both, `Chunk: bad
chunk order (must be small to large) (char)`, and so was the 2026-11-21 line;
`put char tColon + 1 to -1 of word 1 to -1 of tLine into tV`, a sum for its
start but a smaller chunk of a larger one, compiled and gave ` some value
here`. Inside one chunk expression the chunks go from the smallest to the
largest (`char` of `word` of `item` of `line`); the parenthesized form compiles
because the inner chunk is then a value, not part of the expression. The rule
above holds as written: the parentheses are what a larger chunk of a smaller
one needs, and a sum for a bound needs none of its own.

## 2. Evaluation

### 2.1 An undeclared name evaluates to the literal text of its own name
**OBSERVED**, repeatedly; the single most expensive behaviour in this file. No
error: `sPeers` becomes the string `"sPeers"`, and the failure surfaces far
downstream in someone else's clothes - as `add "cx1sPassed" to sPassed` ->
`error in source expression` (1.2), or as a digest compared against the string
`"cx1kBip39Mnemonic"` -> a tidy FAIL that reads like a real library defect.
**Does NOT mean** that a chunk or object error is evidence of an undeclared name:
1.7 fails identically on a declared array, and reading it as this sent the tree
after the wrong mechanism (1.1).
**Rule:** declare every name. **Gate:** several, including the
undeclared-constant and catch-variable checks.

### 2.2 The engine ignores ONE trailing delimiter when counting items
**OBSERVED 2026-08-10**, the single red line of that pass.
`the number of items of "m/"` is 1, so `cxHdDerivePath(tNode, "m/")` returned
the node unchanged instead of throwing: a fail-OPEN in a derivation path.
**Rule:** never infer "no trailing empty component" from an item count; check the string.

### 2.3 `itemDelimiter` is HANDLER-LOCAL, not global (Windows, Linux): an unrestored one misparses the rest of its own handler
**Settled for the itemDelimiter, OBSERVED 2026-09-24 (Windows) and 2026-09-25
(Linux); read the counterpoint and its settlements below first:** on both
engines the itemDelimiter is HANDLER-LOCAL in both directions (the
lineDelimiter was not probed on either, and macOS has not run the probe). The
rule stands; the original title's cross-handler claim does not, for the
itemDelimiter. **Retitled 2026-09-26:** until then this entry was titled
"`itemDelimiter` and `lineDelimiter` are global mutable state", the premise
the probe contradicted; the number is kept because the tree cites it. The
original entry follows as written (undated):
**OBSERVED** (several times, in shipped code). A handler that sets one and
returns without restoring it corrupts every later parse in unrelated code; the
symptom is always "item 1 returned the whole list". **Rule:** save, set,
restore, around the NARROWEST span that needs it.
**Counterpoint, DOCUMENTED (added 2026-09-24):** the LiveCode dictionary
(`docs/dictionary/property/itemDelimiter.lcdoc`, livecode `develop`) says the
opposite of this entry's title: `itemDelimiter` "is a local property", "reset
to comma when the current handler finishes executing", and "setting it in one
handler does not affect its value in other handlers it calls". This entry's
observations are undated and name no handler pair, so they may have been a
delimiter left set for the REST of one handler, which both readings agree is a
leak. Neither side has a dated run that separates them. box2dxt's harness v32
(`stTestCallerDelimiter`, 2026-09-24) prints both halves - whether a caller's
tab reaches a called handler, and whether a callee's comma leaks back - so its
first engine run settles it: record the answer here, and reclassify this entry
only then. The rule holds under both readings, which is why nothing changes
until it does.
**Settled for Windows, OBSERVED 2026-09-24** (the D-23 suite paste's first
run, box2dxt harness v32 folded in, 385/0; runbook section 8; a 64-bit OXT by
the maintainer's account; the same two lines again on 2026-09-25, and in both
Run alls of one launch on 2026-09-26, OXT 9.6.3 by that evening's preflight,
INFERRED for the paste): both halves printed the dictionary's answer. "a
caller's tab does NOT reach a called handler on Win32 (it saw comma)", and "a
Kit call left its caller's delimiter alone on Win32 (tab in, tab out)". So on
that engine an itemDelimiter set in one handler is invisible to the handlers
it calls and cannot leak back out of them: the (original) title's "global" is
WRONG there for the itemDelimiter. The probe
reads only `the itemDelimiter`; the lineDelimiter, which the dictionary
describes the same way, was not probed. This entry's undated observations
(platforms unknown) were most likely the leak that both readings share - a
delimiter left set for the rest of ONE handler, reaching a later parse in the
same handler. macOS has not run the probe (Linux has, below); the
dictionary's claim is platform-independent, so the expectation is the same
answer everywhere, not yet the evidence.
**Settled for Linux too, OBSERVED 2026-09-25** (the D-23 suite paste on a
Linux engine, box2dxt harness v32 folded in, 385/0; runbook section 8; 64-bit
Kubuntu 24.04 and "the latest" OXT by the maintainer's account, its version
not given): the same two lines, "a caller's tab does NOT reach a called
handler on Linux (it saw comma)" and "a Kit call left its caller's delimiter
alone on Linux (tab in, tab out)". Two platforms now read the dictionary's
answer for the itemDelimiter, both directions; the lineDelimiter is still
unprobed on any engine, and macOS has not run the probe. The same two lines
printed again on Linux on 2026-09-26 (the batch paste, on the 2026-09-25
machine by the maintainer's account; runbook section 8).
**What changes:** the reason, not the rule. Save, set, restore still guards
the rest of the handler that set the delimiter, which is where every
remaining hazard lives, and it costs nothing where it is redundant. What no
longer holds is "an unrestored delimiter corrupts its caller": nothing that
restores a delimiter is wrong for doing so, only the reason was.
**Re-worded across the tree 2026-09-26** (WORK-PLAN suite-wide #15, closed):
the member `CLAUDE.md` gotchas, the carried templates' gotcha 5
(`onionxt/templates/` and `coinxt/templates/`), coinxt's API and wallet docs,
the binding playbook, and the code comments that stated the premise as a fact
now give this answer and the true reason. Dated records (ledger rows,
changelogs, runbook section 8, the dated paragraphs above) keep what was
believed on their date. Three things stay on purpose. The lineDelimiter
claims: not probed, so still treated as global. Every save, set, restore in
code. And the family interpreter's GLOBAL model of both delimiters
(`coinxt/tools/lcs-interp.py`, twinned in nostrxt, which the headless
execution gates and `tools/check-suite-ui-boot.py` run on): it is stricter
than these engines for a leak (an unrestored set outlives the return there,
where a local model would forgive it), so it is what keeps the discipline
checkable headlessly, though only where a gate looks: a handler that sets
comma and drops its restore leaves comma behind, which a check for the
default cannot see (`stCancelPump`'s restore went unpinned that way until
the 2026-09-26 review gave it a hostile caller). It is BLIND to the
converse - a callee that relies on inheriting its caller's non-comma
delimiter parses as intended there and under comma on these engines (an
ad hoc cross-file scan on 2026-09-26, not a gate, found no direct call of
one under a literal non-comma delimiter) - and a hostile-caller vector run
under it proves a guard these engines make redundant. **Does NOT mean:** a handler may
leave a delimiter set and then parse something else itself.

### 2.4 Every number is an IEEE double, so integers are exact only to 2^53
**OBSERVED 2026-12-05** (runbook row P(a); DOCUMENTED until then, from
LiveCode's numeric model), on OXT-Beyond 0.2.7 and 0.2.8-dp.4 (their Linux
x86-64 release archives' desktop engines, run with `-ui`, both reporting
9.7.1-BeyondEngine build 25923), each line through `do` in a script-only stack:
`put 9007199254740993 + 0` printed `9007199254740992`, and `put
(9007199254740992 + 1 = 9007199254740992)` printed `true` (which 2.10's
tolerance would answer too: the first line is the rounding itself). An
accumulator is
exact while |v| <= 9007199254740992 and silently ROUNDS above: an 8-byte
`byteToNum` of 2^64-1 answers `1.8446744073709552e+19`, with no error and no
flag - the 2.1 class, a plausible wrong answer. Since 2026-09-08 the family
interpreter (`coinxt/tools/lcs-interp.py`, byte-identical in `nostrxt/tools/`)
REFUSES any integer past the exact range; before that it computed at Python's
arbitrary precision, looser than the engine.
**Rule:** never accumulate past 2^53. Split into bytes, hex or decimal digits
(coinxt's no-bignum discipline), and bound every wide decoder at its parse
site, because after the arithmetic nothing is left to detect - and decide
that bound on exact integers, not against a quotient: on 2026-09-24 an engine
let 2^53 + 1 through a quotient-form bound that IEEE arithmetic refuses (2.10).

### 2.5 `and` and `or` SHORT-CIRCUIT, on the engine and in the family interpreter
(Title until 2026-12-05: "`and` and `or` evaluate BOTH operands - there is no
short-circuit". Runbook row P(b) disproved it; see the first paragraph. Then,
for the rest of that day, until the interpreter was made to short-circuit
too: "`and` and `or` SHORT-CIRCUIT on the engine; the family interpreter
evaluates both operands".)
**OBSERVED 2026-12-05: the engine short-circuits.** Runbook row P(b), on
OXT-Beyond 0.2.7 and 0.2.8-dp.4 (their Linux x86-64 release archives' desktop
engines, run with `-ui`, both reporting 9.7.1-BeyondEngine build 25923), each
line through `do` in a script-only stack, with `x` holding `abc`: `put (x is
not an integer or x < 1)` printed `true`; `put (x is not an integer or x + 0 <
1)` printed `true` with no error, the runbook's REWRITE case; `put (x is an
integer and x + 0 < 1)` printed `false`; and `put (x + 0 < 1)` alone was an
engine error (394), so in the two before it the right operand was skipped, not
evaluated and forgiven. The same day, on both releases' server engines, `false
and f()` and `true or f()` did not call `f` (a global it adds 1 to stayed 0),
and `if X is a number and X + 0 > 1` with X = `abc` did not throw. That is what
the engine's source and dictionary said (the 2026-10-08 paragraph below), and
the old title and its DOCUMENTED class were wrong. **The family interpreter
short-circuits too, since the same day** (`p_and` and `p_or` in
`coinxt/tools/lcs-interp.py`, twinned in `nostrxt/tools/`; work plan 1.2 #35,
closed): once the left operand decides, the right one is passed over unread.
Until then it evaluated BOTH operands, so where a guard shared an expression
with what it guarded a headless gate threw where the engine does not, and an
operand's side effect ran there where the engine skips it. coinxt's tier-0
`check_interp_short_circuit` (`coinxt/tools/check-script-vectors.py`) pins
the new model, and every row of it that the old model failed is marked. One
divergence remains, named in the interpreter: a left operand that is a
REFUSED comparison (2.10, 2.11) decides nothing there, so the right one is run
to settle it, side effects and all, where the engine runs it only if the left
reads false (true, for `and`); a throw from it is refused, not answered. The
nested guard below is no longer needed by either, and the rule stays: it
costs nothing, and every nested site is right either way. The coinxt and
nostrxt sites below were found through the interpreter's model, not on an
engine. The record before 2026-12-05 follows.
**DOCUMENTED** for the rule itself (runbook row P(b) is the probe that would
promote or disprove it); the family interpreter models it (`p_or` evaluates the
right operand unconditionally) and coinxt had hit it at eight sites. A type
guard cannot share an expression with what it guards; the damage depends on the
second operand. A **COMPARISON** (`X < 1`, X non-numeric) silently folds to a
TEXT comparison and answers something (the interpreter refuses: stricter).
**ARITHMETIC** (`X + 0`) is a hard `error in source expression` (the 2.1 class,
OBSERVED): in a never-throw library, an uncaught error in the app. Found in
nostrxt on 2026-09-09 at three sites of the form
`if not nxIsDigits(X) or X + 0 <op> ...`, one (`nxJsonPathNode`) reachable from
relay bytes, so one malformed relay message was an uncaught throw; coinxt's
record has the same shape five times (trap 21 of `coinxt/CLAUDE.md` names the
guard predicates it uses now).
**Rule:** nest the guard: `if not guard(X) then refuse` as its own `if`, then
the arithmetic or comparison.
**2026-10-08: the engine's source and its dictionary say the opposite.** In
`livecode/livecode` at 4606a10 (BUILD_SHORT_VERSION 9.7.0-dp-1, the version
OXT's Linux preflight printed on 2026-09-26), `MCAnd::eval_ctxt` evaluates its
right operand only when the left is true, and `MCOr::eval_ctxt` only when it is
false (`engine/src/operator.cpp`, under the comment `CONDITIONAL EVALUATION`);
the same tree's dictionary entry for `and` (`docs/dictionary/operator/and.lcdoc`)
says LiveCode "uses what is known as short-circuit evaluation". Both are
DOCUMENTED, neither is a run, so row P(b) still decides; the source predicts its
last line prints `true`, the runbook's REWRITE case. The rule above stays
either way: it costs nothing, and the family interpreter evaluates both
operands, so a nested guard is what keeps a headless gate and the engine
agreeing. Two things already lean on the source's reading: box2dxt's Kit
guards a reused slice with `there is an image tName and the uB2kSig of image
tName is ...` (`b2kSheetEnsureIcon` and `b2kSheetEnsureFlip`, since
2026-10-06), which with persistence on throws on each frame's first slice if
`and` evaluates both operands (work plan box2dxt coding #12 nests it); and
box2dxt's `tools/check-platformer-levels.py` (2026-10-08) short-circuits as the
source does, so it cannot see that reliance.

### 2.6 `the number of <chunks> of X & Y` counts X alone - the target is a factor
**OBSERVED**, via a holde-em netplay assertion green on two engine runs:

    the number of lines of tOutboxTxt & "/" & char 1 to 3 of line 1 of tOutboxTxt

equals `"1/r!" & tab` in the suite paste on 2026-08-20 (Windows x86_64,
holde-em 543/0) and 2026-08-24 (584/0). The count binds to `tOutboxTxt` and the
rest is concatenated onto the number, the everyday
`put the number of lines of tList & " lines"`. It broke the model, not the
engine: the family interpreter bound the other way until 2026-09-11 (holde-em's
execution gate read `2` where the engine read `1/r!`); the September
"chunk-binding trap" rewrites in coinxt and nocloud were findings of that
model, harmless, and stay.
**Not settled:** arithmetic after the target (`the number of chars of X + 1`,
assumed to bind the same way) and the field-name form `field "x" & tKind`.

### 2.7 Array KEYS fold case: `tA["A"]` and `tA["a"]` are ONE element
**OBSERVED 2026-09-15**: archivext's member harness (`axSelfTest`) on the
user's OXT (platform and version not recorded; 357 passed, 2 failed, 0 skipped;
363/0/0 after the fixes; archivext left for its own repository on 2026-09-21,
the record stays here). The assertion

    axtCheck axJsonType(tDoc, "A") is "missing", "keys are case-sensitive"

against a document whose only key was `a` answered the `a` node:
`"A" is among the keys of tArray` is true and `tArray["A"]` reads it.
`the caseSensitive` (default false) governs array KEYS as well as `is` /
`contains` / `offset` (coinxt's disciplines record the comparison half). It
broke a JSON reader whose "keys looked up exactly" contract was false from the
day it shipped.
**Rule:** never use an array as an exact-string index. Keep the original keys
in a numbered list and compare byte-exact (nostrxt's `nxStrEqExact`), or fold
on purpose and say so where the array is declared. Numeric keys are unaffected.
**Gate:** the model, since 2026-09-24. The family interpreter
(`coinxt/tools/lcs-interp.py`, twinned in `nostrxt/`) folds keys too, so every
execution gate runs on this rule, pinned in tier 0 of coinxt's
`check-script-vectors.py`. Its two choices are the model's, not observations:
the FIRST spelling written is the one kept, and `the caseSensitive` is a LOCAL
property (the LiveCode dictionary's scope) governing keys only. A model gate
sees a collision only where a vector drives two spellings. riptide's LAN keys
were the concrete case: driven through the folded model on 2026-09-24, the
pre-fix demo dropped a draft from "phone" after one from "Phone" as a replay,
silently. The same day its demo re-keyed per-device state by the name's UTF-8
bytes in hex (`raLanDevKey`), a key no fold can merge, and `check-demo-boot`'s
`drive_lan_keys` drives both spellings. nocloud's QuickShare was the second, on
2026-09-25: its route tables were keyed by the text "METHOD /path", so
`GET /API/x` dispatched to the `/api/x` route (HTTP paths are case-sensitive).
It now keys by the hex of that text (`qsRouteKey`, `qsRootKey`), with the same
fix in torrentxt's `torrent-quickshare`, and `nocloud/tools/check-script-vectors.py`
drives the lookups through the folded keys (`nocloud/CLAUDE.md` gotcha 22).
Verified statically; needs an OXT pass.
**Does NOT mean:** `the keys of` still returns each key's ORIGINAL spelling, so
a scan over the keys is exact; only the subscript lookup folds.
**OBSERVED 2026-12-05** on OXT-Beyond 0.2.7 and 0.2.8-dp.4 (their Linux x86-64
release archives' server engines, both reporting 9.7.1-BeyondEngine build
25923): `put 1 into tArr["A"]` and then `put 2 into tArr["a"]` left one key;
with `set the caseSensitive to true` first, two. So the fold is `the
caseSensitive`'s, as above, and a handler that sets it true keeps both
spellings (its scope, the model's LOCAL, was not probed).

### 2.8 `textDecode(x, "UTF-8")` is LOSSY and does not throw
**OBSERVED 2026-08-15** (a suite paste, platform not recorded; commit
1d8a39b): riptide's phase 4-7 compute ran green except three checks that fed
malformed UTF-8 to a name parser. Six parsers guarded their decode with a
`try` commented "textDecode throws on malformed UTF-8"; it returned
replacement characters and a non-empty string instead, so every one of those
guards was inert and the three authenticated parsers would have handed back a
mangled name where they meant to refuse. Recorded as riptide's trap 4
(`riptide/CLAUDE.md` ("is LOSSY (OBSERVED 2026-08-15)")); promoted here
2026-09-24.
**OBSERVED 2026-12-24** on OXT-Beyond 0.2.9's Linux engine, byte by byte: an
invalid byte is DROPPED there, with no mark left (`FF 61` gives "a"), and two
forms UTF-8 forbids are ACCEPTED: an overlong one (`C0 AF` gives "/") and a lone
surrogate (`ED A0 80` gives 55296). So a guard against "..", "/" or a control
character has to look at the DECODED text.
**Rule:** validate by ROUND TRIP - decode, re-encode, require identical bytes
(riptide's `rsBytesAreUtf8`); keep an inner `try` only for an engine that does
throw. **Gate:** none static; riptide's harness feeds the malformed vectors.
**Does NOT mean:** valid UTF-8 round-trips exactly; only the refusal is
missing.

### 2.9 `binaryDecode` returns a COUNT, not the decoded value
**OBSERVED, undated**: the family's living-gotcha log (`onionxt/templates/CLAUDE.md` section 16, byte-identical in `coinxt/templates/`), whose seed entries are "confirmed on-engine in the family" from before the suite existed; this tree has carried them since its assembly (327235a, 2026-08-07) and no run date survives, so none is asserted. Promoted here 2026-09-24. `binaryDecode(...)` "returned" a number where
the decoded bytes were expected: it FILLS its output variables and returns how
many it filled (`binaryEncode` is the function that returns data).
**Rule:** `get binaryDecode("H*", pData, tHex)`, then read `tHex`. **Gate:**
none.
**Does NOT mean:** `binaryEncode` returns its result like any function.

### 2.10 A comparison of two nearly-equal numbers is not decided the IEEE way: a bound checked against a QUOTIENT lets the value through
**OBSERVED 2026-09-24** (Windows, the D-23 suite paste's first run; runbook
section 8): riptide's `rsReadBEu64` refused a u64 past 2^53 with
`if tHi > (9007199254740992 - tLo) / 4294967296 then return empty`. For the
first unrepresentable value, 2^53 + 1 (`tHi` = 2097152, `tLo` = 1), IEEE
double arithmetic answers `2097152 > 2097151.99999999976716935...` TRUE, and
so did the family interpreter, so every headless gate was green. On the engine
the record PARSED, and the harness check "a seq of 2^53 + 1 is REFUSED (the
first unrepresentable value)" went red while its neighbours (2^53 itself
parses, and comes back exact; an all-ones u64 is refused) passed. The two
operands differ by about 2.3e-10: 1.1e-16 of their size.
**OBSERVED 2026-09-24, the second run (a fresh stack, the paste regenerated at
21aaa61): the comparison treats nearly-equal numbers as equal.** The fixed harness prints
four probes that pure IEEE answers `true,true,true,true`, and the engine read
`true,false,false,false`: `1 + 1e-7 > 1` true, but `1 + 2^-51 > 1` false,
`2097152 > (2^53 - 1) / 2^32` false (the old bound itself) and
`1 + 23 * 2^-52 > 1 + 22 * 2^-52` false. The three that read false compare exact
doubles, so it is how the engine decides a comparison, not its arithmetic.
That reading fitted three families of rule (a relative tolerance, an absolute
one, a decimal round trip), and nostrxt's "since excludes older events"
(`1700000000 < 1700000001`, green in the same run) capped a relative one below
5.9e-10.
**OBSERVED 2026-09-24, the third run (10:10 PM local, a fresh stack, the paste
as regenerated at b34f7b0): the tolerance is RELATIVE, between 8 and 16
DBL_EPSILON.** The harness's second probe line read `true,false,16,16`:
`1e-10 > 0` true (no absolute tolerance of that size), `2^30 + 2^-21 > 2^30`
false (two ulps, 2 DBL_EPSILON of their size, called equal), and the smallest
step the engine tells apart is 16 ulps both at 1 and at 8, where an ulp is 8
times larger: 1 + 8 ulps compares equal to 1, 1 + 16 ulps does not, and the
step scales with the size. Only the relative family predicted that reading (an
absolute rule reads `false,true,K,K/8`, a decimal round trip
`true,false,K,K/8`).
**DOCUMENTED 2026-09-25, from the engine source**, which names the constant
inside that bracket: `engine/src/exec-logic.cpp` (`MCLogicIsEqualTo`,
`MCLogicCompareTo`; byte-identical in OXT's own tree,
github.com/OpenXTalk-org/OpenXTalk-Community-DPE `master`, and in livecode
`develop-9.6`) calls two unequal numbers EQUAL when
`|a - b| / min(|a|, |b|) < MC_EPSILON`, or, when the smaller magnitude is
itself below MC_EPSILON, when `|a - b| < MC_EPSILON`; `engine/src/sysdefs.h`
defines `MC_EPSILON` as `DBL_EPSILON * 10.0` (about 2.2e-15) in both trees.
That rule reproduces all eight readings of the two probe lines and the first
run's accept. It governs every numeric `=`, `is`, `<>`, `is not`, `<`, `<=`,
`>` and `>=` whenever both operands convert to numbers, number-like TEXT
included (2.11). The maintainer's binary was not inspected, so the 10 was the
source's until the Linux and Windows runs below read it off an engine.
**OBSERVED 2026-09-25, on Linux and then on Windows (the D-23 suite paste, the
first two recorded readings of the harness's third probe line; runbook section
8; both a 64-bit OXT by the maintainer's account, Linux on Kubuntu 24.04 with
"the latest" OXT, the Windows OXT build not stated): the constant is 10
DBL_EPSILON, to the digit.** On Linux the first two probe lines read exactly as
on 2026-09-24's Windows runs (`true,false,false,false` and `true,false,16,16`),
and the third read `true,true,false,true,false,true,true,false`, the engine
source's predicted reading item for item (exact IEEE comparison would read
items 3 to 8 `true,true,true,true,false,false`). The Windows run the same day
printed all three lines character for character the same:
- items 7-8: `450359962737050 is 450359962737051` true, and
  `450359962737049 is 450359962737050` false. Under the source's form (the gap
  over the SMALLER operand), the constant lies above 1 / 450359962737050 and at
  most 1 / 450359962737049, that is between 10 - 8.9e-15 and 10 + 1.3e-14
  DBL_EPSILON; 10 DBL_EPSILON is 1 / 450359962737049.6, between the two. A
  constant of 9 DBL_EPSILON reads the pair `false,false`, and one of 11 or 16
  reads `true,true`;
- items 5-6: `2^49 < 2^49 + 1` false (1 apart is 8 DBL_EPSILON of their size:
  equal) and `2^48 < 2^48 + 1` true (16 DBL_EPSILON: told apart);
- items 3-4: `1e-15 > 0` false and `1e-14 > 0` true, the absolute branch near
  zero, its threshold between the two (the source's is 2.2e-15);
- items 1-2 read how text becomes a number (2.11).
So on both platforms the rule's shape (relative above the near-zero branch,
absolute within it) and its constant are OBSERVED at every point the three
lines probe; between those points, and for the comparison operators no line
uses, the rule stays the source's (DOCUMENTED) and what follows from it
INFERRED (below). On Windows the 2026-09-24 runs had bracketed the relative
tolerance between 8 and 16 DBL_EPSILON, and until the third line ran there
the 10 was INFERRED from the source and from Linux; it is now read off that
engine too. macOS has not run any probe line.
**What follows** (INFERRED from the rule, bar the two points marked, which the
third probe line read directly on Linux and on Windows):
- Two INTEGERS one apart compare EQUAL from N = 450,359,962,737,050 (2^52 / 10,
  about 2^48.7; OBSERVED on both at that N and one below it, and at 2^49 and
  2^48), and d apart from about d x 4.5e14; below that every integer
  comparison is exact. Nothing the tree compares honestly lives up there
  (millisecond clocks sit near 1.7e12; satoshi amounts blur within a few sats
  only past 4.5 million BTC; riptide's seqs start at 0 or at the seconds), but
  a wire integer an attacker picks can (riptide/CLAUDE.md trap 9).
- Near zero the tolerance is absolute: anything within 2.2e-15 of 0 equals 0
  (OBSERVED on Linux and Windows: 1e-15 equals 0, 1e-14 does not).
- A verdict that rests on a sub-integer gap fails at ANY size. coinxt's wallet
  decoders bounded their accumulators as riptide did
  (`tValue > (9007199254740992 - tByte) / 256`): a margin of 0.0039 at 3.5e13,
  safe from an absolute tolerance, and under the relative rule the engine has,
  exactly as broken as riptide's.
**Rule:** decide a bound with exact INTEGERS that differ by at least 1 at a
modest magnitude (below 2^48 at the very least) - compare the two u32 halves,
or the leading bytes - and never against a quotient, a product past 2^53, or
any value whose verdict hangs on a sub-integer difference. A wide integer that
must be ORDERED exactly (a seq, an amount past 4.5e14) is compared on its
halves too. A bound that only works in exact arithmetic is a bound the engine
may not enforce. Both sites were rewritten that way on 2026-09-24: riptide's
refused 2^53 + 1 on the engine in the second run, and again on Linux and on
Windows on 2026-09-25; coinxt's (the wallet, which the paste does not carry) is
verified statically; needs an OXT pass. **OBSERVED 2026-09-26, on Linux** (the
batch paste, on the 2026-09-25 machine by the maintainer's account; runbook
section 8): the three probe lines printed character for character as on
2026-09-25, riptide still refused 2^53 + 1, and riptide 0.13.0's order on the
halves ran for the first time: its "wire integers ordered exactly
(`rsSeqCompare`)" section, 17 lines, all green, among them 2^53 - 1 above
2^53 - 2 and 450359962737051 above 450359962737050 (pairs this rule calls
equal: the second OBSERVED by the third probe line's item 7, the first
INFERRED from the rule), its empty answer for 2^53 on either side, and its
refusals of a negative, a fraction, a non-number and an empty operand. The
demo's LAN checks that use it are not in the paste: verified statically;
needs an OXT pass.
**Gate:** riptide's harness checks the u64 bound from both sides (2^53 parses,
2^53 + 1 is refused), which is how an engine run caught it, and prints the
three probe lines above. Headlessly, since 2026-09-25 the family interpreter
(`coinxt/tools/lcs-interp.py`, twinned in nostrxt, and riptide's runner over
it) REFUSES (`Indistinct`, which no script `try` can catch) any comparison
whose OPERATOR this rule answers differently from IEEE: it refuses, it does not
emulate, and it answers every other comparison as before, riptide's old bound
at the valid 2^53 - 1 included (`>` is false both ways there), and so is a
refused comparison inside an `and` / `or` whose other operand settles the
answer (2.11's Gate says why). Tier 0 of `coinxt/tools/check-script-vectors.py`
holds it to all sixteen readings of the three probe lines (Windows 2026-09-24;
Linux and Windows 2026-09-25): it answers the five the engine read as the
interpreter used to, and refuses the eleven it read otherwise. Two gates also
replay the bounds under the ENGINE'S RULE and two candidates the probes ruled
out, kept as margin (an absolute 1e-6 tolerance, a 15-significant-digit round
trip): `riptide/tools/check-script-vectors.py` (tiers 1c and 1d, plus a static
scan refusing a library comparison against a quotient),
`riptide/tools/check-demo-boot.py` (`drive_seq_order`: the demo's own replay
guards and head watermarks near 2^53, under the engine's rule) and
`coinxt/tools/check-wallet-vectors.py` (tier 4). Each model is first proven to
reproduce the engine's accept through the old line, and the engine's rule to
read the fourteen recorded numeric probe answers (the first two lines, and the
third line's items 3 to 8; its items 1-2 are 2.11's text parse) while each
margin model misreads one. Their plain-interpreter legs expect the refusal
wherever the engine read a probe, or would decide a seeded old line,
differently from IEEE, and where a fixture must show what IEEE answered (the
reason no headless gate saw a defect) IEEE is replayed as one more model. They
settle the rewritten bounds' LOGIC. MEASURED over every execution gate twice
(a census of the interpreter's one refusal door, `_refuse`): the day the
refusal landed, over that day's tree, and again on 2026-09-26 over the tree
that merged it with the day's batch and the 2026-09-25 records (every gate in
the run-gates.sh lists of coinxt, nostrxt, riptide, nocloud, holde-em and
torrentxt and the suite's two board-boot gates, the door logging and raising
exactly as the interpreter does). No comparison in the tree's shipped script
falls inside the tolerance: every refusal either run logged was a fixture that
asks for it, or a seeded old line or planted mutant a fixture runs on purpose
(coinxt/CLAUDE.md trap 20 has the list).
**Does NOT mean:** integer arithmetic below 2^53 is inexact (it is exact:
2.4), or that comparing small integers is unreliable. A verdict that rests on
a difference below 10 DBL_EPSILON of the operands is, and for two integers one
apart that begins at 4.5e14.

### 2.11 `is` compares two number-like TEXTS as numbers, so hex digests and tokens can compare equal when their bytes differ
**DOCUMENTED 2026-09-25, from the engine source; two of its claims OBSERVED
the same day on Linux and on Windows (below), the rest still DOCUMENTED.**
**Six more forms read on Linux, OBSERVED 2026-09-26** (the fourth probe line,
"Read on Linux" below): the readings are OBSERVED; that they make the `inf`
and `nan` words and a hex float numbers there is INFERRED, item by item
below, and free text meets them (INFERRED: the free-text paragraph below).
**Read on Windows the same evening, OBSERVED 2026-09-26, item for item as on
Linux** ("Read on Windows" below); macOS has not read them.
`MCLogicIsEqualTo` and `MCLogicCompareTo` (`engine/src/exec-logic.cpp`, the
code 2.10 cites) first try to turn BOTH operands into numbers, and when both
turn, compare them as numbers by 2.10's rule; only otherwise do they compare
text. Text becomes a number through `MCU_strtor8`
(`libfoundation/src/foundation-typeconvert.cpp`): an integer parse, then C
`strtod` over up to 384 characters, with no range check. So:
- `"1e5" is "100000"` and `"0012" is "12"` are true;
- any two texts that overflow a double are both +inf, so `"1e999" is "2e999"`
  is true;
- `set the caseSensitive to true` changes none of this: case matters only on
  the text path, which two number-like operands never reach. Data values go
  through the same parse.
**OBSERVED 2026-09-25, on Linux and then on Windows** (the D-23 suite paste,
both a 64-bit OXT by the maintainer's account; runbook section 8): riptide's
third probe line read `"1e999" is "2e999"` TRUE and `"1e5" is "100000"` TRUE
on both, where the text path answers false for both. So two texts that
overflow a double compare equal, and exponent-form text compares as a number.
Nothing else here has run: `"0012" is "12"`, a leading `+` or whitespace, the
`inf` and `nan` spellings, the 384-character limit and the `caseSensitive`
claim stay DOCUMENTED, and macOS has not run the line.
**A fourth probe line exists, its reading OWED (2026-09-26, work plan
suite-wide #22).** riptide's harness now prints, beside the three, one
diagnostic line of six items, each read inside its own `try`: the six forms
the family interpreter refuses as unsure (the "Gate, headless" paragraph
below), one per form. `"0x10" is "16"` (a hexadecimal integer, which
`MCU_strtol` reads in base 16); `"inf" is "1e999"` and `"nan" is "nan"` (the
C99 `strtod` words; the two NaN texts are built separately, because
`MCLogicIsEqualTo` answers true for two references to ONE value before it
reads either); `numToCodepoint(160) & "3"` against 3 (a NO-BREAK SPACE at the
edge, handed to `MCU_strtor8` as its native byte, 0xA0 on Windows and on
Linux, where C `isspace` decides); a 385-character run, 375 zeros and then
4294967296, against 4294967296; and `"0x1.8" is "1.5"` (a C99 hex float). The
source, read 2026-09-26 (libfoundation's `foundation-typeconvert.cpp` and
`foundation.h`, and `exec-logic.cpp`, identical in OXT's tree and in livecode
`develop-9.6`), decides two of them: the first is TRUE, and the fifth FALSE,
because `integer_t` is `int32_t` in both branches of `foundation.h`'s
`__32_BIT__` test, so the integer parse overflows and 385 characters is past
R8L, which leaves text. The other four are the C library's, not the source's
(a C99 library in the "C" locale would answer true, false, false, true), so
the line prints the prediction `true,?,?,?,false,?` beside its reading, and
Windows and Linux may read them differently. The work plan's row named
`"0x.8" is "0.5"` and a run against itself; the interpreter answers the first
(false: `MCU_strtor8` makes a `0x` with no hex digit after it text before
`strtod` runs), and the second reads true under every reading, so the line
reads their refused siblings. No engine has run the line: every form above
stays DOCUMENTED until a run is recorded (the runbook's S1 item 1 asks for
the line verbatim).
**Read on Linux, OBSERVED 2026-09-26** (the batch paste, the line's first
engine run; runbook section 8; the 2026-09-25 machine, 64-bit Kubuntu 24.04
with "the latest" OXT, by the maintainer's account, the OXT version not
given, nor whether it was the 2026-09-25 build; the day's preflight, reported
later with a second run, printed OXT 9.7.0-dp-1, INFERRED for this one). The
line printed, verbatim after its colon, `true,true,false,false,false,true`,
against the prediction `true,?,?,?,false,?`; no item threw. A second run of the same paste that day
(5:11 PM by the Kit's clock, presumably on the same machine: not stated;
its launch's on-open Run all and only one, by the maintainer's account)
printed the line identically: a repeat on one machine and one C library, not
a second platform. Item by item:
1. `"0x10" is "16"` TRUE, as the source predicts. OBSERVED. That
   `MCU_strtol`'s base-16 branch read it is the source's path (DOCUMENTED),
   not something this reading shows: a C99 `strtod` reads "0x10" as 16 too,
   so the item cannot tell the two apart. (The base-16 branch's missing
   overflow check, a long `0x` run wrapping to its low 32 bits, stays
   DOCUMENTED.)
2. `"inf" is "1e999"` TRUE. OBSERVED. The text path answers false, so "inf"
   became a number equal to the +inf that "1e999" overflows to: the C
   library's `strtod` reads the word (INFERRED from the source; the only
   reading under which it answers true).
3. `"nan" is "nan"`, two texts built apart, FALSE. OBSERVED. The text path
   answers true for identical texts, so both became numbers, and the number
   is NaN, which is unequal to everything, itself included (INFERRED: the
   only reading under which the source answers false). Two separately held
   texts "nan" are NOT `is` each other. The source's shortcut for two
   references to ONE value (true before either is read) is DOCUMENTED, not
   probed.
4. NBSP & "3" against 3 FALSE. OBSERVED. A number would have been 3, so the
   text stayed text: on Linux a NO-BREAK SPACE at the edge is not skipped
   (INFERRED: C `isspace` in the engine's locale says byte 0xA0 is no space,
   the byte the source hands over, DOCUMENTED).
5. The 385-character run against 4294967296 FALSE, as the source predicts.
   OBSERVED. A number would have been 4294967296, so no 64-bit integer parse
   held the run (INFERRED: `integer_t` is 32 bits on this build, as
   `foundation.h` says), and it stayed text (INFERRED from the source: the
   decimal integer parse gives up on overflow rather than wrapping, and 385
   characters is past R8L; a parse that wrapped to 0 would also read false).
   That the limit sits at exactly 384 stays DOCUMENTED: no line reads a
   384-character run.
6. `"0x1.8" is "1.5"` TRUE. OBSERVED. The text path answers false, so
   `strtod` read the C99 hex float as 1.5 (INFERRED from the source: the
   only reading under which it answers true).
So on Linux items 1 and 5 read as the engine source decides them, and items
2, 3, 4 and 6 read as a C99 `strtod` in a locale where 0xA0 is no space
(true, false, false, true, the prediction for the "C" locale). The first
three probe lines printed character for character as on 2026-09-25.
**Read on Windows, OBSERVED 2026-09-26** (the same batch paste by its version
lines, run twice in one launch on a fresh stack: the on-open Run all, 7:24 PM
by the Kit's clock, and a second one, 7:28 PM; on the Windows machine of
2026-09-24 and 2026-09-25; all of that by the maintainer's account; runbook
section 8). The same evening's Windows preflight printed `engine version:
9.6.3`, `processor: x86_64` and `systemVersion: NT 10.0` (INFERRED for the
paste runs: whether they shared its launch is not stated). Both runs printed
the line `true,true,false,false,false,true`, the Linux reading item for item;
no item threw. So all six forms now have a reading on two engines, and the
two agree. Items 1 and 5, which the engine source decides, read as it
predicts. Items 2, 3, 4 and 6 are the ones the C library under the engine
decides (`strtod` for "inf", "nan" and the hex float, `isspace` in the
engine's locale for the NO-BREAK SPACE), and the Windows engine's C runtime
(presumably MSVC's; which runtime that OXT build links was not read) on OXT
9.6.3 and Linux's (glibc, INFERRED from the distribution) on 9.7.0-dp-1
answer all four alike: as a C99 `strtod` in a locale where 0xA0 is no space.
The readings are OBSERVED; each cause stays INFERRED, as on Linux. Not shown:
macOS (which has not read the line), a 32-bit engine, another locale, and
every other spelling (below). The first three probe lines printed as on
2026-09-25 again. Other spellings of the same words are INFERRED from C99's
`strtod` grammar (DOCUMENTED there, not probed here): "INF", "Infinity" and
"+inf" in any case are +inf, "-inf" is -inf, "NaN", "NAN" and "nan(...)" are
NaN, and "0x1p4" is 16.
**Free text meets the same parse** (INFERRED from the readings above and from
this note's source reading; not observed at any site). A comparison reads its
operands, not where they came from, so a name, label, tag, JSON key, route
segment or device name that a person typed or a wire carried is number-like
whenever its spelling is: "nan" in any case never `is` another "nan" held
apart from it (so `is not` answers true, and a lookup or dedupe by `is`
misses a "nan" that arrived apart from the one it holds), "inf" is "1e999"
and "Infinity", a hex number is its value ("0x1.8" is "1.5", "0x10" is
"16"), and the exponent and leading-zero forms above join them ("1e5" is
"100000", OBSERVED 2026-09-25). Only a comparison where BOTH sides can be
number-like is at risk: against a text no number parse accepts ("id", "/",
any other word) it takes the text path. Work plan suite-wide #26 sweeps the
tree for such compares. One site, riptide-social's draft change detection,
took a letter on both sides on 2026-09-26 (its boot gate edits a draft from
12 to 0012, 100000 to 1e5 and inf to Infinity): verified statically +
headless; needs an OXT pass. A ROUND TRIP compares a text with its own
re-encoding, so a text reading nan fails it whatever its bytes: riptide's
UTF-8 validity check (`rsBytesAreUtf8`, restated in riptide-social's
`raProfileLine`) refused every valid draft, name or post spelled nan until
2026-09-27, when it took a letter on both sides (INFERRED from the Linux
reading; verified statically; needs an OXT pass). nostrxt's NIP-44 unpad
has the same shape, open under suite-wide #26.
**Rule, free text:** compare user-typed or wire text as TEXT: a letter on
both sides, never `i` or `n` in either case (any text can follow the prefix,
and "an", "nf" or "nfinity" after it spell the two words), with
`set the caseSensitive to true` where case matters, or byte for byte.
holde-em's `heTSame` ("t" & each side) and nocloud's `qsSameText` ("s", then
hex) are two such helpers in the tree.
**Gate:** no static check sees free text (check 23, below, is a name rule
for hex). The family interpreter REFUSES each of the line's six comparisons
(the "Gate, headless" paragraph below), and in general a bare comparison
whose answer turns on these readings: two spellings of one value ("inf"
against "Infinity", "0x1.8" against "1.5", "1e5" against "100000") and a
"nan" against any number-like text, its own spelling included. It ANSWERS
identical text other than a NaN ("inf" is "inf" is true under every
reading), so a vector stops a bare site only when it pairs different
spellings, or brings a "nan". That holds until work plan suite-wide #22
teaches it the readings; the line itself is a printed diagnostic, never a
check, so a different reading on another engine prints, it does not fail.
**Does NOT mean:** that macOS reads the same (its C library has not been
read; Linux and Windows agree, above), that such text is unsafe everywhere
(an array key keeps the raw text, and `switch` matches its cases as text,
both below), or that one value
compared with ITSELF answers false (the source's shortcut, above, answers
true first; not probed).
holde-em's `heHexEq` pins, green in the same runs, name bare `is`'s answer only
in their labels ("bare is: equal on the engine") and assert the helper's, so
they observe the fix, not this parse.
A lowercase hex string is number-like when it is all digits, or digits, one
`e`, digits. Among random 64-character digests that is rare (about 1 in 10^12),
but a value an ATTACKER chooses can be number-like on purpose, and a digest
whose preimage the attacker grinds needs about 2^41 tries. coinxt met the idea
first as a hazard, never as a failure: its "discipline 3" moved the
Base58Check checksum off `is` ("has not been observed to collide on this
surface") and its harness compares hex with `("h" & pA) is ("h" & pB)`.
**What it put at risk, and the fixes** (a read-only sweep, 2026-09-25; the
costs computed, not demonstrated). holde-em's audit compared a seed commitment
that came off the wire with `is not` against the hash of the revealed seed, so
a dealer who committed a number-like value and held seeds whose hashes were
number-like too passed the audit with whichever seed it liked; its chain-head
checks had the same shape. quickshare's capability gate
(`if tTok is not sCwToken`, 32 hex characters, in nocloud and in torrentxt's
torrent-quickshare) admitted `/1e999/` on the one share in about 1.2 million
whose token overflows, and datachannel-dht-chat's 8-hex answer nonces
overflowed about 1 time in 120 each. All were fixed the same day: holde-em
(v0.25.4, harness 46) compares every hex identifier through `heHexEq` (40
sites; its 64-zero genesis head had compared equal to "0"), and the other two
prefix a letter at the comparison. holde-em's half first ran on an engine on
2026-09-25 (the suite paste on Linux, then on Windows: its `heHexEq` and
near-integer pins green at v0.25.5 / harness 47, 751/0/5 both times). The
quickshare and dht-chat fixes, which the paste does not carry: verified
statically; needs an OXT pass.
The same parse makes INDEX aliases, and an array key keeps the raw text:
holde-em checked a wire position as a NUMBER but stored and counted it under
its raw spelling, so "03", "3.0", "+3", " 3" and "3e0" were position 3 to the
check and five new positions to the count, and a dealer could fake "every
commitment is in" and grind its own seed after the others'. The interpreter
reads the first three forms as numbers too, so that half was visible
headlessly; the rest is inferred from `MCU_strtol` and `strtod`. v0.25.5
(harness 47, 2026-09-25) accepts only canonical digit text for every wire
index (`heCanonIdx`), keys and compares by it, walks its counts over the
hand's own range, and binds every per-hand wire to the open hand. Its harness
pins (`heCanonIdx` refusing every alias of 3, the alias and stale-wire attacks
of section 15, the walked counts) ran green on an engine on 2026-09-25 (the
same two runs, Linux and Windows); on a live wire between machines the fix is
verified statically; needs an OXT pass (runbook row 18).
**Rule:** never compare a hex digest, a token, a key or any identifier with
bare `is`, `is not`, `=` or `<>`. Prefix a letter to both sides (no number
parse accepts `h1e5`; not `0x`, which starts a base-16 number, and `n` or `i`
only before hex, since `"n" & "an"` spells NaN, which equals nothing, itself
included, and `"i" & "nf"` spells +inf: both read from the source above,
not observed; on Linux and on Windows on 2026-09-26 the fourth probe line
above read a "nan" built as `"n"` then `"an"` unequal to another "nan",
and "inf" equal to "1e999", OBSERVED on both, that the two are NaN and
+inf INFERRED), adding
`set the caseSensitive to true` where case is
part of the value (hex digits are not: `heHexEq` lowercases both sides), or
compare byte by byte (coinxt's `cxCompareBytes`, nostrxt's `nxCtEqualHex`).
riptide's "compare kinds by BYTE, never `is`" is the same rule, met from the
case side.
**Gate:** the family checker's check 23 (2026-09-25, byte-identical in every
member; fixtures in `tools/test-checker.py`, among them every OLD and NEW line
of the two fix commits, generated from git and re-extracted whenever the
history is present). It refuses a bare `is`, `is not`, `=`, `<>`, `<`, `<=`,
`>` or `>=` when ONE operand is hex-shaped by name (a name ending `Hex`,
`Token`, `Tok`, `Nonce`, `Commit`, `Digest`, `Hash`, `Pub`, `Pubkey`,
`PublicKey`, `SecretKey` or `Txid`, a literal array key named that way, an
element of an array named that way, a call ending in `Hex`) and the other is
not `empty`, a literal, a constant or a number; the ordering operators are in
because `MCLogicCompareTo` takes the same number path, so a hex sort key
orders some pairs as numbers and the rest as text. One hex-shaped side is
enough: 11 of holde-em's 40 fixed comparisons had a plain-named partner, and
a both-sides rule passes all of them. The suffix list was measured over the
tree. `Key`, `Id`, `Sig` and `Handle` stayed out because nearly every site
they add names no hex (cache, route and tab keys, JSON-RPC and icon ids, FFI
integer handles), though `Key` and `Handle` add a few that do, riptide's
head-key check `tEventKey is not tHandle` first: those are known misses.
`Target` reads under equality only, where it is riptide's 40-hex DHT target,
because under the ordering operators it is box2dxt's numeric set-point; a
call ending in `Target` (`rsImmutableTarget`) counts there too. A chunk is
judged by its container whatever its index (`char -8 to -1 of tHash`, `char
tOff + 1 to tOff + 64 of tData`), and the prefix that keeps a side on the
text path must be a letter no number STARTS with: `"0x" & tHex` is a base-16
number (`MCU_strtol`, which checks no overflow at that base, so a 64-hex
digest wraps to its low 32 bits and two digests agreeing there compare
equal), so the check refuses it. Those three came from the same day's
adversarial review, each with a planted mutant it kills.
Its first run found sites the read-only sweep had missed, and the ones
outside files other work was changing that day were fixed the same way:
quickshare's edit-session gate in nocloud and in torrent-quickshare (on a
session whose 48-hex token overflows, an `x-edit-token: 1e999` header would
have passed the WRITE gate), datachannel-dht-chat's DHT key filter,
torrentxt's own-key, info-hash and cross-library key checks, riptide-social's
own-key and info-hash checks, and harness asserts in five members' harnesses
and in the suite's core and closing pass; `Target` then found riptide-social's
await-slot routing, zero-target tests and prekey content-address check, and
three riptide harness asserts. Verified statically; needs an OXT pass. The
sites in holde-em's harness, riptide's library (its content-address checks
among them) and the coinxt wallet waited for the work then changing those
files, and took the same fix on 2026-09-26 (holde-em's and riptide's when
that work was integrated, 57ce37d); 26 of the wallet's 27 went through `cwSameHex` and
`cwHexCompare` on 2026-09-26 (the 27th compared two version NUMBERS: a false
positive, renamed). The same day a sweep by hand of every bare comparison in
coinxt's wallet, its wallet-core and its demo found 15 more that no name rule
sees, and they went through `cwSameHex` too: plain-named scripts, keys and
transactions (PSBT signing's three scriptPubKey checks, BIP-322's key check,
PSBT combining's unsigned transactions, two txid tests in the wallet) and
number-like literals and a 64-zero constant (below). So every hex compare in
those three files at which two different hex values can meet goes through the
two helpers; what stays bare compares a chunk of hex whose width a length
check fixes (in one DER parser, the even length its one caller passes) with
a literal no other hex of that width equals ("02", "5120"). A review's sweep
by value origin the same day found this note's `0x` form in the tree:
coinxt's library harness asserted four Ethereum addresses (`"0x"` and 40
hex) with bare `is`, which by this parse compares two addresses by their low
32 bits and never by the EIP-55 casing, and the 32-zero BIP-39 entropy, which
any run of zeros equals; they compare as text now, and coinxt's
`check-selftest-vectors.py` refuses a bare comparison there of a literal or
constant this parse may read as a number (the 0x reading stays DOCUMENTED).
coinxt's `check-wallet-vectors.py` tier 5 carries this parse as a model (a
port of `MCU_strtol` / `MCU_strtor8`, the base-16 `0x` form included) that
fails each of those fixes undone (verified statically; needs an OXT pass).
It is a NAME heuristic: it narrows the class and cannot
close it. A hex value in a plain-named variable passes (riptide's
`tComputed is not tExpected`, the blob content-address check, did until it
was prefixed by hand on 2026-09-26, and its two handle ORDERS, `rsRoomId`'s
`tA <= tB` and `rsDmSessionKeys`' `tMine < tTheirs` and `tMine is tTheirs`,
until riptide 0.14.0 moved them to a byte compare the same day: two
number-like handles ordered as numbers, and "1e0...0" and "0...01" were one
handle; verified statically; needs an OXT pass; and riptide-social's
outbound DM match, an event's `infoHashV1` against `rsInboxId(...)`, until
2026-09-27, verified statically + headless; needs an OXT pass); so does every
caller of a helper that compares its arguments with bare `is` (holde-em's
`heTAssert` did until 2026-09-26, when v0.25.6 moved it to `heTSame`); and so does a
NUMBER-LIKE literal, exempt with every literal: the wallet's script-type
tests compared `char 1 to 4 of tHex is "0014"` until 2026-09-26, and by this
note's parse "14e0" is "0014" (INFERRED, not observed), as "01e0" is the
segwit marker "0001" its transaction decoder tested for, as riptide's 40-zero
`kRsZeroTarget` and holde-em's 64-zero genesis head are "0", and as the
wallet's 64-zero `kCwScalarZero` was any scalar spelled "0e" and digits. What a name
cannot see, an execution can: the family interpreter (below) refuses every
such comparison a gate actually RUNS. riptide's harness prints
`"1e999" is "2e999"` and `"1e5" is "100000"` in its third probe line
(2026-09-25), which read the parse on Linux and on Windows the same day
(above): a printed diagnostic, not a check, so a different reading on another
engine would print, not fail.
**Gate, headless: the family interpreter** (`coinxt/tools/lcs-interp.py`,
twinned in nostrxt, and riptide's runner over it), since 2026-09-25. Until then
its `_eq` treated only `-?\d+(\.\d+)?` as a number, so it read every
exponent-form pair as text, while its `<` family, `is a number` and arithmetic
read text through Python's `float()`, which reads MORE than `strtod` ("1_000",
digits outside ASCII); no headless gate saw this class. It now carries a port
of `MCU_strtor8` (`_read_text`) and applies 2.10's policy: where its own
reading and the engine's give the same ANSWER it answers as before, and where
they part, or where this note does not establish the form at all (a
hexadecimal integer, which `MCU_strtol` reads in base 16 with no overflow
check; `inf`, `nan` and hex floats, which only a C99 `strtod` reads; a
non-ASCII edge character, a space or not by encoding and locale; a run past
384 characters that only a 64-bit integer parse would hold), it REFUSES
(`Indistinct`, citing this note) rather than re-answer the engine's way or
guess. So `"1e5" is "100000"` stops a headless run instead of answering false,
and `"1e5" > 99999` still answers true. Two of those unsure forms the source
read of 2026-09-26 (the fourth probe line's paragraph above) now decides: a
hexadecimal integer small enough for `integer_t` (`"0x10"` is 16), and the
long run, which is text because `integer_t` is 32 bits on every build; the
interpreter refuses both until work plan suite-wide #22 teaches it. The
2026-09-25 reading also gave two smaller findings from the source, both now
refused where they move an answer: `<>` is the engine's `is not`, which never
turns an EMPTY operand into a number (the interpreter read it as 0, so
`empty <> 0` answered false where the engine answers true), and a Boolean is
never a number to a comparison. `switch`
matches its cases as TEXT (`MCKeywordsExecSwitch`), and riptide's runner, which
matched them through `is`, does too now. Held by coinxt's
`check-script-vectors.py` tier 0 (a table of forms, and riptide's third probe
line as the engine READ it on Linux and on Windows, item for item the
source's prediction: the interpreter refuses items 1, 2, 3, 5 and 7 and
answers 4, 6 and 8 as the engine did), nostrxt's tier 0 and riptide's
runner-model tier; riptide's `check-script-vectors.py` tier 1e holds the
fourth probe line's shape and the interpreter's refusal of each of its six
items (2026-09-26), the rows to change once an engine has read them and the
interpreter is taught. Since the Linux reading (2026-09-26) it also holds that
reading as recorded data, twice: its items 1 and 5 against the prediction the
line prints, and all six against the reading quoted in riptide's ledger row of
that run, so a corrupted C-library item in either copy fails the gate (seeded
flips of each item prove it); the Windows reading of the same evening is held
beside it under its own (platform, date) key, both copies again, and the
seeds corrupt every key, not the first alone; the refusal rows stand until
the interpreter is taught. The first census (the day it landed) found no shipped
comparison of number-like TEXT anywhere, and three in the wallet boot of an
EMPTY operand against a number, which the engine's orderings read as 0
(`MCLogicCompareTo` converts empty; the source) and riptide's runner then
ordered as text. Two sat inside an `and` that is false either way (`X is an
integer and X >= 0`); the third, wallet-core's `cwSatToBtc` (`if tSat < 0`
over an empty amount), printed "-0.00000000" through the runner where an
engine prints "0.00000000". The runner now orders empty as 0 against a
number, as the interpreter's own `<` family already did, and a refused
comparison inside `and` / `or` is held back and dropped where the other
operand settles the answer (2.5: both operands are evaluated, and each gives
a Boolean), raised where nothing does. The second census (2026-09-26, 2.10's
Gate) found none in shipped script either; the one refusal of number-like
text outside the fixtures that ask for it was nocloud's planted bare-`is`
`qsSameText` mutant at `"1e2" is "100"`, which ended its gate in a traceback
before the row that names it printed, so that gate now fails a refused call BY
NAME, on a row of its own (its first version handed the refusal back as text,
which the row that expects `false` read as false: a script whose only fault
was a refused comparison passed the gate green until review, 2026-09-26; the
gate's mutation drive now carries that script). holde-em's harness
pins the genesis head against "0", which both readings agree on.

### 2.12 `is an integer` is exact, `X is trunc(X)` is not: a whole-number test written as a comparison lets a near-integer through
**DOCUMENTED** (the engine source, read 2026-09-25 by the work that fixed
coinxt's and holde-em's sites), with one point **OBSERVED 2026-09-25** on
Linux and on Windows (64-bit, the suite paste; runbook section 8): holde-em's
harness line "legal: a near-integer raise (57.0000000000001) rejected" PASSED
through `is not an integer`. The old `is trunc(X)` form has not run on an
engine. [Corrected 2026-09-26, the sentence above kept as written: the form
HAS run, on whole values only, in coinxt's old bech32 guard
(`tIndex is not trunc(tIndex)`, in the pastes of 2026-09-24 and 2026-09-25,
whose coin-selftest encodes through it and refused a data value of 32
green). What no engine has run is the form against a NEAR-integer, the case
this note is about.]
**OBSERVED again 2026-09-26, on Linux** (the batch paste, on the 2026-09-25
machine by the maintainer's account; runbook section 8): coinxt's three new
"fail-closed regressions" lines, the first engine run of
`cxBech32EncodeValues`' `is an integer` guard (written 2026-09-25). "bech32 refuses
a value one ulp above 3" (3.0000000000000004) and "bech32 refuses a value
within 2.2e-15 below zero" (-0.000000000000001) PASSED, each asserting the
refusal's own message, so the exact test said no to both (for the second,
INFERRED: the range test after it shares that message, but by 2.10's
near-zero branch, OBSERVED at 1e-15 > 0, it cannot call -1e-15 below 0). And
"and 3e0, a spelling the engine calls whole, encodes exactly as 3" PASSED:
`"3e0" is an integer` is TRUE on the engine, and the encoder read "3e0" as 3
(its whole string equal to 3's). So the exact test's yes to a spelling that
is not canonical digits is OBSERVED for one form; "1e20", "3.0", "+3",
" 3", "0x1F" and "1e999" (the Rule below) stay DOCUMENTED. A second run of
that paste the same day (5:11 PM, presumably on the same machine: not
stated; its launch's on-open Run all, by the maintainer's account) passed
the three lines again, a repeat on one machine. **On Windows too, OBSERVED
2026-09-26** (the same batch paste, both Run alls of one launch on the
machine of 2026-09-24 and 2026-09-25, by the maintainer's account; OXT 9.6.3
by that evening's preflight, INFERRED for the paste; runbook section 8): the
three lines PASSED in both runs, each refusal asserting its own message, so on
that engine too the exact test refused both near-integers (for the second,
INFERRED as on Linux: the range test shares the message, and 2.10's near-zero
branch, OBSERVED on Windows on 2026-09-25, cannot call -1e-15 below 0) and
said yes to "3e0". The old form against a near-integer stays unrun (the
correction above).
`is a number` and `is an integer` (exec-math.cpp, `MCMathEvalIsANumber`,
`MCMathEvalIsAnInteger`) convert the operand as 2.11 describes
(`MCU_strtor8` for text) and then ask a plain C `d == floor(d)`: no
tolerance, and false for empty. `X is trunc(X)` goes through the comparison
of 2.10 instead, so a value within 10 DBL_EPSILON of a whole number IS that
number: by the rule, holde-em's `heBetApply` let a wager of
"57.0000000000001" into shared state, and coinxt's `cxBech32EncodeValues`
let `3.0000000000000004` and `-0.000000000000001` through as 5-bit values
(INFERRED from the source; not observed). What such a value becomes next is
not a refusal either: a computed chunk index is converted by rounding (the
source rounds half away from zero, so most likely the neighbouring integer),
where the family interpreter answers an EMPTY chunk for `char 0.999999999999999`.
Both sites and their neighbours now ask `is an integer`: holde-em's since
v0.25.4 (the line above), coinxt's since 2026-09-25 (`coinxt/CLAUDE.md`;
verified statically; needs an OXT pass; its library site, the bech32 guard,
has since run on Linux and on Windows, 2026-09-26, above, while the
wallet's and coinxt-demo's sites have not).
**Rule:** test for a whole number with `is an integer`, never
`is trunc(X)`, and as its own `if` ahead of a range test (a nested test is
right whether or not `or` short-circuits, 2.5, which it does on the engine and,
since 2026-12-05, in the family interpreter; whether `trunc` of a non-number
throws on the engine is unrecorded). When the value is headed
for arithmetic, settle it as TEXT first (digits only, a bounded count): the
exact test still says yes to "1e20", "3.0", "+3", " 3", "0x1F" and "1e999".
**Gate:** no static check. The family interpreter models both exactly as the
source reads (`_is_numeric` in `coinxt/tools/lcs-interp.py`) and REFUSES a
comparison the 2.10 tolerance decides, so an execution gate that drives a
near-integer through `is trunc(X)` stops there; coinxt's
`check-wallet-vectors.py` tier 4 replays the old bech32 line under the
engine's rule and lets both values through.
**Does NOT mean:** `trunc` is wrong, or that `is an integer` bounds a value:
2^60 and +inf are integers to it, and 2.4's 2^53 limit is a separate test.

### 2.13 `numToByte` WRAPS modulo 256, and a fraction is ROUNDED or TRUNCATED by where it came from
**OBSERVED 2026-11-21** (Linux x86_64, the standalone engine of OXT-Beyond
0.2.7-rc.6, "9.7.1-OXT"; `byteToNum(numToByte(x))`). Out of range WRAPS, with
no error and no flag: 256 gives 0, 257 gives 1, 300 gives 44, -1 gives 255. A
value just past the top of the byte becomes the BOTTOM of it. A fraction is
made whole first, and HOW depends on what holds it:

- ROUNDED half away from zero: a literal written in the call
  (`numToByte(255.6)` is byte 0, `numToByte(127.5)` is 128), a computed value
  (`2556 / 10` gives 0, `255 / 2` gives 128) and text never read as a number
  before (`item 1 of "255.6,x"` gives 0; "1.6" gives 2).
- TRUNCATED toward zero: a variable or parameter holding a number WRITTEN as a
  literal (`put 255.6 into tN` then `numToByte(tN)` gives 255; 127.5 gives
  127; a handler's `pLevel` when its caller wrote 255.6 gives 255).

The same conversion feeds every built-in that takes a whole number:
`numToChar` of a variable holding the literal 66.6 is code 66, of the literal
itself 67. And reading TEXT as a whole number rewrites what it reads as
afterwards: with `tN` set to `item 1 of "255.6,x"`, after `numToByte(tN)` the
expression `tN + 0` is 256, while `tN` still shows 255.6.
**Why (DOCUMENTED, OXT-Beyond's engine source):** a numeric literal is parsed
once and its text keeps the number it read (`scriptpt.cpp`, the `ST_NUM` case:
`MCStringSetNumericValue`). Text that carries such a number converts to an
integer by a C cast, which truncates (`exec.cpp`,
`MCExecTypeConvertStringToNumber`: `(integer_t)t_real_value`); every other path
rounds (`MCExecTypeConvertNumbers` and `MCNumberFetchAsInteger`: `+ 0.5`), and
the text path that rounds stores the ROUNDED integer back as the text's number
(`MCStringSetNumericValue(p_from, (double)t_value)`), which arithmetic then
reads. `numToByte` itself is a cast to a byte (`exec-strings.cpp`,
`MCStringsEvalNumToByte`), hence the wrap.
**Cost:** ShowControl's `scArtnetOneChannel` built a DMX level with a bare
`numToByte(pLevel)`: a level of 256, or a computed one just under it (a
fader's `thumbPosition` times 2.55 landing on 255.6), sent level 0, so a
light at full went dark; and a level's fraction rounded or not by how its
caller had written it. artnetxt's helpers round and clamp first, and are held
to it for each kind of value by `artnetxt/tests/lcs/helpers_test.livecodescript`.
**Rule:** make the number whole and in range yourself before any built-in that
takes one: `numToByte(max(0, min(255, round(x))))`. `round` is arithmetic: it
reads the fraction exactly from any source and rounds half away from zero
(`round(127.5)` is 128, `round(-0.5)` is -1), and a whole number converts the
same way down every path.
**Gate:** none static. `artnetxt/tests/lcs/engine_notes_test.livecodescript`
pins every observation above in the engine, so an engine that changes any of
them fails that member's run until this entry is updated.
**Does NOT mean:** LCB's `the byte with code` behaves the same. It neither
rounds nor wraps: 255.6 TRUNCATES to 255 (6.15), and 256 THROWS ("overflow in
byte operation"), as does -1 ("error exporting foreign '<type:
__builtin__.uint>' value: numeric overflow") - OBSERVED under lc-run the same
day.

### 2.14 `urlDecode` answers BYTES and `urlEncode` writes the system's own: neither speaks UTF-8
**OBSERVED 2026-12-24** on OXT-Beyond 0.2.9 (engine `9.7.1-BeyondEngine` build
25923) on Linux: `urlDecode("%C3%BC")` is two chars, not a u with an umlaut;
`urlEncode` of that letter is `%FC`, its byte in the system's character set, and
of a Chinese one `%3F`, a question mark. Every browser and every other server
means UTF-8 by the same text. nocloud's file server decoded a request with
`urlDecode` alone and had never found a file with an umlaut in its name; its
headless gate said it did, because the family interpreter's `urlDecode` decoded
UTF-8 as well (corrected the same day in `riptide/tools/check-demo-boot.py`).
**Rule:** `textDecode(urlDecode(x), "UTF-8")` and `urlEncode(textEncode(x,
"UTF-8"))`, then judge the decoded text (2.8). For a path, write "%20" for a
space oneself: `urlEncode` writes "+". **Gate:** none static; nocloud's
`tools/test-script-vectors.py` seeds the defect.
**Does NOT mean:** `urlDecode` is wrong for a form whose text is plain ASCII.

### 2.15 A char can be several codepoints, and `codepointToNum` throws on it; `charToNum` answers 63 for a letter the system has none for
**OBSERVED 2026-12-24** on the engine of 2.14: `codepointToNum("e" &
numToCodepoint(769))` throws (that text is ONE char, two codepoints), and
`charToNum` of a Chinese letter is 63, the "?". So a filter that keeps chars of
32 to 126 by `charToNum` keeps every letter it was meant to drop, and one that
walks a stranger's text by char and asks `codepointToNum` can be made to throw.
**Rule:** `repeat for each codepoint` and `codepointToNum`. **Gate:** none; the
family interpreter throws where the engine does since that day.
**Does NOT mean:** `charToNum` is wrong for text known to be ASCII.

## 3. Control flow

### 3.1 `repeat with i = A to B step N` can run once more, with `i` past B
(Title until 2026-11-25: "does not honour the step". The step IS honoured;
what goes wrong is the last pass. See the correction below.)
**OBSERVED** by an operator at an engine after every gate was green (the
checker's record carries no date). `cxHexDecode` read one character past the
pairs and threw `not a hex digit` over VALID input. The record said `i`
walked one at a time.
**Corrected 2026-11-25** from the engine source and a run. The loop tests
`i` BEFORE it adds the step: it stops only once the value it is about to
leave has reached B, so when B - A is not a multiple of N the last pass runs
with `i` past B (`MCKeywordsExecRepeatWith`, OXT-Beyond's
`engine/src/exec-keywords.cpp`, the code LiveCode's 8.x engines carry).
**OBSERVED 2026-11-25** on OXT-Beyond's Linux server engine
(9.7.1-BeyondEngine): `repeat with i = 1 to 6 step 2` ran with i = 1, 3, 5
and **7**; `1 to 7 step 2` and `1 to 9 step 2` stopped at B exactly;
`10 to 1 step -3` ran 10, 7, 4, 1; `0 to 2 step 0.5` ran 0, 0.5, 1, 1.5,
2 (Bill Milby found steps, 0.5 among them, working on the latest build the
same day). A hex walk with `step 2` over six
characters took a fourth, empty pair, which is the `cxHexDecode` symptom; a
walk of one at a time would not have read past the end. So the step works,
and the hazard is the overshoot (the member prose that counted "64x the
tiles" from a one-at-a-time walk predates this correction).
**Rule (unchanged):** `repeat while` with an explicit `add N to i`, whose
bound says exactly what it means.
**Gate:** `check_engine_hostile_constructs`. It was the only occurrence in the
suite: a construct nobody else uses is a construct nobody else has proved.

### 3.2 `throw` from inside a `catch` block does not reach the caller
**OBSERVED**, same run as 3.1. **Not reproduced 2026-11-25** on OXT-Beyond's Linux
server engine (9.7.1-BeyondEngine): a function whose `catch` set the
`itemDelimiter` and threw again reached its caller's `try`, which caught
`rethrown:boom`. **Not reproduced 2026-12-05** either, on OXT-Beyond 0.2.7 and
0.2.8-dp.4 (their Linux x86-64 release archives' server engines, both reporting
9.7.1-BeyondEngine build 25923), in that form (the caller caught
`rethrown:boom`) or in a command's (the caller's `try` caught
`rethrown:boom2`). The original run's engine is not recorded; the rule stays
until an engine run shows the failing case again or the gate is reviewed. The handler falls through and returns whatever
its result variable holds. Nine `itemDelimiter` guards did this; one was
`cxMnemonicValidate`, so a MISTYPED seed phrase was reported VALID.
**Rule:** capture the error in a local, close the `try`, throw after `end try`.
**Does NOT mean:** `return` inside a catch is FINE and engine-proven (onionxt's
`oxSodiumHasSha3`, same run). **Gate:** `check_engine_hostile_constructs`.

### 3.3 A zero-argument call in STATEMENT position must be written bare
**OBSERVED 2026-08-09.** A statement starting with an identifier parses as a
COMMAND, so `dcCleanup()` hands it the expression `()`, which is not one; a
`.livecodescript` compiles as one unit, so that line killed the whole
4,400-line suite paste. **Does NOT mean:** the one-argument
`dcFreePeer(sPeerA)` is correct; in EXPRESSION position (`dcCleanup() is 0`)
the parens are REQUIRED; LiveCode Builder allows `sPrepare()` as a statement
(~90 times in the `.lcb` files, engine-proven).
**Gate:** `check_zero_arg_statement_calls`, `.livecodescript` only.

### 3.4 `Function: error in function handler` with the hint = the function's NAME means "no live handler in the message path"
**DOCUMENTED 2026-09-15**, from the engine source (livecode `develop-9.6`
`engine/src/exec-keywords.cpp`, `object.cpp`; OXT's error tables are
byte-identical), read after archivext's first engine report:

    Type    Function: error in function handler
    Object  Untitled 3
    Line    axtCheck axVersion() begins with "ArchiveXT", "..."
    Hint    axVersion

The engine found no live handler named `axVersion` on the message path and
appended EE-0219 with the name as the hint (a fault INSIDE the function would
show its own error first). The dialog cannot separate two causes: the library
was never put in use, or its script is DEAD - scripts parse lazily on first
message (`MCObject::parsescript`), and a parse failure sends an unhandled
`scriptParsingError` with nothing in `the executionError`. `start using` parses
eagerly and throws EE-0845 `start: script of specified stack won't compile`.
**Rule:** treat it as "not loaded" first: `put the stacksInUse`;
`put <lib>Version()` (a string proves loaded AND parsed);
`set the script of stack "x" to the script of stack "x"` then `put the result`
(empty means it compiles, else the parse error's number, line, column, token).
Ask for the dialog's verbatim text ("bad syntax" was a paraphrase). archivext's
next run, library in use, compiled whole and ran 357 checks (2.7).
**Does NOT mean:** a COMMAND called with `()` throws the same EE-0219 at the
call site (holde-em's `heProbeSodium()`, v0.10.x; the unified checker's check
16 flags it), so check the callee's kind first.

### 3.5 A PRIVATE handler is unreachable through `with message`, `send` and `dispatch`
**OBSERVED, undated**: the family's living-gotcha log (`onionxt/templates/CLAUDE.md` section 16, byte-identical in `coinxt/templates/`), whose seed entries are "confirmed on-engine in the family" from before the suite existed; this tree has carried them since its assembly (327235a, 2026-08-07) and no run date survives, so none is asserted. Promoted here 2026-09-24. A socket or app callback handler silently never
fired: it was `private`, and the message path (`... with message "x"`,
`send "x" to ...`, `dispatch "x" to ...`) delivers only to public handlers.
Nothing errors; the callback just never arrives.
**Rule:** every `with message` / `send` / `dispatch` target is a PUBLIC
handler (quote its name). **Gate:** none checks visibility at the target.
**Does NOT mean:** a private handler called DIRECTLY by name from the same
script is fine.

### 3.6 A single-line `if` followed by `else if` takes that else, whatever the indentation
**OBSERVED 2026-11-21** (OXT-Beyond's Linux desktop engine, 9.7.1, setting a
script): `the result` was `190,354,7` (`if: missing 'end if'`) followed by
`411,354,7`, `319,354,7`, `166,354,7` and `165,354,7`, at the handler's
`end switch`, far below the cause. The demo window
`gamepadxt/examples/gamepad-lab.livecodescript` had, inside a block `if`:

```
   if tPad is sPad then
      if item 4 of tLine is "down" then glPressed item 3 of tLine
   else if tPad is not sTouch and item 4 of tLine is "down" then
      glTakeOver tPad
   end if
```

The `else if`, written one indent out to belong to the outer `if`, belongs
to the single-line `if` just above it; its own `end if` then closes that,
and the outer `if` has none. A second handler had the same shape. It is
the bare-`else` trap of the checkers' check 20, in a form they do not see.
**Rule:** an `if` with an `else` anywhere near it is block-form: `then` ends
its line, its statement on the next, `end if` after. **Gate:** check 20 of
the suite checker refuses a BARE `else` after a single-line `if`; nothing
yet refuses the `else if` form (work plan, suite-wide).
**Does NOT mean:** `if a then stmt` followed by `else stmt2`, or by an
`else if b then` block, is an error when that else is MEANT for the
single-line `if`: that is an ordinary chain and compiles.

### 3.7 `pass` throws "can't find handler" in a handler that was CALLED, and the caller stops there
**OBSERVED 2026-12-23** (OXT-Beyond 0.2.9, engine 9.7.1 build 25923, Linux):
`Handler: can't find handler` (EE-0573), hint = the called handler's name.
holde-em's `on mouseDoubleDown` called `mouseDown` as a command to treat a fast
second click as a click; `mouseDown` ends in `pass mouseDown`, and nothing
further up handles a `mouseDown`. A probe of two handlers, `aa` calling `bb`,
which ends in `pass bb`: `bb`'s own statements ran, `aa` threw `573,4,1,bb` at
the call, and its next line never ran.
**Rule:** a message handler that ends in `pass` is never called by name. What two
of them share goes in a command with no `pass` in it, and each message handler
ends in its own. **Gate:** none.
**Does NOT mean:** `pass` with nobody above is an error when the ENGINE sent the
message, or `send` or `dispatch` did: the same probe's `send "cc"` ran quietly,
and `dispatch "cc"` answered `passed`.

## 4. The FFI boundary (LCB <-> C)

Marshalling bets placed before any engine existed; all **OBSERVED**, dated by
first proof.

| Behaviour | First proven | Note |
|---|---|---|
| `UIntSize` works as a foreign RETURN type | 2026-08-08 | the documented fallback was never needed |
| `MCDataGetBytePtr` marshals an EMPTY `Data` through a plain `Pointer` | 2026-08-08 | for an empty INPUT |
| A C `int` flag marshals (33 vs 65 came back distinct) | 2026-08-10 | |
| `Boolean` returns work in both directions | 2026-08-10 | `cxVerify` answered true and false |
| An EMPTY `Data` reaches the shim as length 0 in an **OPTIONAL argument** slot | **2026-08-17** | an empty INPUT was proven 2026-08-08; an optional argument only on this run |
| A three-argument foreign call shape marshals | 2026-08-17 | `cxSchnorrSign` |
| An array return reads back by name | 2026-08-17 | `cxTaprootTweak` |

**Rule for `.lcb`:** every foreign call inside `unsafe ... end unsafe`, and all
declarations at the TOP of the handler - a nested `local` has broken
whole-script compilation.

### 4.1 At an extension's handler, "Function: error in function handler" means the extension is not loaded
The symptom **OBSERVED 2026-10-08** by a forum tester on a Mac (OXT-Beyond,
the platformer), relayed verbatim on 2026-10-09:

    stack "Untitled 1": execution error at line 7866 (Function error in function handler) near "b2NewWorld", char 8

Line 7866 is, in the platformer as of ce4c4ec (7871 since ac45c83), the Kit's
`b2kSetup` calling `b2NewWorld`: its first call into box2dxt, since
`b2kEnsureNativeLib` and `b2kTeardown` before it call none on a fresh stack.
How a failure there reads is **DOCUMENTED** (engine source, livecode/livecode
at 4606a10; the IDE at `develop-9.6`, which OXT's IDE descends from). The
engine APPENDS error lines, so the innermost comes first (`MCError::doadd`,
`engine/src/mcerror.cpp`). An LCB handler that fails, including one whose
foreign library will not open (libscript binds a foreign handler at its first
call and throws "unable to load foreign library",
`libscript/src/script-instance.cpp`), adds the extension's own lines, EE-0863
first (domain, then description, file, line and column;
`MCExtensionCatchError`, `engine/src/exec-extension.cpp`), before the caller
adds EE-0219, "Function: error in function handler" (`exec-keywords.cpp`). The
IDE describes an execution error by its FIRST line: the script editor's errors
pane prints the format above from line 1 alone (`revseerrorspanebehavior`,
`revseerrortemplatebehavior`), through `revIDELookupError`
(`revidelibrary.8.livecodescript`), which turns EE-0863 into "LCB Error in
file <file> at line <n>: <description>". So a library that will not load reads
"LCB Error ... unable to load foreign library", and EE-0219 first, with the
handler's name as the hint, means no handler answered (3.4): the extension was
not loaded. For this report that reading is **INFERRED** (the text, through
that source): the tester's OXT-Beyond had not loaded `org.openxtalk.box2dxt`,
even after the tester installed it by hand; why is not yet known, and no
box2dxt library was reached.
**Rule:** for EE-0219 at an extension's handler, ask for `put the
loadedExtensions` and the member's version call (`put b2Version()` answers 4)
before suspecting its library; for "unable to load foreign library", suspect
the library (path, architecture, quarantine, the macOS floors in work plan
1.1). **Gate:** none; this is how to read a report.
**Does not mean:** a library problem. A loaded extension whose library fails
shows its own "LCB Error" line first; a COMMAND called with `()` throws EE-0219
too (3.4).

### 4.2 `the loadedExtensions` tells an extension that is not loaded from one whose library will not load
**OBSERVED 2026-11-21** (Linux x86_64, the standalone engine of OXT-Beyond
0.2.7-rc.6, "9.7.1-OXT", headless with `-ui`; a probe script, then the three
ShowControl showcases' tests). With midixt's module loaded and its library
mapped to a path that does not exist (`set the revLibraryMapping["midixt"]`
before the load), `the loadedExtensions` listed `org.openxtalk.library.midi`,
and the first call, `midiVersion()`, threw these lines, innermost first, the
shape 4.1 reads from the engine source:

    863,9,11,runtime
    864,9,11,unable to load foreign library 'midixt': /nonexistent/midixt-gone/midixt.so: cannot open shared object file: No such file or directory
    865,9,11,midi.lcb
    866,9,11,267
    897,9,11,1
    219,9,11,midiVersion
    465,9,11

After `unload extension "org.openxtalk.library.midi"` (its result empty), `the
loadedExtensions` was empty and the same call threw only `219,19,11,midiVersion`
and `465,19,11`: EE-0219 with the handler's name, as for any handler nothing
answers (3.4).
**Cost:** none; it is what lets a stack say WHICH of the two it met, in words,
instead of showing a code or guessing.
**Rule:** catch the first call. If the module's id is among the lines of `the
loadedExtensions`, its library failed, and the engine's own sentence is the
first error line whose fourth item onward contains a space (`osdEngineSays` in
oscxt's showcase, `mdsEngineSays` in midixt's); otherwise the extension is not
loaded. `unload extension` makes the second case headlessly; a mapping to a
missing file makes the first.
**Gate:** the showcases' missing-library tests in their members' engine suites:
oscxt's `TestWithoutTheLibraryItSaysWhatIsMissing` (the library mapped away),
artnetxt's (the module unloaded), and midixt's two (`...WithoutMidixt...` and
`...WithoutItsNativeLibrary...`).
**Does NOT mean:** that a listed extension WORKS: a foreign handler is bound
at its first call (6.17), so a module can be listed and still fail there,
which is the first case above. Windows and macOS engines: not examined.

## 5. Controls and the UI

### 5.1 A polygon graphic does not resize by setting its height
**OBSERVED 2026-08-17** (box2dxt engine run 5). A polygon's rect is DERIVED
from its points, so `b2kPlayerDuckSet` ("resize the control, then reshape")
rebuilt the physics capsule at FULL height: the player wedged against a wall
while every assert passed, because they read `sPlayHalfH`, not the control. The
re-point also pads the rect by the pen margin, +2px per rebuild (50, 52, 54).
**Rule:** re-point a polygon to resize it; capture canonical dimensions BEFORE
the first draw pads the rect. **Lesson:** an assertion that reads your own
bookkeeping is not a measurement.

### 5.2 Window lifetime hooks differ by stack shape
**OBSERVED.** box2dxt's games hang their window off the CARD hooks
(`openCard`/`closeCard`, `b2kTeardown` from `closeCard`), so a grep for
`on closeStack` wrongly reports them without teardown (it did on 2026-08-17).

### 5.3 An unqualified control resolves against THE DEFAULTSTACK
**OBSERVED 2026-12-26** on OXT-Beyond 0.2.10, 0.2.9 and 0.2.7-rc.6, Linux x86-64,
with a window and with `-ui`: the deliberate run this entry had asked for. (Filed
OBSERVED 2026-08-18 on a throw that was 1.7's, `Chunk: error in object
expression`; DOCUMENTED from 2026-08-19 until that run.)
`put pText into field "uiStatus"` writes into the defaultStack's field, not into
that of the stack whose script is running, and `this stack` IS the defaultStack.
**A message that arrives finds it right.** The engine makes the target's own stack
the defaultStack for every message it delivers: `send ... in`, a socket's message
and a library's `dispatch` were tried, with another stack in front (the reason is
READ in the source: `MCObject::message` and `MCObject::dispatch`, `object.cpp`).
This entry used to say that a late handler has no such guarantee. It has, so the
pin in the suite's late handlers, `set the defaultStack to the short name of this
stack`, sets the defaultStack to itself. Those lines do no harm and stay.
**A go moves it.** `go stack X`, `go invisible stack X`, `go to card 1 of stack X`
and `open stack X` make X the defaultStack until the handler that the engine called
has ended: also when a handler that it calls or sends to did the going, and when
one that ran during its `wait ... with messages` did. `create stack`, `clone stack`,
`topLevel`, `palette`, `modeless`, `show stack`, `close stack` and `start using` do
not. After a go the pin above is no way back. start-here opened a demo and wrote
"Opened MQTT Desk from ..." over the demo's own first status line, and took the
demo's empty `the filename of this stack` for its own (the kit's `uiStatus` pins in
that way in every stack that carries it).
**Rule:** after a go, come back by name, `set the defaultStack to the short name of
me` (in a stack's script `me` is the stack), or say whose control it is,
`field "x" of me`.
**Gate:** `tools/check-timer-stack-pin.py`: since 2026-12-26, what may follow a go,
through the handlers of the same file. Its older half asks every late handler for a
pin before anything it reaches touches a control: a closure over same-file handlers
plus the ui* kit master that stops at any handler already pinning (2026-08-20: 40
chains in 15 files), over three delivery classes since 2026-09-09: `send ... in`
targets, engine socket/URL callbacks (`with message "X"`, `socketError` /
`socketClosed` / `socketTimeout`) and library-dispatched callbacks
(`oxSetStreamCallback`, `nxrSetCallback`, `oxhRoute` and friends), 24 more chains in
9 files. It prints the live counts; `tools/test-timer-stack-pin.py` (2026-09-10)
refuses a scan that finds nothing.
**Near miss, 2026-08-20:** two Windows suite pastes ending mid-CROSS-section
were diagnosed as an `stShow` first-tick throw; the third run, same build,
completed 1981/0/1 (the first two were early copies). A mechanism that explains
a symptom is not an observation of it.

### 5.4 `the playLoudness` does not read back exactly on every platform
**OBSERVED**, on box2dxt's harness:

| Run | Asked | Read back | Verdict |
|---|---|---|---|
| Windows x86_64 (NT 10.0, OXT 9.6.3), 2026-08-17 | 73 | 73 | the exactness assert green |
| Linux, 2026-08-18 (harness v29) | 73 | not 73 (the assert printed no value) | FAIL |
| Win32, 2026-08-20 (harness v30) | 24, 73 | 24, 73 | EXACT |
| Linux, 2026-08-21 (harness v30) | 24, 73 | **0, 0** | write-only: a constant 0 |
| Win32, 2026-09-24 (harness v32, the suite paste; a 64-bit OXT by the maintainer's account) | 24, 73 | 24, 73 | EXACT, printed as a note |
| Linux, 2026-09-25 (harness v32, the suite paste; 64-bit Kubuntu 24.04 by the maintainer's account) | 24, 73 | **0, 0** | write-only again, printed as a note: "readback does NOT track the write on Linux" |
| Win32, 2026-09-25 (harness v32, the suite paste; the same 64-bit machine as 2026-09-24, by the maintainer's account) | 24, 73 | 24, 73 | EXACT again, printed as a note: "playLoudness readback is EXACT on Win32" |
| Linux, 2026-09-26 (harness v32, the batch suite paste; the 2026-09-25 machine, by the maintainer's account) | 24, 73 | **0, 0** | write-only again, the same printed note |
| Win32, 2026-09-26 (harness v32, the batch suite paste, both Run alls of one launch; the 2026-09-24 machine, by the maintainer's account; OXT 9.6.3 by that evening's preflight, INFERRED for the paste) | 24, 73 | 24, 73 | EXACT again in both runs, the same printed note |

It broke v29's exactness assert on Linux, then v30's replacement ORDER assert
(a high write reads back above a low one) on a healthy Linux engine. Since v31
the harness asserts only that the value is readable and prints the readback,
so the 2026-09-25 Linux reading, the same constant 0 as 2026-08-21's, was a
note on a green run, not a FAIL. The same day's Windows run read back exact
under the same harness and paste, both engines 64-bit: the split follows the
platform, not the date, the harness or the bitness (INFERRED: each platform's
readings come from one machine per run, never two side by side, so the
platform is not yet told apart from the machine and its audio stack).
**Rule:** `playLoudness` is a REQUEST, not a register: set it and move on, and
never compare against or compute from the readback, not even its ordering (v31
asserts only that it is READABLE). **Lesson:** every assertion must print the
value it saw; a check that fails on a healthy engine is worse than none.

### 5.5 A script-only stack file opened from disk does not build its GUI
**OBSERVED 2026-08-14** (OXT; primary record: the dated maintainer note in
`start-here.livecodescript`'s header). A `.livecodescript` file is TEXT:
`File > Open Stack` on it, or `go` to the file, loads the script and silently
builds no window, so a demo looks broken rather than unopened (`README.md` and
the launcher's own header taught `File > Open Stack` until 2026-08-27).
**What works:** runbook section 3.1's ritual, the only shape any engine pass
here has used - `File > New Mainstack`, `Object > Stack Script`, paste, Apply,
then CLOSE and REOPEN; `start-here.livecodescript`'s Open button automates it.
**OBSERVED 2026-08-27** (two launcher reports): **`create` OPENS the stack it
makes, so a later `go` to it is a raise that fires no open messages** (the
reopen is the load-bearing half of the ritual). Round one: the launcher's
empty-card nudge did `send "openStack"`, and on the six box2dxt games (card
hooks only, no `openStack` handler) that send was an EXECUTION ERROR, which
killed the launch handler before the reveal, so their windows stayed
invisible. Round two, with the nudge DISPATCHED (`dispatch` does not error on
a message nobody handles), the games opened as EMPTY windows that built only
after a close and reopen by hand: the launcher's `go` had never fired an open
message, and the stack-hook demos had only ever been built by the nudge's
hand-dispatch. Also observed: `dispatch "openCard" to card 1 of stack X` ran
no handler while a dispatch `to stack X` runs its script's. The launcher now
parks a freshly created, still-scriptless stack CLOSED, sets its script and
`go invisible`s it (a genuine open, so the engine fires preOpen/open for both
lifecycle families); a stack-targeted nudge (5.3 pin), dispatched and never
sent, stays as the belt. The `go invisible stack` spelling rides the
launcher's "needs an OXT pass" label.
Seen again **OBSERVED 2026-11-21** in a `-ui` session of OXT-Beyond's Linux
desktop engine (9.7.1), with no display: `create stack` left the new stack
open (its mode 1), and `go` to it sent neither `preOpenStack` nor
`openStack`, from `startup` and from a later handler alike; after a
`close stack`, `go` sent both. gamepadxt's `tests/demo-drive.livecodescript`
closes and reopens the demo window for that reason, as a person does.
**Does NOT mean:** loading a script-only file into the MESSAGE PATH is fine
(`start using stack "<name>"`, no window expected; `onionxt/docs/10-usage-guide.md`
is the worked example), as are `put sxSelfTest()` / `put oxSelfTest()`.
**Gate:** none. Grep for `Open Stack` and `as a stack` in `*.md` and
`*.livecodescript`; the legitimate hits are the library case and box2dxt's
`dist/INSTALL.md` (a real binary `.oxtstack`).

### 5.6 Unqualified `there is a <control>` answers for the CURRENT CARD only
**OBSERVED 2026-08-29** (OXT). On a green five-card boot of
`riptide/examples/riptide-social.livecodescript` (v11: all five cards built,
every capability true), the boot self-check printed

    FAIL  all 98 controls this script names exist (missing: raAnonEntries,...)

reporting all 63 controls on cards 2-5 missing, because `raScRun` runs with
card 1 current (primary record: the v11 boot record in `riptide/CLAUDE.md`, 9
passed, 1 failed, 0 skipped). With no card qualifier, `there is a field "x"`
(or button, graphic) asks about the current card of the defaultStack: 5.3 is
WHICH STACK, this is WHICH CARD.
**Held by:** the carried demo-selfcheck block's `scMissing` (master
`tools/demo-selfcheck.livecodescript`) walks every card with card-qualified
`there is` since 2026-08-29. Any other unqualified `there is` on a multi-card
stack is a per-site judgement: right for the current card, a bug for
"anywhere in this stack".

### 5.7 An IMAGE object takes fetched bytes, and a refusal keeps the rect it already had
**OBSERVED 2026-09-20** (OXT 9.6.3, Windows x86_64 NT 10.0), from the pasted
log of archivext's gallery demo (`archivext/examples/archive-gallery.livecodescript`,
now in the archivext repository), all through its handler `agSetPicture`:

- **`set the text of image X to <bytes>` takes a fetched JPEG**: 10,066 bytes
  came back `180x124`, 1,180,947 bytes `1988x1367` (libURL, a script variable
  and the image object, end to end). `the width`/`the height`, read with
  `the lockLocation` false right after, are the picture's natural size.
- **A REFUSAL KEEPS THE CONTROL EXACTLY AS IT WAS**: non-picture bytes answered
  `684x358`, the control's own rect (`32,100,716,458`) - no throw, no blank, no
  0. The run's one red line. So box2dxt's `b2kSheetSourceFromFile`
  width-under-2 test is valid only on a freshly CREATED control (no rect yet).

**Rule / fix idiom:** clear the content, force the control to 1px and unlock
its location BEFORE setting the bytes; assert both directions (a known
four-pixel PNG taken, non-picture bytes refused).
**Not settled:** what a refusal does to `the text of image`, whether an image
ever throws, progressive JPEG. WebP and AVIF are DOCUMENTED unsupported.

### 5.8 A player can open a stream, report a duration, advance its clock, and be SILENT
**OBSERVED 2026-09-20** (OXT 9.6.3, Windows x86_64 NT 10.0, the same gallery
log). Three archive.org MP3 streams handed to a player as `https://` URLs all
opened (`set the filename` left `the result` empty, non-zero `the duration`,
`playStarted` for two, `the currentTime` up ~6 s after 6 s). Nothing was heard.

    play check: duration 10623320000, currentTime 60337007

A timeScale of 10,000,000 (100 ns units, a 1,062 s chapter) is INFERRED until
a run prints `the timeScale` beside it. **Rule:** a player's own properties
cannot distinguish playing from running-and-silent. The suspect, UNCONFIRMED:
neither demo ever set `the playLoudness` (5.4).
**Second observation (twice, morning and evening 2026-09-20): the FIRST
`playStarted` of a session is not seen; later ones are.** Setting the "this
player is mine" state before `start player` did not change it; the remaining
hypothesis is that play one also CREATED the player in the same handler. Rule
either way: **establish the state a message will be judged against BEFORE
issuing the command that can send it.**
**Unsettled** (now the archivext repository's): whether the player opens
`https` at all (Windows' DirectShow URL source is documented for http only);
the http retry has never run.

### 5.9 A player refuses an h.264 MP4 from a LOCAL FILE, with a verbatim reason
**OBSERVED 2026-09-20** (OXT 9.6.3, Windows x86_64):

    play: https://dn800208.us.archive.org/0/items/TheGhoul/TheGhoul_1933.mp4
          (h.264, 408.79 MB, chose TheGhoul_1933.mp4) on Win32 NT 10.0
    the player refused the stream at once: could not create movie reference
    the player refused the downloaded file as well: could not create movie reference

`could not create movie reference` is what `set the filename of player` leaves
in `the result`: a synchronous, named refusal; the same for a 386 MB MPEG4. MP3
opened in the same session (5.8), so the CONTAINER is the wall, not the scheme
or the redirect; it cost a 408 MB download to learn. `launch document` opened
the file outside, the one media path with an older engine record (riptide,
2026-08-15).
**Rule:** once a LOCAL file of a container has been refused, never download
another of that suffix; run any cheap discriminator (the http retry) first.

### 5.10 A blocking `put URL` while an async `load URL` is in flight: the async one times out, and its error headers belong to the other request
**OBSERVED 2026-09-20** (same session, libURL 1.2.0). An async `load URL`
search was in flight when the Live probe ran blocking `put URL` legs; it ended
at the 60 s watchdog:

    request 1 (gallery) failed: the URL library said timeout for
    https://archive.org/advancedsearch.php?...&rows=192&page=1&output=json:
    socket timeout archive.org:443|6925 [headers: HTTP/1.1 200 OK | ... |
    Onion-Location: https://archive...onion/metadata/arkivkopia.se-digmus-mha-MILIF.007916 ]

The socket got a **200** and then stalled, and the quoted headers are **the
other request's** (the `Onion-Location` names the `/metadata/` URL the blocking
leg had fetched): 6.9's `libURLLastRHHeaders` rule, at the moment a reader most
trusts a header block. Causation is **UNEVIDENCED** (one observation, a large
192-row async response, no control run).
**Rule:** do not block while an app's own requests are out; an error that
quotes headers must say, in its own text, that they may be another request's.

### 5.11 `go card "X" of me`, `field ... of card ... of me` and `card 1 of me` are rejected
**OBSERVED 2026-08-15** (a maintainer's report from an engine, commit
36ee117; the error text was not recorded): riptide's multi-card demo
conversion wrote card navigation and cross-card references as `... of me` at
48 sites, and the engine refused them. Recorded as riptide's trap 2
(`riptide/CLAUDE.md` ("Card navigation (OXT report 2026-08-15, 48 sites)"));
promoted here 2026-09-24. Every other demo in the family was single-card, so
the tree held no engine-proven multi-card idiom to copy.
**Rule:** `go to card "X"` / `go to card 1`; plain `field "X" of card "Y"`
inside one stack; `set the name of this card to ...` right after
`create card`. **Gate:** none - the checker passed all 48 sites, and no rule
was added because nothing could execute one (commit 36ee117 says why).
**Does NOT mean:** `send "raPoll" to me in N milliseconds` is correct and
engine-proven (a message target, not an object reference).

### 5.12 A comma in `textFont` means `fontname,language`
**OBSERVED, undated**: the family's living-gotcha log (`onionxt/templates/CLAUDE.md` section 16, byte-identical in `coinxt/templates/`), whose seed entries are "confirmed on-engine in the family" from before the suite existed; this tree has carried them since its assembly (327235a, 2026-08-07) and no run date survives, so none is asserted. Promoted here 2026-09-24. A monospace field rendered in the default
proportional font: `set the textFont` read a CSS-style comma list as a font
name plus a Unicode language tag.
**Rule:** one font name, e.g. `"Courier"`. **Gate:** none.

### 5.13 A field's `backgroundColor` shows only when the field is opaque
**OBSERVED, undated**: the family's living-gotcha log (`onionxt/templates/CLAUDE.md` section 16, byte-identical in `coinxt/templates/`), whose seed entries are "confirmed on-engine in the family" from before the suite existed; this tree has carried them since its assembly (327235a, 2026-08-07) and no run date survives, so none is asserted. Promoted here 2026-09-24. Setting a field's `backgroundColor` appeared to
do nothing: the field was not opaque.
**Rule:** `set the opaque of field "x" to true` before relying on its fill.
**Gate:** none; the UI kit master (`tools/ui-kit.livecodescript`) sets it
where it fills a field.

### 5.14 Setting an option menu's `menuHistory` to a new line SENDS `menuPick`
**DOCUMENTED 2026-10-08** (the LiveCode engine source OXT grew from,
`livecode/livecode` `engine/src/button.cpp`, `MCButton::setmenuhistory`; not
confirmed on OXT). No error: a scripted "show the current choice" runs the
menu's own `menuPick` handler, as if the user had picked. Found statically in
box2dxt's platformer, whose level-build end synced its level picker that way:
the picker's `menuPick` is a jump that zeroes the run and rebuilds, so every
level advanced by its flag was built twice and the final run totals counted one
level (box2dxt `CHANGELOG.md`, 2026-10-08).
**Rule:** set it under `lock messages` (or have the `menuPick` handler refuse
while you are syncing). **Gate:** for that game only, box2dxt's
`tools/check-platformer-levels.py` (2026-10-08), whose engine model sends
`menuPick` as this function does and fails a run in which the picker's sync
sends one (its fixture puts the old sync back); no suite-wide gate.
**Does NOT mean:** an option menu set to
the line it already shows sends nothing, nor does one the mouse is over or one
whose menu is a stack (`menuName`); the pulldown, popup and cascade styles are
the other way round: per the same function they send `menuPick` on EVERY set.

### 5.15 A scripted create, rename or delete sends an engine message, and the IDE runs script on each
**DOCUMENTED 2026-10-08** (the LiveCode engine and IDE sources OXT grew from,
`livecode/livecode` and `livecode/livecode-ide`; not confirmed on OXT). No
error, only time: `create` sends `new<Type>` (`newButton`, `newImage`, ...;
`MCControl::newmessage`) and, when it names the control, `nameChanged`
(`MCObject::SetName`); `delete` sends `delete<Type>`. In the IDE the front
script `revIdeMessageHandlerLibrary` answers each by queueing
`send "ideMessageSend ..." in 0 milliseconds` to the IDE library (the project
browser updates its tree on `ideNewControl`, `ideControlDeleted` and
`ideNameChanged`), and the back script `revBackScriptLibrary` stamps each new
control's `cREVGeneral["revUniqueID"]` and tells the script editor about each
delete. A game that builds a level from hundreds of controls pays several
handlers per control, plus a queue that runs before its first frame. An OPEN
project browser that lists the card adds the most: it answers each one by
walking every row it holds and redrawing (`addControlToProjectBrowser`,
`refreshProjectView` and `updateListeners` in `revprojectbrowserbehavior`), so
its share grows with the square of the controls. Found
statically in box2dxt's platformer (`pfStartGame`, 2026-10-08), whose level
builds the maintainer reported slow after a save and reopen; how much of that
these messages were is not measured yet (its debug overlay now prints each
build's time).
**OBSERVED 2026-11-21** on OXT-Beyond's headless engine (`9.7.1-OXT`, Linux,
`-ui`): a front script heard `new<Type>` for each control a script made, sent
before the control has its name (`the short name of the target` read
`field id 1003`), then `nameChanged`; `delete<Type>` for each delete; and
`resizeStack` for a stack's width set. Under `lock messages` it heard none of
them. The three ShowControl showcases' builds sent 276, 494 and 1286 such
messages with messages unlocked, and in OXT-Beyond 0.2.8-dp.1's IDE on Windows
the same builds held the IDE for 42, 81 and 112 seconds as they opened, where
Gamepad Lab, whose build locks messages, opened in under half a second (runbook
section 8). Built with messages locked, the same three opened in that IDE in
1.7, 3.0 and 5.0 seconds that afternoon, each timed as its `go stack` (runbook
section 8): those messages were nearly all of the cost. What the rest is, the
IDE's own work as a stack of some hundreds of controls opens or the builds'
own, is not measured.
**OBSERVED 2026-11-21** on OXT-Beyond 0.2.8-dp.1: the messages and what they
cost. audioxt's demo, Sound Stage, builds 252 controls in its `preOpenStack`;
built with messages on, the headless desktop engine sent 520 such messages for
them, which a script inserted in front heard: 252 `nameChanged`, 244
`newField`, `newButton` or `newGraphic`, and for its 8 groups 8 `newGroup` and
16 `newBackground` (`audioxt/tests/demo-drive.livecodescript` counts them). In
the IDE on the maintainer's Windows PC its stack file froze the IDE for 59 s
(the `go stack` call's time) while other demos opened in under half a second.
In that release's IDE on Linux (its package under Xvfb, 1440 x 900, no other
stack of ours open), the same file's `go` took 1.8 s and left 514
`ideMessageSend` messages queued, all handled 1.9 s after the `go` began, or
3.2 s with the project browser open; built under `lock messages`, 0.14 s with 2
queued (0.23 s with the project browser open). The engine alone builds that
window in about 30 ms. What made Windows thirty times slower than Linux is not
measured: what that IDE had open, which an open project browser walks on every
message, is not recorded. Built locked, the same window opened in that Windows
IDE in 796 ms later the same day (runbook section 8).
**Rule:** bulk create, rename and delete under `lock messages`, and lift it
around anything that opens a dialog (`answer`, `ask`). Lock the screen too:
unlocked, the engine updates the screen after every statement that dirtied it
(`MCActionsRunAll` after each statement, `engine/src/handler.cpp`), so a
teardown under a covering card repaints once per delete. **Gate:** for that
game only, box2dxt's `tools/check-platformer-levels.py` (2026-10-08) counts
these messages where the engine would send them and fails a level build that
sends one with messages unlocked; its first run found the no-art build making
its placeholder hero's image and slices that way, outside the lock (fixed the
same day). The ShowControl showcases' engine tests (`TestTheWindowIsBuiltQuietly`
in `tests/lcs/demo_test.livecodescript` of oscxt, midixt and artnetxt,
2026-11-21) hear them with a front script across a build and a rebuild, after
proving it hears a field made and deleted; audioxt's
`tests/demo-drive.livecodescript` (2026-11-21) hears none with a front script
during Sound Stage's build. No suite-wide gate.
**Does NOT mean:** that your own calls stop. Calling a handler directly still
works; `send` and `dispatch` unlock messages for their own delivery
(`engine/src/exec-engine.cpp`); a `send ... in` timer is delivered with the
lock reset, and the lock itself ends when the handler chain returns to idle
(`MCU_resetprops`); a script error still reaches the error dialog, which is
queued the same way (`MCscreen->delaymessage`, `engine/src/object.cpp`). What
it does stop is every ENGINE message your script may rely on: `menuPick` from a
`menuHistory` set (5.14), `openCard`, `resizeStack`, `setProp` and `getProp`
handlers. And the IDE stops following: an open project browser keeps listing
the controls it last heard of until it is closed and reopened (its
`preOpenStack` rebuilds the tree).

### 5.16 A control that names no text colour takes the system theme's, and a dark theme's is white
**OBSERVED 2026-11-21** (Windows, OXT-Beyond 64-bit, the maintainer's PC under its dark
theme; the day before, render3dxt's physics demo showed the same there, by that member's
record, and the same day pdfxt's demo, in its first look on the kit, drew its page number
and outline white on white, by pdfxt's record). No error: a field's text and a tick box's
label do not show, and selecting the text shows it is there. xlsxt's demo had its table (a
kit `uiInput`) and every tick box's words white on the white the UI kit paints. On the same
window every control that names a colour of its own drew right: the kit's labels, captions,
status line and footer. The colour is inherited, control then card then stack, and reaches
the theme only when none of them names one: OBSERVED the same day on Linux under xvfb with
a stand-in, where the demo's stack named white and every field and tick box that named
nothing drew white words, and each that named a colour drew its own.
**Rule:** give every control whose words sit on a fill you paint a `foregroundColor` of
its own; a window that paints its own backgrounds cannot leave its text to the theme.
OBSERVED to hold on that PC the same day: xlsxt's rebuilt demo, which names the colour of
every field, label and tick box and the background of every entry field and list, and
draws its own push buttons, read right throughout under the dark theme.
**Gate:** none suite-wide; two demos each hold their own window on the Linux engine:
`xlsxt/tests/demo-drive.livecodescript` (2026-11-21) fails a window where a field or tick
box names no colour, and `pdfxt/tests/demo-drive.livecodescript` (2026-11-21) one where a
field or button names no colour of its own, or where any tick box or radio button is drawn.
**Does NOT mean:** that a push button needs one. The theme draws a push button, and no run
reported one unreadable (INFERRED: a dark theme draws its face dark, with its white words),
so a dark ink set on one would sit on that dark face. Nor that Linux or macOS behave so: no
dark theme has been run on either (UNEVIDENCED either way).

### 5.17 A field's scroll bar is drawn in the system's light colours, and a field without one ignores the wheel
**OBSERVED 2026-11-21** (OXT-Beyond's Linux desktop engine, 9.7.1, under
xvfb, in an `export snapshot` of the gamepadxt demo window): a field whose
foreground, background and border colours were all set dark drew its
vertical scroll bar with light square arrows and a light hatched trough, a
pale strip down a dark box. On Windows and macOS the engine asks the
system to draw it (INFERRED from the engine source; not seen there).
**DOCUMENTED 2026-11-21** (OXT-Beyond's engine source): the mouse wheel
reaches the control under the pointer as `rawKeyDown` with 65308 (the
wheel turned towards the person, further down the text) or 65309 (away),
before the control's own handling (`engine/src/eventqueue.cpp`,
`desktop.cpp`, `w32dcw32.cpp`, `lnxdclnx.cpp`, `MCObject::kdown`); a field
with no vertical scroll bar then does nothing with it (`MCField::fscroll`
returns at once, "Bug 7667", `engine/src/fieldf.cpp`). Its `vScroll` can
still be set by script, and typing still scrolls it to keep the caret in
view (`MCField::replacecursor`).
**Rule:** in a window of its own colours, leave a field's scroll bars off
and scroll it from script: handle `rawKeyDown` 65308 and 65309 when
`the target` is the field (set its `vScroll`, clamped to its
`formattedHeight` less its height) and draw a thin bar of the window's
own. `gamepadxt/examples/gamepad-lab.livecodescript` does this
(`glWheel`, `glScrollMark`). **Gate:** for that demo only, its drive
(`gamepadxt/tests/demo-drive.livecodescript`) refuses a field with a
scroll bar and drives the wheel by message; no turned wheel has run it.
**Does NOT mean:** a field WITH a scroll bar needs a handler for the
wheel: it scrolls itself (the same `fscroll`).

### 5.18 A new stack is 32,32,288,288, and a size set keeps its centre
**OBSERVED 2026-11-21** on OXT-Beyond's headless engine (`9.7.1-OXT`, Linux, `-ui`):
`create invisible stack` makes a stack at rect 32,32,288,288, and setting its width to
1100 keeps its centre, so its left edge lands at -390. The same day, in OXT-Beyond
0.2.8-dp.1's IDE on Windows, the three ShowControl showcases, 1100 wide and built by
script, each opened at rect -390,-3,710,617, their left 390 pixels past the screen's edge
(runbook section 8; where the IDE put their tops is not explained). A headless engine has
no screen: `the screenRect` and `the working screenRect` read 0,0,0,0 and `the screenLoc`
0,0, with a display or without one.
**OBSERVED 2026-11-21** on OXT-Beyond 0.2.8-dp.1's desktop engine (Linux, `-ui` and in a
window under Xvfb), for a stack a script saves: `create stack`, then a width of 960 and a
height of 600, gives -320,-140,640,460 round the first centre, 160,160, and `save stack`
keeps that rect. audioxt's stack builder saved Sound Stage so, and in the IDE on the
maintainer's Windows PC (0.2.8-dp.1) it opened there, its title bar 140 px above the top of
the screen where the window could not be dragged; it was moved by hand. The same file in
that release's IDE on Linux opened at 0,96: that IDE moved it on to the screen. A stack a
person makes with New Stack, whose `preOpenStack` sets its size, grows round its own centre
the same way.
**Rule:** a window built by script sets its size, then its place:
`set the loc of this stack to the screenLoc`. start-here centres each window it opens
after the window's own build (`slOpenSelected`); box2dxt's games, box3dxt's Orb Island and
the ShowControl showcases centre themselves, so they open whole however they are opened.
A window a stack builds or sizes as it opens can instead be placed in its `preOpenStack`
against `the working screenRects`, title bar included, only when it is not wholly on a
screen already (Sound Stage's `adPlaceWindow`). Not in a browser: the Stack Player opens a
stack in its own window and lays the page out (`the platform` is "HTML5"), and a phone's
window is its screen.
**Gate:** the ShowControl showcases' `TestTheWindowOpensCentredOnTheScreen` (in each
member's `tests/lcs/demo_test.livecodescript`), which starts the stack where Windows put
it.
For Sound Stage, `audioxt/tests/demo-drive.livecodescript` checks the window is on the
screen when it opens in a window (it failed at -320,-140,640,460 on a 1280 x 720 Xvfb
screen before the fix) and tries the demo's placing function on screens it has not got,
and audioxt's native lane checks the place the stack builder reports for the file it saves
(160,60,1120,660). No suite-wide gate.
**Does NOT mean:** that start-here's windows needed it. It bites a window opened any other
way, as the Windows run opened the showcases.
Nor that a size set moves a window that has a place: setting the width and height keeps
the centre the window has, wherever it is; only a stack whose centre is still the engine's
first one, near the screen's corner, is pushed off it.

### 5.19 A field lays out its first line 6 pixels above its top margin
**OBSERVED 2026-11-21** in two demos: pdfxt's on OXT-Beyond's Linux desktop engine
(0.2.7-rc.6, `-ui`, no display: measured, nothing drawn) and on the maintainer's Windows PC
(OXT-Beyond 0.2.8-dp.1, 64-bit: drawn), and curlxt Live on that PC (drawn and measured) and
on the same Linux engine (measured). The engine source says why (DOCUMENTED:
`MCField::getcontenty` in `engine/src/fieldf.cpp` puts the content's top at the field's top
plus its border less `TEXT_Y_OFFSET`, which `objdefs.h` sets to 6, and the first line starts
the top margin below that). On Linux, `the formattedRect of line 1` of a borderless field
with margins "2,1,2,1" began 5 pixels above the field's top, and with a top margin of 7, 1
pixel below it; pdfxt's demo had 28 fields whose lines began above them, every label 5 pixels
so. On Windows the same window showed it: the kicker's capitals touched the top edge of its
field, and a 10-point caption lost the tops of its tall letters, while every field had room
to spare below its words. curlxt Live's one-line labels (margins 2, `borderWidth` 0) showed
their words there with the tops cut off: the line box of one at 16,6,600,24 was
16,2,234,16, 4 pixels ABOVE the field. No error. `formattedHeight` takes off twice 6 for the
same reason, so a one-line field with margins of 2 reports 8 less than its line. A fixed line
height below the font's own moves the words up further: the baseline is put a descent above
the line's bottom (`MCField::do_recompute`), so the letters rise out of the line's box.
curlxt Live's first fix did that (each label's `textHeight` set to its field's height less
the margins), and the picture was no better. Segoe UI's own line, read from those boxes, was
about 1.4 times the size in bold (15 at 11, 32 at 22) and 1.5 times at 24.
**Rule:** a top margin places the first line only from 6 pixels up: a margin of 6 puts the
line's box at the inside of the field's border (the suite kit's "6,6,6,6"), so give a field 6
plus the room wanted above its first line. The engine's default margin, 8, leaves 2. Give a
one-line label the font's own line height, in a field about 1.5 times its size tall. Measure
with `the formattedRect` of its lines, plus the field's `vScroll`, against the field's
`rect`, not with the properties: a check that a fixed line height fitted the field passed
over the cut-off labels.
**Gate:** two demos, each its own; no suite-wide gate. `pdfxt/tests/demo-drive.livecodescript`
(2026-11-21): every field of the window that does not scroll must hold its lines (the
formattedRect of them) inside its rect, and a line that does not wrap must fit across it. It
named all 28 fields of the window before the fix, and with the 6 added to every top margin
the window met the same Windows PC that day with no label cut (OBSERVED). curlxt Live's boot
self-check (`cdLineInside`, 2026-11-21) holds each of its 47 fields to it; with margins of 2
it failed all 46 that have them on the Linux engine (the log, with margins of its own,
passed), and with margins of 6 that window read every label whole on the same Windows PC
(OBSERVED).
**Does NOT mean:** that a field that scrolls must keep its lines inside (they are meant to run
on); nor that the same margins cut the same letters everywhere: how far a letter rises above
the line's box depends on the font, so a field can look whole on one platform and cut on
another (only Windows has been looked at); nor that the bottom margin moves the words: by the
engine's own comment (`exec-interface-field.cpp`, `GetFormattedHeight`) it counts only in the
formatted height and the scroll range.

### 5.20 Deleting the defaultStack and then creating a stack kills the engine
**OBSERVED 2026-11-21** (OXT-Beyond 0.2.7-rc.6, its Linux desktop engine run
as `LiveCode-Community -ui` with no display, version 9.7.1-OXT build 25923;
found when `pdfxt/tests/demo-drive.livecodescript` grew a stack it deletes).
A script made a stack the defaultStack, by `go stack` or by
`set the defaultStack`, deleted that stack, and then ran `create stack`: the
engine ended on signal 11, with nothing for a `try` to catch. Each variant
ran once that day: a stack that was never the defaultStack, deleted and
followed by a create, ran clean; so did `close stack` in place of the
delete, and so did setting the defaultStack to another stack before the
delete.
**Rule:** before deleting a stack, set the defaultStack to another one.
**Does NOT mean:** a crash in the IDE (whose own scripts move the
defaultStack; not tried), or on macOS (not tried); nor that a delete alone, or
a create alone, is unsafe.
**Fixed in OXT-Beyond 0.2.8-dp.2** (its commit bb574ad7, 2026-11-13: with no
top stack, the default stack falls back to the home stack). **OBSERVED
2026-12-05** on OXT-Beyond 0.2.7 and 0.2.8-dp.4 (their Linux x86-64 release
archives' desktop engines, run with `-ui`, both reporting 9.7.1-BeyondEngine
build 25923): the same steps (`create stack`, `set the defaultStack` to it,
`delete` it, `create stack`) ended 0.2.7 on signal 11, and on 0.2.8-dp.4 ran to
the end, the default stack then the home stack. The rule stays for 0.2.7, for
LiveCode Community and OpenXTalk (below), and for HyperXTalk, which was not
tried.
**A question is enough, and another stack saves it. OBSERVED 2026-12-26**
(0.2.7-rc.6's Linux app engine, `standalone-community -ui`, 9.7.1-OXT): with
the defaultStack deleted, `there is a stack "gone"` ended that engine on signal
11 as `create stack` does. With one more stack open, an invisible one too, the
engine made that one the defaultStack and went on, and so it did where the
deleted stack had not been the defaultStack. 0.2.10's went on every time. An app
has a stack of its own open, so this meets a test more than it meets an app.
**On Windows too, OBSERVED the same day** (64-bit app engines on a real Windows
11, run with `-ui`): the question ended LiveCode Community 9.6.3's engine and
OpenXTalk Lite 1.15's (9.7.1-OXT) with an access violation (0xC0000005), and
OXT-Beyond 0.2.9's went on.

### 5.21 A button that was clicked keeps the keyboard: Space presses it again

**Symptom:** "there is also some kind of stick drift where the player will
often just go running off in a direction" (box3dxt's Orb Island, reported
2026-11-29). Space is the jump; after a click on a button of the game's side
panel it pressed that button as well: another blast, another five crates.
**Evidence:** OBSERVED 2026-11-29, OXT-Beyond's web engine (web-2026.11.28.2,
headless Chrome, real key events): with "Drop crates" clicked, one press of
Space took the things in the world from 165 to 170. Desktop:
DOCUMENTED, engine source `engine/src/button.cpp`, `MCButton::kdown` (Space
with no Alt calls `activate`); no key was pressed in a desktop window.
**Why:** a button's `traversalOn` is true by default, so a click gives it the
focus, and the focused button takes Space.
**Rule:** in a stack whose keys mean something, set the `traversalOn` of its
buttons to false.
**Gate:** none suite-wide; Orb Island's `tests/engine-demo.lc` asks every
button of its window.
**Does NOT mean:** fields. One that is typed into needs its focus.

### 5.22 `the keysDown` can list a key that nobody holds

**Symptom:** a player that the keysDown walks goes on walking with no hand on
the keyboard, until that key is pressed and let go of again.
**Evidence:** OBSERVED 2026-11-29, OXT-Beyond's web engine (web-2026.11.28.2,
headless Chrome, real key events): w down, Shift down, w up, Shift up, and
119 stays in the list: `em-event.js` files a key under the character it types,
so "w" goes down and "W" comes up. On the desktop, DOCUMENTED: the Windows
engine's `getkeysdown` reads `GetKeyboardState`, which is as of the last
message the engine's thread took; a key let go of while another program's
window has the keyboard is not among them. Not reproduced there.
**Rule:** a game that polls the keysDown lets go of every key on
`suspendStack`, treats one that was down then and reads as down at
`resumeStack` as up until `rawKeyDown` names it, and, in a web page, does the
same with a letter whose other case `rawKeyUp` names. Orb Island's `oiKeysTick`
does all three and hands the Kit what is left (`b3kInputInject`).
**Gate:** none suite-wide; Orb Island's `tests/engine-demo.lc`.
**Does NOT mean:** `keyDown` and `keyUp` messages, which come as they are
pressed; or that a Windows `rawKeyUp` means a key went up: a held key's repeats
send one each.

### 5.23 A `flaggedRanges` range that runs backwards ends the engine

**Symptom:** `exiting on signal 11`, with nothing for a `try` to catch, on
the line that sets a field's `flaggedRanges`.
**Evidence:** OBSERVED 2026-12-26 (OXT-Beyond 0.2.7-rc.6, its Linux x86-64
binaries, version 9.7.1-OXT build 25923: the server engine, and the desktop
engine run with `-ui`; found while spellxt's binding was written, whose
answers are set as this property). A field held "hello world again", 17
chars, and each value was set in a process of its own:

| Set | Read back |
|---|---|
| `1,5` | `1,5` |
| `7,7` | `7,7` |
| `0,3` | `1,3` |
| `-3,2` | `1,2` |
| `15,40` | `15,17` |
| `40,50` | empty |
| `8,7` and `1,0` | empty |
| `1.5,3` | `2,3` |
| `7,9` then `1,3` on a second line | `1,3` then `7,9` |
| `1,5` then `3,8` on a second line | `1,8` |
| empty | empty (the flags are cleared) |
| `1,5,9` and `a,b` | an error a `try` catches (449) |
| `5,2`, `5,3`, `6,4` and `2,-1` | the engine ended on signal 11 |
| `5,2` then `1,3`, and `3,1` then `7,9` | the engine ended on signal 11 |

The desktop engine was asked five of them (`1,5`, `5,2`, `8,7`, `2,-1`,
`15,40`) and answered each as the server engine did. OXT-Beyond 0.2.10
(9.7.1-BeyondEngine, Linux x86-64), released the same day, was asked the same
of both engines and gave the same answers, `5,2` ending it as before. Its
pull request 829, merged that day after the release, makes such a range flag
nothing; no release has it yet, and every engine before it ends.
**Why:** not read in the engine's source. A range whose end is its start
less one is an empty range and is dropped; one whose end is further back
than that is the one that kills.
**Rule:** set a range only when its end is not below its start. A library
that hands a script ranges for this property never hands it one that is
(spellxt's rule 7: every range `spellCheckText` gives has its start at or
before its end, and its native tests assert it); a script that makes ranges
by hand compares the two numbers first.
**Gate:** none suite-wide. `spellxt/tests/engine-selftest.lc` sets every
answer of `spellCheckText` as a real field's `flaggedRanges` and reads it
back.
**Does NOT mean:** a range past the end of the text, a start below 1, lines
out of order or ranges that overlap: the engine clips, sorts and joins
those. Not tried: Windows or macOS, the IDE, a field with many lines or with
styled text, HyperXTalk or LiveCode Community 9.

### 5.24 On Linux `specialFolderPath("support")` is empty, and a path built on it starts at the root

**Symptom:** a stack keeps its files in
`specialFolderPath("support") & "/my files"`. On Linux that is `/my files`,
a folder at the root of the disk, and no error says so.
**Evidence:** OBSERVED 2026-12-26 (the engines of 5.23). `support`, `cache`,
`preferences`, `fonts` and `downloads` each gave empty on both, and on the
server engine `the result` was then "folder not found"; `documents`, `home`,
`desktop`, `temporary` and `engine` each gave a folder on both; `resources`
gave the engine's folder on the desktop engine and empty on the server
engine. DOCUMENTED: the reference's list for Linux is `home`, `desktop`,
`downloads`, `temporary`, `engine` and `resources`, and it says that a name
a platform does not support gives empty and that result. `documents` gave a
folder though that list does not name it.
**Rule:** a stack that keeps files looks at what it was given before it
builds a path on it, and has a second name to ask: `documents`, then `home`,
as spellxt's demo does (`spFolder`), or the three names of torrentxt's
client (`tcPrefFile`).
**Gate:** none. ocrxt's README and getting-started page built their folder
on `support`, with no second name, when this was written.
**Does NOT mean:** Windows or macOS, where the reference lists `support`
(DOCUMENTED; not tried here); or `downloads` from OXT-Beyond 0.2.10 on: its
server engine gave `Downloads` in the user's home, a folder that did not
exist there, so a stack still looks before it writes.

### 5.25 A script's `select` takes only in a field whose `traversalOn` is true, and a script's changes send no `textChanged` or `selectionChanged`

**Symptom:** a test that drives a window by script selects a word in a
field, and the handlers that follow act on the selection that was there
before; or it puts text into a field and the field's `textChanged` handler
never runs.
**Evidence:** OBSERVED 2026-12-26 (the engines of 5.23). Two fields, the
selection in the first; `select char 7 to 10` of the second moved the
selection there with the second's `traversalOn` true, whatever its
`lockText`, and left it in the first with `traversalOn` false, again
whatever its `lockText`: `the selectedChunk` still named the first field,
and no error was raised. On the server engine and on the desktop engine
(with `-ui`, and with a window on a virtual screen), `put ... into field`,
`set the text of field` and `select` each sent neither `textChanged` nor
`selectionChanged` to a field whose script counted them. The same day, keys
and a pointer on that virtual screen did reach spellxt's demo through those
two messages.
**Rule:** a test that plays a person sets `traversalOn` on the field it
selects in, and sends `textChanged` or `selectionChanged` itself after the
change the person would have made, as `spellxt/tests/engine-demo.lc` does;
a stack's own code calls the handler it needs after it changes a field, and
does not wait for a message.
**Gate:** none. `spellxt/tests/engine-demo.lc` sends both messages itself:
it follows this rule and is no check of it.
**Does NOT mean:** a person's typing or clicking, which send both; or
`the selectedChunk of field`, which answers for that field alone.

### 5.26 After a click in a list that takes no focus, what is typed into an empty field goes nowhere

**Symptom:** nothing is said. In serialxt's Serial Bench, in the OXT-Beyond
0.2.10 IDE: type a line and send it, click a port in the list, click the line
again (it is empty now) and type: no letter appears, and Return sends nothing.
It goes on until the caret is put back by script or the focus has been
elsewhere.
**Evidence:** OBSERVED 2026-12-26, Linux x86_64 on a virtual display: in that
IDE with the system's mouse and keyboard (xdotool), and in a stack of two
fields, with `click at` and `type`, on the desktop engines of OXT-Beyond
0.2.7-rc.6 (9.7.1-OXT) and 0.2.10. The field is still sent `keyDown` and is
still `the focusedObject`; `the selectedField` is empty. Clicking the field
again does not help, nor does `focus on` it. The UI kit's `uiInput` beside its
`uiTable` did the same.
**Why:** DOCUMENTED, engine source. Keys are typed only into the active field
(`MCField::kdown`, `engine/src/field.cpp`). A press in a list makes the field
that was typed into inactive, and a list whose `traversalOn` is false does not
become the active one in its place (`MCField::startselection`,
`engine/src/fieldf.cpp`; the comment there is dated 2014-12-08, so later
LiveCode engines should do it too: not tried). A press on a field that still
has the focus makes it active again by starting a selection in it, and an empty
field is passed over there (`MCField::mdown`).
**Rule:** where such a list stands beside a line to type in, put the caret back
when the list was clicked: `select after text of field "..."` in `mouseUp`, and
in `mouseRelease` for a press let go of elsewhere.
**Gate:** none suite-wide (work plan, suite-wide #36); Serial Bench's
`serialxt/tests/demo-drive.livecodescript` clicks and types on a display.
**Does NOT mean:** a list whose `traversalOn` is true (it takes the focus, and a
click on the line takes it back), a line with words in it (a click on it brings
the caret back), or a click on a button whose `traversalOn` is false (the caret
stays where it was).

### 5.27 On a Mac a timer can come a tenth of a second late, and a picture drawn by one comes half as often

**Symptom:** a handler that draws and then sends itself again `in 50 milliseconds`
makes nine pictures in a second and not twenty, and a test that counts them fails
on the Mac alone. The drawing is not slow and nothing is said.
**OBSERVED 2026-12-26** (a macOS 15 machine of GitHub's, OXT-Beyond 0.2.7-rc.6's
desktop engine started with `-ui`, as the ARM program and as the Intel one under
Rosetta; serialxt's native lane, jobs 160744603069 and 160786604310): Serial Bench
drew 7 to 11 pictures in a second, and the engine's own `wait 50 milliseconds with
messages`, one after the other, came to 7 to 12 in the same second. On Linux and on
Windows both come to 19 or 20. The drawing is not what takes the time: a second of the
show costs 7 to 22 ms of work on that Mac. serialxt's C tests, which use no engine, had
measured it there before: that system ended every wait late, by up to a tenth of a
second.
**Why:** INFERRED: macOS moves the timers of a program that nobody looks at so that
several end together. The engine sleeps in one of the system's waits until its next
message is due (`select` in `engine/src/dskmac.cpp`, DOCUMENTED, engine source, for
an engine started with `-ui`), so its message is as late as that wait. On Linux,
with every `select` made to end up to a tenth of a second late, the same two checks
failed with the same counts.
**Rule:** move what is drawn by the time that has gone by (`the milliseconds`), not
by a step for each message, and it plays at the right speed with fewer pictures. In
a test, hold what a timer did against waits of the same length made beside it, and
never against the clock.
**Gate:** none suite-wide; `serialxt/tests/demo-drive.livecodescript` counts its own
waits (`drTurns`).
**Does NOT mean:** that a window in front of a person on a Mac draws half as often:
with a user interface the engine waits for the system's events instead, and nobody
has measured that.

## 6. Sockets and processes

### 6.1 `socketTimeout` REPEATS while a read or write is pending
**DOCUMENTED** (LiveCode reference), relied on in shipped code: fatal only in a
handshake; on a connected stream it is an idle read and must be ignored, or a
working connection tears itself down.

### 6.2 An engine socket id is not a parseable address
**OBSERVED 2026-08-17** (offline fixtures, green in that day's suite pass on
Windows x86_64, OXT 9.6.3; the live inbound half is still owed, an S2 onionxt
leg recording a raw accepted socket id). Splitting on `:` and taking item 1
yields EMPTY for a bare IPv6 id like `::1:54321`, and a loopback guard that
treats an empty host as loopback FAILS OPEN.
**Rule:** parse by shape: a bracketed group first, else up to the LAST colon.

### 6.3 A launched child process needs `__OwningControllerProcess` to die with you
**DOCUMENTED**, used by `oxLaunchTor` so a spawned tor exits with the app. The
launch path has never run on an engine: one of onionxt's open VERIFY items
(item 8 of the still-VERIFY list in `onionxt/CLAUDE.md`; runbook row 4;
`tests/suite-closing-pass.livecodescript` leg F). It defaults
to the ports a system tor holds: runbook trap 5.3.1 (not this file's 5.3).

### 6.4 An EMPTY value into a typed `.lcb` parameter is "type conversion error"
**OBSERVED 2026-08-18** (Linux), twice, from two different demos: LCB refusing
a value that will not convert to a declared parameter type. Every public
`.lcb` handler declares its types and none has an optional parameter (630 when
filed; the gate prints today's count). In `enet-lan-chat`:

    enHostDestroy sHost          -- enHostDestroy(in pHost as Integer)
    put empty into sHost         -- ...one line later

ENet delivers a disconnect per peer (and one for a failed connect), so the
SECOND disconnect passed empty to an `Integer`: a throw, not a no-op, which
killed the poll chain and left the demo silently dead.
**Rule:** empty is not an `Integer`, `Real`, `Number` or `Boolean`: guard every
handle, above all on teardown and in harnesses (a throw costs the WHOLE run).
**Gate:** `tools/check-lcb-call-types.py` (arity, emptied handles, event keys
`_fieldKey` cannot return); it found this plus eight teardown paths that would
have turned a clean skip into a dead run.
**Does NOT mean:** that LCB cannot take empty at all. A parameter declared
`optional` is nullable: **OBSERVED 2026-11-25** (Bill Milby's note the same
day) on OXT-Beyond's Linux server engine (9.7.1-BeyondEngine), with a library
compiled by its `lc-compile`, `testParam(in pN as optional Number)` answered
`testParam(5)` with 5, `testParam(empty)` with its `pN is nothing` branch
and `testParam("7")` with 7; `testParam()` with the argument LEFT OUT threw
(885, then 219), and a plain `in pN as Number` threw on empty (899, then 219).
So LCB has no missing parameters but does have nullable ones. This family
declares none, so the rule and the gate above stand; a new binding may choose
`optional` where empty should mean "none" (`check-lcb-call-types.py` would
then need to learn it).

### 6.5 An LCB error's LINE NUMBER resolves against the source tree on disk
**OBSERVED 2026-08-18.**

    LCB Error   cannot convert value
    LCB File    .../datachannelxt/src/datachannel.lcb
    LCB Line    234

The line is read from the source the IDE can see, not necessarily the source
the installed extension was compiled from; ten lines of drift (234 vs 244)
moves this report from `if sDrainCap < pNeed then` to `if not tOk then`.
**Rule:** confirm the installed extension was packaged from the checkout being
read before reasoning from its line numbers; a visible behaviour is the cheap
proof (`dcSendText` refusing an embedded NUL with -3 needs the `kErrInvalidArg`
build). A stale cached remote ref (`origin/main`) misled this entry's first
draft.

### 6.6 RESOLVED by 6.7: the datachannel poll failure
**OBSERVED 2026-08-18** (Linux, hosting a chat in
`datachannelxt/examples/datachannel-dht-chat.livecodescript`; a second report
from Windows):

    execution error at line 178 (call: type conversion error), char 1

Line 178 is the poll dispatcher's `dispatch tName to sPollTarget with tEvent`.
Three causes produce that line indistinguishably (the dispatch refusing its
arguments, the target no longer resolving, a throw inside the handler it
reached). The pump now reports `dcPoll failed on drain #N` and
`dispatch of <name> failed` distinctly; the next run printed the DISPATCH form,
which 6.7 explains. Why the Windows report named `datachannel.lcb` line 234
(`if sDrainCap < pNeed then`) stays unexplained.
**Rule:** an engine session's whole output is its error messages: name the
value, the target and the operation (see also 5.4).

### 6.7 An event name and a handler name share ONE namespace
**OBSERVED 2026-08-18**, closing 6.6:

    Event dispatch problem: dispatch of dcLocalDescription failed: 899,258,1

DataChannelXT exports the getter `dcLocalDescription(in pPeer as Integer)`; a
dispatched message resolves exactly like a call, so dispatching the EVENT
reached the getter with the event Array. An unhandled dispatch is not an error,
so it hid: `datachannel-loopback`'s `on dcLocalDescription` never fired once,
`datachannelxt/docs/getting-started.md` taught the same shape, and the suite
harness stayed green because it compares `tEvent["name"]` and never dispatches.
**Rule:** a dispatched event name must never equal a public handler name in the
emitting module; when they collide, rename the EVENT. **Gate:**
`tools/check-lcb-call-types.py` check 4, over every module's `_eventName`, the
historical case pinned in `tools/test-lcb-call-types.py`.

### 6.8 `open secure socket` works, and that is NOT the same as "TLS verifies"
**OBSERVED 2026-08-24** (Windows x86_64, OXT 9.6.3; dated by the RUN, not the
commit a day later), the suite's first secure socket.
`nostrxt/src/nostr-relay.livecodescript`'s `nxrConnect` secure branch against a
public Nostr relay:

    connecting to wss://nos.lol (handle 1)
    relay 1: open
    identity ready: npub154kp062... / signed event 33f9b9a3...
    nxEventVerify: the event verifies / published a4a3fe9d... / ok a4a3fe9d...: true

Settled: `open secure socket to <host:port> with message <name>` exists,
connects asynchronously and fires its message like the plain form; persistent
`read from socket ... with message` plus `write to socket` carry an RFC 6455
byte stream over it.
**Does NOT mean TLS verifies.** Success against a good host is consistent with
both "verified the chain" and "verified nothing", and no bad certificate has
been offered. Unmeasured: refusal of an invalid or self-signed certificate, the
root store, the hostname check, `the sslCertificates`, SNI, TLS versions, and
how a failure is delivered (`socketError` is assumed). Treat code that would be
unsafe under "no verification" as unsafe. The plain `ws://` branch of the same
handler has never run. **Gate:** none possible headlessly; only a deliberately
bad certificate can move this entry (`nostrxt/docs/07-capabilities-required.md`
gap #2; `VERIFY (on-engine)` at the call site).

### 6.9 The Internet library (libURL) speaks https, delivers chunked bodies whole, and keeps the LAST reply's headers
**OBSERVED 2026-09-15/16** (the user's OXT engine, libURL 1.2.0; platform not
recorded), from archivext's demo (now in its own repository). Not the suite's
first libURL contact: coinxt's wallet recorded its Esplora-over-clearnet
transport (`load URL ... with message`, https to blockstream.info) on an
engine on 2026-09-02, as a reported testnet receive and then firing on both
chains in a pasted log (`coinxt/CLAUDE.md`, the 2026-09-02 entries). What the
archivext runs add:

- **`load URL "https://..." with message` and `put URL "https://..."` both
  work** (async: a 400, then a watchdog timeout on one broad query; blocking:
  three HTTP 200s with real JSON, each with `Server: nginx/1.31.3` and
  `Strict-Transport-Security`). The 6.8 caveat applies: no bad certificate has
  been offered to libURL.
- **A `Transfer-Encoding: chunked` body arrives whole**: 196,716 bytes through
  `put URL`, one JSON document; no reply carried `Content-Length`.
- **`libURLLastRHHeaders()` is the last reply RECEIVED, not the last request
  MADE**: after an unanswered request it still carried the previous reply's
  `Onion-Location`, so headers beside a failure quote an earlier success (5.10).
- **A second load of a URL still loading is refused** (`the result`:
  `URL is currently loading`); a load whose watchdog gave up is STILL loading,
  so the next request fails instantly and reads like a site error.
  `unload URL` cancels it (DOCUMENTED; the refusal was seen once, before the
  unload landed).
- **`libURLSetCustomHTTPHeaders` replaces the whole default header set**
  (DOCUMENTED); `httpHeaders` ADDS. The one request using it drew the 400,
  INFERRED as the cause at best (the query also timed out without it).
- **The async success path delivers (2026-09-16)**: four
  `load URL ... with message "axUrlDone"` requests across three families each
  reached the handler with the URL matching its request, so correlation by URL,
  the `cached` status, `URL x` for the body and `unload URL` after it held on a
  reply that ARRIVED; an empty result page came back as a normal reply.
- **Some archive.org queries answer in under a second** (17,098,672 hits for
  `mediatype:(movies OR video OR television)`) **and others go silent for 30
  s** (the same OR-ed with 26 `identifier:` terms in a `mediatype:collection`
  clause). That is the site, but a 30 s silence looks like an engine fault
  without a watchdog and a cheaper second request.

**Gate:** none possible headlessly. The narrowed questions (a bad certificate;
`unload` freeing the URL; the async `item` kind) moved with archivext.

### 6.10 `read from socket ... until crlf` returns the CRLF with the data
**OBSERVED, undated**: the family's living-gotcha log (`onionxt/templates/CLAUDE.md` section 16, byte-identical in `coinxt/templates/`), whose seed entries are "confirmed on-engine in the family" from before the suite existed; this tree has carried them since its assembly (327235a, 2026-08-07) and no run date survives, so none is asserted. Promoted here 2026-09-24. A line read with `until crlf` failed equality
and suffix comparisons that looked obviously correct: the engine returns the
delimiter as part of the data.
**Rule:** strip the line ending before parsing (one shared helper).
**Gate:** none.

### 6.11 A `read from socket` with no quantifier STREAMS
**OBSERVED, undated**: the family's living-gotcha log (`onionxt/templates/CLAUDE.md` section 16, byte-identical in `coinxt/templates/`), whose seed entries are "confirmed on-engine in the family" from before the suite existed; this tree has carried them since its assembly (327235a, 2026-08-07) and no run date survives, so none is asserted. Promoted here 2026-09-24. `read from socket s with message "x"` with no
`until` / `for` delivers whatever bytes are available, chunk by chunk, as they
arrive; it does NOT wait for the peer to close.
**Rule:** treat it as a streaming read and frame by length or delimiter
yourself. **Gate:** none.

### 6.12 A failed `accept connections` bind shows ONLY in `the result`
**OBSERVED, undated**: the family's living-gotcha log (`onionxt/templates/CLAUDE.md` section 16, byte-identical in `coinxt/templates/`), whose seed entries are "confirmed on-engine in the family" from before the suite existed; this tree has carried them since its assembly (327235a, 2026-08-07) and no run date survives, so none is asserted. Promoted here 2026-09-24. A local listener "worked" (nothing thrown) and
every connection to it died; behind an onion service, every visit returned an
empty response. The bind had failed (Windows 10013 WSAEACCES, a port range
reserved under Hyper-V / WSL2 / Docker; 10048 WSAEADDRINUSE, in use) and said
so only in `the result`, which was never read.
**Rule:** read `the result` immediately after `accept connections on port N
with message "x"` and fail closed with a reason that lets the user pick
another port. **Gate:** none.

### 6.13 A refused connection on Windows arrives as "Error 10061 on socket" through `socketError`
**OBSERVED, undated**: the family's living-gotcha log (`onionxt/templates/CLAUDE.md` section 16, byte-identical in `coinxt/templates/`), whose seed entries are "confirmed on-engine in the family" from before the suite existed; this tree has carried them since its assembly (327235a, 2026-08-07) and no run date survives, so none is asserted. Promoted here 2026-09-24; onionxt's ledger lists `socketError` reaching
the library and failing closed on 10061 and 10013 among its confirmed engine
facts (`onionxt/CLAUDE.md`, item 7). WSAECONNREFUSED: nothing listens on
that port.
**Rule:** an environment condition (service not running, wrong port) handled
on the `socketError` path: surface it cleanly, never treat it as a crash.
**Gate:** none. The engine owns the `socketError` name (the root CLAUDE.md's
engine socket names).

### 6.14 `open file ... for write` TRUNCATES, per the reference and the engine source; the tree has said it does not
**DOCUMENTED 2026-09-24**, against a claim the tree carries as fact. The
LiveCode dictionary (`docs/dictionary/command/open-file.lcdoc`, livecode
`develop`) says write mode "replaces the file's contents from the starting
point to the end of the file" and warns that LiveCode "will erase them even if
you do not write to the file after opening it". The engine source agrees:
`engine/src/dsklnx.cpp` and `dskmac.cpp` open write mode with
`fopen(path, IO_WRITE_MODE)`, which is `"wb"` / `"w"` (C truncates to length
zero), and `dskw32.cpp` maps `kMCOpenFileModeWrite` to `CREATE_ALWAYS`
(Windows truncates an existing file). OXT's own file layer was not read; it
forks LiveCode 9.6.
The OPPOSITE claim - "`open file ... for binary write` does NOT truncate in
this engine (it overwrites from offset 0 and leaves any longer tail in
place)" - stands in two save paths' comments (`qsEditWriteRoute` in
`nocloud/src/nocloudquickshare.livecodescript` and
`torrentxt/examples/torrent-quickshare.livecodescript`) and was repeated in
OPEN-DECISIONS' blockchain summary. It is **UNEVIDENCED**: no dated run, no
reference; it arrived with the suite's assembly (327235a, 2026-08-07) from a
pre-suite repository. nocloud's own append route calls the same write route
the one that "creates/truncates". The house safe-write it motivated,
delete-then-recreate, is correct under either reading, which is why nothing
has broken.
**Rule:** do not rely on either behaviour for correctness. Delete first (the
house form) or, better, write a sibling temporary file and `rename` it over the
target, and read `the result` after each step. Neither in-place form is
crash-safe: a process that dies between the open and the last write leaves an
empty (truncating) or missing (delete-first) file either way; only the rename
form keeps the old bytes until the new ones are whole.
**Gate:** none. **Probe** (runbook S1, the work plan's optional measurements):
write 10 bytes to a scratch file, `open file f for binary write`, write 3
bytes, `close file f`, then `put the number of bytes of URL ("binfile:" & f)`:
3 means the reference holds (promote this entry to OBSERVED and correct the two
comments), 10 means the tree's claim holds for this engine (record it here as
a divergence).
**Does NOT mean:** `for update` (`"r+b"`, no truncation: writes land at the
position and keep the bytes beyond them) or `for append` (writes at the end).

### 6.15 OXT-Beyond's server engine lists a listener and never delivers a connection to it
**OBSERVED 2026-11-21** on OXT-Beyond 0.2.7-rc.6's server engine
(`server-community`, 9.7.1-OXT, Linux x86-64). A `.lc` script ran
`accept connections on port 23999 with message "gotConn"`: `the result` was
empty and `the openSockets` listed `23999`. The script then waited six seconds
in `wait 20 milliseconds with messages` steps (and again in 500 ms steps)
while `curl -m 3` asked the port for a page: curl timed out (exit 28) and
`gotConn` never ran. It cost curlxt's desktop demo its first engine harness:
the demo serves its own scenes, so it cannot run on the engine
`curlxt/tests/engine-selftest.lc` uses.
**Rule:** a headless run that must SERVE on the engine's sockets runs on the
desktop engine with `-ui` (6.16). **Gate:** curlxt's native lane runs its
demo there (`curlxt/tools/run-engine-demo.py`).
**Does NOT mean:** that the server engine has no network: libcurl's own
sockets, inside the curlxt extension, ran HTTP, `ws://` and `wss://` on it the
same day. The engine's own outgoing `open socket` was not tried there.

### 6.16 The desktop engine started with `-ui` runs a script-only stack with no display, sockets included
**OBSERVED 2026-11-21** on OXT-Beyond 0.2.7-rc.6's desktop engine
(`standalone-community` from its `linux-x86_64-binaries` archive, 9.7.1-OXT,
Linux x86-64, no `DISPLAY`). `standalone-community -ui file.livecodescript`
opened the script-only stack and sent it `startup`, `preOpenStack` and
`openStack`. In it, `send ... in` timers, `accept connections`,
`read from socket ... with message`, `write ... to socket ... with message`,
`load extension from file` (with `the revLibraryMapping` naming the
library), `create stack`, `set the script`, `go invisible stack`, controls and
their properties, and `export snapshot from card` all worked;
`write ... to stdout` reached the console and `quit N` set the exit status.
curlxt's desktop demo ran start to finish on it, its server serving every
scene (26 checks, `curlxt/tests/engine-demo.livecodescript`).
**Rule:** for a headless run that needs the engine's own sockets or a stack
with controls, use the desktop engine with `-ui`. Its only libraries beyond
the C runtime are FreeType, fontconfig and their usual companions (zlib,
bzip2, libpng, brotli, Expat), which a stock Ubuntu runner has; no GTK and
no display server. **Gate:** curlxt's native lane
(`curlxt/tools/run-engine-demo.py`).
**Does NOT mean:** that such a run checks what is drawn: a snapshot can be
taken, but nothing here has compared one with a screen, so a stack's look
still needs a pass on one.

### 6.17 LCB's `Integer` is `Number`: a fraction passes in whole and is TRUNCATED where it becomes a C integer
**OBSERVED 2026-11-21** (Linux x86_64, OXT-Beyond 0.2.7-rc.6, engine "9.7.1-OXT"):
in the standalone engine, the Script call `midiNoteOn tOut, 1, 60.6, 100` into
`public handler midiNoteOn(... in pNote as Integer ...)` neither throws nor
rounds: the note sent is 60 (`903c64`), and 99.99 and 127.9 send 99 and 127.
Under lc-run the same day, a handler `in pValue as Integer` returned 60.6
unchanged; `put 60.6 into tC` (a `CInt`) gave 60, and -60.6 gave -60; `the code
of (the byte with code (60.6))` is 60, and of 127.9 is 127.
**Why** (DOCUMENTED, source): lc-compile emits `Integer` and `Real` as the
builtin `Number` (`toolchain/lc-compile/src/emit.cpp`, `EmitIntegerType`, under
"TODO: Real / Integer types"), so a typed `Integer` parameter asks only "is it a
number". The cut happens where the number becomes a C integer: libfoundation's
`DoExport` for an integral foreign type (`foundation-foreign.cpp`) is a C cast,
which truncates toward zero. `MCNumberFetchAsInteger` (`foundation-number.cpp`)
ROUNDS half away from zero, but on other paths: do not generalise from it.
**Cost:** nothing broke; midixt's boundary test found it. A computed value
(a slider's `thumbPosition / 100 * 127`) lands one step low, and nothing says so.
**Rule:** round in script (`round(x)`) where you mean the nearest whole number;
an `Integer` in a public `.lcb` signature does not refuse a fraction, and the
binding behind it may hold 60.6 until the value reaches C.
**Gate:** `midixt/tests/lcs/boundary_test.livecodescript`
(`TestFractionalIntoIntegerTruncates`) pins the Script-to-byte path in the
engine. oscxt's binding cuts an `i` value the same way on purpose (toward zero,
as ShowControl's `strtol` did).
**Does NOT mean:** that anything converts: empty or non-numeric text into an
`Integer` is a hard error (6.4). Nor that an out-of-range number wraps:
`DoExport` throws a numeric overflow for a value outside the C type's range
(the source; OBSERVED the same day for `the byte with code (-1)`, whose
parameter is a C unsigned integer: 2.13).

### 6.18 A `ZString` a foreign handler RETURNS is `free()`d by the engine
**OBSERVED 2026-11-21** (Linux x86_64, OXT-Beyond 0.2.7-rc.6, lc-run): a module
binding `getenv` twice, `returns optional Pointer` and `returns optional
ZStringNative`, ran the Pointer call clean and died on the FIRST ZString call,
`free(): invalid pointer` and an abort (two runs), or a segfault (a third). getenv's
pointer is into the environment, which nobody may free. ShowControl met the same
on its first lc-run (a static buffer returned as a ZString by `oscLastError()`
crashed the VM; its CLAUDE.md, pre-suite, undated).
**Why** (DOCUMENTED, source): the C string types are one foreign descriptor whose
`finalize` is `__cbuffer_finalize`, a plain `free()` of the pointer
(`libscript/src/module-foreign.cpp`, `com_livecode_foreign_Initialize`), so the
value the call returns OWNS what it points to.
**Rule:** return a `ZString` only for memory the callee `malloc`ed and hands
over (`realpath(path, NULL)` qualifies). Static, library-owned or borrowed text
(`dlerror`, `getenv`, a module buffer) comes back as a `Pointer`, copied with
`MCStringCreateWithCString` (oscxt's and midixt's `_dl_error()`), or through a
caller-allocated buffer (every string their shims return).
**Cost:** box2dxt's `b2LoadNativeLibError()` bound `dlerror` as `optional
ZStringNative` (`box2dxt/src/box2dxt.lcb`). OBSERVED 2026-11-21 under lc-run,
three runs alike: the first call after a failed `b2LoadNativeLib` answered
empty (6.19), a second failure's reason came through, and the process then
aborted with `free(): double free detected in tcache 2`: the engine had freed
glibc's dlerror buffer, which glibc frees itself. Fixed the same day (the
reason is read at the failure as a `Pointer`, copied and kept); box2dxt's
harness v36 asserts it on Linux (`stTestLoaderErrorKept`), where no engine has
run it yet. Work plan 2.8.
**Gate:** the unified checker's check 24 (2026-11-21) refuses a foreign handler
that returns a `ZString` unless its C symbol is in `ZSTRING_RETURN_CALLER_FREES`
(`realpath` alone), fixture-tested in `tools/test-checker.py`. ShowControl's own
checker had the rule; the suite's unified checker, which replaced it when
ShowControl joined, did not, and box2dxt's bind, which no checker of its
lineage ever refused, was found while restoring it.
**Does NOT mean:** a `ZString` PARAMETER is unsafe: the engine makes and frees
its own copy for the call. Nor that `nothing` is a problem: a NULL return is
`nothing` and frees nothing.

### 6.19 A foreign handler is bound on its FIRST call, and a pending `dlerror()` does not survive that bind
**OBSERVED 2026-11-21** (Linux x86_64, OXT-Beyond 0.2.7-rc.6, lc-run): a
binding that reads `dlerror()` when a script asks, as ShowControl's
`oscLoadNativeLibError` and `midiLoadNativeLibError` did and box2dxt's
`b2LoadNativeLibError` did, answered EMPTY the first time it was asked after a
failed load, and empty again when asked twice; a SECOND failed load's reason
came through. oscxt's and midixt's `TestLoadNativeLibErrorIsKept` against
ShowControl's code: `not ok - and the FIRST reason asked for names it`, `not ok
- and asking again gives it again` (3 not ok of 10 each, the third the NUL
refusal it never explained). So the reason a script most needs, the first
one, was never delivered.
**Why:** the engine binds a foreign handler lazily, on its first call, by
looking the symbol up with `dlsym` (DOCUMENTED: libscript `script-instance.cpp`,
`__MCScriptResolveForeignFunctionBindingForC`, through `MCSLibraryLookupSymbol`).
The `dlerror` handler's first call comes after the failed `dlopen`, so its own
bind is a dynamic-linker call between the failure and the read, and glibc's
pending error does not outlive it (INFERRED from the observation: the second
failure, read through an already-bound handler, arrived whole). macOS: not
examined.
**Rule:** read `dlerror()` AT the failure, in the handler that called `dlopen`,
copy it and keep it; and call every handler that read needs once BEFORE the
`dlopen` (`dlerror` itself, which also clears an older error, the POSIX idiom,
and the string copy on a one-byte empty C string), so nothing binds in
between: `bindLoaderErrorPath()` in `oscxt/src/osc.lcb`, `midixt/src/midi.lcb`
and `box2dxt/src/box2dxt.lcb`.
**Gate:** oscxt's and midixt's `TestLoadNativeLibErrorIsKept` (their LCB suites,
each test in a fresh lc-run, in `native-oscxt.yml` and `native-midixt.yml`);
box2dxt's harness v36 `stTestLoaderErrorKept` on a Linux engine (not yet run).
**Does NOT mean:** `dlopen` itself misbehaves, or that a binding is unsafe once
every handler it uses has been called: the loss is only the error text pending
across a first bind. Windows has no `dlerror`, and none of these loaders is
called there.

### 6.20 On Windows an accepted socket is named after its HANDLE, and the next connection gets that handle at once
**OBSERVED 2026-11-21** on OXT-Beyond 0.2.8-dp.1's IDE engine (Windows x86-64,
the maintainer's PC); the mechanism is read in the engine source. curlxt
Live's server (`accept connections`, then `write ... to socket ... with
message`, then `close socket` once that write was done) answered requests
that curlxt made from the same engine, one after another: one request in
four came back as libcurl's "Empty reply from server" (error 52) in under
90 ms, GETs and HEADs alike, with nothing in the server's log. `the
openSockets` named the accepted sockets `127.0.0.1:2912`, `127.0.0.1:4492`
and `127.0.0.1:4508`: socket handles, multiples of four, where a client's
port would be. It cost the demo's first Windows picture its HEAD tile.
In the source (`engine/src/opensslsocket.cpp`): on Windows `acceptone()`
names the socket `"%s:%d"` from the address and `newfd`, the HANDLE; on the
other platforms the name carries the client's port. On Windows every socket
also asks for FD_CLOSE (`setselect`), and on it the engine closes the handle
itself (`w32dcw32.cpp`: `readsome()`, then `doclose()`, whose
`deletewrites()` calls `closesocket`) and queues `socketClosed`. So: the
client reads its answer and closes; the engine frees the handle; the next
connection is accepted on that handle, under the same id; then the server's
queued "written" message runs `close socket` on the id, and `close socket`
finds the NEW connection (`IO_findsocket` takes the first socket of that
name, after `IO_cleansockets` has swept the old, closed one from the list).
**Rule:** a server never closes a connection by its id at a moment its
client may already have closed it. Let the client close ("Connection:
close", a WebSocket close frame); on `socketClosed` or `socketError` forget
the connection without `close socket`; close a client that never closes only
by a serial the server gave that connection when it was accepted (the id
alone cannot say which connection it is), and only after it has had seconds
to close (a serial knows only the accepts the script has been sent, so a
close and a new connection both still queued would fool it); and treat an
accepted id the server still holds as a new connection. **Gate:** curlxt Live's boot
self-check holds its own server to this (`cdSrvTakeId`, `cdSrvReap`).
Nothing checks the suite's other script servers yet (work plan 1.2 #34).
**Does NOT mean:** that ids repeat on Linux or a Mac. There the id is the
client's address and port (the same source), and curlxt Live's Linux runs,
hundreds of connections a run, never lost one; a Mac was not tried. Nor
that a server may never close first: the hazard is only a close by id that
can run after the client has closed.

### 6.21 A datagram listener lists ONE MORE socket per sender it hears, and closing the listener leaves them listed, with a thread spinning
**OBSERVED 2026-11-21** on Windows (OXT-Beyond 0.2.8-dp.1's IDE on the
maintainer's PC, runbook section 8) and the same day on Linux x86_64
(OXT-Beyond's headless engine 9.7.1-OXT build 25923, `-ui`). The Art-Net and
OSC showcases listen with `accept datagram connections on port N with message
...` and send to themselves through `open datagram socket to
"127.0.0.1:N"`. On Windows, while the Light Board ran, `the openSockets`
listed a third name beside `6454` and `127.0.0.1:6454`: `127.0.0.1:55205`,
the address its board sent from. A second after its window closed, by either
kind of close, the other two were gone and that one was still listed; it
went only when the stack was deleted. On Linux both showcases did the same,
one name more for each open and close: `got:
"127.0.0.1:49242,127.0.0.1:32910"`, `want: ""` (oscxt's and artnetxt's
`TestAClosedWindowStopsItsShow`, strengthened, against the showcases at
8359560). A show the IDE keeps in memory after its window closes keeps the
names as long. And a name left listed is not idle: on Linux, a script that
heard one sender and then closed its listener left one engine thread using a
whole core, 298 of 300 ticks of CPU over the next three seconds, against 2
when it closed the sender's name first (a probe run in the same engine,
2026-11-21). The shipped OSC and Art-Net self-tests' stops left such a name
too (`TestShippedSelfTestTier2`, strengthened: `got: "127.0.0.1:54396"`).
**Why:** DOCUMENTED, engine source `engine/src/opensslsocket.cpp`,
`MCSocket::readsome`: a datagram arriving on an accepting socket from a
sender that no listed socket is named after makes a socket named
`host:port` for that sender, with no message, sharing the listener's
descriptor, so that a script can `write ... to socket "host:port"` to
answer from the listener's port (`MCS_write_socket` `sendto`s through it).
`deletewrites` closes a descriptor only when the socket is not shared, so
closing the listener leaves the sender's name listed, and closing the
name leaves the listener open; `IO_freeobject` closes both when the object
that accepted is deleted, which is why deleting the stack cleared it. The
spin: off Windows, a socket thread (`MCSocketsPoll`) puts every listed
descriptor into one `select`, and a closed one fails it at once, so the
thread loops without waiting (INFERRED from the source; Windows polls its
sockets in its main loop, `dskw32.cpp`, not examined). And at quit `X_close`
deletes every socket without the socket list's lock, and only later stops
that thread (`MCSocketsFinalize`), so a thread spinning then can write into a
socket already freed (INFERRED from the source). artnetxt's work plan row 8
is the likeliest case: an Art-Net engine test that closed its listener after
hearing the show, and so left such a name, never exited in 5 of 355 runs (in
the two that gdb examined, glibc found the heap corrupt as the engine freed
its objects at quit); once the test and the show closed their senders' names
first, none of 700 runs failed (2026-11-21, Linux; 350 of them counted by the
test's own PASS line).
**Rule:** a script that listens remembers each sender its message hears
(the handler's first parameter) and, when it stops, closes those names
that are still in `the openSockets`, first, while the listener is open, and
then the listener: `osdStop` in `oscxt/examples/osc-show-surface.livecodescript`,
`albStop` in `artnetxt/examples/artnet-light-board.livecodescript`, and the
self-tests' `oscStopSelfTest` and `artnetStopSelfTest`. A test runner that
starts an engine per test closes whatever a test left listed before that
engine quits, as the three ShowControl members' runner does
(`scCloseLeftSockets` in each one's `tests/lcs/_runner.livecodescript`). With
the rule, the Light Board and the Art-Net self-test left nothing listed on
Windows (2026-11-21, runbook section 8).
Never write to a sender's name after its listener has closed: the name keeps
the closed descriptor's number, so the write goes to whatever holds that
number by then (INFERRED from the source, not run). A helper that opens a
socket only when its name is not listed, as `scArtnetEnsureSocket` and
`scEnsureDatagramSocket` do, writes through a sender's name when one is
listed: an Art-Net node that answered on 6454 is then sent to from the
listener's port, which works while the listener is open (INFERRED, not
run).
**Gate:** oscxt's and artnetxt's `TestAClosedWindowStopsItsShow` (each
showcase's engine suite) and `TestShippedSelfTestTier2` (their UDP suites),
in `native-oscxt.yml` and `native-artnetxt.yml`: no name is left in `the
openSockets` after either kind of close, or after the self-test's stop. Each
failed against the code before the fix. `TestTheRunnerClosesWhatARunLeftListed`
in the same UDP suites leaves a sender's name on purpose and asserts that it
is listed after its listener closed, then that the runner's handler closes it.
**Does NOT mean:** a socket opened with `open datagram socket to` makes one:
only an ACCEPTING datagram socket does, for a sender it has not seen, and one
sender makes one name, however many datagrams it sends (each showcase sent
hundreds and left one per open).
**Fixed in OXT-Beyond 0.2.8-dp.3**, DOCUMENTED from its commit 1cf35f3e
(2026-11-22, its pull request 628) and not run here: a listener that closes its
descriptor marks the sender sockets sharing it orphaned; they stay listed in
`the openSockets`, as in LiveCode, but go into no `select`, so the socket
thread no longer spins; a write to one answers "error sending datagram" instead
of writing to whatever holds the number by then; a listener that hears an
orphan's sender takes the name back; and `X_close` frees the sockets under the
socket list's lock. Its tests (`tests/lcs/core/network/datagram.livecodescript`
in OXT-Beyond) failed on 0.2.8-dp.2.1, by the commit. The rule above stays: the
names are listed until closed on every engine, and a script that closes them
leaves nothing behind.

### 6.22 Two engines can both accept datagrams on one port, and neither hears that the other has it
**OBSERVED 2026-11-21** (Linux x86_64, OXT-Beyond's headless engine 9.7.1-OXT
build 25923, `-ui`): two engine processes each ran `accept datagram
connections on port 47555`, and `the result` was empty for both; a third sent
100 datagrams from one socket, and all 100 reached the first, none the second.
It cost a false alarm: the Art-Net showcase's engine suite, run while another
copy of the same suite ran, failed `every packet sent arrived` and `the rig
holds all 512 levels the board sent` in three tests and passed alone: by the
mechanism below, each show's packets could reach the other's rig.
**Why:** DOCUMENTED, engine source `engine/src/opensslsocket.cpp`,
`MCS_accept`: it sets `SO_REUSEADDR` and, where it exists, `SO_REUSEPORT` on
the socket before `bind`, so a second listener that sets them too is not
refused, and Linux gives each sender's datagrams to one of the listeners.
Windows and macOS: not examined.
**Rule:** an empty `the result` after `accept datagram connections` does not
mean the port is yours alone. A stack that falls back to the next port when
one is taken (the Art-Net showcase's 6454 to 6464, the OSC showcase's 9000 to
9009) moves on only for a holder that did not set those options; two OXT
engines on one machine are given different ports by whoever starts them. Two
copies of a showcase's engine suite are never run at once on one machine:
the showcases listen on their own fixed ports, whatever `--port-base` says
(the collision above came with a different `--port-base`).
**Gate:** none.
**Does NOT mean:** a port held by a program that does not set
`SO_REUSEPORT` is shared: there, by Linux's rule for the option, the second
`bind` fails and `the result` says so (6.12; not run here).

### 6.23 The server engine's `wait` keeps a processor core busy when its standard input is at its end
**OBSERVED 2026-12-26** (Linux x86_64, OXT-Beyond 0.2.7-rc.6's
`server-community`, 9.7.1-OXT): a `.lc` file whose one statement of note was
`wait 2 seconds` used 2.0 seconds of processor time (0.7 user, 1.3 system)
with its standard input `/dev/null`, a regular file or a pipe whose writer had
gone, and 0.04 seconds with an open pipe or with standard input closed.
`wait ... with messages` did the same. Under `strace` the busy one made 11,826
calls of `pselect6`, each returning at once with descriptor 0 readable. The
wait still ended on time. It put serialxt's own port thread under suspicion,
which had made 2,384 polls in 17 seconds of the same kind of run.
**Why:** DOCUMENTED, engine source `engine/src/dsklnx.cpp`, `Poll`: unless
the engine was started with `-ui` it adds the descriptor it is given to the
set it selects on, which with no display is 0, and nothing reads from it
there. At its end, standard input is always ready to read, so the select
never sleeps.
**Rule:** do not read a busy core in a server-engine run as the extension's:
start the same script with `sleep 60 |` in front of it, or with `<&-` after
it, and measure again. **Gate:** none.
**Does NOT mean:** that a wait there is wrong or late, nor that the desktop
engine does it: started with `-ui` (6.16) it used 0.03 seconds with the same
`/dev/null`. A web server gives a script its own standard input, and what one
gives was not examined here.

### 6.24 On a Linux machine without GLib the server engine crashes at its first `wait`
**OBSERVED 2026-12-26** (Linux x86_64, OXT-Beyond 0.2.7-rc.6's
`server-community`, 9.7.1-OXT): `server-community exiting on signal 11`, and
exit status 255, at the first `wait` of a `.lc` file, `wait 10 milliseconds`
included, on a machine that has no `libglib-2.0.so.0`. What the script had
put before the `wait` came out; a script with no `wait` ran to its end. With
the library there the same file runs. It stopped the engine in serialxt's
virtual machine (`serialxt/tests/vm/run.py`), which held what `ldd` names for
the engine: `ldd` does not name GLib.
**Why:** DOCUMENTED, engine source: every wait calls `g_main_context_prepare`
(`engine/src/dsklnx.cpp`, `Poll`), one of the functions the engine looks up by
name in a library that may not be there (`engine/src/linux.stubs`), and an
empty pointer when it was not. Nothing asks first, though the server build
means to run without GLib (the comment in `MCNewFontlist::create`,
`engine/src/lnxflst.cpp`).
**Rule:** install GLib beside the server engine (`libglib2.0-0t64` on Ubuntu
24.04, `libglib2.0-0` on Debian 12), above all in a small container image,
which seldom has it. **Gate:** none; the virtual machine's builder stops by
name when the machine it runs on has no GLib to give.
**Does NOT mean:** that the server engine needs a display or GTK: it ran every
serialxt test with GLib and no display. The desktop engine was not tried
without it.

### 6.25 On macOS the server engine ends a printed line with a CR alone, and `url "file:"` ends one so too
**Symptom:** a tool that reads the engine's output finds one very long line, or
nothing: `grep '^SUMMARY'` answers no while the text is there. And a text file
a stack wrote on a Mac is one line to a C library that reads it.
**OBSERVED 2026-12-26** (macOS on Apple silicon, OXT-Beyond 0.2.7-rc.6's
`server-community`, 9.7.1-OXT; spellxt's native lane, run 51925070005): 225
lines written with `put ... & return` came out with no line feed among them.
The lane dropped every CR, as it does for Windows' CR LF, and so failed a run
in which every check had passed. The same script's lines end LF on Linux and
CR LF on the Windows engine under Wine.
**Why:** DOCUMENTED, engine source: a Mac's native line end is still the CR of
the systems before Mac OS X (`__CR__` in `libfoundation/include/foundation.h`).
What the server engine prints ends so (`MCServerOutputLineEnding`,
`engine/src/srvoutput.cpp`), and so does text put into a `url "file:"` or
written to a file opened for text (`MCFilesTextLineEndingStyle`,
`engine/src/exec-files.cpp`). The file half was OBSERVED that day in the lane's
next run (51932308128): `url "file:"` ended a line with a CR on the Mac, for
the Apple silicon and the Intel program alike, with CR LF on Windows and with
LF on Linux.
**Rule:** in what reads an engine's output make a CR a line's end
(`tr '\r' '\n'`, Python's `splitlines()`), never drop it. Write a file that
anything but an engine will read with `url "binfile:"`; OXT-Beyond 0.2.10 also
has `set the textLineEndings to "lf"`.
**Gate:** none suite-wide. `spellxt/tests/engine-selftest.lc` writes a word list
with `url "file:"` and prints which line end it found.
**Does NOT mean:** a fault in reading: `url "file:"` takes all three line ends
on every platform, so a stack that writes and reads its own file never sees
this.

### 6.26 Before OXT-Beyond 0.2.4 a caught conversion error comes back at the next call into an extension
**Symptom:** `cannot convert value` (864) for a call with nothing wrong in it. An
earlier call had a value that would not convert (6.4), a `try` caught that
error, and this is the same error once more.
**OBSERVED 2026-12-26** with spellxt: `spellCheck(empty, "hello")` threw and was
caught, the next call, `spellCheck(0, "hello")`, threw too, and the one after it
worked. So it was in LiveCode Community 9.6.3's app engines on Windows 11 (64-bit
and 32-bit), in OpenXTalk Lite 1.15's (9.7.1-OXT, 64-bit) and in OXT-Beyond
0.2.4-rc.6's Linux engines; 0.2.9 on Windows and 0.2.7-rc.6 and 0.2.10 on Linux
went on. It ended spellxt's self-test at 151 of its 227 checks, and the message
named a line that had no fault. serialxt's met it the same day on both IDEs'
64-bit engines, on Windows 11 and under Wine: after `serialSetBaud(tPort,
"fast")` the call that threw was `serialABIVersion()`, which takes nothing.
HyperXTalk's engine for 64-bit Windows apps (0.9.14) has it too: under Wine, with
serialxt, three times of three, on 2026-12-27.
**What it strikes** (0.2.4-rc.6, with a small module beside spellxt): the next
handler of ANY extension that calls into a library, or only adds two numbers. A
handler that just gave its parameter back went through and left the error
waiting, and so did a `wait` and a new stack with a field. Two wrong values in a
row came back as one error. An error that an extension throws itself does not
come back, nor does one for a parameter left out.
**Why:** DOCUMENTED, engine source: the conversion throws an LCB error, and the
engine then threw its own and left LCB's pending; a foreign handler that finds
one pending counts as failed (`MCErrorIsPending`,
`libscript/src/script-execute.cpp`). OXT-Beyond drops it since its commit
254ff2b65c (2026-10-09, first in 0.2.4-rc.7).
**Rule:** check a value before it goes into a typed parameter. A `try` around the
call is not enough in a stack that LiveCode Community 9 or OpenXTalk may run. A
test that makes the error on purpose makes one more call after it, in a `try` of
its own.
**Gate:** none. `spellxt/tests/engine-selftest.lc` does so, and an INFO line says
when the engine has this; serialxt's does it in `dropLeftover`.
**Does NOT mean:** that `try` fails there: it catches the first error, and the
second as well. Nor that text is refused where a number belongs: `"19200"` is
19200 on all of these engines.

## 7. How to add to this file

Add an entry with the next free number in its section (never reuse or
renumber one), carrying: (1) **the symptom verbatim**, error text included - it
is what the next person searches for; (2) **what it cost** or broke; (3) **an
honest evidence class** with the run's date; (4) **the gate** that holds it,
if any, so a reader knows whether they are protected or merely warned; (5)
**what it does NOT mean** - the neighbouring construct that is fine (`return`
in a catch, the one-argument call form); omitting it turns a rule into
superstition. Member-specific gotchas stay in that member's `CLAUDE.md`; this
file is for behaviour of the ENGINE, which is the same everywhere.
