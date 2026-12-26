#!/usr/bin/env python3
"""test-member-gates.py - prove this member's own gates FIRE.

A gate that cannot fail prints OK over anything (the suite root's "fixture
before gate"). Three kinds of gate are spellxt's alone, and each is broken
here on purpose:

  1. tools/check-pins.py. Each case takes the REAL files, breaks one of
     them one way in memory, and requires the gate to refuse the result
     with a problem that names the break. The unbroken files must pass. A
     case whose text is no longer in its file fails as "the fixture is
     stale". Its --source half is driven over a real git checkout at
     another commit, at the pin, and over a folder with none.

  2. The three generators' --check (build-unicode-tables.py,
     build-encoding-tables.py, build-dictionary-catalog.py). These are
     RUN, the way tools/run-gates.sh runs them, in a copy of the member's
     tree with one file broken: a gate tested through a function of its
     own is "component verified, system claimed" (the suite root's
     lesson). Each break must give the exit status its docstring promises
     (1 a difference, 2 the gate could not read its inputs) and say what
     is wrong. The Unicode table's check has two halves, and both are
     run: its shape and anchors, as under a Python of another Unicode
     version (the copy's recorded version is changed to one no Python has,
     so that half runs everywhere), and byte for byte where this Python
     carries the table's version. The summary line says whether the
     second half ran.

  3. How the catalog is made (build-dictionary-catalog.py --source), which
     no gate runs: its aff_mistake over a sound .aff and over that one with
     a mistake of each kind, and its read_source over a little repository
     of two commits. A dictionary Hunspell cannot read whole, or one of
     hardly any words, must never get into the table.

  4. tools/fetch-dictionary.py: its verify() and its main() with the
     download replaced, so the refusal of a file that is not the catalog's
     is seen to leave nothing on disk. No network is used.

  5. tools/run-app-engine-tests.py, which reads a real engine's answer and
     so has none here: a small program stands for the engine. What it
     writes again from the two .lc files is held to them, and an engine
     that fails a check, stops half way, writes nothing or never ends is no
     pass.

Exit status: 0 every break was refused, 1 one was not.
"""
import hashlib
import importlib.util
import json
import os
import re
import shutil
import subprocess
import sys
import tempfile
import unicodedata

HERE = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))


def load(name, file_name):
    spec = importlib.util.spec_from_file_location(name, os.path.join(HERE, "tools", file_name))
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


PINS = load("spx_check_pins", "check-pins.py")
FETCH = load("spx_fetch_dictionary", "fetch-dictionary.py")
MAKER = load("spx_dictionary_catalog", "build-dictionary-catalog.py")

FAILED = []


def fail(text):
    FAILED.append(text)
    print("FAIL " + text)


# ---------------------------------------------------------------------------
# 1. check-pins.py
# ---------------------------------------------------------------------------
HUNSPELL = "15faca15532b34db3106d50f162e5edc2503d6d6"
CATALOG = "8cfea406b505e4d7df52d5a19bce525df98c54ab"

# (label, file index in PINS.FILES, old, new, words a problem must contain)
PIN_CASES = [
    ("the version moved alone", 0, 'set(SPELLXT_HUNSPELL_VERSION "1.7.6")',
     'set(SPELLXT_HUNSPELL_VERSION "1.7.7")', "its v1.7.7 tag"),
    ("a pin no FetchContent fetches", 0, "GIT_TAG        ${SPELLXT_HUNSPELL_COMMIT}",
     "GIT_TAG        v1.7.6", "no FetchContent fetches"),
    ("the commit moved alone", 0, 'set(SPELLXT_HUNSPELL_COMMIT "%s")' % HUNSPELL,
     'set(SPELLXT_HUNSPELL_COMMIT "%s")' % ("a0" * 20), "pinned commit a0a0"),
    ("the pin gone", 0, "set(SPELLXT_HUNSPELL_COMMIT", "set(SPELLXT_HUNSPELL_REV", "cannot find Hunspell's pin"),
    ("the notice names another version", 1, "## Hunspell 1.7.6", "## Hunspell 1.7.5", "'## Hunspell 1.7.6'"),
    ("the notice names a commit that is no pin", 1, HUNSPELL, "b1" * 20, "names a commit that is not a pin"),
    ("the notice without the catalog's commit", 1, CATALOG, "the newest", "does not name the catalog's commit " + CATALOG),
    ("a dictionary moved to an older commit alone", 4, '"%s"' % MAKER.OLDER["en-ZA"], '"%s"' % ("e4" * 20),
     "does not name the catalog's commit e4e4"),
    ("the ABI number unreadable", 2, "#define SPX_ABI_VERSION 1\n", "#define SPX_ABI_VERSION  1\n",
     "cannot find '#define SPX_ABI_VERSION"),
    ("the ABI bumped in the shim alone", 2, "#define SPX_ABI_VERSION 1\n", "#define SPX_ABI_VERSION 2\n",
     "tests/smoke_test.c does not expect"),
    ("the shim's address in another form", 2, 'd->commit + "/dictionaries/"',
     'd->commit + "/dicts/"', "spx_dictionary_url no longer builds"),
    ("the shim's address at one commit for all", 2, 'd->commit + "/dictionaries/"',
     'SPX_DICTIONARY_COMMIT "/dictionaries/"', "spx_dictionary_url no longer builds"),
    ("the tables' Unicode version moved alone", 3, '#define SPX_UNICODE_VERSION "15.1.0"',
     '#define SPX_UNICODE_VERSION "16.0.0"', "doc block does not give"),
    ("the table at another commit than the tool", 4, '#define SPX_DICTIONARY_COMMIT "%s"' % CATALOG,
     '#define SPX_DICTIONARY_COMMIT "%s"' % ("c2" * 20), "in src/spell_catalog.inc and"),
    ("the table from another repository than the tool", 4, '#define SPX_DICTIONARY_REPOSITORY "wooorm/dictionaries"',
     '#define SPX_DICTIONARY_REPOSITORY "someone/else"', "repository is someone/else"),
    ("the tool's commit unreadable", 5, 'COMMIT = "%s"' % CATALOG, 'COMMIT = "main"',
     "cannot find the catalog's repository and commit"),
    ("the fetch tool's address in another form", 6, "/%s/dictionaries/%s/%s", "/%s/dict/%s/%s",
     "tools/fetch-dictionary.py no longer builds"),
    ("the fetch tool names another file", 6, '("dic", "index.dic")', '("dic", "words.dic")',
     "do not both name the file index.dic"),
    ("the smoke test expects another Hunspell", 7, '"spellxt ABI 1; Hunspell 1.7.6; Unicode "',
     '"spellxt ABI 1; Hunspell 1.7.5; Unicode "', "tests/smoke_test.c does not expect"),
    ("the engine self-test expects another Hunspell", 8, "spellxt ABI 1; Hunspell 1.7.6; Unicode ",
     "spellxt ABI 1; Hunspell 1.7.5; Unicode ", "tests/engine-selftest.lc does not expect"),
    ("the doc block's example is stale", 9, "spellxt ABI 1; Hunspell 1.7.6; Unicode 15.1.0",
     "spellxt ABI 1; Hunspell 1.7.6; Unicode 15.0.0", "doc block does not give"),
    ("the README names another Hunspell", 10, "Hunspell 1.7.6 (a pinned commit", "Hunspell 1.7.5 (a pinned commit",
     "README.md names Hunspell 1.7.5"),
    ("a page names a commit that is no pin", 11, "## 1. Get a dictionary",
     "## 1. Get a dictionary at %s" % ("d3" * 20), "docs/getting-started.md names a commit that is not a pin"),
    # The version is on the line AFTER its name in the page, and stays there.
    ("a page names another Unicode, across a line break", 11, "(Unicode\n15.1.0)", "(Unicode\n14.0.0)",
     "docs/getting-started.md names Unicode 14.0.0"),
    ("the building page names another tag", 12, "the commit of its v1.7.6 tag", "the commit of its v1.7.4 tag",
     "docs/building.md names Hunspell 1.7.4"),
    ("CLAUDE.md at another ABI", 13, "**ABI 1**", "**ABI 2**", "CLAUDE.md must say '**ABI 1**'"),
    ("CLAUDE.md names another tag, across a line break", 13, "COMMIT of its\nv1.7.6 tag", "COMMIT of its\nv1.7.5 tag",
     "CLAUDE.md names Hunspell 1.7.5"),
    ("CLAUDE.md names another Unicode", 13, "(Unicode 15.1.0: Python 3.13)", "(Unicode 15.0.0: Python 3.12)",
     "CLAUDE.md names Unicode 15.0.0"),
]


