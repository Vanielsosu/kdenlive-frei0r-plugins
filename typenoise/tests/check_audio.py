#!/usr/bin/env python3
"""check_audio.py — validate rendered typenoise WAV variants.

Usage: python3 tests/check_audio.py <dir-with-a.wav..f.wav>
Stdlib only (wave, struct, hashlib, os, sys). Prints per-file metrics, then
asserts the SPEC §7 audio contract. Exits 1 with "FAIL: detail" on violation.
"""

import hashlib
import os
import struct
import sys
import wave


def read_wav_mono(path):
    """Return (rate, channels, nframes, mono_samples_as_int16_list)."""
    with wave.open(path, "rb") as w:
        rate = w.getframerate()
        nch = w.getnchannels()
        sw = w.getsampwidth()
        nframes = w.getnframes()
        raw = w.readframes(nframes)
    if sw != 2:
        raise ValueError("%s: expected 16-bit PCM, got %d bytes/sample" % (path, sw))
    vals = list(struct.unpack("<%dh" % (len(raw) // 2), raw))
    if nch > 1:
        mono = [sum(vals[i:i + nch]) // nch for i in range(0, len(vals) - nch + 1, nch)]
    else:
        mono = vals
    return rate, nch, nframes, mono


def metrics(path):
    rate, nch, nframes, mono = read_wav_mono(path)
    peak = max((abs(v) for v in mono), default=0)
    thr = max(64, int(0.02 * peak))
    onsets = 0
    for i, v in enumerate(mono):
        if abs(v) < thr:
            continue
        lo = max(0, i - 300)
        if all(abs(x) < thr for x in mono[lo:i]):
            onsets += 1
    with open(path, "rb") as f:
        md5 = hashlib.md5(f.read()).hexdigest()
    return {
        "rate": rate,
        "channels": nch,
        "frames": nframes,
        "duration": nframes / float(rate) if rate else 0.0,
        "peak": peak,
        "onsets": onsets,
        "md5": md5,
    }


def main():
    if len(sys.argv) != 2:
        print("FAIL: usage: check_audio.py <dir>")
        return 1
    d = sys.argv[1]
    names = ["a", "b", "c", "d", "e", "f"]

    # all files exist and are valid 48 kHz, 1-2 channel WAVs
    m = {}
    for name in names:
        path = os.path.join(d, name + ".wav")
        if not os.path.isfile(path):
            print("FAIL: missing %s" % path)
            return 1
        try:
            m[name] = metrics(path)
        except Exception as exc:  # unreadable/corrupt WAV
            print("FAIL: cannot read %s: %s" % (path, exc))
            return 1
        if m[name]["rate"] != 48000:
            print("FAIL: %s.wav rate is %d, expected 48000" % (name, m[name]["rate"]))
            return 1
        if m[name]["channels"] not in (1, 2):
            print("FAIL: %s.wav has %d channels, expected 1 or 2" % (name, m[name]["channels"]))
            return 1

    for name in names:
        x = m[name]
        print("%s.wav: frames=%d duration=%.3fs peak=%d onsets=%d md5=%s"
              % (name, x["frames"], x["duration"], x["peak"], x["onsets"], x["md5"]))

    a, b, c, dd, e, f = (m[n] for n in names)

    def check(cond, detail):
        if not cond:
            print("FAIL: %s" % detail)
            sys.exit(1)

    # a: "Hi there", 48 frames @24fps -> ~7-8 clicks
    check(7 <= a["onsets"] <= 9, "a: onsets=%d not in [7,9]" % a["onsets"])
    check(a["peak"] >= 1000, "a: peak=%d < 1000" % a["peak"])
    check(a["peak"] <= 32767, "a: peak=%d > 32767" % a["peak"])
    check(1.9 <= a["duration"] <= 2.1, "a: duration=%.3f not in [1.9,2.1]" % a["duration"])

    # b: empty text -> near silence
    check(b["onsets"] == 0, "b: onsets=%d, expected 0" % b["onsets"])
    check(b["peak"] <= 64, "b: peak=%d > 64 (not silent)" % b["peak"])

    # c: long text, terminal style
    check(40 <= c["onsets"] <= 140, "c: onsets=%d not in [40,140]" % c["onsets"])
    check(4.8 <= c["duration"] <= 5.2, "c: duration=%.3f not in [4.8,5.2]" % c["duration"])

    # d: sample pack actually used -> different audio from synth a
    check(7 <= dd["onsets"] <= 9, "d: onsets=%d not in [7,9]" % dd["onsets"])
    check(dd["peak"] >= 500, "d: peak=%d < 500" % dd["peak"])
    check(dd["md5"] != a["md5"], "d: md5 equals a (pack audio not used)")

    # e: cursor ticks add extra onsets over a
    check(e["onsets"] >= a["onsets"] + 1, "e: onsets=%d not > a onsets=%d" % (e["onsets"], a["onsets"]))
    check(e["peak"] >= 500, "e: peak=%d < 500" % e["peak"])

    # f: bad pack path -> silent synth fallback, close to a
    check(7 <= f["onsets"] <= 9, "f: onsets=%d not in [7,9]" % f["onsets"])
    check(f["md5"] != dd["md5"], "f: md5 equals d (fallback did not happen)")
    check(f["peak"] <= 1.05 * a["peak"], "f: peak=%d exceeds 1.05x of a peak=%d" % (f["peak"], a["peak"]))

    print("OK: audio metrics validated")
    return 0


if __name__ == "__main__":
    sys.exit(main())
