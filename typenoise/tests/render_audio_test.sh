#!/usr/bin/env bash
# render_audio_test.sh — build module, set up MLT repo farm + synthetic pack,
# render 6 typenoise variants to WAV via melt, then validate audio metrics.
set -e

cd "$(dirname "$0")/.."

# a. build the producer module
make -s

# b. MLT repository symlink farm
mkdir -p tests/out/farm
ln -sf /usr/lib/mlt-7/*.so tests/out/farm/
ln -sf "$PWD/build/libmlttypenoise.so" tests/out/farm/libmlttypenoise.so

# c. synthetic recorded pack for the pack test
mkdir -p tests/out/samples_in
python3 - <<'PY'
import math, struct, wave
keys = ["h", "i", "t", "e", "r", "space", "enter", "backspace"]
rate = 48000
dur = 0.12
n = int(rate * dur)
for idx, key in enumerate(keys):
    amp = 0.5 + 0.05 * idx  # unique amplitude per key
    frames = bytearray()
    for s in range(n):
        t = s / rate
        env = math.exp(-t / 0.03)  # decaying envelope
        v = amp * env * math.sin(2.0 * math.pi * 440.0 * t)
        frames += struct.pack("<h", int(max(-1.0, min(1.0, v)) * 32767))
    with wave.open("tests/out/samples_in/%s_0.wav" % key, "wb") as w:
        w.setnchannels(1)
        w.setsampwidth(2)
        w.setframerate(rate)
        w.writeframes(bytes(frames))
PY
python3 tools/build_pack.py --input tests/out/samples_in --output tests/out/pack_audio \
    --name audiotest > tests/out/pack_build.err 2>&1

# d. shared MLT header/producer snippet writer
mk_mlt() {
    local out="$1" text="$2" nf="$3" style="$4" vol="$5" pack="$6" cursor="$7"
    # XML-escape the text argument (& first, then < and >)
    text="${text//&/&amp;}"
    text="${text//</&lt;}"
    text="${text//>/&gt;}"
    local nf1=$((nf - 1))
    cat > "$out" <<EOF
<?xml version="1.0" encoding="utf-8"?>
<mlt LC_NUMERIC="C" version="7.0.0" title="typenoise audio test">
  <profile frame_rate_num="24" frame_rate_den="1" width="320" height="240" progressive="1" sample_aspect_num="1" sample_aspect_den="1" display_aspect_num="4" display_aspect_den="3" colorspace="709"/>
  <producer id="p0" in="0" out="${nf1}">
    <property name="mlt_service">typenoise</property>
    <property name="length">${nf}</property>
    <property name="0">${text}</property>
    <property name="1">${style}</property>
    <property name="2">${vol}</property>
    <property name="3">${pack}</property>
    <property name="4">0.5</property>
    <property name="5">${cursor}</property>
  </producer>
  <playlist id="pl0"><entry producer="p0" in="0" out="${nf1}"/></playlist>
  <tractor id="t0" in="0" out="${nf1}"><track producer="pl0"/></tractor>
</mlt>
EOF
}

# e. render each variant
mkdir -p tests/out/audio

mk_mlt tests/out/audio_a.mlt "Hi there" 48 clean 1.0 "" 0
mk_mlt tests/out/audio_b.mlt "" 24 clean 1.0 "" 0
mk_mlt tests/out/audio_c.mlt "The quick brown fox jumps over the lazy dog and keeps typing." 120 terminal 0.8 "" 0
mk_mlt tests/out/audio_d.mlt "Hi there" 48 clean 1.0 "tests/out/pack_audio" 0
mk_mlt tests/out/audio_e.mlt "Hi there" 48 clean 1.0 "" 1.0
mk_mlt tests/out/audio_f.mlt "Hi there" 48 clean 1.0 "tests/out/does-not-exist" 0

for name in a b c d e f; do
    MLT_REPOSITORY="$PWD/tests/out/farm" melt "tests/out/audio_${name}.mlt" \
        -consumer "avformat:tests/out/audio/${name}.wav" acodec=pcm_s16le ar=48000 real_time=-1 \
        > "tests/out/audio_${name}.err" 2>&1
done

# f. validate
python3 tests/check_audio.py tests/out/audio
echo "OK: audio render test passed"
