#!/usr/bin/env python3
"""build-test-docx.py - write docxt's test templates, tests/fixtures/*.docx.

The engine self-test (tests/engine-selftest.livecodescript) fills these and
tools/verify-output.py reads what it wrote, so every template is made HERE,
from text in this file, and never by hand in Word: a fixture nobody can
regenerate is a fixture nobody can fix.

Each one is built the way Word builds a file, not the way a tidy generator
would, because the library exists for Word's files:

  - a tag is CUT across runs the way Word's spelling and revision marks
    cut one ("{{num" bold, a proofErr, "ber}}" plain);
  - Word's own mail merge fields, both shapes: a w:fldSimple and a complex
    field whose instruction is itself cut across two runs, and a
    w:mailMerge block in settings.xml that makes Word ask for its data
    source when the file opens;
  - a .dotx (a template's content type, which Word refuses under a .docx
    name);
  - one entry STORED, not deflated (invoice.docx), and every entry of one
    file written with a data descriptor, general purpose bit 3
    (mergefields.docx): the two shapes of a zip entry a reader must take
    besides the plain one.

  python3 tools/build-test-docx.py          write the fixtures
  python3 tools/build-test-docx.py --check  the committed fixtures hold what
                                            this script writes (entry by
                                            entry, uncompressed: two zlib
                                            builds may deflate differently)
"""
import io
import os
import struct
import sys
import zipfile
import zlib
from xml.etree import ElementTree

HERE = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
OUT = os.path.join(HERE, "tests", "fixtures")

W = "http://schemas.openxmlformats.org/wordprocessingml/2006/main"
R = "http://schemas.openxmlformats.org/officeDocument/2006/relationships"
WP = "http://schemas.openxmlformats.org/drawingml/2006/wordprocessingDrawing"
DECL = '<?xml version="1.0" encoding="UTF-8" standalone="yes"?>\r\n'
CT_MAIN = "application/vnd.openxmlformats-officedocument.wordprocessingml.document.main+xml"
CT_TEMPLATE = "application/vnd.openxmlformats-officedocument.wordprocessingml.template.main+xml"
REL = "http://schemas.openxmlformats.org/officeDocument/2006/relationships/"


def run(text, bold=False, rsid="00A1B2C3"):
    rpr = "<w:rPr><w:b/></w:rPr>" if bold else ""
    space = ' xml:space="preserve"' if text != text.strip() else ""
    return '<w:r w:rsidR="%s">%s<w:t%s>%s</w:t></w:r>' % (rsid, rpr, space, text)


def para(*runs, style=None):
    ppr = '<w:pPr><w:pStyle w:val="%s"/></w:pPr>' % style if style else ""
    return '<w:p w:rsidR="00A1B2C3" w:rsidRDefault="00A1B2C3">%s%s</w:p>' % (ppr, "".join(runs))


def p(text, **kw):
    return para(run(text), **kw)


def cell(*paras, width=3000):
    return ('<w:tc><w:tcPr><w:tcW w:w="%d" w:type="dxa"/></w:tcPr>%s</w:tc>'
            % (width, "".join(paras)))


def row(*cells):
    return "<w:tr>%s</w:tr>" % "".join(cells)


def table(*rows, cols=3):
    borders = "".join('<w:%s w:val="single" w:sz="4" w:space="0" w:color="auto"/>' % b
                      for b in ("top", "left", "bottom", "right", "insideH", "insideV"))
    grid = "".join('<w:gridCol w:w="3000"/>' for _ in range(cols))
    return ('<w:tbl><w:tblPr><w:tblW w:w="0" w:type="auto"/><w:tblBorders>%s</w:tblBorders>'
            '</w:tblPr><w:tblGrid>%s</w:tblGrid>%s</w:tbl>' % (borders, grid, "".join(rows)))


SECT = ('<w:sectPr w:rsidR="00A1B2C3">%s<w:pgSz w:w="12240" w:h="15840"/>'
        '<w:pgMar w:top="1440" w:right="1440" w:bottom="1440" w:left="1440" w:header="720" '
        'w:footer="720" w:gutter="0"/></w:sectPr>')


def document(body, refs=""):
    return (DECL + '<w:document xmlns:w="%s" xmlns:r="%s" xmlns:wp="%s"><w:body>%s%s</w:body></w:document>'
            % (W, R, WP, body, SECT % refs))