def test_pins():
    texts = [open(os.path.join(HERE, *p), encoding="utf-8").read() for p in PINS.FILES]
    clean = PINS.check(*texts)
    if clean:
        fail("check-pins: the unbroken files must pass: %s" % clean[:3])
    for label, which, old, new, want in PIN_CASES:
        name = "/".join(PINS.FILES[which])
        if old not in texts[which]:
            fail("check-pins, %s: the fixture is stale (its text is not in %s)" % (label, name))
            continue
        mutated = list(texts)
        mutated[which] = texts[which].replace(old, new, 1)
        problems = PINS.check(*mutated)
        if not problems:
            fail("check-pins, %s: the gate passed it" % label)
        elif not any(want in p for p in problems):
            fail("check-pins, %s: refused, but no problem says %r: %s" % (label, want, problems[:3]))
    cases = len(PIN_CASES)
    # A page that names no version at all: the two that must name it.
    for which, label in ((10, "README.md"), (13, "CLAUDE.md")):
        mutated = list(texts)
        mutated[which] = re.sub(r"(Hunspell v?|its\s+v)\d+\.\d+\.\d+", "Hunspell", texts[which])
        if mutated[which] == texts[which]:
            fail("check-pins, %s without the version: the fixture is stale" % label)
        elif not any("%s does not name the pinned Hunspell" % label in p for p in PINS.check(*mutated)):
            fail("check-pins, a %s that names no Hunspell version: not refused" % label)
        cases += 1
    mutated = list(texts)
    mutated[13] = texts[13].replace("**ABI 1**", "ABI 1", 1)
    if not any("it says no ABI" in p for p in PINS.check(*mutated)):
        fail("check-pins, a CLAUDE.md that names no ABI: not refused")
    cases += 1

    # The source half: no checkout, a checkout at another commit, one at the pin.
    pins, _ = PINS.read_pins(texts[0], texts[2], texts[3], texts[4], texts[5])
    with tempfile.TemporaryDirectory() as tmp:
        problems = PINS.check_source(tmp, pins)
        if not any("no checkout of Hunspell" in p for p in problems):
            fail("check-pins --source, a folder with no checkout: not refused: %s" % problems[:3])
        repo = os.path.join(tmp, "hunspell-src")
        os.makedirs(repo)
        git = ["git", "-C", repo, "-c", "user.name=t", "-c", "user.email=t@example.invalid",
               "-c", "commit.gpgsign=false"]
        subprocess.run(["git", "init", "-q", repo], check=True, stdout=subprocess.DEVNULL)
        subprocess.run(git + ["commit", "-q", "--allow-empty", "-m", "x"], check=True, stdout=subprocess.DEVNULL)
        problems = PINS.check_source(tmp, pins)
        if not any("the Hunspell checkout is at" in p for p in problems):
            fail("check-pins --source, a checkout at another commit: not refused: %s" % problems[:3])
        head = subprocess.run(["git", "-C", repo, "rev-parse", "HEAD"], capture_output=True, text=True,
                              check=True).stdout.strip()
        if PINS.check_source(tmp, dict(pins, hunspell_commit=head)):
            fail("check-pins --source, a checkout AT the pin: refused")
        cases += 3
    return cases


# ---------------------------------------------------------------------------
# 2. The generators' --check, run as the gate runs them
# ---------------------------------------------------------------------------
UNICODE, ENCODINGS, CATALOG_TOOL = "build-unicode-tables.py", "build-encoding-tables.py", "build-dictionary-catalog.py"
ROW = r'(?m)^    \{ "[^\n]*\n[^\n]*\n[^\n]*\n[^\n]*\},\n'      # one dictionary: four lines


