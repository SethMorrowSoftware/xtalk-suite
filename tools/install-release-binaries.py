#!/usr/bin/env python3
"""
install-release-binaries.py - land a release-binaries bundle into the tree.

USAGE
    python3 tools/install-release-binaries.py <bundle-dir> [--dry-run]
    python3 tools/install-release-binaries.py --mac-floor <dylib>...
    python3 tools/install-release-binaries.py --android-check <library>...
    python3 tools/install-release-binaries.py --selftest

The bundle is what .github/workflows/release-binaries.yml publishes: one
directory laid out as

    <member>/<platform-id>/<member>.<so|dll|dylib>

(and, for a member with a COMPANION, the companion beside it: pdfxt's
`pdfium.<so|dll|dylib>`, which is not built here and is held to
pdfxt/src/pdfium.pin by SHA-256 instead of to the checks below).

WHO CALLS THIS. Both paths, and they are the same code on purpose:

  * release-binaries.yml's commit job runs it on the runner, so the checks below
    stand between a freshly built artifact and the repository;
  * you run it by hand on an unzipped bundle when the workflow was dispatched
    with commit_mode: none, or when you built something locally.

CI reusing this rather than reimplementing it is the point. A verifier that only
guards the manual path is a verifier that guards the path nobody takes.

WHAT IT CHECKS BEFORE TOUCHING ANYTHING. Every file is verified first and the
tree is only written once every check has passed, so a bad bundle cannot leave
the repository half-updated:

  * the FILENAME matches the member. The engine resolves an LCB `c:<name>>` bind
    to a file of exactly that name, so `libcoinxt.so` or `coinxt-1.0.so` is not
    a cosmetic difference - it is a library that will not load.
  * the OBJECT FORMAT and ARCHITECTURE match the platform directory, read from
    the ELF/PE/Mach-O header rather than trusted from the path. This catches the
    failure this repo has already had to design against - a cross build that
    reports the build machine's arch and files an x86 library under
    x86_64-linux - and the macOS version of it: a THIN dylib under
    `universal-mac` is REFUSED, because it loads for whoever built it and fails
    only for users on the other architecture.
  * a universal-mac dylib's MINIMUM macOS, slice by slice: no newer than 10.15
    for x86_64 and 11.0 for arm64 (MAC_FLOOR, 2026-10-09). The version a build
    targets decides which system symbols it imports, and dyld refuses a library
    whose import the running macOS lacks; a build that names no target takes
    its builder's, and every committed universal-mac dylib said 15.0 when
    measured. --mac-floor runs the same check on named files, which is how the
    mac lanes assert it where each dylib is born.
  * an <arch>-android library is ANDROID's, built the way OXT-Beyond's Android
    engine is (ANDROID_API_FLOOR and the rest, 2026-11-18): the machine its
    directory names; the NDK's note, saying API 21; nothing needed but
    Android's own system libraries (never libc++_shared.so, which an app
    would have to carry); no text relocations, which Android 6.0 and later
    refuse to load; and every segment of a 64-bit one aligned to 16 KB, which
    Android 15's 16 KB devices require. A library in a -linux directory that
    carries the NDK's note is refused the other way round: both are ELF of
    the same machine, and only the note tells an Android arm64 library from
    a Linux one. --android-check runs the same checks on named files, each
    under a directory named for its platform id, which is how
    tools/build-android.sh asserts them where each library is born.
  * for coinxt, the EXPORT SURFACE is exactly the cnx_* entry points. That check
    fails OPEN if it is skipped (a wrong export mechanism yields a WORKING
    library with 77 symbols), so it is asserted here too, not only in CI.

It then refreshes each touched member's src/code/MANIFEST.sha256 - creating one
for a member that had none, and saying so - and prints what changed. It does not
commit: in CI that is the calling job's next step, and locally it is yours.

--selftest is this file's own regression, and it lives here rather than in a
sibling tool because what it pins is THIS file's behaviour, end to end. It drives
main() over throwaway bundles - the five COMMITTED box2dxt libraries for the
accept case, synthesised headers for the refusals - and asserts what each one is
supposed to do: that a box2dxt bundle installs at all (it did not, until
2026-08-17), that an unknown member directory is still merely skipped rather than
installed, that a thin Mach-O and a wrong architecture and a wrong filename are
each REFUSED, and that both manifest legs below - refreshed and CREATED - do what
their message says, driven against a temporary ROOT so the real tree is never
written. Since 2026-09-24 it also pins the three per-library verdicts, "(new)",
"(unchanged)" and "(REPLACES the committed one)": release-binaries.yml copies
them into the release commit, the only durable record that a byte-identical
rebuild happened at all. The accept case deliberately reads the member's real committed files
instead of synthesising them, because a synthetic ELF would prove only that the
parser parses. This repo's standing lesson is that SHIPPED IS NOT RUN: a claim
that can be pinned by executing the code should not be left as a comment.
"""

import contextlib
import hashlib
import io
import os
import re
import shutil
import struct
import subprocess
import sys
import tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
# The members whose libraries this tool will land. Anything else in a bundle is
# reported as skipped, which is the right default - the bundle directory is
# whatever the workflow or a human unzipped, not a trusted manifest.
#
# BOX2DXT JOINED 2026-08-17, and when it joined the token was VERIFICATION-ONLY:
# it did not put box2dxt in a release lane, and deliberately did not pre-empt
# the decision box2dxt/CLAUDE.md then reserved for the owner, because its
# known-good Linux build ran `docker run manylinux2014` INSIDE a stock runner
# (glibc floor 2.17) while release-binaries.yml's cmake-members job used the
# `container:` shape with manylinux_2_28, so joining that matrix as-is would
# raise the member's glibc floor - a call nobody should make as a side effect
# of editing a Python tuple.
#
# THAT HAS SINCE HAPPENED, BY WORKFLOW RATHER than by this tuple: box2dxt has
# had release-binaries.yml matrix rows since 2026-08-23, release run 12
# (2026-08-27) built and committed its Linux and Windows libraries through
# this file, and D-03 was closed "resolved by events" the same day. The
# portability cost this comment predicted was real in part: that run's
# x86-linux library needs glibc 2.34 where the docker-run build needed 2.17
# (x86_64-linux still needs 2.17) - docs/OPEN-DECISIONS.md D-03 and the suite
# work plan carry it. This paragraph described the lane as reserved until
# 2026-09-24.
#
# What the token bought first, and still buys, is the hand-assembled path: a
# locally built or unzipped box2dxt bundle used to be routed to "not a native
# suite member" and then refused with "the bundle contained no installable
# library", so the only way to land those five binaries was to copy them in by
# hand - with none of the filename, object-format, architecture or fat-Mach-O
# checks below run over them, and the manifest refreshed by hand or not at all.
# That is exactly the failure mode suite rule 5 exists to prevent, which is why
# the token landed six days ahead of the YAML half (2026-08-23).
#
# CURLXT JOINED 2026-11-14 with its release-binaries.yml rows in the same
# change, and with no library committed: its first dispatch CREATES its
# src/code/MANIFEST.sha256 entries through the leg below.
#
# BOX3DXT JOINED 2026-11-20 the same way: rows in release-binaries.yml, no
# library committed, its manifest created by its first dispatch. XLSXT
# JOINED 2026-11-20 too, the same way, and AUDIOXT and RENDER3DXT.
#
# PDFXT JOINED 2026-11-20 the same way, and brought the first COMPANION (below).
# GAMEPADXT joined that day too (desktop rows only: it is not built for
# Android, docs/ANDROID.md), and BARCODEXT AND WEBPXT.
#
# OSCXT AND MIDIXT JOINED 2026-11-21 (ShowControl's OSC and MIDI) the same
# way again: rows in release-binaries.yml, no library committed. Their third,
# artnetxt, is pure LCB with no library, so it is not a native member here.
# Neither is built for Android (midixt cannot be: RtMidi's Android backend
# needs API 29 and JNI; oscxt waits on the work plan): tools/build-android.sh
# names them desktop-only, beside gamepadxt, so no release bundle carries an
# Android library of theirs.
#
# DUCKDBXT JOINED 2026-11-30 the same way: rows in release-binaries.yml, no
# library committed, its manifest created by its first dispatch. Its library
# is the largest here (DuckDB is linked in whole): about 44 MB stripped on
# x86_64 Linux, so a universal mac file is the one to watch against GitHub's
# 100 MB limit.
#
# MSSQLXT JOINED 2026-11-30 too, and brought the first BUILT companion
# (below): two files per platform, both from its own build.
#
# AIXT JOINED 2026-11-30 (llama.cpp and whisper.cpp), 64-bit desktop only:
# four rows in release-binaries.yml (x86_64 and arm64 Linux, x86_64 Windows,
# universal mac by lipo), desktop-only in tools/build-android.sh.
#
# JSXT AND LANXT JOINED 2026-12-06 the same way: rows in
# release-binaries.yml, no library committed. lanxt is desktop-only in
# tools/build-android.sh (mDNS needs a lock only Java can take there).
# GPIOXT JOINED 2026-12-06 too: six desktop rows, no library committed,
# desktop-only (an Android app has no GPIO device to open).
# CAMXT JOINED 2026-12-06 too: six desktop rows, no library committed,
# desktop-only (openpnp-capture has no Android camera code).
#
# SPELLXT JOINED 2026-12-26 (Hunspell, compiled in): six desktop rows in
# release-binaries.yml and the four Android ABIs in tools/build-android.sh.
# Its web archive is committed by hand, as every web archive is; no
# dictionary is ever installed with it (a stack downloads the ones it uses).
MEMBERS = ("sodiumxt", "torrentxt", "enetxt", "datachannelxt", "coinxt", "box2dxt",
           "curlxt", "box3dxt", "audioxt", "render3dxt", "pdfxt", "xlsxt", "gamepadxt",
           "barcodext", "webpxt", "oscxt", "midixt", "duckdbxt", "mssqlxt", "ocrxt", "aixt",
           "jsxt", "lanxt", "gpioxt", "camxt", "serialxt", "spellxt")
EXT_FOR = {"linux": "so", "win32": "dll", "mac": "dylib", "android": "so"}

