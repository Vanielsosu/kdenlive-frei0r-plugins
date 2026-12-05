#!/usr/bin/env python3
"""test_typing_sound.py — validation for tools/typing_sound.py (stdlib only).

Run: python3 tests/test_typing_sound.py
Prints "OK: typing sound tool validated" and exits 0 on success.
"""

import os
import struct
import subprocess
import sys
import tempfile
import wave

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
TOOL = os.path.join(ROOT, "tools", "typing_sound.py")


def run_tool(args):
    return subprocess.run([sys.executable, TOOL] + args,
                          capture_output=True, text=True)


def read_wav(path):
    with wave.open(path, "rb") as w:
        n = w.getnframes()
        raw = w.readframes(n)
    samples = list(struct.unpack("<%dh" % n, raw))
    return w_params(path), samples


def w_params(path):
    with wave.open(path, "rb") as w:
        return {
            "channels": w.getnchannels(),
            "sampwidth": w.getsampwidth(),
            "rate": w.getframerate(),
            "frames": w.getnframes(),
        }


def count_clicks(samples, rate):
    """Count transient groups: samples with abs > 0.15*max grouped into runs;
    runs separated by >= 2 ms of below-threshold samples are distinct clicks."""
    if not samples:
        return 0
    peak = max(abs(s) for s in samples)
    if peak == 0:
        return 0
    thresh = 0.15 * peak
    gap = int(0.002 * rate)
    clicks = 0
    in_run = False
    quiet = 0
    for s in samples:
        if abs(s) > thresh:
            if not in_run:
                clicks += 1
                in_run = True
            quiet = 0
        else:
            if in_run:
                quiet += 1
                if quiet >= gap:
                    in_run = False
    return clicks


def main():
    # Test 1: --list-styles
    r = run_tool(["--list-styles"])
    assert r.returncode == 0, "--list-styles exited %d: %s" % (r.returncode, r.stderr)
    for expected in ["0 clean", "1 typewriter", "2 terminal", "3 handwriting", "4 comic"]:
        assert expected in r.stdout, "missing style line %r in:\n%s" % (expected, r.stdout)
    print("test 1: --list-styles OK")

    tmp = tempfile.mkdtemp(prefix="typing_sound_test_")
    text = "Hello, world!"  # 13 chars
    fps, start, end = 25, 0, 40
    expected_dur = end / float(fps) + 0.25

    # Test 2: generate style 0 and style 1, check WAV structure/duration/peak
    for style in (0, 1):
        out = os.path.join(tmp, "style%d.wav" % style)
        r = run_tool(["--text", text, "--fps", str(fps), "--start-frame", str(start),
                      "--end-frame", str(end), "--style", str(style), "-o", out])
        assert r.returncode == 0, "style %d generation failed: %s" % (style, r.stderr)
        params, samples = read_wav(out)
        assert params["channels"] == 1, "style %d: channels=%d" % (style, params["channels"])
        assert params["sampwidth"] == 2, "style %d: sampwidth=%d" % (style, params["sampwidth"])
        assert params["rate"] == 48000, "style %d: rate=%d" % (style, params["rate"])
        dur = params["frames"] / float(params["rate"])
        assert abs(dur - expected_dur) <= 0.02, \
            "style %d: duration %.3f != %.3f" % (style, dur, expected_dur)
        peak = max(abs(s) for s in samples) / 32768.0
        assert peak > 0, "style %d: file is silent" % style
        assert peak <= 1.0 + 1e-6, "style %d: peak %.4f > 1.0" % (style, peak)
        print("test 2: style %d WAV OK (%.3f s, peak %.3f)" % (style, dur, peak))

    # Test 3: click detection == number of characters
    _, samples = read_wav(os.path.join(tmp, "style0.wav"))
    clicks = count_clicks(samples, 48000)
    assert clicks == len(text), "expected %d clicks, got %d" % (len(text), clicks)
    print("test 3: click detection OK (%d clicks)" % clicks)

    # Test 4: --chars mode, style 2, volume 0.3
    out4 = os.path.join(tmp, "chars5.wav")
    r = run_tool(["--chars", "5", "--fps", "25", "--end-frame", "25",
                  "--style", "2", "--volume", "0.3", "-o", out4])
    assert r.returncode == 0, "--chars generation failed: %s" % r.stderr
    params, samples = read_wav(out4)
    dur = params["frames"] / float(params["rate"])
    assert abs(dur - (25 / 25.0 + 0.25)) <= 0.02, "test 4: duration %.3f != 1.25" % dur
    clicks = count_clicks(samples, params["rate"])
    assert clicks == 5, "test 4: expected 5 clicks, got %d" % clicks
    peak = max(abs(s) for s in samples) / 32768.0
    assert abs(peak - 0.3) <= 0.01, "test 4: peak %.3f != 0.3" % peak
    print("test 4: --chars/style2/volume OK (%d clicks, %.3f s)" % (clicks, dur))

    print("OK: typing sound tool validated")
    return 0


if __name__ == "__main__":
    sys.exit(main())
