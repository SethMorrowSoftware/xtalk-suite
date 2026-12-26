#!/usr/bin/env python3
"""check-bundled-notices.py - what is INSIDE a committed library is named in
the licence files that go out with it.

WHY THIS EXISTS
---------------
Almost every licence in the suite asks one thing of whoever passes a BUILT
library on: its notice goes along. Until 2026-12-25 that rested on somebody
remembering, member by member, and a reading of every pinned source that day
found what remembering had missed: PDFium's libraries held Brotli and libyuv,
which its own licence folder leaves out; torrentxt's Windows libraries held
libdatachannel, libjuice, usrsctp and plog, which no page there named; and
thirteen members compiled a file or two carrying a notice of its own that the
project's own licence file does not have. Nothing failed, because nothing
looked.

WHAT IT CHECKS, over every library under <member>/src/code/<platform>/
---------------------------------------------------------------------
  1. MARKS. A mark is something one project's code leaves in a built library:
     a version line, an error message, a namespace. Where a library holds a
     project's mark, its member's licence files must name the project (or
     whoever that file's notice names).
  2. WRITTEN. The names a built library cannot show: the holders that single
     source files name, read from the pinned sources. Each must stay in the
     member's licence files. A pin that moves means reading its new sources
     the same way; this only keeps what was found from being lost.
  3. The tables themselves. A mark that no library holds, an EXCUSED or an
     UNMARKED row that nothing needs, a member whose libraries hold no mark
     and give no reason: each is a failure, so a mark that stopped working
     and a new member that brought none are both noticed.

A MEMBER WHOSE FIRST LIBRARIES ARE STILL TO COME joins with a row here, its
mark or its reason, before a release has built anything for it: the release
runs this gate over what it built, and a member that brought no row would
fail there, after every build. So while the package builder says that a
member waits for its libraries, its rows may wait too, a mark that no
library holds is taken for its own, and a member that brought nothing is
refused at once.

The licence files are the ones tools/build-lce-packages.py puts in the
member's package (its LICENCES table), read as that builder reads them: a
notice in a file that does not ship is not a notice.

WHAT IT DOES NOT CHECK. That the text under a name is the right one (the
members' own pin gates and a reader do that), and that a library without a
mark is free of that project: a stripped library can hide code that leaves no
text. It narrows the class; it is not a proof.

Exit status: 0 held, 1 a problem (each named), 2 nothing to read.
"""
import importlib.util
import multiprocessing
import os
import re
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
LIBRARY = re.compile(r"\.(so|dll|dylib|a|wasm)$")

