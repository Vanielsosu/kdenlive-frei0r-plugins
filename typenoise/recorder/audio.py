"""Headless audio engine for the keyboard sample recorder (SPEC 11.1).

Pure stdlib: subprocess capture of raw s16le mono 48 kHz, pre-roll ring
buffer, trigger -> trim/normalize -> WAV. No GTK imports here.
"""
import math
import os
import queue
import struct
import subprocess
import threading
import wave
from collections import deque

try:
    import numpy as _np
except Exception:  # numpy is OPTIONAL; pure-Python fallback below (SPEC 11.8)
    _np = None

DEFAULT_CAPTURE_CMD = "parec --format=s16le --rate=48000 --channels=1 --raw"

RATE = 48000
CHUNK_SAMPLES = 4800          # 100 ms per read chunk (9600 bytes)


def _fft(x, inverse=False):
    """Radix-2 complex FFT (pure-Python fallback when numpy is absent).

    x: list of complex. Returns a new list of complex, in-place order
    (bit-reversal free Cooley-Tukey). inverse=True applies 1/n scaling and
    the conjugate twiddle factors. Length must be a power of two.
    """
    n = len(x)
    if n & (n - 1):
        raise ValueError('radix-2 FFT requires power-of-two length')
    w = [complex(v) for v in x]
    # bit-reversal permutation
    j = 0
    for i in range(1, n):
        bit = n >> 1
        while j & bit:
            j ^= bit
            bit >>= 1
        j |= bit
        if i < j:
            w[i], w[j] = w[j], w[i]
    sign = -1.0 if inverse else 1.0
    length = 2
    while length <= n:
        ang = sign * 2.0 * math.pi / length
        wlen = complex(math.cos(ang), math.sin(ang))
        half = length >> 1
        for i in range(0, n, length):
            cur = 1.0 + 0.0j
            for k in range(half):
                u = w[i + k]
                v = w[i + k + half] * cur
                w[i + k] = u + v
                w[i + k + half] = u - v
                cur *= wlen
        length <<= 1
    if inverse:
        inv_n = 1.0 / n
        w = [v * inv_n for v in w]
    return w


def _frame_spectrum(seg, hann):
    """rfft of (seg*hann) -> (magnitudes, phases) lists; numpy or fallback."""
    win = [seg[i] * hann[i] for i in range(len(seg))]
    if _np is not None:
        spec = _np.fft.rfft(_np.asarray(win))
        mag = _np.abs(spec).tolist()
        phase = _np.angle(spec).tolist()
        return mag, phase
    full = _fft(win)
    half = len(full) // 2 + 1
    mag = [abs(v) for v in full[:half]]
    phase = [math.atan2(v.imag, v.real) for v in full[:half]]
    return mag, phase


def _iframe_spectrum(mag, phase, n):
    """Inverse of _frame_spectrum: real time-domain frame of length n."""
    half = len(mag)
    if _np is not None:
        spec = _np.zeros(half, dtype=_np.complex128)
        for k in range(half):
            spec[k] = mag[k] * complex(math.cos(phase[k]), math.sin(phase[k]))
        return _np.fft.irfft(spec, n=n).tolist()
    full = [0j] * n
    for k in range(half):
        a = mag[k] * math.cos(phase[k])
        b = mag[k] * math.sin(phase[k])
        full[k] = complex(a, b)
        if 0 < k < half - 1:
            full[n - k] = complex(a, -b)
    out = _fft(full, inverse=True)
    return [v.real for v in out[:n]]


