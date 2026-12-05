#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
# Full verification: build + melt registration + test suite + install/uninstall simulation.
set -u
cd "$(dirname "$0")/.."

FAILURES=0

echo "== build =="
make || { echo "FAIL: build failed"; exit 1; }

echo "== melt registration check =="
TRANS_COUNT=$(FREI0R_PATH="$PWD/build" melt -query transitions 2>/dev/null | grep -c "frei0r.firecircle")
if [ "$TRANS_COUNT" -eq 1 ]; then
    echo "  OK: frei0r.firecircle registered (transitions)"
else
    echo "FAIL: expected 1 frei0r.firecircle transition registration, got $TRANS_COUNT"
    FAILURES=$((FAILURES + 1))
fi
FILTER_COUNT=$(FREI0R_PATH="$PWD/build" melt -query filters 2>/dev/null | grep -c "frei0r.lagsim")
if [ "$FILTER_COUNT" -eq 1 ]; then
    echo "  OK: frei0r.lagsim registered (filters)"
else
    echo "FAIL: expected 1 frei0r.lagsim filter registration, got $FILTER_COUNT"
    FAILURES=$((FAILURES + 1))
fi

echo "== test suite =="
if ! bash tests/run_all.sh; then
    echo "FAIL: tests/run_all.sh failed"
    FAILURES=$((FAILURES + 1))
fi

echo "== install/uninstall simulation (temp HOME) =="
HOME_TMP="$PWD/tests/out/_verifyhome"
rm -rf "$HOME_TMP"
mkdir -p "$HOME_TMP"

if HOME="$HOME_TMP" bash scripts/install.sh >/dev/null; then
    SO_COUNT=$(find "$HOME_TMP/.frei0r-1/lib" -maxdepth 1 -name '*.so' 2>&1 | wc -l)
    XML_COUNT=$(find "$HOME_TMP/.local/share/kdenlive/transitions" "$HOME_TMP/.local/share/kdenlive/effects" -maxdepth 1 -name '*.xml' 2>&1 | wc -l)
    echo "  installed: $SO_COUNT .so + $XML_COUNT XML (expected 2 + 2)"
    if [ "$SO_COUNT" -eq 2 ] && [ "$XML_COUNT" -eq 2 ]; then
        echo "  OK: install simulation"
    else
        echo "FAIL: install simulation counts wrong"
        FAILURES=$((FAILURES + 1))
    fi
else
    echo "FAIL: install simulation (scripts/install.sh) failed"
    FAILURES=$((FAILURES + 1))
fi

if HOME="$HOME_TMP" bash scripts/uninstall.sh >/dev/null; then
    LEFT=$(find "$HOME_TMP" -name 'firecircle*' -o -name 'lagsim*' 2>&1 | wc -l)
    echo "  remaining files after uninstall: $LEFT (expected 0)"
    if [ "$LEFT" -eq 0 ]; then
        echo "  OK: uninstall simulation"
    else
        echo "FAIL: uninstall left $LEFT file(s)"
        FAILURES=$((FAILURES + 1))
    fi
else
    echo "FAIL: uninstall simulation (scripts/uninstall.sh) failed"
    FAILURES=$((FAILURES + 1))
fi
rm -rf "$HOME_TMP"

if [ "$FAILURES" -ne 0 ]; then
    echo ""
    echo "VERIFY FAILED ($FAILURES failure(s))"
    exit 1
fi

echo ""
echo "VERIFY OK"
exit 0
