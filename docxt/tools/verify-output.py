#!/usr/bin/env python3
"""verify-output.py - read what tests/engine-selftest.livecodescript wrote.

The engine self-test checks what docxt SAYS about each document it filled
(docxText, docxFields). This reads the FILES, with Python's zipfile and XML
parser, which share no code with the library, and holds each one to what
Word needs to open it:

  - the zip is whole (every CRC checks) and every XML part parses;
  - no tag, no blanked tag (char 1) and no mail merge setting is left where
    a fill should have taken it;
  - every table has a row and every cell a paragraph;
  - every picture's wp:docPr id and every bookmark id is used once;
  - a filled .dotx says it is a document;
  - the words of each body, read here by its own rules, are the expected
    ones, and parts a fill does not touch are byte for byte the template's.

  python3 tools/verify-output.py <the folder DOCXT_OUT named>

Exit 0 and a last line "verify-output: OK ..." only if every check held.
"""
import os
import re
import sys
import zipfile
from xml.etree import ElementTree as ET

HERE = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
FIX = os.path.join(HERE, "tests", "fixtures")
W = "{http://schemas.openxmlformats.org/wordprocessingml/2006/main}"
WP = "{http://schemas.openxmlformats.org/drawingml/2006/wordprocessingDrawing}"
CT = "{http://schemas.openxmlformats.org/package/2006/content-types}"
DOC_MAIN = "application/vnd.openxmlformats-officedocument.wordprocessingml.document.main+xml"

# What each body says, a paragraph a line (a table cell's paragraphs are
# lines too, in document order; a w:br is a new line, a w:tab a tab).
EXPECT = {
    "invoice-filled.docx": [
        "Invoice INV-1042", "Date: 2026-11-30", "Bill to:", "Acme & Sons <Ltd>",
        "1 High Street\nSpringfield",
        "Description", "Qty", "Price",
        "Widgets", "4", "10.00", "Gaskets", "10", "6.00", "Grommets", "20", "1.00",
        "Total", "", "120.00",
        "Paid on 2026-12-01 with thanks.", "", "Notes: Thank you\tfor your order",
        "Tags: red; green; end", "Unknown: []", "Kept: a & b < c, {single braces}"],
    "invoice-unpaid.docx": [
        "Invoice INV-1042", "Date: 2026-11-30", "Bill to:", "Acme & Sons <Ltd>",
        "1 High Street\nSpringfield", "Description", "Qty", "Price", "Total", "", "120.00",
        "Please pay within 30 days.", "Notes: Thank you\tfor your order",
        "Tags: red; green; end", "Unknown: [Nobody]", "Kept: a & b < c, {single braces}"],
    "mergefields-filled.docx": [
        "Dr Ada Lovelace", "Dear Ada,", None, "Your order A-7 has shipped."],
    "letter-filled.docx": [
        "Dear Grace,", " ", "Signed for G. Hopper", "- one", "- two",
        "Name", "Role", "Ann", "Chair", "Bob", "Clerk", "Before the empty table.",
        "", "kept", "Best wishes \u263a", "Yours,"],
    "splitbraces-filled.docx": ["Dear Ada,", "From Leeds."],
}
HEADERS = {"invoice-filled.docx": {"word/header1.xml": ["Morrow Supplies"],
                                   "word/footer1.xml": ["Invoice INV-1042"]}}
TEMPLATE_OF = {"invoice-filled.docx": "invoice.docx", "invoice-unpaid.docx": "invoice.docx",
               "invoice-unchanged.docx": "invoice.docx",
               "mergefields-filled.docx": "mergefields.docx",
               "letter-filled.docx": "letter.dotx", "letters-merged.docx": "letter.dotx",
               "letters-100.docx": "letter.dotx",
               "splitbraces-filled.docx": "splitbraces.docx"}
# The parts a fill writes; every other entry must come out as it went in.
FILLED_PARTS = {"word/document.xml", "word/header1.xml", "word/footer1.xml",
                "word/settings.xml", "[Content_Types].xml"}

problems = []


def fail(name, what):
    problems.append("%s: %s" % (name, what))


def paragraphs(root):
    """Each w:p's text by this file's rules, in document order."""
    return [run_text(p) for p in root.iter(W + "p")]


def run_text(p):
    text = []
    for r in p.findall(".//" + W + "r"):
        for el in r:
            if el.tag == W + "t":
                text.append(el.text or "")
            elif el.tag == W + "tab":
                text.append("\t")
            elif el.tag == W + "br" and el.get(W + "type") != "page":
                text.append("\n")
    return "".join(text)


