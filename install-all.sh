#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
# Build and install all frei0r plugin packs into the user's home directory (no root).
set -u
ROOT="$(cd "$(dirname "$0")" && pwd)"
PACKS="transitions extras texttools"
fail=0
for pack in $PACKS; do
  echo "== $pack: build + install =="
  if ! bash "$ROOT/$pack/scripts/install.sh"; then
    echo "!! install failed for pack: $pack" >&2
    fail=1
  fi
  echo
done
if [ "$fail" -ne 0 ]; then
  echo "install-all: some packs failed (see above)." >&2
  exit 1
fi
echo "== typenoise: build + install (native MLT producer) =="
if ! bash "$ROOT/typenoise/scripts/install.sh"; then
  echo "!! install failed for typenoise" >&2
  fail=1
fi
echo
if [ "$fail" -ne 0 ]; then
  echo "install-all: some packs failed (see above)." >&2
  exit 1
fi
echo "install-all: done."
echo "Installed into:"
echo "  plugins : $HOME/.frei0r-1/lib"
echo "  wrappers: $HOME/.local/share/kdenlive/{transitions,effects,generators}"
echo "  MLT repo : $HOME/.local/lib/mlt-7"
echo "  launcher : $HOME/.local/bin/kdenlive-typenoise"
echo "  recorder : $HOME/.local/bin/kdenlive-record-samples  (keyboard sample recorder)"
echo "Restart Kdenlive to see the new transitions, effects and generators."
echo "NOTE: the Typing Sound generator needs Kdenlive launched via kdenlive-typenoise."