# (the project, the marks any one of which shows it, what the licence files
# must then say). A mark is chosen so that no other project's library holds
# it: "brotli" alone, for one, is also a name in OpenSSL's tables.
MARKS = [
    ("Abseil", [b"N4absl"], "Abseil"),
    ("Boost", [b"boost@@", b"N5boost"], "Boost"),
    ("Box2D", [b"b2World"], "Box2D"),
    ("Box3D", [b"b3World"], "Box3D"),
    ("Brotli", [b"BrotliDecode"], "Brotli"),
    ("concurrentqueue", [b"moodycamel"], "concurrentqueue"),
    ("curl", [b"libcurl/"], "Daniel Stenberg"),
    ("dragonbox", [b"dragonbox"], "dragonbox"),
    ("DuckDB", [b"duckdb"], "DuckDB"),
    ("ENet", [b"enet_"], "Lee Salzman"),
    ("Expat", [b"reserved prefix (xml)"], "Expat"),
    ("fast_float", [b"fast_float"], "fast_float"),
    ("fast_obj", [b"fast_obj"], "Richard Knight"),
    ("fmt", [b"duckdb_fmt"], "fmt"),
    ("FreeTDS", [b"freetds"], "FreeTDS"),
    ("FreeType", [b"FreeType"], "FreeType"),
    ("fsst", [b"fsst"], "fsst"),
    ("ggml", [b"ggml_"], "The ggml authors"),
    ("HIDAPI, in SDL", [b"HIDAPI"], "Alan Ott"),
    ("Hunspell", [b"CHECKCOMPOUNDPATTERN"], "Hunspell"),
    ("ICU", [b"icudt"], "ICU"),
    ("jaro_winkler", [b"jaro_winkler"], "Max Bachmann"),
    ("jemalloc", [b"jemalloc"], "jemalloc"),
    ("Leptonica", [b"leptonica"], "Leptonica"),
    ("libdatachannel", [b"rtc::impl"], "libdatachannel"),
    ("libiconv", [b"libiconv"], "libiconv"),
    ("libjpeg-turbo", [b"JPEG library version"], "libjpeg-turbo"),
    ("libjuice", [b"libjuice"], "libjuice"),
    ("libpng", [b"libpng"], "libpng"),
    ("libsecp256k1", [b"[libsecp256k1]"], "Pieter Wuille"),
    ("libsodium", [b"LibsodiumDRG"], "Frank Denis"),
    ("libssh2", [b"libssh2"], "Sara Golemon"),
    ("libtorrent", [b"libtorrent/2"], "Arvid Norberg"),
    ("libwebp", [b"VP8L"], "libwebp"),
    ("libxlsxwriter", [b"libxlsxwriter"], "John McNamara"),
    ("libyuv", [b"libyuv"], "libyuv"),
    ("Little CMS", [b"lcms"], "Little CMS"),
    ("llama.cpp", [b"llama_"], "llama.cpp"),
    ("Mbed TLS", [b"mbedtls"], "mbedtls"),
    ("mdns", [b"_services._dns-sd"], "Mattias Jansson"),
    ("miniaudio", [b"miniaudio"], "David Reid"),
    ("minizip", [b"unzip 1."], "Gilles Vollant"),
    ("OpenBSD's Blowfish, in libssh2", [b"OxychromaticBlowfishSwatDynamite"], "Niels Provos"),
    ("OpenJPEG", [b"openjpeg"], "OpenJPEG"),
    ("openpnp-capture", [b"openpnp"], "openpnp-capture"),
    ("OpenSSL", [b"OpenSSL 3."], "OpenSSL"),
    ("Parquet", [b"parquet"], "parquet"),
    ("PDFium", [b"FPDF_"], "PDFium"),
    ("plog", [b"plog"], "Sergey Podobry"),
    ("QuickJS-ng", [b"QuickJS"], "Fabrice Bellard"),
    ("RE2", [b"duckdb_re2"], "The RE2 Authors"),
    ("RtMidi", [b"RtMidi"], "Gary P. Scavone"),
    ("SDL", [b"SDL_"], "Sam Lantinga"),
    ("skiplist", [b"skiplist"], "skiplist"),
    ("snappy", [b"snappy"], "snappy"),
    ("stb_image", [b"unknown image type"], "Sean Barrett"),
    ("Tesseract", [b"tesseract"], "Tesseract"),
    ("Thrift", [b"thrift"], "thrift"),
    ("tinyosc", [b"#bundle"], "tinyosc"),
    ("try_signal", [b"try_signal", b"N3sig"], "try_signal"),
    ("usrsctp", [b"usrsctp"], "Randall Stewart"),
    ("utf8proc", [b"utf8proc"], "utf8proc"),
    ("whisper.cpp", [b"whisper_"], "whisper.cpp"),
    ("yyjson", [b"yyjson"], "yyjson"),
    ("Zint", [b"Zint"], "Zint"),
    ("zlib", [b"incorrect header check"], "Jean-loup Gailly"),
    ("zstd", [b"Frame requires too much memory"], "Zstandard"),
    ("ZXing", [b"ZXing"], "zxing"),
]

# {(member, project): why its mark is there although the project is not}
EXCUSED = {}

# Members whose libraries hold no mark, and why.
UNMARKED = {
    "gpioxt": "lg is in the public domain and leaves no text of its own in the library",
    "serialxt": "it bundles nothing: the library is the suite's own code over each system's own serial calls",
}

