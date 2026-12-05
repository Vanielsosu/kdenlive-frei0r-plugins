#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
# Remove everything installed by install-all.sh (keeps user directories).
set -u
ROOT="$(cd "$(dirname "$0")" && pwd)"
PACKS="transitions extras texttools"
fail=0
for pack in $PACKS; do
  echo "== $pack: uninstall =="
  if ! bash "$ROOT/$pack/scripts/uninstall.sh"; then
    echo "!! uninstall failed for pack: $pack" >&2
    fail=1
  fi
  echo
done
echo "== typenoise: uninstall =="
if ! bash "$ROOT/typenoise/scripts/uninstall.sh"; then
  echo "!! uninstall failed for typenoise" >&2
  fail=1
fi
echo
[ "$fail" -ne 0 ] && { echo "uninstall-all: some packs failed (see above)." >&2; exit 1; }
echo "uninstall-all: done."
