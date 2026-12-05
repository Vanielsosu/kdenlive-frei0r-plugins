"""Unit tests for recorder/audio.py (SPEC 11.1). Run:
python3 -m unittest discover -s tests/recorder -p 'test_*.py' -v
"""
import math
import os
import sys
import unittest
import wave

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, ROOT)

from recorder.audio import RecorderEngine, trim_normalize  # noqa: E402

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
        self.engine = RecorderEngine(ring_ms=300, post_ms=400, peak_dbfs=-3.0)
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
        self.assertGreaterEqual(duration, 0.6)
        self.assertLessEqual(duration, 0.9)
        import struct
        samples = struct.unpack('<%dh' % nframes, data)
        peak = max(abs(v) for v in samples) / 32768.0
        self.assertGreaterEqual(peak, 0.55)
        self.assertLessEqual(peak, 0.78)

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
        # deterministic +/-0.001 noise (below the 0.003 silence threshold);
        # square wave so boundary pad values are exact after normalization
        samples = [0.001 if i % 2 == 0 else -0.001 for i in range(n_noise)]
        mid = n_noise // 2
        burst = [0.5 * math.sin(2.0 * math.pi * 1000.0 * (i / 48000.0))
                 for i in range(n_burst)]
        samples[mid:mid + n_burst] = burst
        result = trim_normalize(samples, -3.0)
        self.assertLess(len(result), len(samples))
        self.assertGreater(len(result), int(n_burst * 1.04))
        peak = max(abs(v) for v in result)
        self.assertAlmostEqual(peak, 10 ** (-3 / 20.0), delta=1e-3)
        self.assertGreaterEqual(abs(result[0]), 0.001)
        self.assertGreaterEqual(abs(result[-1]), 0.001)


if __name__ == '__main__':
    unittest.main()
