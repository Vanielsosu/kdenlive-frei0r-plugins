#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
# Full verification: build, melt registration, test harness, install/uninstall simulation.
set -u -o pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
cd "$ROOT"

fail() {
  echo "VERIFY FAILED: $*" >&2
  exit 1
}

# 1. Build.
make -s || fail "make failed"

# 2. melt must list both plugins when FREI0R_PATH points at build/.
count=$(FREI0R_PATH="$PWD/build" melt -query producers 2>/dev/null | grep -c 'frei0r\.emptysrc' || true)
[ "$count" = "1" ] || fail "melt -query producers: expected 1 'frei0r.emptysrc', got $count"

count=$(FREI0R_PATH="$PWD/build" melt -query filters 2>/dev/null | grep -c 'frei0r\.typetext' || true)
[ "$count" = "1" ] || fail "melt -query filters: expected 1 'frei0r.typetext', got $count"

# 3. Full test harness.
bash tests/run_all.sh || fail "tests/run_all.sh failed"

# 4. Simulated install/uninstall into a throwaway HOME.
VHOME="$ROOT/tests/out/_verifyhome"
rm -rf "$VHOME"
mkdir -p "$VHOME"

HOME="$VHOME" bash scripts/install.sh || fail "simulated install failed"

installed=$(find "$VHOME" -type f | wc -l)
[ "$installed" = "4" ] || fail "expected 4 installed files in $VHOME, found $installed"
for f in \
  "$VHOME/.frei0r-1/lib/emptysrc.so" \
  "$VHOME/.frei0r-1/lib/typetext.so" \
  "$VHOME/.local/share/kdenlive/generators/emptysrc.xml" \
  "$VHOME/.local/share/kdenlive/effects/typetext.xml"; do
  [ -f "$f" ] || fail "missing installed file: $f"
done

HOME="$VHOME" bash scripts/uninstall.sh || fail "simulated uninstall failed"

remaining=$(find "$VHOME" -type f | wc -l)
[ "$remaining" = "0" ] || fail "expected 0 files remaining after uninstall, found $remaining"

echo "VERIFY OK"