# COMPANIONS (2026-11-20): a member whose library LOADS a second library from
# the folder it is itself in, where that second library is a pinned prebuilt
# the member does not build. pdfxt's shim opens `pdfium.<ext>` beside it; the
# file is PDFium's builders' own, copied unchanged from an archive that
# pdfxt/src/pdfium.pin names by SHA-256.
#
# Such a file cannot be held to the checks above, and must not be excused from
# checking either. Its floors are its builders' (PDFium's Android libraries
# say API 23, its dylib macOS 13: both would be REFUSED as a member's own
# library, rightly). What CAN be asked of it is the one thing that matters
# for a file nobody here built: that it is byte for byte the file the pin
# names for this platform. So: the companion must be present whenever the
# member's library is (the shim opens nothing without it), its SHA-256 must
# be the last column of the pin's row for the platform id, and the two land
# together or not at all. A pin with no row for the platform is a refusal.
#
#   member -> (the companion's bare name, the pin file relative to ROOT)
COMPANIONS = {"pdfxt": ("pdfium", os.path.join("pdfxt", "src", "pdfium.pin"))}

# BUILT COMPANIONS (2026-11-30): the other kind. mssqlxt's shim loads
# `freetds.<ext>` from beside itself the same way, but FreeTDS is LGPL and is
# kept out of the MIT shim for that reason, not because someone else builds
# it: the SAME build makes it (mssqlxt/CMakeLists.txt), from a pinned commit,
# for the same platforms and at the same floors. So there is no hash to hold
# it to, and no reason to excuse it from anything: it gets every check the
# member's own library gets (library_problem: format, architecture, Android's
# API, alignment and DT_NEEDED, the mac slices and floor), and the two land
# together or not at all.
#
#   member -> the companion's bare name
BUILT_COMPANIONS = {"mssqlxt": "freetds"}


def companion_pin(member, platform_id):
    """The SHA-256 the member's pin names for its companion on `platform_id`
    (the last of a row's four fields), or None when the pin is unreadable or
    has no such row. Read at call time, from ROOT as it is then."""
    try:
        with open(os.path.join(ROOT, COMPANIONS[member][1]), encoding="utf-8") as fh:
            for line in fh:
                parts = line.split("#", 1)[0].split()
                if len(parts) == 4 and parts[0] == platform_id \
                        and re.fullmatch(r"[0-9a-f]{64}", parts[3]):
                    return parts[3]
    except OSError:
        return None
    return None


def companion_problem(member, platform_id, pdir, ext):
    """(companion file name, None) when the companion beside the member's
    library in `pdir` is the pinned one, else (name, why not)."""
    name = f"{COMPANIONS[member][0]}.{ext}"
    src = os.path.join(pdir, name)
    if not os.path.isfile(src):
        return name, (f"{member}.{ext} is here without {name}: {member} loads "
                      f"{name} from beside itself and opens nothing without "
                      f"it, so the two land together or not at all")
    want = companion_pin(member, platform_id)
    if want is None:
        return name, (f"{COMPANIONS[member][1]} has no readable row for "
                      f"{platform_id}, so there is nothing to hold this file "
                      f"to - refusing a library nobody here built and no pin "
                      f"names")
    with open(src, "rb") as fh:
        have = hashlib.sha256(fh.read()).hexdigest()
    if have != want:
        return name, (f"its SHA-256 is {have}, and {COMPANIONS[member][1]} "
                      f"pins {want} for {platform_id}: not the pinned file "
                      f"(another release, another platform's, or one that was "
                      f"stripped or re-signed on the way)")
    return name, None


def platform_kind(platform_id):
    if platform_id in ANDROID_ABIS:
        return "android"
    if platform_id.endswith("-linux"):
        return "linux"
    if platform_id.endswith("-win32"):
        return "win32"
    if platform_id == "universal-mac" or platform_id.endswith("-mac"):
        return "mac"
    return None


def read_format(path):
    """(kind, arch) read from the file header, or (None, reason)."""
    with open(path, "rb") as fh:
        head = fh.read(64)
    if len(head) < 20:
        return None, "too short to be a library"
    if head[:4] == b"\x7fELF":
        cls = head[4]                      # 1 = 32-bit, 2 = 64-bit
        machine = struct.unpack_from("<H", head, 18)[0]
        arch = {0x03: "x86", 0x3E: "x86_64", 0xB7: "arm64",
                0x28: "armv7"}.get(machine, f"e_machine {machine:#x}")
        if cls == 1 and arch == "x86_64":
            arch = "x86"                   # belt and braces; should not happen
        return "linux", arch
    if head[:2] == b"MZ":
        off = struct.unpack_from("<I", head, 0x3C)[0]
        with open(path, "rb") as fh:
            fh.seek(off)
            sig = fh.read(6)
        if sig[:4] != b"PE\0\0":
            return None, "MZ header without a PE signature"
        machine = struct.unpack_from("<H", sig, 4)[0]
        arch = {0x014C: "x86", 0x8664: "x86_64", 0xAA64: "arm64"}.get(machine, f"machine {machine:#x}")
        return "win32", arch
    # Mach-O, thin (any endianness/width) or fat.
    magic = struct.unpack_from(">I", head, 0)[0]
    if magic in (0xFEEDFACE, 0xFEEDFACF, 0xCEFAEDFE, 0xCFFAEDFE):
        return "mac", "thin"
    if magic in (0xCAFEBABE, 0xBEBAFECA):
        return "mac", "universal"
    return None, "unrecognised object format"


# Mach-O CPU types, from <mach/machine.h>: CPU_ARCH_ABI64 (0x01000000) OR'd
# onto CPU_TYPE_X86 (7) and CPU_TYPE_ARM (12).
_MACHO_CPU = {0x00000007: "x86", 0x01000007: "x86_64",
              0x0000000C: "arm", 0x0100000C: "arm64"}


def fat_archs(path):
    """The architecture names inside a FAT Mach-O header, or None when the
    file is not one. A fat MAGIC alone is not a universal binary - the header
    carries a slice COUNT and per-slice cputypes, and a fat file with one
    slice (or two of the same arch) is legal and loads exactly like a thin
    one: for whoever built it, and for nobody else. Now that CI lanes emit
    these, the promise `universal-mac` makes has to be checked against the
    slice table, not the magic."""
    with open(path, "rb") as fh:
        head = fh.read(8)
        if len(head) < 8 or struct.unpack_from(">I", head, 0)[0] != 0xCAFEBABE:
            return None
        nfat = struct.unpack_from(">I", head, 4)[0]
        if not 0 < nfat <= 16:      # a real fat file has a handful of slices
            return None
        archs = []
        body = fh.read(20 * nfat)   # fat_arch: cputype,cpusubtype,offset,size,align
        if len(body) < 20 * nfat:
            return None
        for i in range(nfat):
            cputype = struct.unpack_from(">I", body, 20 * i)[0]
            archs.append(_MACHO_CPU.get(cputype, f"cputype {cputype:#x}"))
        return sorted(archs)


# THE macOS FLOOR (2026-10-09). Every Mach-O slice records the macOS it was
# built for - LC_BUILD_VERSION's `minos`, or LC_VERSION_MIN_MACOSX's `version`
# from linkers before 10.14. dyld does NOT refuse a slice for naming a newer
# macOS than the one running: dyld-1378's Loader::tooNewErrorAddendum only adds
# "built for macOS X which is newer than running OS" to a fatal "Symbol not
# found". What the version decides is what the build imports: the SDK and
# libc++ weak-import, or avoid, every symbol newer than the target and import
# the rest strongly. A clang given no target takes its SDK's, so the macos-15
# lanes built every slice for 15.0, and torrentxt's and datachannelxt's dylibs
# import ___cxa_init_primary_exception and exception_ptr's
# __from_native_exception_pointer (libc++ from macOS 15.0), enetxt's
# ___darwin_check_fd_set_overflow (macOS 11): those three cannot load on an
# older Mac (measured 2026-10-09; work plan 1.1 has the table).
#
# The version is the gate, not the import list, because the toolchain ships no
# table of when each symbol entered macOS, while the target is the one input
# the SDK's availability rules key on. release-binaries.yml now builds every
# mac lane at MACOSX_DEPLOYMENT_TARGET 10.15 and runs --mac-floor on each
# dylib where it is born; main() refuses a slice above this table too, because
# a dylib built by hand on a Mac with no target inherits that Mac's macOS.
# x86_64 floors at 10.15 because that is as low as the members go: Box2D v3.1
# calls aligned_alloc on macOS (src/core.c), which libSystem gained in 10.15.
# arm64 floors at 11.0, the first macOS on Apple Silicon; clang raises an arm64
# slice to 11.0 by itself when the target is lower.
MAC_FLOOR = {"x86_64": (10, 15, 0), "arm64": (11, 0, 0)}
_LC_VERSION_MIN_MACOSX, _LC_BUILD_VERSION = 0x24, 0x32


def _macos_version(word):
    """A Mach-O packed version (xxxx.yy.zz in one 32-bit word) as a tuple."""
    return (word >> 16, (word >> 8) & 0xFF, word & 0xFF)


def _dotted(version):
    major, minor, patch = version
    return f"{major}.{minor}" + (f".{patch}" if patch else "")


def mac_min_versions(path):
    """{arch: (major, minor, patch) or None} - the minimum macOS each 64-bit
    slice of a Mach-O declares, read from its load commands, with None for a
    slice that declares none. None for a file that is not a Mach-O this can
    walk. Thin and fat files alike, so a lane can ask before lipo too."""
    with open(path, "rb") as fh:
        data = fh.read()
    if len(data) < 8:
        return None
    slices = []
    if struct.unpack_from(">I", data, 0)[0] == 0xCAFEBABE:
        nfat = struct.unpack_from(">I", data, 4)[0]
        if not 0 < nfat <= 16 or len(data) < 8 + 20 * nfat:
            return None
        for i in range(nfat):
            cputype, _sub, offset, size, _align = struct.unpack_from(
                ">IIIII", data, 8 + 20 * i)
            slices.append((cputype, data[offset:offset + size]))
    else:
        slices.append((None, data))
    found = {}
    for cputype, body in slices:
        # 64-bit little-endian slices only: the two architectures the floor
        # names are both that, and anything else is reported unreadable.
        if len(body) < 32 or struct.unpack_from("<I", body, 0)[0] != 0xFEEDFACF:
            return None
        cpu, _sub, _ftype, ncmds, sizeofcmds = struct.unpack_from("<IIIII", body, 4)
        if cputype is not None and cputype != cpu:
            return None             # a fat table that disagrees with its slice
        arch = _MACHO_CPU.get(cpu, f"cputype {cpu:#x}")
        version, off, end = None, 32, 32 + sizeofcmds
        for _ in range(ncmds):
            if off + 8 > min(end, len(body)):
                return None
            cmd, cmdsize = struct.unpack_from("<II", body, off)
            if cmdsize < 8:
                return None
            # A build version names its platform: only macOS's (1) counts, so
            # a slice built for iOS or Mac Catalyst alone declares no macOS.
            if cmd == _LC_BUILD_VERSION and cmdsize >= 24 and \
                    struct.unpack_from("<I", body, off + 8)[0] == 1:
                version = _macos_version(struct.unpack_from("<I", body, off + 12)[0])
            elif cmd == _LC_VERSION_MIN_MACOSX and cmdsize >= 16:
                version = _macos_version(struct.unpack_from("<I", body, off + 8)[0])
            off += cmdsize
        found[arch] = version
    return found


