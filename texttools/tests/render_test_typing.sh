#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
# Render the Typing Text effect in 6 variants (+ plain reference) and extract proof frames.
set -e -u -o pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
OUT="$ROOT/tests/out/typing"
mkdir -p "$OUT"

if [ ! -f "$ROOT/tests/assets/a.mp4" ]; then
  bash "$ROOT/tests/make_assets.sh"
fi

TEXT="Hello, typing test!"

write_mlt() {
  # $1 variant; remaining args: variant-specific numeric filter properties.
  # With no properties at all the project is rendered WITHOUT a filter (plain).
  local variant="$1"; shift
  local props=""
  if [ "$#" -gt 0 ]; then
    # Explicit common properties: raw MLT does not apply XML defaults and the
    # plugin built-in text default is EMPTY, so everything must be set here.
    # Variant-specific keys override the common ones (merge into one dict;
    # duplicate <property> keys in MLT would keep the FIRST occurrence).
    declare -A P=()
    local kv k v
    for kv in "2=1.0" "3=0.0" "4=0.5" "5=0xfff0c0ff" "7=0.0" "8=0.08" "9=0.42" "10=" "11=$TEXT"; do
      k="${kv%%=*}"; v="${kv#*=}"
      P["$k"]="$v"
    done
    for kv in "$@"; do
      k="${kv%%=*}"; v="${kv#*=}"
      P["$k"]="$v"
    done
    for k in $(printf '%s\n' "${!P[@]}" | sort -n); do
      props+="      <property name=\"$k\">${P[$k]}</property>"$'\n'
    done
  fi
  local filter_block=""
  if [ -n "$props" ]; then
    filter_block="    <filter id=\"f0\" in=\"0\" out=\"35\" track=\"0\">
      <property name=\"mlt_service\">frei0r.typetext</property>
$props    </filter>"$'\n'
  fi
  cat > "$OUT/$variant.mlt" <<EOF
<?xml version="1.0" encoding="UTF-8"?>
<mlt LC_NUMERIC="C" version="7.30.0" title="typetext $variant">
  <profile description="autodetect" width="320" height="240" progressive="1"
    sample_aspect_num="1" sample_aspect_den="1" display_aspect_num="4" display_aspect_den="3"
    frame_rate_num="24" frame_rate_den="1" color_space="709"/>
  <producer id="clip" in="0" out="35">
    <property name="mlt_service">avformat</property>
    <property name="resource">$ROOT/tests/assets/a.mp4</property>
    <property name="mlt_image_format">rgba</property>
  </producer>
  <playlist id="pl">
    <entry producer="clip"/>
  </playlist>
  <tractor id="t" in="0" out="35">
    <track producer="pl"/>
$filter_block  </tractor>
</mlt>
EOF
}

extract_frames() {
  # $1 variant, remaining args: frame numbers to extract
  local variant="$1"; shift
  local n
  for n in "$@"; do
    ffmpeg -y -loglevel error -i "$OUT/$variant.mp4" \
      -vf "select=eq(n\\,$n)" -fps_mode passthrough \
      -frames:v 1 "$OUT/${variant}_${n}.png"
  done
}

# Variants: variant-specific properties override the common ones.
write_mlt ramp    0="0=0;35=1"
write_mlt full    0=1.0
write_mlt style2  0=1.0 1=2.0
write_mlt style4  0=1.0 1=4.0
write_mlt cursor0 0=1.0 2=0.0
write_mlt blink   0=1.0 3=1.0
write_mlt aligned 0=1.0 12=1.0 13=1.0
write_mlt plain   # no filter at all: reference frames

for variant in ramp full style2 style4 cursor0 blink aligned plain; do
  FREI0R_PATH="$ROOT/build" timeout 120 melt \
    "$OUT/$variant.mlt" \
    -consumer avformat:"$OUT/$variant.mp4" vcodec=mpeg4 qscale=2 real_time=-1 \
    >/dev/null 2>&1
  if [ "$variant" = "plain" ]; then
    extract_frames plain 6 18 30
  else
    extract_frames "$variant" 0 6 12 18 24 30 35
  fi
done

echo "PASS typing render"
