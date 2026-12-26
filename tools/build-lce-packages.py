#!/usr/bin/env python3
"""build-lce-packages.py - the suite's extensions as installable .lce packages.

WHY THIS EXISTS
    Until 2026-10-21 a user who wanted SodiumXT (or any member) in an IDE
    other than OXT-Beyond had to open the member's .lcb in the Extension
    Builder, press Package and install what it made - and Package passes
    lc-compile -Werror, which refuses box2dxt.lcb outright (a digit in the
    namespace component of org.openxtalk.box2dxt is a warning). This tool
    makes the finished packages instead: one .lce per extension, which the
    Extension Manager of any IDE built on LiveCode Community 9 installs
    (Tools > Extension Manager > + ): LiveCode Community 9.6.3, OpenXTalk,
    HyperXTalk and OXT-Beyond itself. .github/workflows/lce-packages.yml
    runs it, uploads the packages as the run's artifact and attaches them
    to a GitHub release when one is asked for.

    The packages hold what OXT-Beyond's built-in copies of the same
    extensions hold (its tools/oxt/xtalk_extensions.py and
    tools/oxt/xtalk-extensions.json at v0.2.7-rc.6, whose rules this file
    follows and cites as "Beyond's builder"), so an extension behaves the
    same installed from a package as built in:

      LCB  <source>.lcb, module.lcm and manifest.xml from lc-compile (run
           in the package folder with relative paths, because module.lcm
           embeds the source path as given; the interface goes to a scratch
           folder; no -Werror, see above), code/<platform-id>/<library> for
           every committed platform (the IDE maps the one for its platform
           into revLibraryMapping, the standalone builder copies the one for
           the target), the Visual C++ runtime DLLs a Windows library
           imports (enetxt, box2dxt; below), licenses/. A pure LCB module
           (native=False: it binds no library of its own) has no code/.
      LCS  <stack>.livecodescript (a `script "<stack>"` first line added
           where the file has none, and an extensionInitialize /
           extensionFinalize pair appended, because the IDE loads a script
           library by sending it extensionInitialize and without a handler
           it would sit in memory outside the message path), manifest.xml,
           licenses/.
      both api.lcdoc, written by tools/lce-engine-check.lc with Beyond's
           docs parser (revDocsParser): an INSTALLED IDE never generates it
           (revideextensionlibrary, revEnvironmentIsInstalled), and without
           it the Dictionary has no entry for the extension.

    A package is the same bytes for the same inputs: files in order, one
    fixed time, manifest.xml first (the Extension Manager refuses a zip
    whose first entry is a folder: extensionValidateLCEPackage).

THE VISUAL C++ RUNTIME
    enetxt.dll imports MSVCP140.dll, VCRUNTIME140.dll and (x86-64)
    VCRUNTIME140_1.dll, box2dxt.dll VCRUNTIME140.dll: those two members
    build with the dynamic runtime, and a PC without the Visual C++
    Redistributable lacks the DLLs, so the library would not load. As in
    Beyond's builder, every DLL a Windows library imports that is neither a
    Windows system DLL nor next to it is copied from --vc-runtime (a folder
    with x64/ and x86/, the CRT folders of Visual Studio's redistributable;
    the workflow's vc-runtime job makes it on windows-2022) and checked
    against VC_RUNTIME_PINS, the pins Beyond's builder uses. Without
    --vc-runtime the packages are built WITHOUT the runtime and say so
    loudly; --release refuses that, and refuses an unpinned copy.

EVERY EXTENSION HAS A PACKAGE (2026-11-21)
    The owner's standing rule: every extension the suite makes is published
    on the extensions site for HyperXTalk and LiveCode Community too, not
    only built into OXT-Beyond. Until this date nothing held the table
    below to the suite: box3dxt and xlsxt joined on 2026-11-20 with no row,
    so the site would have gone on without them until someone remembered,
    and the workflow's `paths:` had never named curlxt/src/** (a change to
    curlxt alone rebuilt no package). So `table` now also holds:

      - every `extension` of tools/member-registry.py has a row here, or a
        NOT_PACKAGED entry that says why not, and every row's member is an
        extension of the registry;
      - .github/workflows/lce-packages.yml's `paths:` take in every file a
        package is made of (its source, libraries and licences), so a
        change to one rebuilds the packages;
      - a native member that has committed NO library yet for a platform a
        package carries (its `ships` row in tools/check-binary-freshness.py
        names none, as a member's names none from the day it joins until its
        first release-binaries dispatch; a web archive alone, which no
        package carries, does not count) keeps its row, which WAITS: stage,
        pack and list leave it out, and the first build after its libraries
        land makes its package. A member that ships even one desktop or
        Android platform never waits: a lost library is the refusal it
        always was;
      - a PURE LCB row (native=False: a module that binds no library of its
        own, such as showcontrol's Art-Net) has no code/ folder, no `ships`
        row to consult, and never waits; a committed library under it is
        refused, since the package would leave it out. Its package passes
        `check` without code/, and the engine check loads it with nothing
        mapped.

    A push to main whose packages differ in any way from the newest
    published release's (`plan` below) is published by the workflow
    itself, so the site follows main.

WHAT BEYOND'S DOCS PARSER SAYS (2026-11-21)
    The parser that writes api.lcdoc reports a fault by printing a line,
    "<source>: error: <message>", and goes on. tools/lce-engine-check.lc
    sees only what it returns, so a fault that still left a library and an
    entry behind passed: artnetxt's header comment (#200) had a line led by
    "library implements ...", which the parser took for an entry with no
    documentation and logged as an error while the docs step said PASS.
    (oscxt's and midixt's, led by "handler" and "on", swallowed the library
    line, and only those failed.) So the workflow keeps the step's output
    and `docs-log` refuses every error the parser logged in it, and a step
    that never printed its SUMMARY line; a warning is shown, not refused.

USAGE
    python3 tools/build-lce-packages.py table
        the gate: every PACKAGES row matches the tree (files present,
        versions read, script headers agree, every Windows library's
        non-system imports known), every extension member is packaged and
        the workflow's paths cover them. No compiler, no network.
    python3 tools/build-lce-packages.py stage --bin DIR --out STAGE
            [--vc-runtime DIR] [--openssl-licence FILE] [--release]
        one folder per package in STAGE; DIR holds lc-compile and
        modules/lci (OXT-Beyond's <platform>-bin folder, or an IDE's).
    python3 tools/build-lce-packages.py pack STAGE --out DIR [--release]
        STAGE's folders zipped as DIR/<file>-<version>.lce, plus SHA256SUMS
        and packages.tsv (what tools/lce-engine-check.lc probes).
    python3 tools/build-lce-packages.py check PACKAGE.lce ...
        each package as the Extension Manager checks it, plus the layout
        rules above.
    python3 tools/build-lce-packages.py list
        the packages, one per line (a row that waits is not one).
    python3 tools/build-lce-packages.py plan DIR [--repo OWNER/NAME]
            [--release-json FILE --lce-dir DIR2] [--notes FILE]
            [--github-output FILE]
        how DIR's packages (pack's output) differ from the newest published
        release's: NEW, VERSION, PLATFORMS, REBUILT and GONE lines. Writes
        the release notes, and release=true when any package differs. Reads the release from GitHub (GITHUB_TOKEN is
        used when set), or offline from FILE and DIR2 as
        tools/build-extensions-site.py does.
    python3 tools/build-lce-packages.py docs-log LOG
        the docs step's output (tools/lce-engine-check.lc docs): refuses
        every error Beyond's docs parser logged, and a run with no SUMMARY.

    tools/test-build-lce-packages.py fixture-proves `table`, `check`,
    `plan` and `docs-log`, and runs the workflow's docs and publish steps.
"""

import argparse
import collections
import hashlib
import importlib.util
import io
import json
import os
import re
import shutil
import struct
import subprocess
import sys
import tempfile
import urllib.error
import xml.etree.ElementTree as ET
import zipfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))

# The platforms the members commit libraries for (src/code/<id>/), in
# Beyond's builder's order
PLATFORMS = ('x86_64-win32', 'x86-win32', 'x86_64-linux', 'x86-linux', 'arm64-linux', 'universal-mac')
# Android (2026-11-18), one per ABI Beyond's Android builder packs. A set,
# not four platforms: a member has all four libraries or none (a package with
# three would build an app that fails to load on the fourth kind of device,
# and only there), and "none" is allowed because a member's first Android
# libraries arrive by their own release dispatch, after this table knows the
# ids. A package carries them when the member does
ANDROID = ('arm64-android', 'armv7-android', 'x86_64-android', 'x86-android')
WINDOWS = collections.OrderedDict([('x86_64-win32', ('x64', 0x8664)), ('x86-win32', ('x86', 0x14c))])

# DLLs every supported Windows has (Beyond's builder's SYSTEM_DLLS):
# api-ms-win-crt-* is the Universal CRT, part of Windows 10 and later;
# msvcrt.dll is the system C runtime MinGW builds (coinxt) use;
# secur32.dll is SSPI, through which curlxt's Schannel TLS works;
# setupapi.dll, ole32.dll and shell32.dll are what SDL, inside gamepadxt,
# imports besides those (SetupAPI lists the controllers plugged in, ole32 is
# COM), all three in every Windows since 2000. Beyond's list gained the same
# three for gamepadxt (its pull requests 612 and 620); gdi32.dll is GDI,
# which PDFium's prebuilt pdfium.dll (pdfxt ships it beside its own library)
# imports besides kernel32, user32 and advapi32, in every Windows there is;
# rstrtmgr.dll is the Restart Manager, which DuckDB (inside duckdbxt) asks
# which process holds a database file it cannot lock, in every Windows since
# Vista (the first release dispatch of duckdbxt, run 46560231986, refused it)
# oleaut32.dll is COM Automation (BSTR and VARIANT), through which
# openpnp-capture (inside camxt) reads DirectShow's camera names and
# properties, in every Windows since NT 4 (the first release dispatch of
# camxt, run 47699654665, refused it; Beyond's builder must list it too
# before it pins camxt)
SYSTEM_DLLS = frozenset(('kernel32.dll', 'user32.dll', 'advapi32.dll', 'ws2_32.dll', 'winmm.dll',
                         'crypt32.dll', 'bcrypt.dll', 'iphlpapi.dll', 'mswsock.dll', 'msvcrt.dll',
                         'secur32.dll', 'setupapi.dll', 'ole32.dll', 'shell32.dll', 'gdi32.dll',
                         'rstrtmgr.dll', 'oleaut32.dll'))
SYSTEM_DLL_PREFIXES = ('api-ms-win-crt-',)

