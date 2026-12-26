#!/usr/bin/env python3
"""build-dictionary-catalog.py - the dictionaries spellxt knows how to
download: src/spell_catalog.inc (the shim's table) and docs/dictionaries.md
(the same table for people).

spellxt carries no dictionary. A stack downloads the ones it needs from
github.com/wooorm/dictionaries, a collection of Hunspell dictionaries all
normalized to UTF-8, each with the license its authors gave it. The shim
names every file at a fixed commit of that repository (COMMIT below, and an
older one for a dictionary that COMMIT has with a mistake), so an address
never changes under a stack, and it knows each file's size and SHA-256, so a
stack can refuse a download that is not the file (spellDictionaryVerify).

    # a maintainer, with a clone of wooorm/dictionaries and its history:
    git clone --filter=blob:none https://github.com/wooorm/dictionaries ~/dictionaries
    python3 tools/build-dictionary-catalog.py --source ~/dictionaries
    # anyone: docs/dictionaries.md again from the committed table
    python3 tools/build-dictionary-catalog.py
    # the gate (no clone, no network): the table is well formed, the page is
    # what the table gives, and the pages that say how many there are are right
    python3 tools/build-dictionary-catalog.py --check
    # the same, and the table is what the clone gives (when bumping COMMIT)
    python3 tools/build-dictionary-catalog.py --check --source ~/dictionaries

A dictionary's license is read from its own package.json (an SPDX
expression) and its `license` file is hashed like the two data files, so
the license a stack shows is the one that came with the words. Two
dictionaries carry no license file upstream (their package.json still says
which license); they are listed without one.

Exit status: 0 held, 1 a difference, 2 the gate could not read its inputs.
"""
import hashlib
import json
import os
import re
import subprocess
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
INC = os.path.join(ROOT, "src", "spell_catalog.inc")
PAGE = os.path.join(ROOT, "docs", "dictionaries.md")
# The hand-written pages that say how many dictionaries there are, and the
# words around the number. It went from 92 to 90 when two were left out, and
# the suite's launcher still said 92 (2026-12-26; it names no number now).
COUNTED = (("README.md", r"knows where to download (\d+) of them"),
           ("docs/getting-started.md", r"knows where (\d+) of them are"))

REPOSITORY = "wooorm/dictionaries"
COMMIT = "8cfea406b505e4d7df52d5a19bce525df98c54ab"

# Hunspell reads an .aff as far as its first mistake. It prints "Failure
# loading aff file", which nobody sees, and carries on without the last step of
# the reading, the one that makes its endings findable: such a dictionary knows
# "member" and refuses "members", whichever side of the mistake the rule is on.
# And a dictionary somebody only began marks nearly all of a text. So each is
# looked at (fault_of), and one with a fault is not taken as it is: from an
# older commit of the same repository where that is sound (OLDER), or not at
# all (LEFT_OUT). Measured on the Universal Declaration of Human Rights with
# the files of COMMIT: its en-ZA marks 138 of 1,753 words and the older one
# none, hy marks 517 of 1,560, and rw 1,240 of 1,421.
OLDER = {
    # A second ICONV table came with its next change, in November 2023. The
    # words are the same but for one (Czechia).
    "en-ZA": "170d91a1a6171dbef5c2d6bb77000bf38f3ed30f",
}
LEFT_OUT = {
    # The page tells of each, so this is what fault_of must still find there.
    # hy says 171 rows and has 172, in every version of it.
    "hy": "line 907: SFX VD with no number of rows, or a row more than it says",
    # Verbs, and 1.2 million endings for them.
    "rw": "a .dic of 62 words",
}
# The next smallest has 4,591 words (Klingon) and 6,632 (Vietnamese, whose
# words are syllables).
MIN_WORDS = 1000

# The licenses a catalog entry may name: every SPDX identifier seen at COMMIT.
# A new one is a decision (is it a license at all?), not a silent row.
KNOWN_LICENSES = {
    "AGPL-3.0", "Apache-2.0", "BSD", "BSD-3-Clause", "CC-BY-3.0", "CC-BY-SA-3.0", "EUPL-1.1",
    "GPL-2.0", "GPL-3.0", "LGPL-2.1", "LGPL-3.0", "LPPL-1.3c", "MIT", "MPL-1.1", "MPL-2.0", "SISSL",
}