def spectral_denoise(samples, rate=RATE, reduction_db=12.0, frame=1024,
                     hop=256, percentile=20.0, smooth=0.5):
    """Spectral-subtraction noise cleanup (SPEC 11.8). Returns (out, stats).

    Hann-windowed STFT (frame/hop samples); per-bin noise profile = the
    `percentile`-th percentile of magnitudes across frames; per frame/bin
    gain g = clip(1 - noise*2.0/max(mag, 1e-9), floor, 1) with
    floor = 10**(-reduction_db/20); gains smoothed in time (EMA `smooth`)
    and across 3 neighbouring bins (0.25/0.5/0.25); overlap-add with Hann
    analysis+synthesis windows and window-power normalization. Output length
    equals input length; no clipping is applied here.

    stats: denoise_db (average applied attenuation in dB over frames where
    the gate was applied) and denoise_reduction_db (RMS reduction of the
    quietest 100 ms segment before/after, dB). reduction_db <= 0 ->
    pass-through copy with zero stats.
    """
    n = len(samples)
    zero_stats = {'denoise_db': 0.0, 'denoise_reduction_db': 0.0}
    if n == 0:
        return [], dict(zero_stats)
    if reduction_db <= 0:
        return list(samples), zero_stats

    hann = [0.5 - 0.5 * math.cos(2.0 * math.pi * i / frame)
            for i in range(frame)]
    # Zero-pad head and tail so every real sample sits where the Hann
    # window-power sum is well-conditioned (fixes head amplification:
    # without padding, wsum near sample 0 is ~0 while the residual is not).
    pad_start = frame
    pad_end = frame + hop
    padded = [0.0] * pad_start + list(samples) + [0.0] * pad_end
    n_pad = len(padded)
    # tile the padded signal with frames of `hop` samples; the last frame
    # must end at or before n_pad so every segment has full length `frame`
    n_frames = max(1, int(math.floor((n_pad - frame) / float(hop))) + 1)

    # -- analysis ----------------------------------------------------------
    mags = []
    phases = []
    for f in range(n_frames):
        seg = padded[f * hop:f * hop + frame]
        mag, phase = _frame_spectrum(seg, hann)
        mags.append(mag)
        phases.append(phase)
    n_bins = len(mags[0])

    # noise profile: percentile of magnitudes across frames, per bin
    idx = int(percentile / 100.0 * (n_frames - 1))
    if idx > n_frames - 1:
        idx = n_frames - 1
    noise = [0.0] * n_bins
    for k in range(n_bins):
        col = sorted(mags[f][k] for f in range(n_frames))
        noise[k] = col[idx]

    # -- gains -------------------------------------------------------------
    floor = 10.0 ** (-reduction_db / 20.0)
    gains = []
    atten_sum = 0.0
    atten_cnt = 0
    for f in range(n_frames):
        row = mags[f]
        g = [0.0] * n_bins
        for k in range(n_bins):
            v = 1.0 - (noise[k] * 2.0) / max(row[k], 1e-9)
            if v < floor:
                v = floor
            elif v > 1.0:
                v = 1.0
            g[k] = v
            if v < 0.999:
                atten_sum += -20.0 * math.log10(v)
                atten_cnt += 1
        gains.append(g)

    # EMA smoothing over time
    if smooth > 0.0 and n_frames > 1:
        for f in range(1, n_frames):
            prev = gains[f - 1]
            cur = gains[f]
            gains[f] = [smooth * prev[k] + (1.0 - smooth) * cur[k]
                        for k in range(n_bins)]

    # 3-bin smoothing across frequency (0.25/0.5/0.25, edge-replicated)
    for f in range(n_frames):
        g = gains[f]
        sm = [0.0] * n_bins
        for k in range(n_bins):
            a = g[k - 1] if k > 0 else g[0]
            b = g[k + 1] if k < n_bins - 1 else g[n_bins - 1]
            sm[k] = 0.25 * a + 0.5 * g[k] + 0.25 * b
        gains[f] = sm

    # -- synthesis (overlap-add with window-power normalization) -----------
    acc = [0.0] * n_pad
    wsum = [0.0] * n_pad
    for f in range(n_frames):
        g = gains[f]
        mag = [mags[f][k] * g[k] for k in range(n_bins)]
        frame_out = _iframe_spectrum(mag, phases[f], frame)
        base = f * hop
        for i in range(frame):
            acc[base + i] += frame_out[i] * hann[i]
            wsum[base + i] += hann[i] * hann[i]
    out_full = [acc[i] / wsum[i] if wsum[i] > 1e-9 else 0.0
                for i in range(n_pad)]
    # crop away the zero padding: returned length == len(samples)
    out = out_full[pad_start:pad_start + n]

    # -- stats --------------------------------------------------------------
    denoise_db = atten_sum / atten_cnt if atten_cnt else 0.0

    quiet_ms = max(1, int(rate * 0.1))
    best_i = 0
    best_rms = None
    for i in range(0, n - quiet_ms + 1, quiet_ms):
        chunk = samples[i:i + quiet_ms]
        rms = math.sqrt(sum(v * v for v in chunk) / len(chunk))
        if best_rms is None or rms < best_rms:
            best_rms = rms
            best_i = i
    seg_in = samples[best_i:best_i + quiet_ms]
    seg_out = out[best_i:best_i + quiet_ms]
    rms_in = math.sqrt(sum(v * v for v in seg_in) / len(seg_in))
    rms_out = math.sqrt(sum(v * v for v in seg_out) / len(seg_out))
    if rms_in > 0 and rms_out > 0:
        reduction = 20.0 * math.log10(rms_in / rms_out)
        if reduction < 0.0:
            reduction = 0.0
    else:
        reduction = 0.0

    stats = {'denoise_db': denoise_db, 'denoise_reduction_db': reduction}
    return out, stats


