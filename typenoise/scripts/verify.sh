#!/usr/bin/env bash
# Verify build, producer registration, tests, and simulated install/uninstall.
set -e

cd "$(dirname "$0")/.."

echo "[verify] building..."
make -s

# Build workspace test farm (same symlink steps as install.sh).
FARM="$PWD/tests/out/farm"
mkdir -p "$FARM"
for f in /usr/lib/mlt-7/*.so; do
    ln -sfn "$f" "$FARM/$(basename "$f")"
done
ln -sfn "$PWD/build/libmlttypenoise.so" "$FARM/libmlttypenoise.so"

echo "[verify] checking producer registration..."
COUNT=$(MLT_REPOSITORY="$FARM" melt -query producers 2>/dev/null | grep -c '^  - typenoise$' || true)
if [ "$COUNT" != "1" ]; then
    echo "FAIL: expected exactly 1 'typenoise' producer, got '$COUNT'" >&2
    exit 1
fi
echo "[verify] producer registered OK"

echo "[verify] running test suite..."
bash tests/run_all.sh

# Simulated install/uninstall in an isolated HOME.
TESTHOME="$PWD/tests/out/_verifyhome"
rm -rf "$TESTHOME"
mkdir -p "$TESTHOME"
mkdir -p tests/out
HOME="$TESTHOME" bash scripts/install.sh > tests/out/install.log 2>&1 || {
    echo "FAIL: simulated install failed; log tail:" >&2
    tail -n 30 tests/out/install.log >&2
    exit 1
}
echo "[verify] simulated install log (tail):"
tail -n 5 tests/out/install.log

FILES=(
    "$TESTHOME/.local/share/kdenlive/generators/typenoise.xml"
    "$TESTHOME/.local/bin/kdenlive-typenoise"
    "$TESTHOME/.local/share/applications/org.kde.kdenlive-typenoise.desktop"
    "$TESTHOME/.local/lib/mlt-7/libmlttypenoise.so"
    "$TESTHOME/.local/bin/kdenlive-record-samples"
    "$TESTHOME/.local/share/applications/org.kde.kdenlive-record-samples.desktop"
)
PRESENT=0
for f in "${FILES[@]}"; do
    [ -e "$f" ] && PRESENT=$((PRESENT + 1))
done
if [ "$PRESENT" != "6" ]; then
    echo "FAIL: expected 6 installed files, found $PRESENT" >&2
    exit 1
fi
echo "[verify] simulated install: all 6 files present"

HOME="$TESTHOME" bash scripts/uninstall.sh > tests/out/uninstall.log 2>&1 || {
    echo "FAIL: simulated uninstall failed; log tail:" >&2
    tail -n 30 tests/out/uninstall.log >&2
    exit 1
}
REMAINING=0
for f in "${FILES[@]}"; do
    [ -e "$f" ] && REMAINING=$((REMAINING + 1))
done
if [ "$REMAINING" != "0" ]; then
    echo "FAIL: expected all 6 files removed, $REMAINING remain" >&2
    exit 1
fi
echo "[verify] simulated uninstall: all 6 files removed"

rm -rf "$TESTHOME"

# GUI E2E only when the headless X tooling is available.
if command -v Xvfb >/dev/null 2>&1 && command -v xdotool >/dev/null 2>&1; then
    echo "[verify] running recorder GUI test (Xvfb)..."
    bash tests/recorder/run_gui_test.sh
else
    echo "[verify] skipping GUI test (Xvfb/xdotool not available)"
fi

echo "VERIFY OK"