# Fewer rows than this means the scan went blind, not that upstream shrank.
MIN_ROWS = 80

TAG_RE = re.compile(r"^[A-Za-z]{2,3}(-[A-Za-z0-9]{2,8})*$")


class Blind(Exception):
    pass


def c_string(text):
    """A C string literal of the UTF-8 bytes of `text`. A byte above 0x7F is
    a hex escape in a literal of its own, so no following letter can be read
    as one more hex digit and no compiler's source encoding matters."""
    parts = []          # [is_escaped, text] runs, alternating
    for byte in text.encode("utf-8"):
        escaped = byte >= 0x80
        if escaped:
            piece = "\\x%02x" % byte
        else:
            piece = chr(byte)
            if piece in '"\\':
                piece = "\\" + piece
        if parts and parts[-1][0] == escaped:
            parts[-1][1] += piece
        else:
            parts.append([escaped, piece])
    if not parts:
        return '""'
    return " ".join('"%s"' % run for _, run in parts)


def c_unstring(literal):
    """The text of a literal c_string() wrote."""
    out = bytearray()
    for part in re.findall(r'"((?:[^"\\]|\\.)*)"', literal):
        i = 0
        while i < len(part):
            if part[i] == "\\" and part[i + 1] == "x":
                out.append(int(part[i + 2:i + 4], 16))
                i += 4
            elif part[i] == "\\":
                out.append(ord(part[i + 1]))
                i += 2
            else:
                out.append(ord(part[i]))
                i += 1
    return out.decode("utf-8")


# What an .aff says once, and what is a table: a line with its number of rows,
# and the rows. The number here is how many fields a row needs.
TABLES = {"REP": 3, "ICONV": 3, "OCONV": 3, "PHONE": 3, "MAP": 2, "BREAK": 2, "COMPOUNDRULE": 2,
          "CHECKCOMPOUNDPATTERN": 1, "AF ": 2, "AM ": 2}
ONCE = ("SET", "LANG", "KEY", "TRY", "IGNORE", "WORDCHARS", "SYLLABLENUM", "COMPOUNDSYLLABLE", "COMPOUNDFLAG",
        "COMPOUNDBEGIN", "COMPOUNDMIDDLE", "COMPOUNDEND", "COMPOUNDROOT", "COMPOUNDPERMITFLAG",
        "COMPOUNDFORBIDFLAG", "COMPOUNDWORDMAX", "COMPOUNDMIN", "NOSUGGEST", "NONGRAMSUGGEST", "FORBIDDENWORD",
        "LEMMA_PRESENT", "CIRCUMFIX", "ONLYINCOMPOUND", "NEEDAFFIX", "PSEUDOROOT", "KEEPCASE", "FORCEUCASE",
        "WARN", "SUBSTANDARD", "MAXNGRAMSUGS", "MAXDIFF", "MAXCPDSUGS")


def aff_mistake(text):
    """The first mistake of an .aff at which Hunspell stops reading it, in
    words; "" when it reads it whole. It is Hunspell's own reader over again
    (affixmgr.cxx and hashmgr.cxx), and was compared with it, version 1.7.6, on
    whole files and on thousands with one line changed: it lets nothing pass
    that Hunspell stops at. It stops at a little more, such as a second table
    that Hunspell never comes to."""
    lines = text.lstrip("\ufeff").replace("\t", " ").split("\n")
    fields = [re.findall("[^ \r]+", line) for line in lines]
    seen = set()
    at = 0
    while at < len(lines):
        head = fields[at]
        key = next((k for k in ("SFX", "PFX", *TABLES, *ONCE) if lines[at].startswith(k)), "")
        at += 1
        if not key:
            continue
        ending = key in ("SFX", "PFX")
        name = " ".join(head[:2]) if ending else key.strip()
        same = "NEEDAFFIX" if key == "PSEUDOROOT" else key
        if same in seen and not ending:
            return "line %d: a second %s" % (at, name)
        seen.add(same)
        if key in ONCE:
            if len(head) < 2:
                return "line %d: %s, and nothing after it" % (at, name)
            continue
        count = re.match("[0-9]+", (head + [""] * 4)[3 if ending else 1])
        rows = int(count.group()) if count else 0
        if rows == 0 and not (count and key == "BREAK"):
            return "line %d: %s with no number of rows, or a row more than it says" % (at, name)
        for row in range(at, at + rows):
            got = fields[row] if row < len(lines) else []
            if ending:
                whole = len(got) >= 4 and got[1] == head[1]
            else:
                whole = len(got) >= TABLES[key] and got[0].startswith(name)
            if not whole:
                return "line %d: not a whole row of %s, which says it has %d" % (row + 1, name, rows)
        at += rows
    return ""


