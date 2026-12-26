#!/usr/bin/env python3
"""build-unicode-tables.py - write src/spell_unicode.inc, the table the shim
finds words with.

The shim cuts a text into words itself (the engine's own word chunk keeps
punctuation, and ICU is not something this library carries), so it has to
know which characters are letters. That is Unicode's General_Category, read
here from Python's `unicodedata` and written as sorted ranges, one class a
range:

    1  an uppercase letter (Lu)
    2  a lowercase letter (Ll)
    3  any other letter (Lt, Lm, Lo)
    4  a mark (Mn, Mc, Me): an accent or a vowel sign on the letter before it
    5  a decimal digit (Nd), and what stands for one inside a word: the
       subscript digits of a formula, which a dictionary lists as they are
       written (French "CO" and a subscript two), and the two ordinal signs of
       Spanish, Italian and Portuguese ("n" and a raised o), which are letters
       to Unicode and are in hardly any dictionary
    6  a letter or mark of a script written WITHOUT spaces between words
       (Chinese, Japanese, Thai, Lao, Khmer, Burmese, Tibetan and their kin):
       Hunspell cannot find where a word ends there, so the shim never checks
       such a run; it separates words instead
    0  everything else (not written: a code point in no range), and the
       letter that is an apostrophe (U+02BC)

and two more, for the letters that can be written in more than one way: `é` is
one character or an `e` and a combining acute, and the same text either way.
A dictionary lists a word in one of them, and a keyboard, a Mac's file name
or a PDF may well give the other, so the shim tries the others before it calls
a word wrong. The first of the two is every canonical decomposition of Unicode
(NFD), each with what puts it together again:

    1  Unicode's own composition does (NFC): `é`
    2  NFC leaves it apart, or replaces it, and yet dictionaries have it: the
       letters Unicode keeps out of NFC, which Bengali, Assamese and Punjabi
       dictionaries list as one character, and the second copy it has of some
       letters, which is what an old Greek dictionary's accents are
    0  nothing does

the second is the marks' combining classes, the order NFC puts two marks of
one letter in. Hangul's syllables are not in the first (their dictionary takes
them apart itself), nor are the characters of class 6, which are in no word.

    python3 tools/build-unicode-tables.py                    # rewrite the table
    python3 tools/build-unicode-tables.py --check            # the gate
    python3 tools/build-unicode-tables.py --check --exact    # the native lane's

The table follows the Unicode version of the Python that wrote it, which is
recorded in its first line. --check compares byte for byte when this Python
carries that version; under any other it says so (a NOTE, not an OK over
nothing) and still holds the table to its shape and to anchors no version
moves (`a` is a lowercase letter, U+0301 a mark, U+4E2D unspaced). Anchors
cannot see a range nobody thought to name, so one place must compare the
bytes: with --exact a Python of another Unicode version is "cannot check",
and the native lane runs that under the Python whose Unicode is the table's.

Exit status: 0 held, 1 a difference, 2 the gate could not read its inputs
(or, with --exact, could not compare byte for byte).
"""
import os
import re
import sys
import unicodedata

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
OUT = os.path.join(ROOT, "src", "spell_unicode.inc")

# Scripts written without spaces between words. A letter or a mark inside
# one of these ranges is class 6 whatever its category. Blocks, by their
# Unicode names; the ranges are the blocks' own.
NO_SPACE = [
    (0x0E00, 0x0E7F),    # Thai
    (0x0E80, 0x0EFF),    # Lao
    (0x0F00, 0x0FFF),    # Tibetan
    (0x1000, 0x109F),    # Myanmar
    (0x1780, 0x17FF),    # Khmer
    (0x1950, 0x197F),    # Tai Le
    (0x1980, 0x19DF),    # New Tai Lue
    (0x19E0, 0x19FF),    # Khmer Symbols
    (0x1A20, 0x1AAF),    # Tai Tham
    (0x1B00, 0x1B7F),    # Balinese
    (0x2E80, 0x2FDF),    # CJK Radicals Supplement, Kangxi Radicals
    (0x3005, 0x3007),    # ideographic iteration mark, closing mark, zero
    (0x3021, 0x3029),    # Hangzhou numerals
    (0x3031, 0x3035),    # kana repeat marks
    (0x3038, 0x303C),    # Hangzhou numerals, masu mark
    (0x3040, 0x309F),    # Hiragana
    (0x30A0, 0x30FF),    # Katakana
    (0x3100, 0x312F),    # Bopomofo
    (0x31A0, 0x31BF),    # Bopomofo Extended
    (0x31F0, 0x31FF),    # Katakana Phonetic Extensions
    (0x3400, 0x4DBF),    # CJK Unified Ideographs Extension A
    (0x4E00, 0x9FFF),    # CJK Unified Ideographs
    (0xA000, 0xA4CF),    # Yi Syllables, Yi Radicals
    (0xA980, 0xA9DF),    # Javanese
    (0xA9E0, 0xA9FF),    # Myanmar Extended-B
    (0xAA60, 0xAA7F),    # Myanmar Extended-A
    (0xAA80, 0xAADF),    # Tai Viet
    (0xF900, 0xFAFF),    # CJK Compatibility Ideographs
    (0xFF66, 0xFF9F),    # halfwidth Katakana
    (0x16FE0, 0x16FFF),  # Ideographic Symbols and Punctuation
    (0x17000, 0x18D7F),  # Tangut, its components and supplement, Khitan
    (0x1AFF0, 0x1B16F),  # Kana Extended-B, Supplement, Extended-A, Small Kana
    (0x20000, 0x323AF),  # CJK Unified Ideographs Extensions B to H
]

