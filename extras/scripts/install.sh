#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
# User-local install of the Kdenlive frei0r extras pack (no root).
# Installs 2 plugins (firecircle transition, lagsim filter) + 2 Kdenlive XML wrappers.
set -u
cd "$(dirname "$0")/.."

SOURCE_DIR="$HOME/.frei0r-1/lib"
TRANS_DIR="$HOME/.local/share/kdenlive/transitions"
EFFECT_DIR="$HOME/.local/share/kdenlive/effects"

# Build if build/ is missing or any expected .so is absent.
NEED_BUILD=0
[ -d build ] || NEED_BUILD=1
for TAG in firecircle lagsim; do
    [ -f "build/${TAG}.so" ] || NEED_BUILD=1
done
if [ "$NEED_BUILD" -eq 1 ]; then
    echo "== building plugins =="
    make -s || { echo "FAIL: build failed"; exit 1; }
fi

mkdir -p "$SOURCE_DIR" "$TRANS_DIR" "$EFFECT_DIR"

INSTALLED=0

echo "== installing frei0r plugins -> $SOURCE_DIR =="
for TAG in firecircle lagsim; do
    if [ ! -f "build/${TAG}.so" ]; then
        echo "FAIL: build/${TAG}.so missing after build"
        exit 1
    fi
    cp -f "build/${TAG}.so" "$SOURCE_DIR/" && { echo "  installed $SOURCE_DIR/${TAG}.so"; INSTALLED=$((INSTALLED + 1)); }
done

echo "== installing Kdenlive transition XML -> $TRANS_DIR =="
if [ ! -f xml/frei0r_firecircle.xml ]; then
    echo "FAIL: xml/frei0r_firecircle.xml missing"
    exit 1
fi
cp -f xml/frei0r_firecircle.xml "$TRANS_DIR/" && { echo "  installed $TRANS_DIR/frei0r_firecircle.xml"; INSTALLED=$((INSTALLED + 1)); }

echo "== installing Kdenlive effect XML -> $EFFECT_DIR =="
if [ ! -f xml/frei0r_lagsim.xml ]; then
    echo "FAIL: xml/frei0r_lagsim.xml missing"
    exit 1
fi
cp -f xml/frei0r_lagsim.xml "$EFFECT_DIR/" && { echo "  installed $EFFECT_DIR/frei0r_lagsim.xml"; INSTALLED=$((INSTALLED + 1)); }

echo ""
echo "Install complete ($INSTALLED files: 2 plugins + 2 XML wrappers)."
echo ""
echo "Next steps:"
echo "  1. Restart Kdenlive (it scans frei0r plugins at startup)."
echo "  2. The transition appears in Compositions as \"Fire Circle\" (Meme Fire Circle)."
echo "  3. The effect appears in Effects as \"Lag Simulation\"."
