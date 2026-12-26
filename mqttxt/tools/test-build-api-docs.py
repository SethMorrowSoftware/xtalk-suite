#!/usr/bin/env python3
"""test-build-api-docs.py - prove each rule of build-api-docs.py --check FIRES.

A gate that cannot fail still prints OK. So this copies the library, the
reference and the gate into a scratch folder, checks that the copy is
clean, then breaks the copy one way at a time and runs the real gate over
it, as run-gates.sh runs it. Nothing in the member is touched.

    python3 tools/test-build-api-docs.py

Pure Python 3, standard library only.
"""

import os
import re
import shutil
import subprocess
import sys
import tempfile

MEMBER = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
LIB = os.path.join("src", "mqttxt.livecodescript")
REF = os.path.join("docs", "api-reference.md")
GATE = os.path.join("tools", "build-api-docs.py")


def once(pattern, repl, flags=0):
    def change(text):
        new, n = re.subn(pattern, repl, text, count=1, flags=flags)
        return new if n == 1 else text
    return change


# (what is broken, the file, the change, what the gate must say)
CASES = [
    ("an example with a block's last line",
     LIB, once(r"^(Example:\n)", "\\1end if\n", re.M),
     "reads as code to line-based tools"),
    ("an example that opens a handler, indented",
     LIB, once(r"^(Example:\n)", "\\1   on closeStack\n", re.M),
     "reads as code to line-based tools"),
    ("a description line led by a word and a colon",
     LIB, once(r"^(Description:\n)(?=You do not need)", "\\1automatic: it does this by itself\n", re.M),
     "as a new element named 'automatic'"),
    ("a library block line led by a word and a colon",
     LIB, once(r"^(Author: xTalk Suite contributors\n)", "\\1closeStack: call mqttDisconnectAll there\n", re.M),
     "of the library block as a new element named 'closeStack'"),
    ("a second It: line in one block",
     LIB, once(r"^(It: .*\n)", "\\1\nIt: a second answer\n", re.M),
     "has a second It: line"),
    ("a doc block on a message nobody calls",
     LIB, once(r"^(on mqttOnTick\b)", "/**\nSummary: Does the housekeeping.\n*/\n\\1", re.M),
     "which NOT_API says nobody calls"),
    ("a message nobody calls declared as a command",
     LIB, once(r"^on (mqttOnTick)\b", "command \\1", re.M),
     "must be declared `on`"),
    ("a public handler without a block",
     LIB, once(r"/\*\*\nSummary: Tells whether a client is connected to its broker\.(?:.|\n)*?\*/\n", ""),
     "public function mqttIsConnected has no doc block with a Summary"),
    ("a parameter the block misnames",
     LIB, once(r"^pFilter: A topic, or a topic filter", "pFiltre: A topic, or a topic filter", re.M),
     "mqttSubscribe takes (pClient, pFilter, pQos, pHandler) and its doc block describes"),
    ("a message the reference does not describe",
     LIB, once(r'(__mqttEmit pId, )"mqttConnected"', '\\1"mqttGreeted"'),
     "the library sends mqttGreeted, which MESSAGES does not describe"),
    ("a message the library no longer sends",
     LIB, lambda text: text.replace('"mqttPublished"', '"mqttConnected"'),
     "MESSAGES describes mqttPublished, which the library never sends"),
    ("a reference that was not rebuilt",
     REF, lambda text: text + "\nA line somebody typed here.\n",
     "docs/api-reference.md is stale"),
]


def run_gate(root):
    proc = subprocess.run([sys.executable, os.path.join(root, GATE), "--check"],
                          capture_output=True, text=True)
    return proc.returncode, proc.stdout + proc.stderr


def fresh_copy(root):
    for rel in (LIB, REF, GATE):
        os.makedirs(os.path.dirname(os.path.join(root, rel)), exist_ok=True)
        shutil.copyfile(os.path.join(MEMBER, rel), os.path.join(root, rel))


def main():
    failed = 0
    with tempfile.TemporaryDirectory(prefix="mqttxt-api-docs-") as root:
        fresh_copy(root)
        rc, out = run_gate(root)
        if rc != 0:
            print("  FAIL the copy of the member is not clean:\n" + out)
            return 1
        print("  ok   the copy of the member is clean")
        for label, rel, change, must_say in CASES:
            fresh_copy(root)
            path = os.path.join(root, rel)
            with open(path, encoding="utf-8") as f:
                text = f.read()
            new = change(text)
            if new == text:
                print("  FAIL %s: the change did not apply (the text it looks for is gone)" % label)
                failed += 1
                continue
            with open(path, "w", encoding="utf-8") as f:
                f.write(new)
            rc, out = run_gate(root)
            if rc != 0 and must_say in out:
                print("  ok   %s" % label)
            else:
                print("  FAIL %s: expected a failure that says %r, got rc=%d:\n%s" % (label, must_say, rc, out))
                failed += 1
    if failed:
        print("test-build-api-docs: FAILED (%d of %d)" % (failed, len(CASES)))
        return 1
    print("test-build-api-docs: OK (%d ways to break it, each caught)" % len(CASES))
    return 0


if __name__ == "__main__":
    sys.exit(main())