# The runtime DLLs copied next to the libraries that import them, as
# Beyond's xtalk-extensions.json "vc_runtime" pins them: Visual Studio
# 2022 17.14's redistributable 14.44.35112 (file version 14.44.35211.0),
# the one on the windows-2022 runner image
VC_RUNTIME_REDIST = '14.44.35112'
VC_RUNTIME_PINS = {
    'x86_64-win32': {
        'msvcp140.dll': ('0f885b509a685d2bbfa652fed26b5fb31d88fbdab0a978c641d1c7b8aa460aa9', 557728),
        'vcruntime140.dll': ('d5e4d9a3e835fa679450145d6a7d94e36573a509317111904d9b3712c30d9066', 124544),
        'vcruntime140_1.dll': ('1f2d41c4aa5db0bc33ebf7b66d72943a817d7ce6cbe880502a9403823633093f', 49792),
    },
    'x86-win32': {
        'msvcp140.dll': ('97e71a3c697fb1ab3af777db39009e4602525e8c3aff0837ecc7031cba188165', 447616),
        'vcruntime140.dll': ('a9d7732a3c3de09f0601a7fa2555093dcb49f08e2fc62a86091461f0f38393ed', 91216),
    },
}
VC_RUNTIME_NOTICE = 'Microsoft-Visual-C++-Runtime.txt'

# OpenSSL 3 is statically linked into torrentxt and into the Windows and
# macOS datachannelxt libraries; neither member's licence files carry its
# text, so the packages take OpenSSL's own (openssl-3.6.4's LICENSE.txt,
# the blob Beyond's builder pins)
OPENSSL_LICENCE_URL = ('https://raw.githubusercontent.com/openssl/openssl/'
                       'd3c1b1169b3569ff3069e5b399f47b2b28e03d79/LICENSE.txt')
OPENSSL_LICENCE_SHA256 = '7d5450cb2d142651b8afa315b5f238efc805dad827d91ba367d8516bc9d49e7a'
OPENSSL = '@openssl'

LICENCE_DIR = 'licenses'
ZIP_TIME = (2026, 1, 1, 0, 0, 0)

# Where each member keeps its version: the .lcb metadata, or a script
# library's version constant (Beyond's builder's version_from)
LCB_VERSION = r'^\s*metadata\s+version\s+is\s+"([^"]+)"'
VERSION_FROM = {
    'sodiumxt': ('src/sodium.lcb', LCB_VERSION),
    'torrentxt': ('src/torrent.lcb', LCB_VERSION),
    'enetxt': ('src/enet.lcb', LCB_VERSION),
    'datachannelxt': ('src/datachannel.lcb', LCB_VERSION),
    'box2dxt': ('src/box2dxt.lcb', LCB_VERSION),
    'coinxt': ('src/coinxt.lcb', LCB_VERSION),
    'curlxt': ('src/curl.lcb', LCB_VERSION),
    'box3dxt': ('src/box3dxt.lcb', LCB_VERSION),
    'audioxt': ('src/audioxt.lcb', LCB_VERSION),
    'render3dxt': ('src/render3dxt.lcb', LCB_VERSION),
    'xlsxt': ('src/xlsxt.lcb', LCB_VERSION),
    'gamepadxt': ('src/gamepadxt.lcb', LCB_VERSION),
    'pdfxt': ('src/pdfxt.lcb', LCB_VERSION),
    'webpxt': ('src/webpxt.lcb', LCB_VERSION),
    'barcodext': ('src/barcodext.lcb', LCB_VERSION),
    'oscxt': ('src/osc.lcb', LCB_VERSION),
    'midixt': ('src/midi.lcb', LCB_VERSION),
    'artnetxt': ('src/artnet.lcb', LCB_VERSION),
    'aixt': ('src/aixt.lcb', LCB_VERSION),
    'jsxt': ('src/jsxt.lcb', LCB_VERSION),
    'lanxt': ('src/lanxt.lcb', LCB_VERSION),
    'gpioxt': ('src/gpioxt.lcb', LCB_VERSION),
    'camxt': ('src/camxt.lcb', LCB_VERSION),
    'serialxt': ('src/serialxt.lcb', LCB_VERSION),
    'spellxt': ('src/spellxt.lcb', LCB_VERSION),
    'duckdbxt': ('src/duckdbxt.lcb', LCB_VERSION),
    'mssqlxt': ('src/mssqlxt.lcb', LCB_VERSION),
    'ocrxt': ('src/ocrxt.lcb', LCB_VERSION),
    'onionxt': ('src/onionxt.livecodescript', r'^\s*constant\s+kOxVersion\s*=\s*"([^"]+)"'),
    'nostrxt': ('src/nostrxt.livecodescript', r'^\s*constant\s+kNxVersion\s*=\s*"([^"]+)"'),
    'docxt': ('src/docxt.livecodescript', r'^\s*constant\s+kDxVersion\s*=\s*"([^"]+)"'),
    'mailxt': ('src/mailxt.livecodescript', r'^\s*constant\s+kMailVersion\s*=\s*"([^"]+)"'),
    'mqttxt': ('src/mqttxt.livecodescript', r'^\s*constant\s+kMqttVersion\s*=\s*"([^"]+)"'),
}

# A member's licence files: (path in the member or OPENSSL, name in
# licenses/ or None for its own, "leading-comment" when only the comment at
# the top of the file is shipped: the notices of sources compiled into the
# libraries)
LICENCES = {
    'sodiumxt': [('LICENSE', None, None), ('src/vendor/LICENSE', 'trezor-crypto-LICENSE', None),
                 ('src/vendor/sha3.c', 'RHash-SHA3-NOTICE.txt', 'leading-comment')],
    'torrentxt': [('LICENSE', None, None), ('THIRD-PARTY-LICENSES.md', None, None),
                  (OPENSSL, 'OpenSSL-LICENSE.txt', None)],
    'enetxt': [('LICENSE', None, None), ('THIRD-PARTY-LICENSES.md', None, None)],
    'datachannelxt': [('LICENSE', None, None), ('THIRD-PARTY-LICENSES.md', None, None),
                      (OPENSSL, 'OpenSSL-LICENSE.txt', None)],
    'box2dxt': [('LICENSE', None, None)],
    'coinxt': [('LICENSE', None, None), ('THIRD-PARTY-LICENSES.md', None, None),
               ('native/vendor/LICENSE', 'trezor-crypto-LICENSE', None),
               ('native/vendor/address.c', 'trezor-crypto-address-NOTICE.txt', 'leading-comment'),
               ('native/vendor/hasher.c', 'trezor-crypto-hasher-NOTICE.txt', 'leading-comment')],
    'curlxt': [('LICENSE', None, None), ('THIRD-PARTY-LICENSES.md', None, None),
               (OPENSSL, 'OpenSSL-LICENSE.txt', None)],
    # Box3D's MIT text is in the member's LICENSE, below its own
    'box3dxt': [('LICENSE', None, None)],
    # miniaudio's terms (the public domain or MIT No Attribution, its
    # author's choice of two) are in the member's LICENSE, below its own
    'audioxt': [('LICENSE', None, None)],
    # stb_image's and fast_obj's MIT texts are in the member's LICENSE too
    'render3dxt': [('LICENSE', None, None)],
    # libxlsxwriter (and the FreeBSD, tmpfileplus and MD5 code it carries),
    # zlib with its minizip, and Expat: each one's terms are in this file
    'xlsxt': [('LICENSE', None, None), ('THIRD-PARTY-LICENSES.md', None, None)],
    # SDL 3's zlib terms, and the BSD terms of the HIDAPI copy SDL carries,
    # are in the member's LICENSE, below its own
    'gamepadxt': [('LICENSE', None, None)],
    # PDFium's own licence and those of what it compiles in, from the
    # licenses/ folder of the pinned archives
    'pdfxt': [('LICENSE', None, None), ('THIRD-PARTY-LICENSES.md', None, None)],
    # libwebp's BSD terms, and the patent grant that comes with it, are in
    # the member's LICENSE, below its own
    'webpxt': [('LICENSE', None, None)],
    # zxing-cpp's Apache 2.0 text, and the BSD terms of the Zint backend its
    # writer is built on (with the two fonts Zint embeds), are in the
    # member's LICENSE, below its own
    'barcodext': [('LICENSE', None, None)],
    # tinyosc's terms (oscxt) and RtMidi's (midixt), the one component each
    # library compiles in
    'oscxt': [('LICENSE', None, None), ('THIRD-PARTY-LICENSES.md', None, None)],
    'midixt': [('LICENSE', None, None), ('THIRD-PARTY-LICENSES.md', None, None)],
    # llama.cpp's, ggml's and whisper.cpp's MIT texts, and miniaudio's MIT
    # No Attribution, are in the member's LICENSE, below its own
    'aixt': [('LICENSE', None, None)],
    # QuickJS-ng's MIT text is in the member's LICENSE
    'jsxt': [('LICENSE', None, None)],
    # mjansson/mdns is public domain; its text is in the member's LICENSE
    'lanxt': [('LICENSE', None, None)],
    # joan2937/lg is public domain; its text is in the member's LICENSE
    'gpioxt': [('LICENSE', None, None)],
    # openpnp-capture (MIT) and, in the Linux libraries, libjpeg-turbo
    'camxt': [('LICENSE', None, None), ('THIRD-PARTY-LICENSES.md', None, None)],
    # no code of anyone else's is inside: the member's own MIT text is all
    'serialxt': [('LICENSE', None, None)],
    # Hunspell's notices and its MPL 1.1 text in full (its GPL and LGPL
    # choices stay open), with where its source is, and the Unicode license
    # of the letter tables
    'spellxt': [('LICENSE', None, None), ('THIRD-PARTY-LICENSES.md', None, None)],
    'artnetxt': [('LICENSE', None, None)],
    # DuckDB's MIT text and every library it compiles in, each in full
    'duckdbxt': [('LICENSE', None, None), ('THIRD-PARTY-LICENSES.md', None, None)],
    # FreeTDS's LGPL text in full (with where its source is) and OpenSSL's,
    # which FreeTDS's library links in
    'mssqlxt': [('LICENSE', None, None), ('THIRD-PARTY-LICENSES.md', None, None),
                (OPENSSL, 'OpenSSL-LICENSE.txt', None)],
    # Tesseract's, Leptonica's and the image libraries' notices, each in full
    'ocrxt': [('LICENSE', None, None), ('THIRD-PARTY-LICENSES.md', None, None)],
    'onionxt': [('LICENSE', None, None)],
    'nostrxt': [('LICENSE', None, None)],
    'docxt': [('LICENSE', None, None)],
    'mailxt': [('LICENSE', None, None)],
    'mqttxt': [('LICENSE', None, None)],
}


def P(kind, member, ident, main, file, probe, expect, **extra):
    row = collections.OrderedDict([('kind', kind), ('member', member), ('id', ident), ('main', main),
                                   ('file', file), ('probe', probe), ('expect', expect)])
    row.update(extra)
    return row


