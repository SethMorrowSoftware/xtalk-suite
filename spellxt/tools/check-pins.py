#!/usr/bin/env python3
"""check-pins.py - the pinned Hunspell, the dictionary catalog's commit and
the Unicode version, said the same way everywhere.

spellxt builds Hunspell from source at one pinned commit (CMakeLists.txt),
names every dictionary it can download at one commit of another repository
(tools/build-dictionary-catalog.py, written into src/spell_catalog.inc), and
finds words with tables of one Unicode version (src/spell_unicode.inc).
Those three are then WRITTEN in more places, and a hand-copied number goes
stale silently (the suite root's lesson):

  * CMakeLists.txt itself: the version beside the commit, the FetchContent
    that must fetch that commit, and the tag its comment names;
  * THIRD-PARTY-LICENSES.md (which a package ships as the notice of what is
    inside it): Hunspell's version and commit, the catalog's commit and the
    older one of any dictionary taken from another, and no commit that is
    not a pin;
  * the version text the two tests expect from the built library, and the
    example in spellLibraryVersion's doc block (Hunspell reports its own
    version and the shim its tables', so a bump that forgets a place fails
    here);
  * README.md, CLAUDE.md and the hand-written pages under docs/: the
    Hunspell version where they name one ("Hunspell 1.2.3" or "its v1.2.3
    tag"), the Unicode version where they name one, and no commit that is
    not a pin. A version is found across a line break too: prose is
    wrapped, and a number on the next line is still a number someone reads;
  * CLAUDE.md's "**ABI <n>**", against the shim's;
  * the address of a dictionary's file, in one form in the shim (which
    spellDictionaryURL gives a script) and in tools/fetch-dictionary.py
    (which the tests' dictionary comes through).

    python3 tools/check-pins.py
        the gate, compiler-free.

    python3 tools/check-pins.py --source <folder>
        also, over the FETCHED source of a configured build (the native
        lane runs this over build/_deps): the Hunspell checkout, found as
        <folder>/hunspell-src or <folder>/hunspell, is at the pinned commit.

Exit status: 0 held, 1 a difference, 2 an input could not be read.
"""
import os
import re
import subprocess
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
FILES = (("CMakeLists.txt",), ("THIRD-PARTY-LICENSES.md",), ("src", "spell_shim.cpp"),
         ("src", "spell_unicode.inc"), ("src", "spell_catalog.inc"), ("tools", "build-dictionary-catalog.py"),
         ("tools", "fetch-dictionary.py"), ("tests", "smoke_test.c"), ("tests", "engine-selftest.lc"),
         ("src", "spellxt.lcb"), ("README.md",), ("docs", "getting-started.md"), ("docs", "building.md"),
         ("CLAUDE.md",))
# The hand-written pages (docs/dictionaries.md and docs/api-reference.md are
# generated, each held by its own tool's --check).
PAGES = ((10, "README.md"), (11, "docs/getting-started.md"), (12, "docs/building.md"), (13, "CLAUDE.md"))

COMMIT_RE = r"\b[0-9a-f]{40}\b"
# How a page names Hunspell's version: "Hunspell 1.7.6", "Hunspell v1.7.6",
# or "its v1.7.6 tag" (CMakeLists.txt's own words for the pin).
HUNSPELL_RE = r"\b(?:Hunspell v?|its v)(\d+\.\d+\.\d+)\b"
UNICODE_RE = r"\bUnicode (\d+\.\d+\.\d+)\b"


def flat(text):
    """A page with every run of white space one space, so a version that a
    line break parted from its name is still found."""
    return re.sub(r"\s+", " ", text)


