#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
# SPEC 9: user-local install of the frei0r transition pack (no root).
set -u
cd "$(dirname "$0")/.."

TAGS="filmburn glitchsplit liquidwarp pagepeel mosaic blurwipe halftone shatter inkbleed crtpower"

FREI0R_DIR="$HOME/.frei0r-1/lib"
KDENLIVE_DIR="$HOME/.local/share/kdenlive/transitions"

# Build if build/ is missing or any expected .so is absent.
NEED_BUILD=0
[ -d build ] || NEED_BUILD=1
for TAG in $TAGS; do
    [ -f "build/${TAG}.so" ] || NEED_BUILD=1
done
if [ "$NEED_BUILD" -eq 1 ]; then
    echo "== building plugins =="
    make -s || { echo "FAIL: build failed"; exit 1; }
fi

mkdir -p "$FREI0R_DIR" "$KDENLIVE_DIR"

echo "== installing frei0r plugins -> $FREI0R_DIR =="
for TAG in $TAGS; do
    if [ ! -f "build/${TAG}.so" ]; then
        echo "FAIL: build/${TAG}.so missing after build"
        exit 1
    fi
    cp -f "build/${TAG}.so" "$FREI0R_DIR/"
    echo "  installed $FREI0R_DIR/${TAG}.so"
done

echo "== installing Kdenlive transition XML -> $KDENLIVE_DIR =="
for TAG in $TAGS; do
    if [ ! -f "xml/frei0r_${TAG}.xml" ]; then
        echo "FAIL: xml/frei0r_${TAG}.xml missing"
        exit 1
    fi
    cp -f "xml/frei0r_${TAG}.xml" "$KDENLIVE_DIR/"
    echo "  installed $KDENLIVE_DIR/frei0r_${TAG}.xml"
done

echo ""
echo "Install complete (10 plugins + 10 transition wrappers)."
echo ""
echo "Next steps:"
echo "  1. Restart Kdenlive (it scans frei0r plugins at startup)."
echo "  2. Open the Transitions panel: Video Transitions."
echo "  3. Search for a transition by name (e.g. filmburn, glitchsplit, liquidwarp,"
echo "     pagepeel, mosaic, blurwipe, halftone, shatter, inkbleed, crtpower)."
echo "  4. Drag the transition between two clips on the timeline."
