#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
# Remove exactly the files installed by scripts/install.sh (keeps directories).
set -u -o pipefail

FREI0R_DIR="$HOME/.frei0r-1/lib"
GEN_DIR="$HOME/.local/share/kdenlive/generators"
EFFECT_DIR="$HOME/.local/share/kdenlive/effects"

removed=0
for f in \
  "$FREI0R_DIR/emptysrc.so" \
  "$FREI0R_DIR/typetext.so" \
  "$GEN_DIR/emptysrc.xml" \
  "$EFFECT_DIR/typetext.xml"; do
  if [ -f "$f" ]; then
    rm -f "$f" && removed=$((removed + 1))
  fi
done

echo "Removed $removed installed file(s)."
exit 0