def copy_tree(tmp):
    """The files the three generators read and write, in a tree of their own."""
    for sub in ("tools", "src", "docs"):
        os.makedirs(os.path.join(tmp, sub))
    for name in (UNICODE, ENCODINGS, CATALOG_TOOL):
        shutil.copy(os.path.join(HERE, "tools", name), os.path.join(tmp, "tools", name))
    for name in ("spell_unicode.inc", "spell_encodings.inc", "spell_catalog.inc"):
        shutil.copy(os.path.join(HERE, "src", name), os.path.join(tmp, "src", name))
    for rel in ("README.md", os.path.join("docs", "dictionaries.md"), os.path.join("docs", "getting-started.md")):
        shutil.copy(os.path.join(HERE, rel), os.path.join(tmp, rel))


def run_tool(tmp, tool, *args):
    run = subprocess.run([sys.executable, os.path.join(tmp, "tools", tool)] + list(args),
                         stdout=subprocess.PIPE, stderr=subprocess.STDOUT, cwd=tmp)
    return run.returncode, run.stdout.decode("utf-8", "replace")


def edit_file(tmp, rel, edit):
    """Apply `edit` to one file of the copy; False when it changed nothing."""
    path = os.path.join(tmp, *rel.split("/"))
    with open(path, encoding="utf-8") as f:
        text = f.read()
    changed = edit(text)
    if changed == text:
        return False
    with open(path, "w", encoding="utf-8", newline="\n") as f:
        f.write(changed)
    return True


def broken(label, tool, rel, edit, want_status, want_text, args=("--check",)):
    """One break: a fresh copy, `edit` applied to the file `rel`, the tool
    run, and its exit status and words held to what is expected."""
    with tempfile.TemporaryDirectory() as tmp:
        copy_tree(tmp)
        if not edit_file(tmp, rel, edit):
            fail("%s, %s: the fixture is stale (it changes nothing in %s)" % (tool, label, rel))
            return
        status, out = run_tool(tmp, tool, *args)
        if status != want_status:
            fail("%s, %s: exit %d, expected %d: %s" % (tool, label, status, want_status, out.strip()[-300:]))
        elif want_text not in out:
            fail("%s, %s: exit %d as expected, but it does not say %r: %s"
                 % (tool, label, status, want_text, out.strip()[-300:]))


def swap(old, new):
    return lambda text: text.replace(old, new, 1)


def both(first, second):
    return lambda text: second(first(text))


def swap_rows(text):
    """The catalog's first two rows the other way round."""
    rows = re.findall(ROW, text)
    if len(rows) < 2:
        return text
    return text.replace(rows[0] + rows[1], rows[1] + rows[0], 1)


def keep_rows(count):
    def edit(text):
        for row in re.findall(ROW, text)[count:]:
            text = text.replace(row, "", 1)
        return text
    return edit


