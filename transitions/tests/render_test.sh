#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
# SPEC 8.2: render test for one frei0r transition tag.
# Usage: bash tests/render_test.sh <tag>
set -u

TAG="${1:-}"
if [ -z "$TAG" ]; then
    echo "usage: $0 <tag>"
    exit 2
fi

cd "$(dirname "$0")/.."
ROOT="$(pwd)"

# Build if needed.
if [ ! -f "build/${TAG}.so" ]; then
    make -s || { echo "FAIL ${TAG}: build failed"; exit 1; }
fi

export FREI0R_PATH="${ROOT}/build"

# Verify registration.
if ! melt -query transitions 2>&1 | grep -q "frei0r\.${TAG}"; then
    echo "FAIL ${TAG}: frei0r.${TAG} not registered (check FREI0R_PATH=${FREI0R_PATH})"
    exit 1
fi

OUTDIR="tests/out/${TAG}"
mkdir -p "${OUTDIR}"

# Generate the five .mlt files (ramp, consta, constb, low, high).
python3 - "${TAG}" "${OUTDIR}" "${ROOT}" <<'PYEOF'
import json, sys

tag, outdir, root = sys.argv[1], sys.argv[2], sys.argv[3]
with open("tests/params.json") as f:
    params = json.load(f)[tag]["params"]

def mlt(name, position, statics):
    lines = [
        '<?xml version="1.0" standalone="no"?>',
        f'<mlt LC_NUMERIC="C" version="7.42.0" title="frei0r.{tag} {name} test">',
        '  <profile description="test 320x240 24fps" width="320" height="240" progressive="1"'
        ' sample_aspect_num="1" sample_aspect_den="1" display_aspect_num="4" display_aspect_den="3"'
        ' frame_rate_num="24" frame_rate_den="1" colorspace="709"/>',
        '  <producer id="producer0">',
        '    <property name="mlt_service">avformat</property>',
        f'    <property name="resource">{root}/tests/assets/a.mp4</property>',
        '    <property name="length">36</property>',
        '  </producer>',
        '  <producer id="producer1">',
        '    <property name="mlt_service">avformat</property>',
        f'    <property name="resource">{root}/tests/assets/b.mp4</property>',
        '    <property name="length">36</property>',
        '  </producer>',
        '  <playlist id="playlist0">',
        '    <entry producer="producer0" in="0" out="35"/>',
        '  </playlist>',
        '  <playlist id="playlist1">',
        '    <entry producer="producer1" in="0" out="35"/>',
        '  </playlist>',
        f'  <tractor id="tractor0" title="{tag} {name}">',
        '    <property name="a_track">0</property>',
        '    <property name="b_track">1</property>',
        '    <track producer="playlist0"/>',
        '    <track producer="playlist1"/>',
        f'    <transition in="0" out="35" mlt_service="frei0r.{tag}" a_track="0" b_track="1" threads="4">',
        f'      <property name="0">{position}</property>',
    ]
    for i, p in enumerate(params, start=1):
        lines.append(f'      <property name="{i}">{statics[i - 1]}</property>')
    lines += [
        '    </transition>',
        '  </tractor>',
        '</mlt>',
        '',
    ]
    with open(f"{outdir}/{name}.mlt", "w") as f:
        f.write("\n".join(lines))

defaults = [str(p["default"]) for p in params]
low = ["0.05"] * len(params)
high = ["0.95"] * len(params)

mlt("ramp", "0=0;35=1", defaults)
mlt("consta", "0=0;35=0", defaults)
mlt("constb", "0=1;35=1", defaults)
mlt("low", "0=0;35=1", low)
mlt("high", "0=0;35=1", high)
PYEOF
if [ $? -ne 0 ]; then
    echo "FAIL ${TAG}: could not generate .mlt files"
    exit 1
fi

# Render each variant and extract frames 0, 18, 35.
for NAME in ramp consta constb low high; do
    MLT="${OUTDIR}/${NAME}.mlt"
    MP4="${OUTDIR}/${NAME}.mp4"
    if ! timeout 120 melt "${MLT}" -consumer "avformat:${MP4}" vcodec=mpeg4 qscale=2 real_time=-1 >"${OUTDIR}/${NAME}.log" 2>&1; then
        echo "FAIL ${TAG}: melt render failed for ${NAME}"
        tail -5 "${OUTDIR}/${NAME}.log"
        exit 1
    fi
    if ! ffmpeg -y -loglevel error -i "${MP4}" \
        -vf "select='eq(n,0)+eq(n,18)+eq(n,35)'" -fps_mode passthrough -start_number 1 \
        "${OUTDIR}/${NAME}_%d.png"; then
        echo "FAIL ${TAG}: frame extraction failed for ${NAME}"
        exit 1
    fi
done

# Frame assertions.
if ! python3 tests/check_frames.py "${TAG}" "${OUTDIR}"; then
    echo "FAIL ${TAG}: frame assertions failed"
    exit 1
fi

echo "PASS ${TAG}"
exit 0