def highpass(samples, cutoff_hz, rate=RATE):
    """Butterworth high-pass biquad (RBJ cookbook, Q=1/sqrt(2)).

    Direct Form I, forward only. The 2nd-order section is applied twice
    (cascaded -> 4th order) so stopband rejection meets the SPEC 11.5 test
    contract (60 Hz hum attenuated below 0.1 while the passband stays ~unity).
    Returns a new list of samples.
    """
    n = len(samples)
    if n == 0 or cutoff_hz <= 0:
        return list(samples)
    w0 = 2.0 * math.pi * cutoff_hz / rate
    q = 1.0 / math.sqrt(2.0)
    alpha = math.sin(w0) / (2.0 * q)
    cos_w0 = math.cos(w0)
    b0 = (1.0 + cos_w0) / 2.0
    b1 = -(1.0 + cos_w0)
    b2 = (1.0 + cos_w0) / 2.0
    a0 = 1.0 + alpha
    a1 = -2.0 * cos_w0
    a2 = 1.0 - alpha
    # normalize coefficients by a0
    b0, b1, b2 = b0 / a0, b1 / a0, b2 / a0
    a1, a2 = a1 / a0, a2 / a0

    def _pass(src):
        out = [0.0] * n
        x1 = x2 = y1 = y2 = 0.0
        for i in range(n):
            x0 = src[i]
            y0 = b0 * x0 + b1 * x1 + b2 * x2 - a1 * y1 - a2 * y2
            out[i] = y0
            x2, x1 = x1, x0
            y2, y1 = y1, y0
        return out

    return _pass(_pass(samples))


