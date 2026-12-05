#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
# Top-level test runner: assets, build, both render harnesses + frame checks, XML tests.
set -u -o pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
cd "${ROOT}"

echo "== make_assets =="
bash tests/make_assets.sh || { echo "FAIL: make_assets failed"; exit 1; }

echo "== build =="
make || { echo "FAIL: build failed"; exit 1; }

echo "== firecircle render test =="
bash tests/render_test.sh || { echo "FAIL: firecircle render test failed"; exit 1; }

echo "== firecircle frame checks =="
python3 tests/check_frames.py || { echo "FAIL: firecircle frame checks failed"; exit 1; }

echo "== lagsim render test =="
bash tests/render_test_lag.sh || { echo "FAIL: lagsim render test failed"; exit 1; }

echo "== lagsim frame checks =="
python3 tests/check_lag_frames.py || { echo "FAIL: lagsim frame checks failed"; exit 1; }

echo "== xml tests =="
python3 tests/test_xml.py || { echo "FAIL: xml tests failed"; exit 1; }

echo ""
echo "Fire Circle transition: PASS"
echo "Lag Simulation effect: PASS"
echo "ALL TESTS PASSED (2/2 artifacts)"
exit 0
