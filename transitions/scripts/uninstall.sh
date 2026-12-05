#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
# SPEC 9: remove exactly the files install.sh would install; never delete directories.
set -u

TAGS="filmburn glitchsplit liquidwarp pagepeel mosaic blurwipe halftone shatter inkbleed crtpower"

FREI0R_DIR="$HOME/.frei0r-1/lib"
KDENLIVE_DIR="$HOME/.local/share/kdenlive/transitions"

REMOVED=0

echo "== removing frei0r plugins from $FREI0R_DIR =="
for TAG in $TAGS; do
    F="$FREI0R_DIR/${TAG}.so"
    if [ -f "$F" ]; then
        rm -f "$F" && echo "  removed $F" && REMOVED=$((REMOVED + 1))
    fi
done

echo "== removing Kdenlive transition XML from $KDENLIVE_DIR =="
for TAG in $TAGS; do
    F="$KDENLIVE_DIR/frei0r_${TAG}.xml"
    if [ -f "$F" ]; then
        rm -f "$F" && echo "  removed $F" && REMOVED=$((REMOVED + 1))
    fi
done

echo ""
echo "Uninstall complete ($REMOVED file(s) removed; directories left in place)."
exit 0
