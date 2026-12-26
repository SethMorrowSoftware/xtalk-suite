#!/usr/bin/env python3
"""check-saved-stack-state.py - what a window was BUILT with is there again
when the stack is opened from its file.

WHY THIS EXISTS
---------------
Every window here builds its own controls once and stamps the stack with the
version it built (`set the uXyUiVersion of this stack to kXyUiVersion`); an
open that finds the stamp current skips the build. The controls are saved with
the stack. The script locals are not: they end with the session. So a script
local that ONLY the build fills is empty in a stack that was saved with its
window and opened another day, and whatever reads it sees nothing.

start-here was that stack (2026-12-26). Its list of demos was drawn, and the
local that says which row a line of the list is was filled, in the same handler,
which only the build called. Saved once and opened again, it listed every stack
and did nothing when one was clicked, and its boot self-check went red. Nothing
before had opened a SAVED launcher: every record is of a fresh paste, where the
build has just run.

WHAT IT CHECKS
--------------
In every .livecodescript that stamps its stack, it finds the guard: an `if`
that asks for the stamp, itself or through a function that does (box2dxt's
chromeBuilt, box3dxt's oiWindowBuilt), in either sense. That gives the lines
only a build runs, and with them the handlers only a build calls (nothing else
in the file names them, not even in a string, so a `send` counts as a call). A
script local is refused when every line that gives it a value is one of those
and a line that is not one reads it. Emptying it elsewhere is not giving it a
value.

The way out is the launcher's: where the guard finds the window current, call
what fills the local before leaving (slRefill), or fill it on every open.

WHAT IT CANNOT SEE
------------------
A local filled by the build and ALSO somewhere that has not run yet by the time
it is read; a property or a menu the engine does not save; anything `do` runs.
A stack that stamps itself and whose guard it cannot read is an error, not a
pass, so a new way to write the guard is taught to it here.

USAGE
    python3 tools/check-saved-stack-state.py [FILE ...]
        no FILE: every stamped stack of the tree. tools/test-saved-stack-state.py
        proves it.
"""

import os
import re
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))

# Generated from tests/suite-selftest.core.livecodescript and the harnesses,
# which are checked themselves.
SKIP = {os.path.join("tests", "suite-selftest.livecodescript")}
SKIP_DIRS = {".git", "node_modules", "build", "third_party", "__pycache__"}

# The engine sends these: a build that names one (to `send` it, or in a script it
# gives a button) is not the only one to run it.
ENGINE = set("""openstack preopenstack opencard preopencard openbackground closestack closecard closestackrequest
    mouseup mousedown mousemove mouseenter mouseleave mousewithin mouserelease mousedoubleup mousedoubledown
    mousestilldown keydown keyup rawkeydown rawkeyup returninfield returnkey enterinfield enterkey escapekey tabkey
    arrowkey backspacekey deletekey functionkey commandkeydown controlkeydown optionkeydown menupick resizestack
    selectionchanged textchanged openfield closefield exitfield focusin focusout linkclicked scrollbardrag idle
    suspendstack resumestack iconifystack uniconifystack startup shutdown shutdownrequest dragstart dragenter dragmove
    dragleave dragdrop dragend touchstart touchmove touchend touchrelease socketerror socketclosed sockettimeout
    errordialog""".split())

HANDLER = re.compile(r"^(?:private\s+)?(command|function|on|getprop|setprop)\s+(\w+)(.*)$", re.I)
STAMPED = re.compile(r"\bset\s+the\s+(u\w*Version)\s+of\s+this\s+stack\s+to\s+\w*k\w+", re.I)
ASKED = re.compile(r"\bthe\s+(u\w*Version)\s+of\s+this\s+stack\s+is\s+(not\s+)?\w*k\w+", re.I)
OPENS = re.compile(r"^(?:if\b.*\bthen|repeat\b.*|switch\b.*|try)$", re.I)
CLOSES = re.compile(r"^end\s+(?:if|repeat|switch|try)\b", re.I)
WORD = re.compile(r"[A-Za-z_]\w*")
STRING = re.compile(r'"[^"]*"')
COMMENT = re.compile(r"--|//|/\*|#")
# the container at the end of `line 2 of sText` and of `sRows[sLine]`, and the
# object at the end of `line 2 of field sName`, whose name is only read
CONTAINER = re.compile(r"(\w+)\s*(?:\[.*\])?\s*$")
OBJECT = re.compile(r"\b(?:field|fld|button|btn|image|img|graphic|grc|group|grp|player|scrollbar|widget|card|cd|stack"
                    r"|url|id)\s+\S+\s*$", re.I)


