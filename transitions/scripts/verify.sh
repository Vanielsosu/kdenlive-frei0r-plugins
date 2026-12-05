#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
# SPEC 8.6: full verification (build + melt registration + renders + XML checks).
set -u
cd "$(dirname "$0")/.."

TAGS="filmburn glitchsplit liquidwarp pagepeel mosaic blurwipe halftone shatter inkbleed crtpower"

FAILURES=0

echo "== build =="
make -s || { echo "FAIL: build failed"; exit 1; }

echo "== melt registration check =="
export FREI0R_PATH="$PWD/build"
MISSING=""
for TAG in $TAGS; do
    if melt -query transitions 2>/dev/null | grep -q "frei0r.${TAG}"; then
        echo "  OK: frei0r.${TAG} registered"
    else
        echo "  MISSING: frei0r.${TAG} not registered"
        MISSING="$MISSING $TAG"
        FAILURES=$((FAILURES + 1))
    fi
done

echo "== render tests =="
if ! bash tests/run_all.sh; then
    echo "FAIL: tests/run_all.sh failed"
    FAILURES=$((FAILURES + 1))
fi

echo "== file counts =="
XML_COUNT=$(ls xml/*.xml 2>/dev/null | wc -l)
SO_COUNT=$(ls build/*.so 2>/dev/null | wc -l)
echo "  xml/*.xml: $XML_COUNT (expected 10)"
echo "  build/*.so: $SO_COUNT (expected 10)"
[ "$XML_COUNT" -eq 10 ] || { echo "FAIL: expected 10 xml files, got $XML_COUNT"; FAILURES=$((FAILURES + 1)); }
[ "$SO_COUNT" -eq 10 ] || { echo "FAIL: expected 10 .so files, got $SO_COUNT"; FAILURES=$((FAILURES + 1)); }

if [ "$FAILURES" -ne 0 ]; then
    echo ""
    echo "VERIFY FAILED ($FAILURES failure(s))"
    [ -n "$MISSING" ] && echo "Missing registrations:$MISSING"
    exit 1
fi

echo ""
echo "VERIFY OK"
exit 0