CATEGORY_CLASS = {"Lu": 1, "Ll": 2, "Lt": 3, "Lm": 3, "Lo": 3, "Mn": 4, "Mc": 4, "Me": 4, "Nd": 5}

# Digits to a word though not to Unicode. The superscript digits are left
# out: one after a word is a footnote's number far more often than a part of
# it, and the word before it must still be checked.
ALSO_DIGITS = {0x00AA, 0x00BA} | set(range(0x2080, 0x208A))

# A letter to Unicode and an apostrophe to everyone who types it: U+02BC, which
# Breton and Ukrainian texts have where others have U+2019. The shim keeps an
# apostrophe that stands inside a word and leaves one at its end outside.
NOT_LETTERS = {0x02BC}

# What no Unicode version moves: (code point, class).
ANCHORS = [
    (0x41, 1), (0x61, 2), (0x30, 5), (0x20, 0), (0x2E, 0), (0x27, 0), (0x2D, 0),
    (0xE9, 2), (0xC9, 1), (0xDF, 2), (0x0301, 4), (0x0416, 1), (0x0436, 2),
    (0x05D0, 3), (0x0627, 3), (0x064E, 4), (0x0915, 3), (0x093F, 4), (0x0E01, 6),
    (0x0E31, 6), (0x3042, 6), (0x4E2D, 6), (0xAC00, 3), (0x2019, 0), (0x200D, 0),
    (0x1F600, 0), (0x20000, 6), (0xFE0F, 4), (0x0660, 5), (0xB7, 0),
    (0x2082, 5), (0xBA, 5), (0xAA, 5), (0xB2, 0), (0x2074, 0), (0x208A, 0), (0xB0, 0),
    (0x02BC, 0), (0x02BB, 3),
]


def class_of(cp):
    if cp in ALSO_DIGITS:
        return 5
    if cp in NOT_LETTERS:
        return 0
    cls = CATEGORY_CLASS.get(unicodedata.category(chr(cp)), 0)
    if cls in (1, 2, 3, 4):
        for lo, hi in NO_SPACE:
            if lo <= cp <= hi:
                return 6
    return cls


def ranges():
    out = []
    start, current = None, 0
    for cp in range(0x110000):
        if 0xD800 <= cp <= 0xDFFF:
            cls = 0
        else:
            cls = class_of(cp)
        if cls != current:
            if current:
                out.append((start, cp - 1, current))
            start, current = cp, cls
    if current:
        out.append((start, 0x10FFFF, current))
    return out


# The second copies that are not to be put back: U+1FBE is the iota under a Greek
# capital, and every iota would become one.
NOT_COPIES = {0x1FBE}


def canonical():
    """(character, first, second or 0, made) for every canonical decomposition."""
    out = []
    for cp in range(0x110000):
        if 0xD800 <= cp <= 0xDFFF or 0xAC00 <= cp <= 0xD7A3 or class_of(cp) == 6:
            continue
        d = unicodedata.decomposition(chr(cp))
        if not d or d.startswith("<"):
            continue
        parts = [int(part, 16) for part in d.split()]
        first, second = parts[0], parts[1] if len(parts) == 2 else 0
        letter = class_of(cp) in (1, 2, 3)
        if second and unicodedata.normalize("NFC", chr(first) + chr(second)) == chr(cp):
            made = 1
        elif second:
            made = 2 if letter else 0
        else:
            # The copy of an ASCII letter (the Kelvin sign) is left out: a word of
            # plain letters is asked as it is, and in no other way.
            cased = unicodedata.category(chr(cp)) in ("Lu", "Ll")
            made = 2 if cased and first > 0x7F and cp not in NOT_COPIES else 0
        out.append((cp, first, second, made))
    return out