def fault_of(aff, dic):
    """Why a stack should not be given this dictionary; "" for no reason."""
    words = sum(1 for line in dic.split(b"\n")[1:] if line.strip())      # the first line is their number
    return aff_mistake(aff.decode("utf-8", "replace")) or ("a .dic of %d words" % words if words < MIN_WORDS else "")


def read_at(source, commit, path):
    """One file of the repository as `commit` has it; None where it has none."""
    shown = subprocess.run(["git", "-C", source, "show", "%s:%s" % (commit, path)], capture_output=True)
    return shown.stdout if shown.returncode == 0 else None


def read_dictionary(source, commit, tag):
    """The row of one dictionary at one commit, and its fault."""
    folder = "dictionaries/%s/" % tag
    aff, dic = read_at(source, commit, folder + "index.aff"), read_at(source, commit, folder + "index.dic")
    package = read_at(source, commit, folder + "package.json")
    if aff is None or dic is None or package is None:
        raise Blind("%s has no index.aff, index.dic or package.json at %s" % (folder, commit))
    meta = json.loads(package.decode("utf-8"))
    name = re.match(r"^(.*?) spelling dictionary", meta.get("description", ""))
    if not name:
        raise Blind("%s: its description is not '<language> spelling dictionary'" % folder)
    license_file = read_at(source, commit, folder + "license") or b""
    row = {
        "tag": tag, "name": name.group(1), "license": meta.get("license", ""), "commit": commit,
        "aff_bytes": len(aff), "aff_sha256": hashlib.sha256(aff).hexdigest(),
        "dic_bytes": len(dic), "dic_sha256": hashlib.sha256(dic).hexdigest(),
        "license_bytes": len(license_file),
        "license_sha256": hashlib.sha256(license_file).hexdigest() if license_file else "",
    }
    return row, fault_of(aff, dic)


def read_source(source):
    """The rows of a clone of REPOSITORY that has COMMIT and those of OLDER."""
    for commit in [COMMIT] + sorted(set(OLDER.values())):
        has = subprocess.run(["git", "-C", source, "cat-file", "-e", commit + "^{commit}"], capture_output=True)
        if has.returncode:
            raise Blind("%s is not a clone of %s with the commit %s" % (source, REPOSITORY, commit))
    listed = subprocess.run(["git", "-C", source, "ls-tree", "--name-only", COMMIT, "dictionaries/"], check=True,
                            capture_output=True, text=True).stdout.split("\n")
    tags = sorted(path.split("/")[1] for path in listed if path)
    for tag in sorted(set(OLDER) | set(LEFT_OUT)):
        if tag not in tags:
            raise Blind("%s is in OLDER or LEFT_OUT, and is no dictionary of %s" % (tag, COMMIT))
    rows = []
    for tag in tags:
        row, fault = read_dictionary(source, COMMIT, tag)
        if tag in LEFT_OUT:
            if fault != LEFT_OUT[tag]:
                raise Blind("%s is left out for \"%s\", and at %s it has %s: does it still have to be, and is the page "
                            "still right about it?" % (tag, LEFT_OUT[tag], COMMIT, fault or "no fault"))
            continue
        if tag in OLDER:
            if not fault:
                raise Blind("%s has no fault at %s any more: take it out of OLDER" % (tag, COMMIT))
            row, fault = read_dictionary(source, OLDER[tag], tag)
        if fault:
            raise Blind("%s has a fault, %s: it needs another commit (OLDER) or no place in the catalog (LEFT_OUT)"
                        % (tag, fault))
        rows.append(row)
    return rows


