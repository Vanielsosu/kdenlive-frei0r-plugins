#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
# Create the shared test asset tests/assets/a.mp4 (320x240@24, 1.5 s testsrc2).
set -e

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
mkdir -p "$ROOT/tests/assets"

if [ -f "$ROOT/tests/assets/a.mp4" ]; then
  echo "make_assets: a.mp4 already exists, skipping"
else
  ffmpeg -y -f lavfi -i testsrc2=size=320x240:rate=24:duration=1.5 \
    -pix_fmt yuv420p -c:v libx264 "$ROOT/tests/assets/a.mp4" >/dev/null 2>&1
fi

echo "make_assets: OK"
exit 0