def mac_floor_problem(path):
    """None when every slice is built for the floor's macOS or older, else
    why not."""
    versions = mac_min_versions(path)
    if not versions:
        return ("the load commands are unreadable - refusing a file this tool "
                "cannot verify")
    for arch in sorted(versions):
        version = versions[arch]
        if arch not in MAC_FLOOR:
            return f"a {arch} slice, which the macOS floor does not cover"
        if version is None:
            return (f"its {arch} slice declares no minimum macOS - refusing a "
                    f"file this tool cannot verify")
        if version > MAC_FLOOR[arch]:
            return (f"its {arch} slice is built for macOS {_dotted(version)}, "
                    f"above the suite's floor of {_dotted(MAC_FLOOR[arch])}: such "
                    f"a build may import what an older macOS lacks, and dyld "
                    f"refuses it there (torrentxt's 15.0 build needs macOS 15). "
                    f"Build with MACOSX_DEPLOYMENT_TARGET=10.15, as "
                    f"release-binaries.yml does")
    return None


def mac_floor_cli(paths):
    """--mac-floor: the check the mac lanes run on each dylib they build."""
    bad = 0
    for path in paths:
        versions = mac_min_versions(path) or {}
        shown = ", ".join(f"{a} {_dotted(v) if v else 'none'}"
                          for a, v in sorted(versions.items()))
        problem = mac_floor_problem(path)
        print(f"{'FAIL' if problem else 'ok  '}  {path}: minimum macOS "
              f"{shown or 'unreadable'}" + (f" - {problem}" if problem else ""))
        bad += bool(problem)
    return 1 if bad or not paths else 0


# ANDROID (2026-11-18). OXT-Beyond's Android builder takes an extension's
# native code from code/<arch>-android/ for these four names (its
# kAndroidArchitectures) and puts it in the app as lib<name>.so. A library
# there is an ELF like a Linux one, so the header alone cannot tell the two
# apart, and everything Android asks of a library beyond the header fails
# only on a device: at dlopen, on someone's phone. So each demand is read
# from the file here. The values are OXT-Beyond's own for its Android engine
# (its tools/ci/android_engine.py and BUILDING.md, "Building the Android
# engine"), because the libraries are loaded by that engine, into that app:
#
#   the ABI      ELF class and e_machine, per directory (ANDROID_ABIS).
#   the note     the NDK writes .note.android.ident into everything it
#                links, with the API level the build targeted. No note means
#                the file was not built with the NDK for Android at all (a
#                Linux library under an Android name); a level above the
#                floor means it may import what an older Android lacks. One
#                member has a floor of its own (ANDROID_API_FOR), and for it
#                a level BELOW that floor is refused as well.
#   needed       only libraries every Android has. libc++_shared.so is the
#                one a default NDK build asks for and no app has unless it
#                ships it; OXT-Beyond's apps do not.
#   textrel      Android 6.0 (API 23) and later refuse a library with text
#                relocations outright.
#   16 KB        Android 15 runs on devices with 16 KB pages, whose loader
#                maps nothing aligned to less, and Google Play requires it
#                of apps that target Android 15. 64-bit ABIs only: no 32-bit
#                device has 16 KB pages.
ANDROID_ABIS = {
    # platform id: (ELF class, e_machine, the arch read_format names)
    "arm64-android": (2, 0xB7, "arm64"),
    "armv7-android": (1, 0x28, "armv7"),
    "x86_64-android": (2, 0x3E, "x86_64"),
    "x86-android": (1, 0x03, "x86"),
}
ANDROID_API_FLOOR = 21
# torrentxt alone is built for API 24 (Android 7.0), and here a LOWER level is
# the defect. Built for less than 24, libtorrent learns the machine's
# addresses the Linux way, over a NETLINK_ROUTE socket (its config.hpp:
# TORRENT_USE_NETLINK), and from Android 11 an app that targets API 30 or
# later may neither bind that socket nor ask it for the links: the session
# pauses itself at birth and listens nowhere. Built for 24 or later it calls
# getifaddrs() instead, which every app may. The API 21 torrentxt libraries
# of 2026-11-18 passed every check this file had and stalled inside an app on
# Android 13 (2026-11-21), which is why the number is checked from both
# sides. tools/build-android.sh builds to the same number
# (TORRENTXT_ANDROID_API; tools/test-build-android.py compares the two).
ANDROID_API_FOR = {"torrentxt": 24}
ANDROID_PAGE_SIZE = 16384
# libz.so is one of them (a stable NDK library at every API level), and
# curlxt needs it exactly as its 64-bit Linux libraries need libz.so.1:
# libssh2's CMake links the zlib it finds beside an OpenSSL backend.
ANDROID_SYSTEM_LIBS = ("libc.so", "libm.so", "libdl.so", "liblog.so",
                       "libandroid.so", "libz.so")
_PT_LOAD, _PT_DYNAMIC, _PT_NOTE = 1, 2, 4
_DT_NULL, _DT_NEEDED, _DT_STRTAB, _DT_TEXTREL, _DT_FLAGS = 0, 1, 5, 22, 30
_DF_TEXTREL = 0x4