def mark_orders():
    """(first, last, combining class) for the marks that have one."""
    out = []
    start, current = None, 0
    for cp in range(0x110001):
        order = 0
        if cp < 0x110000 and not 0xD800 <= cp <= 0xDFFF and class_of(cp) != 6:
            order = unicodedata.combining(chr(cp))
        if order != current:
            if current:
                out.append((start, cp - 1, current))
            start, current = cp, order
    return out


def render():
    rows = ranges()
    lines = [
        "/* GENERATED by tools/build-unicode-tables.py from Unicode %s (Python's unicodedata)." % unicodedata.unidata_version,
        " * Do not edit: change the tool and run it. Classes: 1 uppercase letter, 2 lowercase",
        " * letter, 3 other letter, 4 mark, 5 digit (the subscript digits and the ordinal signs",
        " * among them), 6 a letter or mark of a script written without spaces between words.",
        " * A code point in no range is class 0, and so is U+02BC, an apostrophe. */",
        "#define SPX_UNICODE_VERSION \"%s\"" % unicodedata.unidata_version,
        "static const struct spx_class_range { uint32_t lo, hi; uint8_t cls; } k_class_ranges[] = {",
    ]
    for lo, hi, cls in rows:
        lines.append("    { 0x%04X, 0x%04X, %d }," % (lo, hi, cls))
    lines += [
        "};",
        "/* Every canonical decomposition: a character, the one or two it is made of (0: one),",
        " * and who puts them together again: 1 Unicode's NFC, 2 not NFC, but dictionaries have",
        " * the character, 0 nobody. Not Hangul, and no character of class 6. Sorted. */",
        "static const struct spx_canonical { uint32_t cp, first, second; uint8_t made; } k_canonical[] = {",
    ]
    for row in canonical():
        lines.append("    { 0x%04X, 0x%04X, 0x%04X, %d }," % row)
    lines += [
        "};",
        "/* The marks' combining classes: two marks of one letter are put in this order. Sorted. */",
        "static const struct spx_mark_order { uint32_t lo, hi; uint8_t order; } k_mark_orders[] = {",
    ]
    for row in mark_orders():
        lines.append("    { 0x%04X, 0x%04X, %d }," % row)
    lines.append("};")
    lines.append("")
    return "\n".join(lines)


def table(text, name):
    """The rows of one of the committed tables, each a tuple of numbers."""
    body = re.search(re.escape(name) + r"\[\] = \{\n(.*?)\n\};", text, re.S)
    if not body:
        return []
    return [tuple(int(field, 0) for field in row.split(","))
            for row in re.findall(r"^    \{ ([0-9A-Fx, ]+) \},$", body.group(1), re.M)]


def parse(text):
    """The committed file: its recorded version and its three tables."""
    version = re.search(r'#define SPX_UNICODE_VERSION "([0-9.]+)"', text)
    return (version.group(1) if version else None), table(text, "k_class_ranges"), table(text, "k_canonical"), \
        table(text, "k_mark_orders")


# Decompositions no Unicode version moves: (character, first, second, made).
CANONICAL_ANCHORS = [
    (0xE9, 0x65, 0x0301, 1), (0xC5, 0x41, 0x030A, 1), (0x1ED9, 0x1ECD, 0x0302, 1), (0x0439, 0x0438, 0x0306, 1),
    (0x03AC, 0x03B1, 0x0301, 1), (0x1F71, 0x03AC, 0, 2), (0x2126, 0x03A9, 0, 2), (0x212A, 0x4B, 0, 0),
    (0x1FBE, 0x03B9, 0, 0), (0x09DC, 0x09A1, 0x09BC, 2), (0x0344, 0x0308, 0x0301, 0),
]
# And combining classes: (mark, order).
ORDER_ANCHORS = [(0x0301, 230), (0x0323, 220), (0x0327, 202), (0x09BC, 7), (0x094D, 9), (0x064E, 30), (0x0651, 33)]