def hdrftr(kind, body):
    tag = "w:hdr" if kind == "header" else "w:ftr"
    return DECL + '<%s xmlns:w="%s" xmlns:r="%s">%s</%s>' % (tag, W, R, body, tag)


def content_types(main_type, extra, png=False):
    over = "".join('<Override PartName="%s" ContentType="%s"/>' % (n, t) for n, t in extra)
    image = '<Default Extension="png" ContentType="image/png"/>' if png else ""
    return (DECL + '<Types xmlns="http://schemas.openxmlformats.org/package/2006/content-types">'
            '<Default Extension="rels" ContentType="application/vnd.openxmlformats-package.relationships+xml"/>'
            '<Default Extension="xml" ContentType="application/xml"/>%s'
            '<Override PartName="/word/document.xml" ContentType="%s"/>%s</Types>' % (image, main_type, over))


def png_dot():
    """A 1x1 red PNG, made here so no binary is checked in by hand."""
    def chunk(kind, data):
        return (struct.pack(">I", len(data)) + kind + data
                + struct.pack(">I", zlib.crc32(kind + data) & 0xFFFFFFFF))
    return (b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", 1, 1, 8, 2, 0, 0, 0))
            + chunk(b"IDAT", zlib.compress(b"\x00\xff\x00\x00", 9)) + chunk(b"IEND", b""))


def drawing(rid, docpr):
    """An inline picture as Word writes one: its wp:docPr id must be unique
    in a document, so a merge that repeats it must number it afresh."""
    return ('<w:r><w:drawing><wp:inline distT="0" distB="0" distL="0" distR="0">'
            '<wp:extent cx="190500" cy="190500"/><wp:docPr id="%d" name="Picture %d"/>'
            '<a:graphic xmlns:a="http://schemas.openxmlformats.org/drawingml/2006/main">'
            '<a:graphicData uri="http://schemas.openxmlformats.org/drawingml/2006/picture">'
            '<pic:pic xmlns:pic="http://schemas.openxmlformats.org/drawingml/2006/picture">'
            '<pic:nvPicPr><pic:cNvPr id="0" name="dot.png"/><pic:cNvPicPr/></pic:nvPicPr>'
            '<pic:blipFill><a:blip r:embed="%s"/><a:stretch><a:fillRect/></a:stretch></pic:blipFill>'
            '<pic:spPr><a:xfrm><a:off x="0" y="0"/><a:ext cx="190500" cy="190500"/></a:xfrm>'
            '<a:prstGeom prst="rect"><a:avLst/></a:prstGeom></pic:spPr></pic:pic></a:graphicData>'
            '</a:graphic></wp:inline></w:drawing></w:r>' % (docpr, docpr, rid))


def rels(items):
    body = "".join('<Relationship Id="%s" Type="%s" Target="%s"/>' % i for i in items)
    return (DECL + '<Relationships xmlns="http://schemas.openxmlformats.org/package/2006/relationships">'
            '%s</Relationships>' % body)


ROOT_RELS = rels([("rId1", REL + "officeDocument", "word/document.xml"),
                  ("rId2", "http://schemas.openxmlformats.org/package/2006/relationships/metadata/core-properties",
                   "docProps/core.xml")])
CORE = (DECL + '<cp:coreProperties xmlns:cp="http://schemas.openxmlformats.org/package/2006/metadata/core-properties" '
        'xmlns:dc="http://purl.org/dc/elements/1.1/"><dc:title>docxt test template</dc:title>'
        '<dc:creator>docxt</dc:creator></cp:coreProperties>')
CT_CORE = ("/docProps/core.xml", "application/vnd.openxmlformats-package.core-properties+xml")
CT_HDR = ("/word/header1.xml", "application/vnd.openxmlformats-officedocument.wordprocessingml.header+xml")
CT_FTR = ("/word/footer1.xml", "application/vnd.openxmlformats-officedocument.wordprocessingml.footer+xml")
CT_SET = ("/word/settings.xml", "application/vnd.openxmlformats-officedocument.wordprocessingml.settings+xml")