def test_generators():
    cases = 0
    inc = "src/spell_unicode.inc"
    with open(os.path.join(HERE, "src", "spell_unicode.inc"), encoding="ascii") as f:
        version = re.search(r'#define SPX_UNICODE_VERSION "([0-9.]+)"', f.read()).group(1)
    same = version == unicodedata.unidata_version
    with tempfile.TemporaryDirectory() as tmp:
        copy_tree(tmp)
        for tool in (UNICODE, ENCODINGS, CATALOG_TOOL):
            status, out = run_tool(tmp, tool, "--check")
            # The Unicode table is an OK only under a Python that can write
            # the same bytes. The suite's gate job takes the newest Python
            # there is, which cannot: there, a NOTE and no OK is the pass.
            said = ": OK (" in out if (same or tool != UNICODE) else ": NOTE - " in out and ": OK (" not in out
            if status != 0 or not said:
                fail("%s: the unbroken copy must pass with an %s: %s"
                     % (tool, "OK" if (same or tool != UNICODE) else "NOTE (another Unicode version)",
                        out.strip()[-300:]))
            cases += 1

    # --- the Unicode table -------------------------------------------------
    # As under a Python of another Unicode version: nothing carries 99.0.0.
    elsewhere = swap('SPX_UNICODE_VERSION "%s"' % version, 'SPX_UNICODE_VERSION "99.0.0"')
    # The first two decompositions, A with a grave accent and with an acute one.
    grave, acute = "    { 0x00C0, 0x0041, 0x0300, 1 },\n", "    { 0x00C1, 0x0041, 0x0301, 1 },\n"

    shape_cases = [
        ("a letter in the wrong class", swap("{ 0x0061, 0x007A, 2 },", "{ 0x0061, 0x007A, 1 },"),
         "U+0061 is class 1 in the table, and must be 2"),
        ("ranges out of order", swap("    { 0x0030, 0x0039, 5 },\n    { 0x0041, 0x005A, 1 },\n",
                                     "    { 0x0041, 0x005A, 1 },\n    { 0x0030, 0x0039, 5 },\n"),
         "ranges out of order or overlapping at U+0030"),
        ("a class that is not one", swap("{ 0x0030, 0x0039, 5 },", "{ 0x0030, 0x0039, 7 },"), "class 7 at U+0030"),
        ("most of the ranges gone", lambda t: t[:t.index("    { 0x0030")] + "    { 0x0061, 0x007A, 2 },\n" +
         t[t.index("};"):], "only 1 ranges: the table is not whole"),
        ("a decomposition gone", swap("    { 0x00E9, 0x0065, 0x0301, 1 },\n", ""),
         "U+00E9 -> U+0065 U+0301, 1 is not in the table"),
        ("the decompositions out of order", swap(grave + acute, acute + grave),
         "the decompositions are not sorted and unique"),
        ("two characters of the same parts", swap(acute, acute.replace("0x0301", "0x0300")),
         "two characters are made of the same parts"),
        ("a character made of itself", swap(grave, grave.replace("0x0041", "0x00C0")),
         "U+00C0 does not come apart in a few steps"),
        ("a character whose second part comes apart again", swap(grave, grave.replace("0x0300", "0x0344")),
         "U+00C0 does not come apart in a few steps"),
        ("a character made with a letter", swap(grave, grave.replace("0x0300", "0x0061")),
         "U+00C0 is made with U+0061, which is not a mark"),
        ("a way of composing there is not", swap(grave, grave.replace(", 1 }", ", 3 }")), "U+00C0 is put together by 3"),
        ("one part put together by NFC", swap("{ 0x212A, 0x004B, 0x0000, 0 }", "{ 0x212A, 0x004B, 0x0000, 1 }"),
         "U+212A is put together by 1"),
        ("most of the decompositions gone", lambda t: t[:t.index(acute)] + t[t.index("};", t.index(acute)):],
         "only 1 decompositions: the table is not whole"),
        ("the mark orders out of order", swap("    { 0x0300, 0x0314, 230 },\n    { 0x0315, 0x0315, 232 },\n",
                                              "    { 0x0315, 0x0315, 232 },\n    { 0x0300, 0x0314, 230 },\n"),
         "the mark orders are out of order or overlapping at U+0300"),
        ("a mark in another order", swap("{ 0x0323, 0x0326, 220 },", "{ 0x0323, 0x0326, 230 },"),
         "U+0323 has the order 230 in the table, and must have 220"),
        ("most of the mark orders gone", lambda t: t[:t.index("    { 0x0315, 0x0315, 232 }")] +
         t[t.index("};", t.index("    { 0x0315, 0x0315, 232 }")):], "only 1 ranges of mark orders: the table is not whole"),
    ]
    for label, edit, words in shape_cases:
        broken(label + " (shape and anchors)", UNICODE, inc, both(edit, elsewhere), 1, words)
        cases += 1
    broken("no version recorded", UNICODE, inc,
           swap('#define SPX_UNICODE_VERSION "%s"' % version, "#define SPX_UNICODE_VERSION"), 2, "CANNOT CHECK")
    cases += 1

    # Unbroken, under another Python: a NOTE that says what was not done, and
    # with --exact (the native lane's) a refusal to call that a check.
    with tempfile.TemporaryDirectory() as tmp:
        copy_tree(tmp)
        edit_file(tmp, inc, elsewhere)
        status, out = run_tool(tmp, UNICODE, "--check")
        if status != 0 or "NOTE" not in out or "not compared byte for byte" not in out or ": OK (" in out:
            fail("%s under another Python: expected exit 0 with a NOTE and no OK: %s" % (UNICODE, out.strip()[-300:]))
        status, out = run_tool(tmp, UNICODE, "--check", "--exact")
        if status != 2 or "CANNOT CHECK" not in out:
            fail("%s --exact under another Python: expected exit 2: %s" % (UNICODE, out.strip()[-300:]))
        cases += 2

    # What only the byte-for-byte half can see: a class changed in a range no
    # anchor names. The shape half must pass it (that is WHY the other half
    # and --exact exist; if this starts failing there, an anchor now covers
    # the range and the fixture needs another one).
    quiet = swap("{ 0x00D8, 0x00DE, 1 },", "{ 0x00D8, 0x00DE, 2 },")
    with tempfile.TemporaryDirectory() as tmp:
        copy_tree(tmp)
        if not edit_file(tmp, inc, both(quiet, elsewhere)):
            fail("%s, a range no anchor names: the fixture is stale" % UNICODE)
        status, out = run_tool(tmp, UNICODE, "--check")
        if status != 0 or "NOTE" not in out:
            fail("%s: an anchor now sees U+00D8..U+00DE, so the byte-for-byte fixture proves nothing: %s"
                 % (UNICODE, out.strip()[-300:]))
        cases += 1
    if same:
        broken("a range no anchor names (byte for byte)", UNICODE, inc, quiet, 1, "is not what this tool writes")
        broken("the same, with --exact", UNICODE, inc, quiet, 1, "is not what this tool writes",
               args=("--check", "--exact"))
        cases += 2
        note = "byte for byte too: this Python carries the table's Unicode %s" % version
    else:
        note = ("by shape and anchors ONLY: this Python carries Unicode %s and the table is %s, so the "
                "byte-for-byte half was not exercised here" % (unicodedata.unidata_version, version))

    # --- the encoding tables -----------------------------------------------
    broken("one byte of one encoding", ENCODINGS, "src/spell_encodings.inc",
           swap("    0x0080, 0x0081,", "    0x0080, 0x0091,"), 1, "is not what this tool writes")
    broken("an encoding's name", ENCODINGS, "src/spell_encodings.inc",
           swap('{ "koi8r", "KOI8-R",', '{ "koi8r", "KOI8-RU",'), 1, "is not what this tool writes")
    broken("an encoding gone from the tool", ENCODINGS, "tools/" + ENCODINGS,
           swap('    (["koi8u"], "KOI8-U", "koi8_u"),\n', ""), 1, "is not what this tool writes")
    cases += 3

    # --- the catalog and its page ------------------------------------------
    inc = "src/spell_catalog.inc"
    with open(os.path.join(HERE, "src", "spell_catalog.inc"), encoding="ascii") as f:
        first = re.search(r'\{ "([^"]+)", "([^"]+)", "([^"]+)",', f.read())
    tag, name, license_id = first.group(1), first.group(2), first.group(3)
    older = MAKER.OLDER["en-ZA"]
    head = '{ "%s", "%s", ' % (tag, name)
    catalog_cases = [
        ("rows out of order", inc, swap_rows, 1, "the tags are not sorted and unique"),
        ("a license nobody has decided on", inc, swap(head + '"%s",' % license_id, head + '"WTFPL",'), 1,
         "%s: license WTFPL is not in KNOWN_LICENSES" % tag),
        ("a row with no license at all", inc, swap(head + '"%s",' % license_id, head + '"",'), 1,
         "%s: no license" % tag),
        ("a tag that is not one", inc, swap('{ "%s", ' % tag, '{ "../%s", ' % tag), 1,
         "../%s: not a language tag" % tag),
        ("the table at another commit than the tool", inc,
         swap('SPX_DICTIONARY_COMMIT "8cfea406', 'SPX_DICTIONARY_COMMIT "9cfea406'), 1, "the table names commit 9cfea406"),
        ("the tool at another commit than the table", "tools/" + CATALOG_TOOL,
         swap('COMMIT = "8cfea406', 'COMMIT = "7cfea406'), 1, "the tool 7cfea406"),
        ("a dictionary back at the commit that has it with a mistake", inc, swap('"%s"' % older, "SPX_DICTIONARY_COMMIT"),
         1, "en-ZA: the table has it at commit %s, and the tool at %s" % (CATALOG, older)),
        ("a dictionary at a commit the tool does not name", inc, swap(head + '"%s", SPX_DICTIONARY_COMMIT,' % license_id,
                                                                      head + '"%s", "%s",' % (license_id, older)),
         1, "%s: the table has it at commit %s, and the tool at %s" % (tag, older, CATALOG)),
        ("a dictionary that is left out for its mistake", inc, swap('{ "hyw", ', '{ "hy", '), 1,
         "hy is left out (line 907: SFX VD"),
        ("a dictionary that is left out for its few words", inc, swap('{ "ru", ', '{ "rw", '), 1,
         "rw is left out (a .dic of 62 words), and the table has it"),
        ("a dictionary of an older commit gone", inc, swap('{ "en-ZA", ', '{ "en-ZB", '), 1,
         "en-ZA is taken from an older commit, and the table does not have it"),
        # As a tool with another REPOSITORY would have written it: the
        # comment and the #define both (the #define alone is a hand edit,
        # and is the case after this one).
        ("the table from another repository", inc,
         both(swap("from github.com/wooorm/dictionaries at the", "from github.com/someone/else at the"),
              swap('SPX_DICTIONARY_REPOSITORY "wooorm/dictionaries"', 'SPX_DICTIONARY_REPOSITORY "someone/else"')), 1,
         "the table names repository someone/else"),
        ("the repository changed in one of its two places", inc,
         swap('SPX_DICTIONARY_REPOSITORY "wooorm/dictionaries"', 'SPX_DICTIONARY_REPOSITORY "someone/else"'), 2,
         "does not read back as itself"),
        ("the page edited by hand", "docs/dictionaries.md", swap("| `en` | English |", "| `en` | English (US) |"), 1,
         "docs/dictionaries.md is not what the table gives"),
        ("the page behind the table", inc, swap(head, '{ "%s", "%s (renamed)", ' % (tag, name)), 1,
         "docs/dictionaries.md is not what the table gives"),
        ("an .aff's checksum cut short", inc,
         lambda t: re.sub(r'(\{ "[^\n]*\n      \d+, ")([0-9a-f]{63})[0-9a-f](",)', r"\1\2\3", t, count=1), 1,
         "%s: its aff has no size or no SHA-256" % tag),
        ("a .dic of no size", inc,
         lambda t: re.sub(r'(\{ "[^\n]*\n[^\n]*\n      )\d+(, ")', r"\g<1>0\2", t, count=1), 1,
         "%s: its dic has no size or no SHA-256" % tag),
        ("a license file's checksum cut short", inc,
         lambda t: re.sub(r'(\d+, ")([0-9a-f]{63})[0-9a-f](" \},)', r"\1\2\3", t, count=1), 1,
         "%s: its license file's size and SHA-256 disagree" % tag),
        ("the README's number of dictionaries", "README.md", swap("where to download 90 of", "where to download 92 of"),
         1, "README.md says there are 92 dictionaries, and the table has 90"),
        ("the guide's number of dictionaries", "docs/getting-started.md", swap("where 90 of them", "where 91 of them"),
         1, "docs/getting-started.md says there are 91 dictionaries, and the table has 90"),
        ("a page that says it in other words", "README.md", swap("where to download 90 of", "where to find 90 of"),
         1, "README.md does not say how many dictionaries there are"),
        ("most of the table gone", inc, keep_rows(10), 2, "only 10 rows read"),
        ("a hand edit that does not read back", inc, swap(head, '{ "%s",  "%s", ' % (tag, name)), 2,
         "does not read back as itself"),
        ("no table at all", inc, lambda t: "", 2, "CANNOT CHECK"),
    ]
    for label, rel, edit, status, words in catalog_cases:
        broken(label, CATALOG_TOOL, rel, edit, status, words)
        cases += 1
    with tempfile.TemporaryDirectory() as tmp:
        copy_tree(tmp)
        os.remove(os.path.join(tmp, "docs", "dictionaries.md"))
        status, out = run_tool(tmp, CATALOG_TOOL, "--check")
        if status != 1 or "docs/dictionaries.md is missing" not in out:
            fail("%s, the page gone: exit %d: %s" % (CATALOG_TOOL, status, out.strip()[-300:]))
        cases += 1
    # WRITING the page (no --check) over a table at another commit than the
    # tool must refuse and leave the page as it was: the page names the
    # tool's commit.
    with tempfile.TemporaryDirectory() as tmp:
        copy_tree(tmp)
        edit_file(tmp, "tools/" + CATALOG_TOOL, swap('COMMIT = "8cfea406', 'COMMIT = "7cfea406'))
        page = os.path.join(tmp, "docs", "dictionaries.md")
        with open(page, "rb") as f:
            before = f.read()
        status, out = run_tool(tmp, CATALOG_TOOL)
        with open(page, "rb") as f:
            after = f.read()
        if status != 2 or "CANNOT CHECK" not in out or after != before:
            fail("%s writing a page over a table at another commit: exit %d, page %s: %s"
                 % (CATALOG_TOOL, status, "changed" if after != before else "kept", out.strip()[-300:]))
        cases += 1
    return cases, note


