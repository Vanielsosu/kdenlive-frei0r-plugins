#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""SPEC 8.3: frame assertions for one rendered transition tag.

Usage: python3 tests/check_frames.py <tag> <outdir>

Compares extracted PNG frames (ramp_1..3, a_1..3, b_1..3, low_2, high_2)
by mean absolute RGB difference and pixel stdev. Prints one metric line per
assertion; exits 1 with FAIL lines if any assertion fails.
"""
import os
import sys

from PIL import Image

FAILURES = []


def load(outdir, name):
    path = os.path.join(outdir, name + ".png")
    if not os.path.isfile(path):
        FAILURES.append(f"FAIL {name}: missing {path}")
        return None
    return Image.open(path).convert("RGB")


def diff(a, b):
    """Mean absolute RGB difference between two images."""
    if a is None or b is None:
        return float("nan")
    from PIL import ImageChops
    d = ImageChops.difference(a, b)
    hist = d.histogram()  # 3 channels * 256 bins
    total = sum(i * hist[c * 256 + i] for c in range(3) for i in range(256))
    w, h = a.size
    return total / (w * h * 3)


def stdev(img):
    """Mean per-channel pixel stdev (population)."""
    if img is None:
        return float("nan")
    hist = img.histogram()  # 3 channels * 256 bins
    w, h = img.size
    n = w * h
    total = 0.0
    for c in range(3):
        bins = hist[c * 256:(c + 1) * 256]
        mean = sum(i * bins[i] for i in range(256)) / n
        var = sum((i - mean) ** 2 * bins[i] for i in range(256)) / n
        total += var ** 0.5
    return total / 3


def check(name, value, op, limit):
    ok = (value <= limit) if op == "<=" else (value >= limit)
    line = f"{name}: {value:.3f} {op} {limit} -> {'ok' if ok else 'FAIL'}"
    print(line)
    if not ok:
        FAILURES.append(f"FAIL {name}: {value:.3f} {op} {limit}")


def main():
    if len(sys.argv) != 3:
        print("usage: check_frames.py <tag> <outdir>")
        return 2
    tag, outdir = sys.argv[1], sys.argv[2]

    imgs = {}
    for name in ("ramp_1", "ramp_2", "ramp_3",
                 "consta_1", "consta_2", "consta_3",
                 "constb_1", "constb_2", "constb_3",
                 "low_1", "low_2", "low_3",
                 "high_1", "high_2", "high_3"):
        imgs[name] = load(outdir, name)

    # Size and non-blank checks for every image.
    for name, img in imgs.items():
        if img is None:
            continue
        if img.size != (320, 240):
            FAILURES.append(f"FAIL {name}: size {img.size} != (320, 240)")
            print(f"{name}: size {img.size} != (320, 240) -> FAIL")
        s = stdev(img)
        ok = s > 1.0
        print(f"{name} stdev: {s:.3f} > 1 -> {'ok' if ok else 'FAIL'}")
        if not ok:
            FAILURES.append(f"FAIL {name} stdev: {s:.3f} <= 1")

    # Endpoint checks: ramp start matches A (consta), ramp end matches B (constb).
    check(f"{tag} d(ramp_1,consta_1)", diff(imgs["ramp_1"], imgs["consta_1"]), "<=", 4.0)
    check(f"{tag} d(ramp_3,constb_3)", diff(imgs["ramp_3"], imgs["constb_3"]), "<=", 4.0)

    # Middle frame must differ from both ends.
    check(f"{tag} d(ramp_2,consta_2)", diff(imgs["ramp_2"], imgs["consta_2"]), ">=", 8.0)
    check(f"{tag} d(ramp_2,constb_2)", diff(imgs["ramp_2"], imgs["constb_2"]), ">=", 8.0)

    # Static params wired: low vs high at middle frame.
    check(f"{tag} d(low_2,high_2)", diff(imgs["low_2"], imgs["high_2"]), ">=", 1.0)

    if FAILURES:
        for line in FAILURES:
            print(line)
        return 1
    print(f"check_frames {tag}: all assertions ok")
    return 0


if __name__ == "__main__":
    sys.exit(main())
