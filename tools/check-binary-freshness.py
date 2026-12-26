#!/usr/bin/env python3
"""
check-binary-freshness.py - prove every committed binary in the suite still
matches the source that is supposed to have produced it.

WHY THIS EXISTS, AND WHY AT THE SUITE LEVEL. Suite rule 5 says a native-library
change is not done until the member's committed `src/code/<arch>-<platform>/`
binary is refreshed in the SAME change. Before this file, that rule was enforced
by discipline plus ONE member's copy of this idea: `coinxt/tools/check-binary-
freshness.py`, which reads coinxt's ELF libraries only. Every other member -
sodiumxt, torrentxt, enetxt, datachannelxt, box2dxt - had nothing, and even
coinxt's copy skipped both of its Windows DLLs.

`src/code/MANIFEST.sha256` does not close that gap and was never meant to: it
proves the committed blob is UNCHANGED SINCE IT WAS COMMITTED, not that it is
the blob the current source would produce. A MinGW cross-build that lost an
export, or a shim that got an ABI bump the binary did not, passes the manifest
gate perfectly and then reaches a user as a BIND FAILURE AT LOAD TIME - on an
engine, on someone else's machine, which is exactly the scarce resource this
suite spends its gates protecting.

WHAT IT CHECKS. Four legs, in decreasing order of how portable they are:

  1. THE BIND ORACLE (enforced on every readable container). Every
     `binds to "c:<lib>>symbol"` in a member's `.lcb` must be a name the
     committed library actually EXPORTS. This is the load-time failure, stated
     directly: the engine resolves that bind string by exact name, so a symbol
     that is not in the export table is a `.lcb` that cannot load. 636 binds
     over 24 committed libraries as of 2026-08-17; 26 libraries since
     2026-08-23, when the fat Mach-O reader below brought both committed
     `universal-mac` dylibs under the same legs.
  2. THE SOURCE ORACLE (enforced). Every non-`static` `<prefix>_*` function
     defined at column 0 in the member's shim must be exported too. The bind
     oracle alone would not notice a shim export the `.lcb` has not bound yet
     (sodiumxt has 30 such), and those are the next release's binds.
  3. THE EXPORT CLOSURE (enforced where the member's build has one; see the
     per-format reasons in MEMBERS). The library must export NOTHING beyond
     those definitions plus a written tolerance list. This is what catches a
     library built without its version script - the failure mode where a member
     starts exporting several thousand vendored symbols into the engine's
     process. torrentxt already does; its row says so, with the number.
  4. THE ABI PIN (enforced wherever the constant is decodable). The member's
     `<X>_ABI_VERSION` define must equal what the committed library's
     `<x>_abi_version()` actually returns. That skew is precisely what each
     member's `xxCheckABI()` refuses at RUNTIME; refusing it here costs nobody
     an engine pass.

HOW THE ABI NUMBER IS READ WITHOUT RUNNING THE LIBRARY. coinxt's copy called
`ctypes.CDLL(...).cnx_abi_version()`, which only ever works for the ONE library
matching the host - so an ABI bump that missed the Windows DLLs (four of the six
committed platforms are not this host) was unreachable. Here the number is
DECODED from the function's own code bytes: every one of these is
`int x_abi_version(void) { return N; }`, and where that body is a LEAF every
compiler in the tree emits it as `[endbr] mov eax, imm32 ; ret`. We locate the
function through the container's own export table (ELF `.dynsym` st_value, PE
`AddressOfFunctions`), map its address to a file offset, and decode exactly
that instruction pair - and NOTHING else. Where a compiler emitted a prologue
instead, the answer is a SKIP naming the file and the reason, not a scan of the
function body for a plausible-looking immediate: a skip you can name beats a
check you cannot trust, and a wrong ABI number reported confidently is worse
than no ABI number at all. Measured 2026-08-17: 18 of the 24 committed
libraries decoded - all 12 ELF, sodiumxt's and coinxt's MinGW DLLs, and
box2dxt's two; the six that did not were torrentxt's, enetxt's and
datachannelxt's Windows DLLs, whose builds put a stack-check prologue ahead of
the `mov eax`. That split was NOT simply "MinGW decodes, MSVC does not" -
box2dxt's DLLs are MSVC (VCRUNTIME140) too and decode fine, because its
`b2lc_abi_version` is a leaf with no buffers and got no prologue. Which is the
point of decoding rather than assuming: the answer is read per file, and a
file that does not read says so.

"A stack-check prologue" was half the story, and the other half is what made
those six decodable. Their `x_abi_version` bodies sit inside the shim's
exception-firewall guard (suite rule 2: a try/catch), which GCC and clang fold
away - every ELF and mac slice of the same function is a leaf - and MSVC keeps
as a FRAME: an FS:[0] C++ EH registration carrying the /GS cookie on x86, a
/GS-cookie frame around a skipped catch continuation on x64, one shape per
bitness across all three members. Since 2026-09-25 that frame is a SECOND
exact PE shape (`decode_msvc_guarded`; its block comment lists the bytes and
says why each varying operand is safe): every fixed byte must match, the
cookie it reads must be the one the image's own load-config directory records,
and on x64 its one call must be a __security_check_cookie whose eight
instructions match whole. Measured 2026-09-25 on the 2026-09-12 builds: all
six decode (torrentxt 11, enetxt 2, datachannelxt 1, each its header's
define), so every committed library's ABI is read; the summary line prints
how many, and how many through this shape. Anything else, including the next
MSVC's variation on the frame, is still a SKIP naming the first byte that did
not match.

Since 2026-08-23 the Mach-O reader adds the two `universal-mac` dylibs, and
BOTH slices of each decode - through two shapes the pair above does not cover,
because the mac release lanes compile at -O0 and keep the frame pointer even in
a leaf constant function: the x86_64 slices read `push rbp ; mov rbp,rsp ;
mov eax, imm32 ; pop rbp ; ret` (an exact second shape the decoder accepts, not
a scan of the body) and the arm64 slices read `MOVZ w0, #imm16 ; RET`
(`decode_return_constant_arm64`). A fat dylib therefore contributes TWO decoded
constants, and they are held to AGREE with each other before either is held to
the header - two slices disagreeing means the fat file was assembled from two
different builds, which no single rebuild produces.

The decoder is not asked to be believed. Where the host CAN load a library
(HOST_PLATFORM below - the one committed platform whose word size and OS match
this process), leg 4 ALSO loads it in a SUBPROCESS and calls the real function,
and requires the two answers to agree. That is the
shipped-is-not-run lesson applied to this file: the byte pattern is a claim
until something executes the thing it claims to describe. The load runs in a
subprocess so that a library which crashes or hangs on load is a REPORTED
failure rather than a dead gate - and a library that cannot load at all is
itself a finding worth having. No Linux host can LOAD a DLL, so the guarded
shape gets its execution evidence from its fixture instead:
`tools/test-binary-freshness.py`, run before this gate, maps each x64 guarded
DLL's sections into memory on an x86-64 Linux host and calls the function
(the path is RIP-relative and calls nothing outside the image), requires the
decoded value, and requires the `eb 00` mutant this file refuses to return the
catch value instead; a function it enters that crashes or hangs is a failure
there, never a SKIP. The x86 guarded DLLs cannot execute there (FS:[0] and a
32-bit code segment); for them, as for both, the fixture holds the decoder's
instruction boundaries, mnemonics and value to GNU objdump's disassembly, and
flips every byte of both shapes.

The container readers are stdlib `struct` walks, not shell-outs to `nm`. That
is deliberate and the reason is written out in `coinxt/tools/package-
extension.py`'s `read_pe_exports`: binutils' PE support is OPTIONAL, so a plain
Linux `nm` opens a MinGW DLL far enough to list its IMPORT thunks and nothing
else - "cannot check a DLL" must not be a state this tool can be in, because
the platforms that cannot run their own binaries are exactly the ones with no
other evidence. The same argument applies one step further to ELF: `nm` is a
dependency, and this gate runs in CI. Where `nm` IS present the ELF reader is
CROSS-CHECKED against it (see `cross_check_with_nm`), for the same reason the
ABI decoder is cross-checked against the loader.

WHAT IS SKIPPED, AND WHY EACH SKIP IS WRITTEN DOWN RATHER THAN INFERRED:

  * `universal-mac` WAS the first skip here - a written exemption, per member,
    RETIRED 2026-08-23 when the fat Mach-O reader (`read_macho_fat`) landed:
    both committed dylibs now go through the same four legs as every ELF and
    PE, both slices each, plus a cross-slice leg of their own (the two
    architectures must export the IDENTICAL name set, because a fat file whose
    slices ship different APIs binds on one Mac and fails on the other).
    MAC_EXEMPTION keeps the dated history of why the reader was parked. What
    still prints as a SKIP on every run is sodiumxt's dylib measured against
    CURRENT source: it is recorded, deliberately, at a stale ABI -
    MAC_KNOWN_STALE parses the number out of sodiumxt/CLAUDE.md's own platform
    table rather than hand-copying it, the reader CONFIRMS the committed file
    decodes exactly that number, and a red build every run over a recorded,
    dispatch-pending state would be noise somebody deletes within a week. The
    allowance deletes itself: a refreshed dylib stops matching the record, and
    the MAC_KNOWN_STALE row becomes a hard failure until it is removed.
  * Six of the twelve committed Windows DLLs' ABI constants WERE skipped, from
    2026-08-17 until the guarded shape landed on 2026-09-25 (see above); none
    is today. A DLL whose function matches neither PE shape still SKIPs, with
    the first deviating byte named, and its BIND, SOURCE and CLOSURE legs
    still run - only its ABI number goes unread.
  * torrentxt's ELF export closure (see its row).

Nothing else is skipped. Every skip prints, with its reason, on every run - and
the summary line prints the COUNTS, not just "OK", so a leg whose pattern
quietly stopped matching shows up as a number that moved.

RUN IT: `python3 tools/check-binary-freshness.py` from anywhere (it locates the
repo from its own path). Exit 0 green, 1 with every problem printed.

  --installing   Tolerate a src/code/<platform>/ directory holding a library
                 this file's `ships` row does not declare, instead of refusing
                 it. ONLY release-binaries.yml's post-install gate step passes
                 this: that job runs tools/install-release-binaries.py and then
                 gates the tree it just wrote, so it is the one context where a
                 platform can legitimately appear ahead of the row that
                 declares it. Gained platforms print either way.
"""

import hashlib
import os
import re
import shutil
import struct
import subprocess
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
TAG = "check-binary-freshness"

# Set from --installing in main(). See the `ships` block in check_member() for
# why the tolerance it turns on is scoped to one caller rather than always on.
INSTALLING = False


class ReadError(Exception):
    """The container is a format we recognise but could not read.

    Raised, never swallowed into a None. We identified the file by its magic,
    so "could not read it" says something is wrong with the FILE, and a library
    whose exports cannot be established is the thing this gate exists to refuse.
    """


# --------------------------------------------------------------------------
# The per-member table.
#
# ONE tool with a table, not six carried copies. The family already carries
# `check-livecodescript.py` per member and pays for it with
# `check-checker-drift.py` + `test-checker.py` to prove the copies are the same
# tool; that price buys something there (each member stays self-contained on
# its standalone mirror). It would buy nothing here: this gate reads binaries
# that only exist in this monorepo's layout, and a sixth copy set would give
# the drift checker new work for no benefit.
# --------------------------------------------------------------------------

# The closure decision for every web archive (see PLATFORMS: wasm32-emscripten).
WASM_CLOSURE_REASON = (
    "a static archive's object keeps every vendored symbol global until the "
    "link, and OXT-Beyond's web link makes all of them but "
    "<lib>_web_exports local (its tools/web-ide/xtalk_web_libraries.py), so "
    "the archive's global set is not what reaches the engine; leg W (the "
    "table) checks what does")

