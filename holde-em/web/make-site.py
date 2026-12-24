#!/usr/bin/env python3
"""Put holde-em's web version together: one folder, ready for a web site.

    python3 make-site.py BUILT SITE [--zip FILE]

BUILT is the folder that holdemWebBuild (build-web.livecodescript) filled from an
OXT-Beyond IDE. SITE is made, or must be empty. --zip packs it as well, in a
folder called holdem.

The engine is 25 MB, and whether a web server sends it packed is up to whoever
set the server up. So it is packed here, and web/index.html unpacks it: 10 MB to
fetch on every server. The names end in .bin because a server that knows .gz may
unpack a file by that name on the way, and the page would unpack it twice.
"""

import argparse
import gzip
import hashlib
import io
import os
import re
import shutil
import sys
import zipfile

HERE = os.path.dirname(os.path.abspath(__file__))
SOURCE = os.path.join(HERE, "..", "src", "holdem.livecodescript")
# the fonts the game draws with; the rest of what the builder adds stays out
FONTS = ("Arimo-Regular.ttf", "Arimo-Bold.ttf", "DroidSansCombined.ttf")


def read(path):
    with open(path, "rb") as f:
        return f.read()


def write(path, data):
    with open(path, "wb") as f:
        f.write(data)


def pack_zip(data):
    """The builder stores its archive's files unpacked; pack them, and leave out
    the fonts the game does not use."""
    old = zipfile.ZipFile(io.BytesIO(data))
    out = io.BytesIO()
    left = set(FONTS)
    with zipfile.ZipFile(out, "w", zipfile.ZIP_DEFLATED, compresslevel=9) as new:
        for name in old.namelist():
            base = os.path.basename(name)
            if base.endswith(".ttf"):
                if base not in FONTS:
                    continue
                left.discard(base)
            info = zipfile.ZipInfo(name, (2026, 1, 1, 0, 0, 0))
            info.compress_type = zipfile.ZIP_DEFLATED
            new.writestr(info, old.read(name), compresslevel=9)
    if left:
        sys.exit("make-site: the built archive has no " + ", ".join(sorted(left)))
    return out.getvalue()


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("built")
    ap.add_argument("site")
    ap.add_argument("--zip")
    a = ap.parse_args()

    names = os.listdir(a.built)
    engines = [n[:-5] for n in names if n.endswith(".wasm")]
    if len(engines) != 1 or engines[0] + ".js" not in names or "standalone.zip" not in names:
        sys.exit("make-site: %s does not hold one web standalone" % a.built)
    if os.path.isdir(a.site) and os.listdir(a.site):
        sys.exit("make-site: %s is not empty" % a.site)
    os.makedirs(a.site, exist_ok=True)

    version = re.search(r'^constant kHeVersion = "([^"]+)"', read(SOURCE).decode("ascii"), re.M).group(1)
    files = {
        "holdem-engine.js": read(os.path.join(a.built, engines[0] + ".js")),
        "holdem-engine.bin": gzip.compress(read(os.path.join(a.built, engines[0] + ".wasm")), 9, mtime=0),
        "holdem-game.bin": pack_zip(read(os.path.join(a.built, "standalone.zip"))),
    }
    stamp = hashlib.sha256()
    for name in sorted(files):
        stamp.update(files[name])
        write(os.path.join(a.site, name), files[name])

    page = read(os.path.join(HERE, "index.html")).decode("utf-8")
    for key, value in (("@STAMP@", stamp.hexdigest()[:12]),
                       ("@ENGINE_SIZE@", str(len(files["holdem-engine.bin"]))),
                       ("@GAME_SIZE@", str(len(files["holdem-game.bin"])))):
        if page.count(key) != 1:
            sys.exit("make-site: index.html should say %s once" % key)
        page = page.replace(key, value)
    write(os.path.join(a.site, "index.html"), page.encode("utf-8"))
    shutil.copyfile(os.path.join(HERE, "table.php"), os.path.join(a.site, "table.php"))
    shutil.copyfile(os.path.join(HERE, "htaccess.txt"), os.path.join(a.site, ".htaccess"))
    write(os.path.join(a.site, "README.txt"),
          read(os.path.join(HERE, "site-readme.txt")).replace(b"@VERSION@", version.encode("ascii")))

    if a.zip:
        with zipfile.ZipFile(a.zip, "w", zipfile.ZIP_DEFLATED) as z:
            for name in sorted(os.listdir(a.site)):
                if os.path.isfile(os.path.join(a.site, name)):
                    z.write(os.path.join(a.site, name), "holdem/" + name)
    size = sum(len(v) for v in files.values())
    print("make-site: holde-em %s, %.1f MB to load, in %s" % (version, size / 1e6, a.site))


if __name__ == "__main__":
    main()
