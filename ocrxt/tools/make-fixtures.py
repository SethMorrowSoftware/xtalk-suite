#!/usr/bin/env python3
"""make-fixtures.py - the pictures the tests read, made again from text.

    python3 tools/make-fixtures.py

writes tests/fixtures/receipt.png and receipt.jpg (a short receipt, black
on white, 300 pixels an inch) and tests/fixture_bits.h, a small one-bit
picture of one line packed into a C array, which tests/smoke_test.c expands
into every pixel format ocx_set_image takes (and so needs no file).

The committed files ARE the fixtures; this script only says how they were
made. It needs Pillow and the DejaVu Sans font (Debian and Ubuntu's
fonts-dejavu-core). Fonts render a little differently between versions, so
a run may change bytes without changing what the tests expect to read.
"""
import os
import sys

from PIL import Image, ImageDraw, ImageFont

HERE = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
FONT = "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf"
RECEIPT = ["CORNER CAFE", "Coffee         3.50", "Bagel          2.25", "TOTAL          5.75",
           "Thank you!"]
LINE = "TOTAL 5.75"


def main():
    font = ImageFont.truetype(FONT, 36)
    im = Image.new("L", (640, 330), 255)
    draw = ImageDraw.Draw(im)
    for i, text in enumerate(RECEIPT):
        draw.text((30, 20 + 60 * i), text, font=font, fill=0)
    out = os.path.join(HERE, "tests", "fixtures")
    os.makedirs(out, exist_ok=True)
    im.save(os.path.join(out, "receipt.png"), optimize=True, dpi=(300, 300))
    im.convert("RGB").save(os.path.join(out, "receipt.jpg"), quality=90, dpi=(300, 300))

    w, h = 320, 64
    line = Image.new("L", (w, h), 255)
    ImageDraw.Draw(line).text((16, 10), LINE, font=font, fill=0)
    bits = bytearray((w * h + 7) // 8)
    px = line.load()
    for y in range(h):
        for x in range(w):
            if px[x, y] < 128:
                i = y * w + x
                bits[i // 8] |= 0x80 >> (i % 8)
    rows = []
    for i in range(0, len(bits), 16):
        rows.append("    " + ", ".join("0x%02x" % b for b in bits[i:i + 16]) + ",")
    header = ("/* fixture_bits.h - made by tools/make-fixtures.py; do not edit by hand.\n"
              " * \"%s\", %d x %d pixels, one bit each (1 = black), rows packed\n"
              " * with no padding, most significant bit first. */\n"
              "#define FIXTURE_TEXT \"%s\"\n#define FIXTURE_W %d\n#define FIXTURE_H %d\n"
              "static const unsigned char fixture_bits[%d] = {\n%s\n};\n"
              % (LINE, w, h, LINE, w, h, len(bits), "\n".join(rows)))
    with open(os.path.join(HERE, "tests", "fixture_bits.h"), "w", encoding="ascii") as f:
        f.write(header)
    print("make-fixtures: wrote tests/fixtures/receipt.png, receipt.jpg and tests/fixture_bits.h")
    return 0


if __name__ == "__main__":
    sys.exit(main())
