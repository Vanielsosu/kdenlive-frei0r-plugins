#!/usr/bin/env python3
"""test_pack.py — validates tools/build_pack.py end-to-end (stdlib only).

Creates a synthetic input dir with sine-burst WAVs, runs the builder as a
subprocess, and checks the output pack: pack.json contents, per-file format
(16-bit mono 48 kHz), peak level (~-3 dBFS) and trimmed duration.
"""

import json
import math
import os
import shutil
import struct
import subprocess
import sys
import wave

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
TOOLS = os.path.join(ROOT, "tools", "build_pack.py")
IN_DIR = os.path.join(HERE, "out", "testpack_in")
OUT_DIR = os.path.join(HERE, "out", "testpack_out")


def fail(msg):
    print("FAIL: %s" % msg)
    sys.exit(1)


def make_sine_wav(path, freq=440.0, dur=0.2, rate=44100, channels=2,
                 pad_silence=0.05):
    """Write a sine burst with a trailing silence pad (stereo 16-bit)."""
    n = int(dur * rate)
    pad = int(pad_silence * rate)
    frames = bytearray()
    for i in range(n + pad):
        if i < n:
            v = int(0.5 * 32767.0 * math.sin(2.0 * math.pi * freq * i / rate))
        else:
            v = 0
        for _ in range(channels):
            frames += struct.pack("<h", v)
    with wave.open(path, "wb") as w:
        w.setnchannels(channels)
        w.setsampwidth(2)
        w.setframerate(rate)
        w.writeframes(bytes(frames))


def make_input():
    shutil.rmtree(IN_DIR, ignore_errors=True)
    os.makedirs(IN_DIR)
    make_sine_wav(os.path.join(IN_DIR, "h_0.wav"))
    make_sine_wav(os.path.join(IN_DIR, "h_1.wav"), freq=523.0)
    make_sine_wav(os.path.join(IN_DIR, "space_0.wav"), freq=220.0, dur=0.25)
    make_sine_wav(os.path.join(IN_DIR, "enter_0.wav"), freq=330.0)


def check_output_wav(path):
    with wave.open(path, "rb") as w:
        nch = w.getnchannels()
        sw = w.getsampwidth()
        rate = w.getframerate()
        nframes = w.getnframes()
        raw = w.readframes(nframes)
    if nch != 1:
        fail("%s: expected 1 channel, got %d" % (path, nch))
    if sw != 2:
        fail("%s: expected 16-bit, got %d bytes" % (path, sw))
    if rate != 48000:
        fail("%s: expected 48000 Hz, got %d" % (path, rate))
    samples = struct.unpack("<%dh" % (len(raw) // 2), raw)
    peak = max(abs(s) for s in samples) / 32768.0
    if not (0.6 <= peak <= 0.75):
        fail("%s: peak %.3f outside 0.6..0.75" % (path, peak))
    dur = nframes / float(rate)
    if not (0.15 <= dur <= 0.30):
        fail("%s: duration %.3f s outside 0.15..0.30" % (path, dur))


def main():
    if not os.path.isfile(TOOLS):
        fail("builder not found: %s" % TOOLS)
    make_input()
    try:
        proc = subprocess.run(
            [sys.executable, TOOLS, "--input", IN_DIR, "--output", OUT_DIR],
            capture_output=True, text=True)
        if proc.returncode != 0:
            fail("builder exited %d\nstdout: %s\nstderr: %s"
                 % (proc.returncode, proc.stdout, proc.stderr))

        # pack.json exists and has the right shape
        pj = os.path.join(OUT_DIR, "pack.json")
        if not os.path.isfile(pj):
            fail("missing pack.json in output dir")
        with open(pj, encoding="utf-8") as f:
            pack = json.load(f)
        if pack.get("name") != "testpack_in":
            fail("pack name %r != 'testpack_in'" % pack.get("name"))
        if pack.get("sampleRate") != 48000:
            fail("sampleRate %r != 48000" % pack.get("sampleRate"))
        keys = pack.get("keys", {})
        expected = {"h": 2, "space": 1, "enter": 1}
        if set(keys) != set(expected):
            fail("keys %r != %r" % (sorted(keys), sorted(expected)))
        for k, n in expected.items():
            if len(keys.get(k, [])) != n:
                fail("key %s has %d takes, expected %d"
                     % (k, len(keys.get(k, [])), n))

        # exactly 4 wavs + pack.json
        files = sorted(os.listdir(OUT_DIR))
        wavs = [f for f in files if f.endswith(".wav")]
        if len(wavs) != 4:
            fail("expected 4 wavs, got %d: %r" % (len(wavs), files))
        for fn in wavs:
            check_output_wav(os.path.join(OUT_DIR, fn))

        # idempotency: re-run must succeed and overwrite cleanly
        proc2 = subprocess.run(
            [sys.executable, TOOLS, "--input", IN_DIR, "--output", OUT_DIR],
            capture_output=True, text=True)
        if proc2.returncode != 0:
            fail("re-run exited %d\nstderr: %s" % (proc2.returncode, proc2.stderr))

        print("OK: sample pack builder validated")
    finally:
        shutil.rmtree(IN_DIR, ignore_errors=True)
        shutil.rmtree(OUT_DIR, ignore_errors=True)


if __name__ == "__main__":
    main()