COMMIT_NAME = "SPX_DICTIONARY_COMMIT"


def render_inc(rows, commit=None, repository=None):
    """The table's text. `commit` and `repository` are the tool's own unless
    given: main() reads a committed table back with the table's OWN, so a
    table at another commit than the tool is named as that (shape_problems)
    and not mistaken for a hand edit."""
    commit = COMMIT if commit is None else commit
    repository = REPOSITORY if repository is None else repository
    lines = [
        "/* GENERATED by tools/build-dictionary-catalog.py from github.com/%s at the" % repository,
        " * commit below. Do not edit: change the tool's COMMIT and run it over a clone.",
        " * One row a dictionary: its tag, its language, its license (SPDX, from its own",
        " * package.json), the commit its files are taken at, and the size and SHA-256 of",
        " * its .aff, its .dic and its license file (0 and \"\" where upstream carries no",
        " * license file). Sorted by tag. */",
        "#define SPX_DICTIONARY_REPOSITORY \"%s\"" % repository,
        "#define %s \"%s\"" % (COMMIT_NAME, commit),
        "static const struct spx_dictionary {",
        "    const char *tag, *name, *license, *commit;",
        "    uint32_t aff_bytes; const char *aff_sha256;",
        "    uint32_t dic_bytes; const char *dic_sha256;",
        "    uint32_t license_bytes; const char *license_sha256;",
        "} k_dictionaries[] = {",
    ]
    for r in rows:
        lines.append("    { %s, %s, %s, %s," % (c_string(r["tag"]), c_string(r["name"]), c_string(r["license"]),
                                                COMMIT_NAME if r["commit"] == commit else c_string(r["commit"])))
        lines.append("      %d, \"%s\"," % (r["aff_bytes"], r["aff_sha256"]))
        lines.append("      %d, \"%s\"," % (r["dic_bytes"], r["dic_sha256"]))
        lines.append("      %d, \"%s\" }," % (r["license_bytes"], r["license_sha256"]))
    lines.append("};")
    lines.append("")
    return "\n".join(lines)


ROW_RE = re.compile(
    r"\{ ((?:\"(?:[^\"\\]|\\.)*\" ?)+), ((?:\"(?:[^\"\\]|\\.)*\" ?)+), ((?:\"(?:[^\"\\]|\\.)*\" ?)+), "
    r"(" + COMMIT_NAME + r"|\"[0-9a-f]*\"),\s*(\d+), \"([0-9a-f]*)\",\s*(\d+), \"([0-9a-f]*)\",\s*(\d+), \"([0-9a-f]*)\" \},")


def parse_inc(text):
    commit = re.search(r'#define %s "([0-9a-f]+)"' % COMMIT_NAME, text)
    commit = commit.group(1) if commit else None
    repository = re.search(r'#define SPX_DICTIONARY_REPOSITORY "([^"]+)"', text)
    rows = []
    for m in ROW_RE.finditer(text):
        rows.append({
            "tag": c_unstring(m.group(1)), "name": c_unstring(m.group(2)), "license": c_unstring(m.group(3)),
            "commit": commit if m.group(4) == COMMIT_NAME else c_unstring(m.group(4)),
            "aff_bytes": int(m.group(5)), "aff_sha256": m.group(6),
            "dic_bytes": int(m.group(7)), "dic_sha256": m.group(8),
            "license_bytes": int(m.group(9)), "license_sha256": m.group(10),
        })
    return commit, (repository.group(1) if repository else None), rows


def size_text(n):
    if n >= 1024 * 1024:
        return "%.1f MB" % (n / (1024.0 * 1024.0))
    return "%d KB" % max(1, round(n / 1024.0))