def invoice():
    """Tags cut across runs, a row repeated per item, a section that is an
    array (shown once, its keys first), an inverted section inline, a
    comment, an inline loop over plain values, a value of several lines,
    and the header and footer."""
    body = "".join([
        # "{{number}}" cut in three by a bold run, a proofErr and a plain run,
        # as Word's spelling marks cut a word it does not know.
        para(run("Invoice "), run("{{num", bold=True), '<w:proofErr w:type="spellStart"/>',
             run("ber", rsid="00D4E5F6"), '<w:proofErr w:type="spellEnd"/>', run("}}")),
        para(run("Date: {{ date }}")),
        p("Bill to:"),
        para(run("{{"), run("customer.name"), run("}}")),
        p("{{address}}"),
        table(row(cell(p("Description")), cell(p("Qty")), cell(p("Price"))),
              row(cell(p("{{#items}}{{description}}")), cell(p("{{qty}}")),
                  cell(p("{{price}}{{/items}}"))),
              row(cell(p("Total")), cell(p("")), cell(p("{{total}}")))),
        p("{{#paid}}"),
        p("Paid on {{date}} with thanks."),
        p("{{/paid}}"),
        p("{{^paid}}Please pay within {{terms}} days.{{/paid}}"),
        para(run("Notes: {{! a note for whoever edits the template }}"), run("{{notes}}")),
        p("Tags: {{#tags}}{{.}}; {{/tags}}end"),
        p("Unknown: [{{nobody}}]"),
        p("Kept: a &amp; b &lt; c, {single braces}"),
    ])
    refs = ('<w:headerReference w:type="default" r:id="rId1"/>'
            '<w:footerReference w:type="default" r:id="rId2"/>')
    doc_rels = rels([("rId1", REL + "header", "header1.xml"), ("rId2", REL + "footer", "footer1.xml"),
                     ("rId3", REL + "settings", "settings.xml")])
    settings = DECL + '<w:settings xmlns:w="%s"><w:zoom w:percent="100"/></w:settings>' % W
    return [
        ("[Content_Types].xml", content_types(CT_MAIN, [CT_HDR, CT_FTR, CT_SET, CT_CORE]), "deflate"),
        ("_rels/.rels", ROOT_RELS, "deflate"),
        ("word/document.xml", document(body, refs), "deflate"),
        ("word/_rels/document.xml.rels", doc_rels, "deflate"),
        ("word/header1.xml", hdrftr("header", p("{{company}}")), "deflate"),
        ("word/footer1.xml", hdrftr("footer", para(run("Invoice "), run("{{number}}"))), "deflate"),
        ("word/settings.xml", settings, "deflate"),
        ("docProps/core.xml", CORE, "stored"),
    ]


def fld_simple(instr, shown):
    return ('<w:fldSimple w:instr="%s">%s</w:fldSimple>' % (instr, run(shown)))


def fld_complex(instr_parts, shown, bold=False):
    out = ['<w:r><w:fldChar w:fldCharType="begin"/></w:r>']
    for part in instr_parts:
        out.append('<w:r><w:instrText xml:space="preserve">%s</w:instrText></w:r>' % part)
    out.append('<w:r><w:fldChar w:fldCharType="separate"/></w:r>')
    out.append(run(shown, bold=bold))
    out.append('<w:r><w:fldChar w:fldCharType="end"/></w:r>')
    return "".join(out)