def process_window(samples, peak_dbfs=-3.0, pre_ms=15, tail_ms=250,
                   min_ms=200, threshold_ratio=0.02, threshold_floor=0.0005,
                   highpass_hz=100.0, gate_db=10.0, max_boost_db=18.0,
                   final_gain_db=0.0, denoise_db=12.0):
    """Full noise-handling pipeline (SPEC 11.5 + 11.8). Returns (out, stats).

    1. empty input -> ([], zeroed stats).
    2. high-pass at highpass_hz (0 disables).
    2b. spectral denoise (SPEC 11.8) before normalization so the noise floor
        is estimated on raw levels; denoise_db <= 0 disables it.
    3. noise floor: 20th percentile of 10 ms RMS windows over hp.
    4. peak normalize with boost capped at max_boost_db.
    5. trim as SPEC 11.4 (relative threshold, pre/tail/min).
    6. soft noise gate around the scaled noise floor (gate_db > 0).
    7. final manual gain (SPEC 11.6): multiply by 10**(final_gain_db/20);
       if the resulting peak exceeds 0.89, scale everything down so the
       output stays below clipping (soft limit).
    """
    n = len(samples)
    if n == 0:
        stats = {'raw_peak_dbfs': 0.0, 'noise_floor_dbfs': 0.0, 'snr_db': 0.0,
                 'gain_db': 0.0, 'gate_db': gate_db,
                 'highpass_hz': highpass_hz, 'duration_s': 0.0,
                 'final_gain_db': final_gain_db, 'final_peak_dbfs': -120.0,
                 'denoise_db': 0.0, 'denoise_reduction_db': 0.0}
        return [], stats

    # 2. high-pass
    hp = highpass(samples, highpass_hz) if highpass_hz > 0 else list(samples)

    # 3. noise floor: 10 ms RMS windows, 20th percentile (estimated on the
    # raw high-passed levels, before denoise/normalize -- SPEC 11.8)
    win = RATE // 100  # 480 samples = 10 ms
    rms_values = []
    for i in range(0, n - win + 1, win):
        chunk = hp[i:i + win]
        rms_values.append(math.sqrt(sum(v * v for v in chunk) / len(chunk)))
    if not rms_values:
        rms_values = [math.sqrt(sum(v * v for v in hp) / n)]
    rms_sorted = sorted(rms_values)
    percentile20 = rms_sorted[int(0.20 * (len(rms_sorted) - 1))]
    nf_lin = percentile20
    nf_db = 20.0 * math.log10(percentile20) if percentile20 > 0 else -120.0

    # 2b. spectral denoise (SPEC 11.8), before normalization
    if denoise_db > 0:
        hp, dn_stats = spectral_denoise(hp, RATE, reduction_db=denoise_db)
    else:
        dn_stats = {'denoise_db': 0.0, 'denoise_reduction_db': 0.0}

    # 4. gain with boost cap
    raw_peak = max(abs(v) for v in hp)
    raw_peak_db = 20.0 * math.log10(raw_peak) if raw_peak > 0 else -120.0
    if raw_peak > 0:
        gain_db = min(peak_dbfs - raw_peak_db, max_boost_db)
    else:
        gain_db = 0.0
    gain_lin = 10.0 ** (gain_db / 20.0)
    scaled = [v * gain_lin for v in hp]

    # 5. trim (SPEC 11.4)
    scaled_peak = max(abs(v) for v in scaled)
    if scaled_peak > 0:
        thr = max(threshold_floor, threshold_ratio * scaled_peak)
    else:
        thr = threshold_floor
    first = last = -1
    for i, v in enumerate(scaled):
        if abs(v) >= thr:
            if first < 0:
                first = i
            last = i
    if first < 0:
        trimmed = scaled  # nothing above threshold: keep the full window
    else:
        start = max(0, first - pre_ms * RATE // 1000)
        end = min(n, last + 1 + tail_ms * RATE // 1000)
        if end - start < min_ms * RATE // 1000:
            end = min(n, start + min_ms * RATE // 1000)
        trimmed = scaled[start:end]

    # 6. soft noise gate
    if gate_db > 0 and nf_lin > 0:
        hi = nf_lin * gain_lin * (10.0 ** (gate_db / 20.0))
        lo = hi / 2.0
        gated = []
        for v in trimmed:
            a = abs(v)
            if a >= hi:
                gated.append(v)
            elif a <= lo:
                gated.append(0.0)
            else:
                gated.append(v * (a - lo) / (hi - lo))
        out = gated
    else:
        out = trimmed

    # 7. final manual gain + soft limit (SPEC 11.6)
    if final_gain_db != 0.0:
        lin = 10.0 ** (final_gain_db / 20.0)
        out = [v * lin for v in out]
    peak = max((abs(v) for v in out), default=0.0)
    if peak > 0.89:
        scale = 0.89 / peak
        out = [v * scale for v in out]
        peak = 0.89

    stats = {'raw_peak_dbfs': raw_peak_db, 'noise_floor_dbfs': nf_db,
             'snr_db': raw_peak_db - nf_db, 'gain_db': gain_db,
             'gate_db': gate_db, 'highpass_hz': highpass_hz,
             'duration_s': len(out) / RATE,
             'final_gain_db': final_gain_db,
             'denoise_db': dn_stats['denoise_db'],
             'denoise_reduction_db': dn_stats['denoise_reduction_db'],
             'final_peak_dbfs': 20.0 * math.log10(peak) if peak > 0 else -120.0}
    return out, stats


def trim_normalize(samples, peak_dbfs=-3.0, pre_ms=15, tail_ms=250,
                   min_ms=200, threshold_ratio=0.02, threshold_floor=0.0005,
                   highpass_hz=0.0, gate_db=0.0, max_boost_db=60.0,
                   final_gain_db=0.0, denoise_db=0.0):
    """Backward-compatible wrapper around process_window (SPEC 11.4).

    Defaults disable high-pass, gate and denoise and keep the boost cap
    effectively unbounded so old callers see the original normalize-then-trim
    behavior.
    """
    out, _stats = process_window(samples, peak_dbfs, pre_ms, tail_ms, min_ms,
                                 threshold_ratio, threshold_floor,
                                 highpass_hz, gate_db, max_boost_db,
                                 final_gain_db, denoise_db)
    return out


class RecorderEngine:
    def __init__(self, capture_cmd=None, ring_ms=400, post_ms=500,
                 peak_dbfs=-3.0, pre_ms=15, tail_ms=250, min_ms=200,
                 threshold_ratio=0.02, threshold_floor=0.0005,
                 highpass_hz=100.0, gate_db=10.0, max_boost_db=18.0,
                 final_gain_db=0.0, denoise_db=12.0, device=None):
        self.ring_ms = ring_ms
        self.post_ms = post_ms
        self.peak_dbfs = peak_dbfs
        self.pre_ms = pre_ms
        self.tail_ms = tail_ms
        self.min_ms = min_ms
        self.threshold_ratio = threshold_ratio
        self.threshold_floor = threshold_floor
        self.highpass_hz = highpass_hz
        self.gate_db = gate_db
        self.max_boost_db = max_boost_db
        self.final_gain_db = final_gain_db
        self.denoise_db = denoise_db
        self.last_stats = None
        self._ring_samples = max(CHUNK_SAMPLES, int(ring_ms * RATE / 1000))
        self._post_samples = int(post_ms * RATE / 1000)
        # buffer holds ring + post + margin so the worker never loses pre-roll
        self._buf = deque(maxlen=self._ring_samples + self._post_samples
                          + CHUNK_SAMPLES * 2)
        self._total = 0
        self._lock = threading.Lock()
        # SPEC 11.9: explicit alias for the ring-buffer lock; the reader
        # thread, trigger/collect and clear_ring/buffered_ms all mutate or
        # read _buf under this same mutex (never held during blocking I/O).
        self._ring_lock = self._lock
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

    # -- pre-roll control (SPEC 11.9) ---------------------------------------
    def clear_ring(self):
        """Empty the pre-roll ring buffer under the lock.

        Safe no-op when never started (the deque simply stays empty).
        Used by the app for delayed start and between takes so mouse /
        approve-key clicks are not part of the next take's pre-roll.
        """
        with self._ring_lock:
            self._buf.clear()

    def buffered_ms(self):
        """Milliseconds of audio currently held in the pre-roll ring."""
        with self._ring_lock:
            return int(len(self._buf) / RATE * 1000)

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
        processed, stats = process_window(
            window, self.peak_dbfs, self.pre_ms, self.tail_ms, self.min_ms,
            self.threshold_ratio, self.threshold_floor, self.highpass_hz,
            self.gate_db, self.max_boost_db, self.final_gain_db,
            self.denoise_db)
        self.last_stats = stats
        if processed:
            self._ready.put(processed)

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
