#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
# SPEC 8.5: run the full test suite (assets, build, render tests, XML tests).
set -u
cd "$(dirname "$0")/.."

echo "== make_assets =="
bash tests/make_assets.sh || { echo "FAIL: make_assets failed"; exit 1; }

echo "== build =="
make -s || { echo "FAIL: build failed"; exit 1; }

TAGS=$(python3 -c "import json; print(' '.join(sorted(json.load(open('tests/params.json')))))")
COUNT=0
for TAG in $TAGS; do
    echo "== render_test ${TAG} =="
    if ! bash tests/render_test.sh "${TAG}"; then
        echo "FAIL: render test failed for ${TAG}"
        exit 1
    fi
    COUNT=$((COUNT + 1))
done

echo "== test_xml =="
if ! python3 tests/test_xml.py; then
    echo "FAIL: XML tests failed"
    exit 1
fi

echo "ALL TESTS PASSED (${COUNT}/10 transitions)"
exit 0
