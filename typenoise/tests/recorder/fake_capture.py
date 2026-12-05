#!/usr/bin/env python3
"""Deterministic fake capture backend for recorder tests.

Writes raw s16le mono 48000 Hz to stdout forever, in 10 ms chunks:
a 1 kHz decaying click burst (8 ms, peak 12000) followed by silence,
repeating every --interval-ms (default 20). Works as a subprocess and
exits cleanly on SIGTERM (default handler).
"""
import argparse
import math
import signal
import struct
import sys
import time

RATE = 48000
CHUNK_MS = 10
CHUNK_SAMPLES = RATE * CHUNK_MS // 1000  # 480 samples / 960 bytes
BURST_MS = 8
BURST_PEAK = 12000


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--interval-ms', type=float, default=20.0)
    ap.add_argument('--freq', type=float, default=1000.0)
    args = ap.parse_args()

    signal.signal(signal.SIGTERM, lambda *_: sys.exit(0))

    interval_samples = max(1, int(round(args.interval_ms * RATE / 1000.0)))
    burst_samples = int(round(BURST_MS * RATE / 1000.0))
    tau = 0.002  # decay time constant, seconds

    out = sys.stdout.buffer
    g = 0  # global sample index
    while True:
        buf = bytearray()
        for _ in range(CHUNK_SAMPLES):
            pos = g % interval_samples
            if pos < burst_samples:
                t = pos / RATE
                amp = BURST_PEAK * math.exp(-t / tau)
                v = int(amp * math.sin(2.0 * math.pi * args.freq * t))
                v = max(-32768, min(32767, v))
            else:
                v = 0
            buf += struct.pack('<h', v)
            g += 1
        out.write(buf)
        out.flush()
        time.sleep(CHUNK_MS / 1000.0)  # real-time pacing (~96 KB/s)


if __name__ == '__main__':
    main()