# ---------------------------------------------------------------------------
# 3. How the catalog is made
# ---------------------------------------------------------------------------
# An .aff Hunspell reads whole, though not a tidy one: a byte order mark, tabs,
# a table of no rows where that is allowed, and a row whose first word is
# misspelled, which Hunspell does not look at (the Latin dictionary has one).
SOUND = """\ufeffSET UTF-8
TRY abc
# a comment

BREAK 0
ICONV 2
ICONV \u2019 '
ICONV\t\u2018\t'
REP 1
REP f ph
MAP 1
MAP a(ae)
SFX Aa Y 2
SFK Aa 0 s .
SFX Aa y ies y
PFX Re N 1
PFX   Re   0   re   .
"""
# (label, old, new, the mistake as aff_mistake words it)
AFF_CASES = [
    ("a table a second time", "REP 1\n", "ICONV 1\nICONV x y\nREP 1\n", "line 9: a second ICONV"),
    ("a row more than a table says", "ICONV 2", "ICONV 1", "line 8: a second ICONV"),
    ("a row fewer than a table says", "MAP 1", "MAP 2", "line 13: not a whole row of MAP, which says it has 2"),
    ("a row with a field missing", "REP f ph", "REP f", "line 10: not a whole row of REP, which says it has 1"),
    ("a table of no rows", "MAP 1\nMAP a(ae)\n", "MAP 0\n", "line 11: MAP with no number of rows"),
    ("a row more than a class says", "Aa Y 2", "Aa Y 1", "line 15: SFX Aa with no number of rows, or a row more than"),
    ("a row fewer than a class says", "Aa Y 2", "Aa Y 3", "line 16: not a whole row of SFX Aa, which says it has 3"),
    ("a class that does not say", "Re N 1", "Re N", "line 16: PFX Re with no number of rows"),
    ("a class the file ends in", "Re N 1", "Re N 9", "line 18: not a whole row of PFX Re, which says it has 9"),
    ("a setting a second time", "TRY abc", "TRY abc\nTRY abc", "line 3: a second TRY"),
    ("one setting by its two names", "TRY abc", "NEEDAFFIX X\nPSEUDOROOT Y", "line 3: a second PSEUDOROOT"),
    ("a setting of nothing", "TRY abc", "TRY", "line 2: TRY, and nothing after it"),
]


