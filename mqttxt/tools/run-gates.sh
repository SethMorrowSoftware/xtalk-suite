#!/usr/bin/env bash
# run-gates.sh - mqttxt's OWN gate list: what CI and a contributor run.
# Compiler-free: python3 and an openssl command are all it needs (the
# broker's own test makes throwaway certificates with it; MQTTXT_OPENSSL
# names the command where the one on PATH will not do).
#
# ONE LIST. The suite's tools/build-all.sh delegates to this script, so a
# gate runs in the suite and standalone alike, or nowhere. Every gate file
# under tools/ or tests/ is named here (the suite's
# tools/check-member-standalone.py refuses one that is not). The engine run,
# tools/run-engine-tests.py with its broker tools/mqttbroker.py, needs an
# engine, and its page run (--web, driven by tests/web-browser-test.mjs)
# needs the web Stack Player and a browser: both run in the native-mqttxt
# lane, named below so the walk knows where they run.
#
# Fail-loud, in order: set -e stops at the first gate that fails.
set -euo pipefail
cd "$(dirname "$0")/.."

# The LiveCodeScript static gate: the family's byte-identical copy.
echo "== mqttxt: static gate =="
python3 tools/check-livecodescript.py

# The API reference is generated from the library's doc blocks; every
# public handler has a block of its own, and no block holds a line that a
# docs parser or a line-based tool would misread. The fixture proves each
# of those rules fires, on a copy, before the gate is believed.
echo "== mqttxt: tools/test-build-api-docs.py =="
python3 tools/test-build-api-docs.py
echo "== mqttxt: tools/build-api-docs.py --check =="
python3 tools/build-api-docs.py --check

# The runner at least imports and parses: it is exercised fully only on an
# engine (.github/workflows/native-mqttxt.yml in the suite:
# tools/run-engine-tests.py over tools/mqttbroker.py and
# tests/engine-tests.livecodescript, on the desktop engines and, with
# --web and tests/web-browser-test.mjs, in the web Stack Player).
echo "== mqttxt: test tooling compiles =="
python3 -m py_compile tools/run-engine-tests.py tools/mqttbroker.py tools/build-api-docs.py \
    tools/test-build-api-docs.py tools/test-mqttbroker.py

# The broker the engine run trusts, checked by a client that shares no code
# with mqttxt: what it accepts, what it must refuse, and that it records
# what it saw.
echo "== mqttxt: tools/test-mqttbroker.py =="
python3 tools/test-mqttbroker.py
