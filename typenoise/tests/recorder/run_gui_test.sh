#!/usr/bin/env bash
# Headless Xvfb E2E for the keyboard sample recorder app (SPEC 11.1).
# Starts an isolated X display, launches recorder/app.py with a fake capture
# backend, types h/e/l/o via xdotool, asserts 4 valid WAVs, takes a
# screenshot and cleans up everything it started. Exit 0 only when green.
set -euo pipefail

cd "$(dirname "$0")/../.."   # repo root
ROOT="$PWD"

D="${GUI_DISPLAY:-:137}"
SCREEN="1400x900x24"
TITLE="Keyboard Sample Recorder"
OUT_DIR="$ROOT/tests/out/recorder_samples"
GUITEST="$ROOT/tests/out/guitest"
SHOT="$ROOT/tests/out/recorder_screenshot.png"

fail() { echo "GUI TEST FAILED: $*" >&2; exit 1; }

# --- cleanup helpers (self-safe: only kill what we started) -----------------
APP_PID=""
XVFB_PID=""
cleanup() {
    if [ -n "$APP_PID" ] && kill -0 "$APP_PID" 2>/dev/null; then
        kill "$APP_PID" 2>/dev/null || true
        sleep 0.3
        kill -9 "$APP_PID" 2>/dev/null || true
    fi
    if [ -n "$XVFB_PID" ] && kill -0 "$XVFB_PID" 2>/dev/null; then
        kill "$XVFB_PID" 2>/dev/null || true
        sleep 0.3
        kill -9 "$XVFB_PID" 2>/dev/null || true
    fi
    rm -rf "$GUITEST"
}
trap cleanup EXIT

# --- isolated environment ----------------------------------------------------
rm -rf "$GUITEST"
mkdir -p "$GUITEST/home" "$GUITEST/config" "$GUITEST/cache" \
         "$GUITEST/runtime" "$GUITEST/tmp"
chmod 700 "$GUITEST/runtime"
export DISPLAY="$D" GDK_BACKEND=x11 GSETTINGS_BACKEND=memory
export HOME="$GUITEST/home"
export XDG_CONFIG_HOME="$GUITEST/config"
export XDG_CACHE_HOME="$GUITEST/cache"
export XDG_RUNTIME_DIR="$GUITEST/runtime"
export TMPDIR="$GUITEST/tmp"

# --- start Xvfb if the display is not already up -----------------------------
if ! xdpyinfo -display "$D" >/dev/null 2>&1; then
    mkdir -p /tmp/.X11-unix 2>/dev/null || true
    chmod 1777 /tmp/.X11-unix 2>/dev/null || true
    Xvfb "$D" -screen 0 "$SCREEN" -ac -nolisten tcp \
        >"$GUITEST/xvfb.log" 2>&1 &
    XVFB_PID=$!
    for _ in $(seq 1 50); do
        xdpyinfo -display "$D" >/dev/null 2>&1 && break
        sleep 0.1
    done
fi
xdpyinfo -display "$D" >/dev/null 2>&1 \
    || fail "Xvfb display $D is not available (see $GUITEST/xvfb.log)"

# --- fresh sample output ------------------------------------------------------
rm -rf "$OUT_DIR"
mkdir -p "$OUT_DIR"

# --- launch the app detached, with autostart and fake capture -----------------
setsid env -u WAYLAND_DISPLAY -u XDG_SESSION_TYPE -u XDG_SESSION_DESKTOP \
    -u DBUS_SESSION_BUS_ADDRESS \
    python3 recorder/app.py \
        --keys h,e,l,o --takes 1 \
        --start-delay-ms 250 \
        --output "$OUT_DIR" \
        --capture-cmd "python3 $ROOT/tests/recorder/fake_capture.py" \
        --autostart --no-build-button --auto-approve --no-preview-sound \
        >"$GUITEST/app.log" 2>&1 &
APP_PID=$!

# --- wait for exactly one window ----------------------------------------------
WIDS=""
for _ in $(seq 1 150); do
    WIDS=$(xdotool search --name "$TITLE" 2>/dev/null || true)
    [ -n "$WIDS" ] && break
    kill -0 "$APP_PID" 2>/dev/null \
        || { echo "--- app.log ---"; cat "$GUITEST/app.log"; \
             fail "app exited before the window appeared"; }
    sleep 0.1
done
COUNT=$(printf '%s\n' "$WIDS" | grep -c . || true)
[ "$COUNT" -eq 1 ] || fail "expected exactly 1 '$TITLE' window, got $COUNT"
WID=$(printf '%s\n' "$WIDS" | head -1)

# --- focus and type h, e, l, o -------------------------------------------------
xdotool windowfocus "$WID"
sleep 1
xdotool key h; sleep 1.5
xdotool key e; sleep 1.5
xdotool key l; sleep 1.5
xdotool key o

# --- wait for the 4 WAVs --------------------------------------------------------
for _ in $(seq 1 100); do
    N=$(find "$OUT_DIR" -maxdepth 1 -name '*_0.wav' | wc -l)
    [ "$N" -ge 4 ] && break
    kill -0 "$APP_PID" 2>/dev/null \
        || { echo "--- app.log ---"; cat "$GUITEST/app.log"; \
             fail "app exited while waiting for samples"; }
    sleep 0.1
done
N=$(find "$OUT_DIR" -maxdepth 1 -name '*_0.wav' | wc -l)
[ "$N" -eq 4 ] || fail "expected 4 WAV files in $OUT_DIR, found $N"

# --- assert each WAV: 48 kHz, mono, 16-bit, 0.70-0.95 s, peak > 0.3 -----------
# Duration range widened from 0.6-0.9 s: the new trim defaults (tail_ms=250,
# min_ms=200 plus pre-roll pad) keep more of each click, so samples are longer.
python3 - "$OUT_DIR" <<'PY'
import glob, os, struct, sys, wave
out = sys.argv[1]
files = sorted(glob.glob(os.path.join(out, "*_0.wav")))
assert len(files) == 4, "expected 4 wavs, got %d" % len(files)
for path in files:
    with wave.open(path, "rb") as w:
        rate, ch, sw, n = (w.getframerate(), w.getnchannels(),
                           w.getsampwidth(), w.getnframes())
        raw = w.readframes(n)
    assert rate == 48000, "%s: rate %d" % (path, rate)
    assert ch == 1, "%s: channels %d" % (path, ch)
    assert sw == 2, "%s: sampwidth %d" % (path, sw)
    dur = n / float(rate)
    assert 0.70 <= dur <= 0.95, "%s: duration %.3f s" % (path, dur)
    peak = max(abs(v) for v in struct.unpack("<%dh" % n, raw)) / 32768.0
    assert peak > 0.3, "%s: peak %.3f too low" % (path, peak)
    print("OK %s rate=%d ch=%d bits=%d dur=%.3f peak=%.3f"
          % (os.path.basename(path), rate, ch, sw * 8, dur, peak))
PY

# --- screenshot ------------------------------------------------------------------
ffmpeg -loglevel error -f x11grab -video_size "${SCREEN%x*}" \
    -i "$D" -frames:v 1 -y "$SHOT" || fail "screenshot capture failed"
[ -s "$SHOT" ] || fail "screenshot $SHOT is empty"

# --- stop the app (exact pid only) ------------------------------------------------
kill "$APP_PID" 2>/dev/null || true
wait "$APP_PID" 2>/dev/null || true
APP_PID=""

echo "GUI TEST PASSED"
