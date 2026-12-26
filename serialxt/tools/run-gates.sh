#!/usr/bin/env bash
# run-gates.sh - serialxt's OWN gate list: what CI and a contributor run.
# Compiler-free: python3 and sha256sum are all it needs. The tests that need
# a compiler or an engine are not this list's: the C tests (tests/smoke_test.c,
# fuzz_test.c, backend_test.c, settings_test.c, device_test.c, sysfs_test.c,
# winlist_test.c and maclist_test.c) are the CMake build's (ctest);
# tests/vm/run.py runs the smoke test and more in a virtual machine with
# emulated devices; and the native lane (the suite's
# .github/workflows/native-serialxt.yml, job `engine`) runs the rest on a real
# engine over the library that build made:
# tests/engine-selftest.lc (the binding), tests/demo-drive.livecodescript
# and tests/demo-drive-mutants.py (the demo, and that its drive can fail),
# tests/guide-example.livecodescript (the guide's worked example), and
# tests/board-sketch (the Arduino sketch on an emulated Uno, and that its
# test can fail). Its other jobs run the first, the demo and the guide's
# example on OXT-Beyond's engines for Windows, macOS and ARM Linux
# (tests/run-on-engines.py). Any gate file added under tools/ or tests/ MUST be named
# here: the suite's tools/check-member-standalone.py refuses a gate file this
# script never names.
#
# Fail-loud, in order: set -e stops at the first gate that fails, so the last
# banner printed is the one that broke. A fixture test runs before its gate.
#
# Runs from anywhere: every gate runs from the member root.

set -euo pipefail
cd "$(dirname "$0")/.."

# The LiveCodeScript/LCB static gate. Every member carries a byte-identical
# copy (the suite's check-checker-drift.py holds them equal).
echo "== serialxt: static gate =="
python3 tools/check-livecodescript.py

# The shim, its tests and its binding name the same functions: every export
# CALLED by the smoke test (a declaration is not a call) and bound once by
# the .lcb, no bind to a name the shim lacks, one ABI number in three places,
# and every public handler in the engine self-test's sweep. A mismatch here
# is not a compile error anywhere: it is a bind that fails on an engine.
echo "== serialxt: tools/test-shim-coverage.py =="
python3 tools/test-shim-coverage.py
echo "== serialxt: tools/check-shim-coverage.py =="
python3 tools/check-shim-coverage.py

# docs/api-reference.md is generated from the doc blocks; stale is a failure.
# The fixture first: --check compares the page with the generator's own
# output, so only the fixture can see a paragraph or a link it drops.
echo "== serialxt: tools/test-build-api-reference.py =="
python3 tools/test-build-api-reference.py
echo "== serialxt: tools/build-api-reference.py --check =="
python3 tools/build-api-reference.py --check

# tests/run-on-engines.py starts the engines on machines nobody watches: an
# engine that says nothing, stops half way, crashes at its end or never ends
# must be a failure there. Small programs in the engines' place show it.
echo "== serialxt: tools/test-run-on-engines.py =="
python3 tools/test-run-on-engines.py

# Committed-binary integrity manifest: a committed blob that is unlisted or
# does not match its recorded SHA256 fails the gate. Empty until the suite's
# release-binaries dispatch commits the first libraries.
echo "== serialxt: src/code/MANIFEST.sha256 =="
( cd src/code && if [ -s MANIFEST.sha256 ]; then sha256sum -c --quiet MANIFEST.sha256; else echo "no committed binaries yet"; fi )
