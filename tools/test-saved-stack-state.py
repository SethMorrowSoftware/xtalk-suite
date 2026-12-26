#!/usr/bin/env python3
"""test-saved-stack-state.py - prove tools/check-saved-stack-state.py: that it
refuses a script local only a window's build fills, in each form a stack here
asks whether its window is built, and that it lets the ways out of it pass.

The first case is the one that shipped: start-here.livecodescript without
slRefill, which fills its list again, as it was until 2026-12-26.

USAGE
    python3 tools/test-saved-stack-state.py
"""

import contextlib
import importlib.util
import io
import os
import re
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
spec = importlib.util.spec_from_file_location("check_saved", os.path.join(HERE, "check-saved-stack-state.py"))
GATE = importlib.util.module_from_spec(spec)
spec.loader.exec_module(GATE)

bad = 0
count = 0


def run(text):
    """(exit code, what the gate prints) for a stack with this script"""
    with tempfile.TemporaryDirectory() as folder:
        path = os.path.join(folder, "stack.livecodescript")
        with open(path, "w", encoding="utf-8") as f:
            f.write(text)
        out = io.StringIO()
        with contextlib.redirect_stdout(out):
            code = GATE.main(["check", path])
        return code, out.getvalue()


def case(label, text, *says):
    """says: what a refusal must name; none for a script that must pass"""
    global bad, count
    count += 1
    code, out = run(text)
    ok = (code == 1 and all(s in out for s in says)) if says else code == 0
    if not ok:
        bad += 1
        print("  NOT AS EXPECTED: %s\n      exit %d: %s" % (label, code, out.strip().replace("\n", "\n      ")))


# A small stack: its list is drawn, and mapped, by one handler that its build
# calls; a click reads the map.
GUARD = """   if the uTryUiVersion of this stack is kTryUiVersion and there is a field "list" then
      exit tryBuild
   end if
"""
STACK = """script "Try"
constant kTryUiVersion = "try-1"
local sRows, sName -- what a line of the list is
on openStack
   tryBuild
end openStack
command tryBuild
%(guard)s   lock screen
   create field "list"
   if the platform is "MacOS" then
      set the textFont of field "list" to "Menlo"
   end if
   tryFill
   set the uTryUiVersion of this stack to kTryUiVersion
   unlock screen
end tryBuild
command tryFill
   local tLine
   repeat for each line tLine in tryRegistry()
      %(fill)s
   end repeat
end tryFill
on mouseUp
   answer sRows[the hilitedLine of field "list"]
end mouseUp
%(more)s"""


def stack(guard=GUARD, fill="put tLine into sRows[word 1 of tLine]", more=""):
    return STACK % {"guard": guard, "fill": fill, "more": more}


REFUSED = ("sRows is given its value by tryFill, which only tryBuild's build runs", "mouseUp (line")


