#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Frame assertions for the frei0r.lagsim filter render (tests/out/lag).

Loads {none,drop,jitter,blur}_{1,2,3}.png (frames 0/10/35) plus the full
{name}_all_001.png..036.png sequences and asserts:
  - all frames are 320x240;
  - none:   held pairs (consecutive mean abs diff < 1.0) <= 2;
  - drop:   held pairs >= 22 and d(drop_1,drop_3) >= 5.0 (last frame differs);
  - jitter: held pairs in [1, 34] (renders and holds frames);
  - blur:   res(blur_010) < 0.50 * res(none_010) and d(blur_010,none_010) >= 5.0,
            where res(img) = mean abs RGB diff between img and the image
            downscaled to 1/4 size (bilinear) then upscaled back to 320x240.

Prints each check; final line "OK: lagsim frames validated"; exit 1 on failure.
"""
import os
import sys

from PIL import Image, ImageChops

OUTDIR = os.path.join(os.path.dirname(os.path.abspath(__file__)), "out", "lag")
FAILURES = []


def load(name):
    path = os.path.join(OUTDIR, name + ".png")
    if not os.path.isfile(path):
        FAILURES.append(f"FAIL {name}: missing {path}")
        return None
    return Image.open(path).convert("RGB")


def diff(a, b):
    """Mean absolute RGB difference between two images."""
    if a is None or b is None:
        return float("nan")
    d = ImageChops.difference(a, b)
    hist = d.histogram()  # 3 channels * 256 bins
    total = sum(i * hist[c * 256 + i] for c in range(3) for i in range(256))
    w, h = a.size
    return total / (w * h * 3)


def residual(img):
    """High-frequency residual: mean abs diff vs 1/4-size downscale round-trip."""
    if img is None:
        return float("nan")
    w, h = img.size
    small = img.resize((max(1, w // 4), max(1, h // 4)), Image.BILINEAR)
    back = small.resize((w, h), Image.BILINEAR)
    return diff(img, back)


def check(name, value, op, limit):
    ok = (value < limit) if op == "<" else (value >= limit)
    print(f"{name}: {value:.3f} {op} {limit} -> {'ok' if ok else 'FAIL'}")
    if not ok:
        FAILURES.append(f"FAIL {name}: {value:.3f} {op} {limit}")


def main():
    imgs = {}
    for variant in ("none", "drop", "jitter", "blur"):
        for idx in (1, 2, 3):
            imgs[f"{variant}_{idx}"] = load(f"{variant}_{idx}")

    # Size checks.
    for name, img in imgs.items():
        if img is None:
            continue
        ok = img.size == (320, 240)
        print(f"{name}: size {img.size} == (320, 240) -> {'ok' if ok else 'FAIL'}")
        if not ok:
            FAILURES.append(f"FAIL {name}: size {img.size} != (320, 240)")

    # Held-pair assertions (SPEC 4): consecutive frames with mean abs diff < 1.0.
    def held_pairs(variant):
        count = 0
        for i in range(1, 36):
            a = load(f"{variant}_all_{i:03d}")
            b = load(f"{variant}_all_{i + 1:03d}")
            if diff(a, b) < 1.0:
                count += 1
        return count

    n_none = held_pairs("none")
    ok = n_none <= 2
    print(f"none held pairs: {n_none} <= 2 -> {'ok' if ok else 'FAIL'}")
    if not ok:
        FAILURES.append(f"FAIL none held pairs: {n_none} > 2")

    n_drop = held_pairs("drop")
    ok = n_drop >= 22
    print(f"drop held pairs: {n_drop} >= 22 -> {'ok' if ok else 'FAIL'}")
    if not ok:
        FAILURES.append(f"FAIL drop held pairs: {n_drop} < 22")

    n_jit = held_pairs("jitter")
    ok = 1 <= n_jit <= 34
    print(f"jitter held pairs: {n_jit} in [1, 34] -> {'ok' if ok else 'FAIL'}")
    if not ok:
        FAILURES.append(f"FAIL jitter held pairs: {n_jit} not in [1, 34]")

    # drop last frame differs from the held region (frame 0 vs frame 35).
    check("drop d(drop_1,drop_3)", diff(imgs["drop_1"], imgs["drop_3"]), ">=", 5.0)

    # blur residual vs none at frame 10 (index 2).
    res_blur = residual(imgs["blur_2"])
    res_none = residual(imgs["none_2"])
    ok = res_blur < 0.50 * res_none
    print(f"blur residual: {res_blur:.3f} < 0.50 * {res_none:.3f} -> {'ok' if ok else 'FAIL'}")
    if not ok:
        FAILURES.append(f"FAIL blur residual: {res_blur:.3f} >= 0.50 * {res_none:.3f}")
    check("blur d(blur_2,none_2)", diff(imgs["blur_2"], imgs["none_2"]), ">=", 5.0)

    if FAILURES:
        for line in FAILURES:
            print(line)
        return 1
    print("OK: lagsim frames validated")
    return 0


if __name__ == "__main__":
    sys.exit(main())