# THE TABLE: one row per package, in load order (a package after the ones it
# requires). An 'lcb' row carries its member's committed libraries unless it
# says native=False (a pure LCB module, which needs none on any platform).
# id, main, stack, title, author, requires, probe and expect are
# Beyond's builder's, so a package and the built-in copy are one extension;
# "file" names the .lce (the Extension Manager reads the id and version from
# the manifest and of the file name only that it ends in .lce). A probe is an
# expression tools/lce-engine-check.lc evaluates after loading the package,
# and expect a regular expression its value must match.
PACKAGES = [
    P('lcb', 'sodiumxt', 'org.openxtalk.library.sodium', 'src/sodium.lcb', 'sodiumxt',
      'sxVersion()', '^SodiumXT [0-9]'),
    # TorrentXT has no version handler; btLastError() calls into the library
    # without starting a session
    P('lcb', 'torrentxt', 'org.openxtalk.library.torrent', 'src/torrent.lcb', 'torrentxt',
      'btLastError()', '^$'),
    P('lcs', 'torrentxt', 'torrentHelpers', 'examples/torrent-helpers.livecodescript', 'torrentxt-helpers',
      'btFormatBytes(2048)', r'^2(\.0+)? KiB$', stack='torrentHelpers', title='TorrentXT helpers',
      author='xTalk Suite contributors', requires=['org.openxtalk.library.torrent']),
    P('lcb', 'enetxt', 'org.openxtalk.library.enet', 'src/enet.lcb', 'enetxt',
      'enLibraryVersion()', '^enet [0-9]'),
    P('lcs', 'enetxt', 'enetHelpers', 'examples/enet-helpers.livecodescript', 'enetxt-helpers',
      'enFormatBytes(2048)', r'^2(\.0+)? KiB$', stack='enetHelpers', title='enetxt helpers',
      author='xTalk Suite contributors', requires=['org.openxtalk.library.enet']),
    P('lcb', 'datachannelxt', 'org.openxtalk.library.datachannel', 'src/datachannel.lcb', 'datachannelxt',
      'dcLibraryVersion()', '^libdatachannel v?[0-9]'),
    P('lcs', 'datachannelxt', 'dataChannelHelpers', 'examples/datachannel-helpers.livecodescript',
      'datachannelxt-helpers', 'dcFormatBytes(2048)', r'^2(\.0+)? KiB$', stack='dataChannelHelpers',
      title='DataChannelXT helpers', author='xTalk Suite contributors',
      requires=['org.openxtalk.library.datachannel']),
    P('lcb', 'box2dxt', 'org.openxtalk.box2dxt', 'src/box2dxt.lcb', 'box2dxt', 'b2Version()', '^4$'),
    P('lcs', 'box2dxt', 'box2dxt-kit', 'src/box2dxt-kit.livecodescript', 'box2dxt-kit',
      'b2kVersion()', '^4$', stack='box2dxt-kit', title='Box2Dxt Kit', author='Box2Dxt contributors',
      requires=['org.openxtalk.box2dxt']),
    P('lcb', 'coinxt', 'org.openxtalk.library.coin', 'src/coinxt.lcb', 'coinxt',
      'cxKeccak256Len()', '^32$'),
    P('lcs', 'coinxt', 'coinxt', 'src/coinxt.livecodescript', 'coinxt-script',
      'cxHexEncode(numToByte(0))', '^00$', stack='coinxt', title='CoinXT script layer',
      author='xTalk Suite contributors', requires=['org.openxtalk.library.coin']),
    # curlxt (2026-11-14): libcurl, its helpers, and the tsNet calls over
    # them. cuWaitingCount() and tsNetVersion() need no request at all.
    P('lcb', 'curlxt', 'org.openxtalk.library.curl', 'src/curl.lcb', 'curlxt',
      'cuLibraryVersion()', '^curlxt ABI [0-9]+; libcurl/[0-9]'),
    P('lcs', 'curlxt', 'curlHelpers', 'src/curl-helpers.livecodescript', 'curlxt-helpers',
      'cuWaitingCount()', '^0$', stack='curlHelpers', title='curlxt helpers',
      author='xTalk Suite contributors', requires=['org.openxtalk.library.curl']),
    P('lcs', 'curlxt', 'tsNetCompat', 'src/tsnet.livecodescript', 'curlxt-tsnet',
      'tsNetVersion()', r'^1\.4\.5$', stack='tsNetCompat', title='tsNet calls (curlxt)',
      author='xTalk Suite contributors', requires=['curlHelpers']),
    # LiveCode Create Classic 11's liburlHttpRequest calls over the helpers
    # (2026-11-29). liburlHttpVersion() makes no request.
    P('lcs', 'curlxt', 'liburlHttp', 'src/liburlhttp.livecodescript', 'curlxt-liburlhttp',
      'liburlHttpVersion()', r'^1\.0\.0$', stack='liburlHttp', title='LibURL HTTP calls (curlxt)',
      author='curlxt contributors', requires=['curlHelpers']),
    # box3dxt (2026-11-21, the day after it joined with its libraries): 3-D
    # rigid bodies and the software renderer. b3LibraryVersion() checks the
    # ABI first, so a library of another release fails the probe by name.
    # Its module id spells the digit out (boxthreed): lc-compile warns on a
    # digit in a namespace component, and the Extension Builder runs -Werror
    # (the header of box3dxt.lcb).
    P('lcb', 'box3dxt', 'org.openxtalk.library.boxthreed', 'src/box3dxt.lcb', 'box3dxt',
      'b3LibraryVersion()', '^box3dxt ABI [0-9]+; Box3D [0-9]+\\.[0-9]+'),
    # The b3k game Kit (2026-11-21, #193): box2dxt's b2k Kit in 3D, one
    # script-only stack over box3dxt's extension (and render3dxt's when that
    # is loaded, which it asks for at run time, so it requires only box3dxt).
    # Its author is the Kit's own doc block's.
    P('lcs', 'box3dxt', 'box3dxt-kit', 'src/box3dxt-kit.livecodescript', 'box3dxt-kit',
      'b3kVersion()', '^1$', stack='box3dxt-kit', title='Box3Dxt Kit', author='xTalk Suite contributors',
      requires=['org.openxtalk.library.boxthreed']),
    # audioxt (2026-11-21, the day its libraries were committed, #198):
    # miniaudio's mixing, streaming, 3-D sound and microphone capture,
    # beside the engine's own play. auLibraryVersion() checks the ABI first,
    # so a library of another release fails the probe by name, and it opens
    # no device, so the probe needs no sound card.
    P('lcb', 'audioxt', 'org.openxtalk.library.audioxt', 'src/audioxt.lcb', 'audioxt',
      'auLibraryVersion()', '^audioxt ABI [0-9]+; miniaudio [0-9]+\\.[0-9]+'),
    # render3dxt (2026-11-21, the day after it joined): the textured software
    # renderer that draws what box3dxt simulates. Only its web archive is
    # committed, which no package carries, so this row waits like xlsxt's
    # until its first release-binaries dispatch. r3LibraryVersion() checks
    # the ABI first; its module id spells the digit out as box3dxt's does.
    P('lcb', 'render3dxt', 'org.openxtalk.library.renderthreed', 'src/render3dxt.lcb',
      'render3dxt', 'r3LibraryVersion()', '^render3dxt [0-9.]+ ABI [0-9]+;'),
    # xlsxt (2026-11-21): joined 2026-11-20 with no library committed, so
    # this row waited (EVERY EXTENSION HAS A PACKAGE, above) until its first
    # release-binaries dispatch landed them the next day (#196: the six
    # desktop rows and the four Android ids); nobody had to come back to it.
    # xlLibraryVersion() checks the ABI first.
    P('lcb', 'xlsxt', 'org.openxtalk.library.xlsxt', 'src/xlsxt.lcb', 'xlsxt',
      'xlLibraryVersion()', '^xlsxt ABI [0-9]+; libxlsxwriter [0-9]'),
    # gamepadxt (2026-11-21, landed with its libraries, #185): game
    # controllers through SDL 3's gamepad subsystem. Desktop only: it has no
    # Android libraries on purpose (SDL reaches controllers there through its
    # own Java layer, which an OXT app has not got; tools/test-build-android.py,
    # NO_ANDROID), and Android is all four or none here. gpLibraryVersion()
    # checks the ABI first and asks SDL only its version, so the probe opens
    # no device and needs no controller.
    P('lcb', 'gamepadxt', 'org.openxtalk.library.gamepadxt', 'src/gamepadxt.lcb', 'gamepadxt',
      'gpLibraryVersion()', '^SDL 3\\.[0-9]+\\.[0-9]+$'),
    # pdfxt (#191): read-only PDF through PDFium. Two files a platform: its
    # own library and the pinned prebuilt PDFium beside it, which the shim
    # loads from its own folder at run time (so no import names it); a
    # package carries every file of a platform's folder, so both go in. It
    # joined with no library committed and the row waited until its first
    # release-binaries dispatch landed them (run 44990932105, 2026-11-22).
    # pdfLibraryVersion() checks the ABI first and does not load PDFium.
    P('lcb', 'pdfxt', 'org.openxtalk.library.pdfxt', 'src/pdfxt.lcb', 'pdfxt',
      'pdfLibraryVersion()', '^pdfxt ABI [0-9]+; PDFium chromium/[0-9]+'),
    # webpxt (2026-11-21, landed with its libraries, #199): WebP pictures
    # read and written through libwebp, compiled in. wpLibraryVersion()
    # checks the ABI first, so a library of another release fails the probe
    # by name, and it reads no picture.
    P('lcb', 'webpxt', 'org.openxtalk.library.webpxt', 'src/webpxt.lcb', 'webpxt',
      'wpLibraryVersion()', '^webpxt ABI [0-9]+; libwebp [0-9]+\\.[0-9]+'),
    # barcodext (2026-11-21, landed with its libraries, #199): barcodes and
    # QR codes read from pictures and made into them through zxing-cpp,
    # compiled in. bcLibraryVersion() checks the ABI first and reads no
    # picture.
    P('lcb', 'barcodext', 'org.openxtalk.library.barcodext', 'src/barcodext.lcb', 'barcodext',
      'bcLibraryVersion()', '^barcodext ABI [0-9]+; zxing-cpp [0-9]+\\.[0-9]+'),
    # ShowControl (#200): OSC, MIDI and Art-Net. oscxt and midixt joined with
    # no library committed, so their rows waited for their first
    # release-binaries dispatch (run 44985328988, 2026-11-22: the six
    # desktop libraries of each). Each probe answers the loaded library's ABI
    # number, 2 for this binding (box2dxt's b2Version() is the precedent), so
    # a library of another release fails it by name; neither opens a socket
    # or a port.
    P('lcb', 'oscxt', 'org.openxtalk.library.osc', 'src/osc.lcb', 'oscxt', 'oscVersion()', '^2$'),
    P('lcb', 'midixt', 'org.openxtalk.library.midi', 'src/midi.lcb', 'midixt', 'midiVersion()', '^2$'),
    # artnetxt binds no library of its own: it builds and reads Art-Net
    # packets in LCB and the engine's datagram sockets carry them. So it is
    # a pure module (native=False): no code/ folder, nothing to wait for. Its
    # probe builds an ArtPoll, which is 14 bytes (the ID, the OpCode, the
    # protocol version, the flags and the diagnostic priority).
    P('lcb', 'artnetxt', 'org.openxtalk.library.artnet', 'src/artnet.lcb', 'artnetxt',
      'the number of bytes in artnetBuildPoll()', '^14$', native=False),
    # duckdbxt (2026-11-30): SQL over CSV, Parquet and JSON files through
    # DuckDB, compiled in. It joined with no library committed; its first
    # release-binaries dispatch landed them on 2026-12-01 (run 46690429266).
    # duckLibraryVersion() checks the ABI first and opens no database.
    P('lcb', 'duckdbxt', 'org.openxtalk.library.duckdbxt', 'src/duckdbxt.lcb', 'duckdbxt',
      'duckLibraryVersion()', '^v[0-9]+\\.[0-9]+\\.[0-9]+'),
    # mssqlxt (2026-11-30): SQL Server and Azure SQL through FreeTDS's
    # DB-Library. Two files a platform, like pdfxt: the shim and
    # freetds.<ext>, FreeTDS built by the same CMake (LGPL, so never linked
    # in), which the shim loads from its own folder; a package carries every
    # file of a platform's folder, so both go in. It joined with no library
    # committed, so this row WAITS for its first release-binaries dispatch.
    # mssqlLibraryVersion() checks the ABI, loads FreeTDS and asks its
    # version, which proves the pair, and connects to nothing.
    P('lcb', 'mssqlxt', 'org.openxtalk.library.mssqlxt', 'src/mssqlxt.lcb', 'mssqlxt',
      'mssqlLibraryVersion()', '^mssqlxt ABI [0-9]+; freetds v[0-9]+\\.[0-9]+'),
    # ocrxt (2026-11-30): text recognition through Tesseract and Leptonica,
    # linked in. No language data is in a package (a stack downloads it). It
    # joined with no library committed, so this row WAITS for its first
    # release-binaries dispatch. ocrLibraryVersion() checks the ABI and asks
    # the two libraries their versions; it opens no engine.
    P('lcb', 'ocrxt', 'org.openxtalk.library.ocrxt', 'src/ocrxt.lcb', 'ocrxt',
      'ocrLibraryVersion()', '^ocrxt ABI [0-9]+; tesseract [0-9]+\\.[0-9]+'),
    P('lcs', 'onionxt', 'onionxt', 'src/onionxt.livecodescript', 'onionxt',
      'oxVersion()', r'^[0-9]+\.[0-9]+', stack='onionxt', title='OnionXT', author='xTalk Suite contributors',
      requires=[]),
    # onion-httpd has only commands, so the probe looks for one in the
    # stack's handler list
    P('lcs', 'onionxt', 'onion-httpd', 'src/onion-httpd.livecodescript', 'onionxt-httpd',
      '"oxhServe" is among the words of the revAvailableHandlers of stack "onion-httpd"', '^true$',
      stack='onion-httpd', title='OnionXT HTTP server', author='xTalk Suite contributors', requires=['onionxt']),
    P('lcs', 'nostrxt', 'nostrxt', 'src/nostrxt.livecodescript', 'nostrxt',
      'nxVersion()', '^NostrXT [0-9]', stack='nostrxt', title='NostrXT', author='xTalk Suite contributors',
      requires=[]),
    P('lcs', 'nostrxt', 'nostr-relay', 'src/nostr-relay.livecodescript', 'nostrxt-relay',
      'nxrVersion()', '^NostrXT relay NostrXT [0-9]', stack='nostr-relay', title='NostrXT relay client',
      author='xTalk Suite contributors', requires=['nostrxt']),
    # docxt is one script library with no native code, so its package is the
    # library and its licence; the probe is its version handler.
    P('lcs', 'docxt', 'docxt', 'src/docxt.livecodescript', 'docxt',
      'docxVersion()', '^docxt [0-9]', stack='docxt', title='docxt', author='xTalk Suite contributors',
      requires=[]),
    # mailxt (2026-11-30): one script library over the engine's own sockets,
    # so it needs no other package. mailVersion() opens no connection.
    P('lcs', 'mailxt', 'mailxt', 'src/mailxt.livecodescript', 'mailxt',
      'mailVersion()', r'^mailxt [0-9]', stack='mailxt', title='mailxt', author='mailxt contributors',
      requires=[]),
    # mqttxt (2026-12-26): one script library, an MQTT client over the
    # engine's own sockets (and the browser's WebSocket in a web page), so
    # it needs no other package. mqttVersion() opens no connection.
    P('lcs', 'mqttxt', 'mqttxt', 'src/mqttxt.livecodescript', 'mqttxt',
      'mqttVersion()', r'^mqttxt [0-9]', stack='mqttxt', title='mqttxt', author='xTalk Suite contributors',
      requires=[]),
    # jsxt (2026-12-06): JavaScript run inside a stack through QuickJS-ng,
    # compiled in. It joined with no library committed, so this row WAITS
    # until its first release-binaries dispatch lands them.
    # jsLibraryVersion() checks the ABI first and makes no context.
    P('lcb', 'jsxt', 'org.openxtalk.library.jsxt', 'src/jsxt.lcb', 'jsxt',
      'jsLibraryVersion()', '^jsxt ABI [0-9]+; QuickJS-ng [0-9]+\\.[0-9]+'),
    # lanxt (2026-12-06): mDNS and DNS-SD over mjansson/mdns, one header
    # compiled in. Desktop only. It joined with no library committed, so
    # this row WAITS until its first release-binaries dispatch lands them.
    # lanLibraryVersion() checks the ABI first and opens no socket.
    P('lcb', 'lanxt', 'org.openxtalk.library.lanxt', 'src/lanxt.lcb', 'lanxt',
      'lanLibraryVersion()', '^lanxt ABI [0-9]+; mdns [0-9]+\\.[0-9]+'),
    # gpioxt (2026-12-06): GPIO, I2C and SPI over joan2937/lg, compiled
    # into the Linux libraries; the Windows and macOS ones are its simulator
    # alone. Desktop only. It joined with no library committed, so this row
    # WAITS until its first release-binaries dispatch lands them.
    # gpioLibraryVersion() checks the ABI first and opens no device; the
    # probe runs on Linux, so it names lg.
    P('lcb', 'gpioxt', 'org.openxtalk.library.gpioxt', 'src/gpioxt.lcb', 'gpioxt',
      'gpioLibraryVersion()', '^gpioxt ABI [0-9]+; lg [0-9]+\\.[0-9]+'),
    # camxt (2026-12-06): webcams over openpnp-capture (Video4Linux2,
    # DirectShow, AVFoundation), with libjpeg-turbo inside the Linux
    # libraries, and a simulated camera. Desktop only. It joined with no
    # library committed, so this row WAITS until its first release-binaries
    # dispatch lands them. camLibraryVersion() checks the ABI first and
    # opens no camera.
    P('lcb', 'camxt', 'org.openxtalk.library.camxt', 'src/camxt.lcb', 'camxt',
      'camLibraryVersion()', '^camxt ABI [0-9]+; openpnp-capture [0-9]+\\.[0-9]+'),
    # serialxt (2026-12-26): serial ports through the operating system's own
    # calls, with nothing vendored, and simulated ports. Desktop only. It
    # joined with no library committed, so this row WAITS until its first
    # release-binaries dispatch lands them. serialLibraryVersion() checks
    # the ABI first and opens no port; it ends with the system's name, and
    # the probe runs on Linux.
    P('lcb', 'serialxt', 'org.openxtalk.library.serialxt', 'src/serialxt.lcb', 'serialxt',
      'serialLibraryVersion()', '^serialxt ABI [0-9]+; Linux$'),
    # spellxt (2026-12-26): spelling checked and words suggested through
    # Hunspell, compiled in. No dictionary is in a package: a stack
    # downloads the ones it uses, each with its authors' own license. It
    # joined with no desktop or Android library committed, so this row
    # WAITS until its first release-binaries dispatch lands them.
    # spellLibraryVersion() checks the ABI first and opens no dictionary.
    P('lcb', 'spellxt', 'org.openxtalk.library.spellxt', 'src/spellxt.lcb', 'spellxt',
      'spellLibraryVersion()', '^spellxt ABI [0-9]+; Hunspell [0-9]+\\.[0-9]+'),
    # aixt (2026-11-30): local language models and speech recognition
    # through llama.cpp and whisper.cpp, compiled in. 64-bit only by design
    # (a model of useful size does not fit a 32-bit process: aixt/CLAUDE.md,
    # "As built"), so desktop= names the four platforms it owes, and it has
    # no Android libraries. Its libraries were committed by its first
    # release-binaries dispatch (run 46571526482, 2026-12-01).
    # aiLibraryVersion() checks the ABI first and loads no model.
    P('lcb', 'aixt', 'org.openxtalk.library.aixt', 'src/aixt.lcb', 'aixt',
      'aiLibraryVersion()', '^aixt [0-9.]+ \\(llama\\.cpp b[0-9]+, whisper\\.cpp [0-9.]+\\)$',
      desktop=('x86_64-win32', 'x86_64-linux', 'arm64-linux', 'universal-mac')),
]

