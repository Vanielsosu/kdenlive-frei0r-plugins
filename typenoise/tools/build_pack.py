#!/usr/bin/env python3
"""build_pack.py — sample-pack builder for the Typing Sound generator.

Reads raw keyboard recordings (WAV) from an input directory, normalizes them
(mono downmix, resample, silence trim, peak normalize) and writes a pack
directory consumable by the typenoise MLT producer:

    <output>/pack.json
    <output>/<key>_<i>.wav   (16-bit PCM mono at --rate)

Python 3 stdlib only. See samples/README.md for the recording guide.
"""

import argparse
import json
import math
import os
import struct
import sys
import wave

SPECIAL_KEYS = {"space", "enter", "backspace", "keyup"}
SILENCE_THRESHOLD = 0.002   # |v| below this counts as silence
SILENCE_MARGIN_S = 0.01     # only trim silence runs longer than this


def warn(msg):
    print("WARNING: %s" % msg, file=sys.stderr)


def die(msg):
    print("ERROR: %s" % msg, file=sys.stderr)
    sys.exit(1)


# ---------------------------------------------------------------- filename grammar

def parse_stem(stem):
    """Return (key, take) or None if the stem is not a valid sample name.

    Grammar: <key> | <key>_<take> | <key>-<take>.
    key must be a single letter/digit or one of the special keys.
    """
    for sep in ("_", "-"):
        if sep in stem:
            key, _, take = stem.partition(sep)
            break
    else:
        key, take = stem, None
    key = key.lower()
    if len(key) == 1 and (key.isalnum()):
        return key, take
    if key in SPECIAL_KEYS:
        return key, take
    return None


# ---------------------------------------------------------------- WAV reading

