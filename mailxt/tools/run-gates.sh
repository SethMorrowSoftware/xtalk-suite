#!/usr/bin/env bash
# run-gates.sh - mailxt's OWN gate list: what CI and a contributor run.
# Compiler-free: python3 is all it needs.
#
# ONE LIST. The suite's tools/build-all.sh delegates to this script, so a
# gate runs in the suite and standalone alike, or nowhere. Every gate file
# under tools/ or tests/ is named here (the suite's
# tools/check-member-standalone.py refuses one that is not); the engine run,
# tools/run-engine-tests.py with its servers tools/mailservers.py, needs an
# engine and runs in the native-mailxt lane, named below so the walk knows
# where it runs.
#
# Fail-loud, in order: set -e stops at the first gate that fails.
set -euo pipefail
cd "$(dirname "$0")/.."

# The LiveCodeScript static gate: the family's byte-identical copy.
echo "== mailxt: static gate =="
python3 tools/check-livecodescript.py

# The API reference is generated from the library's doc blocks, and every
# public handler has a block of its own.
echo "== mailxt: tools/build-api-docs.py --check =="
python3 tools/build-api-docs.py --check

# The runner at least imports and parses: the runner is
# exercised fully only on an engine (.github/workflows/native-mailxt.yml in
# the suite: tools/run-engine-tests.py over tools/mailservers.py and
# tests/engine-tests.livecodescript).
echo "== mailxt: test tooling compiles =="
python3 -m py_compile tools/run-engine-tests.py tools/mailservers.py tools/build-api-docs.py tools/test-mailservers.py

# The servers the engine run trusts, checked with Python's own smtplib and
# imaplib: what they accept, and what they must refuse.
echo "== mailxt: tools/test-mailservers.py =="
python3 tools/test-mailservers.py