# An extension member of tools/member-registry.py that has NO package, and
# why: {member: reason}. Empty, and meant to stay so (the owner's rule,
# 2026-11-21: every extension is on the site). A member whose libraries are
# not committed yet does not belong here: give it its row, which waits for
# them by itself. An entry for a member that has a row, or that is not an
# extension of the registry, is refused as stale.
NOT_PACKAGED = {}

# The workflow that builds and publishes the packages: its `paths:` list
# must take in every file a package is made of
WORKFLOW = os.path.join(ROOT, '.github', 'workflows', 'lce-packages.yml')


def load_tool(name):
    """A neighbouring tool, exec-loaded by path (tools/ is no package)."""
    path = os.path.join(ROOT, 'tools', name)
    spec = importlib.util.spec_from_file_location(name.replace('-', '_')[:-3], path)
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    return mod


_TABLES = {}


def suite_tables():
    """(extension member names in registry order, {member: ships list}) from
    tools/member-registry.py and tools/check-binary-freshness.py, the suite's
    own tables: what a member IS, and which platforms it has committed
    libraries for. Read once."""
    if not _TABLES:
        reg = load_tool('member-registry.py')
        fresh = load_tool('check-binary-freshness.py')
        _TABLES['extensions'] = [m.name for m in reg.MEMBERS if m.kind == 'extension']
        _TABLES['ships'] = {m['name']: list(m['ships']) for m in fresh.MEMBERS}
    return _TABLES['extensions'], _TABLES['ships']


def waiting():
    """{row id: why} for the rows that wait (EVERY EXTENSION HAS A PACKAGE):
    an LCB row whose member ships no platform a package carries yet and has
    committed no library for one, and any row that requires a waiting one (a
    helper without its library would install and then fail on its first
    call). Only the package's platforms count: no package carries the web
    archive (wasm32-emscripten), which OXT-Beyond links into its web engine
    and which can land before a member's other libraries."""
    _, ships = suite_tables()
    out = collections.OrderedDict()
    for row in PACKAGES:
        if row['kind'] == 'lcb':
            if not native(row):
                continue  # a pure LCB module owes no library, so never waits
            shipped = ships.get(row['member'])
            if shipped is None:
                continue  # no freshness row: check_table refuses it
            if not [p for p in shipped if p in PLATFORMS + ANDROID] and not libraries(row):
                out[row['id']] = ('%s has committed no library yet for a platform a package '
                                  'carries (its `ships` row in tools/check-binary-freshness.py '
                                  'names none)' % row['member'])
        else:
            for r in row['requires']:
                if r in out:
                    out[row['id']] = 'it requires %s, which waits' % r
                    break
    return out