def small_repository(tmp):
    """A collection of three dictionaries, and its two commits: aa is sound in
    both, bb has a mistake in the second, cc has one in both."""
    repo = os.path.join(tmp, "collection")
    git = ["git", "-C", repo, "-c", "user.name=t", "-c", "user.email=t@example.invalid", "-c", "commit.gpgsign=false"]
    subprocess.run(["git", "init", "-q", repo], check=True, stdout=subprocess.DEVNULL)
    mistaken = SOUND.replace("Aa Y 2", "Aa Y 1")
    commits = []
    for words, affs in (("1\nword\n", {"aa": SOUND, "bb": SOUND, "cc": mistaken}),
                        ("2\nword\nwords\n", {"aa": SOUND, "bb": mistaken, "cc": mistaken})):
        for tag, aff in affs.items():
            folder = os.path.join(repo, "dictionaries", tag)
            os.makedirs(folder, exist_ok=True)
            files = {"index.aff": aff, "index.dic": words, "package.json": json.dumps(
                {"description": "Language %s spelling dictionary" % tag, "license": "MIT"})}
            if tag == "aa":
                files["license"] = "The license.\n"
            for name, text in files.items():
                with open(os.path.join(folder, name), "w", encoding="utf-8", newline="\n") as f:
                    f.write(text)
        subprocess.run(git + ["add", "-A"], check=True, stdout=subprocess.DEVNULL)
        subprocess.run(git + ["commit", "-q", "-m", "x"], check=True, stdout=subprocess.DEVNULL)
        commits.append(subprocess.run(git + ["rev-parse", "HEAD"], check=True, capture_output=True,
                                      text=True).stdout.strip())
    return repo, commits[0], commits[1]


def test_maker():
    cases = 1
    if MAKER.aff_mistake(SOUND):
        fail("aff_mistake, a sound .aff: %s" % MAKER.aff_mistake(SOUND))
    for label, old, new, want in AFF_CASES:
        cases += 1
        got = MAKER.aff_mistake(SOUND.replace(old, new, 1))
        if old not in SOUND or not got.startswith(want):
            fail("aff_mistake, %s: %r, expected %r" % (label, got, want))

    kept = MAKER.COMMIT, MAKER.OLDER, MAKER.LEFT_OUT, MAKER.MIN_WORDS
    try:
        MAKER.MIN_WORDS = 1
        with tempfile.TemporaryDirectory() as tmp:
            repo, first, second = small_repository(tmp)
            why = "line 15: SFX Aa with no number of rows, or a row more than it says"
            MAKER.COMMIT, MAKER.OLDER, MAKER.LEFT_OUT = second, {"bb": first}, {"cc": why}
            rows = MAKER.read_source(repo)
            cases += 1
            if [(r["tag"], r["name"], r["commit"], r["dic_bytes"], r["license_bytes"]) for r in rows] != [
                    ("aa", "Language aa", second, 13, 13), ("bb", "Language bb", first, 7, 0)]:
                fail("read_source, one dictionary of an older commit and one left out: %s" % rows)
            cases += 1
            if MAKER.parse_inc(MAKER.render_inc(rows)) != (second, MAKER.REPOSITORY, rows):
                fail("a table with a row at an older commit does not read back as itself")
            empty = os.path.join(tmp, "empty")
            os.mkdir(empty)
            refused = [
                ("a mistake nobody has decided on", repo, second, {}, {"cc": why}, "bb has a fault, line 15: SFX Aa"),
                ("an older commit with the mistake in it too", repo, second, {"bb": second}, {"cc": why},
                 "bb has a fault, line 15: SFX Aa"),
                ("an older commit that is no longer needed", repo, second, {"aa": first, "bb": first}, {"cc": why},
                 "aa has no fault at %s any more" % second),
                ("one left out for a mistake that has changed", repo, second, {"bb": first}, {"cc": "line 1: a second SET"},
                 'cc is left out for "line 1: a second SET", and at %s it has line 15' % second),
                ("one left out that is mended", repo, second, {"bb": first}, {"aa": why, "cc": why}, "it has no fault"),
                ("one left out that is not there", repo, second, {"bb": first}, {"cc": why, "dd": why},
                 "dd is in OLDER or LEFT_OUT, and is no dictionary of"),
                ("a clone without the commit", repo, "f" * 40, {}, {}, "is not a clone of"),
                ("a clone without the older commit", repo, second, {"bb": "f" * 40}, {"cc": why}, "is not a clone of"),
                ("a folder that is no clone", empty, second, {"bb": first}, {"cc": why}, "is not a clone of"),
            ]
            for label, folder, MAKER.COMMIT, MAKER.OLDER, MAKER.LEFT_OUT, want in refused:
                cases += 1
                try:
                    MAKER.read_source(folder)
                    fail("read_source, %s: not refused" % label)
                except MAKER.Blind as e:
                    if want not in str(e):
                        fail("read_source, %s: refused, but it does not say %r: %s" % (label, want, e))
            # aa has two words at the second commit, and bb one at the first.
            MAKER.COMMIT, MAKER.OLDER, MAKER.LEFT_OUT, MAKER.MIN_WORDS = second, {"bb": first}, {"cc": why}, 2
            cases += 1
            try:
                MAKER.read_source(repo)
                fail("read_source, a dictionary of one word where two are the least: not refused")
            except MAKER.Blind as e:
                if "bb has a fault, a .dic of 1 words" not in str(e):
                    fail("read_source, a dictionary of one word: refused, but not for that: %s" % e)
    finally:
        MAKER.COMMIT, MAKER.OLDER, MAKER.LEFT_OUT, MAKER.MIN_WORDS = kept
    return cases


