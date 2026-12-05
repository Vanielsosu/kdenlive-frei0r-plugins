#!/usr/bin/env python3
"""typing_sound.py — companion WAV generator for the Typing Text frei0r effect.

The frei0r API is video-only, so the Typing Text filter cannot emit audio.
This standalone tool synthesizes a typing-sound WAV whose click timing matches
the effect's character-reveal model exactly:

    progress   = clamp((f - start_frame) / max(1, end_frame - start_frame), 0, 1)
    n_visible  = floor(progress * chars + 0.5)
    click at frame f whenever n_visible(f) > n_visible(f-1), at t = f / fps

Output: RIFF/WAVE, mono, 16-bit PCM, peak normalized to --volume.
Stdlib only.
"""

import argparse
import math
import os
import random
import struct
import sys
import wave

STYLE_NAMES = ["clean", "typewriter", "terminal", "handwriting", "comic"]


def clamp(v, lo, hi):
    return max(lo, min(hi, v))


def n_visible(frame, start_frame, end_frame, chars):
    progress = clamp((frame - start_frame) / float(max(1, end_frame - start_frame)), 0.0, 1.0)
    return int(math.floor(progress * chars + 0.5))


def click_frames(start_frame, end_frame, chars):
    """Frames where the visible character count increases (Typing Text timing model)."""
    frames = []
    prev = 0  # n_visible(start_frame - 1) == 0 by definition
    for f in range(start_frame, end_frame + 1):
        n = n_visible(f, start_frame, end_frame, chars)
        if n > prev:
            frames.append(f)
        prev = n
    return frames


def synth_transient(style, rate, rng):
    """Return a list of float samples (-1..1) for one click of the given style."""
    out = []
    if style == 0:  # clean: band-limited-ish noise click
        decay, gain = 0.012, 0.9
        dur = clamp(2.0 * decay, 0.006, 0.025)
        n = int(dur * rate)
        for i in range(n):
            t = i / rate
            out.append(rng.uniform(-1.0, 1.0) * math.exp(-t / decay) * gain)
    elif style == 1:  # typewriter: sharp noise + 180 Hz sine thump
        n_decay, n_gain = 0.006, 0.7
        t_decay, t_gain = 0.03, 0.6
        n_dur = clamp(2.0 * n_decay, 0.006, 0.025)
        t_dur = clamp(2.0 * t_decay, 0.006, 0.025)
        n_n = int(n_dur * rate)
        n_t = int(t_dur * rate)
        total = max(n_n, n_t)
        for i in range(total):
            t = i / rate
            v = 0.0
            if i < n_n:
                v += rng.uniform(-1.0, 1.0) * math.exp(-t / n_decay) * n_gain
            if i < n_t:
                v += math.sin(2.0 * math.pi * 180.0 * t) * math.exp(-t / t_decay) * t_gain
            out.append(v)
    elif style == 2:  # terminal: 1000 Hz sine beep
        decay, gain = 0.02, 0.8
        dur = clamp(2.0 * decay, 0.006, 0.025)
        n = int(dur * rate)
        for i in range(n):
            t = i / rate
            out.append(math.sin(2.0 * math.pi * 1000.0 * t) * math.exp(-t / decay) * gain)
    elif style == 3:  # handwriting: high-passed (differenced) noise scratch
        decay, gain = 0.02, 0.35
        dur = clamp(2.0 * decay, 0.006, 0.025)
        n = int(dur * rate)
        noise = [rng.uniform(-1.0, 1.0) for _ in range(n + 1)]
        for i in range(n):
            t = i / rate
            out.append((noise[i + 1] - noise[i]) * math.exp(-t / decay) * gain)
    else:  # style 4 comic: upward chirp 400 -> 1200 Hz over 0.03 s
        decay, gain = 0.025, 0.8
        dur = clamp(2.0 * decay, 0.006, 0.025)
        chirp_span = 0.03
        f0, f1 = 400.0, 1200.0
        n = int(dur * rate)
        for i in range(n):
            t = i / rate
            # instantaneous frequency ramps linearly; phase is its integral
            phase = 2.0 * math.pi * (f0 * t + (f1 - f0) * t * t / (2.0 * chirp_span))
            out.append(math.sin(phase) * math.exp(-t / decay) * gain)
    # 1 ms linear fade-out so truncating the transient never clicks
    fade = min(len(out), int(0.001 * rate))
    for i in range(fade):
        out[len(out) - fade + i] *= i / float(fade)
    return out


