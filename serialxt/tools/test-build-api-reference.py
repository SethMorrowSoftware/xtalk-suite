#!/usr/bin/env python3
"""test-build-api-reference.py - prove tools/build-api-reference.py keeps
what the doc blocks say.

The page's --check gate compares docs/api-reference.md with the generator's
own output, so it cannot see text the generator drops. The family's first
generator ended every element at a blank line, and each Description
paragraph after the first never reached the page (here that was all of
what the simulated ports do); it also left a <serialName> link as it was,
which a Markdown page shows as nothing. This test holds the generator to
its input:

  - on a hand-made block: every Description paragraph is kept, in order,
    as its own paragraph; a blank line still ends a parameter, the Summary
    and the Returns (a stray line after one is not glued onto it); an
    Example keeps its lines, their indentation and a blank line between
    them; a <serialName> link becomes a code span;
  - on the REAL binding, as the build runs it: every word of every
    Description in src/serialxt.lcb is on the page, paragraph by paragraph,
    and every Example, line by line as it is written.
"""
import importlib.util
import os
import re
import sys

HERE = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
spec = importlib.util.spec_from_file_location(
    "srx_api_reference", os.path.join(HERE, "tools", "build-api-reference.py"))
GEN = importlib.util.module_from_spec(spec)
spec.loader.exec_module(GEN)

failures = []


def check(name, ok, detail=""):
    print(("PASS " if ok else "FAIL ") + name + ("" if ok else " - " + detail))
    if not ok:
        failures.append(name)


BLOCK = """Summary: Does one thing.

pFirst: The first, which
goes on a second line.

stray after a parameter

Returns: A number.

stray after Returns

Example:
if one() then
   put two() into y
end if

put three() into z

Description: The first paragraph,
on two lines.

The second paragraph.

The third <serialOther> paragraph."""

elements, params = GEN.parse_block(BLOCK)
check("the Summary is kept, and ends at its blank line", elements.get("Summary") == "Does one thing.",
      repr(elements.get("Summary")))
check("a parameter joins its lines and ends at its blank line",
      params == [["pFirst", "The first, which goes on a second line."]], repr(params))
check("the Returns ends at its blank line", elements.get("Returns") == "A number.", repr(elements.get("Returns")))
check("an Example keeps its lines, their indentation and its blank line",
      elements.get("Example") == "if one() then\n   put two() into y\nend if\n\nput three() into z",
      repr(elements.get("Example")))
check("every Description paragraph is kept, in order, each its own",
      elements.get("Description") == "The first paragraph, on two lines.\n\nThe second paragraph.\n\n"
                                     "The third <serialOther> paragraph.", repr(elements.get("Description")))

page = GEN.render("/**\n" + BLOCK + "\n*/\npublic handler serialOne() returns Integer\n")
check("the page shows each paragraph apart, links as code",
      "The first paragraph, on two lines.\n\nThe second paragraph.\n\nThe third `serialOther` paragraph.\n" in page,
      page)

# The real binding, through the generator as the build runs it.
source = open(os.path.join(HERE, "src", "serialxt.lcb"), encoding="utf-8").read()
page = GEN.render(source)
flat = re.sub(r"\s+", " ", page)
blocks = re.findall(r"^/\*\*\n(.*?)^\*/\npublic handler", source, re.S | re.M)
described = paragraphs = 0
missing = []
for block in blocks:
    if "\nDescription:" not in "\n" + block:
        continue
    described += 1
    text = re.split(r"(?m)^Description:", block, maxsplit=1)[1]
    for para in re.split(r"\n\s*\n", text.strip()):
        words = re.sub(r"\s+", " ", GEN.plain(para)).strip()
        if not words:
            continue
        paragraphs += 1
        if words not in flat:
            missing.append(words[:70])
check("the real binding has a Description of several paragraphs (else this proves little)",
      described > 0 and paragraphs > described, "%d paragraphs in %d Descriptions" % (paragraphs, described))
check("every Description paragraph of src/serialxt.lcb is on the page", not missing,
      "%d missing, first: %r" % (len(missing), missing[:1]))
on_page = page.split("\n")
examples = indented = 0
missing = []
for block in blocks:
    if "\nExample:" not in "\n" + block:
        continue
    examples += 1
    text = re.split(r"(?m)^(?:Description|Returns|Summary|Tags|p[A-Z]\w*):", re.split(r"(?m)^Example:", block, maxsplit=1)[1])[0]
    code = [line.rstrip() for line in text.strip("\n").split("\n")]
    while code and not code[-1]:
        code.pop()
    indented += sum(1 for line in code if line.startswith(" "))
    if not any(on_page[i:i + len(code)] == code for i in range(len(on_page))):
        missing.append(code[0])
check("the real binding has Examples with indented lines (else the next check proves little)",
      examples > 5 and indented > 5, "%d examples, %d indented lines" % (examples, indented))
check("every Example of src/serialxt.lcb is on the page as it is written", not missing,
      "%d missing, first: %r" % (len(missing), missing[:1]))
left = sorted(set(re.findall(r"<serial\w+>", page)))
check("the real binding links to its own handlers (else the next check proves little)",
      len(re.findall(r"<serial\w+>", source)) > 10, "%d links" % len(re.findall(r"<serial\w+>", source)))
check("no <serialName> link is left on the page as a tag, which Markdown would hide", not left, " ".join(left[:5]))

print("test-build-api-reference: %d failed" % len(failures))
sys.exit(1 if failures else 0)