MEMBERS = [
    {
        "name": "sodiumxt",
        # `lib` is BOTH halves of the same fact: the name inside the engine's
        # bind string (`c:sodiumxt>sxt_init`) and the basename on disk
        # (`sodiumxt.so`). They are one name because the engine resolves the
        # first by looking for the second; asserting them separately would be
        # asserting the same thing twice.
        "lib": "sodiumxt",
        "lcb": ["sodiumxt/src/sodium.lcb"],
        "ships": ["x86-linux", "x86_64-linux", "arm64-linux", "x86-win32",
                  "x86_64-win32", "universal-mac",
                  "wasm32-emscripten",
                  "arm64-android", "armv7-android", "x86_64-android",
                  "x86-android"],
        "shim": "sodiumxt/src/sodium_shim.c",
        "prefix": "sxt_",
        "abi_header": "sodiumxt/src/sodium_shim.h",
        "abi_define": "SXT_ABI_VERSION",
        "abi_symbol": "sxt_abi_version",
        # Measured 2026-08-17: exports == definitions exactly, on all four
        # readable platforms. libsodium is linked in but not re-exported.
        # Measured 2026-08-23, the day the Mach-O reader landed: the mac
        # dylib's 105 exports (both slices) are all shim definitions too -
        # FEWER than today's source defines, which is its recorded staleness,
        # but nothing beyond the source. The mac linker adds no _init/_fini.
        "closure": {"elf": [], "pe": [], "macho": [],
                    "wasm": WASM_CLOSURE_REASON},
    },
    {
        "name": "torrentxt",
        "lib": "torrentxt",
        "lcb": ["torrentxt/src/torrent.lcb"],
        # universal-mac held only a "macOS build pending" README until release
        # run 12 (2026-08-27) landed the first universal dylib; declared since.
        "ships": ["x86-linux", "x86_64-linux", "arm64-linux", "x86-win32",
                  "x86_64-win32", "universal-mac",
                  "arm64-android", "armv7-android", "x86_64-android",
                  "x86-android"],
        "shim": "torrentxt/src/torrent_shim.cpp",
        "prefix": "btx_",
        "abi_header": "torrentxt/src/btx_abi.h",
        "abi_define": "BTX_ABI_VERSION",
        "abi_symbol": "btx_abi_version",
        "closure": {
            # ON since release run 12 (2026-08-27), exactly as the skip that
            # stood here said it should be: this entry was a skip-with-reason
            # ("the COMMITTED Linux builds predate src/torrentxt.map and
            # export 5419 statically-linked libtorrent/boost/libstdc++
            # symbols beyond the shim's own") whose text promised it would
            # BECOME A TOLERANCE LIST once a dispatch rebuilt Linux with the
            # version script applied. That dispatch is run 12, and the
            # measurement below confirmed it: both rebuilt .so files export
            # btx_* plus the btx::test::* hooks and nothing else. The
            # tolerance names the deliberately exported mangled hooks, same
            # as `pe` and `macho`.
            "elf": [r"^_ZN3btx4test"],
            # The MSVC DLLs export only what is declared, so the closure IS
            # meaningful there - it is off above for a toolchain reason, not
            # because torrentxt is exempt from the idea.
            "pe": [r"@test@btx@@"],
            # macho: src/torrentxt.map (new 2026-08-26) drives the mac link via
            # -exported_symbols_list and deliberately exports btx::test::*, the
            # hook tests/torrent_smoke_test.cpp calls on the REAL library. The
            # source oracle only collects `extern "C"` btx_* names, so without
            # this the mangled hooks read as unexpected exports and the leg
            # refuses a correct dylib. Same tolerance shape as `pe` above; the
            # reader strips Mach-O's one leading underscore, so this is the ELF
            # spelling, not a doubled-underscore one.
            "macho": [r"^_ZN3btx4test"]},
    },
    {
        "name": "enetxt",
        "lib": "enetxt",
        "lcb": ["enetxt/src/enet.lcb"],
        "ships": ["x86-linux", "x86_64-linux", "arm64-linux", "x86-win32",
                  "x86_64-win32", "universal-mac",
                  "arm64-android", "armv7-android", "x86_64-android",
                  "x86-android"],
        "shim": "enetxt/src/enet_shim.cpp",
        "prefix": "enx_",
        "abi_header": "enetxt/src/enx_abi.h",
        "abi_define": "ENX_ABI_VERSION",
        "abi_symbol": "enx_abi_version",
        "closure": {"elf": [], "pe": [], "macho": []},
    },
    {
        "name": "curlxt",
        "lib": "curlxt",
        "lcb": ["curlxt/src/curl.lcb"],
        # Joined 2026-11-14 with none committed; the first release-binaries
        # dispatch (run 43635436132, commit 6edff95) landed all six.
        "ships": ["x86-linux", "x86_64-linux", "arm64-linux", "x86-win32",
                  "x86_64-win32", "universal-mac",
                  "arm64-android", "armv7-android", "x86_64-android",
                  "x86-android"],
        "shim": "curlxt/src/curl_shim.cpp",
        "prefix": "cux_",
        "abi_header": "curlxt/src/cux_abi.h",
        "abi_define": "CUX_ABI_VERSION",
        "abi_symbol": "cux_abi_version",
        # src/curlxt.map (GNU ld) and the derived -exported_symbols_list (ld64)
        # export cux_* and nothing else; libcurl, libssh2 and libstdc++ are
        # linked in, not re-exported (measured on the x86_64-linux build).
        "closure": {"elf": [], "pe": [], "macho": []},
    },
    {
        "name": "datachannelxt",
        "lib": "datachannelxt",
        "lcb": ["datachannelxt/src/datachannel.lcb"],
        "ships": ["x86-linux", "x86_64-linux", "arm64-linux", "x86-win32",
                  "x86_64-win32", "universal-mac",
                  "wasm32-emscripten",
                  "arm64-android", "armv7-android", "x86_64-android",
                  "x86-android"],
        "shim": "datachannelxt/src/datachannel_shim.cpp",
        "prefix": "dcx_",
        "abi_header": "datachannelxt/src/dcx_abi.h",
        "abi_define": "DCX_ABI_VERSION",
        "abi_symbol": "dcx_abi_version",
        "closure": {
            # The six C++ test hooks live in `namespace dcx { namespace test }`
            # and are reached by the member's own C++ smoke test, not by the
            # `.lcb`. They are not `extern "C"`, so the source oracle's
            # column-0 pattern cannot see them by design (it looks for the C
            # ABI names the engine binds); tolerating them by their MANGLED
            # form is honest about that - the tolerance names a namespace, so a
            # NEW export outside `dcx::test` is still refused.
            "elf": [r"^_ZN3dcx4test"],
            "pe": [r"@test@dcx@@"],
            # macho: the same hooks, same reason. src/datachannelxt.map now
            # drives the mac link too (-exported_symbols_list), so the dylib
            # exports dcx_* AND dcx::test::* exactly as the .so does. The
            # reader strips Mach-O's one leading underscore, so the ELF pattern
            # is the right one here rather than a doubled-underscore variant.
            "macho": [r"^_ZN3dcx4test"],
            # wasm: the web archive is NOT libdatachannel but
            # src/datachannel_web.cpp, the same dcx_* contract over the
            # browser's WebRTC, with nothing vendored, so its closure is
            # checked rather than skipped: the dcx_* names and the table
            # (datachannelxt_web_exports), and nothing else.
            "wasm": [r"^datachannelxt_web_exports$"],
        },
    },
    {
        "name": "box3dxt",
        "lib": "box3dxt",
        "lcb": ["box3dxt/src/box3dxt.lcb"],
        # Its first release-binaries dispatch (run 44806507517, commit
        # 6d132d3, 2026-11-20) landed the ten desktop and Android libraries;
        # the web archive is built outside that workflow, with OXT-Beyond's
        # pinned emsdk, and was committed in the change that wrote this row.
        "ships": ["x86-linux", "x86_64-linux", "arm64-linux", "x86-win32",
                  "x86_64-win32", "universal-mac",
                  "wasm32-emscripten",
                  "arm64-android", "armv7-android", "x86_64-android",
                  "x86-android"],
        "shim": "box3dxt/src/box3d_shim.c",
        "prefix": "b3x_",
        # Like box2dxt, the ABI define lives in the shim itself.
        "abi_header": "box3dxt/src/box3d_shim.c",
        "abi_define": "B3X_ABI_VERSION",
        "abi_symbol": "b3x_abi_version",
        # src/box3dxt.map (GNU ld) and the derived -exported_symbols_list
        # (ld64) export b3x_* and nothing else; Box3D is linked in with
        # hidden visibility (measured on the x86_64-linux build, 2026-11-20).
        # wasm: decided before any archive is committed, because a locally
        # built one (the web build writes src/code/wasm32-emscripten/) met
        # this gate on 2026-11-20 with no entry to read.
        "closure": {"elf": [], "pe": [], "macho": [],
                    "wasm": WASM_CLOSURE_REASON},
    },
    {
        "name": "audioxt",
        "lib": "audioxt",
        "lcb": ["audioxt/src/audioxt.lcb"],
        # The six desktop and four Android libraries came from the first
        # release-binaries dispatch (run 44847619287 from 7dcbb41, commit
        # 78223d8, 2026-11-21). The web archive is built outside that workflow
        # (Emscripten 6.0.12, byte for byte the same from two build folders),
        # as every member's is, and was committed the same day for
        # OXT-Beyond's web engine.
        "ships": ["x86-linux", "x86_64-linux", "arm64-linux", "x86-win32",
                  "x86_64-win32", "universal-mac",
                  "arm64-android", "armv7-android", "x86_64-android",
                  "x86-android", "wasm32-emscripten"],
        "shim": "audioxt/src/audio_shim.c",
        "prefix": "aux_",
        "abi_header": "audioxt/src/audio_shim.c",
        "abi_define": "AUX_ABI_VERSION",
        "abi_symbol": "aux_abi_version",
        # src/audioxt.map (GNU ld) and the derived -exported_symbols_list
        # (ld64) export aux_* and nothing else; miniaudio is compiled into
        # the shim's one translation unit with hidden visibility (measured
        # on the x86_64-linux build, 2026-11-20).
        "closure": {"elf": [], "pe": [], "macho": [],
                    "wasm": WASM_CLOSURE_REASON},
    },
    {
        "name": "render3dxt",
        "lib": "render3dxt",
        "lcb": ["render3dxt/src/render3dxt.lcb"],
        # Its first release-binaries dispatch (run 44874931964, commit f6c0b1a,
        # 2026-11-21) landed the ten desktop and Android libraries; the web
        # archive, built with emsdk 6.0.12 as native-render3dxt.yml's wasm
        # lane builds it, was committed by hand on 2026-11-20 so OXT-Beyond's
        # web engine could pin it, as every member's is.
        "ships": ["x86-linux", "x86_64-linux", "arm64-linux", "x86-win32",
                  "x86_64-win32", "universal-mac",
                  "wasm32-emscripten",
                  "arm64-android", "armv7-android", "x86_64-android",
                  "x86-android"],
        "shim": "render3dxt/src/render3d_shim.c",
        "prefix": "r3x_",
        # Like box2dxt and box3dxt, the ABI define lives in the shim itself.
        "abi_header": "render3dxt/src/render3d_shim.c",
        "abi_define": "R3X_ABI_VERSION",
        "abi_symbol": "r3x_abi_version",
        # src/render3dxt.map (GNU ld) and the derived -exported_symbols_list
        # (ld64) export r3x_* and nothing else; stb_image and fast_obj are
        # compiled in with hidden visibility (measured on the x86_64-linux
        # build, 2026-11-20).
        "closure": {"elf": [], "pe": [], "macho": [],
                    "wasm": WASM_CLOSURE_REASON},
    },
    {
        "name": "pdfxt",
        "lib": "pdfxt",
        "lcb": ["pdfxt/src/pdfxt.lcb"],
        # Its first release-binaries dispatch (run 44990932105, commit
        # c7acd39, 2026-11-22) landed the six desktop and four Android
        # libraries, each beside the pinned PDFium below; rebuilt at ABI 2 on
        # 2026-12-01 (run 46509520396, commit 460827a) and for 0.2.1 the same
        # day (run 46571526482, commit 4370097). No web archive:
        # PDFium's prebuilt wasm is a whole Emscripten program, not a
        # library an engine can link (pdfxt/CLAUDE.md, "No web build").
        "ships": ["x86-linux", "x86_64-linux", "arm64-linux", "x86-win32",
                  "x86_64-win32", "universal-mac",
                  "arm64-android", "armv7-android", "x86_64-android",
                  "x86-android"],
        "shim": "pdfxt/src/pdfium_shim.c",
        "prefix": "pdx_",
        "abi_header": "pdfxt/src/pdfium_shim.c",
        "abi_define": "PDX_ABI_VERSION",
        "abi_symbol": "pdx_abi_version",
        # src/pdfxt.map (GNU ld) and the derived -exported_symbols_list
        # (ld64) export pdx_* and nothing else, and the shim links no
        # library of its own: PDFium is the companion below, loaded at run
        # time (measured on the x86_64-linux build, 2026-11-20).
        "closure": {"elf": [], "pe": [], "macho": []},
        # THE FIRST COMPANION (2026-11-20). pdfxt's shim loads PDFium from
        # the folder it is itself in, so every platform folder holds a
        # SECOND library this member did not build: pdfium.<suffix>, copied
        # unchanged from a prebuilt archive. It has none of this member's
        # exports and none of its floors, so no leg below can read it; what
        # holds it is its SHA-256, which must be the one the pin file names
        # for the platform (companion_problems). bare name -> pin file.
        "companions": {"pdfium": "pdfxt/src/pdfium.pin"},
    },
    {
        "name": "gamepadxt",
        "lib": "gamepadxt",
        "lcb": ["gamepadxt/src/gamepadxt.lcb"],
        # Its first release-binaries dispatch (run 44848412320, commit
        # fdcb830, 2026-11-21) landed the six desktop libraries. The web
        # archive is not that workflow's: it was built with Emscripten 6.0.12
        # and committed the same day, for OXT-Beyond's web engine to link.
        # No Android ids: SDL reaches controllers there through its own Java
        # layer, which an OXT app does not have (tools/build-android.sh,
        # DESKTOP_ONLY).
        "ships": ["x86-linux", "x86_64-linux", "arm64-linux", "x86-win32",
                  "x86_64-win32", "universal-mac",
                  "wasm32-emscripten"],
        "shim": "gamepadxt/src/gamepad_shim.c",
        "prefix": "gpx_",
        # The ABI define lives in the shim itself.
        "abi_header": "gamepadxt/src/gamepad_shim.c",
        "abi_define": "GPX_ABI_VERSION",
        "abi_symbol": "gpx_abi_version",
        # src/gamepadxt.map (GNU ld) and the derived -exported_symbols_list
        # (ld64) export gpx_* and nothing else; SDL is linked in static
        # (measured on the x86_64-linux build, 2026-11-20: 55 exports, all
        # gpx_*).
        "closure": {"elf": [], "pe": [], "macho": [],
                    "wasm": WASM_CLOSURE_REASON},
    },
    {
        "name": "xlsxt",
        "lib": "xlsxt",
        "lcb": ["xlsxt/src/xlsxt.lcb"],
        # Its first release-binaries dispatch (run 44838679488, commit
        # 0be6db1, 2026-11-21) landed the six desktop and four Android
        # libraries. The web archive is built outside that workflow
        # (Emscripten 6.0.12, OXT-Beyond's config/emscripten-version) and was
        # committed with its MANIFEST line before them, as b0e77e6 did for
        # the first three.
        "ships": ["x86-linux", "x86_64-linux", "arm64-linux", "x86-win32",
                  "x86_64-win32", "universal-mac",
                  "wasm32-emscripten",
                  "arm64-android", "armv7-android", "x86_64-android",
                  "x86-android"],
        "shim": "xlsxt/src/xlsx_shim.c",
        "prefix": "xlx_",
        # Like box3dxt, the ABI define lives in the shim itself.
        "abi_header": "xlsxt/src/xlsx_shim.c",
        "abi_define": "XLX_ABI_VERSION",
        "abi_symbol": "xlx_abi_version",
        # src/xlsxt.map (GNU ld) and the derived -exported_symbols_list
        # (ld64) export xlx_* and nothing else; libxlsxwriter, zlib and Expat
        # are linked in with hidden visibility (measured on the x86_64-linux
        # build, 2026-11-20). The web archive's own globals are held tighter
        # than this gate's skip, in the member: tools/check-web-names.py
        # --archive (native-xlsxt.yml's web job) lets it define only xlx_*,
        # xlxw_* and the table function.
        "closure": {"elf": [], "pe": [], "macho": [],
                    "wasm": WASM_CLOSURE_REASON},
    },
    # oscxt and midixt joined 2026-11-21 (ShowControl's OSC and MIDI) with no
    # library committed: ShowControl's own were built under the old names
    # (osc, midi) and stayed behind. Their first release-binaries dispatch
    # (run 44985328988 from 80c3b28, 2026-11-22, `build: named`) built the
    # six desktop libraries of each, commit 0996fba. Neither builds for
    # Android (tools/build-android.sh's DESKTOP_ONLY says why); midixt alone
    # builds for the web (2026-11-22). artnetxt, the third, binds nothing
    # foreign and is in BINDLESS_LCB below, not here.
    {
        "name": "oscxt",
        "lib": "oscxt",
        "lcb": ["oscxt/src/osc.lcb"],
        "ships": ["x86-linux", "x86_64-linux", "arm64-linux", "x86-win32",
                  "x86_64-win32", "universal-mac"],
        "shim": "oscxt/src/osc_shim.c",
        "prefix": "osc_",
        "abi_header": "oscxt/src/osc_shim.h",
        "abi_define": "OSC_ABI_VERSION",
        "abi_symbol": "osc_abi_version",
        # src/oscxt.map (GNU ld) and the derived -exported_symbols_list (ld64)
        # export osc_* and nothing else; tinyosc is compiled in hidden
        # (measured on the x86_64-linux build, 2026-11-21).
        "closure": {"elf": [], "pe": [], "macho": []},
    },
    {
        "name": "midixt",
        "lib": "midixt",
        "lcb": ["midixt/src/midi.lcb"],
        # The same dispatch as oscxt's, the same six desktop rows. The web
        # archive is the same shim over src/midi_web.c (the browser's Web
        # MIDI; no RtMidi source in it), built outside that workflow with
        # emsdk 6.0.12 as native-midixt.yml's web job builds it, and
        # committed by hand on 2026-11-22 for OXT-Beyond's web engine.
        "ships": ["x86-linux", "x86_64-linux", "arm64-linux", "x86-win32",
                  "x86_64-win32", "universal-mac",
                  "wasm32-emscripten"],
        "shim": "midixt/src/midi_shim.c",
        "prefix": "midi_",
        "abi_header": "midixt/src/midi_shim.h",
        "abi_define": "MIDI_ABI_VERSION",
        "abi_symbol": "midi_abi_version",
        # src/midixt.map and the derived ld64 list export midi_* and nothing
        # else; RtMidi's classes are compiled in without RTMIDI_EXPORT
        # (measured on the x86_64-linux build, 2026-11-21).
        "closure": {"elf": [], "pe": [], "macho": [],
                    "wasm": WASM_CLOSURE_REASON},
    },
    {
        "name": "barcodext",
        "lib": "barcodext",
        "lcb": ["barcodext/src/barcodext.lcb"],
        # Its first release-binaries dispatch (run 44846691681 from 527d109,
        # 2026-11-21) built the ten desktop and Android libraries; the web
        # archive is built outside that workflow, with OXT-Beyond's pinned
        # emsdk, and was committed before it (527d109).
        "ships": ["x86-linux", "x86_64-linux", "arm64-linux", "x86-win32",
                  "x86_64-win32", "universal-mac",
                  "wasm32-emscripten",
                  "arm64-android", "armv7-android", "x86_64-android",
                  "x86-android"],
        "shim": "barcodext/src/barcode_shim.cpp",
        "prefix": "bcx_",
        "abi_header": "barcodext/src/barcode_shim.cpp",
        "abi_define": "BCX_ABI_VERSION",
        "abi_symbol": "bcx_abi_version",
        # src/barcodext.map (GNU ld) and the same pattern for ld64 export
        # bcx_* and nothing else, the statically linked C++ runtime included
        # (measured on the x86_64-linux build, 2026-11-20).
        "closure": {"elf": [], "pe": [], "macho": [],
                    "wasm": WASM_CLOSURE_REASON},
    },
    {
        "name": "webpxt",
        "lib": "webpxt",
        "lcb": ["webpxt/src/webpxt.lcb"],
        # As barcodext's at first: the same release run, the web archive
        # beside it. Rebuilt on 2026-11-22 for the animation-length limit
        # (run 44965414934 from 17cbef6), the web archive by hand beside it.
        "ships": ["x86-linux", "x86_64-linux", "arm64-linux", "x86-win32",
                  "x86_64-win32", "universal-mac",
                  "wasm32-emscripten",
                  "arm64-android", "armv7-android", "x86_64-android",
                  "x86-android"],
        "shim": "webpxt/src/webp_shim.c",
        "prefix": "wpx_",
        "abi_header": "webpxt/src/webp_shim.c",
        "abi_define": "WPX_ABI_VERSION",
        "abi_symbol": "wpx_abi_version",
        # src/webpxt.map and the ld64 pattern export wpx_* and nothing else:
        # libwebp declares its API with default visibility, and the script
        # is what keeps WebP* out (measured on x86_64-linux, 2026-11-20).
        "closure": {"elf": [], "pe": [], "macho": [],
                    "wasm": WASM_CLOSURE_REASON},
    },
    # jsxt joined 2026-12-06; its first release-binaries dispatch (run
    # 47704336105, the same day) landed the six desktop platforms and the
    # four Android ABIs. The web archive is not committed yet.
    {
        "name": "jsxt",
        "lib": "jsxt",
        "lcb": ["jsxt/src/jsxt.lcb"],
        "ships": ["x86-linux", "x86_64-linux", "arm64-linux", "x86-win32",
                  "x86_64-win32", "universal-mac",
                  "arm64-android", "armv7-android", "x86_64-android",
                  "x86-android"],
        "shim": "jsxt/src/js_shim.c",
        "prefix": "jsx_",
        "abi_header": "jsxt/src/js_shim.c",
        "abi_define": "JSX_ABI_VERSION",
        "abi_symbol": "jsx_abi_version",
        # src/jsxt.map and the ld64 pattern export jsx_* and nothing else:
        # QuickJS declares its API with default visibility, and the script
        # is what keeps JS_* out (measured on x86_64-linux, 2026-12-06: 44
        # dynamic symbols, every one jsx_*).
        "closure": {"elf": [], "pe": [], "macho": [],
                    "wasm": WASM_CLOSURE_REASON},
    },
    # lanxt joined 2026-12-06; its first release-binaries dispatch (run
    # 47704336105, the same day) landed the six desktop platforms (no
    # Android, no web: tools/build-android.sh's DESKTOP_ONLY says why).
    {
        "name": "lanxt",
        "lib": "lanxt",
        "lcb": ["lanxt/src/lanxt.lcb"],
        "ships": ["x86-linux", "x86_64-linux", "arm64-linux", "x86-win32",
                  "x86_64-win32", "universal-mac"],
        "shim": "lanxt/src/lan_shim.c",
        "prefix": "lnx_",
        "abi_header": "lanxt/src/lan_shim.c",
        "abi_define": "LNX_ABI_VERSION",
        "abi_symbol": "lnx_abi_version",
        # src/lanxt.map and the ld64 pattern export lnx_* and nothing else
        # (measured on x86_64-linux, 2026-12-06: 50 dynamic symbols, every
        # one lnx_*); mdns.h is all static inline.
        "closure": {"elf": [], "pe": [], "macho": []},
    },
    # gpioxt joined 2026-12-06; its first release-binaries dispatch (run
    # 47704336105, the same day) landed the six desktop platforms (no
    # Android, no web: tools/build-android.sh's DESKTOP_ONLY says why);
    # only the three Linux ones reach hardware.
    {
        "name": "gpioxt",
        "lib": "gpioxt",
        "lcb": ["gpioxt/src/gpioxt.lcb"],
        "ships": ["x86-linux", "x86_64-linux", "arm64-linux", "x86-win32",
                  "x86_64-win32", "universal-mac"],
        "shim": "gpioxt/src/gpio_shim.c",
        "prefix": "gpx_",
        "abi_header": "gpioxt/src/gpio_shim.c",
        "abi_define": "GPX_ABI_VERSION",
        "abi_symbol": "gpx_abi_version",
        # src/gpioxt.map and the ld64 pattern export gpx_* and nothing else
        # (measured on x86_64-linux, 2026-12-06: 51 dynamic symbols, every
        # one gpx_*; lg's own functions stay inside).
        "closure": {"elf": [], "pe": [], "macho": []},
    },
    # camxt joined 2026-12-06; its first release-binaries dispatch (run
    # 47704336105, the same day) landed the six desktop platforms (no
    # Android, no web: tools/build-android.sh's DESKTOP_ONLY says why).
    {
        "name": "camxt",
        "lib": "camxt",
        "lcb": ["camxt/src/camxt.lcb"],
        "ships": ["x86-linux", "x86_64-linux", "arm64-linux", "x86-win32",
                  "x86_64-win32", "universal-mac"],
        "shim": "camxt/src/cam_shim.cpp",
        "prefix": "cmx_",
        "abi_header": "camxt/src/cam_shim.cpp",
        "abi_define": "CMX_ABI_VERSION",
        "abi_symbol": "cmx_abi_version",
        # src/camxt.map and the ld64 pattern export cmx_* and nothing else,
        # the statically linked C++ runtime, openpnp-capture's Cap_* and
        # libjpeg-turbo included (measured on x86_64-linux, 2026-12-06: 36
        # dynamic symbols, every one cmx_*).
        "closure": {"elf": [], "pe": [], "macho": []},
    },
    # serialxt joined 2026-12-26; its first release-binaries dispatch (run
    # 52007595788, the same day) landed the six desktop platforms (no
    # Android, no web: tools/build-android.sh's DESKTOP_ONLY says why).
    {
        "name": "serialxt",
        "lib": "serialxt",
        "lcb": ["serialxt/src/serialxt.lcb"],
        "ships": ["x86-linux", "x86_64-linux", "arm64-linux", "x86-win32",
                  "x86_64-win32", "universal-mac"],
        "shim": "serialxt/src/serial_shim.c",
        "prefix": "srx_",
        "abi_header": "serialxt/src/serial_shim.c",
        "abi_define": "SRX_ABI_VERSION",
        "abi_symbol": "srx_abi_version",
        # src/serialxt.map and the ld64 pattern export srx_* and nothing
        # else (measured on x86_64-linux, 2026-12-26: 48 dynamic symbols,
        # every one srx_*). What a system's backend file gives the shim is
        # srxi_*, which is not exported and does not begin with the prefix.
        "closure": {"elf": [], "pe": [], "macho": []},
    },
    # spellxt joined 2026-12-26 with its web archive (built with Emscripten
    # 6.0.12 and placed by hand that day; three builds, from two generators
    # and a fresh fetch of Hunspell, gave the same bytes). Its first
    # release-binaries dispatch (run 51964033903 from 74a8d34, the same day)
    # built the six desktop and the four Android libraries.
    {
        "name": "spellxt",
        "lib": "spellxt",
        "lcb": ["spellxt/src/spellxt.lcb"],
        "ships": ["x86-linux", "x86_64-linux", "arm64-linux", "x86-win32",
                  "x86_64-win32", "universal-mac",
                  "arm64-android", "armv7-android", "x86_64-android",
                  "x86-android", "wasm32-emscripten"],
        "shim": "spellxt/src/spell_shim.cpp",
        "prefix": "spx_",
        "abi_header": "spellxt/src/spell_shim.cpp",
        "abi_define": "SPX_ABI_VERSION",
        "abi_symbol": "spx_abi_version",
        # src/spellxt.map and the ld64 pattern export spx_* and nothing
        # else: Hunspell declares its classes with default visibility and
        # the C++ runtime is linked in, and the script is what keeps both
        # inside (measured on x86_64-linux, 2026-12-26: 37 dynamic symbols
        # defined, every one spx_*).
        "closure": {"elf": [], "pe": [], "macho": [],
                    "wasm": WASM_CLOSURE_REASON},
    },
    {
        "name": "aixt",
        "lib": "aixt",
        "lcb": ["aixt/src/aixt.lcb"],
        # Joined 2026-11-30. Its first release dispatch (run 46571526482
        # from 0a55550, commit 4370097, 2026-12-01) landed the four libraries
        # below; its commit stage first refused them over the two helpers the
        # shim declares and aix_audio.c defines hidden, which this file then
        # read as definitions (see definitions_in). 64-bit desktop only
        # (aixt/CLAUDE.md, "As built"): no 32-bit row, no Android, no web
        # archive.
        "ships": ["x86_64-linux", "arm64-linux", "x86_64-win32",
                  "universal-mac"],
        "shim": "aixt/src/aix_shim.cpp",
        "prefix": "aix_",
        "abi_header": "aixt/src/aix_shim.cpp",
        "abi_define": "AIX_ABI_VERSION",
        "abi_symbol": "aix_abi_version",
        # src/aixt.map (GNU ld) and the same pattern for ld64 export aix_*
        # and nothing else: llama.cpp, ggml, whisper.cpp and the statically
        # linked C++ runtime stay inside (measured on the x86_64-linux build,
        # 2026-11-30: 27 aix_* and nothing more). The DLL exports only what
        # the shim marks, since none of the three is built shared.
        "closure": {"elf": [], "pe": [], "macho": [],
                    "wasm": WASM_CLOSURE_REASON},
    },
    {
        "name": "box2dxt",
        "lib": "box2dxt",
        "lcb": ["box2dxt/src/box2dxt.lcb"],
        "ships": ["x86-linux", "x86_64-linux", "arm64-linux", "x86-win32",
                  "x86_64-win32", "universal-mac",
                  "wasm32-emscripten",
                  "arm64-android", "armv7-android", "x86_64-android",
                  "x86-android"],
        "shim": "box2dxt/src/box2d_lc.c",
        "prefix": "b2lc_",
        # box2dxt keeps its ABI define in the shim itself, not a separate
        # header. Same fact, different file.
        "abi_header": "box2dxt/src/box2d_lc.c",
        "abi_define": "LC_ABI_VERSION",
        "abi_symbol": "b2lc_abi_version",
        "closure": {
            # box2dxt's Linux builds have no version script, so the linker's
            # own `_init`/`_fini` are in the dynamic table alongside the 370
            # b2lc_* exports. They are the ELF runtime's, not box2dxt's, and
            # they cannot collide with a bind: no `.lcb` names them. Two
            # tolerated names is the whole difference between "this member has
            # a clean export set" and "this leg cannot run for this member".
            "elf": [r"^_init$", r"^_fini$"],
            "pe": [],
            # Measured 2026-08-23: the mac dylib exports exactly the shim's
            # 370 definitions on both slices, nothing else - the mac linker
            # adds no _init/_fini, so the tolerance list is empty.
            "macho": [],
            "wasm": WASM_CLOSURE_REASON,
        },
    },
    {
        "name": "coinxt",
        "lib": "coinxt",
        "lcb": ["coinxt/src/coinxt.lcb"],
        "ships": ["x86-linux", "x86_64-linux", "arm64-linux", "x86-win32",
                  "x86_64-win32", "universal-mac",
                  "wasm32-emscripten",
                  "arm64-android", "armv7-android", "x86_64-android",
                  "x86-android"],
        # coinxt is the one member whose shim lives under native/, not src/.
        "shim": "coinxt/native/coinxt.c",
        "prefix": "cnx_",
        "abi_header": "coinxt/native/coinxt.c",
        "abi_define": "CNX_ABI_VERSION",
        "abi_symbol": "cnx_abi_version",
        # src/coinxt.map keeps this at exactly the 43 shim exports; without it
        # the library would leak ~61 vendored trezor-crypto symbols, which is
        # the case coinxt's own copy of this gate was written to catch.
        "closure": {"elf": [], "pe": [], "macho": [],
                    "wasm": WASM_CLOSURE_REASON},
    },
    # duckdbxt joined 2026-11-30; its first release-binaries dispatch (run
    # 46690429266, 2026-12-01) landed the six desktop and four Android
    # libraries. It has no web build (its CMake refuses Emscripten;
    # docs/building.md says why).
    {
        "name": "duckdbxt",
        "lib": "duckdbxt",
        "lcb": ["duckdbxt/src/duckdbxt.lcb"],
        "ships": ["x86-linux", "x86_64-linux", "arm64-linux", "x86-win32",
                  "x86_64-win32", "universal-mac",
                  "arm64-android", "armv7-android", "x86_64-android",
                  "x86-android"],
        "shim": "duckdbxt/src/duckdb_shim.cpp",
        "prefix": "ddx_",
        "abi_header": "duckdbxt/src/duckdb_shim.cpp",
        "abi_define": "DDX_ABI_VERSION",
        "abi_symbol": "ddx_abi_version",
        # src/duckdbxt.map (GNU ld) and the derived -exported_symbols_list
        # (ld64) export ddx_* and nothing else: all of DuckDB and the
        # statically linked C++ runtime stay hidden (measured on the
        # x86_64-linux build, 2026-11-30: 43 dynamic symbols, every one
        # ddx_*).
        "closure": {"elf": [], "pe": [], "macho": [],
                    "wasm": "duckdbxt has no web build"},
    },
    # ocrxt joined 2026-11-30; its first release-binaries dispatch (run
    # 46690429266, 2026-12-01) landed the six desktop and four Android
    # libraries. It has no web build
    # (its CMake refuses Emscripten; docs/building.md says why).
    {
        "name": "ocrxt",
        "lib": "ocrxt",
        "lcb": ["ocrxt/src/ocrxt.lcb"],
        "ships": ["x86-linux", "x86_64-linux", "arm64-linux", "x86-win32",
                  "x86_64-win32", "universal-mac",
                  "arm64-android", "armv7-android", "x86_64-android",
                  "x86-android"],
        "shim": "ocrxt/src/ocr_shim.cpp",
        "prefix": "ocx_",
        "abi_header": "ocrxt/src/ocr_shim.cpp",
        "abi_define": "OCX_ABI_VERSION",
        "abi_symbol": "ocx_abi_version",
        # src/ocrxt.map (GNU ld) and the derived -exported_symbols_list
        # (ld64) export ocx_* and nothing else: Tesseract, Leptonica, the
        # image libraries and the statically linked C++ runtime stay hidden
        # (measured on the x86_64-linux build, 2026-11-30: 37 dynamic
        # symbols, every one ocx_*; DT_NEEDED libc, libm and the loader).
        "closure": {"elf": [], "pe": [], "macho": [],
                    "wasm": "ocrxt has no web build"},
    },
    {
        "name": "mssqlxt",
        "lib": "mssqlxt",
        "lcb": ["mssqlxt/src/mssqlxt.lcb"],
        # Joined 2026-11-30; its first release-binaries dispatch (run
        # 46690429266, 2026-12-01) landed both files, the shim and FreeTDS,
        # for the six desktop platforms and the four Android ABIs.
        "ships": ["x86-linux", "x86_64-linux", "arm64-linux", "x86-win32",
                  "x86_64-win32", "universal-mac",
                  "arm64-android", "armv7-android", "x86_64-android",
                  "x86-android"],
        "shim": "mssqlxt/src/mssql_shim.c",
        "prefix": "msx_",
        "abi_header": "mssqlxt/src/mssql_shim.c",
        "abi_define": "MSX_ABI_VERSION",
        "abi_symbol": "msx_abi_version",
        # src/mssqlxt.map (GNU ld) and the derived -exported_symbols_list
        # (ld64) export msx_* and nothing else, and the shim links nothing
        # of FreeTDS: it loads the companion below at run time (measured on
        # the x86_64-linux build, 2026-11-30: 44 dynamic symbols, every one
        # msx_*; DT_NEEDED libc only).
        "closure": {"elf": [], "pe": [], "macho": [],
                    "wasm": "mssqlxt has no web build"},
        # THE FIRST BUILT COMPANION (2026-11-30): freetds.<suffix>, FreeTDS's
        # DB-Library, made by the SAME build from a pinned commit and kept a
        # file of its own because it is LGPL and the shim is MIT. No pin
        # (nothing prebuilt to hash) and none of this member's exports: what
        # this gate holds is that it ships beside the shim or not at all,
        # and that its format is the platform's (built_companion_problems).
        # The installer holds it to every check the shim gets.
        "built_companions": ["freetds"],
    },
]

