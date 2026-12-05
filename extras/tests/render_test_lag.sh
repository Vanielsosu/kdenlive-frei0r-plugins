#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
# Render test for frei0r.lagsim filter: 4 MLT variants, render + frame extraction.
set -u

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
OUTDIR="${ROOT}/tests/out/lag"
mkdir -p "${OUTDIR}"

if [ ! -f "${ROOT}/build/lagsim.so" ]; then
    echo "lagsim: build/lagsim.so missing, running make"
    (cd "${ROOT}" && make) || { echo "FAIL lagsim: build failed"; exit 1; }
fi

export FREI0R_PATH="${ROOT}/build"

# Generate the four .mlt files with absolute asset paths (filter_probe.mlt structure).
gen_mlt() {
    local NAME="$1" P0="$2" P1="$3" P2="$4"
    cat > "${OUTDIR}/${NAME}.mlt" <<EOF
<?xml version="1.0" encoding="utf-8"?>
<mlt LC_NUMERIC="C" version="7.42.0" title="frei0r.lagsim ${NAME} test">
  <profile frame_rate_num="24" frame_rate_den="1" display_aspect_num="4" display_aspect_den="3" sample_aspect_num="1" sample_aspect_den="1" width="320" height="240" progressive="1" colorspace="601"/>
  <producer id="producer0" in="0" out="35">
    <property name="resource">${ROOT}/tests/assets/a.mp4</property>
    <property name="mlt_service">avformat</property>
  </producer>
  <playlist id="playlist0"><entry producer="producer0" in="0" out="35"/></playlist>
  <tractor id="tractor0" in="0" out="35">
    <track producer="playlist0"/>
    <filter id="filter0" mlt_service="frei0r.lagsim" in="0" out="35" track="0">
      <property name="0">${P0}</property>
      <property name="1">${P1}</property>
      <property name="2">${P2}</property>
    </filter>
  </tractor>
</mlt>
EOF
}

gen_mlt none   0.0  0.0  0.0
gen_mlt drop   0.85 0.0  0.0
gen_mlt jitter 0.30 0.85 0.0
gen_mlt blur   0.0  0.0  1.0

FAILED=0
for NAME in none drop jitter blur; do
    MLT="${OUTDIR}/${NAME}.mlt"
    MP4="${OUTDIR}/${NAME}.mp4"
    if ! timeout 120 melt "${MLT}" -consumer "avformat:${MP4}" vcodec=mpeg4 qscale=2 real_time=-1 >"${OUTDIR}/${NAME}.log" 2>&1; then
        echo "FAIL lagsim: melt render failed for ${NAME}"
        tail -5 "${OUTDIR}/${NAME}.log"
        FAILED=1
        continue
    fi
    NFRAMES=$(ffprobe -v error -count_frames -select_streams v:0 -show_entries stream=nb_read_frames -of csv=p=0 "${MP4}")
    if [ "${NFRAMES}" != "36" ]; then
        echo "FAIL lagsim ${NAME}: expected 36 frames, got ${NFRAMES}"
        FAILED=1
        continue
    fi
    if ! ffmpeg -y -loglevel error -i "${MP4}" \
        -vf "select='eq(n,0)+eq(n,10)+eq(n,35)'" -fps_mode passthrough -start_number 1 \
        "${OUTDIR}/${NAME}_%d.png"; then
        echo "FAIL lagsim: frame extraction failed for ${NAME}"
        FAILED=1
        continue
    fi
    # All frames as ${NAME}_all_001.png ... for held-pair assertions (SPEC 4).
    if ! ffmpeg -y -loglevel error -i "${MP4}" "${OUTDIR}/${NAME}_all_%03d.png"; then
        echo "FAIL lagsim: full frame extraction failed for ${NAME}"
        FAILED=1
        continue
    fi
    echo "PASS lagsim render ${NAME} (36 frames)"
done

if [ "${FAILED}" -ne 0 ]; then
    exit 1
fi
echo "PASS lagsim render"
exit 0
