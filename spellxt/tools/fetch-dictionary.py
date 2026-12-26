#!/usr/bin/env python3
"""fetch-dictionary.py - download dictionaries of the catalog, verified.

For a contributor and for the native lane: the real dictionaries the tests
ask (tests/smoke_test.c and tests/engine-selftest.lc, through the
environment variable SPELLXT_TEST_DICTIONARIES). A stack does the same with
spellDictionaryURL and spellDictionaryVerify; this is that, in Python.

    python3 tools/fetch-dictionary.py --into ~/dictionaries en
    python3 tools/fetch-dictionary.py --into ~/dictionaries en de fr

Each tag's files are read from src/spell_catalog.inc (the shim's own table:
the commit of github.com/wooorm/dictionaries a dictionary is taken at, each
file's size and SHA-256) and written as <folder>/<tag>/index.aff, index.dic
and license. A file is written only when it is the catalog's, byte for byte;
one that is already there and right is not downloaded again. Nothing else is
trusted: not the server's name for the file, not its length header.

Exit status: 0 every file is there and right, 1 one is not, 2 the request
could not be read (an unknown tag, no folder named).
"""
import hashlib
import importlib.util
import os
import sys
import time
import urllib.error
import urllib.request

HERE = os.path.dirname(os.path.abspath(__file__))
PARTS = (("aff", "index.aff"), ("dic", "index.dic"), ("license", "license"))
TRIES = 4


def catalog():
    """(repository, {tag: row}) from the committed table, read with the tool
    that writes it."""
    spec = importlib.util.spec_from_file_location("spx_catalog", os.path.join(HERE, "build-dictionary-catalog.py"))
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    with open(module.INC, encoding="ascii") as f:
        _, repository, rows = module.parse_inc(f.read())
    return repository, {r["tag"]: r for r in rows}


def address(repository, row, name):
    """Where a file of the catalog lives: the address spellDictionaryURL
    gives a script (tools/check-pins.py holds the two to one form)."""
    return "https://raw.githubusercontent.com/%s/%s/dictionaries/%s/%s" % (repository, row["commit"], row["tag"], name)


def verify(row, part, data):
    """None when `data` is the catalog's file, else why it is not."""
    size, digest = row[part + "_bytes"], row[part + "_sha256"]
    if not size or not digest:
        return "the catalog has no %s file for %s" % (part, row["tag"])
    if len(data) != size:
        return "%d bytes, and the catalog's is %d" % (len(data), size)
    got = hashlib.sha256(data).hexdigest()
    if got != digest:
        return "SHA-256 %s, and the catalog's is %s" % (got, digest)
    return None


def download(url):
    last = None
    for attempt in range(TRIES):
        try:
            with urllib.request.urlopen(url, timeout=60) as response:
                return response.read()
        except (urllib.error.URLError, OSError) as e:
            last = e
            time.sleep(2 ** attempt)
    raise OSError("could not download %s: %s" % (url, last))


def main(argv):
    if "--into" not in argv or argv.index("--into") + 1 >= len(argv):
        print("fetch-dictionary: name the folder: --into <folder> <tag> [<tag> ...]")
        return 2
    at = argv.index("--into")
    folder = os.path.expanduser(argv[at + 1])
    tags = argv[:at] + argv[at + 2:]
    repository, rows = catalog()
    if not tags:
        print("fetch-dictionary: name at least one tag (docs/dictionaries.md lists them)")
        return 2
    for tag in tags:
        if tag not in rows:
            print("fetch-dictionary: no dictionary tagged %r in the catalog (docs/dictionaries.md lists them)" % tag)
            return 2
    failed = 0
    for tag in tags:
        row = rows[tag]
        os.makedirs(os.path.join(folder, tag), exist_ok=True)
        for part, name in PARTS:
            if not row[part + "_bytes"]:
                print("%s/%s: none in the catalog (upstream carries no license file for it)" % (tag, name))
                continue
            path = os.path.join(folder, tag, name)
            if os.path.isfile(path):
                with open(path, "rb") as f:
                    if verify(row, part, f.read()) is None:
                        print("%s/%s: already there, and the catalog's" % (tag, name))
                        continue
            try:
                data = download(address(repository, row, name))
            except OSError as e:
                print("%s/%s: %s" % (tag, name, e))
                failed += 1
                continue
            why = verify(row, part, data)
            if why:
                print("%s/%s: REFUSED, not written - %s" % (tag, name, why))
                failed += 1
                continue
            with open(path, "wb") as f:
                f.write(data)
            print("%s/%s: %d bytes, the catalog's" % (tag, name, len(data)))
    if failed:
        print("fetch-dictionary: FAILED (%d file(s))" % failed)
        return 1
    print("fetch-dictionary: OK (%s in %s)" % (", ".join(tags), folder))
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
