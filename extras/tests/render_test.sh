#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
# Render test for frei0r.firecircle transition: 5 MLT variants, render + frame extraction.
set -u

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
OUTDIR="${ROOT}/tests/out/firecircle"
mkdir -p "${OUTDIR}"

if [ ! -f "${ROOT}/build/firecircle.so" ]; then
    echo "FAIL firecircle: build/firecircle.so missing (run make first)"
    exit 1
fi

export FREI0R_PATH="${ROOT}/build"

# Generate the five .mlt files with absolute asset paths.
gen_mlt() {
    local NAME="$1" POSITION="$2" P1="$3" P2="$4" P3="$5" P4="$6" P5="$7"
    cat > "${OUTDIR}/${NAME}.mlt" <<EOF
<?xml version="1.0" standalone="no"?>
<mlt LC_NUMERIC="C" version="7.42.0" title="frei0r.firecircle ${NAME} test">
  <profile description="test 320x240 24fps" width="320" height="240" progressive="1" sample_aspect_num="1" sample_aspect_den="1" display_aspect_num="4" display_aspect_den="3" frame_rate_num="24" frame_rate_den="1" colorspace="709"/>
  <producer id="producer0">
    <property name="mlt_service">avformat</property>
    <property name="resource">${ROOT}/tests/assets/a.mp4</property>
    <property name="length">36</property>
  </producer>
  <producer id="producer1">
    <property name="mlt_service">avformat</property>
    <property name="resource">${ROOT}/tests/assets/b.mp4</property>
    <property name="length">36</property>
  </producer>
  <playlist id="playlist0">
    <entry producer="producer0" in="0" out="35"/>
  </playlist>
  <playlist id="playlist1">
    <entry producer="producer1" in="0" out="35"/>
  </playlist>
  <tractor id="tractor0" title="firecircle ${NAME}">
    <property name="a_track">0</property>
    <property name="b_track">1</property>
    <track producer="playlist0"/>
    <track producer="playlist1"/>
    <transition in="0" out="35" mlt_service="frei0r.firecircle" a_track="0" b_track="1" threads="4">
      <property name="0">${POSITION}</property>
      <property name="1">${P1}</property>
      <property name="2">${P2}</property>
      <property name="3">${P3}</property>
      <property name="4">${P4}</property>
      <property name="5">${P5}</property>
    </transition>
  </tractor>
</mlt>
EOF
}

# Defaults from tests/params.json: 0.30 0.55 0.50 0.40 0.30
gen_mlt ramp  "0=0;35=1" 0.30 0.55 0.50 0.40 0.30
gen_mlt consta "0=0;35=0" 0.30 0.55 0.50 0.40 0.30
gen_mlt constb "0=1;35=1" 0.30 0.55 0.50 0.40 0.30
gen_mlt low   "0=0;35=1" 0.05 0.05 0.05 0.05 0.05
gen_mlt high  "0=0;35=1" 0.95 0.95 0.95 0.95 0.95

# Render each variant and extract frames 0, 18, 35.
for NAME in ramp consta constb low high; do
    MLT="${OUTDIR}/${NAME}.mlt"
    MP4="${OUTDIR}/${NAME}.mp4"
    if ! timeout 120 melt "${MLT}" -consumer "avformat:${MP4}" vcodec=mpeg4 qscale=2 real_time=-1 >"${OUTDIR}/${NAME}.log" 2>&1; then
        echo "FAIL firecircle: melt render failed for ${NAME}"
        tail -5 "${OUTDIR}/${NAME}.log"
        exit 1
    fi
    if ! ffmpeg -y -loglevel error -i "${MP4}" \
        -vf "select='eq(n,0)+eq(n,18)+eq(n,35)'" -fps_mode passthrough -start_number 1 \
        "${OUTDIR}/${NAME}_%d.png"; then
        echo "FAIL firecircle: frame extraction failed for ${NAME}"
        exit 1
    fi
done

echo "PASS firecircle render"
exit 0
