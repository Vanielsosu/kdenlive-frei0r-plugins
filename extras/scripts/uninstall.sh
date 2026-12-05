#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
# Remove exactly the files install.sh would install; never delete directories.
set -u

SOURCE_DIR="$HOME/.frei0r-1/lib"
TRANS_DIR="$HOME/.local/share/kdenlive/transitions"
EFFECT_DIR="$HOME/.local/share/kdenlive/effects"

REMOVED=0

echo "== removing frei0r plugins from $SOURCE_DIR =="
for TAG in firecircle lagsim; do
    F="$SOURCE_DIR/${TAG}.so"
    if [ -f "$F" ]; then
        rm -f "$F" && echo "  removed $F" && REMOVED=$((REMOVED + 1))
    fi
done

echo "== removing Kdenlive transition XML from $TRANS_DIR =="
F="$TRANS_DIR/frei0r_firecircle.xml"
if [ -f "$F" ]; then
    rm -f "$F" && echo "  removed $F" && REMOVED=$((REMOVED + 1))
fi

echo "== removing Kdenlive effect XML from $EFFECT_DIR =="
F="$EFFECT_DIR/frei0r_lagsim.xml"
if [ -f "$F" ]; then
    rm -f "$F" && echo "  removed $F" && REMOVED=$((REMOVED + 1))
fi

echo ""
echo "Uninstall complete ($REMOVED file(s) removed; directories left in place)."
exit 0