# onionxt is pure LiveCodeScript over a local Tor daemon and has no native
# library at all, so it is absent from the table on purpose - and
# `assert_table_covers_tree` below proves that "absent" means "has no
# src/code/", rather than "was forgotten".

PLATFORMS = {
    "x86-linux": ("so", "elf"),
    "x86_64-linux": ("so", "elf"),
    "arm64-linux": ("so", "elf"),
    # Android (added 2026-11-18), one id per ABI the OXT-Beyond standalone
    # builder packs (armv7, arm64, x86, x86_64: it copies
    # code/<arch>-android/<lib>.so into the APK as lib<lib>.so). ELF like the
    # Linux rows and read by the same reader; what makes a library ANDROID's
    # (the API level in its .note.android.ident, bionic's libraries and no
    # others in DT_NEEDED, 16 KB load alignment on the 64-bit ABIs) is
    # tools/install-release-binaries.py's question, asked where a library
    # enters the tree. Built by tools/build-android.sh; nothing on this host
    # loads one, so their ABI pins are decoded and never loader-confirmed.
    "arm64-android": ("so", "elf"),
    "armv7-android": ("so", "elf"),
    "x86_64-android": ("so", "elf"),
    "x86-android": ("so", "elf"),
    "x86-win32": ("dll", "pe"),
    "x86_64-win32": ("dll", "pe"),
    "universal-mac": ("dylib", "macho"),
    # The web IDE's engine (OXT-Beyond, EXPERIMENTAL since 2026-10-21) cannot
    # open a library, so it LINKS each one in: the member ships a static
    # archive holding one relocatable WebAssembly object (`emcc -r`) and a
    # `<lib>_web_exports()` table of every symbol its .lcb binds. Nothing on a
    # desktop reads this folder (the IDE's code-folder matcher wants a desktop
    # platform id, and the HTML5 builder's is "js"). Read by read_wasm_archive
    # and checked by check_wasm_archive below.
    "wasm32-emscripten": ("a", "wasm"),
}

# RETIRED 2026-08-23, kept as the dated record - nothing skips on this text
# any more. universal-mac was a WRITTEN EXEMPTION from the day this gate
# landed: reading it needs a third container reader (Mach-O, and a FAT one -
# both committed dylibs carry x86_64 and arm64), which `nm` on a Linux host
# cannot stand in for (it answers "file format not recognized"), and macOS was
# the one platform the suite could not rebuild for at all, so a red build here
# would have been a red build nobody could action. The parking reason expired
# in two steps, both on 2026-08-23: release-binaries.yml gained universal mac
# lanes for four members (both slices cross-compiled in one pass and asserted
# at birth - the naive arm64-only build that would regress a fat dylib to thin
# is exactly what those lanes refuse), and the reader (`read_macho_fat` below)
# landed the same day, so both committed dylibs now go through the same legs
# as every ELF and PE.
MAC_EXEMPTION = (
    "universal-mac WAS a written exemption until 2026-08-23; the fat Mach-O "
    "reader in this file now reads both committed dylibs, both slices each. "
    "See the comment above this string for the history of why it was parked"
)

# Written per member while the exemption stood, because the two dylibs were in
# DIFFERENT states and one text covering both would have stated as fact about
# box2dxt something only measured about sodiumxt. Updated 2026-08-23, the day
# the reader landed, so neither entry states something the gate now disproves
# on every run; nothing gates on this dict any more - the operative table for
# the one remaining per-member state is MAC_KNOWN_STALE below.
MAC_MEMBER_NOTE = {
    "sodiumxt":
        "was recorded stale (ABI 6, the hand-lipo'd 2026-08-08 build) with a "
        "MAC_KNOWN_STALE allowance that VERIFIED the record on every run; "
        "release run 12 (2026-08-27) refreshed the dylib to ABI 10, the "
        "allowance flipped to a stale excuse per its own design, and both it "
        "and the CLAUDE.md STALE row were deleted in the same change",
    "box2dxt":
        "this entry used to say \"nothing in this tree has ever read this "
        "dylib's export table ... UNVERIFIED\". False since 2026-08-23: the "
        "reader reads both slices' export tables on every run and every leg "
        "is enforced, so the README row's \"all 5 platforms\" claim is now "
        "checked here rather than taken on faith",
}

# A recorded-stale mac state, when one exists. The RECORD is the member's own
# platform table row; the number is PARSED out of it on every run, never
# hand-copied, because a hand-copied constant goes stale silently at the next
# bump - the exact failure build-preflight.py exists to prevent for the ABI
# macros, one document over. The flow in check_fat_macho: decoded == recorded
# means the KNOWN state (one SKIP, with the measured deltas); decoded == the
# source's define means the dylib was refreshed and this row is now a stale
# excuse (a hard failure until it is deleted); anything else is unrecorded
# skew (a hard failure, with all three numbers named). A member with no row
# here gets no allowance at all - its dylib is simply held to every leg.
#
# EMPTY since 2026-08-27, and the mechanism worked start to finish: sodiumxt's
# entry allowed the hand-lipo'd ABI-6 dylib (recorded in its CLAUDE.md
# platform table) from 2026-08-23 until release run 12 refreshed the dylib to
# ABI 10 - at which point the gate's own SKIP text flipped to "this row is now
# a STALE EXCUSE - delete it", which is this deletion. The dict stays so the
# next hand-built or interim mac binary has somewhere honest to be recorded.
MAC_KNOWN_STALE = {}

# Files that legitimately sit inside src/code/ without being a library.
NON_LIBRARY_FILES = {"MANIFEST.sha256", "README.md"}

# The one committed platform this host could actually LOAD, or None. Both halves
# matter: a 64-bit Python cannot dlopen a 32-bit .so, and this gate runs on
# Linux hosts where neither the mac dylibs nor the cross-built DLLs can be
# loaded. None simply means the ABI decoder runs unconfirmed on this host,
# which prints as a skip rather than passing silently.
if sys.platform.startswith("linux"):
    if os.uname().machine in ("aarch64", "arm64"):
        HOST_PLATFORM = "arm64-linux"
    else:
        HOST_PLATFORM = "x86_64-linux" if struct.calcsize("P") == 8 else "x86-linux"
else:
    HOST_PLATFORM = None


# --------------------------------------------------------------------------
# Source side.
# --------------------------------------------------------------------------

# The bind string the engine resolves: `binds to "c:<lib>><symbol>"`, with an
# optional `!<calling convention>` tail (505 of the tree's 639 binds carry
# `!cdecl`). The symbol stops at `!` or the closing quote, and it is taken
# VERBATIM - a decoration mismatch is a real bind failure, so it must read as a
# missing export rather than be normalised away into a pass.
#
# `c:>dlopen!cdecl` - an EMPTY library name - is a bind into the host PROCESS,
# not into a member library (box2dxt uses three of them to probe for its own
# .so at runtime). Requiring a non-empty name before `>` leaves those out,
# which is correct: no committed library is claimed to export them.
BIND_RE = re.compile(r'binds\s+to\s+"c:([A-Za-z0-9_.\-]+)>([^"!]+)')


def binds_from_lcb(paths, lib):
    """Every symbol the member's .lcb binds in ITS OWN library.

    A bind naming a DIFFERENT member's library would be a cross-member link
    this gate is not modelled for, so it is returned separately and refused by
    the caller rather than quietly ignored.
    """
    mine, foreign = set(), []
    for rel in paths:
        with open(os.path.join(ROOT, rel), encoding="utf-8") as fh:
            for lineno, line in enumerate(fh, 1):
                for target, symbol in BIND_RE.findall(line):
                    if target == lib:
                        mine.add(symbol)
                    else:
                        foreign.append(f"{rel}:{lineno} binds c:{target}>{symbol}")
    return mine, foreign


# An EXPORTED definition: `<type> <prefix>name(` at column 0.
#
# `static` is excluded and this is not a detail - it is coinxt's guard, carried
# here because box2dxt needs it for a different reason than coinxt did. coinxt's
# shim names internal helpers `cnx_fits_u32` because they share the file's
# prefix convention; box2d_lc.c defines `static int b2lc_world_create_internal`.
# Either way `static` means the symbol never reaches the dynamic table, so
# without this exclusion the source oracle would demand a symbol the library is
# CORRECT not to export - which is exactly what coinxt's copy reported on its
# first run.
def def_re(prefix):
    return re.compile(
        r"^(?!\s*static\b)[A-Za-z_][A-Za-z0-9_ *]*\b(%s[A-Za-z0-9_]+)\s*\("
        % re.escape(prefix), re.M)


def strip_comments(src):
    """Block and line comments out, so prose cannot look like a definition.

    Every member's shim names several of its own exports in its header comment,
    and coinxt's copy strips block comments for exactly that reason. Line
    comments are stripped too: `// int cnx_foo(...)` at column 0 would
    otherwise parse as a definition, and a false definition is a false FAILURE
    demanding a symbol nothing defines.
    """
    src = re.sub(r"/\*.*?\*/", "", src, flags=re.S)
    return re.sub(r"//[^\n]*", "", src)


def definitions_in(src, prefix):
    """The prefix-named, non-static functions `src` (comments already out)
    DEFINES at column 0: a declaration is not a definition.

    A shim may declare, at column 0, a helper that another of its member's
    files defines and keeps hidden: aixt's `aix_audio_decode_16k` and
    `aix_audio_free`, from aix_audio.c, which is compiled with hidden
    visibility. Read as definitions, those two failed this gate on the first
    libraries aixt ever committed (release run 46571526482, 2026-12-01: "the
    committed binary predates the source", over libraries built from that very
    source). So a match whose parameter list, its parentheses balanced, is
    followed by `;` is a prototype and is left out. Only that: whatever else
    follows (`{`, an attribute, `noexcept`) still counts, so this can never
    hide a definition, and a bind a prototype alone backs is still refused as
    one its source does not define.
    """
    # The C++ shims write `extern "C" BTX_API int BTX_CALL btx_foo(...)`. The
    # quotes are not in the type-token character class (widening it to admit
    # them would let string literals match), so the linkage specifier is
    # removed first. It carries no information the pattern needs: what it marks
    # is that the name is UNMANGLED, which is the only kind of name a bind
    # string can resolve anyway.
    src = re.sub(r'^extern\s+"C"\s+', "", src, flags=re.M)
    found = set()
    for m in def_re(prefix).finditer(src):
        depth, i = 1, m.end()
        while i < len(src) and depth:
            if src[i] == "(":
                depth += 1
            elif src[i] == ")":
                depth -= 1
            i += 1
        rest = src[i:].lstrip()
        if depth == 0 and rest.startswith(";"):
            continue
        found.add(m.group(1))
    return found


