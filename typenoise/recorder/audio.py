"""Headless audio engine for the keyboard sample recorder (SPEC 11.1).

Pure stdlib: subprocess capture of raw s16le mono 48 kHz, pre-roll ring
buffer, trigger -> trim/normalize -> WAV. No GTK imports here.
"""
import os
import queue
import struct
import subprocess
import threading
import wave
from collections import deque

DEFAULT_CAPTURE_CMD = "parec --format=s16le --rate=48000 --channels=1 --raw"

RATE = 48000
CHUNK_SAMPLES = 4800          # 100 ms per read chunk (9600 bytes)
PAD_SAMPLES = RATE * 8 // 1000  # 8 ms pad kept by trim_normalize = 384
SILENCE_THRESHOLD = 0.003


def trim_normalize(samples, peak_dbfs):
    """Trim leading/trailing near-silence (|v| < 0.003) keeping an 8 ms pad,
    then peak-normalize to peak_dbfs dBFS. All-silent input: middle 8 ms pad
    or empty list."""
    n = len(samples)
    if n == 0:
        return []
    first = last = -1
    for i, v in enumerate(samples):
        if abs(v) >= SILENCE_THRESHOLD:
            if first < 0:
                first = i
            last = i
    if first < 0:
        # all silent: middle pad, or empty if too short
        if n >= 2 * PAD_SAMPLES:
            mid = n // 2
            return samples[mid - PAD_SAMPLES:mid + PAD_SAMPLES]
        return []
    start = max(0, first - PAD_SAMPLES)
    end = min(n, last + 1 + PAD_SAMPLES)
    out = samples[start:end]
    peak = max(abs(v) for v in out)
    if peak > 0.0:
        gain = (10.0 ** (peak_dbfs / 20.0)) / peak
        out = [v * gain for v in out]
    return out


class RecorderEngine:
    def __init__(self, capture_cmd=None, ring_ms=300, post_ms=400,
                 peak_dbfs=-3.0, device=None):
        self.ring_ms = ring_ms
        self.post_ms = post_ms
        self.peak_dbfs = peak_dbfs
        self._ring_samples = max(CHUNK_SAMPLES, int(ring_ms * RATE / 1000))
        self._post_samples = int(post_ms * RATE / 1000)
        # buffer holds ring + post + margin so the worker never loses pre-roll
        self._buf = deque(maxlen=self._ring_samples + self._post_samples
                          + CHUNK_SAMPLES * 2)
        self._total = 0
        self._lock = threading.Lock()
        self._cond = threading.Condition(self._lock)
        self._stats = {'chunks': 0, 'dropped': 0, 'last_peak': 0.0}
        self._ready = queue.Queue()
        self._proc = None
        self._reader = None
        self._workers = []
        self._running = False
        self._capture_cmd = capture_cmd or os.environ.get(
            'TYPENOISE_RECORDER_CAPTURE_CMD') or DEFAULT_CAPTURE_CMD
        if device:
            self._capture_cmd += ' --device=%s' % device

    # -- lifecycle ---------------------------------------------------------
    def start(self):
        with self._lock:
            if self._running:
                return
            self._proc = subprocess.Popen(
                self._capture_cmd, shell=True,
                stdout=subprocess.PIPE, stderr=subprocess.DEVNULL, bufsize=0)
            self._running = True
            self._reader = threading.Thread(target=self._read_loop,
                                            name='recorder-reader', daemon=True)
            self._reader.start()

    def stop(self):
        with self._lock:
            self._running = False
            self._cond.notify_all()
        proc, self._proc = self._proc, None
        if proc is not None:
            try:
                proc.terminate()
                try:
                    proc.wait(timeout=2)
                except subprocess.TimeoutExpired:
                    proc.kill()
                    proc.wait(timeout=2)
            except Exception:
                pass

    def close(self):
        self.stop()
        reader = self._reader
        self._reader = None
        if reader is not None and reader.is_alive():
            reader.join(timeout=2)
        with self._lock:
            workers, self._workers = self._workers, []
        for w in workers:
            if w.is_alive():
                w.join(timeout=2)

    # -- capture ------------------------------------------------------------
    def _read_loop(self):
        proc = self._proc
        if proc is None or proc.stdout is None:
            return
        want = CHUNK_SAMPLES * 2  # bytes per chunk
        while True:
            with self._lock:
                running = self._running
            if not running:
                break
            data = b''
            try:
                while len(data) < want:
                    piece = proc.stdout.read(want - len(data))
                    if not piece:
                        break
                    data += piece
            except (OSError, ValueError):
                break
            if not data:
                break
            count = len(data) // 2
            samples = [v / 32768.0 for v in struct.unpack('<%dh' % count,
                                                          data[:count * 2])]
            peak = max((abs(v) for v in samples), default=0.0)
            with self._cond:
                new_total = self._total + len(samples)
                overflow = new_total - self._buf.maxlen
                if overflow > 0:
                    self._stats['dropped'] += overflow
                self._buf.extend(samples)
                self._total = new_total
                self._stats['chunks'] += 1
                self._stats['last_peak'] = peak
                self._cond.notify_all()

    # -- recording ----------------------------------------------------------
    def trigger(self):
        """Non-blocking: mark trigger time; a worker collects post_ms more."""
        with self._lock:
            if not self._running or self._proc is None:
                return False
            trig = self._total
            w = threading.Thread(target=self._collect, args=(trig,),
                                 name='recorder-collect', daemon=True)
            self._workers.append(w)
            w.start()
            return True

    def _collect(self, trig_total):
        deadline_samples = trig_total + self._post_samples
        with self._cond:
            while (self._total < deadline_samples and self._running):
                self._cond.wait(timeout=0.1)
            total = self._total
        if not self._running:
            return
        oldest = max(0, total - len(self._buf))
        start = max(oldest, trig_total - self._ring_samples)
        end = min(total, trig_total + self._post_samples)
        with self._lock:
            window = list(self._buf)[start - oldest:end - oldest]
        if not window:
            return
        trimmed = trim_normalize(window, self.peak_dbfs)
        if trimmed:
            self._ready.put(trimmed)

    def save_sample(self, path):
        """Pop one ready buffer and write a 16-bit mono 48 kHz WAV."""
        timeout = (self.post_ms + self.ring_ms) / 1000.0 + 0.5
        try:
            samples = self._ready.get(timeout=timeout)
        except queue.Empty:
            return False
        pcm = struct.pack('<%dh' % len(samples),
                          *(max(-32768, min(32767, int(round(v * 32767))))
                            for v in samples))
        with wave.open(path, 'wb') as w:
            w.setnchannels(1)
            w.setsampwidth(2)
            w.setframerate(RATE)
            w.writeframes(pcm)
        return True

    # -- UI helpers ----------------------------------------------------------
    def level(self):
        with self._lock:
            return min(1.0, self._stats['last_peak'])

    @property
    def stats(self):
        with self._lock:
            return dict(self._stats)
