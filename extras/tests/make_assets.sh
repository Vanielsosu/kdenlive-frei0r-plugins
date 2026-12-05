#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
# Generate test assets a.mp4 (testsrc2) and b.mp4 (smptebars), 320x240, 24 fps, 1.5 s.
set -u
cd "$(dirname "$0")/.."
mkdir -p tests/assets

if [ ! -f tests/assets/a.mp4 ]; then
    echo "make_assets: generating tests/assets/a.mp4"
    ffmpeg -y -loglevel error -f lavfi -i "testsrc2=size=320x240:rate=24:duration=1.5" \
        -pix_fmt yuv420p tests/assets/a.mp4 || { echo "FAIL: could not create a.mp4"; exit 1; }
fi

if [ ! -f tests/assets/b.mp4 ]; then
    echo "make_assets: generating tests/assets/b.mp4"
    ffmpeg -y -loglevel error -f lavfi -i "smptebars=size=320x240:rate=24:duration=1.5" \
        -pix_fmt yuv420p tests/assets/b.mp4 || { echo "FAIL: could not create b.mp4"; exit 1; }
fi

echo "make_assets: OK"
exit 0
