#!/usr/bin/env bash
# run-gates.sh - docxt's OWN gate list: what CI and a contributor run.
# Compiler-free and engine-free: python3 is all it needs. The engine half
# (tests/engine-selftest.livecodescript on OXT-Beyond's engine, and the
# checks over the documents it writes) is tools/run-engine-selftest.py, run
# by the suite's native-docxt.yml lane on Linux, Windows and macOS.
#
# ONE LIST. The suite's tools/build-all.sh delegates to this script, so a
# gate runs in the suite and standalone alike - or nowhere. Any gate file
# added under tools/ or tests/ MUST be named here (the suite's
# tools/check-member-standalone.py refuses one that is not), or carry its
# reason in that tool's EXEMPT: tools/test-verify-output.py does, because it
# needs the engine's documents.
#
# Fail-loud, in order: set -e stops at the first gate that fails, so the last
# banner printed is the one that broke. Runs from anywhere: every gate runs
# from the member root.

set -euo pipefail
cd "$(dirname "$0")/.."

# The LiveCodeScript static gate. Every member carries a byte-identical copy
# (the suite's check-checker-drift.py holds them equal and its
# test-checker.py proves every rule fires in this copy).
echo "== docxt: static gate =="
python3 tools/check-livecodescript.py

# The test templates are generated, never edited in Word: a template saved
# by hand would carry whatever that copy of Word wrote, and no one could say
# which of its parts the tests depend on.
echo "== docxt: tools/build-test-docx.py --check =="
python3 tools/build-test-docx.py --check

# The API reference is generated from the library's doc blocks.
echo "== docxt: tools/build-api-reference.py --check =="
python3 tools/build-api-reference.py --check