def shim_definitions(rel, prefix):
    """The prefix-named, non-static functions the shim defines at column 0."""
    with open(os.path.join(ROOT, rel), encoding="utf-8") as fh:
        return definitions_in(strip_comments(fh.read()), prefix)


def shim_abi(rel, define):
    """The ABI number the source declares."""
    with open(os.path.join(ROOT, rel), encoding="utf-8") as fh:
        src = fh.read()
    m = re.search(r"^\s*#\s*define\s+%s\s+(\d+)\s*$" % re.escape(define),
                  src, re.M)
    if m is None:
        sys.exit(f"{TAG}: no #define {define} in {rel} - the table is stale, "
                 f"fix it before trusting any other line of this report")
    return int(m.group(1))


# --------------------------------------------------------------------------
# Container readers. Each returns (exports:set, code_at:callable).
#
# `code_at(name)` hands back the first bytes of that export's machine code, or
# None if the name is not exported / its address is not in the file. It exists
# only for the ABI pin.
# --------------------------------------------------------------------------

def detect_format(path):
    with open(path, "rb") as fh:
        magic = fh.read(4)
    if magic[:4] == b"\x7fELF":
        return "elf"
    if magic[:2] == b"MZ":
        return "pe"
    if magic == b"!<ar":
        # An ar archive; only wasm32-emscripten commits one, and
        # read_wasm_archive refuses one that does not hold a wasm object.
        return "wasm"
    if magic in (b"\xfe\xed\xfa\xce", b"\xfe\xed\xfa\xcf",
                 b"\xce\xfa\xed\xfe", b"\xcf\xfa\xed\xfe",
                 b"\xca\xfe\xba\xbe", b"\xbe\xba\xfe\xca"):
        return "macho"
    return "unknown"