def read_pins(cmake_text, shim_text, unicode_text, catalog_text, tool_text):
    """({name: value}, problems): hunspell_version, hunspell_commit, abi,
    unicode, catalog_commit, catalog_repository."""
    pins, problems = {}, []
    version = re.search(r'^set\(SPELLXT_HUNSPELL_VERSION "([0-9][0-9.]*)"\)$', cmake_text, re.M)
    commit = re.search(r'^set\(SPELLXT_HUNSPELL_COMMIT "([0-9a-f]{40})"\)$', cmake_text, re.M)
    if not version or not commit:
        problems.append("CMakeLists.txt: cannot find Hunspell's pin (SPELLXT_HUNSPELL_VERSION and "
                        "SPELLXT_HUNSPELL_COMMIT)")
    else:
        pins["hunspell_version"], pins["hunspell_commit"] = version.group(1), commit.group(1)
        if "GIT_TAG        ${SPELLXT_HUNSPELL_COMMIT}" not in cmake_text:
            problems.append("CMakeLists.txt: no FetchContent fetches ${SPELLXT_HUNSPELL_COMMIT}")
        if "its v%s tag" % version.group(1) not in cmake_text:
            problems.append("CMakeLists.txt: the comment over the pin does not name 'its v%s tag'" % version.group(1))
    abi = re.search(r"^#define SPX_ABI_VERSION (\d+)$", shim_text, re.M)
    if not abi:
        problems.append("src/spell_shim.cpp: cannot find '#define SPX_ABI_VERSION <number>'")
    else:
        pins["abi"] = abi.group(1)
    uni = re.search(r'^#define SPX_UNICODE_VERSION "([0-9.]+)"$', unicode_text, re.M)
    if not uni:
        problems.append("src/spell_unicode.inc: cannot find SPX_UNICODE_VERSION")
    else:
        pins["unicode"] = uni.group(1)
    table = re.search(r'^#define SPX_DICTIONARY_COMMIT "([0-9a-f]{40})"$', catalog_text, re.M)
    table_repo = re.search(r'^#define SPX_DICTIONARY_REPOSITORY "([^"]+)"$', catalog_text, re.M)
    tool = re.search(r'^COMMIT = "([0-9a-f]{40})"$', tool_text, re.M)
    tool_repo = re.search(r'^REPOSITORY = "([^"]+)"$', tool_text, re.M)
    if not table or not table_repo or not tool or not tool_repo:
        problems.append("cannot find the catalog's repository and commit (SPX_DICTIONARY_REPOSITORY and "
                        "SPX_DICTIONARY_COMMIT in src/spell_catalog.inc, REPOSITORY and COMMIT in "
                        "tools/build-dictionary-catalog.py)")
    else:
        pins["catalog_commit"], pins["catalog_repository"] = table.group(1), table_repo.group(1)
        # A dictionary with a mistake at that commit is taken from an older one.
        pins["catalog_older"] = sorted(set(re.findall(r'^    \{ .*, "([0-9a-f]{40})",$', catalog_text, re.M)))
        if tool.group(1) != table.group(1):
            problems.append("the catalog is at %s in src/spell_catalog.inc and %s in "
                            "tools/build-dictionary-catalog.py" % (table.group(1), tool.group(1)))
        if tool_repo.group(1) != table_repo.group(1):
            problems.append("the catalog's repository is %s in src/spell_catalog.inc and %s in "
                            "tools/build-dictionary-catalog.py" % (table_repo.group(1), tool_repo.group(1)))
    return pins, problems


