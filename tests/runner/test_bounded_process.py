"""Regression tests for cancellation and separate output capture in the runner."""

import sys
import threading
import time
import unittest

from run_tests import _run_bounded


class BoundedProcessTests(unittest.TestCase):
    def test_preserves_both_redirected_streams(self):
        rc, out, err = _run_bounded(
            [sys.executable, "-c", "import sys; print('output'); print('error', file=sys.stderr)"],
            None,
            10,
        )
        self.assertEqual(rc, 0)
        self.assertEqual(out.strip(), b"output")
        self.assertEqual(err.strip(), b"error")

    def test_cancellation_stops_a_waiting_process_tree(self):
        cancelled = threading.Event()
        child = [sys.executable, "-c", "import time; time.sleep(30)"]
        parent = [sys.executable, "-c", f"import subprocess; subprocess.run({child!r})"]
        timer = threading.Timer(1, cancelled.set)
        started = time.monotonic()
        timer.start()
        try:
            rc, _, _ = _run_bounded(parent, None, 30, cancelled)
        finally:
            timer.cancel()
            timer.join()
        self.assertIsNone(rc)
        self.assertLess(time.monotonic() - started, 12)

    def test_timeout_returns_partial_output(self):
        rc, out, _ = _run_bounded(
            [sys.executable, "-c", "import time; print('started', flush=True); time.sleep(30)"],
            None,
            2,
        )
        self.assertIsNone(rc)
        self.assertEqual(out.strip(), b"started")


if __name__ == "__main__":
    unittest.main()
