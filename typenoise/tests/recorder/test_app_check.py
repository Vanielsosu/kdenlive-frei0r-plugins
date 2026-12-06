#!/usr/bin/env python3
"""Headless --check smoke test for recorder/app.py (SPEC 11.1, 11.7).

Runs the app's widget-build check mode in a subprocess and asserts the
`CHECK OK keys=<n> takes=<n>` contract plus the SPEC 11.7 `OUTPUT <path>`
line (default output folder ~/Documents/sample-recorder/). Requires an X
display; when no DISPLAY is available the tests are skipped instead of
failing.
"""
import os
import re
import subprocess
import sys
import tempfile
import unittest

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))


def _run_check(extra_args, env=None):
    cmd = [sys.executable, "recorder/app.py", "--check"] + extra_args
    return subprocess.run(cmd, cwd=ROOT, capture_output=True, text=True,
                          env=env)


def _output_line(proc):
    """Return the single `OUTPUT <path>` line from --check stdout."""
    lines = [ln for ln in proc.stdout.splitlines()
             if re.match(r"^OUTPUT /", ln)]
    return lines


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

    def test_check_start_delay_default(self):
        """SPEC 11.9: --check prints the effective start delay (default 200)."""
        proc = _run_check([])
        self._require_display(proc)
        self.assertEqual(proc.returncode, 0,
                         "stderr: %s" % (proc.stderr or "").strip())
        self.assertRegex(proc.stdout, r"(?m)^DELAY 200$")

    def test_check_start_delay_zero(self):
        """SPEC 11.9: --start-delay-ms 0 is respected and reported."""
        proc = _run_check(["--start-delay-ms", "0"])
        self._require_display(proc)
        self.assertEqual(proc.returncode, 0,
                         "stderr: %s" % (proc.stderr or "").strip())
        self.assertRegex(proc.stdout, r"(?m)^DELAY 0$")

    def test_check_output_line_default(self):
        """SPEC 11.7: --check prints exactly one OUTPUT line with the
        default folder ~/Documents/sample-recorder/ (absolute)."""
        proc = _run_check([])
        self._require_display(proc)
        self.assertEqual(proc.returncode, 0,
                         "stderr: %s" % (proc.stderr or "").strip())
        lines = _output_line(proc)
        self.assertEqual(len(lines), 1,
                         "expected exactly one OUTPUT line in: %r"
                         % proc.stdout)
        path = lines[0][len("OUTPUT "):]
        self.assertTrue(path.endswith("Documents/sample-recorder"),
                        "unexpected default output path: %s" % path)
        # The existing CHECK OK contract must still be present.
        self.assertRegex(proc.stdout, r"(?m)^CHECK OK keys=\d+ takes=\d+$")

    def test_check_output_line_temp_home(self):
        """SPEC 11.7: with HOME=<temp dir>, OUTPUT equals
        <temp>/Documents/sample-recorder."""
        with tempfile.TemporaryDirectory() as tmp:
            env = dict(os.environ, HOME=tmp)
            proc = _run_check([], env=env)
            self._require_display(proc)
            self.assertEqual(proc.returncode, 0,
                             "stderr: %s" % (proc.stderr or "").strip())
            lines = _output_line(proc)
            self.assertEqual(len(lines), 1,
                             "expected exactly one OUTPUT line in: %r"
                             % proc.stdout)
            expected = os.path.join(tmp, "Documents", "sample-recorder")
            self.assertEqual(lines[0], "OUTPUT " + expected)
            self.assertRegex(proc.stdout, r"(?m)^CHECK OK keys=\d+ takes=\d+$")


if __name__ == "__main__":
    unittest.main()