def native(row):
    """Whether an LCB row carries native libraries (every 'lcb' row does
    unless it says native=False)."""
    return row['kind'] == 'lcb' and row.get('native', True) is not False


def active():
    """The rows that are packaged today, in table order."""
    wait = waiting()
    return [row for row in PACKAGES if row['id'] not in wait]

# Appended to a script library that handles neither message itself:
# Beyond's builder's LCS_WRAPPER, with this tool named instead. The guard
# keeps a second extensionInitialize from inserting the script twice;
# appended at the END so that no declaration moves (script-level
# declarations resolve by position, engine note 1.2).
LCS_WRAPPER = '''
-- xTalk Suite: added when this library was packaged as an extension (see
-- tools/build-lce-packages.py in the xtalk-suite repository). The IDE
-- sends extensionInitialize to a script library extension when it loads it
-- and extensionFinalize when it unloads it.
on extensionInitialize
   if the target is not me then
      pass extensionInitialize
   end if

   if the long id of me is not among the lines of the backScripts then
      insert the script of me into back
   end if

   if the environment contains "development" then
      set the _ideoverride of me to true
   end if
end extensionInitialize

on extensionFinalize
   if the target is not me then
      pass extensionFinalize
   end if

   remove the script of me from back
end extensionFinalize
'''


class Problem(Exception):
    pass


def log(msg=''):
    print(msg, flush=True)


def member_path(member, rel):
    return os.path.join(ROOT, member, *rel.split('/'))


def read(path):
    with open(path, 'rb') as f:
        return f.read()


def member_version(member):
    rel, pattern = VERSION_FROM[member]
    text = read(member_path(member, rel)).decode('utf-8', 'replace')
    found = re.findall(pattern, text, re.M)
    if len(found) != 1:
        raise Problem('%s/%s: %d version declarations (%s), expected one' % (member, rel, len(found), pattern))
    if not re.match(r'^[0-9]+(\.[0-9]+){1,3}([-+][0-9A-Za-z.-]+)?$', found[0]):
        raise Problem('%s/%s: version %r is not a version' % (member, rel, found[0]))
    return found[0]


def lcs_header(data):
    """The stack name of a `script "<name>"` first line, or None."""
    text = data.decode('utf-8', 'replace').lstrip('﻿')
    first = text.split('\n', 1)[0].strip()
    m = re.match(r'^script\s+"([^"]+)"\s*$', first, re.I)
    return m.group(1) if m else None


def lcb_module_id(text):
    m = re.search(r'^\s*(?:library|widget|module)\s+([A-Za-z0-9_.]+)\s*$', text, re.M)
    return m.group(1) if m else None


def libraries(row):
    """[(platform id, path on disk)] of an LCB row's committed libraries."""
    code = member_path(row['member'], 'src/code')
    found = []
    for platform in PLATFORMS + ANDROID:
        folder = os.path.join(code, platform)
        if not os.path.isdir(folder):
            continue
        for name in sorted(os.listdir(folder)):
            if not name.startswith('.'):
                found.append((platform, os.path.join(folder, name)))
    return found


# --- PE imports (only what the runtime check needs) -------------------------

def pe_machine_and_imports(data, what):
    """(machine, [imported DLL names]) of a PE image."""
    try:
        if data[:2] != b'MZ':
            raise Problem('%s: not a PE image' % what)
        pe = struct.unpack_from('<I', data, 0x3c)[0]
        if data[pe:pe + 4] != b'PE\0\0':
            raise Problem('%s: no PE signature' % what)
        machine, nsect = struct.unpack_from('<HH', data, pe + 4)
        opt_size = struct.unpack_from('<H', data, pe + 20)[0]
        opt = pe + 24
        magic = struct.unpack_from('<H', data, opt)[0]
        dirs = opt + (112 if magic == 0x20b else 96)
        imp_rva = struct.unpack_from('<I', data, dirs + 8)[0]
        sections = []
        for i in range(nsect):
            s = opt + opt_size + 40 * i
            vsize, va, rsize, raw = struct.unpack_from('<IIII', data, s + 8)
            sections.append((va, max(vsize, rsize), raw))

        def off(rva):
            for va, size, raw in sections:
                if va <= rva < va + size:
                    return rva - va + raw
            raise Problem('%s: RVA 0x%x is in no section' % (what, rva))

        names = []
        if imp_rva:
            at = off(imp_rva)
            while True:
                name_rva = struct.unpack_from('<I', data, at + 12)[0]
                if name_rva == 0:
                    break
                start = off(name_rva)
                names.append(data[start:data.index(b'\0', start)].decode('ascii'))
                at += 20
        return machine, names
    except (struct.error, ValueError, UnicodeDecodeError) as err:
        raise Problem('%s: unreadable PE image (%s)' % (what, err))


def is_system_dll(name):
    n = name.lower()
    return n in SYSTEM_DLLS or n.startswith(SYSTEM_DLL_PREFIXES)


def runtime_needs(platform, path):
    """The non-system DLLs a Windows library imports, lower-cased."""
    machine, imports = pe_machine_and_imports(read(path), path)
    want = WINDOWS[platform][1]
    if machine != want:
        raise Problem('%s: PE machine 0x%04x, expected 0x%04x for %s' % (path, machine, want, platform))
    return sorted(d.lower() for d in imports if not is_system_dll(d))


# --- table ------------------------------------------------------------------

def check_table():
    """Problems with PACKAGES against the tree; [] when it holds."""
    problems = []
    seen_ids, seen_files, loaded = set(), set(), set()
    _, ships = suite_tables()
    wait = waiting()
    for row in PACKAGES:
        where = '%s %s' % (row['member'], row['id'])
        try:
            if row['member'] not in VERSION_FROM or row['member'] not in LICENCES:
                raise Problem('%s: no VERSION_FROM or LICENCES entry for the member' % where)
            member_version(row['member'])
            path = member_path(row['member'], row['main'])
            if not os.path.isfile(path):
                raise Problem('%s: %s/%s is missing' % (where, row['member'], row['main']))
            data = read(path)
            if row['kind'] == 'lcb':
                ident = lcb_module_id(data.decode('utf-8', 'replace'))
                if ident != row['id']:
                    raise Problem('%s: the .lcb declares %r' % (where, ident))
                if row.get('native', True) not in (True, False):
                    raise Problem('%s: native=%r (True or False)' % (where, row['native']))
                if not native(row):
                    # a pure module: the package would leave out a library
                    # committed under it, so one there is a mistake
                    if libraries(row):
                        raise Problem('%s: native=False, but %s has committed libraries (%s): drop '
                                      'native=False' % (where, row['member'],
                                                        ', '.join(sorted({p for p, _ in libraries(row)}))))
                else:
                    # Whether its libraries are owed is the freshness gate's
                    # `ships` row: without one, a member with none would wait
                    # forever instead of failing
                    if row['member'] not in ships:
                        raise Problem('%s: %s has no row in tools/check-binary-freshness.py MEMBERS, so '
                                      'nothing says which libraries it owes (a module that binds no '
                                      'library of its own says native=False)' % (where, row['member']))
                    desktop = row.get('desktop', PLATFORMS)
                    if not (isinstance(desktop, tuple) and desktop
                            and all(p in PLATFORMS for p in desktop)
                            and len(set(desktop)) == len(desktop)):
                        raise Problem('%s: desktop=%r must be a tuple of the desktop PLATFORMS, each once'
                                      % (where, desktop))
                    if row['id'] not in wait:   # a row that waits owes nothing yet
                        check_libraries(where, libraries(row), desktop)
            elif row['kind'] == 'lcs':
                if 'native' in row:
                    raise Problem('%s: native= is for an lcb row' % where)
                if not re.match(r'^[A-Za-z][A-Za-z0-9-]*$', row['stack']):
                    raise Problem('%s: stack %r must be a name without dots (the IDE loads a script '
                                  'library under the part of its file name before the first dot)'
                                  % (where, row['stack']))
                header = lcs_header(data)
                if header is not None and header.lower() != row['stack'].lower():
                    raise Problem('%s: the script starts with script "%s"' % (where, header))
                for r in row['requires']:
                    if r not in loaded:
                        raise Problem('%s: requires %s, which no earlier row provides' % (where, r))
            else:
                raise Problem('%s: kind %r' % (where, row['kind']))
            for rel, _, _ in LICENCES[row['member']]:
                if rel != OPENSSL and not os.path.isfile(member_path(row['member'], rel)):
                    raise Problem('%s: licence file %s/%s is missing' % (where, row['member'], rel))
            if row['id'] in seen_ids or row['file'] in seen_files:
                raise Problem('%s: id or file name used twice' % where)
            seen_ids.add(row['id'])
            seen_files.add(row['file'])
            loaded.add(row['id'])
        except Problem as err:
            problems.append(str(err))
    return problems + check_registry() + check_workflow_paths()


def check_libraries(where, libs, desktop=PLATFORMS):
    """An active LCB row's committed libraries: every desktop platform the
    row owes (all of them unless its desktop= names fewer), none it does not,
    Android all or none, and no Windows import nobody bundles.

    desktop= (aixt, 2026-11-30) is for a member that is 64-bit only BY
    DESIGN, with the reason in its own CLAUDE.md: its package then carries
    those platforms and the IDE installs it on no other. It is not a way to
    publish a package with a platform missing by accident: the row names
    what it owes, and a library committed for a platform it does not name is
    refused too, so the two cannot drift apart."""
    have = {p for p, _ in libs}
    missing = [p for p in desktop if p not in have]
    if missing:
        raise Problem('%s: no committed library for %s' % (where, ', '.join(missing)))
    extra = sorted(p for p in have if p in PLATFORMS and p not in desktop)
    if extra:
        raise Problem('%s: a library is committed for %s, which the row\'s desktop= does not name: '
                      'name it there, or drop desktop= once every platform is built'
                      % (where, ', '.join(extra)))
    missing = [p for p in ANDROID if p not in have]
    if missing and len(missing) != len(ANDROID):
        raise Problem('%s: Android libraries for some ABIs only, none for %s (all four, or none)'
                      % (where, ', '.join(missing)))
    for platform, lib in libs:
        if platform in WINDOWS:
            for dll in runtime_needs(platform, lib):
                if dll not in VC_RUNTIME_PINS[platform]:
                    raise Problem('%s: %s imports %s, which is neither a system DLL nor a pinned '
                                  'runtime DLL' % (where, os.path.relpath(lib, ROOT), dll))


def check_registry():
    """Every extension of tools/member-registry.py has a package (or a
    NOT_PACKAGED reason), and every package is an extension's."""
    extensions, _ = suite_tables()
    packaged = []
    for row in PACKAGES:
        if row['member'] not in packaged:
            packaged.append(row['member'])
    problems = []
    for m in extensions:
        if m not in packaged and m not in NOT_PACKAGED:
            problems.append('%s is an extension (tools/member-registry.py) with no package, so it would never '
                            'reach the extensions site: give it a PACKAGES row (one for a member with no library '
                            'yet waits for them), or name it in NOT_PACKAGED with the reason' % m)
    for m in packaged:
        if m not in extensions:
            problems.append('%s has a package but is not an extension of tools/member-registry.py' % m)
    for m, why in sorted(NOT_PACKAGED.items()):
        if m in packaged:
            problems.append('NOT_PACKAGED names %s, which has a package: drop the stale entry' % m)
        elif m not in extensions:
            problems.append('NOT_PACKAGED names %s, which is not an extension of tools/member-registry.py' % m)
        elif not (why or '').strip():
            problems.append('NOT_PACKAGED names %s without a reason' % m)
    return problems