def read_wav_mono_float(path):
    """Read a WAV file, downmix to mono, convert to float [-1, 1].

    Supports 8/16/24/32-bit PCM and 32-bit float; any channel count.
    Returns list of floats (may be empty).
    """
    with wave.open(path, "rb") as w:
        nch = w.getnchannels()
        sampwidth = w.getsampwidth()
        rate = w.getframerate()
        nframes = w.getnframes()
        raw = w.readframes(nframes)

    if nframes == 0 or nch == 0:
        return [], rate

    if sampwidth == 3:
        # 24-bit: unpack little-endian 3-byte samples
        samples = []
        for i in range(0, len(raw), 3):
            b = raw[i:i + 3]
            if len(b) < 3:
                break
            v = b[0] | (b[1] << 8) | (b[2] << 16)
            if v & 0x800000:
                v -= 0x1000000
            samples.append(v / 8388608.0)
    elif sampwidth == 1:
        samples = [(b - 128) / 128.0 for b in raw]
    elif sampwidth == 2:
        samples = [s / 32768.0 for s in struct.unpack("<%dh" % (len(raw) // 2), raw)]
    elif sampwidth == 4:
        # try float32 first, fall back to int32
        ints = struct.unpack("<%di" % (len(raw) // 4), raw)
        floats = struct.unpack("<%df" % (len(raw) // 4), raw)
        if all(math.isfinite(f) and -1.5 <= f <= 1.5 for f in floats):
            samples = list(floats)
        else:
            samples = [s / 2147483648.0 for s in ints]
    else:
        raise ValueError("unsupported sample width %d bytes" % sampwidth)

    # downmix to mono by averaging channels
    if nch > 1:
        mono = []
        for i in range(0, len(samples) - nch + 1, nch):
            mono.append(sum(samples[i:i + nch]) / nch)
        samples = mono
    return samples, rate


def resample_linear(samples, src_rate, dst_rate):
    """Linear-interpolation resample. Guards zero rate and empty input."""
    if not samples or src_rate <= 0 or dst_rate <= 0:
        return []
    if src_rate == dst_rate:
        return list(samples)
    n_out = int(round(len(samples) * dst_rate / src_rate))
    if n_out <= 0:
        return []
    ratio = src_rate / dst_rate
    out = []
    for i in range(n_out):
        pos = i * ratio
        i0 = int(pos)
        frac = pos - i0
        if i0 + 1 < len(samples):
            out.append(samples[i0] * (1.0 - frac) + samples[i0 + 1] * frac)
        else:
            out.append(samples[min(i0, len(samples) - 1)])
    return out


def trim_silence(samples, rate):
    """Trim leading/trailing silence runs longer than SILENCE_MARGIN_S."""
    if not samples or rate <= 0:
        return samples
    margin = int(SILENCE_MARGIN_S * rate)

    def is_silent(i):
        return abs(samples[i]) < SILENCE_THRESHOLD

    start = 0
    n = len(samples)
    # leading
    i = 0
    while i < n and is_silent(i):
        i += 1
    if i - 0 > margin:
        start = i
    # trailing
    j = n - 1
    while j >= 0 and is_silent(j):
        j -= 1
    if (n - 1) - j > margin:
        end = j + 1
    else:
        end = n
    if end <= start:
        return samples
    return samples[start:end]


def normalize(samples, peak_dbfs):
    """Scale so peak == 10^(peak_dbfs/20). Returns (samples, was_all_zero)."""
    if not samples:
        return samples, True
    peak = max(abs(v) for v in samples)
    if peak <= 0.0:
        return samples, True
    target = 10.0 ** (peak_dbfs / 20.0)
    gain = target / peak
    return [v * gain for v in samples], False


def float_to_s16(samples):
    out = bytearray()
    for v in samples:
        if v > 1.0:
            v = 1.0
        elif v < -1.0:
            v = -1.0
        out += struct.pack("<h", int(round(v * 32767.0)))
    return bytes(out)


# ---------------------------------------------------------------- main

def build(input_dir, output_dir, name, peak_dbfs, rate):
    if not os.path.isdir(input_dir):
        die("input directory not found: %s" % input_dir)
    if rate <= 0:
        die("invalid sample rate: %d" % rate)

    # scan for *.wav (case-insensitive)
    try:
        entries = sorted(os.listdir(input_dir))
    except OSError as e:
        die("cannot list input directory: %s" % e)

    groups = {}   # key -> list of (sort_key, path)
    skipped = []
    for fn in entries:
        stem, ext = os.path.splitext(fn)
        if ext.lower() != ".wav":
            continue
        parsed = parse_stem(stem)
        if parsed is None:
            skipped.append(fn)
            continue
        key, take = parsed
        groups.setdefault(key, []).append((take if take is not None else "", fn))

    if skipped:
        warn("ignored %d file(s) with unrecognized names: %s"
             % (len(skipped), ", ".join(skipped)))
    if not groups:
        die("no valid *.wav samples found in %s" % input_dir)

    os.makedirs(output_dir, exist_ok=True)

    keys_out = {}
    total_files = 0
    total_duration = 0.0
    all_zero = []

    for key in sorted(groups):
        takes = sorted(groups[key], key=lambda t: (t[0], t[1]))
        written = []
        for i, (_take, fn) in enumerate(takes):
            src = os.path.join(input_dir, fn)
            try:
                samples, src_rate = read_wav_mono_float(src)
            except Exception as e:
                warn("skipping unreadable file %s: %s" % (fn, e))
                continue
            if not samples:
                warn("skipping empty file %s" % fn)
                continue
            samples = resample_linear(samples, src_rate, rate)
            if not samples:
                warn("skipping %s after resample (empty)" % fn)
                continue
            samples = trim_silence(samples, rate)
            samples, zero = normalize(samples, peak_dbfs)
            if zero:
                all_zero.append(fn)
                warn("skipping all-zero file %s" % fn)
                continue
            out_name = "%s_%d.wav" % (key, i)
            out_path = os.path.join(output_dir, out_name)
            with wave.open(out_path, "wb") as w:
                w.setnchannels(1)
                w.setsampwidth(2)
                w.setframerate(rate)
                w.writeframes(float_to_s16(samples))
            written.append(out_name)
            total_files += 1
            total_duration += len(samples) / float(rate)
        if written:
            keys_out[key] = written

    if not keys_out:
        die("no samples were written (all files skipped)")

    pack = {
        "name": name if name else os.path.basename(os.path.abspath(input_dir)),
        "sampleRate": rate,
        "keys": {k: keys_out[k] for k in sorted(keys_out)},
    }
    with open(os.path.join(output_dir, "pack.json"), "w", encoding="utf-8") as f:
        json.dump(pack, f, indent=2, ensure_ascii=False)
        f.write("\n")

    # summary
    for key in sorted(keys_out):
        print("%s: %d take(s)" % (key, len(keys_out[key])))
    print("total files: %d" % total_files)
    print("total duration: %.2f s" % total_duration)
    print("pack written to: %s" % output_dir)


def main():
    ap = argparse.ArgumentParser(
        description="Build a Typing Sound sample pack from raw keyboard recordings.")
    ap.add_argument("--input", default="samples",
                    help="directory with raw *.wav recordings (default: samples)")
    ap.add_argument("--output", required=True,
                    help="output pack directory (created if missing)")
    ap.add_argument("--name", default=None,
                    help='display name for the pack (default: input dir basename)')
    ap.add_argument("--peak", type=float, default=-3.0,
                    help="normalization peak in dBFS (default: -3.0)")
    ap.add_argument("--rate", type=int, default=48000,
                    help="output sample rate in Hz (default: 48000)")
    args = ap.parse_args()
    build(args.input, args.output, args.name, args.peak, args.rate)


if __name__ == "__main__":
    main()
