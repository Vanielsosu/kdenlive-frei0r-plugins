#!/usr/bin/env bash
# Manual review smoke (SPEC 11.6): Xvfb :141, isolated HOME under
# tests/out/reviewhome, one key/take. Types h -> review state -> Return
# approves -> asserts tests/out/review/h_0.wav exists and the app is alive.
# Env mirrors tests/recorder/run_gui_test.sh (the proven headless pattern).
set -u
cd "$(dirname "$0")/../.."
ROOT="$PWD"

D=":141"
SCREEN="1400x900x24"
TITLE="Keyboard Sample Recorder"
OUT_DIR="$ROOT/tests/out/review"
HOME_DIR="$ROOT/tests/out/reviewhome"
LOG="$ROOT/tests/out/review_app.log"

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
}
trap cleanup EXIT

# --- isolated environment (same shape as run_gui_test.sh) --------------------
rm -rf "$HOME_DIR" "$OUT_DIR" "$ROOT/tests/out/reviewtmp"
mkdir -p "$HOME_DIR/config" "$HOME_DIR/cache" "$HOME_DIR/runtime" \
         "$ROOT/tests/out/reviewtmp"
chmod 700 "$HOME_DIR/runtime"
export DISPLAY="$D" GDK_BACKEND=x11 GSETTINGS_BACKEND=memory
export HOME="$HOME_DIR"
export XDG_CONFIG_HOME="$HOME_DIR/config"
export XDG_CACHE_HOME="$HOME_DIR/cache"
export XDG_RUNTIME_DIR="$HOME_DIR/runtime"
export TMPDIR="$ROOT/tests/out/reviewtmp"

# --- start Xvfb :141 if needed ------------------------------------------------
if ! xdpyinfo -display "$D" >/dev/null 2>&1; then
    mkdir -p /tmp/.X11-unix 2>/dev/null || true
    chmod 1777 /tmp/.X11-unix 2>/dev/null || true
    Xvfb "$D" -screen 0 "$SCREEN" -ac -nolisten tcp \
        >"$ROOT/tests/out/review_xvfb.log" 2>&1 &
    XVFB_PID=$!
    for _ in $(seq 1 50); do
        xdpyinfo -display "$D" >/dev/null 2>&1 && break
        sleep 0.1
    done
fi
xdpyinfo -display "$D" >/dev/null 2>&1 \
    || { echo "SMOKE FAIL: display $D unavailable"; exit 1; }

# --- launch the app (background, detached) ------------------------------------
setsid env -u WAYLAND_DISPLAY -u XDG_SESSION_TYPE -u XDG_SESSION_DESKTOP \
    -u DBUS_SESSION_BUS_ADDRESS \
    python3 recorder/app.py --keys h --takes 1 \
    --output "$OUT_DIR" \
    --capture-cmd "python3 $ROOT/tests/recorder/fake_capture.py" \
    --no-preview-sound --autostart \
    >"$LOG" 2>&1 &
APP_PID=$!

# --- wait for the window -------------------------------------------------------
WIDS=""
for _ in $(seq 1 150); do
    WIDS=$(xdotool search --name "$TITLE" 2>/dev/null || true)
    [ -n "$WIDS" ] && break
    kill -0 "$APP_PID" 2>/dev/null \
        || { echo "SMOKE FAIL: app exited early"; grep -v dconf "$LOG" | head -5; exit 1; }
    sleep 0.1
done
[ -n "$WIDS" ] || { echo "SMOKE FAIL: no '$TITLE' window"; exit 1; }
WID=$(printf '%s\n' "$WIDS" | head -1)

# --- type h, wait for the review save, then approve with Return ----------------
xdotool windowfocus "$WID"
sleep 1
xdotool key h
for _ in $(seq 1 60); do
    [ -f "$OUT_DIR/h_0.wav" ] && break
    kill -0 "$APP_PID" 2>/dev/null || { echo "SMOKE FAIL: app died during capture"; exit 1; }
    sleep 0.1
done
sleep 1
xdotool key Return   # approve in review state
sleep 2

RC=0
if [ -s "$OUT_DIR/h_0.wav" ]; then
    echo "WAV EXISTS: $(stat -c '%s bytes' "$OUT_DIR/h_0.wav") $OUT_DIR/h_0.wav"
else
    echo "SMOKE FAIL: h_0.wav missing or empty"; RC=1
fi
if kill -0 "$APP_PID" 2>/dev/null; then
    echo "APP ALIVE"
else
    echo "SMOKE FAIL: app not alive after approve"; grep -v dconf "$LOG" | head -5; RC=1
fi
if grep -q "Traceback" "$LOG" 2>/dev/null; then
    echo "SMOKE FAIL: traceback in app log"; grep -A3 Traceback "$LOG" | head -8; RC=1
fi
[ "$RC" -eq 0 ] && echo "REVIEW SMOKE PASS" || echo "REVIEW SMOKE FAIL"
exit "$RC"