def mergefields():
    """Word's own mail merge fields (Mailings > Insert Merge Field): a
    w:fldSimple, complex fields (one with its instruction cut in two, one
    with a quoted name), an IF field with a MERGEFIELD nested in it (left
    alone: only a plain MERGEFIELD becomes a tag), and settings.xml's
    w:mailMerge, which a filled document must lose."""
    body = "".join([
        para(fld_simple(" MERGEFIELD Title ", "\u00abTitle\u00bb"), run(" "),
             fld_complex([" MERGEFIELD ", "FirstName \\* MERGEFORMAT "], "\u00abFirstName\u00bb"),
             run(" "),
             fld_complex([' MERGEFIELD "Last Name" '], "\u00abLast Name\u00bb", bold=True)),
        para(run("Dear "), fld_complex([" MERGEFIELD FirstName "], "\u00abFirstName\u00bb"), run(",")),
        para('<w:r><w:fldChar w:fldCharType="begin"/></w:r>'
             '<w:r><w:instrText xml:space="preserve"> IF </w:instrText></w:r>'
             + fld_complex([" MERGEFIELD Member "], "\u00abMember\u00bb")
             + '<w:r><w:instrText xml:space="preserve"> = "yes" "Welcome back." "" </w:instrText></w:r>'
             '<w:r><w:fldChar w:fldCharType="separate"/></w:r>' + run("Welcome back.")
             + '<w:r><w:fldChar w:fldCharType="end"/></w:r>'),
        p("Your order {{order}} has shipped."),
    ])
    settings = (DECL + '<w:settings xmlns:w="%s" xmlns:r="%s"><w:zoom w:percent="100"/>'
                '<w:mailMerge><w:mainDocumentType w:val="formLetters"/><w:linkToQuery/>'
                '<w:dataType w:val="textFile"/><w:connectString w:val=""/>'
                '<w:query w:val="SELECT * FROM `customers.csv`"/>'
                '<w:dataSource r:id="rId1"/></w:mailMerge><w:defaultTabStop w:val="720"/></w:settings>'
                % (W, R))
    doc_rels = rels([("rId3", REL + "settings", "settings.xml")])
    set_rels = rels([("rId1", REL + "mailMergeSource", "file:///C:/data/customers.csv")])
    set_rels = set_rels.replace('Target="file:', 'TargetMode="External" Target="file:')
    return [
        ("[Content_Types].xml", content_types(CT_MAIN, [CT_SET, CT_CORE]), "deflate"),
        ("_rels/.rels", ROOT_RELS, "deflate"),
        ("word/document.xml", document(body), "descriptor"),
        ("word/_rels/document.xml.rels", doc_rels, "deflate"),
        ("word/settings.xml", settings, "deflate"),
        ("word/_rels/settings.xml.rels", set_rels, "deflate"),
        ("docProps/core.xml", CORE, "deflate"),
    ]


def letter():
    """A .dotx: paragraphs repeated (the tag paragraphs dropped), rows
    repeated between two tag rows (dropped too), a table whose only row
    repeats over nothing (so the table must go), a cell whose paragraphs
    all repeat over nothing (so the cell must keep one), a bookmark and a
    picture (which a merge repeats: the copies must lose the bookmark and
    number the picture afresh), and a paragraph holding a picture beside a
    section tag, which a section must not drop."""
    body = "".join([
        para('<w:bookmarkStart w:id="0" w:name="Greeting"/>', run("Dear {{name}},"),
             '<w:bookmarkEnd w:id="0"/>'),
        para(drawing("rId5", 1), run(" {{#sig}}")),
        p("Signed for {{sig}}"),
        p("{{/sig}}"),
        p("{{#lines}}"),
        p("- {{.}}"),
        p("{{/lines}}"),
        table(row(cell(p("Name")), cell(p("Role"))),
              row(cell(p("{{#people}}")), cell(p(""))),
              row(cell(p("{{name}}")), cell(p("{{role}}"))),
              row(cell(p("{{/people}}")), cell(p(""))), cols=2),
        p("Before the empty table."),
        table(row(cell(p("{{#none}}{{x}}")), cell(p("{{y}}{{/none}}"))), cols=2),
        table(row(cell(p("{{#none}}"), p("{{x}}"), p("{{/none}}")), cell(p("kept"))), cols=2),
        p("{{greeting}}"),
        p("Yours,"),
    ])
    doc_rels = rels([("rId5", REL + "image", "media/dot.png")])
    return [
        ("[Content_Types].xml", content_types(CT_TEMPLATE, [CT_CORE], png=True), "deflate"),
        ("_rels/.rels", ROOT_RELS, "deflate"),
        ("word/document.xml", document(body), "deflate"),
        ("word/_rels/document.xml.rels", doc_rels, "deflate"),
        ("word/media/dot.png", png_dot(), "stored"),
        ("docProps/core.xml", CORE, "deflate"),
    ]


def unclosed():
    """{{#items}} that nothing closes: a refusal, never a guess."""
    return [
        ("[Content_Types].xml", content_types(CT_MAIN, []), "deflate"),
        ("_rels/.rels", ROOT_RELS, "deflate"),
        ("word/document.xml", document(p("{{#items}}") + p("{{name}}")), "deflate"),
    ]


