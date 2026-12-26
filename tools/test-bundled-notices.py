#!/usr/bin/env python3
"""test-bundled-notices.py - prove tools/check-bundled-notices.py FIRES.

A blind gate still prints OK (root CLAUDE.md: fixture before gate), and this
one could be blind in four places: its marks could match nothing, its walk
could miss a library, it could read a licence file that does not ship, and
its judgement could let a missing name through. Each is broken here on
purpose:

  1. every mark of the real table, alone in a made-up library on disk, is
     found by the gate's own walk and scan, refused by name beside a licence
     file that does not say it, and accepted beside one that does;
  2. the walk: every kind of library counts, a manifest does not, and a
     library without a mark is still reported as its member's;
  3. a notice in a file the package does not carry is not a notice, and one
     in a source's leading comment is read as the package carries it;
  4. every name of the real WRITTEN table, cut out of the real licence files,
     is refused;
  5. each table's own staleness is refused: a mark no library holds, an
     EXCUSED, UNMARKED or WRITTEN row nothing needs, a member with no licence
     row, a member with no mark and no reason;
  6. a member whose first libraries are still to come: its rows may wait, one
     that brought none is refused, and which members those are is read from
     the package builder's own rows.

The real libraries are read by the gate itself, which runs right after this.
"""
import importlib.util
import os
import shutil
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
spec = importlib.util.spec_from_file_location("bundled_notices", os.path.join(HERE, "check-bundled-notices.py"))
GATE = importlib.util.module_from_spec(spec)
spec.loader.exec_module(GATE)

problems = []


def expect(label, got, *wanted):
    """`got` (the gate's problems) must be one problem per text of `wanted`,
    each holding its text; no text means no problem."""
    if len(got) != len(wanted) or not all(any(w in g for g in got) for w in wanted):
        problems.append("%s: wanted %s, the gate said %s" % (label, list(wanted) or "no problem", got or "nothing"))


def write(path, data):
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, "wb") as f:
        f.write(data)


class Builder:
    """What shipped() needs of tools/build-lce-packages.py, with a made-up table."""
    OPENSSL = "@openssl"

    def __init__(self, licences, leading_comment):
        self.LICENCES = licences
        self.leading_comment = leading_comment