def shape_problems(rows, canon, orders):
    """What the shim relies on, whatever the Unicode version."""
    problems = []

    def lookup(ranges_of, cp):
        for lo, hi, value in ranges_of:
            if lo <= cp <= hi:
                return value
        return 0

    if len(canon) < 900:
        problems.append("only %d decompositions: the table is not whole" % len(canon))
    if [r[0] for r in canon] != sorted(set(r[0] for r in canon)):
        problems.append("the decompositions are not sorted and unique")
    if len(set(r[1:3] for r in canon)) != len(canon):
        problems.append("two characters are made of the same parts")
    of = {r[0]: r for r in canon}
    for cp, first, second, made in canon:
        # The shim takes a character apart by calling itself on its first half.
        depth, at = 0, cp
        while at in of and depth < 9:
            depth, at = depth + 1, of[at][1]
        if depth > 4 or second in of:
            problems.append("U+%04X does not come apart in a few steps" % cp)
        # And counts what a dictionary has by looking for marks only.
        if second and lookup(rows, second) != 4:
            problems.append("U+%04X is made with U+%04X, which is not a mark" % (cp, second))
        if made not in (0, 1, 2) or (made == 1 and not second):
            problems.append("U+%04X is put together by %d" % (cp, made))
    for anchor in CANONICAL_ANCHORS:
        if anchor not in canon:
            problems.append("U+%04X -> U+%04X U+%04X, %d is not in the table" % anchor)
    if len(orders) < 300:
        problems.append("only %d ranges of mark orders: the table is not whole" % len(orders))
    last = -1
    for lo, hi, order in orders:
        if lo > hi or lo <= last or not 0 < order < 255:
            problems.append("the mark orders are out of order or overlapping at U+%04X" % lo)
            break
        last = hi
    for cp, want in ORDER_ANCHORS:
        if lookup(orders, cp) != want:
            problems.append("U+%04X has the order %d in the table, and must have %d" % (cp, lookup(orders, cp), want))
    if len(rows) < 500:
        problems.append("only %d ranges: the table is not whole" % len(rows))
    last = -1
    for lo, hi, cls in rows:
        if lo > hi or lo <= last:
            problems.append("ranges out of order or overlapping at U+%04X" % lo)
            break
        if cls not in (1, 2, 3, 4, 5, 6):
            problems.append("class %d at U+%04X" % (cls, lo))
            break
        last = hi
    for cp, want in ANCHORS:
        got = lookup(rows, cp)
        if got != want:
            problems.append("U+%04X is class %d in the table, and must be %d" % (cp, got, want))
    return problems


def main():
    check = "--check" in sys.argv[1:]
    if not check:
        with open(OUT, "w", encoding="ascii", newline="\n") as f:
            f.write(render())
        print("build-unicode-tables: wrote src/spell_unicode.inc (Unicode %s)" % unicodedata.unidata_version)
        return 0
    try:
        with open(OUT, encoding="ascii") as f:
            committed = f.read()
    except OSError as e:
        print("build-unicode-tables: CANNOT CHECK - %s" % e)
        return 2
    version, rows, canon, orders = parse(committed)
    if not version or not rows:
        print("build-unicode-tables: CANNOT CHECK - src/spell_unicode.inc has no version or no rows")
        return 2
    problems = shape_problems(rows, canon, orders)
    same = version == unicodedata.unidata_version
    if not same and "--exact" in sys.argv[1:]:
        print("build-unicode-tables: CANNOT CHECK - --exact needs a Python whose unicodedata is Unicode %s, "
              "and this one carries %s" % (version, unicodedata.unidata_version))
        return 2
    if same and committed != render():
        problems.append("src/spell_unicode.inc is not what this tool writes: run it without --check")
    if problems:
        print("build-unicode-tables: %d PROBLEM(S)" % len(problems))
        for p in problems:
            print("  " + p)
        return 1
    if same:
        print("build-unicode-tables: OK (%d ranges, %d decompositions and %d mark orders, Unicode %s, byte for byte)"
              % (len(rows), len(canon), len(orders), version))
    else:
        print("build-unicode-tables: NOTE - the table is Unicode %s and this Python carries %s, so it was not "
              "compared byte for byte; its shape and %d anchors hold (%d ranges, %d decompositions, %d mark orders)"
              % (version, unicodedata.unidata_version, len(ANCHORS) + len(CANONICAL_ANCHORS) + len(ORDER_ANCHORS),
                 len(rows), len(canon), len(orders)))
    return 0


if __name__ == "__main__":
    sys.exit(main())