def check_file(name, path):
    try:
        z = zipfile.ZipFile(path)
    except zipfile.BadZipFile as e:
        fail(name, "not a zip: %s" % e)
        return
    bad = z.testzip()
    if bad:
        fail(name, "CRC of %s does not match its bytes" % bad)
    names = z.namelist()
    if len(names) != len(set(names)):
        fail(name, "an entry is named twice")
    parts = {}
    for n in names:
        try:
            data = z.read(n)
        except zipfile.BadZipFile as e:
            fail(name, "%s cannot be read: %s" % (n, e))
            continue
        if n.endswith(".xml") or n.endswith(".rels"):
            if b"\x01" in data:
                fail(name, "%s holds a blanked tag (char 1)" % n)
            try:
                parts[n] = ET.fromstring(data)
            except ET.ParseError as e:
                fail(name, "%s is not well-formed XML: %s" % (n, e))
    filled = name != "invoice-unchanged.docx"
    if "word/document.xml" not in parts:
        fail(name, "no word/document.xml")
        return
    doc = parts["word/document.xml"]
    for n in ("word/document.xml", "word/header1.xml", "word/footer1.xml"):
        if n in parts and filled and "{{" in "".join(parts[n].itertext()):
            fail(name, "%s still holds a tag" % n)
    for tbl in doc.iter(W + "tbl"):
        if not tbl.findall(W + "tr"):
            fail(name, "a table with no row")
    for tc in doc.iter(W + "tc"):
        if not [c for c in tc if c.tag in (W + "p", W + "tbl")]:
            fail(name, "a table cell with no paragraph")
    ids = [d.get("id") for d in doc.iter(WP + "docPr")]
    if len(ids) != len(set(ids)):
        fail(name, "a picture id is used twice: %s" % ids)
    marks = [b.get(W + "id") for b in doc.iter(W + "bookmarkStart")]
    if len(marks) != len(set(marks)):
        fail(name, "a bookmark id is used twice: %s" % marks)
    if filled:
        types = parts["[Content_Types].xml"]
        main = [o.get("ContentType") for o in types.iter(CT + "Override")
                if o.get("PartName") == "/word/document.xml"]
        if main != [DOC_MAIN]:
            fail(name, "the main part's content type is %s, not a document's" % main)
    if "word/settings.xml" in parts and filled:
        if parts["word/settings.xml"].find(W + "mailMerge") is not None:
            fail(name, "settings.xml still has w:mailMerge (Word would ask for the data source)")
    want = EXPECT.get(name)
    if want is not None:
        have = paragraphs(doc)
        if len(have) != len(want) or any(w is not None and h != w for h, w in zip(have, want)):
            fail(name, "body paragraphs %r, expected %r" % (have, want))
    for part, want in HEADERS.get(name, {}).items():
        have = paragraphs(parts[part])
        if have != want:
            fail(name, "%s paragraphs %r, expected %r" % (part, have, want))
    # What a fill does not write comes out as it went in.
    tmpl = zipfile.ZipFile(os.path.join(FIX, TEMPLATE_OF[name]))
    if tmpl.namelist() != names:
        fail(name, "the entries are not the template's, in its order")
    for n in tmpl.namelist():
        if n in names and (not filled or n not in FILLED_PARTS):
            try:
                same = tmpl.read(n) == z.read(n)
            except zipfile.BadZipFile:
                continue  # reported above
            if not same:
                fail(name, "%s differs from the template's" % n)


def check_merge(path):
    name = "letters-merged.docx"
    z = zipfile.ZipFile(path)
    doc = ET.fromstring(z.read("word/document.xml"))
    texts = paragraphs(doc)
    greetings = [t for t in texts if t.startswith("Dear ")]
    if greetings != ["Dear Grace,", "Dear Hedy,", "Dear Rosalind,"]:
        fail(name, "the letters are %r" % greetings)
    pages = [b for b in doc.iter(W + "br") if b.get(W + "type") == "page"]
    if len(pages) != 2:
        fail(name, "%d page breaks between three letters, not 2" % len(pages))
    if len(list(doc.iter(WP + "docPr"))) != 3:
        fail(name, "the picture is not in each of the three letters")
    if len(list(doc.iter(W + "bookmarkStart"))) != 1:
        fail(name, "the bookmark is not kept once, in the first letter")
    body = doc.find(W + "body")
    if body[-1].tag != W + "sectPr" or len(body.findall(W + "sectPr")) != 1:
        fail(name, "the body does not end with its one w:sectPr")


def main():
    if len(sys.argv) != 2:
        print(__doc__)
        return 2
    out = sys.argv[1]
    expected = sorted(set(TEMPLATE_OF))
    have = sorted(f for f in os.listdir(out) if f.endswith(".docx"))
    if have != expected:
        fail(out, "the files are %s, expected %s" % (have, expected))
    for name in expected:
        path = os.path.join(out, name)
        if os.path.exists(path):
            check_file(name, path)
    if os.path.exists(os.path.join(out, "letters-merged.docx")):
        check_merge(os.path.join(out, "letters-merged.docx"))
    # The IF field of mergefields.docx keeps its MERGEFIELD; the rest go.
    path = os.path.join(out, "mergefields-filled.docx")
    if os.path.exists(path):
        xml = zipfile.ZipFile(path).read("word/document.xml").decode("utf-8")
        if len(re.findall("MERGEFIELD", xml)) != 1:
            fail("mergefields-filled.docx", "%d MERGEFIELDs left, not the 1 inside the IF field"
                 % len(re.findall("MERGEFIELD", xml)))
        if "fldSimple" in xml:
            fail("mergefields-filled.docx", "a w:fldSimple MERGEFIELD was left")
    for p in problems:
        print("FAIL " + p)
    if problems:
        print("verify-output: FAILED (%d problem(s))" % len(problems))
        return 1
    print("verify-output: OK (%d documents: whole, well-formed, nothing left unfilled, "
          "and the words of each where they belong)" % len(expected))
    return 0


if __name__ == "__main__":
    sys.exit(main())