def elf_facts(path):
    """What Android's loader reads of an ELF, from its program headers alone
    (they are what a loader walks; section headers may be stripped): a dict
    with `cls` (1 or 2), `machine`, `aligns` (each PT_LOAD's p_align),
    `needed` (the DT_NEEDED names), `textrel`, `android_api` (the NDK note's
    API level, None without the note) and `exports` (the defined global
    dynamic symbols, None when the file keeps no section headers). None for
    a file that is not a little-endian ELF this can walk."""
    with open(path, "rb") as fh:
        image = fh.read()
    if len(image) < 52 or image[:4] != b"\x7fELF" or image[5] != 1:
        return None
    cls = image[4]
    if cls not in (1, 2):
        return None
    is32 = cls == 1

    def u16(off):
        return struct.unpack_from("<H", image, off)[0]

    def u32(off):
        return struct.unpack_from("<I", image, off)[0]

    def word(off):
        return u32(off) if is32 else struct.unpack_from("<Q", image, off)[0]

    try:
        if is32:
            e_phoff, e_shoff = word(28), word(32)
            e_phentsize, e_phnum = u16(42), u16(44)
            e_shentsize, e_shnum = u16(46), u16(48)
        else:
            e_phoff, e_shoff = word(32), word(40)
            e_phentsize, e_phnum = u16(54), u16(56)
            e_shentsize, e_shnum = u16(58), u16(60)
        loads, aligns, dynamic, notes = [], [], None, []
        for i in range(e_phnum):
            base = e_phoff + i * e_phentsize
            p_type = u32(base)
            if is32:
                p_offset, p_vaddr, p_filesz, p_align = (
                    word(base + 4), word(base + 8), word(base + 16), word(base + 28))
            else:
                p_offset, p_vaddr, p_filesz, p_align = (
                    word(base + 8), word(base + 16), word(base + 32), word(base + 48))
            if p_type == _PT_LOAD:
                loads.append((p_vaddr, p_filesz, p_offset))
                aligns.append(p_align)
            elif p_type == _PT_DYNAMIC:
                dynamic = (p_offset, p_filesz)
            elif p_type == _PT_NOTE:
                notes.append((p_offset, p_filesz))

        def to_offset(vaddr):
            for seg_vaddr, filesz, offset in loads:
                if seg_vaddr <= vaddr < seg_vaddr + filesz:
                    return offset + vaddr - seg_vaddr
            return None

        needed_offsets, strtab, textrel = [], None, False
        if dynamic:
            step = 8 if is32 else 16
            for off in range(dynamic[0], dynamic[0] + dynamic[1], step):
                tag, value = word(off), word(off + step // 2)
                if tag == _DT_NULL:
                    break
                if tag == _DT_NEEDED:
                    needed_offsets.append(value)
                elif tag == _DT_STRTAB:
                    strtab = to_offset(value)
                elif tag == _DT_TEXTREL:
                    textrel = True
                elif tag == _DT_FLAGS and value & _DF_TEXTREL:
                    textrel = True
        needed = []
        for value in needed_offsets:
            if strtab is None:
                return None
            end = image.index(b"\0", strtab + value)
            needed.append(image[strtab + value:end].decode("ascii", "replace"))

        android_api = None
        for offset, size in notes:
            off, end = offset, offset + size
            while off + 12 <= end:
                namesz, descsz, ntype = u32(off), u32(off + 4), u32(off + 8)
                name = image[off + 12:off + 12 + namesz]
                desc = off + 12 + ((namesz + 3) & ~3)
                # NT_ANDROID_TYPE_IDENT (1), owner "Android": the API level
                # is the first word of its description.
                if name == b"Android\0" and ntype == 1 and descsz >= 4:
                    android_api = u32(desc)
                off = desc + ((descsz + 3) & ~3)

        exports = None
        if e_shnum:
            exports = set()
            for i in range(e_shnum):
                base = e_shoff + i * e_shentsize
                if u32(base + 4) != 11:              # SHT_DYNSYM
                    continue
                if is32:
                    sh_offset, sh_size = word(base + 16), word(base + 20)
                    sh_link, sh_entsize = u32(base + 24), word(base + 36)
                else:
                    sh_offset, sh_size = word(base + 24), word(base + 32)
                    sh_link, sh_entsize = u32(base + 40), word(base + 56)
                link = e_shoff + sh_link * e_shentsize
                names = word(link + 16) if is32 else word(link + 24)
                for j in range(sh_size // sh_entsize if sh_entsize else 0):
                    sym = sh_offset + j * sh_entsize
                    st_name = u32(sym)
                    if is32:
                        st_info, st_shndx = image[sym + 12], u16(sym + 14)
                    else:
                        st_info, st_shndx = image[sym + 4], u16(sym + 6)
                    # Named, defined (not SHN_UNDEF), and global or weak.
                    if st_name and st_shndx and (st_info >> 4) in (1, 2):
                        end = image.index(b"\0", names + st_name)
                        exports.add(image[names + st_name:end].decode(
                            "ascii", "replace"))
    except (struct.error, ValueError):
        return None
    return {"cls": cls, "machine": u16(18), "aligns": aligns, "needed": needed,
            "textrel": textrel, "android_api": android_api, "exports": exports}


def android_api_for(member):
    """The Android API level `member`'s libraries are built for: the suite's
    floor, or the member's own (ANDROID_API_FOR)."""
    return ANDROID_API_FOR.get(member, ANDROID_API_FLOOR)


def android_problem(path, platform_id, member=None):
    """None when the library at `path` is what Android will load for
    `platform_id`, else why not. `member` decides the API level it is held
    to; with none it is held to the suite's floor."""
    cls, machine, arch = ANDROID_ABIS[platform_id]
    want_api = android_api_for(member)
    facts = elf_facts(path)
    if facts is None:
        return ("not an ELF library this tool can read - refusing a file it "
                "cannot verify")
    if (facts["cls"], facts["machine"]) != (cls, machine):
        return (f"an ELF of class {facts['cls']} and e_machine "
                f"{facts['machine']:#x}, not the {arch} one {platform_id} "
                f"names - a build for another ABI filed under this one")
    if facts["android_api"] is None:
        return ("it carries no Android note (.note.android.ident), which the "
                "NDK writes into everything it links: this is not a library "
                "built for Android (a Linux one loads nowhere on a device)")
    if facts["android_api"] > want_api and want_api == ANDROID_API_FLOOR:
        return (f"built for Android API {facts['android_api']}, above the "
                f"suite's floor of {ANDROID_API_FLOOR} (Android 5.0, what "
                f"OXT-Beyond's Android engine is built for): it may import "
                f"what an older Android lacks, and fails to load there. "
                f"Build with tools/build-android.sh")
    if facts["android_api"] > want_api:
        return (f"built for Android API {facts['android_api']}, above the "
                f"{want_api} that {member} is built for: it may import what "
                f"an Android between the two lacks, and fails to load there. "
                f"Build with tools/build-android.sh")
    if member in ANDROID_API_FOR and facts["android_api"] < want_api:
        return (f"built for Android API {facts['android_api']}, below the "
                f"{want_api} that {member} must be built for: under API "
                f"{want_api} its library reads the network over a netlink "
                f"socket that Android 11 and later refuse an app, and it "
                f"loads and then does not work (ANDROID_API_FOR, above). "
                f"Build with tools/build-android.sh")
    stray = [n for n in facts["needed"] if n not in ANDROID_SYSTEM_LIBS]
    if stray:
        return (f"it needs {', '.join(stray)}, which is not one of Android's "
                f"own system libraries ({', '.join(ANDROID_SYSTEM_LIBS)}): no "
                f"app has it unless it carries it, so the library would not "
                f"load. Link it in statically (ANDROID_STL=c++_static for "
                f"libc++_shared.so)")
    if facts["textrel"]:
        return ("it has text relocations, and Android 6.0 and later refuse "
                "to load such a library: every object in it must be built "
                "position-independent")
    if not facts["aligns"]:
        return "it has no loadable segment"
    if cls == 2 and min(facts["aligns"]) < ANDROID_PAGE_SIZE:
        return (f"a segment is aligned to {min(facts['aligns'])} bytes: a "
                f"64-bit Android library must be aligned to "
                f"{ANDROID_PAGE_SIZE} (16 KB), or Android 15's 16 KB devices "
                f"do not load it. Link with -Wl,-z,max-page-size=16384 (the "
                f"pinned NDK's default)")
    return None


def android_check_cli(paths):
    """--android-check: the checks tools/build-android.sh runs on each
    library it builds. The platform id is the name of the file's directory,
    as in the tree and in a bundle."""
    bad = 0
    for path in paths:
        platform_id = os.path.basename(os.path.dirname(os.path.abspath(path)))
        if platform_id not in ANDROID_ABIS:
            print(f"FAIL  {path}: its directory, {platform_id!r}, is not an "
                  f"Android platform id ({', '.join(sorted(ANDROID_ABIS))})")
            bad += 1
            continue
        # The member is the file's name: <member>.so is the bind token, the
        # one name the tree and a bundle ever give a member's library.
        member = os.path.splitext(os.path.basename(path))[0]
        problem = android_problem(path, platform_id, member)
        facts = elf_facts(path) or {}
        shown = (f"API {facts.get('android_api')}, needs "
                 f"{', '.join(facts.get('needed') or []) or 'nothing'}, "
                 f"aligned to {min(facts.get('aligns') or [0])}")
        print(f"{'FAIL' if problem else 'ok  '}  {path}: "
              + (problem if problem else shown))
        bad += bool(problem)
    return 1 if bad or not paths else 0


def coinxt_exports(path):
    """The cnx_-filtered export list of an ELF, or None when unreadable here."""
    try:
        out = subprocess.run(["nm", "-D", "--defined-only", path],
                             capture_output=True, text=True, check=True).stdout
    except (OSError, subprocess.CalledProcessError):
        return None
    return {ln.split()[-1] for ln in out.splitlines() if ln.split()}


def library_problem(member, platform_id, kind, src, want, skipped):
    """Why the library `src` (named `want`, for `member` on `platform_id`)
    may not be installed, as one problem line, or None when it may. The
    checks every member's own library gets; a BUILT companion (below) gets
    them too, since it comes out of the same build."""
    got_kind, got_arch = read_format(src)
    if got_kind is None:
        return (f"{member}/{platform_id}/{want}: {got_arch}")
    if kind == "android":
        # An ELF either way, so the object format cannot refuse a
        # Linux library here; android_problem reads what can.
        if got_kind != "linux":
            return (
                f"{member}/{platform_id}/{want}: it is a {got_kind} "
                f"library in an Android directory")
        why = android_problem(src, platform_id, member)
        if why:
            return (f"{member}/{platform_id}/{want}: {why}")
        if member == "coinxt":
            # The same fail-open check as the Linux libraries get
            # below, read from the file itself: the build machine's
            # nm does not read an ARM library.
            exports = (elf_facts(src) or {}).get("exports")
            if exports is None:
                return (
                    f"coinxt/{platform_id}/{want}: no section headers, "
                    f"so its export surface cannot be read - refusing "
                    f"a file this tool cannot verify")
            extra = {e for e in exports if not e.startswith("cnx_")}
            if extra:
                return (
                    f"coinxt/{platform_id}/{want}: exports {len(extra)} symbol(s) "
                    f"outside the cnx_ surface, e.g. {sorted(extra)[:5]} - built "
                    f"without src/coinxt.map")
        return None
    if got_kind != kind:
        return (
            f"{member}/{platform_id}/{want}: it is a {got_kind} library "
            f"in a {kind} directory")
    # The arch half, from the header rather than the path.
    if kind in ("linux", "win32"):
        want_arch = platform_id.rsplit("-", 1)[0]
        if got_arch != want_arch:
            return (
                f"{member}/{platform_id}/{want}: built for {got_arch}, not "
                f"{want_arch} - a cross build that reported the build "
                f"machine's arch would look exactly like this")
        # An Android library is an ELF of the same machine, and the
        # NDK's note is the one thing that tells it from a Linux one
        # (2026-11-18): filed under arm64-linux it would pass the two
        # checks above and load on no Linux at all.
        if kind == "linux" and \
                (elf_facts(src) or {}).get("android_api") is not None:
            return (
                f"{member}/{platform_id}/{want}: it carries the NDK's "
                f"Android note - an Android library filed under a "
                f"Linux platform, where it cannot load (its libc is "
                f"Android's)")
    elif got_arch == "thin":
        # A REFUSAL, not a note. `universal-mac` is a promise about the
        # file, and a thin dylib breaks it in the worst way available:
        # it loads perfectly on the machine that built it and fails only
        # for users on the other architecture. This is not hypothetical -
        # macos-15 runners are arm64-only, so the OBVIOUS CI lane builds
        # exactly this, and committing one would have replaced
        # sodiumxt's genuine 2-architecture dylib with an arm64-only
        # file. (Until 2026-08-23 release-binaries.yml had no macOS
        # lanes for that reason; its mac lanes now build BOTH slices via
        # CMAKE_OSX_ARCHITECTURES / multi-arch CC and assert `lipo
        # -archs` at birth, and this check plus the slice check below
        # are what stop a hand-assembled bundle - or a regressed lane -
        # from landing anything less.) Build each slice and
        # `lipo -create` them.
        return (
            f"{member}/{platform_id}/{want}: a THIN Mach-O, but "
            f"{platform_id} promises a universal binary - it would load "
            f"for whoever built it and fail for everyone on the other "
            f"architecture. lipo the two slices together first")
    elif got_arch == "universal":
        # The fat MAGIC is not the promise; the slice table is. A fat
        # container carrying one slice - or two of the same arch - is
        # legal Mach-O and fails users exactly like the thin case above.
        archs = fat_archs(src)
        if archs is None:
            return (
                f"{member}/{platform_id}/{want}: fat Mach-O magic but "
                f"the slice table is unreadable - refusing a file this "
                f"tool cannot verify")
        if not {"x86_64", "arm64"} <= set(archs):
            return (
                f"{member}/{platform_id}/{want}: a fat Mach-O carrying "
                f"only {'+'.join(archs)} - universal-mac promises BOTH "
                f"x86_64 and arm64 slices")
        # Both slices present is half the promise; loading on the Macs
        # people have is the other half (MAC_FLOOR above).
        floor = mac_floor_problem(src)
        if floor:
            return (f"{member}/{platform_id}/{want}: {floor}")

    if member == "coinxt" and kind == "linux":
        exports = coinxt_exports(src)
        if exports is None:
            skipped.append(f"coinxt/{platform_id}: export check (nm unavailable)")
        else:
            extra = {e for e in exports if not e.startswith("cnx_")}
            if extra:
                return (
                    f"coinxt/{platform_id}/{want}: exports {len(extra)} symbol(s) "
                    f"outside the cnx_ surface, e.g. {sorted(extra)[:5]} - built "
                    f"without src/coinxt.map")

    return None


def main(argv):
    if len(argv) < 2:
        sys.exit(__doc__.strip())
    bundle = os.path.abspath(argv[1])
    dry = "--dry-run" in argv[2:]
    if not os.path.isdir(bundle):
        sys.exit(f"install-release-binaries: {bundle} is not a directory")

    plan, problems, skipped = [], [], []

    def queue(member, platform_id, pdir, src, dst):
        """Plan a verified library, and with it the member's companion, held
        to its pin: both are planned or neither is."""
        if member in BUILT_COMPANIONS:
            kind = platform_kind(platform_id)
            name = f"{BUILT_COMPANIONS[member]}.{EXT_FOR[kind]}"
            csrc = os.path.join(pdir, name)
            if not os.path.isfile(csrc):
                problems.append(
                    f"{member}/{platform_id}/{name}: {member}.{EXT_FOR[kind]} is "
                    f"here without {name}: {member} loads {name} from beside "
                    f"itself and opens nothing without it, so the two land "
                    f"together or not at all")
                return
            why = library_problem(member, platform_id, kind, csrc, name, skipped)
            if why:
                problems.append(why)
                return
            plan.append((member, platform_id, src, dst))
            plan.append((member, platform_id, csrc, os.path.join(os.path.dirname(dst), name)))
            return
        if member in COMPANIONS:
            ext = EXT_FOR[platform_kind(platform_id)]
            name, why = companion_problem(member, platform_id, pdir, ext)
            if why:
                problems.append(f"{member}/{platform_id}/{name}: {why}")
                return
            plan.append((member, platform_id, src, dst))
            plan.append((member, platform_id, os.path.join(pdir, name),
                         os.path.join(os.path.dirname(dst), name)))
            return
        plan.append((member, platform_id, src, dst))

    for member in sorted(os.listdir(bundle)):
        mdir = os.path.join(bundle, member)
        if not os.path.isdir(mdir):
            continue
        if member not in MEMBERS:
            skipped.append(f"{member}/ (not a native suite member)")
            continue
        for platform_id in sorted(os.listdir(mdir)):
            pdir = os.path.join(mdir, platform_id)
            if not os.path.isdir(pdir):
                continue
            kind = platform_kind(platform_id)
            if kind is None:
                problems.append(f"{member}/{platform_id}: unknown platform id")
                continue
            want = f"{member}.{EXT_FOR[kind]}"
            src = os.path.join(pdir, want)
            if not os.path.exists(src):
                have = [f for f in os.listdir(pdir) if not f.endswith(".md")]
                problems.append(
                    f"{member}/{platform_id}: expected {want}, found {have or 'nothing'} "
                    f"- the engine resolves the bind token to that exact name")
                continue

            why = library_problem(member, platform_id, kind, src, want, skipped)
            if why:
                problems.append(why)
                continue
            dst = os.path.join(ROOT, member, "src", "code", platform_id, want)
            queue(member, platform_id, pdir, src, dst)

    for s in skipped:
        print(f"  note: {s}")
    if problems:
        print("\ninstall-release-binaries: REFUSING to install; nothing was written.")
        for p in problems:
            print(f"  {p}")
        return 1
    if not plan:
        print("install-release-binaries: the bundle contained no installable library")
        return 1

    print(f"\n{len(plan)} librar{'y' if len(plan) == 1 else 'ies'} verified:")
    for member, platform_id, src, dst in plan:
        old = ""
        if os.path.exists(dst):
            with open(dst, "rb") as fh:
                a = hashlib.sha256(fh.read()).hexdigest()
            with open(src, "rb") as fh:
                b = hashlib.sha256(fh.read()).hexdigest()
            old = "  (unchanged)" if a == b else "  (REPLACES the committed one)"
        else:
            old = "  (new)"
        print(f"  {member}/{platform_id}/{os.path.basename(dst)}{old}")

    if dry:
        print("\n--dry-run: nothing written.")
        return 0

    touched = set()
    for member, _platform_id, src, dst in plan:
        os.makedirs(os.path.dirname(dst), exist_ok=True)
        shutil.copy2(src, dst)
        touched.add(member)

    # Refresh each touched member's manifest over EVERY library it has, not just
    # the ones in this bundle: the manifest is a statement about the directory.
    #
    # Members that have never had one GET one, and that is called out rather than
    # done quietly: tools/build-all.sh picks a MANIFEST.sha256 up automatically
    # and verifies it from then on, so creating one changes what the gate set
    # covers. That is an improvement, but a change in gate coverage belongs in the
    # output and in the diff you review rather than turning up later as a mystery
    # file.
    #
    # CORRECTED 2026-08-17. The line here used to say "only sodiumxt and coinxt
    # ship a src/code manifest today". Measured against the tree: ALL SIX members
    # that have a src/code carry one - sodiumxt, torrentxt, enetxt, datachannelxt,
    # coinxt, and box2dxt (whose manifest landed with its 2026-08-14 fold) - which
    # is exactly the set MEMBERS names. So the CREATED leg cannot fire on today's
    # tree, and the comment was inviting a reader to reason from a false premise
    # about which members are protected.
    #
    # The leg is KEPT rather than deleted, for two reasons. This tool creates the
    # destination directory too (os.makedirs above), so it is the path by which a
    # member's FIRST binaries arrive, and it is the only place that would notice.
    # And MEMBERS grows - box2dxt was added to it the same day this comment was
    # corrected - so "no member lacks a manifest" is a fact about today's tuple,
    # not an invariant. Deleting the leg would mean the next member to join lands
    # binaries with no integrity coverage and no notice that the gate set just
    # changed shape. It is not dead-by-neglect either: --selftest drives both legs
    # against a throwaway ROOT, so the branch is EXECUTED on every gate run rather
    # than asserted to work - which is the distinction that made the sentence above
    # wrong for as long as it was.
    for member in sorted(touched):
        code = os.path.join(ROOT, member, "src", "code")
        existed = os.path.exists(os.path.join(code, "MANIFEST.sha256"))
        lines = []
        for dirpath, _dirnames, filenames in os.walk(code):
            for fn in sorted(filenames):
                if fn == "MANIFEST.sha256" or fn.endswith(".md"):
                    continue
                full = os.path.join(dirpath, fn)
                rel = os.path.relpath(full, code)
                with open(full, "rb") as fh:
                    lines.append(f"{hashlib.sha256(fh.read()).hexdigest()}  {rel}")
        with open(os.path.join(code, "MANIFEST.sha256"), "w", encoding="utf-8") as fh:
            fh.write("\n".join(sorted(lines, key=lambda l: l.split("  ", 1)[1])) + "\n")
        verb = "refreshed" if existed else "CREATED (new integrity coverage for this member)"
        print(f"  {verb} {member}/src/code/MANIFEST.sha256 ({len(lines)} file(s))")

    print("\nInstalled. Review with `git status` / `git diff --stat`, run "
          "`tools/build-all.sh --gates`, then commit deliberately (suite rule 5).")
    return 0


# --------------------------------------------------------------------------
# --selftest
# --------------------------------------------------------------------------
# Header synthesisers. Each writes the exact prefix read_format() reads and not
# one byte more - these are fixtures for the FORMAT checks, not loadable
# libraries, and pretending otherwise would only invite someone to try one.

def _bytes_elf(elf_class, e_machine):
    """A 64-byte ELF header. elf_class: 1 = 32-bit, 2 = 64-bit."""
    head = bytearray(64)
    head[0:4] = b"\x7fELF"
    head[4] = elf_class
    struct.pack_into("<H", head, 18, e_machine)
    return bytes(head)


def _bytes_android_elf(elf_class, e_machine, api=21, align=16384,
                       needed=("libc.so", "libm.so", "libdl.so"),
                       textrel=None, note=True):
    """An ELF with what android_problem() reads and nothing else: one PT_LOAD
    over the whole file (p_align `align`), a PT_DYNAMIC naming `needed` (and
    a text-relocation mark when `textrel` is "tag", DT_TEXTREL, or "flag",
    DF_TEXTREL in DT_FLAGS), and a PT_NOTE with the NDK's ident note at
    `api` (left out with note=False). No section headers and no code: like
    the header synthesisers above, a fixture for the checks, not a library."""
    is32 = elf_class == 1
    ehsize, phsize = (52, 32) if is32 else (64, 56)
    word = "<I" if is32 else "<Q"
    wsize = 4 if is32 else 8

    strtab = b"\0"
    names = []
    for name in needed:
        names.append(len(strtab))
        strtab += name.encode("ascii") + b"\0"
    strtab += b"\0" * (-len(strtab) % 8)

    strtab_off = ehsize + 3 * phsize
    dyn_off = strtab_off + len(strtab)
    entries = [(_DT_NEEDED, off) for off in names]
    entries.append((_DT_STRTAB, strtab_off))        # vaddr == offset here
    if textrel == "tag":
        entries.append((_DT_TEXTREL, 0))
    elif textrel == "flag":
        entries.append((_DT_FLAGS, _DF_TEXTREL))
    entries.append((_DT_NULL, 0))
    dynamic = b"".join(struct.pack(word, tag) + struct.pack(word, value)
                       for tag, value in entries)
    note_off = dyn_off + len(dynamic)
    # namesz 8 ("Android\0"), descsz 4, type 1 (NT_ANDROID_TYPE_IDENT).
    note_bytes = (struct.pack("<III", 8, 4, 1) + b"Android\0"
                  + struct.pack("<I", api)) if note else b""
    total = note_off + len(note_bytes)

    def phdr(p_type, offset, size, p_align):
        if is32:
            return struct.pack("<IIIIIIII", p_type, offset, offset, offset,
                               size, size, 4, p_align)
        return struct.pack("<IIQQQQQQ", p_type, 4, offset, offset, offset,
                           size, size, p_align)

    head = bytearray(ehsize)
    head[0:4] = b"\x7fELF"
    head[4], head[5], head[6] = elf_class, 1, 1
    struct.pack_into("<HH", head, 16, 3, e_machine)          # ET_DYN
    struct.pack_into(word, head, 28 if is32 else 32, ehsize)  # e_phoff
    struct.pack_into("<HHH", head, 40 if is32 else 52, ehsize, phsize, 3)
    return (bytes(head)
            + phdr(_PT_LOAD, 0, total, align)
            + phdr(_PT_DYNAMIC, dyn_off, len(dynamic), wsize)
            + phdr(_PT_NOTE, note_off, len(note_bytes), 4)
            + strtab + dynamic + note_bytes)


def _bytes_pe(machine):
    """An MZ stub whose e_lfanew points at a PE signature and machine word."""
    head = bytearray(0x46)
    head[0:2] = b"MZ"
    struct.pack_into("<I", head, 0x3C, 0x40)
    head[0x40:0x44] = b"PE\0\0"
    struct.pack_into("<H", head, 0x44, machine)
    return bytes(head)


def _bytes_thin_macho():
    """A 64-bit little-endian THIN Mach-O magic - byte for byte what an
    arm64-only macos runner emits, and what universal-mac must refuse."""
    return b"\xcf\xfa\xed\xfe" + bytes(60)


def _bytes_fat_macho(cputypes):
    """A FAT Mach-O header with the given cputype list - the slice TABLE is
    what universal-mac actually promises, so the fixtures must be able to
    spell both the honest two-arch case and the one-slice container that
    carries the fat magic while breaking the promise."""
    head = bytearray(struct.pack(">II", 0xCAFEBABE, len(cputypes)))
    for cpu in cputypes:
        head += struct.pack(">IIIII", cpu, 0, 0, 0, 0)
    return bytes(head)


def _bytes_fat_macho_slices(slices):
    """A FAT Mach-O whose slices are real enough to walk: a 64-bit header and
    one load command each. slices = [(cputype, command, (major, minor, patch))]
    with command "build" (LC_BUILD_VERSION), "ios" (LC_BUILD_VERSION for
    platform 2, iOS), "min" (LC_VERSION_MIN_MACOSX) or None (an LC_UUID in its
    place, so the slice declares no minimum macOS).
    The sdk word beside each version is the BUILDER's, 15.5, as a macos-15
    lane writes it at any target: equal to the version it would let a reader
    that takes the sdk word for the minimum pass every case (a mutant once
    did)."""
    sdk = (15 << 16) | (5 << 8)
    bodies = []
    for cpu, command, version in slices:
        packed = 0
        if version:
            packed = (version[0] << 16) | (version[1] << 8) | version[2]
        if command in ("build", "ios"):  # cmd, cmdsize, platform, minos, sdk, ntools
            lc = struct.pack("<IIIIII", _LC_BUILD_VERSION, 24,
                             1 if command == "build" else 2, packed, sdk, 0)
        elif command == "min":     # cmd, cmdsize, version, sdk
            lc = struct.pack("<IIII", _LC_VERSION_MIN_MACOSX, 16, packed, sdk)
        else:                      # LC_UUID: a command that names no version
            lc = struct.pack("<II", 0x1B, 24) + bytes(16)
        # magic, cputype, cpusubtype, filetype (MH_DYLIB), ncmds, sizeofcmds,
        # flags, reserved
        bodies.append(struct.pack("<IIIIIIII", 0xFEEDFACF, cpu, 0, 6, 1,
                                  len(lc), 0, 0) + lc)
    head = bytearray(struct.pack(">II", 0xCAFEBABE, len(slices)))
    offset, tail = 4096, b""
    for (cpu, _command, _version), body in zip(slices, bodies):
        head += struct.pack(">IIIII", cpu, 0, offset, len(body), 12)
        tail += body + bytes(4096 - len(body))
        offset += 4096
    return bytes(head) + bytes(4096 - len(head)) + tail


def _put(path, data):
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, "wb") as fh:
        fh.write(data)


def _capture(args):
    """main() over argv, stdout captured -> (rc, text). The gate drives the
    real entry point rather than the helpers underneath it, because the bug it
    exists to catch - a member missing from MEMBERS - lives in the routing, and
    every helper below is perfectly happy without it."""
    buf = io.StringIO()
    try:
        with contextlib.redirect_stdout(buf):
            rc = main(["install-release-binaries.py"] + args)
    except Exception as exc:  # noqa: BLE001 - deliberately everything
        # A traceback out of main() is a FAILURE of the check that is running,
        # not a crash of the gate. Reporting it as one keeps the remaining
        # checks running and names the fixture that caused it - measured while
        # mutation-testing this gate: deleting the "expected <member>.<ext>"
        # existence check makes read_format() raise FileNotFoundError, which
        # ended the whole run with a bare traceback and no indication of which
        # bundle it came from. 99 is returned so that every rc assertion here
        # (which expects 0 or 1) fails rather than accidentally matching.
        return 99, buf.getvalue() + f"\n[raised] {type(exc).__name__}: {exc}"
    return rc, buf.getvalue()


def selftest():
    global ROOT
    failures = []
    tmp = tempfile.mkdtemp(prefix="install-release-selftest-")

    def check(name, ok, detail=""):
        print(f"  {'ok  ' if ok else 'FAIL'}  {name}")
        if not ok:
            failures.append(f"{name}\n        got: {detail}")

    try:
        # 1. THE ACCEPT CASE, over the member's REAL committed libraries. This is
        #    the box2dxt claim in executable form: before box2dxt was in MEMBERS
        #    this exact bundle printed one skip note and returned 1.
        #
        #    The expected count is READ FROM THE TREE rather than written down as
        #    5 (which is what it was on 2026-08-17: four ELF/PE targets plus the
        #    fat universal-mac dylib). A hard 5 would redden this gate the day
        #    box2dxt gains an arm64-linux target - a good change - and a gate that
        #    goes red for good changes is a gate somebody deletes. The property
        #    worth pinning is "EVERY committed library of this member passes every
        #    check in this file", which survives the platform set moving.
        code = os.path.join(ROOT, "box2dxt", "src", "code")
        bundle = os.path.join(tmp, "bundle")
        staged = 0
        # A committed mac dylib built before the macOS floor (2026-10-09) is
        # held OUT of the accept bundle and must be refused for the floor
        # instead (part 2's first check): the floor is a refusal, so a file
        # that misses it cannot be an accept case. A dispatch that rebuilds it
        # at the floor puts it back in this bundle with no edit here.
        pre_floor = []
        for platform_id in sorted(os.listdir(code)):
            pdir = os.path.join(code, platform_id)
            if not os.path.isdir(pdir):
                continue
            # The web archive (wasm32-emscripten, EXPERIMENTAL, 2026-10-21) is
            # built outside release-binaries.yml and never reaches this
            # installer, which refuses its platform id like any other it does
            # not know; the refresh below keeps its MANIFEST line, since it
            # hashes every committed file
            if platform_kind(platform_id) is None:
                print(f"  note: box2dxt/{platform_id}/ is not a platform this "
                      f"installer installs; held out of the accept bundle")
                continue
            for fn in sorted(f for f in os.listdir(pdir) if not f.endswith(".md")):
                if platform_kind(platform_id) == "mac" and \
                        mac_floor_problem(os.path.join(pdir, fn)):
                    pre_floor.append((platform_id, fn))
                    continue
                _put(os.path.join(bundle, "box2dxt", platform_id, fn), b"")
                shutil.copy2(os.path.join(pdir, fn),
                             os.path.join(bundle, "box2dxt", platform_id, fn))
                staged += 1
        check("box2dxt ships committed libraries to verify (suite rule 5)",
              staged > 0, staged)

        rc, out = _capture([bundle, "--dry-run"])
        check("a box2dxt bundle is accepted (rc 0)", rc == 0, out)
        check(f"  ...with all {staged} libraries verified",
              f"{staged} libraries verified" in out, out)
        check("  ...and NOT routed to 'not a native suite member'",
              "not a native suite member" not in out, out)
        check("  ...writing nothing under --dry-run",
              "--dry-run: nothing written." in out, out)
        # Positively, not just by the absence of a complaint: the committed dylib
        # really is fat, so the accept above is not the thin-Mach-O leg passing by
        # accident on a file it should have refused.
        dylib = os.path.join(code, "universal-mac", "box2dxt.dylib")
        check("the committed universal-mac dylib reads as a FAT Mach-O",
              read_format(dylib) == ("mac", "universal"), read_format(dylib))

        # 2. THE REFUSALS. Each one proves a leg of the accept case is live rather
        #    than vacuous - a checker that says yes to everything would pass 1.
        _put(os.path.join(tmp, "thin", "box2dxt", "universal-mac", "box2dxt.dylib"),
             _bytes_thin_macho())
        rc, out = _capture([os.path.join(tmp, "thin"), "--dry-run"])
        check("a THIN Mach-O under universal-mac is REFUSED",
              rc == 1 and "THIN Mach-O" in out, out)

        # The fat magic alone must not be enough: a one-slice fat container is
        # legal Mach-O and fails users exactly like the thin case. This is the
        # shape a mac CI lane regresses to if its CMAKE_OSX_ARCHITECTURES flag
        # is dropped and someone "fixes" the thin refusal by wrapping the lone
        # slice in a fat header.
        _put(os.path.join(tmp, "oneslice", "box2dxt", "universal-mac",
                          "box2dxt.dylib"), _bytes_fat_macho([0x0100000C]))
        rc, out = _capture([os.path.join(tmp, "oneslice"), "--dry-run"])
        check("a fat Mach-O carrying ONLY arm64 is REFUSED",
              rc == 1 and "carrying only arm64" in out, out)
        check("  ...and the real committed dylib carries both slices",
              fat_archs(dylib) is not None
              and {"x86_64", "arm64"} <= set(fat_archs(dylib)),
              fat_archs(dylib))

        # THE macOS FLOOR (2026-10-09). First on the committed dylib, a real
        # linker-made file, so the reader is proven on what a lane emits and
        # not only on the synthetic slices below. Built before the floor, it
        # must be REFUSED for it; rebuilt at the floor, it is in the accept
        # bundle above and must read as meeting it.
        if pre_floor:
            for platform_id, fn in pre_floor:
                src = os.path.join(code, platform_id, fn)
                _put(os.path.join(tmp, "prefloor", "box2dxt", platform_id, fn), b"")
                shutil.copy2(src, os.path.join(tmp, "prefloor", "box2dxt",
                                               platform_id, fn))
                versions = mac_min_versions(src) or {}
                print(f"  note: the committed box2dxt/{platform_id}/{fn} "
                      f"is built for macOS "
                      + ", ".join(f"{_dotted(v) if v else 'none'} ({a})"
                                  for a, v in sorted(versions.items()))
                      + " - built before the floor; a release-binaries "
                        "dispatch rebuilds it at the floor")
            rc, out = _capture([os.path.join(tmp, "prefloor"), "--dry-run"])
            check("the committed pre-floor dylib is REFUSED for the macOS floor",
                  rc == 1 and "is built for macOS" in out
                  and "above the suite's floor" in out, out)
        else:
            check("the committed universal-mac dylib meets the macOS floor",
                  mac_floor_problem(dylib) is None, mac_min_versions(dylib))

        def floor_case(name, slices):
            path = os.path.join(tmp, name, "box2dxt", "universal-mac",
                                "box2dxt.dylib")
            _put(path, _bytes_fat_macho_slices(slices))
            return path, _capture([os.path.join(tmp, name), "--dry-run"])

        x64, a64 = 0x01000007, 0x0100000C
        _p, (rc, out) = floor_case("floor15", [(x64, "build", (15, 0, 0)),
                                               (a64, "build", (15, 0, 0))])
        check("a universal dylib built for macOS 15.0 (the committed shape) "
              "is REFUSED", rc == 1 and "built for macOS 15.0" in out, out)
        good, (rc, out) = floor_case("floorok", [(x64, "build", (10, 15, 0)),
                                                 (a64, "build", (11, 0, 0))])
        check("one at the floor (x86_64 10.15, arm64 11.0) is accepted",
              rc == 0 and "1 library verified" in out, out)
        _p, (rc, out) = floor_case("floormin", [(x64, "min", (10, 9, 0)),
                                                (a64, "build", (11, 0, 0))])
        check("  ...and an older linker's LC_VERSION_MIN_MACOSX (10.9) is read",
              rc == 0 and "1 library verified" in out, out)
        _p, (rc, out) = floor_case("floorarm", [(x64, "build", (10, 15, 0)),
                                                (a64, "build", (12, 0, 0))])
        check("the floor is PER SLICE: arm64 at 12.0 is REFUSED beside a "
              "good x86_64", rc == 1 and "its arm64 slice is built for macOS 12.0"
              in out, out)
        _p, (rc, out) = floor_case("floornone", [(x64, "build", (10, 15, 0)),
                                                 (a64, None, None)])
        check("a slice that declares no minimum macOS is REFUSED",
              rc == 1 and "declares no minimum macOS" in out, out)
        _p, (rc, out) = floor_case("floorios", [(x64, "build", (10, 15, 0)),
                                                (a64, "ios", (11, 0, 0))])
        check("  ...and so is one whose only build version is iOS's",
              rc == 1 and "its arm64 slice declares no minimum macOS" in out, out)
        # --mac-floor, the lanes' copy of the same check: its exit status is
        # what fails a lane, so pin both answers and the empty call.
        for want, paths, label in (
                (0, [good], "--mac-floor passes a dylib at the floor"),
                (1, [os.path.join(tmp, "floor15", "box2dxt", "universal-mac",
                                  "box2dxt.dylib")],
                 "--mac-floor fails a 15.0 dylib"),
                (1, [], "--mac-floor fails when given no file")):
            buf = io.StringIO()
            with contextlib.redirect_stdout(buf):
                rc = mac_floor_cli(paths)
            check(label, rc == want, buf.getvalue())

        _put(os.path.join(tmp, "arch", "box2dxt", "x86-linux", "box2dxt.so"),
             _bytes_elf(2, 0x3E))
        rc, out = _capture([os.path.join(tmp, "arch"), "--dry-run"])
        check("an x86_64 ELF filed under x86-linux is REFUSED",
              rc == 1 and "built for x86_64, not x86" in out, out)

        _put(os.path.join(tmp, "pe", "box2dxt", "x86_64-win32", "box2dxt.dll"),
             _bytes_pe(0x014C))
        rc, out = _capture([os.path.join(tmp, "pe"), "--dry-run"])
        check("an x86 PE filed under x86_64-win32 is REFUSED",
              rc == 1 and "built for x86, not x86_64" in out, out)

        _put(os.path.join(tmp, "name", "box2dxt", "x86_64-linux", "libbox2dxt.so"),
             _bytes_elf(2, 0x3E))
        rc, out = _capture([os.path.join(tmp, "name"), "--dry-run"])
        check("a mis-named library is REFUSED (the bind token is a filename)",
              rc == 1 and "expected box2dxt.so" in out, out)

        # 2b. ANDROID (2026-11-18). An Android library is an ELF like a Linux
        #     one, so every refusal below is of something the object-format
        #     and architecture checks above would have passed. Each fixture
        #     differs from the accepted one in exactly the property named.
        def android_case(name, platform_id, data, member="box2dxt"):
            path = os.path.join(tmp, name, member, platform_id, f"{member}.so")
            _put(path, data)
            return path, _capture([os.path.join(tmp, name), "--dry-run"])

        made = {}
        for platform_id, (cls, machine, _arch) in sorted(ANDROID_ABIS.items()):
            # 4096 on the 32-bit ABIs: what the NDK gives them, and what they
            # may keep (no 32-bit device has 16 KB pages).
            data = _bytes_android_elf(cls, machine,
                                      align=16384 if cls == 2 else 4096)
            made[platform_id], (rc, out) = android_case(
                "android-" + platform_id, platform_id, data)
            check(f"an Android library for {platform_id} is accepted",
                  rc == 0 and "1 library verified" in out, out)
        facts = elf_facts(made["arm64-android"])
        check("  ...read as API 21, needing bionic's three, aligned to 16 KB",
              facts is not None and facts["android_api"] == 21
              and facts["needed"] == ["libc.so", "libm.so", "libdl.so"]
              and facts["aligns"] == [16384] and not facts["textrel"], facts)

        _p, (rc, out) = android_case(
            "android-abi", "arm64-android", _bytes_android_elf(2, 0x3E))
        check("an x86_64 Android library filed under arm64-android is REFUSED",
              rc == 1 and "a build for another ABI filed under this one" in out,
              out)
        _p, (rc, out) = android_case(
            "android-linux", "x86_64-android",
            _bytes_android_elf(2, 0x3E, note=False))
        check("a Linux library (no Android note) filed under x86_64-android "
              "is REFUSED", rc == 1 and "carries no Android note" in out, out)
        _p, (rc, out) = android_case(
            "android-api", "arm64-android", _bytes_android_elf(2, 0xB7, api=24))
        check("one built for API 24, above the floor of 21, is REFUSED",
              rc == 1 and "built for Android API 24, above the suite's floor"
              in out, out)
        # torrentxt's own floor (ANDROID_API_FOR), held from both sides: the
        # API 21 build is the one that loaded and stalled on Android 13.
        torrent = {}
        for api, verdict, said in (
                (24, 0, "1 library verified"),
                (21, 1, "built for Android API 21, below the 24 that "
                        "torrentxt must be built for"),
                (26, 1, "built for Android API 26, above the 24 that "
                        "torrentxt is built for")):
            torrent[api], (rc, out) = android_case(
                f"android-torrentxt-{api}", "arm64-android",
                _bytes_android_elf(2, 0xB7, api=api), member="torrentxt")
            check(f"a torrentxt Android library built for API {api} is "
                  f"{'accepted' if verdict == 0 else 'REFUSED'}",
                  rc == verdict and said in out, out)
        check("  ...and that floor is torrentxt's alone",
              ANDROID_API_FOR == {"torrentxt": 24}
              and android_api_for("torrentxt") == 24
              and android_api_for("box2dxt") == ANDROID_API_FLOOR
              and android_api_for(None) == ANDROID_API_FLOOR, ANDROID_API_FOR)
        _p, (rc, out) = android_case(
            "android-stl", "arm64-android",
            _bytes_android_elf(2, 0xB7, needed=("libc.so", "libc++_shared.so")))
        check("one that needs libc++_shared.so is REFUSED",
              rc == 1 and "it needs libc++_shared.so" in out, out)
        for how in ("tag", "flag"):
            _p, (rc, out) = android_case(
                "android-textrel-" + how, "x86-android",
                _bytes_android_elf(1, 0x03, align=4096, textrel=how))
            check(f"one with text relocations (the DT_{'TEXTREL tag' if how == 'tag' else 'FLAGS bit'}) is REFUSED",
                  rc == 1 and "it has text relocations" in out, out)
        _p, (rc, out) = android_case(
            "android-4k", "arm64-android",
            _bytes_android_elf(2, 0xB7, align=4096))
        check("a 64-bit one aligned to 4 KB is REFUSED (16 KB devices)",
              rc == 1 and "a segment is aligned to 4096 bytes" in out, out)
        _p, (rc, out) = android_case(
            "android-in-linux", "x86_64-linux", _bytes_android_elf(2, 0x3E))
        check("an Android library filed under x86_64-linux is REFUSED",
              rc == 1 and "an Android library filed under a Linux platform"
              in out, out)
        _p, (rc, out) = android_case(
            "android-pe", "x86_64-android", _bytes_pe(0x8664))
        check("a PE filed under x86_64-android is REFUSED",
              rc == 1 and "library in an Android directory" in out, out)
        # coinxt's export surface is read from the file on Android (the
        # build machine's nm reads no ARM library), so a file with nothing
        # to read it from is refused, never passed unread.
        _p, (rc, out) = android_case(
            "android-coinxt", "arm64-android", _bytes_android_elf(2, 0xB7),
            member="coinxt")
        check("a coinxt Android library with no section headers is REFUSED "
              "(its export surface cannot be read)",
              rc == 1 and "its export surface cannot be read" in out, out)
        # --android-check, build-android.sh's copy of the same checks: the
        # platform id is the file's directory, and its exit status is what
        # fails a build.
        stray = os.path.join(tmp, "android-stray", "somewhere", "box2dxt.so")
        _put(stray, _bytes_android_elf(2, 0xB7))
        for want, paths, label in (
                (0, [made["arm64-android"], made["armv7-android"]],
                 "--android-check passes good libraries"),
                (1, [os.path.join(tmp, "android-4k", "box2dxt",
                                  "arm64-android", "box2dxt.so")],
                 "--android-check fails a 4 KB-aligned arm64 library"),
                (1, [stray], "--android-check fails a file whose directory "
                             "is not an Android platform id"),
                (0, [torrent[24]], "--android-check passes a torrentxt built "
                                   "for API 24 (the member is the file's name)"),
                (1, [torrent[21]], "--android-check fails a torrentxt built "
                                   "for API 21"),
                (1, [], "--android-check fails when given no file")):
            buf = io.StringIO()
            with contextlib.redirect_stdout(buf):
                rc = android_check_cli(paths)
            check(label, rc == want, buf.getvalue())

        # 3. THE ROUTING box2dxt used to get. Skipping an unknown directory is
        #    correct and must survive; what was wrong was which directories
        #    counted as unknown.
        _put(os.path.join(tmp, "unknown", "onionxt", "x86_64-linux", "onionxt.so"),
             _bytes_elf(2, 0x3E))
        rc, out = _capture([os.path.join(tmp, "unknown"), "--dry-run"])
        check("a non-member directory is skipped, never installed",
              rc == 1 and "not a native suite member" in out, out)

        # 4. BOTH MANIFEST LEGS, against a throwaway ROOT so the real tree is
        #    untouched. The CREATED leg cannot fire on this tree (every member in
        #    MEMBERS already ships a manifest), which is precisely why it needs
        #    executing here: it is the branch a future member's first install
        #    takes, and nothing else would ever run it.
        saved_root, fake_root = ROOT, os.path.join(tmp, "root")
        try:
            ROOT = fake_root
            rc, out = _capture([bundle])
            created = os.path.join(fake_root, "box2dxt", "src", "code",
                                   "MANIFEST.sha256")
            check("a first install CREATES the member's manifest, and says so",
                  rc == 0 and "CREATED (new integrity coverage" in out
                  and os.path.exists(created), out)
            # THE THREE VERDICT STRINGS ARE A CONTRACT (2026-09-24):
            # release-binaries.yml's Commit step greps "(new)", "(unchanged)"
            # and "(REPLACES the committed one)" out of this output and puts
            # them in the release commit's message, because a byte-identical
            # rebuild changes no file and so leaves no other durable trace.
            # A reword here would not fail that step; it would silently empty
            # the paragraph. Each of the three is pinned below.
            check("  ...reporting every library it landed as (new)",
                  out.count("(new)") == staged, out)
            body = []
            if os.path.exists(created):
                with open(created, encoding="utf-8") as fh:
                    body = fh.read().splitlines()
            check("  ...covering every library it landed and nothing else",
                  len(body) == staged and all(len(ln.split("  ", 1)[0]) == 64
                                              for ln in body), body)
            rc, out = _capture([bundle])
            check("a second install REFRESHES it instead",
                  rc == 0 and "refreshed box2dxt/src/code/MANIFEST.sha256" in out,
                  out)
            check("  ...reporting the now-identical libraries unchanged",
                  out.count("(unchanged)") == staged, out)
            # One library rebuilt differently: append a byte to its bundle
            # copy (the header the format checks read is untouched), and that
            # one - only that one - must read as a replacement.
            changed = None
            for dirpath, _dirs, files in os.walk(os.path.join(bundle, "box2dxt")):
                for fn in sorted(files):
                    changed = os.path.join(dirpath, fn)
                    break
                if changed:
                    break
            with open(changed, "ab") as fh:
                fh.write(b"\0")
            rc, out = _capture([bundle])
            check("a rebuilt library is reported (REPLACES the committed one)",
                  rc == 0 and out.count("(REPLACES the committed one)") == 1
                  and out.count("(unchanged)") == staged - 1, out)
            # 5. THE COMPANION (pdfxt, 2026-11-20), against the same throwaway
            #    ROOT with a pin of its own: the real pin names files of tens
            #    of megabytes that no gate should fetch, and what is pinned
            #    here is the RULE (present, the pinned bytes, both or neither),
            #    which a three-byte stand-in exercises exactly as PDFium does.
            good, other = b"the pinned pdfium", b"some other pdfium"
            pin = os.path.join(fake_root, COMPANIONS["pdfxt"][1])
            _put(pin, ("# a throwaway pin\nrelease chromium/1\n"
                       "x86_64-linux linux-x64 %s %s\n"
                       "x86_64-win32 win-x64 %s %s\n"
                       % ("0" * 64, hashlib.sha256(good).hexdigest(),
                          "1" * 64, hashlib.sha256(other).hexdigest())
                       ).encode("ascii"))

            def pdf_bundle(tag, files):
                root = os.path.join(tmp, "pdf-" + tag)
                for rel, data in files.items():
                    _put(os.path.join(root, "pdfxt", rel), data)
                return root

            shim = _bytes_elf(2, 0x3E)
            landed = os.path.join(fake_root, "pdfxt", "src", "code", "x86_64-linux")
            rc, out = _capture([pdf_bundle("alone", {"x86_64-linux/pdfxt.so": shim})])
            check("pdfxt without its pdfium is REFUSED (both or neither)",
                  rc == 1 and "without pdfium.so" in out
                  and not os.path.exists(os.path.join(landed, "pdfxt.so")), out)
            rc, out = _capture([pdf_bundle("wrong", {
                "x86_64-linux/pdfxt.so": shim, "x86_64-linux/pdfium.so": other})])
            check("a pdfium that is not the pinned file is REFUSED, and "
                  "nothing lands",
                  rc == 1 and "not the pinned file" in out
                  and not os.path.exists(os.path.join(landed, "pdfxt.so")), out)
            rc, out = _capture([pdf_bundle("norow", {
                "x86-linux/pdfxt.so": _bytes_elf(1, 0x03),
                "x86-linux/pdfium.so": good})])
            check("a platform the pin has no row for is REFUSED",
                  rc == 1 and "no readable row for x86-linux" in out, out)
            rc, out = _capture([pdf_bundle("only", {"x86_64-linux/pdfium.so": good})])
            check("a pdfium with no pdfxt beside it is REFUSED (the member's "
                  "own library is still expected by name)",
                  rc == 1 and "expected pdfxt.so" in out, out)
            rc, out = _capture([pdf_bundle("good", {
                "x86_64-linux/pdfxt.so": shim, "x86_64-linux/pdfium.so": good})])
            body = ""
            manifest = os.path.join(fake_root, "pdfxt", "src", "code", "MANIFEST.sha256")
            if os.path.exists(manifest):
                with open(manifest, encoding="utf-8") as fh:
                    body = fh.read()
            check("pdfxt and the pinned pdfium land TOGETHER, both in the manifest",
                  rc == 0 and out.count("(new)") == 2
                  and os.path.exists(os.path.join(landed, "pdfxt.so"))
                  and os.path.exists(os.path.join(landed, "pdfium.so"))
                  and "x86_64-linux/pdfium.so" in body
                  and "x86_64-linux/pdfxt.so" in body, out + body)
            with open(os.path.join(landed, "pdfium.so"), "rb") as fh:
                check("  ...the pdfium byte for byte", fh.read() == good)
            os.remove(pin)
            rc, out = _capture([pdf_bundle("good", {})])
            check("with the pin gone, the same bundle is REFUSED",
                  rc == 1 and "no readable row" in out, out)
            # 6. THE BUILT COMPANION (mssqlxt, 2026-11-30): no pin, the SAME
            #    checks as the member's own library, and both or neither.
            def msx_bundle(tag, files):
                root = os.path.join(tmp, "msx-" + tag)
                for rel, data in files.items():
                    _put(os.path.join(root, "mssqlxt", rel), data)
                return root

            mlanded = os.path.join(fake_root, "mssqlxt", "src", "code", "x86_64-linux")
            rc, out = _capture([msx_bundle("alone", {"x86_64-linux/mssqlxt.so": shim})])
            check("mssqlxt without its freetds is REFUSED (both or neither)",
                  rc == 1 and "without freetds.so" in out
                  and not os.path.exists(os.path.join(mlanded, "mssqlxt.so")), out)
            rc, out = _capture([msx_bundle("wrongarch", {
                "x86_64-linux/mssqlxt.so": shim,
                "x86_64-linux/freetds.so": _bytes_elf(1, 0x03)})])
            check("a freetds built for another architecture is REFUSED as the "
                  "member's own library would be, and nothing lands",
                  rc == 1 and "freetds.so: built for x86, not x86_64" in out
                  and not os.path.exists(os.path.join(mlanded, "mssqlxt.so")), out)
            rc, out = _capture([msx_bundle("good", {
                "x86_64-linux/mssqlxt.so": shim,
                "x86_64-linux/freetds.so": _bytes_elf(2, 0x3E) + b"freetds"})])
            mbody = ""
            mmanifest = os.path.join(fake_root, "mssqlxt", "src", "code", "MANIFEST.sha256")
            if os.path.exists(mmanifest):
                with open(mmanifest, encoding="utf-8") as fh:
                    mbody = fh.read()
            check("mssqlxt and its built freetds land TOGETHER, both in the manifest",
                  rc == 0 and out.count("(new)") == 2
                  and os.path.exists(os.path.join(mlanded, "mssqlxt.so"))
                  and os.path.exists(os.path.join(mlanded, "freetds.so"))
                  and "x86_64-linux/freetds.so" in mbody
                  and "x86_64-linux/mssqlxt.so" in mbody, out + mbody)
        finally:
            ROOT = saved_root
    finally:
        shutil.rmtree(tmp, ignore_errors=True)

    if failures:
        print(f"\ninstall-release-binaries --selftest: {len(failures)} FAILURE(S)")
        for f in failures:
            print(f"  {f}")
        return 1
    print("\ninstall-release-binaries --selftest: all checks passed.")
    return 0


if __name__ == "__main__":
    # --selftest is dispatched before the bundle-dir argument handling: it takes
    # no bundle, and main() would otherwise print the docstring and exit.
    if "--selftest" in sys.argv[1:]:
        sys.exit(selftest())
    # --mac-floor FILE...: the same floor main() enforces, for the mac lanes to
    # run on each dylib where it is born (release-binaries.yml).
    if sys.argv[1:2] == ["--mac-floor"]:
        sys.exit(mac_floor_cli(sys.argv[2:]))
    # --android-check FILE...: the same Android checks main() enforces, for
    # tools/build-android.sh to run on each library where it is born.
    if sys.argv[1:2] == ["--android-check"]:
        sys.exit(android_check_cli(sys.argv[2:]))
    sys.exit(main(sys.argv))
