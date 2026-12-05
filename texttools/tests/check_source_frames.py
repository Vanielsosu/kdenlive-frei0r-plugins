#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Validate Empty Source generator render frames (SPEC §5)."""
import sys
from pathlib import Path

from PIL import Image

ROOT = Path(__file__).resolve().parent.parent
OUT = ROOT / "tests" / "out" / "source"
FRAMES = (0, 18, 35)


def fail(msg):
    print(f"FAIL: {msg}")
    sys.exit(1)


def mean_rgb(path):
    with Image.open(path) as im:
        if im.size != (320, 240):
            fail(f"{path.name}: expected size 320x240, got {im.size[0]}x{im.size[1]}")
        rgb = im.convert("RGB")
        data = rgb.tobytes()
    n = len(data) // 3
    r = sum(data[0::3]) / n
    g = sum(data[1::3]) / n
    b = sum(data[2::3]) / n
    return (r, g, b)


def close(mean, expected, tol=10):
    return all(abs(m - e) <= tol for m, e in zip(mean, expected))


def main():
    means = {}
    for variant in ("transparent", "solid", "custom", "half"):
        for n in FRAMES:
            path = OUT / f"{variant}_{n}.png"
            if not path.exists():
                fail(f"missing frame {path}")
            means[(variant, n)] = mean_rgb(path)

    for n in FRAMES:
        t = means[("transparent", n)]
        if not close(t, (0, 0, 255)):
            fail(f"transparent_{n}: expected ~(0,0,255), got {tuple(round(v,1) for v in t)}")
        s = means[("solid", n)]
        if not close(s, (255, 0, 0)):
            fail(f"solid_{n}: expected ~(255,0,0), got {tuple(round(v,1) for v in s)}")
        c = means[("custom", n)]
        if not close(c, (51, 136, 204)):
            fail(f"custom_{n}: expected ~(51,136,204), got {tuple(round(v,1) for v in c)}")
        h = means[("half", n)]
        if not (100 <= h[0] <= 155 and h[1] <= 12 and 100 <= h[2] <= 155):
            fail(f"half_{n}: expected R in [100,155], G<=12, B in [100,155], got {tuple(round(v,1) for v in h)}")

    def diff(a, b):
        return sum(abs(x - y) for x, y in zip(a, b)) / 3.0

    if diff(means[("transparent", 18)], means[("solid", 18)]) < 40:
        fail("transparent and solid frames are too similar at frame 18")
    if diff(means[("solid", 18)], means[("custom", 18)]) < 40:
        fail("solid and custom frames are too similar at frame 18")

    print("OK: empty source frames validated")


if __name__ == "__main__":
    main()