def read_elf(path):
    """Defined dynamic symbols of an ELF shared object, plus a code reader.

    We walk `.dynsym` through the SECTION headers rather than PT_DYNAMIC
    because the section header gives the symbol COUNT directly (sh_size /
    sh_entsize); recovering it from PT_DYNAMIC means walking DT_HASH's nchain
    or decoding DT_GNU_HASH's bucket array, which is more code for the same
    answer. All twelve committed ELF libraries retain their section headers
    (measured 2026-08-17); a stripped-of-sections library raises instead of
    quietly reporting an empty export set.
    """
    with open(path, "rb") as fh:
        image = fh.read()
    if image[:4] != b"\x7fELF":
        raise ReadError("no ELF magic")
    is32 = image[4] == 1
    if image[5] != 1:
        raise ReadError("big-endian ELF; every committed library is LSB")

    def u16(off):
        return struct.unpack_from("<H", image, off)[0]

    def u32(off):
        return struct.unpack_from("<I", image, off)[0]

    def uword(off):
        return u32(off) if is32 else struct.unpack_from("<Q", image, off)[0]

    if is32:
        e_phoff, e_shoff = uword(28), uword(32)
        e_phentsize, e_phnum = u16(42), u16(44)
        e_shentsize, e_shnum, e_shstrndx = u16(46), u16(48), u16(50)
    else:
        e_phoff, e_shoff = uword(32), uword(40)
        e_phentsize, e_phnum = u16(54), u16(56)
        e_shentsize, e_shnum, e_shstrndx = u16(58), u16(60), u16(62)
    if e_shnum == 0:
        raise ReadError("no section headers (stripped?), so .dynsym cannot be "
                        "located - refusing rather than reporting no exports")

    # PT_LOAD segments map a virtual address to a file offset; the two differ
    # by each segment's own (p_vaddr - p_offset).
    loads = []
    for i in range(e_phnum):
        base = e_phoff + i * e_phentsize
        if u32(base) != 1:                      # PT_LOAD
            continue
        if is32:
            loads.append((uword(base + 8), uword(base + 16), uword(base + 4)))
        else:
            loads.append((uword(base + 16), uword(base + 32), uword(base + 8)))

    def vaddr_to_offset(vaddr):
        for seg_vaddr, filesz, offset in loads:
            if seg_vaddr <= vaddr < seg_vaddr + filesz:
                return offset + vaddr - seg_vaddr
        return None

    sections = []
    for i in range(e_shnum):
        base = e_shoff + i * e_shentsize
        name_off, sh_type = u32(base), u32(base + 4)
        if is32:
            sh_offset, sh_size = uword(base + 16), uword(base + 20)
            sh_link, sh_entsize = u32(base + 24), uword(base + 36)
        else:
            sh_offset, sh_size = uword(base + 24), uword(base + 32)
            sh_link, sh_entsize = u32(base + 40), uword(base + 56)
        sections.append((name_off, sh_type, sh_offset, sh_size, sh_link,
                         sh_entsize))

    shstr = sections[e_shstrndx][2]

    def sec_name(name_off):
        end = image.find(b"\x00", shstr + name_off)
        return image[shstr + name_off:end].decode("ascii", "replace")

    dynsym = None
    for entry in sections:
        if entry[1] == 11 and sec_name(entry[0]) == ".dynsym":   # SHT_DYNSYM
            dynsym = entry
            break
    if dynsym is None:
        raise ReadError("no .dynsym section")
    _, _, sym_off, sym_size, strtab_index, entsize = dynsym
    if entsize == 0:
        raise ReadError(".dynsym declares sh_entsize 0")
    strtab_off = sections[strtab_index][2]

    exports, addresses = set(), {}
    for i in range(sym_size // entsize):
        base = sym_off + i * entsize
        st_name = u32(base)
        if is32:
            st_value = uword(base + 4)
            st_info, st_shndx = image[base + 12], u16(base + 14)
        else:
            st_info, st_shndx = image[base + 4], u16(base + 6)
            st_value = uword(base + 8)
        if st_name == 0 or st_shndx == 0:       # unnamed, or SHN_UNDEF (import)
            continue
        # STB_GLOBAL / STB_WEAK / STB_GNU_UNIQUE. A local dynamic symbol is not
        # something another object can bind to, so it is not an export.
        if (st_info >> 4) not in (1, 2, 10):
            continue
        end = image.find(b"\x00", strtab_off + st_name)
        name = image[strtab_off + st_name:end].decode("ascii", "replace")
        exports.add(name)
        addresses[name] = st_value

    machine = ELF_MACHINES.get(u16(18), "e_machine %#x" % u16(18))

    def code_at(name, count=16):
        vaddr = addresses.get(name)
        if vaddr is None:
            return None
        if machine == "armv7":
            # A 32-bit ARM function symbol carries its INSTRUCTION SET in bit
            # 0 of st_value (set: Thumb), not in the address: the code starts
            # at the even address either way. Read with the bit left on, a
            # Thumb function comes back one byte late, which is how the first
            # armv7-android survey read `b5 6f 46 ..` for `80 b5 6f 46 ..`.
            vaddr &= ~1
        offset = vaddr_to_offset(vaddr)
        if offset is None:
            return None
        return image[offset:offset + count]

    def thumb(name):
        """True when `name` is a Thumb function of a 32-bit ARM library."""
        return machine == "armv7" and bool(addresses.get(name, 0) & 1)

    # e_machine, so decode_abi reads an AArch64 library (arm64-linux, added
    # 2026-10-06) with the AArch64 decoder instead of the x86 one, and a
    # 32-bit ARM one (armv7-android, 2026-11-18) with its own.
    code_at.machine = machine
    code_at.thumb = thumb

    return exports, code_at


ELF_MACHINES = {0x03: "x86", 0x28: "armv7", 0x3E: "x86_64", 0xB7: "arm64"}


# COFF Machine values this file reads (winnt.h IMAGE_FILE_MACHINE_*). The
# guarded-shape decoder below is written per machine, so an image of any other
# machine gets a named refusal from it rather than an x86 reading.
PE_MACHINES = {0x014C: "x86", 0x8664: "x64"}

# IMAGE_SCN_MEM_EXECUTE / IMAGE_SCN_MEM_WRITE, the two section characteristics
# the guarded-shape decoder asks about.
SCN_EXECUTE = 0x20000000
SCN_WRITE = 0x80000000

# IMAGE_DIRECTORY_ENTRY_LOAD_CONFIG, and where IMAGE_LOAD_CONFIG_DIRECTORY
# keeps SecurityCookie: the VA of the /GS cookie the CRT initialises, which is
# the image's own record of it (winnt.h; PE32 at +0x3C, PE32+ at +0x58, each a
# pointer-sized field).
LOAD_CONFIG_INDEX = 10
SECURITY_COOKIE_FIELD = {"x86": (0x3C, 4), "x64": (0x58, 8)}


class PeImage:
    """One parsed PE image: its EXPORT NAME TABLE, and a code reader.

    The parse is carried from `coinxt/tools/package-extension.py`'s
    `read_pe_exports`, whose reasoning holds unchanged and is worth repeating
    at the point of reuse: we read the [Ordinal/Name Pointer] table, which is
    the loader's own by-name binding table and therefore the exact thing an
    engine's `c:<lib>>name` bind resolves through - not a scan of the file for
    likely-looking strings, because a name occurs in a binary for many reasons
    and only its presence in THIS table means the loader can find it.
    Ordinal-only exports have no entry here, correctly: an export the engine
    cannot NAME is an export the member cannot use.

    What is added here is the ordinal table, which coinxt's copy does not read
    because it only needed the names. Walking name index -> ordinal ->
    AddressOfFunctions gives each export's code, and that is what makes the ABI
    pin reach a Windows DLL from a Linux host.

    A CLASS since 2026-09-25 (it was a function returning a closure), because
    the MSVC guarded shape (`decode_msvc_guarded`) needs three facts beyond an
    export's first bytes: the COFF machine, the section map with each
    section's characteristics, and the load-config directory's SecurityCookie.
    Calling the object is still `code_at(name, count)`, the contract read_elf's
    closure keeps, so check_member reads both formats the same way. The image
    bytes are held BY REFERENCE and read at decode time, never cached: that is
    what lets tools/test-binary-freshness.py flip one byte of a real DLL in
    place and re-ask the decoder, without re-parsing a 12 MB image per flip.
    """

    def __init__(self, image):
        self.data = image
        pe_off = self.u32(0x3c)
        if bytes(image[pe_off:pe_off + 4]) != b"PE\x00\x00":
            raise ReadError("no PE signature at e_lfanew (0x%x)" % pe_off)
        coff = pe_off + 4
        machine = self.u16(coff)
        self.machine = PE_MACHINES.get(machine, "0x%04x" % machine)
        section_count, optional_size = self.u16(coff + 2), self.u16(coff + 16)
        optional = coff + 20

        # PE32 and PE32+ differ by the width of four fields ahead of the data
        # directories, hence the 96/112 split. Getting it wrong reads the WRONG
        # directory, so this is a hard branch with no default.
        magic = self.u16(optional)
        if magic == 0x10b:
            dir_count_off, dir_off = optional + 92, optional + 96
            self.image_base = self.u32(optional + 28)
        elif magic == 0x20b:
            dir_count_off, dir_off = optional + 108, optional + 112
            self.image_base = (self.u32(optional + 24)
                               | self.u32(optional + 28) << 32)
        else:
            raise ReadError("unknown optional-header magic 0x%x" % magic)
        dir_count = self.u32(dir_count_off)
        if dir_count < 1:
            raise ReadError("the image declares no data directories")

        self.export_rva = self.u32(dir_off)
        self.export_size = self.u32(dir_off + 4)
        if dir_count > LOAD_CONFIG_INDEX:
            entry = dir_off + 8 * LOAD_CONFIG_INDEX
            self.load_config = (self.u32(entry), self.u32(entry + 4))
        else:
            self.load_config = (0, 0)

        self.sections = []
        section_table = optional + optional_size
        for index in range(section_count):
            base = section_table + index * 40
            # (VirtualAddress, VirtualSize, PointerToRawData, SizeOfRawData,
            #  Characteristics)
            self.sections.append((self.u32(base + 12), self.u32(base + 8),
                                  self.u32(base + 20), self.u32(base + 16),
                                  self.u32(base + 36)))

        self.exports, self.rvas = set(), {}
        if self.export_rva == 0 or self.export_size == 0:
            # A real answer, not an error: this DLL exports nothing. The caller
            # then reports every bind missing and refuses, which is the correct
            # verdict for a library that would bind none of them.
            return
        directory = self.rva_to_offset(self.export_rva)
        func_count = self.u32(directory + 20)
        name_count = self.u32(directory + 24)
        funcs_rva = self.u32(directory + 28)
        names_rva = self.u32(directory + 32)
        ords_rva = self.u32(directory + 36)
        if name_count == 0:
            return
        if name_count > 65535 or func_count > 65535:
            # PE ordinals are 16-bit, so a larger count is a corrupt field being
            # read as a length. Refuse rather than allocate on it.
            raise ReadError("implausible export count (%d names, %d functions)"
                            % (name_count, func_count))

        name_table = self.rva_to_offset(names_rva)
        ord_table = self.rva_to_offset(ords_rva)
        func_table = self.rva_to_offset(funcs_rva)
        for index in range(name_count):
            start = self.rva_to_offset(self.u32(name_table + 4 * index))
            end = image.find(b"\x00", start)
            if end < 0:
                raise ReadError("export name %d is not NUL-terminated" % index)
            name = bytes(image[start:end]).decode("ascii", "replace")
            self.exports.add(name)
            ordinal = self.u16(ord_table + 2 * index)
            if ordinal < func_count:
                self.rvas[name] = self.u32(func_table + 4 * ordinal)

    def u16(self, off):
        if off < 0 or off + 2 > len(self.data):
            raise ReadError("truncated: wanted 2 bytes at 0x%x" % off)
        return struct.unpack_from("<H", self.data, off)[0]

    def u32(self, off):
        if off < 0 or off + 4 > len(self.data):
            raise ReadError("truncated: wanted 4 bytes at 0x%x" % off)
        return struct.unpack_from("<I", self.data, off)[0]

    def section_of(self, rva):
        for entry in self.sections:
            vaddr, vsize, _raw_ptr, raw_size, _flags = entry
            if vaddr <= rva < vaddr + max(vsize, raw_size):
                return entry
        return None

    def rva_to_offset(self, rva):
        entry = self.section_of(rva)
        if entry is None:
            raise ReadError("RVA 0x%x is in no section" % rva)
        vaddr, _vsize, raw_ptr, raw_size, _flags = entry
        delta = rva - vaddr
        # Past SizeOfRawData the bytes exist only once the loader has
        # zero-filled them; there is nothing in the FILE to read.
        if delta >= raw_size:
            raise ReadError(
                "RVA 0x%x lands in a section's virtual-only tail" % rva)
        return raw_ptr + delta

    def export_rva_of(self, name):
        """The export's code RVA, or None for a missing name or a FORWARDER.

        An RVA inside the export directory's own range is a forwarder (the
        "OTHERDLL.func" string), not code. Decoding it would be decoding ASCII
        as instructions.
        """
        rva = self.rvas.get(name)
        if rva is None:
            return None
        if self.export_rva <= rva < self.export_rva + self.export_size:
            return None
        return rva

    def __call__(self, name, count=16):
        """code_at(name, count): the export's first bytes, or None."""
        rva = self.export_rva_of(name)
        if rva is None:
            return None
        try:
            offset = self.rva_to_offset(rva)
        except ReadError:
            return None
        return bytes(self.data[offset:offset + count])

    # The VA-level view decode_msvc_guarded reads through. The absolute and
    # RIP-relative operands inside the code are VAs (ImageBase + RVA), so the
    # decoder works in VAs and this class does the one subtraction.

    def export_va(self, name):
        rva = self.export_rva_of(name)
        return None if rva is None else self.image_base + rva

    def read_va(self, va, count):
        """Up to `count` bytes at `va`, never past its section's raw data;
        b"" where the VA has no bytes in the FILE."""
        rva = va - self.image_base
        entry = self.section_of(rva) if rva >= 0 else None
        if entry is None:
            return b""
        vaddr, _vsize, raw_ptr, raw_size, _flags = entry
        delta = rva - vaddr
        if delta >= raw_size:
            return b""
        take = min(count, raw_size - delta)
        return bytes(self.data[raw_ptr + delta:raw_ptr + delta + take])

    def _flags_of_va(self, va):
        rva = va - self.image_base
        entry = self.section_of(rva) if rva >= 0 else None
        return None if entry is None else entry[4]

    def is_exec_va(self, va):
        flags = self._flags_of_va(va)
        return flags is not None and bool(flags & SCN_EXECUTE)

    def is_writable_va(self, va):
        flags = self._flags_of_va(va)
        return flags is not None and bool(flags & SCN_WRITE)

    def security_cookie_va(self):
        """(VA, None) of the /GS cookie per the load-config directory, or
        (None, why). Read at call time, like the code bytes.

        The structure's OWN leading Size field decides whether SecurityCookie
        is present, not the data-directory entry's size: MSVC's PE32 images
        declare 0x40 in the directory entry and 0xC0 in the structure (the
        committed x86 DLLs do exactly that), and the structure's field is the
        one the loader reads.
        """
        rva, size = self.load_config
        if rva == 0 or size == 0:
            return None, "the image has no load-config directory"
        field = SECURITY_COOKIE_FIELD.get(self.machine)
        if field is None:
            return None, "no load-config layout for machine %s" % self.machine
        try:
            base = self.rva_to_offset(rva)
            declared = self.u32(base)
        except ReadError as exc:
            return None, "the load-config directory is unreadable (%s)" % exc
        at, width = field
        if declared < at + width:
            return None, ("the load-config structure declares %d bytes, too "
                          "few to hold SecurityCookie at +0x%x"
                          % (declared, at))
        if base + at + width > len(self.data):
            return None, "the load-config structure runs off the end of the file"
        cookie = struct.unpack_from("<I" if width == 4 else "<Q",
                                    self.data, base + at)[0]
        if cookie == 0:
            return None, "the load-config directory records no /GS cookie"
        return cookie, None


def read_pe(path):
    """(exports, code_at) for a PE file; code_at is the PeImage itself."""
    with open(path, "rb") as fh:
        image = PeImage(fh.read())
    return image.exports, image


# Mach-O CPU types, from <mach/machine.h>: CPU_ARCH_ABI64 (0x01000000) OR'd
# onto CPU_TYPE_X86 (7) and CPU_TYPE_ARM (12). `universal-mac` PROMISES
# exactly these two architectures - a fat file missing either is the
# thin-regression tools/install-release-binaries.py refuses at install time,
# refused here at commit time too.
MACHO_CPUS = {0x01000007: "x86_64", 0x0100000C: "arm64"}

LC_SYMTAB = 0x2
LC_SEGMENT_64 = 0x19


def read_macho_slice(blob, arch):
    """Defined external symbols of ONE 64-bit Mach-O slice, plus a code
    reader - the same (exports, code_at) contract read_elf and read_pe keep,
    per slice.

    Exports come from LC_SYMTAB's nlist_64 table: not a stab ((n_type & 0xE0)
    == 0, the debugger entries), external (N_EXT, 0x01 - something another
    image can bind), and defined in a section (N_SECT, (n_type & 0x0E) ==
    0x0E - an undefined external is an IMPORT). The loader's own by-name
    structure is strictly the export TRIE (LC_DYLD_INFO / LC_DYLD_EXPORTS_
    TRIE); the nlist walk is used here because it is a fraction of the code
    and, on these builds, the same answer - the release lanes pass no
    -exported_symbols_list (which is also what makes ld keep unlisted names
    GLOBAL in the nlist), and the set was cross-checked at landing
    (2026-08-23): box2dxt's slices carry exactly the shim's 370 definitions,
    sodiumxt's exactly 105 of today's 124, zero names beyond source on
    either. A divergence in the dangerous direction - a name here the trie
    does not carry - would be a name the shim does not define, and the
    closure leg fails on those.

    Every LC_SYMTAB offset is relative to the SLICE, not the fat file; the
    caller hands this function the slice's own bytes, so they are used as-is.
    """
    if len(blob) < 32:
        raise ReadError(f"{arch} slice: truncated before mach_header_64")
    magic = struct.unpack_from("<I", blob, 0)[0]
    if magic != 0xFEEDFACF:
        raise ReadError(f"{arch} slice: magic 0x%08x is not MH_MAGIC_64 - "
                        f"both promised architectures are 64-bit "
                        f"little-endian, so anything else is the wrong "
                        f"binary" % magic)
    ncmds = struct.unpack_from("<I", blob, 16)[0]

    symtab = None
    segments = []
    off = 32                                  # mach_header_64 is 8 u32s
    for index in range(ncmds):
        if off + 8 > len(blob):
            raise ReadError(f"{arch} slice: load command {index} runs off "
                            f"the end of the slice")
        cmd, cmdsize = struct.unpack_from("<II", blob, off)
        if cmdsize < 8 or off + cmdsize > len(blob):
            raise ReadError(f"{arch} slice: load command {index} declares "
                            f"an implausible cmdsize {cmdsize}")
        if cmd == LC_SYMTAB:
            if cmdsize < 24:
                raise ReadError(f"{arch} slice: LC_SYMTAB shorter than its "
                                f"own fixed layout")
            symtab = struct.unpack_from("<IIII", blob, off + 8)
        elif cmd == LC_SEGMENT_64:
            if cmdsize < 72:
                raise ReadError(f"{arch} slice: LC_SEGMENT_64 shorter than "
                                f"its own fixed layout")
            # segname[16] at +8; vmaddr/vmsize/fileoff/filesize at +24. All
            # segments join the address map (like the ELF reader's PT_LOAD
            # walk); only filesize counts, because past it the bytes exist
            # only once the loader has zero-filled them.
            vmaddr, _vmsize, fileoff, filesize = struct.unpack_from(
                "<QQQQ", blob, off + 24)
            segments.append((vmaddr, filesize, fileoff))
        off += cmdsize
    if symtab is None:
        raise ReadError(f"{arch} slice: no LC_SYMTAB, so the symbol table "
                        f"cannot be located - refusing rather than "
                        f"reporting no exports")
    symoff, nsyms, stroff, strsize = symtab
    if symoff + 16 * nsyms > len(blob) or stroff + strsize > len(blob):
        raise ReadError(f"{arch} slice: LC_SYMTAB points outside the slice")

    exports, addresses = set(), {}
    for index in range(nsyms):
        base = symoff + 16 * index
        n_strx, n_type, _n_sect, _n_desc, n_value = struct.unpack_from(
            "<IBBHQ", blob, base)
        if n_type & 0xE0:                     # N_STAB
            continue
        if not (n_type & 0x01):               # not N_EXT
            continue
        if (n_type & 0x0E) != 0x0E:           # not N_SECT: an import
            continue
        if n_strx >= strsize:
            raise ReadError(f"{arch} slice: symbol {index} names a string "
                            f"offset outside the string table")
        end = blob.find(b"\x00", stroff + n_strx, stroff + strsize)
        if end < 0:
            raise ReadError(f"{arch} slice: symbol {index}'s name is not "
                            f"NUL-terminated inside the string table")
        name = blob[stroff + n_strx:end].decode("ascii", "replace")
        # Mach-O prepends `_` to every C symbol; the bind string and the shim
        # both spell the name WITHOUT it, so exactly one leading underscore
        # is stripped.
        if name.startswith("_"):
            name = name[1:]
        exports.add(name)
        addresses[name] = n_value

    def code_at(name, count=16):
        # n_value is a vmaddr (unslid; these dylibs' __TEXT starts at 0).
        # Map it through the segment table exactly as the ELF reader maps
        # st_value through PT_LOAD.
        vmaddr = addresses.get(name)
        if vmaddr is None:
            return None
        for seg_vmaddr, filesize, fileoff in segments:
            if seg_vmaddr <= vmaddr < seg_vmaddr + filesize:
                offset = fileoff + vmaddr - seg_vmaddr
                return blob[offset:offset + count]
        return None

    return exports, code_at


def read_macho_fat(path):
    """Both slices of a universal (fat) Mach-O: [(arch, exports, code_at)].

    The fat HEADER is big-endian even though both slices inside it are
    little-endian 64-bit images - the one place Mach-O keeps network order.
    Layout: magic u32 (0xCAFEBABE), nfat_arch u32, then per slice a fat_arch
    of five u32s (cputype, cpusubtype, offset, size, align). This is the same
    layout tools/install-release-binaries.py's `fat_archs` reads at install
    time; it is REIMPLEMENTED here rather than imported because this gate
    stays self-contained the way its ELF and PE readers already are - and
    because that tool needs only the arch names, while this one extracts the
    slices themselves.

    Raises ReadError on anything short of two well-formed slices, one per
    promised architecture. A thin Mach-O gets its own message: it is the
    naive single-arch build the install tool refuses, named as such.
    """
    with open(path, "rb") as fh:
        image = fh.read()
    if len(image) < 8:
        raise ReadError("truncated before the fat header")
    magic = struct.unpack_from(">I", image, 0)[0]
    if magic in (0xFEEDFACE, 0xFEEDFACF, 0xCEFAEDFE, 0xCFFAEDFE):
        raise ReadError(
            "a THIN Mach-O where universal-mac promises a fat one - the "
            "single-architecture build tools/install-release-binaries.py "
            "refuses at install time, refused here at commit time too")
    if magic != 0xCAFEBABE:
        raise ReadError("magic 0x%08x is not FAT_MAGIC" % magic)
    nfat = struct.unpack_from(">I", image, 4)[0]
    if not 0 < nfat <= 16:
        # A real fat file has a handful of slices; a larger count is a
        # corrupt field being read as a length.
        raise ReadError("implausible fat_arch count %d" % nfat)
    slices = {}
    for index in range(nfat):
        base = 8 + 20 * index
        if base + 20 > len(image):
            raise ReadError("fat header truncated at slice %d" % index)
        cputype, _cpusub, offset, size, _align = struct.unpack_from(
            ">IIIII", image, base)
        arch = MACHO_CPUS.get(cputype)
        if arch is None:
            raise ReadError("slice %d has cputype 0x%08x, which is neither "
                            "x86_64 nor arm64 - not an architecture "
                            "universal-mac promises, so not one this gate "
                            "will guess about" % (index, cputype))
        if offset + size > len(image):
            raise ReadError(f"{arch} slice claims bytes [{offset}, "
                            f"{offset + size}) but the file ends at "
                            f"{len(image)} - truncated")
        if arch in slices:
            raise ReadError(f"two {arch} slices - legal in the format, and "
                            f"not something any build in this tree produces")
        slices[arch] = image[offset:offset + size]
    missing = sorted(set(MACHO_CPUS.values()) - set(slices))
    if missing:
        raise ReadError("no %s slice - universal-mac PROMISES both x86_64 "
                        "and arm64, and a fat container carrying one loads "
                        "for whoever built it and for nobody else"
                        % " or ".join(missing))
    out = []
    for arch in sorted(slices):               # deterministic order
        exports, code_at = read_macho_slice(slices[arch], arch)
        out.append((arch, exports, code_at))
    return out



# --------------------------------------------------------------------------
# The web archive (wasm32-emscripten), new 2026-10-21.
#
# A static archive is not a loaded library: nothing is "exported" until the
# web IDE's engine links it. So the legs read what the LINK will see: the
# object's symbol table (the defined, non-local functions are what a bind can
# reach), the data section (the `<lib>_web_exports` table's names are its
# NUL-terminated strings: the engine looks a bind up by them, so a bind whose
# name is not there fails in the browser even when the function is linked),
# and the code section (the ABI constant). The formats are the ar header
# (System V / GNU) and WebAssembly's object-file conventions
# (github.com/WebAssembly/tool-conventions, Linking.md: the `linking` custom
# section, version 2, and its WASM_SYMBOL_TABLE subsection). Reimplemented
# here, not imported, for the reason read_macho_fat gives.
# --------------------------------------------------------------------------

WASM_MAGIC = b"\0asm\x01\0\0\0"
WASM_SYMTAB = 8
WASM_FLAG_LOCAL, WASM_FLAG_UNDEFINED, WASM_FLAG_EXPLICIT_NAME = 0x2, 0x10, 0x40


def _uleb(data, pos):
    result = shift = 0
    while True:
        if pos >= len(data):
            raise ReadError("a LEB128 number runs off the end")
        byte = data[pos]
        pos += 1
        result |= (byte & 0x7f) << shift
        if not byte & 0x80:
            return result, pos
        shift += 7


def _sleb(data, pos):
    result = shift = 0
    while True:
        if pos >= len(data):
            raise ReadError("a LEB128 number runs off the end")
        byte = data[pos]
        pos += 1
        result |= (byte & 0x7f) << shift
        shift += 7
        if not byte & 0x80:
            if byte & 0x40:
                result -= 1 << shift
            return result, pos


def ar_objects(image):
    """The (name, bytes) members of an ar archive, its index and long-name
    table left out."""
    if not image.startswith(b"!<arch>\n"):
        raise ReadError("not an ar archive")
    members, names, pos = [], b"", 8
    while pos < len(image):
        header = image[pos:pos + 60]
        if len(header) < 60 or header[58:60] != b"`\n":
            raise ReadError("an ar member header is cut short or malformed")
        name = header[0:16].rstrip(b" ")
        size = int(header[48:58].strip())
        body = image[pos + 60:pos + 60 + size]
        if len(body) != size:
            raise ReadError("an ar member runs past the end of the file")
        pos += 60 + size + (size & 1)
        if name in (b"/", b"/SYM64/", b"__.SYMDEF", b"__.SYMDEF SORTED"):
            continue
        if name == b"//":
            names = body
            continue
        if name.startswith(b"/") and name[1:].isdigit():
            start = int(name[1:])
            name = names[start:names.index(b"/\n", start)]
        elif name.endswith(b"/"):
            name = name[:-1]
        members.append((name.decode("utf-8", "replace"), body))
    return members


def read_wasm_object(obj):
    """Functions, data strings and function bodies of one wasm object.

    Returns (exports, strings, body_of): the names of the defined, non-local
    function symbols; every NUL-terminated printable string in the data
    segments; and body_of(name) -> that function's code bytes or None.
    """
    if not obj.startswith(WASM_MAGIC):
        raise ReadError("the archive member is not a WebAssembly object")
    pos, imported, bodies, data, symtab = 8, 0, None, b"", None
    while pos < len(obj):
        section_id = obj[pos]
        size, start = _uleb(obj, pos + 1)
        body = obj[start:start + size]
        if len(body) != size:
            raise ReadError("section %d runs past the end" % section_id)
        pos = start + size
        if section_id == 2:                      # imports
            count, p = _uleb(body, 0)
            for _ in range(count):
                for _field in range(2):
                    n, p = _uleb(body, p)
                    p += n
                kind = body[p]
                p += 1
                if kind == 0:                    # function: a type index
                    imported += 1
                    _, p = _uleb(body, p)
                elif kind == 1:                  # table: reftype + limits
                    p += 1
                    flags, p = _uleb(body, p)
                    _, p = _uleb(body, p)
                    if flags & 1:
                        _, p = _uleb(body, p)
                elif kind == 2:                  # memory: limits
                    flags, p = _uleb(body, p)
                    _, p = _uleb(body, p)
                    if flags & 1:
                        _, p = _uleb(body, p)
                elif kind == 3:                  # global: valtype + mut
                    p += 2
                elif kind == 4:                  # tag: attribute + type
                    p += 1
                    _, p = _uleb(body, p)
                else:
                    raise ReadError("import kind %d is not one this reader "
                                    "knows" % kind)
        elif section_id == 10:                   # code
            count, p = _uleb(body, 0)
            bodies = []
            for _ in range(count):
                n, p = _uleb(body, p)
                bodies.append(body[p:p + n])
                p += n
        elif section_id == 11:                   # data
            count, p = _uleb(body, 0)
            chunks = []
            for _ in range(count):
                mode, p = _uleb(body, p)
                if mode in (0, 2):
                    if mode == 2:
                        _, p = _uleb(body, p)
                    # The offset expression: one constant instruction, `end`.
                    p += 1
                    _, p = _sleb(body, p)
                    p += 1
                n, p = _uleb(body, p)
                chunks.append(body[p:p + n])
                p += n
            data = b"\0".join(chunks)
        elif section_id == 0:
            n, p = _uleb(body, 0)
            if body[p:p + n] == b"linking":
                symtab = _wasm_symtab(body, p + n)
    if symtab is None:
        raise ReadError("no linking section with a symbol table - not a "
                        "relocatable object (emcc -r)")
    if bodies is None:
        raise ReadError("no code section")
    exports, index_of = set(), {}
    for kind, flags, index, name in symtab:
        if kind != 0 or flags & WASM_FLAG_UNDEFINED or name is None:
            continue
        index_of.setdefault(name, index)
        if not flags & WASM_FLAG_LOCAL:
            exports.add(name)
    strings = {s.decode("ascii") for s in data.split(b"\0")
               if s and all(32 < c < 127 for c in s)}

    def body_of(name):
        index = index_of.get(name)
        if index is None or not imported <= index < imported + len(bodies):
            return None
        return bodies[index - imported]

    return exports, strings, body_of


def _wasm_symtab(body, p):
    version, p = _uleb(body, p)
    if version != 2:
        raise ReadError("linking section version %d, not 2" % version)
    while p < len(body):
        sub_type = body[p]
        sub_len, q = _uleb(body, p + 1)
        p = q + sub_len
        if sub_type != WASM_SYMTAB:
            continue
        payload, symbols = body[q:p], []
        count, r = _uleb(payload, 0)
        for _ in range(count):
            kind = payload[r]
            flags, r = _uleb(payload, r + 1)
            index = name = None
            if kind in (0, 2, 4, 5):             # function, global, tag, table
                index, r = _uleb(payload, r)
                if not flags & WASM_FLAG_UNDEFINED or flags & WASM_FLAG_EXPLICIT_NAME:
                    n, r = _uleb(payload, r)
                    name = payload[r:r + n].decode("utf-8")
                    r += n
            elif kind == 1:                      # data
                n, r = _uleb(payload, r)
                name = payload[r:r + n].decode("utf-8")
                r += n
                if not flags & WASM_FLAG_UNDEFINED:
                    for _field in range(3):
                        _, r = _uleb(payload, r)
            elif kind == 3:                      # section
                _, r = _uleb(payload, r)
            else:
                raise ReadError("symbol kind %d is not one this reader "
                                "knows" % kind)
            symbols.append((kind, flags, index, name))
        return symbols
    raise ReadError("the linking section has no symbol table")


def read_wasm_archive(path):
    """The one wasm object of a web archive, read (read_wasm_object)."""
    with open(path, "rb") as fh:
        image = fh.read()
    objects = [m for m in ar_objects(image) if m[1].startswith(b"\0asm")]
    if len(objects) != 1:
        # The contract is ONE object (`emcc -r` over the shim and its
        # library): OXT-Beyond localises every symbol but the table's in it,
        # which it can only do for the object it links whole.
        raise ReadError("%d WebAssembly objects in the archive, where the "
                        "web contract is exactly one (`emcc -r`)"
                        % len(objects))
    return read_wasm_object(objects[0][1])


def decode_wasm_constant(code):
    """`i32.const N ; end` with no locals -> N, else None.

    The whole body of a constant function at -Os: a zero local-declaration
    count, the constant, and the function's `end`. Nothing else reads, for the
    reason decode_return_constant gives.
    """
    if not code or code[0] != 0:
        return None
    if len(code) < 3 or code[1] != 0x41:
        return None
    try:
        value, p = _sleb(code, 2)
    except ReadError:
        return None
    if code[p:] != b"\x0b":
        return None
    return value


def check_wasm_archive(member, path, where, binds, defs, want_abi,
                       problems, skips, stats):
    """Every leg for one web archive. Returns 1 when it was read, else 0."""
    try:
        exports, strings, body_of = read_wasm_archive(path)
    except ReadError as exc:
        problems.append(f"{where}: a web archive whose symbols could not be "
                        f"read ({exc}) - a library whose exports cannot be "
                        f"established is what this gate exists to stop")
        return 0
    stats["libs"] += 1
    stats["wasm"] = stats.get("wasm", 0) + 1

    # Legs 1-3, as every other container.
    check_export_legs(member, where, "wasm", binds, defs, exports,
                      problems, skips, stats)

    # Leg W: the table the engine looks binds up in. Its function must be
    # there, and so must every bound name, or the bind fails in the browser
    # with the function linked in and unreachable.
    table = f"{member['lib']}_web_exports"
    if table not in exports:
        problems.append(f"{where}: defines no global {table}() - the web "
                        f"IDE's engine registers the library through it, so "
                        f"without it no bind of this member resolves on the "
                        f"web")
    unlisted = sorted(binds - strings)
    if unlisted:
        problems.append(f"{where}: {table}()'s table does not name "
                        f"{len(unlisted)} symbol(s) the .lcb binds, e.g. "
                        f"{unlisted[:6]} - the archive was built from an "
                        f"older .lcb; rebuild it (the table is generated from "
                        f"the .lcb)")

    # Leg 4: the ABI pin.
    decoded = decode_wasm_constant(body_of(member["abi_symbol"]) or b"")
    if decoded is None:
        skips.append(f"{where} ABI pin - {member['abi_symbol']}'s body is not "
                     f"`i32.const N ; end`, and anything looser would be a "
                     f"guess")
    else:
        stats["abi"] += 1
        if decoded != want_abi:
            problems.append(
                f"{where}: {member['abi_symbol']}() returns {decoded} but "
                f"{member['abi_header']} defines {member['abi_define']} "
                f"{want_abi} - the committed archive predates an ABI change")
    return 1


def read_container(path, fmt):
    if fmt == "elf":
        return read_elf(path)
    if fmt == "pe":
        return read_pe(path)
    # macho does not go through here: a fat file is per-slice (exports,
    # code_at) PAIRS, and flattening them would hide exactly the cross-slice
    # disagreements check_fat_macho exists to catch.
    raise ReadError("no reader for format %r" % fmt)


# --------------------------------------------------------------------------
# The ABI pin.
# --------------------------------------------------------------------------

# `endbr64` / `endbr32`: an Intel CET landing pad the toolchain puts at the top
# of every indirectly-callable function. It is not part of the value.
ENDBR = (b"\xf3\x0f\x1e\xfa", b"\xf3\x0f\x1e\xfb")

# `push rbp ; mov rbp, rsp` - the frame-pointer prologue clang emits at -O0
# even for a leaf constant function. Its epilogue is `pop rbp` (0x5d) before
# the `ret`.
FRAME_X86_64 = b"\x55\x48\x89\xe5"

# `push ebp ; mov ebp, esp ; and esp, -4` and its epilogue `mov esp, ebp ;
# pop ebp ; ret`: the frame the Android NDK's clang gives a 32-bit x86
# function under the NDK's CMake toolchain, which keeps the frame pointer
# (-fno-omit-frame-pointer, for the platform's unwinder) and realigns the
# stack. The realignment is `83 e4 fc` exactly: a different mask is a
# different function shape and reads None.
FRAME_X86_ANDROID = b"\x55\x89\xe5\x83\xe4\xfc"
LEAVE_X86_ANDROID = b"\x89\xec\x5d\xc3"


def decode_return_constant(code):
    """`[endbr] mov eax, imm32 ; ret` -> imm32, else None.

    Deliberately the narrowest possible decoder. Every one of these functions
    is `int x_abi_version(void) { return N; }`, and every leaf build emits
    exactly this pair; the MSVC builds of the three C++ shims keep their
    try/catch guard's frame and put the `mov eax` inside it. Searching the
    body for a `b8` byte would "work" on those and would also match the first
    immediate of any other function that happened to be laid out that way -
    enetxt's x64 DLL carries a second `mov eax, imm32` two instructions later,
    its catch path's -6 - so this returns None instead, and the caller tries
    the one other exact shape it knows (decode_msvc_guarded, for a PE) or
    SKIPS with the member named. A wrong ABI number reported confidently is
    worse than no ABI number: it is the coinxt-constant-gate lesson (a gate
    that overstates its coverage answers the question nobody asks twice).

    A second exact shape was ADDED 2026-08-23, when the Mach-O reader landed:
    `push rbp ; mov rbp,rsp ; mov eax, imm32 ; pop rbp ; ret`, which is what
    the mac release lanes' clang emits at -O0 (frame pointer kept, no stack
    check - measured on both committed dylibs' x86_64 slices). It is still an
    exact instruction sequence with nothing variable but the immediate, not a
    scan; a /GS-style prologue still returns None.

    A third was ADDED 2026-11-18 with the Android rows: `push ebp ; mov ebp,
    esp ; and esp,-4 ; mov eax, imm32 ; mov esp,ebp ; pop ebp ; ret`, what the
    NDK's clang emits for x86-android under the NDK's CMake toolchain
    (measured on the six CMake members' builds; coinxt, built by its own
    build.sh without that toolchain's flags, is the plain leaf there). The
    same bargain: every byte fixed but the immediate.
    """
    if code is None:
        return None
    start = 4 if code[:4] in ENDBR else 0
    if len(code) >= start + 6 and code[start] == 0xB8 and code[start + 5] == 0xC3:
        return struct.unpack_from("<I", code, start + 1)[0]
    if (code[start:start + 4] == FRAME_X86_64 and len(code) >= start + 11
            and code[start + 4] == 0xB8 and code[start + 9] == 0x5D
            and code[start + 10] == 0xC3):
        return struct.unpack_from("<I", code, start + 5)[0]
    if (code[start:start + 6] == FRAME_X86_ANDROID and len(code) >= start + 15
            and code[start + 6] == 0xB8
            and code[start + 11:start + 15] == LEAVE_X86_ANDROID):
        return struct.unpack_from("<I", code, start + 7)[0]
    return None


# AArch64 fixed-width instructions, little-endian u32s.
RET_ARM64 = 0xD65F03C0
NOP_ARM64 = 0xD503201F


def decode_return_constant_arm64(code):
    """`MOVZ w0, #imm16 ; RET` -> imm16, else None.

    The arm64 half of the same bargain decode_return_constant strikes: the
    narrowest decoder that reads the committed code, and None (a named SKIP)
    for anything else. The MOVZ match is (insn & 0xFFE0001F) == 0x52800000 -
    the mask pins sf=0 (32-bit), opc=MOVZ, hw=0 (no shift) and Rd=w0, so the
    imm16 at bits 20:5 IS the value the function returns. RET must be the
    very next instruction (it is, on both committed slices) or separated only
    by NOPs: any other intervening instruction could rewrite w0, and decoding
    past one would be the confident wrong answer this file refuses everywhere
    else.
    """
    if code is None or len(code) < 8:
        return None
    insn = struct.unpack_from("<I", code, 0)[0]
    if (insn & 0xFFE0001F) != 0x52800000:
        return None
    for off in range(4, len(code) - 3, 4):
        nxt = struct.unpack_from("<I", code, off)[0]
        if nxt == RET_ARM64:
            return (insn >> 5) & 0xFFFF
        if nxt != NOP_ARM64:
            return None
    return None


# 32-bit ARM (armv7-android, added 2026-11-18). Two instruction sets, and the
# symbol says which (read_elf's `thumb`), so each shape is tried only on the
# code it could be: the NDK's CMake toolchain builds Thumb-2 (six members),
# coinxt's own build.sh builds ARM.
#
#   Thumb: push {r7, lr} ; mov r7, sp ; movs r0, #imm8 ; pop {r7, pc}
#   ARM:   push {r11, lr} ; mov r11, sp ; mov r0, #imm8 ; pop {r11, pc}
#
# Both keep a frame for a leaf (the NDK asks for one, for the platform's
# unwinder), so neither is the two-instruction leaf of the other
# architectures; both are still exact sequences with one variable byte.
THUMB_FRAME = b"\x80\xb5\x6f\x46"            # b580 466f
THUMB_LEAVE = b"\x80\xbd"                    # bd80
ARM_FRAME = b"\x00\x48\x2d\xe9\x0d\xb0\xa0\xe1"   # e92d4800 e1a0b00d
ARM_LEAVE = b"\x00\x88\xbd\xe8"              # e8bd8800


def decode_return_constant_armv7(code, thumb):
    """The framed constant return of a 32-bit ARM function -> imm8, else None.

    `thumb` is the symbol's own bit 0, never a guess from the bytes: the same
    four bytes are different instructions in the two sets, and a decoder that
    tried both would read an ARM function as Thumb whenever the bytes
    happened to fit. The immediates are the plain 8-bit forms only (Thumb
    `movs r0, #imm8` is 0x20NN; ARM `mov r0, #imm8` with a zero rotation is
    0xE3A000NN), which bounds the ABI numbers this reads at 255 - a member
    that gets there has its shape refused by name, not misread.
    """
    if code is None:
        return None
    if thumb:
        if (len(code) >= 8 and code[:4] == THUMB_FRAME and code[5] == 0x20
                and code[6:8] == THUMB_LEAVE):
            return code[4]
        return None
    if (len(code) >= 16 and code[:8] == ARM_FRAME
            and code[9:12] == b"\x00\xa0\xe3" and code[12:16] == ARM_LEAVE):
        return code[8]
    return None


# --------------------------------------------------------------------------
# The MSVC guarded shape (added 2026-09-25).
#
# torrentxt's, enetxt's and datachannelxt's Windows DLLs were this file's six
# ABI SKIPs from 2026-08-17 to 2026-09-25, and the reason they printed ("a
# stack-check prologue") was only half the story. Each `x_abi_version` is
# `return N;` inside the shim's exception-firewall guard (suite rule 2:
# BTX_GUARD_INT, ENX_GUARD_INT, DCX_GUARD_INT, each a try/catch). GCC and
# clang fold that try/catch away, which is why every ELF and mac slice of the
# same function is a leaf. MSVC does NOT: it keeps the guard's frame. Measured
# on the 2026-09-12 DLLs (release run 34657390798), by this file's PE reader
# and by GNU objdump's pei-i386 / pei-x86-64 disassembly, which agree
# instruction for instruction - all three x86 DLLs emit one shape and all
# three x64 DLLs another, differing only in addresses, the value, and (x64)
# the frame size and its encoding, the cookie slot and the catch continuation:
#
#   x86 (C++ EH registration on FS:[0], carrying the /GS cookie):
#     55 / 8b ec              push ebp ; mov ebp, esp
#     6a ff                   push -1              EH state: no try active
#     68 <handler>            push __ehhandler$x_abi_version
#     64 a1 00 00 00 00 / 50  mov eax, fs:[0] ; push eax
#     a1 <cookie>             mov eax, [__security_cookie]
#     33 c5 / 50              xor eax, ebp ; push eax
#     8d 45 f4                lea eax, [ebp-0Ch]
#     64 a3 00 00 00 00       mov fs:[0], eax      frame registered
#     b8 <N>                  mov eax, N           <- THE RETURN VALUE
#     8b 4d f4                mov ecx, [ebp-0Ch]
#     64 89 0d 00 00 00 00    mov fs:[0], ecx      frame unregistered
#     59 / 8b e5 / 5d / c3    pop ecx ; mov esp, ebp ; pop ebp ; ret
#
#   x64 (a /GS-cookie frame; the catch handlers live in .pdata/.xdata):
#     48 83 ec <f8> | 48 81 ec <f32>   sub rsp, F
#     48 8b 05 <rel32>        mov rax, [rip+__security_cookie]
#     48 33 c4                xor rax, rsp
#     48 89 44 24 <s>         mov [rsp+S], rax
#     b8 <N>                  mov eax, N           <- THE RETURN VALUE
#     eb <L>                  jmp over the next instruction (L = its length)
#     33 c0 | b8 <E>          the CATCH CONTINUATION: return 0 (btx, dcx) or
#                             -6 (enx, ENX_ERR_THROWN); reached only when a
#                             catch funclet resumes here, never on this path
#     48 8b 4c 24 <s>         mov rcx, [rsp+S]
#     48 33 cc                xor rcx, rsp
#     e8 <rel32>              call __security_check_cookie
#     48 83 c4 <f8> | 48 81 c4 <f32>   add rsp, F
#     c3                      ret
#
# WHY THESE, AND ONLY THESE, DECODE WITH CONFIDENCE. In the x86 shape there is
# no branch and no call: control runs straight from entry to `ret`, and after
# `mov eax, N` nothing writes eax. In the x64 shape the one branch is the jmp,
# which must skip EXACTLY the continuation instruction (`eb 00` would fall into
# it and return 0 or -6 - the mutant tools/test-binary-freshness.py executes to
# show it), and the one call must be a __security_check_cookie that compares
# against the SAME cookie: its eight instructions are matched whole (below),
# and on the path that returns (`ret`) they write rcx and the flags, never
# rax. Its other exit jumps to __report_gsfailure, reached only when the
# frame's copy of the cookie no longer matches the global (a smashed stack) or
# the global's top 16 bits are set (which the CRT's cookie initialisation
# clears; the committed files' initial x64 cookie, 0x2B992DDFA232, passes),
# and this file does NOT decode it: /GS is DOCUMENTED to terminate the process
# there (__fastfail), so on that path the function returns no value at all,
# right or wrong.
#
# WHAT IS CHECKED THAT IS NOT A FIXED BYTE. Every operand that varies between
# builds is either tied to the image's own records or is provably off the
# returning path, and each is named here so a reader can see there is no
# third kind:
#   * the cookie operand (x86 absolute, x64 RIP-relative, and the one inside
#     __security_check_cookie) must be the load-config directory's
#     SecurityCookie VA - the image's own record of where its cookie lives;
#   * the call target must be in an executable section and must match the
#     __security_check_cookie shape exactly;
#   * S (the cookie slot) is the same in the store and the reload, and lies
#     inside the F-byte frame - a slot at or past F would overwrite the return
#     address and `ret` would go somewhere else. S is a disp8, which the CPU
#     SIGN-extends: 0x80 and above address BELOW rsp ([rsp-8] for 0xf8), so
#     they are refused as outside the frame rather than read as large offsets
#     (read unsigned, 0xf8 fitted a 0x100-byte frame; review, 2026-09-26);
#   * F is the same in the sub and the add, and in the same encoding - an
#     imm8 is sign-extended too, so `add rsp, 0x88` as imm8 is add rsp, -0x78
#     and would not release a `sub rsp, 0x88` written as imm32 - and is not
#     negative in either;
#   * L equals the continuation's own length;
#   * FREE, and why: the x86 handler (it runs only if an exception unwinds
#     through a frame whose EH state never leaves -1, so no catch here can
#     fire; it must still point into an executable section), the x64 catch
#     value E (skipped by the jmp), and the failure jmp's target inside
#     __security_check_cookie (off the returning path; must be executable).
#     The fixture flips every byte of both shapes and requires exactly this:
#     a flipped value byte decodes to the flipped value, a flipped free byte
#     either leaves the value unchanged or (an address moved out of executable
#     code) is refused, and every other flipped byte is a refusal.
# Anything else - another MSVC version adding `bnd` prefixes, a different
# frame, an extra instruction - is a SKIP that names the first byte that did
# not match, exactly as before.
# --------------------------------------------------------------------------

# One instruction per row: (mnemonic, fixed opcode bytes, operand) with the
# operand as "name:kind" (kind u8, u32, rel32) or None. A row may instead be a
# tuple of such rows - alternatives, tried in order, whose fixed bytes differ.
# The mnemonic is GNU objdump's (Intel syntax), so the fixture can hold the
# walk's instruction boundaries to an independent disassembler.
MSVC_GUARDED_X86 = (
    ("push", "55", None),
    ("mov", "8b ec", None),
    ("push", "6a ff", None),
    ("push", "68", "handler:u32"),
    ("mov", "64 a1 00 00 00 00", None),
    ("push", "50", None),
    ("mov", "a1", "cookie:u32"),
    ("xor", "33 c5", None),
    ("push", "50", None),
    ("lea", "8d 45 f4", None),
    ("mov", "64 a3 00 00 00 00", None),
    ("mov", "b8", "value:u32"),
    ("mov", "8b 4d f4", None),
    ("mov", "64 89 0d 00 00 00 00", None),
    ("pop", "59", None),
    ("mov", "8b e5", None),
    ("pop", "5d", None),
    ("ret", "c3", None),
)

MSVC_GUARDED_X64 = (
    (("sub", "48 83 ec", "frame:u8"), ("sub", "48 81 ec", "frame:u32")),
    ("mov", "48 8b 05", "cookie:rel32"),
    ("xor", "48 33 c4", None),
    ("mov", "48 89 44 24", "slot:u8"),
    ("mov", "b8", "value:u32"),
    ("jmp", "eb", "skip:u8"),
    (("xor", "33 c0", None), ("mov", "b8", "caught:u32")),
    ("mov", "48 8b 4c 24", "reload:u8"),
    ("xor", "48 33 cc", None),
    ("call", "e8", "check:rel32"),
    (("add", "48 83 c4", "unframe:u8"), ("add", "48 81 c4", "unframe:u32")),
    ("ret", "c3", None),
)

# __security_check_cookie as the committed x64 DLLs' CRT links it.
MSVC_CHECK_COOKIE_X64 = (
    ("cmp", "48 3b 0d", "cookie:rel32"),
    ("jne", "75 10", None),                 # to the failure jmp at +0x19
    ("rol", "48 c1 c1 10", None),
    ("test", "66 f7 c1 ff ff", None),       # the cookie's top 16 bits are 0
    ("jne", "75 01", None),                 # to the ror at +0x15
    ("ret", "c3", None),                    # THE returning path
    ("ror", "48 c1 c9 10", None),
    ("jmp", "e9", "fail:rel32"),            # __report_gsfailure, not followed
)

# Enough for the longest shape above (x64 with both imm32 forms and the
# five-byte continuation: 55 bytes; the x86 shape is 54), with room to spare;
# a shorter read is a named mismatch. tools/test-binary-freshness.py decodes
# a synthesized 55-byte vector, so a read cut below it fails there.
GUARDED_READ = 72


class ShapeRefused(Exception):
    """The bytes are not the shape; the message names the first deviation."""


def match_shape(code, rows, base_va, trace=None):
    """Walk `rows` over `code` (which starts at `base_va`).

    Returns ({operand name: value}, {alternative row index: chosen}, length).
    u8/u32 operands are unsigned; a rel32 operand is returned as the VA it
    RESOLVES to (the end of its instruction plus the signed displacement),
    since every rel32 in these shapes is the instruction's last field. With a
    `trace` list, appends (va, length, mnemonic) per instruction.
    """
    fields, chosen, pos = {}, {}, 0
    for index, row in enumerate(rows):
        alternatives = row if isinstance(row[0], tuple) else (row,)
        for choice, (mnemonic, fixed_hex, operand) in enumerate(alternatives):
            fixed = bytes.fromhex(fixed_hex)
            if bytes(code[pos:pos + len(fixed)]) == fixed:
                break
        else:
            wanted = " or ".join("`%s` (%s)" % (alt[1], alt[0])
                                 for alt in alternatives)
            found = bytes(code[pos:pos + 7]).hex(" ") or "no readable bytes"
            raise ShapeRefused("+0x%x: expected %s, found %s"
                               % (pos, wanted, found))
        if len(alternatives) > 1:
            chosen[index] = choice
        start = pos
        pos += len(fixed)
        if operand is not None:
            name, kind = operand.split(":")
            width = 1 if kind == "u8" else 4
            if pos + width > len(code):
                raise ShapeRefused("+0x%x: the %s operand runs past the "
                                   "readable bytes" % (pos, name))
            if kind == "u8":
                value = code[pos]
            elif kind == "u32":
                value = struct.unpack_from("<I", code, pos)[0]
            else:
                value = (base_va + pos + 4
                         + struct.unpack_from("<i", code, pos)[0])
            fields[name] = value
            pos += width
        if trace is not None:
            trace.append((base_va + start, pos - start, mnemonic))
    return fields, chosen, pos


def decode_msvc_guarded(mem, fn_va, trace=None):
    """(value, None) for an MSVC guarded `return N;`, else (None, why).

    `mem` is the VA-level view PeImage provides: machine, read_va,
    is_exec_va, is_writable_va, security_cookie_va (the fixture's recorded
    vectors provide the same five). See the block comment above for the two
    shapes and why each operand is safe. With a `trace` list, every decoded
    instruction is appended as (va, length, mnemonic), the called
    __security_check_cookie's included.
    """
    try:
        if mem.machine == "x86":
            return _decode_guarded_x86(mem, fn_va, trace), None
        if mem.machine == "x64":
            return _decode_guarded_x64(mem, fn_va, trace), None
        raise ShapeRefused("machine %s has no guarded shape here"
                           % mem.machine)
    except ShapeRefused as exc:
        return None, str(exc)


def _cookie_of(mem):
    cookie, why = mem.security_cookie_va()
    if cookie is None:
        raise ShapeRefused(why)
    if not mem.is_writable_va(cookie):
        raise ShapeRefused("the load config's SecurityCookie 0x%x is not in "
                           "a writable section" % cookie)
    return cookie


def _signed_imm(value, imm8):
    """An x64 `sub/add rsp` immediate as the CPU reads it: imm8 and imm32 are
    both sign-extended, so 0x88 is -0x78 as an imm8 and 0x88 as an imm32."""
    top = 0x80 if imm8 else 0x80000000
    signed = value - 2 * top if value >= top else value
    return "%s%#x (%s)" % ("-" if signed < 0 else "", abs(signed),
                           "imm8" if imm8 else "imm32")


def _decode_guarded_x86(mem, fn_va, trace):
    code = mem.read_va(fn_va, GUARDED_READ)
    fields, _, _ = match_shape(code, MSVC_GUARDED_X86, fn_va, trace)
    cookie = _cookie_of(mem)
    if fields["cookie"] != cookie:
        raise ShapeRefused("the prologue reads its cookie from 0x%x, not the "
                           "load config's SecurityCookie 0x%x"
                           % (fields["cookie"], cookie))
    if not mem.is_exec_va(fields["handler"]):
        raise ShapeRefused("the EH handler 0x%x is not in an executable "
                           "section" % fields["handler"])
    return fields["value"]


def _decode_guarded_x64(mem, fn_va, trace):
    code = mem.read_va(fn_va, GUARDED_READ)
    local = []
    fields, chosen, _ = match_shape(code, MSVC_GUARDED_X64, fn_va, local)
    frame, slot = fields["frame"], fields["slot"]
    if chosen[0] != chosen[10] or fields["unframe"] != frame:
        # Both immediates are printed as the CPU reads them (sign-extended),
        # because the equal-looking raw values of a mixed encoding are the
        # case this refusal exists for: imm32 0x88 against imm8 0x88 (-0x78).
        raise ShapeRefused("the epilogue releases a different frame than the "
                           "prologue allocates (sub rsp, %s; add rsp, %s)"
                           % (_signed_imm(frame, chosen[0] == 0),
                              _signed_imm(fields["unframe"], chosen[10] == 0)))
    if frame >= (0x80 if chosen[0] == 0 else 0x80000000):
        raise ShapeRefused("sub rsp, %#x is a negative immediate" % frame)
    if fields["reload"] != slot:
        raise ShapeRefused("the cookie is stored at [rsp+%#x] but reloaded "
                           "from [rsp+%#x]" % (slot, fields["reload"]))
    if slot >= 0x80:
        raise ShapeRefused("the cookie slot's disp8 %#x is negative, so the "
                           "store is [rsp-%#x], below rsp and outside the "
                           "frame" % (slot, 0x100 - slot))
    if slot + 8 > frame:
        raise ShapeRefused("the cookie slot [rsp+%#x] is not inside the %#x-"
                           "byte frame, so the store would overwrite the "
                           "return address" % (slot, frame))
    # local[5] is the jmp, local[6] the continuation it must skip exactly.
    if fields["skip"] != local[6][1]:
        raise ShapeRefused("the jmp skips %d byte(s) but the continuation is "
                           "%d, so the normal path does not land on the "
                           "cookie reload" % (fields["skip"], local[6][1]))
    cookie = _cookie_of(mem)
    if fields["cookie"] != cookie:
        raise ShapeRefused("the prologue reads its cookie from 0x%x, not the "
                           "load config's SecurityCookie 0x%x"
                           % (fields["cookie"], cookie))
    target = fields["check"]
    if not mem.is_exec_va(target):
        raise ShapeRefused("the call target 0x%x is not in an executable "
                           "section" % target)
    try:
        checked, _, _ = match_shape(mem.read_va(target, 32),
                                    MSVC_CHECK_COOKIE_X64, target, local)
    except ShapeRefused as exc:
        raise ShapeRefused("the call target 0x%x is not "
                           "__security_check_cookie's shape (%s)"
                           % (target, exc))
    if checked["cookie"] != cookie:
        raise ShapeRefused("the called check compares against 0x%x, not the "
                           "cookie the prologue stored (0x%x)"
                           % (checked["cookie"], cookie))
    if not mem.is_exec_va(checked["fail"]):
        raise ShapeRefused("the check's failure jmp 0x%x is not in an "
                           "executable section" % checked["fail"])
    if trace is not None:
        trace.extend(local)
    return fields["value"]


def decode_abi(fmt, code_at, symbol):
    """Leg 4's decode for one ELF or PE library.

    (value, "leaf" | "guarded", None), or (None, None, why) where `why`
    completes the sentence "<symbol>'s code ...". The leaf shape is tried
    first (every ELF, and every PE whose function got no frame); a PE that is
    not a leaf then gets the MSVC guarded shape, and nothing else. Both are
    exact instruction sequences, so trying the second after the first widens
    WHICH shapes read, never how loosely either one does. One function, so
    check_member and tools/test-binary-freshness.py run the same path.
    """
    if fmt == "elf" and getattr(code_at, "machine", None) == "arm64":
        # The same leaf, in AArch64: GCC folds the guard away here too.
        decoded = decode_return_constant_arm64(code_at(symbol, 24))
        if decoded is not None:
            return decoded, "leaf", None
        return None, None, "does not begin `MOVZ w0, #imm16 ; ret`"
    if fmt == "elf" and getattr(code_at, "machine", None) == "armv7":
        thumb = code_at.thumb(symbol)
        decoded = decode_return_constant_armv7(code_at(symbol, 24), thumb)
        if decoded is not None:
            return decoded, "leaf", None
        return None, None, ("is not the framed %s constant return `push ; "
                            "mov ; mov r0, #imm8 ; pop`"
                            % ("Thumb" if thumb else "ARM"))
    decoded = decode_return_constant(code_at(symbol, 24))
    if decoded is not None:
        return decoded, "leaf", None
    if fmt != "pe":
        return None, None, "does not begin `[endbr] mov eax, imm32 ; ret`"
    fn_va = code_at.export_va(symbol)
    if fn_va is None:
        return None, None, "is not a code export (missing, or a forwarder)"
    decoded, refused = decode_msvc_guarded(code_at, fn_va)
    if decoded is None:
        return None, None, (f"is neither the leaf `[endbr] mov eax, imm32 ; "
                            f"ret` nor the MSVC guarded shape ({refused})")
    return decoded, "guarded", None


def call_abi_in_subprocess(path, symbol):
    """Load the library for real and call it. (value, None) or (None, why).

    A SUBPROCESS, because this is the one leg that executes third-party code:
    a library whose static initialisers crash or hang would otherwise take the
    whole gate with it, and "the committed library does not load" is a finding
    this gate should REPORT rather than die of.
    """
    program = (
        "import ctypes,sys\n"
        "lib = ctypes.CDLL(sys.argv[1])\n"
        "fn = getattr(lib, sys.argv[2])\n"
        "fn.restype = ctypes.c_int\n"
        "print(fn())\n"
    )
    try:
        done = subprocess.run([sys.executable, "-c", program, path, symbol],
                              capture_output=True, text=True, timeout=60)
    except (OSError, subprocess.TimeoutExpired) as exc:
        return None, f"the load did not complete ({exc})"
    if done.returncode != 0:
        detail = (done.stderr.strip().splitlines() or ["no diagnostic"])[-1]
        return None, f"the library did not load or call ({detail})"
    try:
        return int(done.stdout.strip()), None
    except ValueError:
        return None, f"the call printed {done.stdout.strip()!r}"


# --------------------------------------------------------------------------
# The .lcb files that are not a member's binding (2026-11-21).
#
# The guard below refuses an .lcb no row names, so that no foreign bind goes
# unchecked. Until ShowControl joined, every .lcb in the tree was a binding.
# Its three members brought two other kinds, and each is held to what it
# claims rather than waved through:
#
#   BINDLESS_LCB  a module that binds NOTHING foreign: artnetxt's binding
#                 (pure LCB, no library at all) and the members' lc-run test
#                 modules. Each must exist and must hold no `binds to "c:`
#                 line; a file that grows one fails, and goes to a row.
#   TEST_LCB      a test module that binds a TEST-ONLY build of a member's
#                 library (midixt's mock, built as build/mock/midixt.* over a
#                 double of RtMidi and never committed or shipped). Each bind
#                 must be defined, non-static, in that double's source under
#                 its own prefix - the source leg the rows get, without the
#                 binary legs, because no binary of it is ever committed.
# --------------------------------------------------------------------------

BINDLESS_LCB = {
    "artnetxt/src/artnet.lcb":
        "artnetxt's binding: pure LCB byte packing, no library at all",
    "artnetxt/tests/lcb/artnet_test.lcb": "artnetxt's lc-run test module",
    "artnetxt/tests/lcb/_support.lcb": "the ShowControl family's lc-run test support module",
    "oscxt/tests/lcb/osc_test.lcb": "oscxt's lc-run test module (it calls the binding)",
    "oscxt/tests/lcb/_support.lcb": "the ShowControl family's lc-run test support module",
    "midixt/tests/lcb/midi_test.lcb": "midixt's lc-run test module (it calls the binding)",
    "midixt/tests/lcb/midi_hw_test.lcb": "midixt's lc-run test module for a real MIDI service",
    "midixt/tests/lcb/_support.lcb": "the ShowControl family's lc-run test support module",
}

# path -> (the library token its binds must name, the source defining them,
# the symbol prefix, why)
TEST_LCB = {
    "midixt/tests/lcb/_midimock.lcb":
        ("midixt", "midixt/tests/mock/rtmidi_mock.c", "midimock_",
         "drives midixt's mock build (CMake's build/mock/midixt.*), which "
         "tools/package-extension.py refuses to package"),
}


def check_non_binding_lcb(problems, stats, root=ROOT, bindless=None,
                          test_lcb=None):
    """Hold BINDLESS_LCB and TEST_LCB to what they claim (see above). The
    tables are parameters so tools/test-binary-freshness.py can hand it its
    own files."""
    bindless = BINDLESS_LCB if bindless is None else bindless
    test_lcb = TEST_LCB if test_lcb is None else test_lcb
    for rel in sorted(bindless):
        path = os.path.join(root, rel)
        if not os.path.isfile(path):
            problems.append(f"BINDLESS_LCB names {rel}, which does not exist - "
                            f"remove the stale entry")
            continue
        with open(path, encoding="utf-8") as fh:
            for lineno, line in enumerate(fh, 1):
                if re.search(r'binds\s+to\s+"c:', line):
                    problems.append(f"{rel}:{lineno} binds into a library, but "
                                    f"BINDLESS_LCB says it binds nothing - move "
                                    f"it to its member's row (or TEST_LCB) so "
                                    f"the bind is checked")
        stats["bindless"] = stats.get("bindless", 0) + 1
    for rel in sorted(test_lcb):
        lib, source, prefix, _why = test_lcb[rel]
        path = os.path.join(root, rel)
        if not os.path.isfile(path):
            problems.append(f"TEST_LCB names {rel}, which does not exist - "
                            f"remove the stale entry")
            continue
        mine, foreign = set(), []
        with open(path, encoding="utf-8") as fh:
            for lineno, line in enumerate(fh, 1):
                for target, symbol in BIND_RE.findall(line):
                    if target == lib:
                        mine.add(symbol)
                    else:
                        foreign.append(f"{rel}:{lineno} binds c:{target}>{symbol}")
        for line in foreign:
            problems.append(f"{line} - TEST_LCB says its binds name {lib}")
        if not mine:
            problems.append(f"{rel}: parsed 0 binds into {lib} - a TEST_LCB "
                            f"entry that binds nothing belongs in BINDLESS_LCB "
                            f"(or BIND_RE stopped matching it)")
            continue
        spath = os.path.join(root, source)
        if not os.path.isfile(spath):
            problems.append(f"{rel}: its test library source {source} does not "
                            f"exist")
            continue
        with open(spath, encoding="utf-8") as fh:
            defs = definitions_in(strip_comments(fh.read()), prefix)
        unbacked = sorted(mine - defs)
        if unbacked:
            problems.append(f"{rel} binds {unbacked[:6]} which {source} does "
                            f"not define (non-static, at column 0, {prefix}*)")
        stats["test_binds"] = stats.get("test_binds", 0) + len(mine)


# --------------------------------------------------------------------------
# Guards that keep this gate from going quietly vacuous.
# --------------------------------------------------------------------------

def assert_table_covers_tree(problems):
    """Every src/code/ tree and every .lcb in the repo must be in MEMBERS.

    Without this, a seventh native member could land with committed binaries
    and this gate would stay green about a tree it never opened - the exact
    shape of hole the suite's coverage gate exists to refuse one layer up.
    """
    known_dirs = {m["name"] for m in MEMBERS}
    known_lcb = {rel for m in MEMBERS for rel in m["lcb"]}
    known_lcb |= set(BINDLESS_LCB) | set(TEST_LCB)
    for entry in sorted(os.listdir(ROOT)):
        code = os.path.join(ROOT, entry, "src", "code")
        if os.path.isdir(code) and entry not in known_dirs:
            problems.append(f"{entry}/src/code/ holds committed binaries but "
                            f"{entry} is not in this file's MEMBERS table, so "
                            f"nothing checks them - add a row")
    for dirpath, dirnames, filenames in os.walk(ROOT):
        # Prune rather than filter: .git holds tens of thousands of objects and
        # a build tree holds copies of the very files being looked for, so
        # descending into either costs time to reach a wrong answer.
        dirnames[:] = [d for d in dirnames
                       if d not in (".git", "build", "node_modules")]
        for fn in filenames:
            if not fn.endswith(".lcb"):
                continue
            rel = os.path.relpath(os.path.join(dirpath, fn), ROOT)
            if rel not in known_lcb:
                problems.append(f"{rel} is an .lcb no MEMBERS row names, so its "
                                f"foreign binds are checked against nothing - "
                                f"add it to the owning member's `lcb` list")


def cross_check_with_nm(path, exports, notes):
    """Where binutils is present, hold the ELF reader to nm's answer.

    The reader replaces a shell-out; that is only an improvement if it agrees
    with the tool it replaced. This is the same move as calling the real
    `abi_version` to check the byte decoder: a parser is a claim until
    something independent confirms it. nm's absence is not a failure - it is
    the reason the parser exists - so this only ever adds evidence.
    """
    tool = shutil.which("nm")
    if tool is None:
        return
    try:
        out = subprocess.run([tool, "-D", "--defined-only", path],
                             capture_output=True, text=True, check=True,
                             timeout=60).stdout
    except (OSError, subprocess.CalledProcessError,
            subprocess.TimeoutExpired):
        return
    theirs = set()
    for line in out.splitlines():
        parts = line.split()
        # "value type name"; type I is an indirect/import thunk, never a
        # definition this library provides.
        if len(parts) == 3 and parts[1] != "I":
            theirs.add(parts[2])
    if theirs != exports:
        only_us = sorted(exports - theirs)[:4]
        only_nm = sorted(theirs - exports)[:4]
        notes.append(f"{os.path.relpath(path, ROOT)}: this file's ELF reader "
                     f"and `nm -D --defined-only` DISAGREE (reader-only "
                     f"{only_us}, nm-only {only_nm}) - one of them is wrong "
                     f"and every verdict on this library is suspect")


# --------------------------------------------------------------------------

def check_export_legs(member, where, fmt, binds, defs, exports,
                      problems, skips, stats):
    """Legs 1-3 against ONE export set.

    Factored out of check_member on 2026-08-23, when the Mach-O reader
    landed, so the fat dylibs are held to the SAME text and the same
    tolerances as every ELF and PE rather than to a re-worded copy that
    could drift.
    """
    name = member["name"]

    # Leg 1: the bind oracle.
    missing = sorted(binds - exports)
    if missing:
        problems.append(
            f"{where}: the .lcb binds {len(missing)} symbol(s) this "
            f"library does NOT export, e.g. {missing[:6]} - the "
            f"extension would fail to bind at LOAD time on this "
            f"platform. Rebuild it and refresh "
            f"{name}/src/code/MANIFEST.sha256 in the same change "
            f"(suite rule 5)")
    else:
        stats["binds"] += len(binds)

    # Leg 2: the source oracle.
    unexported = sorted(defs - exports)
    if unexported:
        problems.append(
            f"{where}: {member['shim']} defines {len(unexported)} "
            f"non-static {member['prefix']}* function(s) this library does "
            f"not export, e.g. {unexported[:6]} - the committed binary "
            f"predates the source")

    # Leg 3: the export closure.
    tolerated = member["closure"].get(fmt)
    if tolerated is None:
        # Fail CLOSED: a member cannot ship a container format its row has
        # made no closure decision about. This is how a THIRD member
        # committing its first dylib is met - not with sodiumxt's allowance
        # inherited by default, but with a demand for its own written row.
        problems.append(
            f"{where}: this member's `closure` table has no entry for "
            f"{fmt!r} - write one (a tolerance list, or a string reason "
            f"for skipping), so the closure leg is a decision rather than "
            f"a gap")
        return
    if isinstance(tolerated, str):
        skips.append(f"{where} export closure - {tolerated}")
        return
    patterns = [re.compile(p) for p in tolerated]
    extra = sorted(e for e in exports - defs
                   if not any(p.search(e) for p in patterns))
    if extra:
        problems.append(
            f"{where}: exports {len(extra)} name(s) the shim does "
            f"not define and no tolerance covers, e.g. {extra[:6]} "
            f"- most often a library built WITHOUT its version "
            f"script, which leaks vendored symbols into the "
            f"engine's process")


def recorded_mac_stale_abi(stale):
    """The ABI number the member's own record says its mac dylib is stuck at.

    PARSED out of the record on every run, never hand-copied into this file:
    a hand-copied number goes stale silently at the next bump, which is the
    failure the root CLAUDE.md records for every other copied constant. None
    means the record no longer parses - the caller turns that into a hard
    problem, because an allowance whose written basis has gone unreadable is
    an allowance standing on nothing.
    """
    try:
        with open(os.path.join(ROOT, stale["record"]), encoding="utf-8") as fh:
            text = fh.read()
    except OSError:
        return None
    m = re.search(stale["pattern"], text, re.M)
    return int(m.group(1)) if m else None


def check_fat_macho(member, path, where, binds, defs, want_abi,
                    problems, skips, stats):
    """All four legs, plus a cross-slice leg, for one committed fat dylib.

    Returns 1 when the library was opened and judged (the caller's vacuity
    guard counts it), 0 when it could not be read at all.

    The order matters. Cross-slice identity comes FIRST, because every later
    verdict is stated about "the export set" in the singular and that phrase
    is only honest once the two architectures are proven to ship the same
    API - a fat file whose slices differ binds on one Mac and fails on the
    other, and no per-set verdict can be trusted about it. The ABI decode
    runs per slice and the two constants must agree with each other BEFORE
    either is compared with the header, because two slices disagreeing means
    the fat file was assembled from two different builds - a defect no
    single rebuild produces and no header comparison would name.
    """
    try:
        slices = read_macho_fat(path)
    except ReadError as exc:
        # Fail CLOSED, same as the ELF/PE path: the platform id told us what
        # this file claims to be, so "could not read it" is a finding.
        problems.append(f"{where}: a MACHO image whose export table could "
                        f"not be read ({exc}) - a library whose exports "
                        f"cannot be established is what this gate exists to "
                        f"stop")
        return 0
    stats["libs"] += 1
    stats["mac"] += 1

    (arch_a, exports_a, _), (arch_b, exports_b, _) = slices
    if exports_a != exports_b:
        only_a = sorted(exports_a - exports_b)[:4]
        only_b = sorted(exports_b - exports_a)[:4]
        problems.append(
            f"{where}: the {arch_a} and {arch_b} slices export DIFFERENT "
            f"name sets ({arch_a}-only {only_a}, {arch_b}-only {only_b}) - "
            f"the two architectures ship different APIs, so the same stack "
            f"binds on one Mac and fails to load on the other. No leg "
            f"verdict is meaningful on a self-inconsistent library, so none "
            f"is attempted")
        return 1
    exports = exports_a

    # Leg 4's raw material: decode each slice's constant.
    values = {}
    for arch, _, code_at in slices:
        code = code_at(member["abi_symbol"], 24)
        if arch == "x86_64":
            value = decode_return_constant(code)
        else:
            value = decode_return_constant_arm64(code)
        if value is None:
            skips.append(
                f"{where} ABI pin ({arch} slice) - {member['abi_symbol']}'s "
                f"code is not a shape this file decodes, and scanning the "
                f"body for a plausible immediate would be a guess")
        else:
            values[arch] = value
            stats["abi"] += 1
    decoded = None
    if len(values) == 2:
        if values[arch_a] != values[arch_b]:
            problems.append(
                f"{where}: the two slices DISAGREE about their own ABI - "
                f"{arch_a} returns {values[arch_a]}, {arch_b} returns "
                f"{values[arch_b]} - so the fat file was assembled from two "
                f"different builds, which no single rebuild produces")
        else:
            decoded = values[arch_a]
    elif len(values) == 1:
        decoded = next(iter(values.values()))

    stale = MAC_KNOWN_STALE.get(member["name"])
    if stale is not None:
        recorded = recorded_mac_stale_abi(stale)
        if recorded is None:
            problems.append(
                f"{where}: MAC_KNOWN_STALE cites {stale['record']} but its "
                f"universal-mac STALE table row no longer parses - either "
                f"the dylib was refreshed and this member's MAC_KNOWN_STALE "
                f"row should be DELETED, or the table was reformatted and "
                f"the pattern here must follow it. Fix that before trusting "
                f"any mac verdict on this member")
            return 1
        if decoded is not None and decoded == want_abi:
            # A stale excuse, and it must go - but NOT as a hard failure here,
            # because of WHEN this fires. The only thing that refreshes this
            # dylib is install-release-binaries.py, running inside a job that
            # gates BEFORE it commits. So the refusal fired on the very run
            # that earned its removal (release run 9, 2026-08-26: sodiumxt's
            # mac dylib reached ABI 10 and this line blocked the commit that
            # would have justified deleting the row), and the row could not be
            # deleted ahead of time either - without it the still-stale ABI 6
            # dylib fails the header comparison instead. Hard-failing here is a
            # deadlock: the allowance can only be retired by a commit this line
            # refuses to allow.
            #
            # So it reports LOUDLY and lets the run proceed. The excuse is
            # still not allowed to outlive the state it excuses - this text
            # keeps printing on every subsequent run until the row is deleted,
            # and the legs below now hold the library to everything anyway, so
            # nothing is being taken on trust in the meantime. What changed is
            # only that the reminder no longer blocks its own resolution.
            skips.append(
                f"{where}: decodes ABI {decoded} == {member['abi_define']}, "
                f"so the dylib has been REFRESHED and this member's "
                f"MAC_KNOWN_STALE row is now a STALE EXCUSE - delete it (and "
                f"the {stale['record']} STALE row it cites). Reported rather "
                f"than failed because the run that refreshes the dylib is the "
                f"run that must be allowed to land it; the library is held to "
                f"every leg below regardless")
            # Fall through: a refreshed dylib gets the full legs right away.
        elif decoded is not None and decoded != recorded:
            problems.append(
                f"{where}: decodes ABI {decoded}, but {stale['cite']} "
                f"records {recorded} and {member['abi_header']} defines "
                f"{member['abi_define']} {want_abi} - a skew NOBODY wrote "
                f"down, which the recorded-stale allowance does not cover")
            # Fall through: the legs report what else disagrees.
        else:
            # decoded == recorded (or undecodable, in which case the record
            # is cited rather than confirmed and the skip says which).
            missing = sorted(binds - exports)
            unexported = sorted(defs - exports)
            extra = sorted(exports - defs)
            confirm = (f"decodes ABI {decoded} on both slices, exactly the "
                       f"recorded number"
                       if decoded is not None else
                       f"decodes on neither slice, so the recorded number "
                       f"is CITED here, not confirmed")
            skips.append(
                f"{where} bind/source/closure/ABI legs vs CURRENT source - "
                f"this dylib is the KNOWN recorded stale state, not a new "
                f"finding: {stale['cite']} records it at ABI {recorded} "
                f"while {member['abi_header']} defines "
                f"{member['abi_define']} {want_abi}, and the committed file "
                f"{confirm}. Measured against today's source: {len(missing)} "
                f"of {len(binds)} binds unresolved (e.g. {missing[:3]}), "
                f"{len(unexported)} shim definitions unexported, "
                f"{len(extra)} exported name(s) beyond the source - the "
                f"deltas a binary that predates the source is recorded to "
                f"have. This allowance deletes itself: a refreshed dylib "
                f"decodes {want_abi}, which turns the MAC_KNOWN_STALE row "
                f"into a hard failure until it is removed")
            return 1

    check_export_legs(member, where, "macho", binds, defs, exports,
                      problems, skips, stats)

    # Leg 4 proper: the agreed constant against the header. No loader
    # cross-check is possible for this format - no Linux host can dlopen a
    # Mach-O - which is the same evidence state as the cross-built DLLs.
    if decoded is not None and decoded != want_abi:
        problems.append(
            f"{where}: {member['abi_symbol']}() returns {decoded} "
            f"but {member['abi_header']} defines "
            f"{member['abi_define']} {want_abi} - the committed "
            f"binary predates an ABI change, which is the exact "
            f"skew the member's runtime ABI check refuses")
    return 1


def companion_pin(pin_rel, platform):
    """The SHA-256 a pin file names for `platform` (the last of a row's four
    fields: platform id, archive, archive hash, library hash), or None."""
    try:
        with open(os.path.join(ROOT, pin_rel), encoding="utf-8") as fh:
            for line in fh:
                parts = line.split("#", 1)[0].split()
                if len(parts) == 4 and parts[0] == platform \
                        and re.fullmatch(r"[0-9a-f]{64}", parts[3]):
                    return parts[3]
    except OSError:
        return None
    return None


def companion_problems(member, platform, pdir, suffix):
    """What is wrong with a member's COMPANION libraries in one platform
    folder. A companion is a prebuilt library the member's own loads from
    beside itself (the `companions` key of its row). The rule, both ways:
    where either file is, the other is too; and the companion is byte for
    byte the file the member's pin names for this platform. A companion
    nobody pinned is "a binary nothing checks" under another name."""
    out = []
    name, lib = member["name"], member["lib"]
    have_lib = os.path.exists(os.path.join(pdir, f"{lib}.{suffix}"))
    for bare, pin_rel in sorted(member.get("companions", {}).items()):
        fn = f"{bare}.{suffix}"
        path = os.path.join(pdir, fn)
        where = f"{name}/src/code/{platform}/{fn}"
        if not os.path.exists(path):
            if have_lib:
                out.append(f"{where} is missing: {lib}.{suffix} loads it from "
                           f"beside itself and opens nothing without it")
            continue
        if not have_lib:
            out.append(f"{where} is here without {lib}.{suffix}: the two "
                       f"ship together or not at all")
        want = companion_pin(pin_rel, platform)
        if want is None:
            out.append(f"{where}: {pin_rel} has no readable row for "
                       f"{platform}, so nothing says what this file should be")
            continue
        with open(path, "rb") as fh:
            have = hashlib.sha256(fh.read()).hexdigest()
        if have != want:
            out.append(f"{where}: its SHA-256 is {have} and {pin_rel} pins "
                       f"{want} - not the pinned file")
    return out


def built_companion_problems(member, platform, pdir, suffix, fmt):
    """What is wrong with a member's BUILT companion libraries in one platform
    folder (the `built_companions` key: libraries the member's own build
    makes beside its shim, mssqlxt's FreeTDS). Both ways: where either file
    is, the other is too; and the companion's format is the platform's."""
    out = []
    name, lib = member["name"], member["lib"]
    have_lib = os.path.exists(os.path.join(pdir, f"{lib}.{suffix}"))
    for bare in member.get("built_companions", []):
        fn = f"{bare}.{suffix}"
        path = os.path.join(pdir, fn)
        where = f"{name}/src/code/{platform}/{fn}"
        if not os.path.exists(path):
            if have_lib:
                out.append(f"{where} is missing: {lib}.{suffix} loads it from "
                           f"beside itself and opens nothing without it")
            continue
        if not have_lib:
            out.append(f"{where} is here without {lib}.{suffix}: the two "
                       f"ship together or not at all")
        actual = detect_format(path)
        if actual != fmt:
            out.append(f"{where}: the platform id promises {fmt.upper()} but "
                       f"the file's magic says {actual.upper()}")
    return out


def check_member(member, problems, skips, notes, stats):
    name, lib, prefix = member["name"], member["lib"], member["prefix"]

    binds, foreign = binds_from_lcb(member["lcb"], lib)
    for line in foreign:
        problems.append(f"{name}: {line} - a bind into a library this table "
                        f"does not model; nothing checks that symbol exists")
    if not binds:
        # coinxt's copy carries this guard and it is the important one: a
        # pattern that stops matching turns the strongest leg into a silent
        # pass over an empty set.
        problems.append(f"{name}: parsed 0 binds from {member['lcb']} - "
                        f"BIND_RE no longer matches this member's .lcb, so the "
                        f"bind oracle is checking nothing. Fix this file")
        return
    defs = shim_definitions(member["shim"], prefix)
    if not defs:
        problems.append(f"{name}: parsed 0 {prefix}* definitions from "
                        f"{member['shim']} - the definition pattern no longer "
                        f"matches. Fix this file")
        return
    want_abi = shim_abi(member["abi_header"], member["abi_define"])
    stats["distinct"] += len(binds)

    # The .lcb cannot bind a symbol the shim does not define - that is a
    # source-to-source disagreement no rebuild would fix, and it would read as
    # a missing export on every platform at once, which is a confusing way to
    # be told.
    unbacked = sorted(binds - defs)
    if unbacked:
        problems.append(f"{name}: {member['lcb'][0]} binds {unbacked[:6]} which "
                        f"{member['shim']} does not define (non-static, at "
                        f"column 0) - the .lcb and the shim disagree before any "
                        f"binary is involved")

    code_root = os.path.join(ROOT, name, "src", "code")
    if not os.path.isdir(code_root):
        problems.append(f"{name}: no src/code/ - the table says this member "
                        f"ships binaries and it does not")
        return

    checked_here = 0
    # Which platform dirs actually held this member's library. Compared against
    # the row's `ships` afterwards, because "the count went down" is not a
    # failure mode anyone notices: delete sodiumxt/src/code/x86-win32/ and every
    # leg below still passes, on 23 libraries instead of 24, and the summary
    # line is the only place it shows. A DECLARED platform is a promise the tree
    # has to keep.
    found = set()
    for platform in sorted(os.listdir(code_root)):
        pdir = os.path.join(code_root, platform)
        if not os.path.isdir(pdir):
            if platform not in NON_LIBRARY_FILES:
                problems.append(f"{name}/src/code/{platform}: an unexpected "
                                f"file at the code root")
            continue
        if platform not in PLATFORMS:
            problems.append(f"{name}/src/code/{platform}/: not a platform id "
                            f"this gate knows, so its contents are unchecked")
            continue
        suffix, fmt = PLATFORMS[platform]

        companions = {f"{bare}.{suffix}" for bare in member.get("companions", {})}
        problems.extend(companion_problems(member, platform, pdir, suffix))
        built = {f"{bare}.{suffix}" for bare in member.get("built_companions", [])}
        problems.extend(built_companion_problems(member, platform, pdir, suffix, fmt))
        companions |= built
        stats["companions"] = stats.get("companions", 0) + sum(
            os.path.exists(os.path.join(pdir, c)) for c in companions)

        for fn in sorted(os.listdir(pdir)):
            path = os.path.join(pdir, fn)
            if fn in NON_LIBRARY_FILES:
                continue
            if fn in companions:
                # Held by companion_problems above, by hash; none of the legs
                # below can read a library this member did not build.
                continue
            if fn != f"{lib}.{suffix}":
                problems.append(f"{name}/src/code/{platform}/{fn}: not the "
                                f"library name this gate expects "
                                f"({lib}.{suffix}) and not a known non-library "
                                f"file - a binary nothing checks")
                continue
            # Presence is recorded here, BEFORE any read can fail: `ships` is
            # a claim about what the tree contains, and an unreadable file is
            # still a file that is there.
            found.add(platform)

            actual = detect_format(path)
            if actual != fmt:
                problems.append(f"{name}/src/code/{platform}/{fn}: the platform "
                                f"id promises {fmt.upper()} but the file's magic "
                                f"says {actual.upper()} - the wrong binary is "
                                f"installed here")
                continue
            if fmt == "macho":
                # The per-member skip that stood here until 2026-08-23 is
                # RETIRED (see MAC_EXEMPTION for its history): the fat reader
                # runs instead. It keeps its own leg order, so it does not
                # share the ELF/PE tail below - only check_export_legs.
                checked_here += check_fat_macho(
                    member, path, f"{name}/src/code/{platform}/{fn}",
                    binds, defs, want_abi, problems, skips, stats)
                continue
            if fmt == "wasm":
                checked_here += check_wasm_archive(
                    member, path, f"{name}/src/code/{platform}/{fn}",
                    binds, defs, want_abi, problems, skips, stats)
                continue
            try:
                exports, code_at = read_container(path, fmt)
            except ReadError as exc:
                # Fail CLOSED. We recognised the format, so "could not read it"
                # says something is wrong with the FILE.
                problems.append(f"{name}/src/code/{platform}/{fn}: a {fmt.upper()} "
                                f"image whose export table could not be read "
                                f"({exc}) - a library whose exports cannot be "
                                f"established is what this gate exists to stop")
                continue
            if fmt == "elf":
                cross_check_with_nm(path, exports, notes)

            checked_here += 1
            stats["libs"] += 1
            where = f"{name}/src/code/{platform}/{fn}"

            # Legs 1-3, shared with the Mach-O path since 2026-08-23.
            check_export_legs(member, where, fmt, binds, defs, exports,
                              problems, skips, stats)

            # Leg 4: the ABI pin (decode_abi: the leaf shape, then, for a PE
            # only, the MSVC guarded shape).
            decoded, shape, why = decode_abi(fmt, code_at,
                                             member["abi_symbol"])
            if decoded is None:
                skips.append(
                    f"{where} ABI pin - {member['abi_symbol']}'s code {why}, "
                    f"and scanning the body for a plausible immediate would "
                    f"be a guess")
            else:
                stats["abi"] += 1
                if shape == "guarded":
                    stats["guarded"] += 1
                if decoded != want_abi:
                    problems.append(
                        f"{where}: {member['abi_symbol']}() returns {decoded} "
                        f"but {member['abi_header']} defines "
                        f"{member['abi_define']} {want_abi} - the committed "
                        f"binary predates an ABI change, which is the exact "
                        f"skew the member's runtime ABI check refuses")
                # The decoder is a claim; the loader is the evidence. Only
                # the HOST-NATIVE library can be loaded (a 64-bit process
                # cannot dlopen a 32-bit .so), so this confirms one file per
                # member - which is enough, because what is under test is the
                # DECODER, not that one library. When it agrees, the same
                # decoder's verdict on the four platforms nothing here can run
                # stops being an unexamined assumption.
                if platform == HOST_PLATFORM:
                    live, why = call_abi_in_subprocess(path,
                                                       member["abi_symbol"])
                    if live is None:
                        skips.append(f"{where} ABI loader cross-check - {why}")
                    elif live != decoded:
                        problems.append(
                            f"{where}: the ABI DECODER read {decoded} from "
                            f"{member['abi_symbol']}'s code bytes but calling "
                            f"it returns {live} - the decoder in this file is "
                            f"wrong, so every ABI verdict it reports for the "
                            f"platforms that cannot be loaded is worthless")
                    else:
                        stats["confirmed"] += 1

    # `ships` is an INVENTORY, and the leniency below is scoped to the one run
    # that is allowed to change the tree.
    #
    # Losing a platform is the failure this row exists to catch. Gaining one
    # briefly looked like it had to be tolerated everywhere: the tables state a
    # fact about the COMMITTED tree, the thing that changes the committed tree
    # is install-release-binaries.py, and it runs inside a job that gates
    # BEFORE it commits - so the first dispatch to land a member's mac dylib
    # failed here for having landed it (release run 9, 2026-08-26: four
    # members, "holds a library the table's `ships` list does not declare"),
    # and no edit could be pushed ahead of the binary either, because the
    # absent-but-declared leg above would then fire instead. A gate that can
    # only be satisfied by a commit it refuses to let happen checks nothing.
    #
    # Making growth permanently silent was the wrong way out of that, and the
    # hole is exact: the new platform never enters `ships`, so DELETING that
    # newly shipped library afterwards is neither a missing-platform failure
    # nor even a smaller number in the summary - the regression this row was
    # written to catch, reintroduced for the platform most likely to be lost,
    # the one nobody has committed twice yet. So the tolerance now lives where
    # the growth legitimately happens and nowhere else: --installing, passed by
    # release-binaries.yml's post-install gate step and by nothing that runs on
    # an ordinary push. Everywhere else a gained platform is a failure naming
    # the one-line edit that fixes it, and that edit passes on its next run
    # because the binary is committed by then.
    #
    # Either way it is PRINTED. The version this replaces put gained platforms
    # in a stats bucket nothing read, which is how a tolerance becomes
    # invisible rather than merely permissive.
    for platform in sorted(set(member["ships"]) - found):
        problems.append(f"{name}: the table says this member ships a library "
                        f"for {platform} and src/code/{platform}/ does not "
                        f"contain one - either a committed binary was lost, or "
                        f"the platform was dropped and this row was not")
    for platform in sorted(found - set(member["ships"])):
        stats.setdefault("gained", []).append(f"{name}/{platform}")
        if not INSTALLING:
            problems.append(
                f"{name}/src/code/{platform}/ holds a library this member's "
                f"row does not declare. Add \"{platform}\" to the {name} row's "
                f"`ships` list in this file, in the same change that lands the "
                f"binary - until it is there, the floor does not cover this "
                f"platform and deleting the library again would pass. (The "
                f"release job's post-install gate passes --installing, which "
                f"tolerates exactly this state for the one run that creates "
                f"it.)")

    if checked_here == 0 and not member["ships"] and not found:
        # A member that has JOINED AND NOT YET SHIPPED (box3dxt, 2026-11-20;
        # curlxt for its first hours): its row declares no platform and the
        # tree holds no library, so there is nothing a check could have read.
        # That is a stated state, not a vacuous pass - and it cannot hide a
        # loss, because the first library to land makes `found` non-empty and
        # the gained-platform failure above then demands its `ships` entry.
        # Said out loud so the row never reads as covered.
        skips.append(f"{name}: ships no library yet (its `ships` row is "
                     f"empty and src/code/ holds none) - nothing to check")
    elif checked_here == 0:
        problems.append(f"{name}: no committed library was actually checked - "
                        f"this member's row is passing vacuously")


def main(argv=()):
    global INSTALLING
    unknown = [a for a in argv if a != "--installing"]
    if unknown:
        # An unrecognised flag is refused rather than ignored: a caller that
        # meant --installing and typed it wrong would otherwise get the strict
        # gate and read its failure as a real one.
        print(f"{TAG}: unknown argument(s) {unknown} - the only flag is "
              f"--installing")
        return 2
    INSTALLING = "--installing" in argv

    problems, skips, notes = [], [], []
    stats = {"libs": 0, "binds": 0, "distinct": 0, "abi": 0, "confirmed": 0,
             "mac": 0, "guarded": 0, "wasm": 0}

    assert_table_covers_tree(problems)
    check_non_binding_lcb(problems, stats)
    for member in MEMBERS:
        check_member(member, problems, skips, notes, stats)

    # Printed BEFORE the verdict, and printed in both modes. A platform that
    # appeared without a row is either the release job's new binary (fine, this
    # run) or a library nothing declares (a problem, every other run) - and in
    # neither case may it be silent, which is what the stats bucket nothing
    # read amounted to.
    for gained in stats.get("gained", []):
        print(f"{TAG}: GAINED {gained} - a committed library whose platform "
              f"this file's `ships` row does not list yet"
              + (" (tolerated: --installing)" if INSTALLING else ""))
    for skip in skips:
        print(f"{TAG}: SKIP {skip}")
    for note in notes:
        print(f"{TAG}: NOTE {note}")
        problems.append("the ELF reader disagreed with nm (see NOTE above)")
    if problems:
        for problem in problems:
            print(f"{TAG}: {problem}")
        print(f"{TAG}: FAILED with {len(problems)} problem(s)")
        return 1
    # The numbers are the report. A gate that says only "OK" is a gate nobody
    # can tell from one whose pattern stopped matching - the lesson coinxt's
    # constant gate paid for by printing the count it had PARSED as the count
    # it had CHECKED. So: libraries actually opened, distinct binds resolved,
    # and how many of those resolutions each library was held to.
    print(f"{TAG}: OK - {stats['libs']} committed libraries across "
          f"{len(MEMBERS)} members ({stats['mac']} of them universal mac "
          f"dylibs, both slices read; {stats['wasm']} web archives). "
          f"{stats['distinct']} distinct .lcb "
          f"binds, {stats['binds']} bind-vs-export resolutions; every "
          f"non-static shim definition exported, outside any recorded-stale "
          f"mac state printed above; {stats['abi']} ABI constants decoded "
          f"from committed code (a fat dylib contributes one per slice; "
          f"{stats['guarded']} through the MSVC guarded shape), "
          f"{stats['confirmed']} of them confirmed by loading the library "
          f"and calling the function; {stats.get('bindless', 0)} .lcb modules "
          f"held to binding nothing, and {stats.get('test_binds', 0)} binds of "
          f"test-only builds held to their sources")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
