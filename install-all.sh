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
echo "install-all: done."
echo "Installed into:"
echo "  plugins : $HOME/.frei0r-1/lib"
echo "  wrappers: $HOME/.local/share/kdenlive/{transitions,effects,generators}"
echo "Restart Kdenlive to see the new transitions, effects and generator."