# --- the workflow's path filter ------------------------------------------------

def glob_re(pattern):
    """A GitHub Actions filter glob: `**` any characters, `*` any but `/`
    (tools/test-native-lane-paths.py reads the native lanes the same way)."""
    out, i = '', 0
    while i < len(pattern):
        if pattern.startswith('**/', i):
            out += '(?:.*/)?'
            i += 3
        elif pattern.startswith('**', i):
            out += '.*'
            i += 2
        elif pattern[i] == '*':
            out += '[^/]*'
            i += 1
        else:
            out += re.escape(pattern[i])
            i += 1
    return re.compile('^' + out + '$')


def filter_takes(patterns, path):
    """Whether a change to `path` starts a workflow with these `paths:`
    (the LAST pattern that matches decides; a `!` pattern excludes)."""
    verdict = False
    for p in patterns:
        neg = p.startswith('!')
        if glob_re(p[1:] if neg else p).match(path):
            verdict = not neg
    return verdict


def workflow_paths(text):
    """The `paths:` list of lce-packages.yml's push trigger, as written (the
    pull_request trigger reuses it through the &lce-paths anchor)."""
    lines = text.split('\n')
    for i, line in enumerate(lines):
        if re.match(r'^\s+paths:\s*&lce-paths\s*$', line):
            out = []
            for item in lines[i + 1:]:
                m = re.match(r"""^\s+-\s+(['"])(.*)\1\s*$""", item)
                if not m:
                    break
                out.append(m.group(2))
            return out
    return None


def package_inputs(row):
    """The tree paths (suite-relative) a package is made of: its source, its
    licence files and, for an LCB row, its libraries (a hypothetical one on
    the first platform when none is committed yet, so a row that waits is
    held too: its libraries landing must start the build that packages it)."""
    m = row['member']
    paths = ['%s/%s' % (m, row['main'])]
    paths += ['%s/%s' % (m, rel) for rel, _, _ in LICENCES.get(m, []) if rel != OPENSSL]
    if native(row):
        libs = libraries(row) or [(PLATFORMS[2], m + '.so')]
        paths += ['%s/src/code/%s/%s' % (m, platform, os.path.basename(lib)) for platform, lib in libs]
    return paths


def check_workflow_paths(text=None):
    """Every file a package is made of starts lce-packages.yml when it
    changes."""
    if text is None:
        if not os.path.isfile(WORKFLOW):
            return ['%s is missing' % os.path.relpath(WORKFLOW, ROOT)]
        with open(WORKFLOW, encoding='utf-8') as f:
            text = f.read()
    patterns = workflow_paths(text)
    if not patterns:
        return ['lce-packages.yml: no `paths: &lce-paths` list under its push trigger']
    problems = []
    for row in PACKAGES:
        missed = [p for p in package_inputs(row) if not filter_takes(patterns, p)]
        if missed:
            named = ', '.join(missed[:3]) + (' and %d more' % (len(missed) - 3) if len(missed) > 3 else '')
            problems.append('%s %s: lce-packages.yml\'s paths do not take in %s, so a change there would build '
                            'no package' % (row['member'], row['id'], named))
    return problems


# --- stage ------------------------------------------------------------------

def xml_text(text):
    return (text.replace('&', '&amp;').replace('<', '&lt;').replace('>', '&gt;').replace('"', '&quot;'))


def lcs_manifest(row, version):
    """manifest.xml of a script library, in the element order LiveCode's
    extension-utils writes (extensionGenerateManifestForLCSExtension)."""
    lines = ['<package version="0.0">',
             '  <name>%s</name>' % xml_text(row['stack']),
             '  <title>%s</title>' % xml_text(row['title']),
             '  <author>%s</author>' % xml_text(row['author']),
             '  <version>%s</version>' % xml_text(version),
             '  <type>library</type>',
             '  <license>community</license>']
    for r in row['requires']:
        lines.append('  <requires name="%s"/>' % xml_text(r))
    lines.append('</package>')
    return ('\n'.join(lines) + '\n').encode('utf-8')


def wrap_lcs(data, stack):
    text = data.decode('utf-8', 'replace')
    has_init = re.search(r'^\s*(?:on|command)\s+extensionInitialize\b', text, re.M | re.I) is not None
    has_fini = re.search(r'^\s*(?:on|command)\s+extensionFinalize\b', text, re.M | re.I) is not None
    if has_init != has_fini:
        raise Problem('%s handles only one of extensionInitialize and extensionFinalize' % stack)
    out = data
    if lcs_header(data) is None:
        bom = b'\xef\xbb\xbf' if data.startswith(b'\xef\xbb\xbf') else b''
        out = bom + ('script "%s"\n' % stack).encode('ascii') + data[len(bom):]
    if not has_init:
        if not out.endswith(b'\n'):
            out += b'\n'
        out += LCS_WRAPPER.encode('ascii')
    return out


def leading_comment(data, what):
    text = data.decode('utf-8', 'replace').replace('\r\n', '\n').lstrip()
    if not text.startswith('/*') or '*/' not in text:
        raise Problem('%s does not start with a /* ... */ comment' % what)
    return text[:text.index('*/') + 2] + '\n'


def add_licences(row, folder, openssl):
    dest = os.path.join(folder, LICENCE_DIR)
    os.makedirs(dest, exist_ok=True)
    for rel, name, extract in LICENCES[row['member']]:
        target = os.path.join(dest, name or os.path.basename(rel))
        if os.path.exists(target):
            raise Problem('%s: two licence files are named %s' % (row['member'], os.path.basename(target)))
        if rel == OPENSSL:
            if openssl is None:
                raise Problem('%s needs OpenSSL\'s licence text: pass --openssl-licence (%s)'
                              % (row['member'], OPENSSL_LICENCE_URL))
            shutil.copyfile(openssl, target)
        elif extract == 'leading-comment':
            comment = leading_comment(read(member_path(row['member'], rel)), rel)
            text = ('The licence notice at the top of %s/%s in the xTalk Suite,\n'
                    'which is compiled into the native libraries of this extension:\n\n%s'
                    % (row['member'], rel, comment))
            with open(target, 'wb') as f:
                f.write(text.encode('utf-8'))
        else:
            shutil.copyfile(member_path(row['member'], rel), target)


def sha256_file(path):
    h = hashlib.sha256()
    with open(path, 'rb') as f:
        for block in iter(lambda: f.read(1 << 20), b''):
            h.update(block)
    return h.hexdigest()


def add_runtime(folder, platform, vc_runtime, release, warnings):
    """Copy into a package's code/<platform> folder the runtime DLLs its
    library imports. Returns the names copied."""
    copied = []
    for name in sorted(os.listdir(folder)):
        if not name.lower().endswith('.dll'):
            continue
        present = {n.lower() for n in os.listdir(folder)}
        for dll in runtime_needs(platform, os.path.join(folder, name)):
            if dll in present:
                continue
            if vc_runtime is None:
                warnings.append('%s/%s needs %s: NOT bundled (no --vc-runtime); it cannot load on a PC '
                                'without the Visual C++ Redistributable' % (platform, name, dll))
                continue
            src_dir = os.path.join(vc_runtime, WINDOWS[platform][0])
            match = [n for n in os.listdir(src_dir) if n.lower() == dll] if os.path.isdir(src_dir) else []
            if not match:
                raise Problem('%s/%s imports %s, which is not in %s' % (platform, name, dll, src_dir))
            target = os.path.join(folder, match[0])
            shutil.copyfile(os.path.join(src_dir, match[0]), target)
            pin = VC_RUNTIME_PINS[platform].get(dll)
            got = (sha256_file(target), os.path.getsize(target))
            if pin != got:
                msg = ('%s/%s from %s is SHA-256 %s, %d bytes; the pin (redistributable %s) is %s'
                       % (platform, match[0], src_dir, got[0], got[1], VC_RUNTIME_REDIST, pin))
                if release:
                    raise Problem(msg)
                warnings.append(msg + ' (kept: not a release build)')
            copied.append(match[0])
            present.add(dll)
    return copied


def write_runtime_notice(folder, copies):
    lines = [
        'Microsoft Visual C++ runtime',
        '',
        'These files of this extension are the Microsoft Visual C++ runtime, copied',
        'from Visual Studio 2022\'s redistributable %s so that the library next to' % VC_RUNTIME_REDIST,
        'them loads on a PC without the Visual C++ Redistributable installed:',
        '',
    ] + ['  ' + c for c in copies] + [
        '',
        'They are Microsoft\'s Distributable Code, under neither this extension\'s',
        'licence nor the GPL: Microsoft\'s terms for Visual Studio 2022 apply',
        '(https://visualstudio.microsoft.com/license-terms/, and the list of files',
        'that may be redistributed at',
        'https://learn.microsoft.com/visualstudio/releases/2022/redistribution).',
        'The latest redistributable is at',
        'https://learn.microsoft.com/cpp/windows/latest-supported-vc-redist',
        '',
    ]
    with open(os.path.join(folder, LICENCE_DIR, VC_RUNTIME_NOTICE), 'wb') as f:
        f.write('\r\n'.join(lines).encode('utf-8'))


def compile_lcb(row, folder, source_name, lc_compile, lci_dir, scratch, version):
    cmd = [lc_compile, '--modulepath', lci_dir, '--interface', os.path.join(scratch, row['id'] + '.lci'),
           '--manifest', 'manifest.xml', '--output', 'module.lcm', source_name]
    p = subprocess.run(cmd, cwd=folder, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, timeout=600)
    for line in p.stdout.decode('utf-8', 'replace').splitlines():
        log('  lc-compile: ' + line.rstrip())
    if p.returncode != 0:
        raise Problem('%s: lc-compile failed with exit code %d' % (row['id'], p.returncode))
    root = ET.parse(os.path.join(folder, 'manifest.xml')).getroot()
    if root.tag != 'package' or root.findtext('name') != row['id']:
        raise Problem('%s: manifest.xml names %r' % (row['id'], root.findtext('name')))
    if root.findtext('version') != version:
        raise Problem('%s: manifest.xml has version %r, the source %s' % (row['id'], root.findtext('version'),
                                                                        version))
    log('  module.lcm %d bytes, %d handlers' % (os.path.getsize(os.path.join(folder, 'module.lcm')),
                                                 len(root.findall('handler'))))