# ---------------------------------------------------------------------------
# 4. fetch-dictionary.py
# ---------------------------------------------------------------------------
def test_fetch():
    repository, rows = FETCH.catalog()
    cases = 0
    # The newest commit, and the older one of the dictionary that is taken from it.
    for tag, commit in (("en", CATALOG), ("en-ZA", MAKER.OLDER["en-ZA"])):
        want = "https://raw.githubusercontent.com/%s/%s/dictionaries/%s/index.aff" % (repository, commit, tag)
        got = FETCH.address(repository, rows[tag], "index.aff") if tag in rows else "no such dictionary"
        if got != want:
            fail("fetch-dictionary: the catalog it reads or the address it builds is wrong: %r, expected %r" % (got, want))
        cases += 1

    good = b"the words of a dictionary\n"
    row = {"tag": "xx", "commit": "c" * 40, "aff_bytes": len(good), "aff_sha256": hashlib.sha256(good).hexdigest(),
           "dic_bytes": len(good), "dic_sha256": hashlib.sha256(good).hexdigest(),
           "license_bytes": 0, "license_sha256": ""}
    checks = [
        ("the file itself", FETCH.verify(row, "aff", good), None),
        ("one byte short", FETCH.verify(row, "aff", good[:-1]), "bytes, and the catalog's is"),
        ("the right size and other bytes", FETCH.verify(row, "aff", good[:-2] + b"!\n"), "SHA-256"),
        ("nothing at all", FETCH.verify(row, "aff", b""), "bytes, and the catalog's is"),
        ("a part the catalog has none of", FETCH.verify(row, "license", good), "has no license file"),
    ]
    for label, got, want_words in checks:
        cases += 1
        if want_words is None:
            if got is not None:
                fail("fetch-dictionary verify, %s: refused: %s" % (label, got))
        elif got is None or want_words not in got:
            fail("fetch-dictionary verify, %s: %r" % (label, got))

    # main(), with the catalog and the download replaced: what is refused
    # must not be written, what is right must be, and what is there and
    # right must not be asked for again.
    real_catalog, real_download, real_stdout = FETCH.catalog, FETCH.download, sys.stdout
    served = {}

    def serve(url):
        folder, name = url.rsplit("/", 1)
        if folder != "https://raw.githubusercontent.com/nobody/nothing/%s/dictionaries/xx" % ("c" * 40):
            fail("fetch-dictionary main asks for %s" % url)
        data = served[name]
        if data is None:
            raise OSError("no network in a test")
        return data

    def run(argv):
        sys.stdout = open(os.devnull, "w")
        try:
            return FETCH.main(argv)
        finally:
            sys.stdout.close()
            sys.stdout = real_stdout

    FETCH.catalog = lambda: ("nobody/nothing", {"xx": row})
    FETCH.download = serve
    try:
        with tempfile.TemporaryDirectory() as tmp:
            folder = os.path.join(tmp, "xx")
            served.update({"index.aff": good, "index.dic": good + b"more"})
            status = run(["--into", tmp, "xx"])
            cases += 1
            if status != 1 or sorted(os.listdir(folder)) != ["index.aff"]:
                fail("fetch-dictionary main, a .dic that is not the catalog's: exit %d, files %s"
                     % (status, sorted(os.listdir(folder))))
            served["index.dic"] = None
            status = run(["--into", tmp, "xx"])
            cases += 1
            if status != 1 or sorted(os.listdir(folder)) != ["index.aff"]:
                fail("fetch-dictionary main, a download that fails: exit %d, files %s"
                     % (status, sorted(os.listdir(folder))))
            served.update({"index.dic": good, "index.aff": b"must not be asked for again"})
            status = run(["--into", tmp, "xx"])
            cases += 1
            if status != 0 or sorted(os.listdir(folder)) != ["index.aff", "index.dic"] \
                    or open(os.path.join(folder, "index.dic"), "rb").read() != good \
                    or open(os.path.join(folder, "index.aff"), "rb").read() != good:
                fail("fetch-dictionary main, the try that should work: exit %d, files %s"
                     % (status, sorted(os.listdir(folder))))
            # A file on disk that is NOT the catalog's is replaced, not believed.
            with open(os.path.join(folder, "index.aff"), "wb") as f:
                f.write(b"something else\n")
            served["index.aff"] = good
            status = run(["--into", tmp, "xx"])
            cases += 1
            if status != 0 or open(os.path.join(folder, "index.aff"), "rb").read() != good:
                fail("fetch-dictionary main, a wrong file already on disk: exit %d" % status)
            for argv, label in ((["--into", tmp, "zz"], "an unknown tag"), ([tmp, "xx"], "no folder named"),
                                (["--into", tmp], "no tag named"), (["xx", "--into"], "--into with nothing after it")):
                status = run(argv)
                cases += 1
                if status != 2:
                    fail("fetch-dictionary main, %s: exit %d, expected 2" % (label, status))
            if os.path.exists(os.path.join(tmp, "zz")):
                fail("fetch-dictionary main, an unknown tag: it made a folder for it")
    finally:
        sys.stdout = real_stdout
        FETCH.catalog, FETCH.download = real_catalog, real_download
    return cases