def main(argv=None):
    p = argparse.ArgumentParser(description="Generate a typing-sound WAV companion for the Typing Text effect.")
    p.add_argument("--text", help="text to type (UTF-8 codepoints counted)")
    p.add_argument("--chars", type=int, help="number of characters (alternative to --text)")
    p.add_argument("--fps", type=int, default=25)
    p.add_argument("--start-frame", type=int, default=0)
    p.add_argument("--end-frame", type=int, default=60)
    p.add_argument("--style", type=int, default=0, help="0 clean, 1 typewriter, 2 terminal, 3 handwriting, 4 comic")
    p.add_argument("--volume", type=float, default=0.5, help="final peak level, 0..1")
    p.add_argument("--sample-rate", type=int, default=48000)
    p.add_argument("-o", "--output", help="output WAV path")
    p.add_argument("--list-styles", action="store_true", help="print the five style names and exit")
    args = p.parse_args(argv)

    if args.list_styles:
        for i, name in enumerate(STYLE_NAMES):
            print("%d %s" % (i, name))
        return 0

    # --- validation ---
    if (args.text is not None) == (args.chars is not None):
        p.error("provide exactly one of --text or --chars")
    chars = len(args.text) if args.text is not None else args.chars
    if chars < 1:
        p.error("character count must be >= 1")
    if args.end_frame <= args.start_frame:
        p.error("--end-frame must be greater than --start-frame")
    if args.fps <= 0:
        p.error("--fps must be > 0")
    if not (0 <= args.style <= 4):
        p.error("--style must be in 0..4")
    if not (0.0 <= args.volume <= 1.0):
        p.error("--volume must be in [0, 1]")
    if args.sample_rate <= 0:
        p.error("--sample-rate must be > 0")
    if not args.output:
        p.error("-o/--output is required")

    out_dir = os.path.dirname(os.path.abspath(args.output))
    if out_dir and not os.path.isdir(out_dir):
        os.makedirs(out_dir, exist_ok=True)

    # --- timing model (identical to Typing Text) ---
    rate = args.sample_rate
    duration = args.end_frame / float(args.fps) + 0.25
    n_samples = int(round(duration * rate))
    frames = click_frames(args.start_frame, args.end_frame, chars)

    rng = random.Random()
    buf = [0.0] * n_samples
    for f in frames:
        t0 = f / float(args.fps)
        offset = int(t0 * rate)
        if offset >= n_samples:
            continue
        transient = synth_transient(args.style, rate, rng)
        end = min(offset + len(transient), n_samples)
        for i in range(offset, end):
            buf[i] += transient[i - offset]

    # --- normalize peak to --volume (no clipping) ---
    peak = max((abs(v) for v in buf), default=0.0)
    if peak > 0.0:
        scale = args.volume / peak
        buf = [v * scale for v in buf]

    ints = []
    for v in buf:
        s = int(round(v * 32767.0))
        ints.append(max(-32768, min(32767, s)))

    data = struct.pack("<%dh" % len(ints), *ints)
    with wave.open(args.output, "wb") as w:
        w.setnchannels(1)
        w.setsampwidth(2)
        w.setframerate(rate)
        w.writeframes(data)

    print("typing_sound.py: wrote %s (%.2f s, %d Hz, %d clicks, style %s)"
          % (args.output, duration, rate, len(frames), STYLE_NAMES[args.style]))
    return 0


if __name__ == "__main__":
    sys.exit(main())