def cmd_stage(args):
    problems = check_table()
    if problems:
        raise Problem('the table does not match the tree:\n  ' + '\n  '.join(problems))
    bin_dir = os.path.abspath(args.bin)
    lc_compile = next((os.path.join(bin_dir, n) for n in ('lc-compile', 'lc-compile.exe')
                       if os.path.isfile(os.path.join(bin_dir, n))), None)
    lci_dir = os.path.join(bin_dir, 'modules', 'lci')
    if lc_compile is None or not os.path.isdir(lci_dir):
        raise Problem('%s has no lc-compile and modules/lci' % bin_dir)
    if args.release and not args.vc_runtime:
        raise Problem('--release needs --vc-runtime: a release package must load without the Visual C++ '
                      'Redistributable')
    out = os.path.abspath(args.out)
    if os.path.exists(out):
        shutil.rmtree(out)
    os.makedirs(out)
    warnings = []
    for ident, why in waiting().items():
        log('%s waits: %s' % (ident, why))
    rows = active()
    scratch = tempfile.mkdtemp(prefix='lce-lci-')
    try:
        for row in rows:
            version = member_version(row['member'])
            log('%s (%s, %s %s)' % (row['id'], row['kind'], row['member'], version))
            folder = os.path.join(out, row['file'])
            os.makedirs(folder)
            data = read(member_path(row['member'], row['main']))
            if row['kind'] == 'lcb':
                name = os.path.basename(row['main'])
                with open(os.path.join(folder, name), 'wb') as f:
                    f.write(data)
                compile_lcb(row, folder, name, lc_compile, lci_dir, scratch, version)
                for platform, lib in (libraries(row) if native(row) else []):
                    dest = os.path.join(folder, 'code', platform)
                    os.makedirs(dest, exist_ok=True)
                    shutil.copyfile(lib, os.path.join(dest, os.path.basename(lib)))
            else:
                with open(os.path.join(folder, row['stack'] + '.livecodescript'), 'wb') as f:
                    f.write(wrap_lcs(data, row['stack']))
                with open(os.path.join(folder, 'manifest.xml'), 'wb') as f:
                    f.write(lcs_manifest(row, version))
            add_licences(row, folder, args.openssl_licence)
            copies = []
            for platform in WINDOWS:
                code = os.path.join(folder, 'code', platform)
                if os.path.isdir(code):
                    copies += ['code/%s/%s' % (platform, n)
                               for n in add_runtime(code, platform, args.vc_runtime, args.release, warnings)]
            if copies:
                write_runtime_notice(folder, copies)
                log('  bundled the Visual C++ runtime: ' + ', '.join(copies))
    finally:
        shutil.rmtree(scratch, ignore_errors=True)
    for w in warnings:
        log('WARNING: ' + w)
        if os.environ.get('GITHUB_ACTIONS'):
            log('::warning title=lce packages::' + w)
    log('staged %d packages in %s' % (len(rows), out))


# --- pack and check -----------------------------------------------------------

def package_name(row, version):
    return '%s-%s.lce' % (row['file'], version)


def zip_folder(folder, target):
    entries = []
    for dirpath, dirnames, filenames in os.walk(folder):
        dirnames.sort()
        for name in sorted(filenames):
            full = os.path.join(dirpath, name)
            entries.append((os.path.relpath(full, folder).replace(os.sep, '/'), full))
    order = sorted(entries, key=lambda e: (e[0] != 'manifest.xml', e[0]))
    with zipfile.ZipFile(target, 'w', zipfile.ZIP_DEFLATED) as zf:
        for rel, full in order:
            info = zipfile.ZipInfo(rel, ZIP_TIME)
            info.compress_type = zipfile.ZIP_DEFLATED
            info.external_attr = 0o644 << 16
            zf.writestr(info, read(full))


def cmd_pack(args):
    stage = os.path.abspath(args.stage)
    out = os.path.abspath(args.out)
    os.makedirs(out, exist_ok=True)
    made, lines, sums = [], [], []
    for row in active():
        folder = os.path.join(stage, row['file'])
        if not os.path.isdir(folder):
            raise Problem('%s: not staged (%s)' % (row['id'], folder))
        if args.release and not os.path.isfile(os.path.join(folder, 'api.lcdoc')):
            raise Problem('%s: no api.lcdoc (run tools/lce-engine-check.lc docs first)' % row['id'])
        version = member_version(row['member'])
        name = package_name(row, version)
        target = os.path.join(out, name)
        zip_folder(folder, target)
        made.append(target)
        sums.append('%s  %s' % (sha256_file(target), name))
        main = row['stack'] if row['kind'] == 'lcs' else row['id']
        # the sixth column tells the engine check whether an LCB package
        # must map a library for its platform ("native") or carries none
        code = '' if row['kind'] == 'lcs' else ('native' if native(row) else 'pure')
        lines.append('\t'.join([row['kind'], name, main, row['probe'], row['expect'], code]))
        log('%s  %d bytes' % (name, os.path.getsize(target)))
    problems = check_packages(made)
    if problems:
        raise Problem('\n'.join(problems))
    with open(os.path.join(out, 'SHA256SUMS'), 'w', newline='\n') as f:
        f.write('\n'.join(sums) + '\n')
    with open(os.path.join(out, 'packages.tsv'), 'w', newline='\n') as f:
        f.write('\n'.join(lines) + '\n')
    log('packed %d packages into %s' % (len(made), out))


def rows_by_id():
    """{package id: row} of the table, for `check`, which reads packages
    by their manifests."""
    return {row['id']: row for row in PACKAGES}


def check_packages(paths):
    """The Extension Manager's own checks (extensionValidateLCEPackage,
    extensionFetchSourceFromFolder) plus this tool's layout rules."""
    problems = []
    for path in paths:
        where = os.path.basename(path)
        try:
            with zipfile.ZipFile(path) as zf:
                names = zf.namelist()
                if not names:
                    raise Problem('%s: empty' % where)
                if names[0].endswith('/') or any(n.endswith('/') for n in names):
                    raise Problem('%s: has a folder entry (files must be at the root or in folders under it, '
                                  'never a folder entry)' % where)
                if names[0] != 'manifest.xml':
                    raise Problem('%s: the first entry is %s, not manifest.xml' % (where, names[0]))
                if len(set(names)) != len(names):
                    raise Problem('%s: a name is in the zip twice' % where)
                for n in names:
                    if n.startswith('/') or '..' in n.split('/') or '\\' in n:
                        raise Problem('%s: unsafe path %r' % (where, n))
                root = ET.fromstring(zf.read('manifest.xml'))
                for tag in ('name', 'version', 'author', 'type', 'title'):
                    if not (root.findtext(tag) or '').strip():
                        raise Problem('%s: manifest.xml has no %s' % (where, tag))
                top = [n for n in names if '/' not in n]
                lcb = [n for n in top if n.endswith('.lcb')]
                lcs = [n for n in top if re.match(r'^.*\.livecode(script)?$', n)]
                if lcb or 'module.lcm' in top:
                    if not (lcb and 'module.lcm' in top):
                        raise Problem('%s: an LCB package needs its .lcb and module.lcm at the root' % where)
                    row = rows_by_id().get(root.findtext('name'))
                    if row is not None and not native(row):
                        if any(n.startswith('code/') for n in names):
                            raise Problem('%s: a pure LCB package (native=False) with code/' % where)
                    elif not any(n.startswith('code/') for n in names):
                        raise Problem('%s: an LCB package without code/' % where)
                    for n in names:
                        if n.startswith('code/'):
                            parts = n.split('/')
                            if len(parts) != 3 or parts[1] not in PLATFORMS + ANDROID:
                                raise Problem('%s: %s is not code/<platform-id>/<file>' % (where, n))
                    android = {n.split('/')[1] for n in names if n.startswith('code/')} & set(ANDROID)
                    if android and android != set(ANDROID):
                        raise Problem('%s: Android libraries for some ABIs only (%s): all four, or none'
                                      % (where, ', '.join(sorted(android))))
                elif lcs:
                    if len(lcs) != 1:
                        raise Problem('%s: %d script stacks at the root, expected one' % (where, len(lcs)))
                    stack = lcs[0].rsplit('.', 1)[0]
                    if stack != root.findtext('name'):
                        raise Problem('%s: the stack file %s and the manifest name %s differ'
                                      % (where, lcs[0], root.findtext('name')))
                    if lcs_header(zf.read(lcs[0])) is None:
                        raise Problem('%s: %s has no script "<name>" first line' % (where, lcs[0]))
                else:
                    raise Problem('%s: invalid package - no stack or module found' % where)
                if not any(n.startswith(LICENCE_DIR + '/') for n in names):
                    raise Problem('%s: no %s/' % (where, LICENCE_DIR))
        except (zipfile.BadZipFile, ET.ParseError, KeyError) as err:
            problems.append('%s: %s' % (where, err))
        except Problem as err:
            problems.append(str(err))
    return problems


# --- the docs step's log -------------------------------------------------------

# How Beyond's docs parser reports a fault (revdocsparser.livecodescript,
# logError and logWarning: `write pFilename & ":" && "error:" && pError &
# return to stdout`). <source> is the path of the .lcb it was given, or a
# script library's stack long id (`stack "<path>"`), so it names the package.
PARSER_MESSAGE = re.compile(r'^(?P<source>.+?): (?P<level>error|warning): (?P<message>.*)$')
# lce-engine-check.lc's own lines, which are its verdicts, not the parser's
ENGINE_LINES = ('PASS ', 'FAIL ', 'INFO ', 'SUMMARY ', '::')


def docs_log(text):
    """(problems, warnings) of the docs step's output: each error and
    warning Beyond's docs parser logged, and a run that never got as far as
    its SUMMARY line."""
    problems, warnings = [], []
    finished = False
    for line in text.splitlines():
        line = line.rstrip('\r')
        if line.startswith('SUMMARY '):
            finished = True
        if line.startswith(ENGINE_LINES):
            continue
        m = PARSER_MESSAGE.match(line)
        if m:
            said = "Beyond's docs parser, on %s: %s" % (m.group('source'), m.group('message'))
            (problems if m.group('level') == 'error' else warnings).append(said)
    if not finished:
        problems.append('the docs step did not finish (no SUMMARY line in its output)')
    return problems, warnings


# --- plan: what a release would bring to the site -------------------------------
#
# Since 2026-11-21 a push to main publishes its packages itself when they
# differ from the site's release (.github/workflows/lce-packages.yml, the
# publish job): the owner's rule is that every extension is on the site,
# and a release that waits for someone to remember is how box3dxt nearly
# went unlisted. Each difference is named as a visitor would see it:
#
#   NEW        a package the release does not have (a new member, a new
#              helper or script layer)
#   VERSION    a package whose version changed (the file name says it)
#   PLATFORMS  the same version for more or fewer platforms (Android, a
#              member's first Mac library, ...)
#   REBUILT    the same version and platforms, other bytes: a fix or new
#              handlers without a version bump (the members rarely bump
#              one), a refreshed library, a newer OXT-Beyond compiling it
#   GONE       a package the release has and main no longer builds
#
# and every one of them publishes, REBUILT included: otherwise a fix would
# reach OXT-Beyond and never the site. That is safe because a build is
# deterministic, the same inputs giving the same bytes (built twice from one
# tree on 2026-11-21, every package identical), so other bytes always mean
# main changed something a user installs. Lately that is a release or two a
# day.