# What stands for an engine: it takes the script it is given, and for each
# test writes the lines FAKE_SAYS holds for it ("hang": it never ends), and
# then ends with the status FAKE_ENDS holds for it, or 0.
FAKE_ENGINE = """#!/usr/bin/env python3
import json, os, sys, time
script = open(sys.argv[-1]).read()
what = script.split('"')[1].split(" ")[1]
says = json.loads(os.environ["FAKE_SAYS"])[what]
if says == "hang":
    time.sleep(60)
if "-ui" not in sys.argv or "DISPLAY" in os.environ:
    says = "SUMMARY 0 1"
for name in ("SPELLXT_ARG_0", "SPELLXT_ARGS"):
    if name not in os.environ:
        says = "SUMMARY 0 1"
with open(os.environ["SPELLXT_OUT"], "a") as f:
    f.write(says + "\\n")
print("the engine's own words")
sys.exit(json.loads(os.environ["FAKE_ENDS"]).get(what, 0))
"""


def test_app_runner():
    cases = 0
    runner = load("run_app_engine_tests", "run-app-engine-tests.py")
    for name in ("engine-selftest.lc", "engine-demo.lc"):
        with open(os.path.join(HERE, "tests", name), encoding="ascii") as f:
            source = f.read()
        made = runner.app_script(source, "x")
        # Every line that prints, by the word it prints: the tool finds them
        # by what a `put` lacks, so this is another way to the same number.
        said = len(re.findall(r'(?m)^\s*put "(?:PASS |FAIL |::error|INFO |SUMMARY )', source))
        turned = len(re.findall(r"(?m)^\s*spxPrint\b", made))
        cases += 1
        if turned != said or said < 5:
            fail("run-app-engine-tests, %s: %d lines print and %d were turned" % (name, said, turned))
        handlers = re.findall(r"(?m)^(?:on|command|function) \w+.*$", source)
        kept = re.findall(r"(?m)^(?:on|command|function) \w+.*$", made)
        cases += 1
        if kept != ["command spxPrint pText"] + handlers + ["on startup"]:
            fail("run-app-engine-tests, %s: its handlers are not the ones of the file" % name)
        for label, broken_source, why in (
                ("no ?>", source.rstrip()[:-2], "does not start with"),
                ("no <?lc", source[len("<?lc\n"):], "does not start with"),
                ("no main part", source[:source.rindex("\nlocal t")] + "\n?>\n", "has no main part"),
                ("no SUMMARY", source.replace('put "SUMMARY ', 'get "SUMMARY '), "prints in a way"),
                ("a line printed after a then", source.replace("\n   if pOk then\n", '\n   if pOk then put "PASS " & pName\n   if pOk then\n', 1), "prints after a then")):
            cases += 1
            try:
                runner.app_script(broken_source, "x")
                fail("run-app-engine-tests, %s with %s was taken" % (name, label))
            except runner.Refused as refused:
                if why not in str(refused):
                    fail("run-app-engine-tests, %s with %s: refused with %r" % (name, label, str(refused)))

    floors = runner.FLOORS
    good = {what: "SUMMARY %d 0" % floors[what][0] for what in floors}
    good["demo"] = "PASS one\n" + good["demo"]
    with tempfile.TemporaryDirectory(prefix="spellxt-app-gate-") as tmp:
        engine = os.path.join(tmp, "engine")
        with open(engine, "w") as f:
            f.write(FAKE_ENGINE)
        os.chmod(engine, 0o755)
        for name in ("spellxt.lcm", "spellxt.so"):
            open(os.path.join(tmp, name), "w").close()
        for label, change, options, want_status, want_text in (
                ("every test passes", {}, [], 0, "run-app-engine-tests: OK"),
                ("the engine crashes as it closes", {"ends": {"demo": 139}}, [], 1, "the engine's own words\n\nrun-app-engine-tests: FAIL - demo: every check passed, and then the engine ended with 139"),
                ("a check failed", {"demo": "FAIL it - so\nSUMMARY 900 1"}, [], 1, "demo: 1 of 901 checks failed"),
                ("fewer checks than there are", {"selftest": "SUMMARY %d 0" % (floors["selftest"][0] - 1)}, [], 1, "only %d checks ran" % (floors["selftest"][0] - 1)),
                ("no last line", {"without": "PASS one"}, [], 1, "without: no SUMMARY line"),
                ("nothing written", {"without": ""}, [], 1, "without: no SUMMARY line"),
                ("an engine that never ends", {"selftest": "hang"}, ["--only", "selftest", "--timeout", "1"], 1, "did not end in 1 s"),
                ("the real dictionary's count is asked for with it", {}, ["--dictionaries", tmp], 1, "the floor is %d" % floors["selftest"][1]),
                ("no engine", {}, ["no such engine"], 1, "no engine at")):
            where = engine
            if options == ["no such engine"]:
                where, options = os.path.join(tmp, "none"), []
            change = dict(change)
            env = dict(os.environ, FAKE_ENDS=json.dumps(change.pop("ends", {})),
                       FAKE_SAYS=json.dumps(dict(good, **change)), DISPLAY=":0")
            ran = subprocess.run([sys.executable, os.path.join(HERE, "tools", "run-app-engine-tests.py"), where,
                                  os.path.join(tmp, "spellxt.lcm"), os.path.join(tmp, "spellxt.so")] + options,
                                 stdout=subprocess.PIPE, stderr=subprocess.STDOUT, env=env, timeout=60)
            said = ran.stdout.decode("utf-8", "replace")
            cases += 1
            if ran.returncode != want_status or want_text not in said:
                fail("run-app-engine-tests, %s: exit %d, said %r" % (label, ran.returncode, said[-300:]))
    return cases


def main():
    pins = test_pins()
    generators, note = test_generators()
    maker = test_maker()
    fetch = test_fetch()
    app = test_app_runner()
    if FAILED:
        print("test-member-gates: FAILED (%d)" % len(FAILED))
        return 1
    print("test-member-gates: OK (%d cases of the pins, %d of the generated files, %d of how the catalog is made, "
          "%d of the dictionary download, %d of the runner for an app's engine; every break refused by name and "
          "the unbroken files pass. The Unicode table: %s)" % (pins, generators, maker, fetch, app, note))
    return 0


if __name__ == "__main__":
    sys.exit(main())