def code_lines(text):
    """[(line number, statement)], comments gone, continued lines joined."""
    out, held, start, in_block = [], "", None, False
    for number, line in enumerate(text.split("\n"), 1):
        i, quoted, kept = 0, False, ""
        if not in_block and not COMMENT.search(line):
            i, kept = len(line), line
        while i < len(line):
            if in_block:
                end = line.find("*/", i)
                if end < 0:
                    break
                i, in_block = end + 2, False
                continue
            c = line[i]
            if c == '"':
                quoted = not quoted
            elif not quoted:
                if c == "#" or line.startswith("--", i) or line.startswith("//", i):
                    break
                if line.startswith("/*", i):
                    in_block, i = True, i + 2
                    continue
            kept += c
            i += 1
        kept = kept.rstrip()
        if start is None:
            start = number
        if kept.endswith("\\"):
            held += kept[:-1] + " "
            continue
        out.append((start, (held + kept).strip()))
        held, start = "", None
    return out


def parse(text):
    """(script locals, [(name, parameters, [(line number, statement)])])"""
    names, handlers, current = [], [], None
    for number, line in code_lines(text):
        if current is None:
            m = HANDLER.match(line)
            if m:
                current = (m.group(2), m.group(3), [])
                continue
            m = re.match(r"local\s+(.*)$", line, re.I)
            if m:
                names += [WORD.match(p.strip()).group(0) for p in STRING.sub('""', m.group(1)).split(",")
                          if WORD.match(p.strip())]
        elif re.match(r"end\s+%s\s*$" % re.escape(current[0]), line, re.I):
            handlers.append(current)
            current = None
        else:
            current[2].append((number, line))
    return names, handlers


def block_after(body, i):
    """(the lines of the block that body[i] opens, the index after its end)"""
    depth, j, inside = 1, i + 1, []
    while j < len(body):
        line = body[j][1]
        if CLOSES.match(line):
            depth -= 1
            if not depth:
                return inside, j + 1
        elif OPENS.match(line):
            depth += 1
        inside.append(body[j])
        j += 1
    return inside, j


def leaves(block):
    """Whether a block ends by leaving its handler (its own nested ends aside)."""
    lines = [l for _, l in block if l and not CLOSES.match(l)]
    return bool(lines) and re.match(r"(?:exit|return)\b", lines[-1], re.I) is not None


def build_only(name, body, asks):
    """The lines of a handler that only a build runs, or None where it has no
    guard. asks: {function name: True when its answer means "not current"}."""
    for i, (_, line) in enumerate(body):
        if not re.match(r"if\b.*\bthen$", line, re.I):
            continue
        m = ASKED.search(line)
        missing = None
        if m:
            missing = bool(m.group(2))
        else:
            for f in asks:
                c = re.search(r"(\bnot\s+)?\b%s\s*\(\s*\)" % re.escape(f), line, re.I)
                if c:
                    missing = bool(c.group(1))
        if missing is None:
            continue
        block, after = block_after(body, i)
        if missing:
            return block
        if leaves(block):
            return body[after:]
    return None


def mentions(lines, known):
    found = set()
    for _, line in lines:
        found |= {w.lower() for w in WORD.findall(line)} & known
    return found


def statements(line):
    """The statements of a line: `if c then a else b` is two of them, and its
    condition, which gives nothing a value, is left out here."""
    bare = STRING.sub('""', line)
    parts = re.split(r"\bthen\b|\belse\b", bare, flags=re.I) if re.match(r"(?:if|else)\b", bare, re.I) else [bare]
    return [p.strip() for p in (parts[1:] if len(parts) > 1 else parts) if p.strip()]