def render_page(rows):
    total = sum(r["aff_bytes"] + r["dic_bytes"] for r in rows)
    lines = [
        "# The dictionaries spellxt can download",
        "",
        "Generated by `tools/build-dictionary-catalog.py` from `src/spell_catalog.inc`; do not edit it by hand.",
        "",
        "spellxt carries no dictionary. These %d are the ones it knows by tag: `spellDictionaryList()` lists" % len(rows),
        "them, `spellDictionaryURL(tTag, \"aff\")` and `spellDictionaryURL(tTag, \"dic\")` give the two files of",
        "one, and `spellDictionaryVerify` says whether what was downloaded is that file. They come from",
        "[github.com/%s](https://github.com/%s), a collection of Hunspell" % (REPOSITORY, REPOSITORY),
        "dictionaries all written in UTF-8, at the fixed commit",
        "`%s`, so a file never changes under a stack." % COMMIT,
        "All of them together are %s." % size_text(total),
        "",
        "**Each dictionary has a license of its own**, given by the people who wrote it, and it is not",
        "spellxt's (MIT) or Hunspell's. The column below is the license each one names for itself;",
        "`spellDictionaryLicense(tTag)` gives the same text to a script, and",
        "`spellDictionaryURL(tTag, \"license\")` the address of its license file. A stack that only",
        "downloads a dictionary onto the computer it runs on passes nothing on. A standalone that carries",
        "a dictionary inside itself gives it to other people, so it follows that dictionary's license:",
        "ship the license file with it, and read what the license asks. Several are GPL, LGPL or AGPL.",
        "",
        "Any other Hunspell dictionary works too: `spellOpen` takes the paths of an `.aff` and a `.dic`",
        "file from anywhere (LibreOffice's, Firefox's, the ones a Linux system keeps in",
        "`/usr/share/hunspell`), in UTF-8 or in one of the 8-bit encodings Hunspell reads.",
        "",
        "Three dictionaries of the collection are not taken as they are at that commit. Hunspell reads an",
        "`.aff` as far as its first mistake, and then refuses most words that have an ending (\"member\" is",
        "right and \"members\" is not): two have such a mistake.",
        "",
        "- **`en-ZA`** is taken from an older commit of the collection, `%s`," % OLDER["en-ZA"],
        "  which has the same words but for \"Czechia\", and its rules whole.",
        "- **Armenian (`hy`) is not here**: every version of it has the mistake. It is one number, so you can",
        "  mend it yourself. Take `index.aff` and `index.dic` from the collection's `dictionaries/hy`, change",
        "  171 to 172 on line 735 of the `.aff` (`SFX VD Y 171`: 172 lines follow it), and give the two files",
        "  to `spellOpen`. Western Armenian (`hyw`) is here.",
        "- **Kinyarwanda (`rw`) is not here** either: it is a beginning, the forms of 62 verbs, so a check",
        "  marks nearly every word of an ordinary text.",
        "",
        "| Tag | Language | License | .aff | .dic |",
        "|---|---|---|---|---|",
    ]
    for r in rows:
        note = "" if r["license_bytes"] else " (no license file upstream)"
        lines.append("| `%s` | %s | %s%s | %s | %s |" % (r["tag"], r["name"], r["license"], note,
                                                      size_text(r["aff_bytes"]), size_text(r["dic_bytes"])))
    lines += [
        "",
        "`en` is American English. A plain tag (`es`, `pt`, `de`) is the dictionary its authors publish",
        "without a region; `pt` is Brazilian Portuguese and `pt-PT` European.",
        "",
    ]
    return "\n".join(lines)


