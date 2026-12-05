#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Validate Typing Text effect proof frames (SPEC section 5).

Coverage metric cov(img) counts pixels whose max channel absolute difference
vs the matching plain_<n>.png reference frame is > 40, i.e. pixels actually
drawn by the filter (robust against any background).
"""
import os
import sys

from PIL import Image

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
OUT = os.path.join(ROOT, "tests", "out", "typing")


def load(name):
    path = os.path.join(OUT, name + ".png")
    if not os.path.isfile(path):
        print("FAIL: missing frame %s" % path)
        sys.exit(1)
    return Image.open(path).convert("RGB")


def cov(img, plain):
    """Count pixels whose max channel abs diff vs the plain reference is > 40."""
    ab = img.tobytes()
    bb = plain.tobytes()
    n = 0
    for i in range(0, len(ab), 3):
        if (max(abs(ab[i] - bb[i]),
                abs(ab[i + 1] - bb[i + 1]),
                abs(ab[i + 2] - bb[i + 2])) > 40):
            n += 1
    return n


def diff(a, b):
    """Mean absolute RGB difference between two same-size images."""
    ab = a.tobytes()
    bb = b.tobytes()
    total = 0
    for x, y in zip(ab, bb):
        total += abs(x - y)
    return total / len(ab)


def diff_count_region(a, plain, frac=0.4, thresh=20):
    """Count pixels differing from `plain` by > thresh inside top-left region."""
    w, h = a.size
    rw, rh = int(w * frac), int(h * frac)
    ap = a.crop((0, 0, rw, rh)).tobytes()
    bp = plain.crop((0, 0, rw, rh)).tobytes()
    n = 0
    for i in range(0, len(ap), 3):
        if (max(abs(ap[i] - bp[i]),
                abs(ap[i + 1] - bp[i + 1]),
                abs(ap[i + 2] - bp[i + 2])) > thresh):
            n += 1
    return n


def main():
    frames = {}
    names = ["ramp_0", "ramp_6", "ramp_12", "ramp_30", "ramp_35",
             "full_18", "style2_18", "style4_18", "cursor0_18",
             "blink_6", "blink_18"]
    plains = {n: load("plain_%d" % n) for n in (6, 18, 30)}
    for name in names:
        frames[name] = load(name)

    # All frames 320x240.
    for name, img in list(frames.items()) + [("plain_%d" % n, p)
                                             for n, p in plains.items()]:
        if img.size != (320, 240):
            print("FAIL: %s size %s != (320, 240)" % (name, img.size))
            sys.exit(1)

    cov_ramp_6 = cov(frames["ramp_6"], plains[6])
    cov_ramp_30 = cov(frames["ramp_30"], plains[30])
    cov_ramp_0 = cov(frames["ramp_0"], plains[6])  # plain_0 not extracted; use nearest
    cov_ramp_12 = cov(frames["ramp_12"], plains[18])
    cov_full_18 = cov(frames["full_18"], plains[18])

    if not (cov_ramp_6 < 0.6 * cov_ramp_30):
        print("FAIL: typing growth cov(ramp_6)=%d !< 0.6*cov(ramp_30)=%.1f"
              % (cov_ramp_6, 0.6 * cov_ramp_30))
        sys.exit(1)
    if not (cov_ramp_30 > 300):
        print("FAIL: typing growth cov(ramp_30)=%d !> 300" % cov_ramp_30)
        sys.exit(1)
    if not (cov_ramp_0 < cov_ramp_12):
        print("FAIL: typing growth cov(ramp_0)=%d !< cov(ramp_12)=%d"
              % (cov_ramp_0, cov_ramp_12))
        sys.exit(1)

    if not (cov_full_18 > 500):
        print("FAIL: full text cov(full_18)=%d !> 500" % cov_full_18)
        sys.exit(1)

    d_style2 = diff(frames["full_18"], frames["style2_18"])
    d_style4 = diff(frames["full_18"], frames["style4_18"])
    if not (d_style2 >= 3.0):
        print("FAIL: style variety d(full_18, style2_18)=%.3f < 3.0" % d_style2)
        sys.exit(1)
    if not (d_style4 >= 3.0):
        print("FAIL: style variety d(full_18, style4_18)=%.3f < 3.0" % d_style4)
        sys.exit(1)

    d_cursor = diff(frames["cursor0_18"], frames["full_18"])
    if not (d_cursor >= 1.0):
        print("FAIL: cursor d(cursor0_18, full_18)=%.3f < 1.0" % d_cursor)
        sys.exit(1)

    d_blink = diff(frames["blink_6"], frames["blink_18"])
    blink_region = diff_count_region(frames["blink_6"], plains[6])
    if not (d_blink >= 0.2 or blink_region > 20):
        print("FAIL: blink d(blink_6, blink_18)=%.3f < 0.2 and "
              "top-left-40%% pixels differing from plain > 20 = %d <= 20"
              % (d_blink, blink_region))
        sys.exit(1)

    print("OK: typing frames validated")


if __name__ == "__main__":
    main()