def main():
    real = GATE.load_builder()
    scratch = tempfile.mkdtemp(prefix="test-bundled-notices-")
    try:
        # 1. one member per mark, its library holding that and nothing else
        names = {}
        for i, (project, marks, words) in enumerate(GATE.MARKS):
            for j, mark in enumerate(marks):
                member = "m%02d%d" % (i, j)
                names[member] = (project, words)
                write(os.path.join(scratch, member, "src", "code", "x86_64-linux", member + ".so"),
                      b"\x7fELF" + b"\0" * 64 + mark + b"\0" * 64)
        # 2. every kind of library, a manifest, and a member with no library
        kinds = ["so", "dll", "dylib", "a", "wasm"]
        for n, ext in enumerate(kinds):
            write(os.path.join(scratch, "kinds", "src", "code", "platform%d" % n, "kinds." + ext), b"nothing here")
        write(os.path.join(scratch, "kinds", "src", "code", "MANIFEST.sha256"), b"libtorrent/2")
        write(os.path.join(scratch, "kinds", "src", "code", "platform0", "MANIFEST.sha256"), b"libtorrent/2")
        write(os.path.join(scratch, "nolib", "src", "code", "MANIFEST.sha256"), b"libtorrent/2")
        found = GATE.scan_all(scratch, workers=1)
        if "nolib" in found:
            problems.append("a member with a manifest and no library was taken for one with libraries")
        if len(GATE.libraries(scratch).get("kinds", [])) != len(kinds):
            problems.append("the walk found %s of the kinds %s" % (GATE.libraries(scratch).get("kinds"), kinds))
        if found.pop("kinds", None) != {}:
            problems.append("a library with no mark must be reported, with nothing in it")
        quiet = dict(excused={}, unmarked={}, written={})
        for member, (project, words) in names.items():
            seen = found.get(member, {})
            only = [m for m in GATE.MARKS if m[0] == project]
            if project not in seen:
                problems.append("the mark of %s alone in a library was read as %s" % (project, sorted(seen)))
                continue
            one = {member: {project: seen[project]}}    # DuckDB renames what it carries, so "duckdb_fmt" is two marks
            expect("the mark of %s beside a page without it" % project,
                   GATE.judge(one, {member: "MIT License"}, marks=only, **quiet), project)
            expect("the mark of %s beside a page with it" % project,
                   GATE.judge(one, {member: GATE.flat("This library holds\n%s, by them." % words)}, marks=only,
                              **quiet))

        # 3. only what ships is read, and as it ships
        write(os.path.join(scratch, "p", "LICENSE"), b"MIT License\n")
        write(os.path.join(scratch, "p", "THIRD-PARTY-LICENSES.md"), b"## Tesseract\n")
        write(os.path.join(scratch, "p", "src", "vendor.c"),
              b"/*\n * Copyright 2001 Ada\n * Lovelace\n */\nint x; /* Copyright 2002 Nobody */\n")
        tess = dict(marks=[m for m in GATE.MARKS if m[0] == "Tesseract"], **quiet)
        inside = {"p": {"Tesseract": ["p/src/code/x86_64-linux/p.so"]}}
        own = ("LICENSE", None, None)
        page = ("THIRD-PARTY-LICENSES.md", None, None)
        expect("a page that does not ship", GATE.judge(
            inside, GATE.shipped(scratch, Builder({"p": [own]}, real.leading_comment)), **tess), "Tesseract")
        expect("the same page, shipped", GATE.judge(
            inside, GATE.shipped(scratch, Builder({"p": [own, page]}, real.leading_comment)), **tess))
        text = GATE.shipped(scratch, Builder({"p": [("src/vendor.c", "vendor.txt", "leading-comment"),
                                                    ("@openssl", "OpenSSL-LICENSE.txt", None)]},
                                             real.leading_comment))["p"]
        if "Ada Lovelace" not in text or "Nobody" in text or "OpenSSL" not in text:
            problems.append("a source's leading comment, and OpenSSL's own row, were read as %r" % text)
    finally:
        shutil.rmtree(scratch, ignore_errors=True)

    # 4. every name of WRITTEN, cut out of the real files
    texts = GATE.shipped(GATE.ROOT, real)
    here = {m: {} for m in GATE.WRITTEN}
    silent = dict(marks=[], excused={}, unmarked={m: "the fixture" for m in here})
    expect("the real licence files, whole", GATE.judge(here, texts, **silent))
    cut = 0
    for member, names_of in GATE.WRITTEN.items():
        for name in names_of:
            less = dict(texts, **{member: texts[member].replace(name, "")})
            left = [n for n in names_of if n not in less[member]]   # a name inside another goes with it
            expect("%s without %s" % (member, name), GATE.judge(here, less, **silent),
                   *['"%s"' % n for n in left])
            cut += 1

    # 5. the tables' own staleness
    marks = [("Tesseract", [b"tesseract"], "Tesseract")]
    held = {"p": {"Tesseract": ["p/src/code/x/p.so"]}}
    named, unnamed = {"p": "Tesseract"}, {"p": "MIT"}
    none = dict(marks=marks, excused={}, unmarked={}, written={})
    expect("a table that is true", GATE.judge(held, named, **none))
    expect("a mark no library holds", GATE.judge(held, named, **dict(
        none, marks=marks + [("Nobody's", [b"nobody"], "Nobody")])), "holds the mark of Nobody's")
    expect("an excuse that is needed", GATE.judge(held, unnamed, **dict(
        none, excused={("p", "Tesseract"): "the fixture"})))
    expect("an excuse nothing needs", GATE.judge(held, named, **dict(
        none, excused={("p", "Tesseract"): "the fixture"})), "excuses nothing")
    expect("a member with no mark and no reason", GATE.judge(dict(held, q={}), dict(named, q="MIT"), **none),
           "q: no mark")
    expect("a member with no mark and a reason", GATE.judge(dict(held, q={}), dict(named, q="MIT"), **dict(
        none, unmarked={"q": "the fixture"})))
    expect("a reason for a member that has a mark", GATE.judge(held, named, **dict(
        none, unmarked={"p": "the fixture"})), "UNMARKED says")
    expect("a reason for a member with no library", GATE.judge(held, named, **dict(
        none, unmarked={"q": "the fixture"})), "UNMARKED names q")
    expect("a written name for a member with no library", GATE.judge(held, named, **dict(
        none, written={"q": ["Ada"]})), "WRITTEN names q")
    expect("a member that commits libraries and ships no licence", GATE.judge(held, {}, **none), "has no row for it")

    # 6. a member whose first libraries are still to come
    both = dict(named, new="MIT Ada")
    first = dict(none, to_come={"new"})
    spare = marks + [("Nobody's", [b"nobody"], "Nobody")]
    expect("a member to come that brought nothing", GATE.judge(held, both, **first), "new: its first libraries")
    expect("one that brought its mark", GATE.judge(held, both, **dict(first, marks=spare)))
    expect("one that brought its reason", GATE.judge(held, both, **dict(first, unmarked={"new": "the fixture"})))
    expect("one that brought a written name", GATE.judge(held, both, **dict(
        first, marks=spare, written={"new": ["Ada"]})))
    expect("a written name its licence files lack", GATE.judge(held, both, **dict(
        first, marks=spare, written={"new": ["Grace"]})), '"Grace"')
    expect("a row for another member that commits nothing", GATE.judge(held, both, **dict(
        first, unmarked={"new": "the fixture", "q": "the fixture"})), "UNMARKED names q")
    expect("the same reason once its libraries hold a mark", GATE.judge(
        dict(held, new={"Tesseract": ["new/src/code/x/new.so"]}), dict(both, new="Tesseract"),
        **dict(none, unmarked={"new": "the fixture"})), "UNMARKED says")

    class Waits:
        PACKAGES = [{"id": "org.x.new", "member": "new"}, {"id": "org.x.p", "member": "p"},
                    {"id": "org.x.helper", "member": "p"}, {"id": "org.x.pure", "member": "pure"}]

        @staticmethod
        def waiting():
            return {"org.x.new": "the fixture", "org.x.helper": "the fixture"}

    if GATE.coming(held, Waits) != {"new"}:
        problems.append("the members to come were read as %s" % sorted(GATE.coming(held, Waits)))
    if GATE.coming(dict(held, new={}), Waits):
        problems.append("a member with a library was read as one whose first is still to come")

    if problems:
        for p in problems:
            print("FAIL " + p)
        print("test-bundled-notices: FAILED (%d)" % len(problems))
        return 1
    print("test-bundled-notices: OK (%d marks each found and refused by name, %d written names each missed when cut, "
          "every stale row refused, and a member to come held to a row)"
          % (sum(len(m) for _, m, _ in GATE.MARKS), cut))
    return 0


if __name__ == "__main__":
    sys.exit(main())
