"""Unit tests for recorder/audio.py (SPEC 11.1). Run:
python3 -m unittest discover -s tests/recorder -p 'test_*.py' -v
"""
import math
import os
import random
import sys
import unittest
import wave

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, ROOT)

from recorder.audio import (RecorderEngine, process_window, highpass,  # noqa: E402
                            trim_normalize, spectral_denoise)
import recorder.audio as audio  # noqa: E402

FAKE_CAPTURE = os.path.join(HERE, 'fake_capture.py')
OUT_DIR = os.path.join(ROOT, 'tests', 'out')


class TestAudioEngine(unittest.TestCase):
    def setUp(self):
        os.makedirs(OUT_DIR, exist_ok=True)
        os.environ['TYPENOISE_RECORDER_CAPTURE_CMD'] = (
            '%s %s --interval-ms 20' % (sys.executable, FAKE_CAPTURE))
        self.engine = None

    def tearDown(self):
        if self.engine is not None:
            self.engine.close()
            self.engine = None

    def test_trigger_saves_wav(self):
        self.engine = RecorderEngine(ring_ms=400, post_ms=500, peak_dbfs=-3.0,
                                     highpass_hz=0, gate_db=0, max_boost_db=60)
        self.engine.start()
        import time
        time.sleep(0.8)
        self.assertTrue(self.engine.trigger())
        time.sleep(0.3)
        path = os.path.join(OUT_DIR, 'rec_test.wav')
        if os.path.exists(path):
            os.remove(path)
        self.assertTrue(self.engine.save_sample(path))
        with wave.open(path, 'rb') as w:
            self.assertEqual(w.getframerate(), 48000)
            self.assertEqual(w.getnchannels(), 1)
            self.assertEqual(w.getsampwidth(), 2)
            nframes = w.getnframes()
            data = w.readframes(nframes)
        duration = nframes / 48000.0
        # fake burst repeats every 20 ms, so the window is filled with
        # above-threshold signal and trimming keeps nearly all of it
        self.assertGreaterEqual(duration, 0.75)
        self.assertLessEqual(duration, 0.95)
        import struct
        samples = struct.unpack('<%dh' % nframes, data)
        peak = max(abs(v) for v in samples) / 32768.0
        self.assertGreaterEqual(peak, 0.55)
        self.assertLessEqual(peak, 0.78)

    def test_clear_ring_drops_preroll(self):
        # SPEC 11.9: clear_ring() empties the pre-roll; trigger still works
        import time
        self.engine = RecorderEngine(ring_ms=400, post_ms=400)
        self.engine.start()
        deadline = time.time() + 2.0
        while time.time() < deadline and self.engine.buffered_ms() <= 150:
            time.sleep(0.02)
        self.assertGreater(self.engine.buffered_ms(), 150,
                           'pre-roll never filled past 150 ms within 2 s')
        self.engine.clear_ring()
        self.assertEqual(self.engine.buffered_ms(), 0)
        # let the ring refill a little: with post_ms=400 the collect window
        # is [trigger - ring, trigger + post] clamped by what is buffered,
        # so >= 150 ms of fresh pre-roll keeps the WAV comfortably >= 0.5 s
        deadline = time.time() + 1.0
        while time.time() < deadline and self.engine.buffered_ms() < 150:
            time.sleep(0.02)
        self.assertTrue(self.engine.trigger())
        path = os.path.join(OUT_DIR, 'rec_clear.wav')
        if os.path.exists(path):
            os.remove(path)
        # wait for the worker to produce a sample (save_sample blocks up to
        # post_ms + ring_ms + 0.5 s internally, like test_trigger_saves_wav)
        self.assertTrue(self.engine.save_sample(path))
        try:
            self.assertGreater(os.path.getsize(path), 0)
            with wave.open(path, 'rb') as w:
                nframes = w.getnframes()
            duration = nframes / 48000.0
            self.assertGreaterEqual(duration, 0.5)
        finally:
            if os.path.exists(path):
                os.remove(path)

    def test_no_trigger_no_file(self):
        import time
        self.engine = RecorderEngine(ring_ms=300, post_ms=400)
        self.engine.start()
        time.sleep(0.9)
        path = os.path.join(OUT_DIR, 'rec_none.wav')
        if os.path.exists(path):
            os.remove(path)
        self.assertFalse(self.engine.save_sample(path))
        self.assertFalse(os.path.exists(path))

    def test_trim_removes_silence(self):
        n_noise = 48000
        n_burst = 4800
        # deterministic +/-0.001 noise (quiet); after normalize-before-trim
        # it stays below the relative threshold and is cut away
        samples = [0.001 if i % 2 == 0 else -0.001 for i in range(n_noise)]
        mid = n_noise // 2
        burst = [0.5 * math.sin(2.0 * math.pi * 1000.0 * (i / 48000.0))
                 for i in range(n_burst)]
        samples[mid:mid + n_burst] = burst
        result = trim_normalize(samples, -3.0, highpass_hz=0, gate_db=0,
                                max_boost_db=60)
        self.assertLess(len(result), len(samples))
        # burst + pre-roll (15 ms) + tail (250 ms), min length 200 ms
        self.assertGreater(len(result), int(n_burst * 1.04))
        peak = max(abs(v) for v in result)
        self.assertAlmostEqual(peak, 10 ** (-3 / 20.0), delta=1e-3)

    def _burst_buffer(self, amplitude):
        """0.9 s of zeros with a 20 ms 1 kHz sine burst at sample 4800."""
        buf = [0.0] * 43200
        start = 4800
        n = int(0.020 * 48000)
        for i in range(n):
            buf[start + i] = amplitude * math.sin(
                2.0 * math.pi * 1000.0 * (i / 48000.0))
        return buf

    def test_tail_extension(self):
        result = trim_normalize(self._burst_buffer(0.05), highpass_hz=0,
                                gate_db=0, max_boost_db=60)
        duration = len(result) / 48000.0
        self.assertGreaterEqual(duration, 0.24)
        self.assertLessEqual(duration, 0.30)
        peak = max(abs(v) for v in result)
        self.assertAlmostEqual(peak, 10 ** (-3 / 20.0), delta=0.01)

    def test_quiet_burst_kept(self):
        # amplitude 1e-3: normalize-before-trim must still keep the burst
        result = trim_normalize(self._burst_buffer(0.001), highpass_hz=0,
                                gate_db=0, max_boost_db=60)
        duration = len(result) / 48000.0
        self.assertGreaterEqual(duration, 0.2)
        peak = max(abs(v) for v in result)
        self.assertAlmostEqual(peak, 10 ** (-3 / 20.0), delta=0.02)

    # -- SPEC 11.5 noise handling -------------------------------------------

    def test_gain_cap(self):
        # 0.9 s zeros with a 20 ms burst amplitude 0.05 at 0.1 s; defaults
        # cap the boost at +18 dB -> output peak ~0.397 (-8 dBFS)
        buf = [0.0] * int(0.9 * 48000)
        start = int(0.1 * 48000)
        n = int(0.020 * 48000)
        for i in range(n):
            buf[start + i] = 0.05 * math.sin(
                2.0 * math.pi * 1000.0 * (i / 48000.0))
        out, stats = process_window(buf)
        peak = max(abs(v) for v in out)
        self.assertGreaterEqual(peak, 0.35)
        self.assertLessEqual(peak, 0.45)
        self.assertAlmostEqual(stats['gain_db'], 18.0, delta=0.01)

    def test_noise_gate(self):
        # 0.9 s: 20 ms burst amp 0.2 at 0.2 s + continuous 100 Hz sine
        # amp 0.01 + deterministic white noise amp 0.002
        n = int(0.9 * 48000)
        buf = []
        for i in range(n):
            t = i / 48000.0
            v = 0.01 * math.sin(2.0 * math.pi * 100.0 * t)
            v += 0.002 * (1.0 if (i * 7919) % 3 == 0 else -1.0)
            buf.append(v)
        start = int(0.2 * 48000)
        nb = int(0.020 * 48000)
        for i in range(nb):
            buf[start + i] += 0.2 * math.sin(
                2.0 * math.pi * 1000.0 * (i / 48000.0))
        out, stats = process_window(buf)
        self.assertEqual(stats['gate_db'], 10.0)
        self.assertGreaterEqual(len(out), int(0.24 * 48000))
        # tail (last 50 ms of output) must be gated to near silence
        tail = out[-int(0.05 * 48000):]
        tail_rms = math.sqrt(sum(v * v for v in tail) / len(tail))
        self.assertLess(tail_rms, 0.001)
        # burst region stays loud: locate the loudest sample (the click) and
        # measure RMS in +/-30 ms around it (window 0.19-0.25 s equivalent)
        pk = max(range(len(out)), key=lambda i: abs(out[i]))
        lo = max(0, pk - int(0.03 * 48000))
        hi = min(len(out), pk + int(0.03 * 48000))
        region = out[lo:hi]
        region_rms = math.sqrt(sum(v * v for v in region) / len(region))
        self.assertGreater(region_rms, 0.1)

    def test_highpass(self):
        # 60 Hz sine amp 0.5 -> strongly attenuated by the 100 Hz high-pass
        n = int(1.0 * 48000)
        low = [0.5 * math.sin(2.0 * math.pi * 60.0 * (i / 48000.0))
               for i in range(n)]
        filtered = highpass(low, 100.0)
        self.assertLess(max(abs(v) for v in filtered), 0.1)
        # 2 kHz sine amp 0.5 -> passband preserved
        hi_sine = [0.5 * math.sin(2.0 * math.pi * 2000.0 * (i / 48000.0))
                   for i in range(n)]
        filtered_hi = highpass(hi_sine, 100.0)
        self.assertGreater(max(abs(v) for v in filtered_hi), 0.4)

    def test_snr_stats(self):
        # click amp 0.2 (20 ms) + 100 Hz noise amp 0.01
        n = int(0.9 * 48000)
        buf = []
        for i in range(n):
            t = i / 48000.0
            buf.append(0.01 * math.sin(2.0 * math.pi * 100.0 * t))
        start = int(0.2 * 48000)
        nb = int(0.020 * 48000)
        for i in range(nb):
            buf[start + i] += 0.2 * math.sin(
                2.0 * math.pi * 1000.0 * (i / 48000.0))
        _out, stats = process_window(buf)
        self.assertGreater(stats['noise_floor_dbfs'], -50.0)
        self.assertLess(stats['noise_floor_dbfs'], -30.0)
        self.assertGreater(stats['snr_db'], 15.0)
        self.assertLess(stats['snr_db'], 45.0)

    # -- SPEC 11.6 final gain / preview --------------------------------------

    def test_final_gain_up_down(self):
        # quiet burst amp 0.05 with defaults (boost cap +18 dB -> peak ~0.397);
        # high-pass/gate disabled to isolate the final-gain step
        buf = self._burst_buffer(0.05)
        out, stats = process_window(buf, highpass_hz=0.0, gate_db=0.0,
                                    final_gain_db=6.0)
        peak = max(abs(v) for v in out)
        self.assertGreaterEqual(peak, 0.75)
        self.assertLessEqual(peak, 0.84)
        self.assertAlmostEqual(stats['final_gain_db'], 6.0)
        out2, stats2 = process_window(buf, highpass_hz=0.0, gate_db=0.0,
                                      final_gain_db=-6.0)
        peak2 = max(abs(v) for v in out2)
        self.assertGreaterEqual(peak2, 0.18)
        self.assertLessEqual(peak2, 0.22)
        self.assertAlmostEqual(stats2['final_gain_db'], -6.0)

    def test_final_gain_soft_limit(self):
        # loud burst amp 0.2 with defaults, then +12 dB final gain: the raw
        # result would clip, so the soft limit caps the peak at ~0.89
        buf = self._burst_buffer(0.2)
        out, stats = process_window(buf, final_gain_db=12.0)
        peak = max(abs(v) for v in out)
        self.assertGreaterEqual(peak, 0.88)
        self.assertLessEqual(peak, 0.90)
        self.assertAlmostEqual(stats['final_gain_db'], 12.0)


    # -- SPEC 11.8 spectral denoise -----------------------------------------

    @staticmethod
    def _noisy_window():
        """0.9 s: click burst (0.2 peak, 20 ms at 0.15 s) + steady 100 Hz
        tone amp 0.01 + deterministic tiny white noise (LCG)."""
        n = int(0.9 * 48000)
        buf = []
        state = 12345
        for i in range(n):
            t = i / 48000.0
            v = 0.01 * math.sin(2.0 * math.pi * 100.0 * t)
            state = (1103515245 * state + 12345) % (1 << 31)
            v += 0.0005 * ((state / float(1 << 30)) - 1.0)
            buf.append(v)
        start = int(0.15 * 48000)
        nb = int(0.020 * 48000)
        for i in range(nb):
            buf[start + i] += 0.2 * math.sin(
                2.0 * math.pi * 1000.0 * (i / 48000.0))
        return buf

    def test_spectral_denoise_reduces_steady_noise(self):
        buf = self._noisy_window()
        out, stats = spectral_denoise(buf, reduction_db=12.0)
        self.assertEqual(len(out), len(buf))
        tail_n = int(0.15 * 48000)
        rms_before = math.sqrt(sum(v * v for v in buf[-tail_n:]) / tail_n)
        rms_after = math.sqrt(sum(v * v for v in out[-tail_n:]) / tail_n)
        drop_db = 20.0 * math.log10(rms_before / rms_after)
        self.assertGreaterEqual(drop_db, 6.0)
        pk_before = max(abs(v) for v in buf)
        pk_after = max(abs(v) for v in out)
        self.assertGreaterEqual(pk_after, 0.80 * pk_before)
        self.assertGreater(stats['denoise_reduction_db'], 0.0)

    def test_spectral_denoise_disabled(self):
        buf = self._noisy_window()[:4800]
        out, stats = spectral_denoise(buf, reduction_db=0.0)
        self.assertEqual(len(out), len(buf))
        max_diff = max(abs(a - b) for a, b in zip(out, buf))
        self.assertLessEqual(max_diff, 1e-9)
        self.assertEqual(stats['denoise_db'], 0.0)
        self.assertEqual(stats['denoise_reduction_db'], 0.0)

    def test_process_window_reports_denoise_stats(self):
        buf = self._noisy_window()
        _out, stats = process_window(buf, denoise_db=12.0)
        self.assertIn('denoise_db', stats)
        self.assertIn('denoise_reduction_db', stats)
        _out2, stats2 = process_window(buf, denoise_db=0.0)
        self.assertEqual(stats2['denoise_db'], 0.0)
        self.assertEqual(stats2['denoise_reduction_db'], 0.0)

    def test_spectral_denoise_fallback_parity(self):
        buf = self._noisy_window()[:int(0.3 * 48000)]
        saved = audio._np
        try:
            out_np, _s1 = spectral_denoise(buf, reduction_db=12.0)
            audio._np = None
            out_fb, _s2 = spectral_denoise(buf, reduction_db=12.0)
        finally:
            audio._np = saved
        self.assertEqual(len(out_np), len(out_fb))
        max_diff = max(abs(a - b) for a, b in zip(out_np, out_fb))
        self.assertLessEqual(max_diff, 1e-4)

    def test_spectral_denoise_no_edge_amplification(self):
        # quiet ambient-like signal (~1e-3 deterministic noise) with a sharp
        # transient near the head; OLA normalization must not amplify edges.
        rate = 48000
        n = int(0.9 * rate)
        rng = random.Random(1234)
        buf = [rng.uniform(-1e-3, 1e-3) for _ in range(n)]
        # sharp transient: 0.05 amplitude, ~5 ms, starting at sample ~100
        t_len = int(0.005 * rate)
        start = 100
        for i in range(t_len):
            buf[start + i] += 0.05 * math.sin(2.0 * math.pi * 1000.0 * i / rate)
        out, _stats = spectral_denoise(buf, reduction_db=12.0)
        self.assertEqual(len(out), len(buf))
        head_in = max(abs(v) for v in buf[:2048])
        head_out = max(abs(v) for v in out[:2048])
        self.assertLessEqual(head_out, 1.05 * head_in)
        whole_in = max(abs(v) for v in buf)
        whole_out = max(abs(v) for v in out)
        self.assertLessEqual(whole_out, 1.05 * whole_in)

    def test_spectral_denoise_length_and_silence(self):
        rate = 48000
        n = int(0.3 * rate)
        buf = [0.0] * n
        out, _stats = spectral_denoise(buf, reduction_db=12.0)
        self.assertEqual(len(out), len(buf))
        self.assertLess(max(abs(v) for v in out), 1e-9)


if __name__ == '__main__':
    unittest.main()
