#!/usr/bin/env python3
"""build-api-reference.py - write docs/api-reference.md from the doc blocks.

The reference is GENERATED from the `/** */` blocks of src/docxt.livecodescript,
the same blocks the IDE dictionary reads, so the two cannot say different
things (the family's rule since curlxt's hand-kept page went stale the first
time a block changed, 2026-11-14; adapted from curlxt's and artnetxt's
generators).

    python3 tools/build-api-reference.py           rewrite the file
    python3 tools/build-api-reference.py --check   exit 1 if it is stale

For each public handler, in the library's order: its signature line, its
Summary, one bullet per parameter line (`pName: ...`, continuation lines
joined), its Returns, its Example and its Description. A private handler
has no doc block and is left out. The count in the first paragraph is
counted here, never typed.
"""

import os
import re
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SOURCE = os.path.join(ROOT, "src", "docxt.livecodescript")
OUT = os.path.join(ROOT, "docs", "api-reference.md")
ELEMENT = re.compile(r"^([A-Za-z]\w*)(?:\s*\([^)]*\))?:\s*(.*)$")
HANDLER = re.compile(r"^(command|function)\s+(\w+)\s*(.*)$")
# The elements whose text is prose to join; Example keeps its lines.
PROSE = ("Summary", "Returns", "Description")


def parse_block(text):
    """({element: text}, [(param, text)]) of one doc block. Prose elements
    join their lines into paragraphs; an Example keeps its lines as code."""
    elements, params = {}, []
    current = None
    for line in text.split("\n"):
        m = ELEMENT.match(line)
        if m and not line.startswith(" ") and (re.match(r"^p[A-Z]", m.group(1))
                                               or m.group(1) in PROSE + ("Example",)):
            name, rest = m.group(1), m.group(2)
            if re.match(r"^p[A-Z]", name):
                params.append([name, rest])
                current = ("param", params[-1])
            else:
                elements[name] = [rest] if rest else []
                current = ("element", name)
            continue
        if current is None:
            continue
        kind, ref = current
        if kind == "param":
            if line.strip() == "":
                current = None
            else:
                ref[1] = (ref[1] + " " + line.strip()).strip()
            continue
        elements[ref].append(line)
    out = {}
    for name, lines in elements.items():
        while lines and not lines[-1].strip():
            lines.pop()
        while lines and not lines[0].strip():
            lines.pop(0)
        if name == "Example":
            out[name] = "\n".join(lines)
        else:
            paras, cur = [], []
            for line in lines:
                if line.strip():
                    cur.append(line.strip())
                elif cur:
                    paras.append(" ".join(cur))
                    cur = []
            if cur:
                paras.append(" ".join(cur))
            # A dictionary link, <docxFill>, is code here: Markdown would
            # read it as an HTML tag and show nothing.
            out[name] = re.sub(r"<(\w+)>", r"`\1`", "\n\n".join(paras))
    for p in params:
        p[1] = re.sub(r"<(\w+)>", r"`\1`", p[1])
    return out, params


def entries():
    lines = open(SOURCE, encoding="utf-8").read().split("\n")
    pending = None
    i = 0
    while i < len(lines):
        line = lines[i]
        if line.startswith("/**"):
            j = i + 1
            while not lines[j].startswith("*/"):
                j += 1
            pending = "\n".join(lines[i + 1:j])
            i = j + 1
            continue
        m = HANDLER.match(line)
        if m and pending is not None:
            kind, name, rest = m.group(1), m.group(2), m.group(3).strip()
            if kind == "function":
                sig = "%s(%s)" % (name, rest)
            else:
                sig = name + (" " + rest if rest else "")
            yield name, sig, parse_block(pending)
            pending = None
        elif line.strip() and not line.lstrip().startswith("--"):
            pending = None
        i += 1


def render():
    found = [e for e in entries() if "Summary" in e[2][0]]
    out = ["# docxt API reference", "",
           "Every public handler of `src/docxt.livecodescript` (%d), from the doc blocks in the source."
           % len(found),
           "The IDE dictionary reads the same blocks; `tools/build-api-reference.py` writes this file",
           "from them, and its `--check` is a gate. A function returns its answer; a call that fails",
           "returns 0, false or empty and leaves the reason in `docxLastError()`.", ""]
    for name, sig, (elements, params) in found:
        out += ["## `%s`" % name, "", "`%s`" % sig, "", elements["Summary"], ""]
        if params:
            out += ["- %s: %s" % (p, d) for p, d in params]
            out.append("")
        if elements.get("Returns"):
            out += ["Returns: " + elements["Returns"], ""]
        if elements.get("Example"):
            out += ["```", elements["Example"], "```", ""]
        if elements.get("Description"):
            out += [elements["Description"], ""]
    return "\n".join(out)


def main(argv):
    text = render()
    if "--check" in argv:
        have = open(OUT, encoding="utf-8").read() if os.path.exists(OUT) else ""
        if have != text:
            print("build-api-reference: docs/api-reference.md is stale - run "
                  "python3 tools/build-api-reference.py")
            return 1
        print("build-api-reference: OK (docs/api-reference.md matches the doc blocks)")
        return 0
    with open(OUT, "w", encoding="utf-8") as f:
        f.write(text)
    print("build-api-reference: wrote docs/api-reference.md")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
