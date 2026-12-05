#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
# Install the frei0r plugins and Kdenlive wrappers into user directories.
set -e -u -o pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"

FREI0R_DIR="$HOME/.frei0r-1/lib"
GEN_DIR="$HOME/.local/share/kdenlive/generators"
EFFECT_DIR="$HOME/.local/share/kdenlive/effects"

# Build if any artifact is missing.
if [ ! -f "$ROOT/build/emptysrc.so" ] || [ ! -f "$ROOT/build/typetext.so" ]; then
  echo "Building plugins..."
  make -s -C "$ROOT"
fi

# Fail early with a clear message if a source file is missing.
missing=0
for f in \
  "$ROOT/build/emptysrc.so" \
  "$ROOT/build/typetext.so" \
  "$ROOT/xml/emptysrc.xml" \
  "$ROOT/xml/typetext.xml"; do
  if [ ! -f "$f" ]; then
    echo "ERROR: missing file: $f" >&2
    missing=1
  fi
done
if [ "$missing" -ne 0 ]; then
  echo "ERROR: cannot install; run 'make' first or restore the missing files." >&2
  exit 1
fi

mkdir -p "$FREI0R_DIR" "$GEN_DIR" "$EFFECT_DIR"

cp -f "$ROOT/build/emptysrc.so" "$FREI0R_DIR/"
cp -f "$ROOT/build/typetext.so" "$FREI0R_DIR/"
cp -f "$ROOT/xml/emptysrc.xml" "$GEN_DIR/"
cp -f "$ROOT/xml/typetext.xml" "$EFFECT_DIR/"

echo "Installed 2 frei0r plugins, 1 generator, 1 effect"
echo "Restart Kdenlive: Empty Source appears in Project -> Generators,"
echo "Typing Text appears in the Effects panel."