def given(line, by_reference):
    """[(variable, emptied)] for every container a line gives a value to."""
    out = []
    for s in statements(line):
        first = s.split(None, 1)[0].lower()
        target, emptied = None, False
        if any(w.lower() in by_reference for w in WORD.findall(s)):
            out += [(w.lower(), False) for w in WORD.findall(s)]
        if first == "put":
            m = re.match(r"put\b(.*)\b(?:into|before|after)\b(.*)$", s, re.I)
            if m:
                target, emptied = m.group(2), m.group(1).strip().lower() == "empty"
        elif first in ("add", "subtract"):
            m = re.match(r"\w+\b.*\b(?:to|from)\b(.*)$", s, re.I)
            target = m and m.group(1)
        elif first in ("multiply", "divide", "split", "combine", "union", "intersect", "convert", "sort", "filter"):
            m = re.match(r"\w+\s+(.*?)\s+(?:by|using|with|without|matching|where|to|numeric|text|ascending|descending"
                         r"|international|datetime|recursively|into)\b", s, re.I)
            target = m.group(1) if m else s.split(None, 1)[-1]
            into = re.search(r"\binto\b(.*)$", s, re.I)
            if into:
                target = into.group(1)
        elif first == "replace":
            m = re.match(r"replace\b.*\bin\b(.*)$", s, re.I)
            target = m and m.group(1)
        elif first == "repeat":
            m = re.match(r"repeat\s+with\s+(\w+)|repeat\s+for\s+each\s+\w+\s+(\w+)", s, re.I)
            target = m and (m.group(1) or m.group(2))
        elif first == "delete":
            target, emptied = s, True
        if target and not OBJECT.search(target):
            m = CONTAINER.search(target)
            if m:
                out.append((m.group(1).lower(), emptied))
    return out


def check(text):
    """(problems, whether a guard was read) of one stamped stack."""
    names, handlers = parse(text)
    known = {h[0].lower() for h in handlers} - ENGINE
    by_reference = {h[0].lower() for h in handlers if "@" in h[1]}
    asks = {h[0] for h in handlers if any(ASKED.search(l) for _, l in h[2])
            and any(re.match(r"(?:if\b.*\bthen\s+)?return\b", l, re.I) for _, l in h[2])}
    uses = {n.lower(): [] for n in names}  # script local -> its lines, a name inside a string aside
    for h, _, b in handlers:
        for n, line in b:
            for w in {w.lower() for w in WORD.findall(STRING.sub('""', line))} & uses.keys():
                uses[w].append((h, n, line))
    problems, read = [], False
    for name, _, body in handlers:
        region = build_only(name, body, asks - {name})
        if region is None:
            continue
        read = True
        built = {n for n, _ in region}
        rest = {}
        for h, _, b in handlers:
            rest.setdefault(h.lower(), []).extend(x for x in b if x[0] not in built)
        # the handlers the build reaches, then without each one that something
        # else names too
        only, todo = set(), mentions(region, known)
        while todo:
            h = todo.pop()
            if h not in only and h != name.lower():
                only.add(h)
                todo |= mentions(rest[h], known) - only
        while True:
            named = set()
            for h, b in rest.items():
                if h not in only:
                    named |= mentions(b, known)
            if not only & named:
                break
            only -= named
        for h in only:
            built |= {n for n, _ in rest[h]}
        for local in names:
            filled, elsewhere, readers = [], False, []
            for h, n, line in uses[local.lower()]:
                gives = [e for v, e in given(line, by_reference) if v == local.lower()]
                if gives and n in built:
                    filled.append(h)
                elif gives and not all(gives):
                    elsewhere = True
                elif not gives and n not in built:
                    readers.append((h, n))
            if filled and readers and not elsewhere:
                problems.append("%s is given its value by %s, which only %s's build runs, and read by %s: in a stack "
                                "saved with its window and opened another day it is empty" %
                                (local, " and ".join(sorted(set(filled))), name,
                                 ", ".join("%s (line %d)" % r for r in readers[:3])))
    return problems, read


def stamped_stacks():
    for folder, folders, files in os.walk(ROOT):
        folders[:] = sorted(f for f in folders if f not in SKIP_DIRS)
        for f in sorted(files):
            if f.endswith(".livecodescript"):
                rel = os.path.relpath(os.path.join(folder, f), ROOT)
                if rel not in SKIP:
                    yield rel


def main(argv):
    given_files = argv[1:]
    bad, stacks = 0, 0
    for rel in given_files or stamped_stacks():
        path = rel if os.path.isabs(rel) else os.path.join(ROOT, rel)
        with open(path, encoding="utf-8") as f:
            text = f.read()
        if not any(STAMPED.search(line) for _, line in code_lines(text)):
            if given_files:
                print("  %s does not stamp its stack: nothing to check" % rel)
            continue
        stacks += 1
        problems, read = check(text)
        if not read:
            problems = ["it stamps its stack, and no `if` that asks for the stamp could be read: teach build_only its "
                        "form"]
        for p in problems:
            bad += 1
            print("  %s: %s" % (rel, p))
    if bad or not stacks:
        print("check-saved-stack-state: FAILED (%s)" % ("%d problem(s)" % bad if bad else "no stamped stack found"))
        return 1
    print("check-saved-stack-state: OK (%d stacks that build their window once; what each one's build fills in is "
          "filled in again, or read by nothing else)" % stacks)
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
