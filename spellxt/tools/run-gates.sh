#!/usr/bin/env bash
# run-gates.sh - spellxt's OWN gate list: what CI and a contributor run.
# Compiler-free and network-free: python3, git and sha256sum are all it
# needs. The four tests that need a compiler or an engine are not this
# list's: tests/smoke_test.c and tests/fuzz_test.c are the CMake build's
# (ctest), and tests/engine-selftest.lc and tests/engine-demo.lc are run by
# the native lane on real engines over the library that build made (the
# server's, and an app's through tools/run-app-engine-tests.py). Any gate
# file added under tools/ or tests/ MUST be named here: the suite's
# tools/check-member-standalone.py refuses a gate file this script never
# names.
#
# Fail-loud, in order: set -e stops at the first gate that fails, so the last
# banner printed is the one that broke. A fixture test runs before its gate.
#
# Runs from anywhere: every gate runs from the member root.

set -euo pipefail
cd "$(dirname "$0")/.."

# The LiveCodeScript/LCB static gate. Every member carries a byte-identical
# copy (the suite's check-checker-drift.py holds them equal).
echo "== spellxt: static gate =="
python3 tools/check-livecodescript.py

# The shim, its tests and its binding name the same functions: every export
# CALLED by the smoke test (a declaration is not a call) and bound once by
# the .lcb, no bind to a name the shim lacks, one ABI number in three places,
# and every public handler in the engine self-test's sweep. A mismatch here
# is not a compile error anywhere: it is a bind that fails on an engine.
echo "== spellxt: tools/test-shim-coverage.py =="
python3 tools/test-shim-coverage.py
echo "== spellxt: tools/check-shim-coverage.py =="
python3 tools/check-shim-coverage.py

# This member's own gates, each broken on purpose first: the pins, the three
# generated tables and the verified dictionary download. The fixture test
# RUNS each generator's --check over a broken copy of the tree, so it comes
# before all of them.
echo "== spellxt: tools/test-member-gates.py =="
python3 tools/test-member-gates.py

# The pinned Hunspell, the dictionary catalog's commit, the Unicode version
# and the ABI number, said the same way in every file that names them. Its
# second half (--source, over the fetched checkout) is the native lane's.
echo "== spellxt: tools/check-pins.py =="
python3 tools/check-pins.py

# The generated tables are what their tools write. The Unicode table is
# compared byte for byte only under a Python that carries its Unicode
# version; under another this prints a NOTE and holds its shape and anchors
# (the native lane runs it with --exact under the Python that can compare).
echo "== spellxt: tools/build-unicode-tables.py --check =="
python3 tools/build-unicode-tables.py --check
echo "== spellxt: tools/build-encoding-tables.py --check =="
python3 tools/build-encoding-tables.py --check
# The catalog: the table is well formed, every license is one somebody has
# looked at, and docs/dictionaries.md is what the table gives.
echo "== spellxt: tools/build-dictionary-catalog.py --check =="
python3 tools/build-dictionary-catalog.py --check

# docs/api-reference.md is generated from the doc blocks; stale is a failure.
echo "== spellxt: tools/build-api-reference.py --check =="
python3 tools/build-api-reference.py --check

# Committed-binary integrity manifest: a committed blob that is unlisted or
# does not match its recorded SHA256 fails the gate. It lists the web
# archive since 2026-12-26; the desktop and Android libraries join it when
# the suite's release-binaries dispatch commits them.
echo "== spellxt: src/code/MANIFEST.sha256 =="
( cd src/code && if [ -s MANIFEST.sha256 ]; then sha256sum -c --quiet MANIFEST.sha256; else echo "no committed binaries yet"; fi )