def check(cmake_text, licenses_text, shim_text, unicode_text, catalog_text, tool_text, fetch_text, smoke_text,
          selftest_text, lcb_text, readme_text, started_text, building_text, claude_text):
    """Problems. Pure: the fixture test drives it on mutated text."""
    pins, problems = read_pins(cmake_text, shim_text, unicode_text, catalog_text, tool_text)
    texts = {10: flat(readme_text), 11: flat(started_text), 12: flat(building_text), 13: flat(claude_text)}
    catalog = [pins[k] for k in ("catalog_commit",) if k in pins] + pins.get("catalog_older", [])
    known = {pins.get("hunspell_commit"), *catalog} - {None}

    if "hunspell_version" in pins:
        version, commit = pins["hunspell_version"], pins["hunspell_commit"]
        if not re.search(r"^## Hunspell %s\b" % re.escape(version), licenses_text, re.M):
            problems.append("THIRD-PARTY-LICENSES.md has no heading '## Hunspell %s'" % version)
        if commit not in licenses_text:
            problems.append("THIRD-PARTY-LICENSES.md does not name Hunspell's pinned commit %s" % commit)
        if "abi" in pins:
            said = "spellxt ABI %s; Hunspell %s; Unicode " % (pins["abi"], version)
            for label, text in (("tests/smoke_test.c", smoke_text), ("tests/engine-selftest.lc", selftest_text)):
                if said not in text:
                    problems.append('%s does not expect "%s" from the library\'s version text' % (label, said))
            if "unicode" in pins:
                full = said + pins["unicode"]
                if full not in re.sub(r"\s+", " ", lcb_text):
                    problems.append('src/spellxt.lcb: spellLibraryVersion\'s doc block does not give "%s"' % full)
        for index, label in PAGES:
            named = set(re.findall(HUNSPELL_RE, texts[index]))
            for other in sorted(named - {version}):
                problems.append("%s names Hunspell %s, and the pin is %s" % (label, other, version))
        for index, label in ((10, "README.md"), (13, "CLAUDE.md")):
            if version not in set(re.findall(HUNSPELL_RE, texts[index])):
                problems.append("%s does not name the pinned Hunspell %s" % (label, version))
    if "abi" in pins:
        said = re.findall(r"\*\*ABI (\d+)\*\*", texts[13])
        if said != [pins["abi"]]:
            problems.append("CLAUDE.md must say '**ABI %s**' once, as the shim's SPX_ABI_VERSION does: it says %s"
                            % (pins["abi"], ", ".join(said) or "no ABI"))
    for commit in catalog:
        if commit not in licenses_text:
            problems.append("THIRD-PARTY-LICENSES.md does not name the catalog's commit %s" % commit)
    for stray in sorted(set(re.findall(COMMIT_RE, licenses_text)) - known):
        problems.append("THIRD-PARTY-LICENSES.md names a commit that is not a pin: %s" % stray)
    for index, label in PAGES:
        for stray in sorted(set(re.findall(COMMIT_RE, texts[index])) - known):
            problems.append("%s names a commit that is not a pin: %s" % (label, stray))
        if "unicode" in pins:
            for other in sorted(set(re.findall(UNICODE_RE, texts[index])) - {pins["unicode"]}):
                problems.append("%s names Unicode %s, and the tables are %s" % (label, other, pins["unicode"]))

    # One form of address, in the shim and in the fetch tool.
    if not re.search(r'"https://raw\.githubusercontent\.com/" SPX_DICTIONARY_REPOSITORY "/"\) \+\s*'
                     r'd->commit \+ "/dictionaries/" \+ d->tag \+ "/" \+ file', shim_text):
        problems.append("src/spell_shim.cpp: spx_dictionary_url no longer builds "
                        "https://raw.githubusercontent.com/<repository>/<commit>/dictionaries/<tag>/<file>")
    if ('"https://raw.githubusercontent.com/%s/%s/dictionaries/%s/%s" % (repository, row["commit"], row["tag"], name)'
            not in fetch_text):
        problems.append("tools/fetch-dictionary.py no longer builds "
                        "https://raw.githubusercontent.com/<repository>/<commit>/dictionaries/<tag>/<file>")
    for name in ("index.aff", "index.dic", "license"):
        if '"%s"' % name not in shim_text or '"%s"' % name not in fetch_text:
            problems.append("the shim and tools/fetch-dictionary.py do not both name the file %s" % name)
    return problems


def check_source(folder, pins):
    problems = []
    checkout = None
    for cand in (os.path.join(folder, "hunspell-src"), os.path.join(folder, "hunspell")):
        if os.path.isdir(cand):
            checkout = cand
            break
    if checkout is None:
        return ["no checkout of Hunspell in %s (hunspell-src or hunspell)" % folder]
    try:
        head = subprocess.run(["git", "-C", checkout, "rev-parse", "HEAD"], capture_output=True,
                              text=True, check=True).stdout.strip()
    except (OSError, subprocess.CalledProcessError) as e:
        return ["cannot ask git for Hunspell's commit: %s" % e]
    if head != pins.get("hunspell_commit"):
        problems.append("the Hunspell checkout is at %s, the pin is %s" % (head, pins.get("hunspell_commit")))
    return problems


def main(argv):
    try:
        texts = [open(os.path.join(ROOT, *p), encoding="utf-8").read() for p in FILES]
    except OSError as e:
        print("check-pins: cannot read its inputs: %s" % e)
        return 2
    problems = check(*texts)
    pins, _ = read_pins(texts[0], texts[2], texts[3], texts[4], texts[5])
    source = None
    if "--source" in argv:
        i = argv.index("--source")
        source = argv[i + 1] if i + 1 < len(argv) else None
        if source is None:
            print("check-pins: --source needs a folder")
            return 2
    if source and not problems:
        problems += check_source(source, pins)
    if problems:
        print("check-pins: FAILED")
        for p in problems:
            print("  - " + p)
        return 1
    print("check-pins: OK (Hunspell %s at %s, Unicode %s, the catalog at %s%s)" % (
        pins["hunspell_version"], pins["hunspell_commit"][:12], pins["unicode"], pins["catalog_commit"][:12],
        "; the fetched source agrees" if source else ""))
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
