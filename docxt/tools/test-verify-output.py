#!/usr/bin/env python3
"""test-verify-output.py - prove tools/verify-output.py FIRES.

A checker that cannot fail prints OK over anything (the suite root's
"fixture before gate"). This takes the documents the engine self-test
wrote, breaks one of them one way in a copy, and requires verify-output.py
to refuse the copy with a problem that names the break. The unbroken folder
must pass first, so a checker that refuses everything fails here too.

  python3 tools/test-verify-output.py <the folder DOCXT_OUT named>

It needs the engine's documents, so the native lane runs it after the
engine self-test; it never writes into the folder it is given.
"""
import importlib.util
import io
import os
import shutil
import sys
import tempfile
import zipfile

HERE = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
spec = importlib.util.spec_from_file_location("docxt_verify", os.path.join(HERE, "tools", "verify-output.py"))


def run(folder):
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    saved = sys.argv, sys.stdout
    sys.argv, sys.stdout = ["verify-output.py", folder], io.StringIO()
    try:
        code = mod.main()
        out = sys.stdout.getvalue()
    finally:
        sys.argv, sys.stdout = saved
    return code, out


def rewrite(path, part, change):
    """The zip at path with one part's bytes passed through change()."""
    with zipfile.ZipFile(path) as z:
        entries = [(i, z.read(i.filename)) for i in z.infolist()]
    with zipfile.ZipFile(path, "w") as z:
        for info, data in entries:
            if info.filename == part:
                data = change(data)
            z.writestr(info, data)


def corrupt_crc(path):
    """Flip one byte of the first deflated entry's data, leaving the zip's
    directory alone: only a CRC check can see it."""
    with zipfile.ZipFile(path) as z:
        info = [i for i in z.infolist() if i.compress_type == zipfile.ZIP_STORED][0]
    data = bytearray(open(path, "rb").read())
    at = info.header_offset + 30 + len(info.filename.encode()) + len(info.extra) + 2
    data[at] ^= 0xFF
    open(path, "wb").write(bytes(data))


def sub(old, new):
    def change(data):
        if old not in data:
            raise LookupError("the fixture is stale: %r is not in the part" % old)
        return data.replace(old, new, 1)
    return change


# (label, file, how to break it, text one of the problems must contain)
CASES = [
    ("a tag left in the body", "invoice-filled.docx",
     lambda p: rewrite(p, "word/document.xml", sub(b"Unknown: [", b"Unknown: [{{nobody}}")),
     "still holds a tag"),
    ("a tag left in the header", "invoice-filled.docx",
     lambda p: rewrite(p, "word/header1.xml", sub(b"Morrow Supplies", b"{{company}}")),
     "header1.xml still holds a tag"),
    ("a blanked tag left in", "letter-filled.docx",
     lambda p: rewrite(p, "word/document.xml", sub(b"Yours,", b"Yours,\x01\x01")),
     "char 1"),
    ("a table with no row", "invoice-unpaid.docx",
     lambda p: rewrite(p, "word/document.xml", sub(b"</w:tblGrid>", b"</w:tblGrid></w:tbl><w:tbl><w:tblPr/><w:tblGrid/>")),
     "a table with no row"),
    ("a cell with no paragraph", "letter-filled.docx",
     lambda p: rewrite(p, "word/document.xml", sub(b"<w:p/></w:tc>", b"</w:tc>")),
     "a table cell with no paragraph"),
    ("a picture id twice", "letters-merged.docx",
     lambda p: rewrite(p, "word/document.xml", sub(b'docPr id="1000002"', b'docPr id="1000001"')),
     "picture id is used twice"),
    ("a bookmark id twice", "letters-merged.docx",
     lambda p: rewrite(p, "word/document.xml", sub(b"Dear Hedy,", b'Dear Hedy,</w:t></w:r><w:bookmarkStart w:id="0" w:name="x"/><w:r><w:t>')),
     "bookmark id is used twice"),
    ("the mail merge settings kept", "mergefields-filled.docx",
     lambda p: rewrite(p, "word/settings.xml", sub(b"<w:defaultTabStop", b"<w:mailMerge/><w:defaultTabStop")),
     "mailMerge"),
    ("a filled .dotx still a template", "letter-filled.docx",
     lambda p: rewrite(p, "[Content_Types].xml", sub(b"document.main+xml", b"template.main+xml")),
     "content type"),
    ("a word wrong in the body", "invoice-filled.docx",
     lambda p: rewrite(p, "word/document.xml", sub(b"Gaskets", b"Gasket")),
     "body paragraphs"),
    ("a part a fill must not touch, changed", "invoice-filled.docx",
     lambda p: rewrite(p, "docProps/core.xml", sub(b"docxt test template", b"docxt test templatE")),
     "differs from the template's"),
    ("a damaged entry", "invoice-unchanged.docx", corrupt_crc, "CRC"),
    ("XML that does not parse", "letter-filled.docx",
     lambda p: rewrite(p, "word/document.xml", sub(b"</w:body>", b"</w:bod>")),
     "not well-formed"),
    ("a merge missing a page break", "letters-merged.docx",
     lambda p: rewrite(p, "word/document.xml", sub(b'<w:br w:type="page"/>', b"")),
     "page breaks"),
    ("a document missing", "letters-100.docx", os.remove, "the files are"),
]


def main():
    if len(sys.argv) != 2:
        print(__doc__)
        return 2
    source = sys.argv[1]
    failed = 0
    code, out = run(source)
    if code != 0:
        print("FAIL the unbroken documents must pass:\n" + out)
        failed += 1
    for label, name, breaker, want in CASES:
        with tempfile.TemporaryDirectory() as tmp:
            for f in os.listdir(source):
                shutil.copy(os.path.join(source, f), tmp)
            try:
                breaker(os.path.join(tmp, name))
            except LookupError as e:
                print("FAIL %s: %s" % (label, e))
                failed += 1
                continue
            code, out = run(tmp)
        if code == 0:
            print("FAIL %s: verify-output passed it" % label)
            failed += 1
        elif want not in out:
            print("FAIL %s: refused, but no problem says %r:\n%s" % (label, want, out))
            failed += 1
    if failed:
        print("test-verify-output: FAILED (%d of %d)" % (failed, len(CASES) + 1))
        return 1
    print("test-verify-output: OK (%d breaks each refused by name; the unbroken documents pass)" % len(CASES))
    return 0


if __name__ == "__main__":
    sys.exit(main())