def crossed():
    """{{#a}}{{#b}}{{/a}}{{/b}}: blocks that cross, refused by name."""
    return [
        ("[Content_Types].xml", content_types(CT_MAIN, []), "deflate"),
        ("_rels/.rels", ROOT_RELS, "deflate"),
        ("word/document.xml", document(p("{{#a}}x{{#b}}y{{/a}}z{{/b}}")), "deflate"),
    ]


def splitbraces():
    """Tags Word cut BETWEEN their opening braces, and nowhere a "{{" in one
    run: before 0.1.1 the fast path of dxNormalize looked for "{{" in the
    raw XML, found none, and left both tags unread (review of PR 238)."""
    body = "".join([
        para(run("Dear "), run("{", bold=True), run("{name}}"), run(",")),
        para(run("From "), run("{"), run("{city}"), run("}", bold=True), run(".")),
    ])
    return [
        ("[Content_Types].xml", content_types(CT_MAIN, []), "deflate"),
        ("_rels/.rels", ROOT_RELS, "deflate"),
        ("word/document.xml", document(body), "deflate"),
    ]


FILES = [("invoice.docx", invoice), ("mergefields.docx", mergefields), ("letter.dotx", letter),
         ("unclosed.docx", unclosed), ("crossed.docx", crossed), ("splitbraces.docx", splitbraces)]


def build(entries):
    buf = io.BytesIO()
    with zipfile.ZipFile(buf, "w") as z:
        for name, text, how in entries:
            info = zipfile.ZipInfo(name, date_time=(2026, 11, 30, 12, 0, 0))
            info.compress_type = zipfile.ZIP_STORED if how == "stored" else zipfile.ZIP_DEFLATED
            info.create_system = 0
            z.writestr(info, text if isinstance(text, bytes) else text.encode("utf-8"))
    return buf.getvalue()


class Unseekable(io.RawIOBase):
    def __init__(self):
        self.buf = io.BytesIO()

    def writable(self):
        return True

    def write(self, b):
        return self.buf.write(b)

    def seekable(self):
        return False

    def tell(self):
        return self.buf.tell()


def build_with_descriptors(entries):
    """A zip whose "descriptor" entries carry bit 3 and a data descriptor:
    zipfile does that when the stream it writes to cannot seek, so this
    writes everything through one that cannot."""
    sink = Unseekable()
    with zipfile.ZipFile(sink, "w") as z:
        for name, text, how in entries:
            info = zipfile.ZipInfo(name, date_time=(2026, 11, 30, 12, 0, 0))
            info.compress_type = zipfile.ZIP_STORED if how == "stored" else zipfile.ZIP_DEFLATED
            info.create_system = 0
            z.writestr(info, text.encode("utf-8"))
    return sink.buf.getvalue()


def make(entries):
    for name, text, _ in entries:
        if isinstance(text, str):
            ElementTree.fromstring(text.encode("utf-8"))  # every part well-formed, or no fixture
    if any(how == "descriptor" for _, _, how in entries):
        # Unseekable output puts a descriptor on EVERY entry. Never mix it
        # with a stored entry: LibreOffice refuses a stored entry with a
        # descriptor (its size is unknowable from its local header), and
        # Word writes neither, so no template a person has would hold one.
        assert not any(how == "stored" for _, _, how in entries)
        return build_with_descriptors(entries)
    return build(entries)


def contents(data):
    with zipfile.ZipFile(io.BytesIO(data)) as z:
        return [(i.filename, z.read(i.filename), i.compress_type) for i in z.infolist()]


def main():
    check = "--check" in sys.argv[1:]
    bad = 0
    for name, maker in FILES:
        data = make(maker())
        path = os.path.join(OUT, name)
        if check:
            try:
                have = open(path, "rb").read()
            except OSError:
                print("build-test-docx: %s is missing (run this script)" % name)
                bad += 1
                continue
            if contents(have) != contents(data):
                print("build-test-docx: %s differs from what this script writes (run it)" % name)
                bad += 1
        else:
            os.makedirs(OUT, exist_ok=True)
            with open(path, "wb") as f:
                f.write(data)
    if bad:
        print("build-test-docx: FAILED (%d file(s))" % bad)
        return 1
    print("build-test-docx: %s (%d templates)" % ("OK" if check else "wrote", len(FILES)))
    return 0


if __name__ == "__main__":
    sys.exit(main())