def shape_problems(commit, repository, rows):
    problems = []
    if commit != COMMIT:
        problems.append("the table names commit %s, the tool %s" % (commit, COMMIT))
    if repository != REPOSITORY:
        problems.append("the table names repository %s, the tool %s" % (repository, REPOSITORY))
    tags = [r["tag"] for r in rows]
    for tag in sorted(set(OLDER) - set(tags)):
        problems.append("%s is taken from an older commit, and the table does not have it" % tag)
    for tag in sorted(set(LEFT_OUT) & set(tags)):
        problems.append("%s is left out (%s), and the table has it" % (tag, LEFT_OUT[tag]))
    if tags != sorted(tags) or len(set(tags)) != len(tags):
        problems.append("the tags are not sorted and unique")
    for r in rows:
        tag = r["tag"]
        if not TAG_RE.match(tag):
            problems.append("%s: not a language tag" % tag)
        if not r["name"]:
            problems.append("%s: no language name" % tag)
        if r["commit"] != OLDER.get(tag, commit):
            problems.append("%s: the table has it at commit %s, and the tool at %s"
                            % (tag, r["commit"], OLDER.get(tag, COMMIT)))
        ids = set(re.findall(r"[A-Za-z0-9.+-]+", r["license"])) - {"AND", "OR"}
        if not ids:
            problems.append("%s: no license" % tag)
        for unknown in sorted(ids - KNOWN_LICENSES):
            problems.append("%s: license %s is not in KNOWN_LICENSES" % (tag, unknown))
        for part in ("aff", "dic"):
            if r[part + "_bytes"] <= 0 or not re.fullmatch(r"[0-9a-f]{64}", r[part + "_sha256"]):
                problems.append("%s: its %s has no size or no SHA-256" % (tag, part))
        if bool(r["license_bytes"]) != bool(r["license_sha256"]) or (
                r["license_sha256"] and not re.fullmatch(r"[0-9a-f]{64}", r["license_sha256"])):
            problems.append("%s: its license file's size and SHA-256 disagree" % tag)
    return problems


def count_problems(count):
    """What the hand-written pages say of the table's number of rows."""
    problems = []
    for page, words in COUNTED:
        with open(os.path.join(ROOT, *page.split("/")), encoding="utf-8") as f:
            said = re.findall(words, " ".join(f.read().split()))
        if not said:
            problems.append("%s does not say how many dictionaries there are, in the words COUNTED looks for" % page)
        elif said != [str(count)]:
            problems.append("%s says there are %s dictionaries, and the table has %d"
                            % (page, " and ".join(said), count))
    return problems


def main():
    args = sys.argv[1:]
    check = "--check" in args
    source = args[args.index("--source") + 1] if "--source" in args and args.index("--source") + 1 < len(args) else None
    try:
        if source and not check:
            rows = read_source(source)
            if len(rows) < MIN_ROWS:
                raise Blind("only %d dictionaries found in %s" % (len(rows), source))
            with open(INC, "w", encoding="ascii", newline="\n") as f:
                f.write(render_inc(rows))
            print("build-dictionary-catalog: wrote src/spell_catalog.inc (%d dictionaries)" % len(rows))
        with open(INC, encoding="ascii") as f:
            committed = f.read()
        commit, repository, rows = parse_inc(committed)
        if len(rows) < MIN_ROWS:
            raise Blind("only %d rows read from src/spell_catalog.inc" % len(rows))
        if committed != render_inc(rows, commit or "", repository or ""):
            raise Blind("src/spell_catalog.inc does not read back as itself: was it edited by hand?")
        page = render_page(rows)
        if not check:
            if commit != COMMIT or repository != REPOSITORY:
                # The page names the tool's commit: never write it over a
                # table that is at another.
                raise Blind("src/spell_catalog.inc is %s at %s, and this tool is at %s at %s: run it with "
                            "--source over a clone that has the tool's COMMIT" % (repository, commit, REPOSITORY, COMMIT))
            with open(PAGE, "w", encoding="utf-8", newline="\n") as f:
                f.write(page)
            print("build-dictionary-catalog: wrote docs/dictionaries.md (%d dictionaries)" % len(rows))
            return 0
        problems = shape_problems(commit, repository, rows)
        try:
            with open(PAGE, encoding="utf-8") as f:
                if f.read() != page:
                    problems.append("docs/dictionaries.md is not what the table gives: run this tool")
        except OSError:
            problems.append("docs/dictionaries.md is missing: run this tool")
        problems += count_problems(len(rows))
        if source:
            if read_source(source) != rows:
                problems.append("src/spell_catalog.inc is not what %s gives: run this tool with --source" % source)
    except (Blind, OSError, ValueError) as e:
        print("build-dictionary-catalog: CANNOT CHECK - %s" % e)
        return 2
    if problems:
        print("build-dictionary-catalog: %d PROBLEM(S)" % len(problems))
        for p in problems:
            print("  " + p)
        return 1
    print("build-dictionary-catalog: OK (%d dictionaries at %s; the page is the table%s)"
          % (len(rows), COMMIT[:12], "; the table is the clone's" if source else ""))
    return 0


if __name__ == "__main__":
    sys.exit(main())