# {member: names its licence files must keep}, each the holder of a file that
# is compiled in and carries a notice of its own.
WRITTEN = {
    "aixt": ["Mozilla Foundation", "Jeffrey Quesnelle", "cmp-nct", "Arm Limited", "Unicode, Inc."],
    "box3dxt": ["Alexey Tourbin", "Nicolas De Carli", "Jackson L. Allan"],
    "coinxt": ["Tomas Dzetkulic", "Luke Dashjr", "Aaron D. Gifford", "Aleksey Kravchenko", "The Monero Project",
               "Projet RNRT SAPHIR", "Daira Hopwood", "Saleem Rashid"],
    "curlxt": ["Internet Software Consortium", "Ted Unangst", "Damien Miller", "Markus Friedl",
               "Microsoft Corp.", "Simon Tatham"],
    "datachannelxt": ["Cisco Systems, Inc.", "WIDE Project", "Robert N. M. Watson", "Intel Corporation"],
    "duckdbxt": ["Salvatore Sanfilippo", "Redis Labs, Inc", "Lucent Technologies", "Yuta Mori",
                 "Tino Reichardt", "Martin Raiber", "Martin Ankerl", "salesforce.com, inc."],
    "gamepadxt": ["Adrien Descamps"],
    "jsxt": ["Marcin Kolny", "Unicode, Inc."],
    "ocrxt": ["Milner Technologies, Inc."],
    "render3dxt": ["thisistherk"],
    "sodiumxt": ["Colin Percival"],
    "spellxt": ["Kevin B. Hendricks", "Bjoern Jacke", "Unicode, Inc."],
    "torrentxt": ["Alden Torres", "Steven Siloti", "Cisco Systems, Inc.", "WIDE Project",
                  "Robert N. M. Watson", "Intel Corporation"],
    "xlsxt": ["M.E. O'Neill", "Even Rouault", "Mark Adler"],
}


def scan(path):
    """(path, the projects whose marks are in the file)."""
    with open(path, "rb") as f:
        data = f.read()
    return path, [name for name, marks, _ in MARKS if any(m in data for m in marks)]


def libraries(root):
    """{member: [its committed libraries]}."""
    found = {}
    for member in sorted(os.listdir(root)):
        code = os.path.join(root, member, "src", "code")
        if not os.path.isdir(code):
            continue
        for platform in sorted(os.listdir(code)):
            folder = os.path.join(code, platform)
            if os.path.isdir(folder):
                found.setdefault(member, []).extend(
                    os.path.join(folder, n) for n in sorted(os.listdir(folder)) if LIBRARY.search(n))
    return {m: files for m, files in found.items() if files}


def scan_all(root, workers=None):
    """{member: {project: [the libraries that hold its mark]}}, a member with
    libraries and no mark included. The committed libraries are a gigabyte,
    so they are read by as many processes as there are processors."""
    by_member = libraries(root)
    # the biggest first, so that no process is left with one at the end
    files = sorted((f for fs in by_member.values() for f in fs), key=os.path.getsize, reverse=True)
    found = {m: {} for m in by_member}
    workers = min(len(files), workers or os.cpu_count() or 1)
    if workers > 1:
        with multiprocessing.Pool(workers) as pool:
            results = list(pool.imap_unordered(scan, files))
    else:
        results = [scan(f) for f in files]
    for path, names in results:
        rel = os.path.relpath(path, root).replace(os.sep, "/")
        for name in names:
            found[rel.split("/")[0]].setdefault(name, []).append(rel)
    return found


def flat(text):
    """One line of single spaces: a name may be broken over two lines, and
    a comment's stars stand at the start of its lines."""
    return re.sub(r"\s+", " ", re.sub(r"(?m)^\s*(\*|//)+", " ", text))


def shipped(root, builder):
    """{member: its licence files' text, as the package carries them}."""
    out = {}
    for member, rows in builder.LICENCES.items():
        parts = []
        for rel, _, extract in rows:
            if rel == builder.OPENSSL:
                parts.append("OpenSSL")     # the text itself is fetched when the package is built
                continue
            with open(os.path.join(root, member, rel), "rb") as f:
                data = f.read()
            parts.append(builder.leading_comment(data, rel) if extract == "leading-comment"
                         else data.decode("utf-8", "replace"))
        out[member] = flat("\n".join(parts))
    return out