def main():
    with open(os.path.join(ROOT, "start-here.livecodescript"), encoding="utf-8") as f:
        launcher = f.read()
    case("the launcher", launcher)
    was = re.sub(r"(?ms)^command slRefill$.*?^end slRefill$\n", "", launcher).replace(
        "      slRefill\n      exit slBuild\n", "      exit slBuild\n")
    if "slRefill" in was.replace("(slRefill)", "") or was == launcher:
        print("test-saved-stack-state: FIXTURE STALE - slRefill is not where this takes it out of the launcher")
        return 1
    case("the launcher as it was, its list filled by the build alone", was,
         "sLineEntry", "slFillList", "slBuild", "slShowDetail")

    # each form of the guard
    case("the kit's guard", stack(), *REFUSED)
    case("a guard with a second question inside it", stack(
        guard="   if the uTryUiVersion of this stack is kTryUiVersion then\n      if there is a field \"list\" then\n"
              "         set the width of this stack to 400\n         exit tryBuild\n      end if\n   end if\n"), *REFUSED)
    case("a guard that asks a function, and leaves", stack(
        guard="   if tryBuilt() then\n      exit tryBuild\n   end if\n",
        more="function tryBuilt\n   return (there is a field \"list\") and (the uTryUiVersion of this stack is "
             "kTryUiVersion)\nend tryBuilt\n"), *REFUSED)
    case("a function that answers no early", stack(
        guard="   if tryBuilt() then\n      exit tryBuild\n   end if\n",
        more="function tryBuilt\n   if the uTryUiVersion of this stack is not kTryUiVersion then return false\n"
             "   return there is a field \"list\"\nend tryBuilt\n"), *REFUSED)
    case("a function that only answers yes", stack(
        guard="   if tryBuilt() then\n      exit tryBuild\n   end if\n",
        more="function tryBuilt\n   if the uTryUiVersion of this stack is kTryUiVersion then return true\n"
             "end tryBuilt\n"), *REFUSED)
    whole = stack(guard="")
    body = whole[whole.index("   lock screen"):whole.index("end tryBuild")]
    for label, ask in (("the build inside `is not`", "the uTryUiVersion of this stack is not kTryUiVersion"),
                       ("the build inside `not built()`", "not tryBuilt()")):
        text = whole.replace(body, "   if %s then\n%s   end if\n" % (ask, body))
        if "tryBuilt" in ask:
            text += "function tryBuilt\n   return the uTryUiVersion of this stack is kTryUiVersion\nend tryBuilt\n"
        case(label, text, *REFUSED)
    case("a stamp and no guard", stack(guard=""), "no `if` that asks for the stamp could be read")
    case("a guard that does not leave", stack(guard=GUARD.replace("exit tryBuild", "beep")),
         "no `if` that asks for the stamp could be read")

    # the ways a build fills a local
    for fill in ("put tLine & return after sRows", "put tLine into line 2 of sRows", "add 1 to sRows",
                 "if tLine is not empty then put tLine into sRows", "replace tLine with comma in sRows",
                 "split sRows by return", "filter tLine without \"x\" into sRows", "tryAdd tLine, sRows",
                 "repeat with sRows = 1 to 2\n      end repeat", "repeat for each word sRows in tLine\n      end repeat"):
        case("filled by: %s" % fill, stack(
            fill=fill, more="command tryAdd pLine, @xRows\n   put pLine after xRows\nend tryAdd\n"),
            "sRows is given its value by tryFill", "mouseUp (line")
    case("filled in the build itself, behind a continued line", stack(
        fill="beep", guard=GUARD + "   put tryRegistry() \\\n         into sRows\n"),
        "sRows is given its value by tryBuild", "mouseUp (line")
    case("filled two calls down", stack(
        fill="tryAddOne tLine", more="command tryAddOne pLine\n   put pLine into sRows[pLine]\nend tryAddOne\n"),
        "sRows is given its value by tryAddOne, which only tryBuild's build runs", "mouseUp (line")
    case("a send is a call, and emptying is not filling", stack(
        guard=GUARD + "   send \"tryFill\" to me\n", more="on closeStack\n   put empty into sRows\n   "
        "delete variable sRows\nend closeStack\n"), *REFUSED)
    case("a name in a comment or a string is no call and no value", stack(
        more="on idle\n   -- tryFill, put 1 into sRows\n   if sRows is \"then put 1 into sRows else\" then beep\n"
             "   /* tryFill\n   put 1 into sRows */\nend idle\n"), *REFUSED)
    case("an index and an object's name are only read", stack(
        more="on idle\n   put 1 into sName[sRows]\n   put 2 into line 1 of field sRows\nend idle\n"), *REFUSED)

    # the ways out
    case("filled again where the window is found built", stack(guard=GUARD.replace("      exit", "      tryFill\n      exit")))
    case("filled on every open", stack().replace("   tryBuild\nend openStack", "   tryBuild\n   tryFill\nend openStack"))
    case("filled elsewhere too", stack(more="on idle\n   put 7 into sRows\nend idle\n"))
    case("sent for elsewhere", stack(more="on resumeStack\n   send \"tryFill\" to me in 1 second\nend resumeStack\n"))
    case("read by the build alone, and named elsewhere in a string", stack(
        guard=GUARD + "   if sRows is not empty then beep\n").replace(
        "   answer sRows[the hilitedLine of field \"list\"]\n", "   answer \"sRows\"\n"))
    case("an engine message the build names is not the build's", stack(
        fill="beep", guard=GUARD + "   send \"menuPick\" to me\n",
        more="on menuPick\n   put 7 into sRows\nend menuPick\n"))
    case("a stack that builds nothing has nothing to check", "script \"Plain\"\nlocal sRows\non mouseUp\n   answer sRows\n"
         "end mouseUp\n", "no stamped stack found")

    if bad:
        print("test-saved-stack-state: %d of %d cases FAILED" % (bad, count))
        return 1
    print("test-saved-stack-state: OK (%d cases, the launcher as it shipped among them)" % count)
    return 0


if __name__ == "__main__":
    sys.exit(main())
