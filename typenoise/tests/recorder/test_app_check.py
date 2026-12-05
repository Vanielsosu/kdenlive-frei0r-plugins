#!/usr/bin/env python3
"""Headless --check smoke test for recorder/app.py (SPEC 11.1).

Runs the app's widget-build check mode in a subprocess and asserts the
`CHECK OK keys=<n> takes=<n>` contract. Requires an X display; when no
DISPLAY is available the tests are skipped instead of failing.
"""
import os
import subprocess
import sys
import unittest

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))


def _run_check(extra_args):
    cmd = [sys.executable, "recorder/app.py", "--check"] + extra_args
    return subprocess.run(cmd, cwd=ROOT, capture_output=True, text=True)


class TestAppCheck(unittest.TestCase):

    def _require_display(self, proc):
        """Skip (only) when the failure is a missing display."""
        if proc.returncode != 0 and "no display" in (proc.stderr or ""):
            self.skipTest("no display available: %s"
                          % (proc.stderr or "").strip())

    def test_check_custom_keys(self):
        proc = _run_check(["--keys", "h,e,l,o", "--takes", "1"])
        self._require_display(proc)
        self.assertEqual(proc.returncode, 0,
                         "stderr: %s" % (proc.stderr or "").strip())
        self.assertIn("CHECK OK keys=4 takes=1", proc.stdout)

    def test_check_defaults(self):
        proc = _run_check([])
        self._require_display(proc)
        self.assertEqual(proc.returncode, 0,
                         "stderr: %s" % (proc.stderr or "").strip())
        self.assertIn("CHECK OK keys=39 takes=2", proc.stdout)


if __name__ == "__main__":
    unittest.main()
