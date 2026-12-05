#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
# Render the Empty Source generator in 4 variants and extract proof frames.
set -e -u -o pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
OUT="$ROOT/tests/out/source"
mkdir -p "$OUT"

write_mlt() {
  # $1 variant, $2 mode, $3 color, $4 opacity
  local variant="$1" mode="$2" color="$3" opacity="$4"
  cat > "$OUT/$variant.mlt" <<EOF
<?xml version="1.0" encoding="UTF-8"?>
<mlt LC_NUMERIC="C" version="7.30.0" title="emptysrc $variant">
  <profile description="autodetect" width="320" height="240" progressive="1"
    sample_aspect_num="1" sample_aspect_den="1" display_aspect_num="4" display_aspect_den="3"
    frame_rate_num="24" frame_rate_den="1" color_space="709"/>
  <playlist id="pl0">
    <producer id="bg">
      <property name="mlt_service">color</property>
      <property name="resource">blue</property>
      <property name="mlt_image_format">rgba</property>
      <in>0</in>
      <out>35</out>
    </producer>
  </playlist>
  <playlist id="pl1">
    <producer id="gen">
      <property name="mlt_service">frei0r.emptysrc</property>
      <property name="mlt_image_format">rgba</property>
      <property name="0">$mode</property>
      <property name="1">$color</property>
      <property name="2">$opacity</property>
      <in>0</in>
      <out>35</out>
    </producer>
  </playlist>
  <tractor id="tractor" in="0" out="35">
    <track producer="pl0"/>
    <track producer="pl1"/>
    <transition in="0" out="35" a_track="0" b_track="1"
      mlt_service="frei0r.cairoblend" mlt_image_format="rgba"/>
  </tractor>
</mlt>
EOF
}

extract_frames() {
  # $1 variant
  local variant="$1" n
  for n in 0 18 35; do
    ffmpeg -v error -y -i "$OUT/$variant.mp4" \
      -vf "select=eq(n\\,$n)" -fps_mode passthrough \
      -frames:v 1 "$OUT/${variant}_${n}.png"
  done
}

write_mlt transparent 0.0 0x3388ccff 1.0
write_mlt solid       1.0 0xff0000ff 1.0
write_mlt custom      1.0 0x3388ccff 1.0
write_mlt half        1.0 0xff0000ff 0.5

for variant in transparent solid custom half; do
  FREI0R_PATH="$ROOT/build:/usr/lib/frei0r-1" timeout 120 melt \
    "$OUT/$variant.mlt" \
    -consumer avformat:"$OUT/$variant.mp4" vcodec=mpeg4 qscale=2 real_time=-1 \
    >/dev/null 2>&1
  extract_frames "$variant"
done

echo "PASS source render"