def coming(found, builder):
    """The members whose first libraries are still to come: the package
    builder's row for them waits, and none is committed."""
    waits = builder.waiting()
    return {row["member"] for row in builder.PACKAGES if row["id"] in waits} - set(found)


def judge(found, texts, marks=None, excused=None, unmarked=None, written=None, to_come=()):
    """Problems. Pure: the fixture test drives it on what it makes up.
    `to_come` is what coming() gives."""
    marks = MARKS if marks is None else marks
    excused = EXCUSED if excused is None else excused
    unmarked = UNMARKED if unmarked is None else unmarked
    written = WRITTEN if written is None else written
    say = {name: words for name, _, words in marks}
    problems, used = [], set()
    for member in sorted(found):
        if member not in texts:
            problems.append("%s: it commits libraries and tools/build-lce-packages.py's LICENCES has no row for "
                            "it, so no licence file goes out with them" % member)
            continue
        for name, where in sorted(found[member].items()):
            if say[name] in texts[member]:
                continue
            if (member, name) in excused:
                used.add((member, name))
                continue
            problems.append('%s: %s is inside %s%s, and the licence files its package ships do not say "%s"'
                            % (member, name, sorted(where)[0],
                               " and %d more" % (len(where) - 1) if len(where) > 1 else "", say[name]))
        if not found[member] and member not in unmarked:
            problems.append("%s: no mark of any project is in its libraries. Give MARKS one for what it bundles, "
                            "or UNMARKED the reason there is none" % member)
        if found[member] and member in unmarked:
            problems.append("%s: UNMARKED says its libraries hold no mark, and they hold %s"
                            % (member, ", ".join(sorted(found[member]))))
    for member, names in sorted(written.items()):
        if member not in found and member in to_come and member in texts:
            pass    # its licence files are there before its libraries are
        elif member not in found or member not in texts:
            problems.append("WRITTEN names %s, which commits no library" % member)
            continue
        for name in names:
            if name not in texts[member]:
                problems.append('%s: the licence files its package ships no longer say "%s", the holder of a file '
                                "compiled into its libraries" % (member, name))
    held = {name for by_name in found.values() for name in by_name}
    spare = [name for name, _, _ in marks if name not in held]
    if not to_come:
        for name in spare:
            problems.append("MARKS: no committed library holds the mark of %s, so it can no longer notice one"
                            % name)
    for member in sorted(to_come):
        if member not in unmarked and not spare:
            problems.append("%s: its first libraries are still to come and nothing here is ready for them, so this "
                            "gate would stop their release. Give MARKS the mark of what it bundles, or UNMARKED the "
                            "reason there is none" % member)
    for member, name in sorted(set(excused) - used):
        problems.append("EXCUSED: (%s, %s) excuses nothing" % (member, name))
    for member in sorted(set(unmarked) - set(found) - set(to_come)):
        problems.append("UNMARKED names %s, which commits no library" % member)
    return problems


def load_builder(root=ROOT):
    spec = importlib.util.spec_from_file_location("lce_builder", os.path.join(root, "tools", "build-lce-packages.py"))
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


def main():
    found = scan_all(ROOT)
    if not found:
        print("check-bundled-notices: no committed library under */src/code/")
        return 2
    builder = load_builder()
    to_come = coming(found, builder)
    problems = judge(found, shipped(ROOT, builder), to_come=to_come)
    if "-v" in sys.argv[1:]:
        for member in sorted(found):
            print("  %-14s %s" % (member, ", ".join(sorted(found[member])) or "(no mark)"))
    if problems:
        for p in problems:
            print("FAIL " + p)
        print("check-bundled-notices: FAILED (%d problems)" % len(problems))
        return 1
    print("check-bundled-notices: OK (%d libraries of %d members read; every project found in one is named in the "
          "licence files that ship with it)%s"
          % (sum(len(f) for f in libraries(ROOT).values()), len(found),
             "; still to commit a first library: " + ", ".join(sorted(to_come)) if to_come else ""))
    return 0


if __name__ == "__main__":
    sys.exit(main())