PACKAGE_NAME = re.compile(r'^(.+)-([0-9]+(?:\.[0-9]+){1,3}(?:[-+][0-9A-Za-z.-]+)?)\.lce$')
PUBLISHING = ('NEW', 'VERSION', 'PLATFORMS', 'REBUILT', 'GONE')
SITE_URL = 'https://sethmorrowsoftware.github.io/xtalk-suite/'


def split_name(name):
    """('curlxt-tsnet', '0.1.0') of curlxt-tsnet-0.1.0.lce; (name, '') when
    the name carries no version."""
    m = PACKAGE_NAME.match(name)
    return (m.group(1), m.group(2)) if m else (name[:-len('.lce')] if name.endswith('.lce') else name, '')


def platform_words(ids):
    """The site's own short labels: Android ARM64, Linux 64, ..."""
    site = load_tool('build-extensions-site.py')
    return ', '.join(short for _, short in site.platforms_of(ids))


def read_local(folder):
    """{stem: package} of pack's output, each checked against its SHA256SUMS."""
    site = load_tool('build-extensions-site.py')
    sums_path = os.path.join(folder, 'SHA256SUMS')
    if not os.path.isfile(sums_path):
        raise Problem('%s has no SHA256SUMS' % folder)
    with open(sums_path, encoding='utf-8') as f:
        sums = site.parse_sums(f.read())
    names = sorted(n for n in os.listdir(folder) if n.endswith('.lce'))
    if not names:
        raise Problem('%s holds no .lce package' % folder)
    out = collections.OrderedDict()
    for name in names:
        data = read(os.path.join(folder, name))
        digest = hashlib.sha256(data).hexdigest()
        if sums.get(name) != digest:
            raise Problem('%s: SHA-256 %s does not match its SHA256SUMS (%s)' % (name, digest, sums.get(name)))
        pkg = site.read_package(name, data)
        pkg['sha256'] = digest
        out[split_name(name)[0]] = pkg
    return out


def plan(mine, release, fetch):
    """[(kind, package file, words)] that publishing `mine` (read_local's
    answer) would change on a site built from `release` (a GitHub release
    object, or None when no published release has packages). fetch(asset)
    returns an asset's bytes; only a package whose bytes differ at the same
    version is fetched, and every fetched one is checked against the
    release's SHA256SUMS."""
    site = load_tool('build-extensions-site.py')
    if release is None:
        return [('NEW', p['file'], '%s %s: no release has packages yet' % (p['title'], p['version']))
                for p in mine.values()]
    assets = {a['name']: a for a in release.get('assets', [])}
    if 'SHA256SUMS' not in assets:
        raise Problem('release %s has no SHA256SUMS' % release.get('tag_name'))
    sums = site.parse_sums(fetch(assets['SHA256SUMS']).decode('utf-8', 'replace'))
    theirs = collections.OrderedDict()
    for name in sorted(a['name'] for a in site.lce_assets(release)):
        if name not in sums:
            raise Problem('release %s: %s is not in its SHA256SUMS' % (release.get('tag_name'), name))
        theirs[split_name(name)[0]] = name
    out = []
    for stem, p in mine.items():
        old = theirs.get(stem)
        if old is None:
            out.append(('NEW', p['file'], '%s %s: a package the site does not have' % (p['title'], p['version'])))
            continue
        old_version = split_name(old)[1]
        if old_version != p['version']:
            out.append(('VERSION', p['file'], '%s %s (the site has %s)' % (p['title'], p['version'],
                                                                         old_version or old)))
            continue
        if sums[old] == p['sha256']:
            continue
        data = fetch(assets[old])
        if hashlib.sha256(data).hexdigest() != sums[old]:
            raise Problem('release %s: %s does not match its SHA256SUMS' % (release.get('tag_name'), old))
        had = set(site.read_package(old, data)['platforms'])
        now = set(p['platforms'])
        if had != now:
            words = []
            if now - had:
                words.append('now also for ' + platform_words(now - had))
            if had - now:
                words.append('no longer for ' + platform_words(had - now))
            out.append(('PLATFORMS', p['file'], '%s %s: %s' % (p['title'], p['version'], '; '.join(words))))
        else:
            out.append(('REBUILT', p['file'], '%s %s: the same version and platforms, other bytes'
                        % (p['title'], p['version'])))
    for stem, name in theirs.items():
        if stem not in mine:
            out.append(('GONE', name, 'the site offers it; main no longer builds it'))
    return out


def plan_notes(changes, baseline, commit='', run=''):
    """The release notes of a release published for `changes`."""
    built = ' built from %s' % commit if commit else ''
    if run:
        built += ' by run %s' % run
    lines = ['The xTalk Suite extensions, as .lce packages%s.' % built, '']
    shown = [c for c in changes if c[0] in PUBLISHING and c[0] != 'REBUILT']
    if shown:
        lines.append('New since %s:' % baseline if baseline else 'In this first release:')
        lines.append('')
        for kind, name, words in shown:
            if kind == 'GONE':
                lines.append('- `%s` is no longer offered' % name)
            else:
                lines.append('- `%s`: %s' % (name, words))
        lines.append('')
    rebuilt = [c for c in changes if c[0] == 'REBUILT']
    if rebuilt:
        lines += ['Changed at the same version (rebuilt from this commit): %s.'
                  % ', '.join('`%s`' % c[1] for c in rebuilt), '']
    lines += [
        'Install one in any IDE built on LiveCode Community 9 (LiveCode Community 9.6.3, OpenXTalk,',
        'HyperXTalk, OXT-Beyond): Tools > Extension Manager > + , then choose the .lce file.',
        'Install a library before its helpers or script layer (for example torrentxt before',
        'torrentxt-helpers). SHA256SUMS lists every file\'s SHA-256. The extensions site,',
        SITE_URL + ', says what each one is.',
    ]
    return '\n'.join(lines) + '\n'


def cmd_plan(args):
    site = load_tool('build-extensions-site.py')
    mine = read_local(os.path.abspath(args.dir))
    if args.release_json:
        with open(args.release_json, encoding='utf-8') as f:
            releases = json.load(f)

        def fetch(asset):
            path = os.path.join(args.lce_dir, asset['name'])
            if not os.path.isfile(path):
                raise Problem('%s: not in %s' % (asset['name'], args.lce_dir))
            return read(path)
    else:
        # a network failure is a refusal, never "nothing to publish"
        def get(url, **kw):
            try:
                return site.http_get(url, **kw)
            except (urllib.error.URLError, OSError) as err:
                raise Problem('%s: %s' % (url, err))

        releases = json.loads(get('%s/repos/%s/releases?per_page=30' % (site.API, args.repo)))

        def fetch(asset):
            return get(asset['browser_download_url'], accept='application/octet-stream')
    if isinstance(releases, dict):
        releases = [releases]
    usable = [r for r in releases if not r.get('draft') and site.lce_assets(r)]
    release = max(usable, key=lambda r: r.get('published_at') or '') if usable else None
    baseline = release.get('tag_name', '') if release else ''
    changes = plan(mine, release, fetch)
    publish = any(kind in PUBLISHING for kind, _, _ in changes)
    log('Compared with %s:' % (('release ' + baseline) if baseline else 'no published release (none has packages)'))
    for kind, name, words in changes:
        log('  %-9s %s  %s' % (kind, name, words))
    log('%d packages; %s' % (len(mine), 'publish: the site differs as above' if publish else
                             'nothing to publish: the site has these packages, byte for byte'))
    if args.notes:
        with open(args.notes, 'w', encoding='utf-8', newline='\n') as f:
            f.write(plan_notes(changes, baseline, os.environ.get('GITHUB_SHA', ''),
                               os.environ.get('GITHUB_RUN_ID', '')))
    if args.github_output:
        with open(args.github_output, 'a', encoding='utf-8', newline='\n') as f:
            f.write('release=%s\nbaseline=%s\n' % ('true' if publish else 'false', baseline))
    return changes, publish


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.split('\n')[0])
    sub = ap.add_subparsers(dest='cmd')
    sub.add_parser('table')
    sub.add_parser('list')
    s = sub.add_parser('stage')
    s.add_argument('--bin', required=True)
    s.add_argument('--out', required=True)
    s.add_argument('--vc-runtime')
    s.add_argument('--openssl-licence')
    s.add_argument('--release', action='store_true')
    p = sub.add_parser('pack')
    p.add_argument('stage')
    p.add_argument('--out', required=True)
    p.add_argument('--release', action='store_true')
    c = sub.add_parser('check')
    c.add_argument('packages', nargs='+')
    pl = sub.add_parser('plan')
    pl.add_argument('dir')
    pl.add_argument('--repo', default='SethMorrowSoftware/xtalk-suite')
    pl.add_argument('--release-json')
    pl.add_argument('--lce-dir')
    pl.add_argument('--notes')
    pl.add_argument('--github-output')
    dl = sub.add_parser('docs-log')
    dl.add_argument('log')
    args = ap.parse_args(argv)
    if args.cmd == 'plan' and bool(args.release_json) != bool(args.lce_dir):
        ap.error('--release-json and --lce-dir go together')
    try:
        if args.cmd == 'table':
            problems = check_table()
            for prob in problems:
                log('FAIL ' + prob)
            wait = waiting()
            for ident, why in wait.items():
                log('WAIT %s: %s; the first build after its libraries land packages it' % (ident, why))
            log('%s: %d packages, %d waiting, %d problems'
                % ('OK' if not problems else 'FAIL', len(PACKAGES) - len(wait), len(wait), len(problems)))
            return 1 if problems else 0
        if args.cmd == 'list':
            for row in active():
                log('%s\t%s\t%s' % (package_name(row, member_version(row['member'])), row['kind'], row['id']))
            return 0
        if args.cmd == 'stage':
            if args.openssl_licence and sha256_file(args.openssl_licence) != OPENSSL_LICENCE_SHA256:
                raise Problem('%s is not the pinned OpenSSL licence (SHA-256 %s)'
                              % (args.openssl_licence, OPENSSL_LICENCE_SHA256))
            cmd_stage(args)
            return 0
        if args.cmd == 'pack':
            cmd_pack(args)
            return 0
        if args.cmd == 'plan':
            cmd_plan(args)
            return 0
        if args.cmd == 'docs-log':
            with open(args.log, encoding='utf-8', errors='replace') as f:
                problems, warnings = docs_log(f.read())
            for w in warnings:
                log('WARN ' + w)
                log('::warning title=lce packages::' + w)
            for prob in problems:
                log('FAIL ' + prob)
                log('::error title=lce packages::' + prob)
            log('%s: %d errors and %d warnings in the docs step\'s log'
                % ('OK' if not problems else 'FAIL', len(problems), len(warnings)))
            return 1 if problems else 0
        if args.cmd == 'check':
            problems = check_packages(args.packages)
            for prob in problems:
                log('FAIL ' + prob)
            log('%s: %d packages checked' % ('OK' if not problems else 'FAIL', len(args.packages)))
            return 1 if problems else 0
        ap.print_help()
        return 2
    except Problem as err:
        log('ERROR: %s' % err)
        return 1


if __name__ == '__main__':
    sys.exit(main())
