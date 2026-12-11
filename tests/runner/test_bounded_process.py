"""Regression tests for cancellation and separate output capture in the runner."""

import sys
import threading
import time
import unittest

from run_tests import _classify_bench_gate_line, _run_bounded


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


class BenchGateLineTests(unittest.TestCase):
    def test_printed_gate_rows_are_classified(self):
        # benchlib prints gate rows indented behind a glyph (possibly with
        # ANSI colour); a column-0 check would miss every one of them.
        self.assertEqual(
            _classify_bench_gate_line("    ! BIG WARN compute-single: cp3 130 ms\n"),
            "big")
        self.assertEqual(
            _classify_bench_gate_line("\x1b[33m    ! WARN task: cp3 is 1.10x cpp\n"),
            "warn")
        self.assertEqual(
            _classify_bench_gate_line("WARN task: cp3 is 1.10x cpp\n"), "warn")
        self.assertEqual(
            _classify_bench_gate_line("    x BLOCKER task: output mismatch\n"),
            "blocker")

    def test_noise_scale_notes_are_not_warnings(self):
        self.assertEqual(
            _classify_bench_gate_line(
                "    i task: cp3 3.0 ms vs cpp 2.0 ms is noise-scale, "
                "ratio not gated\n"),
            "noise")

    def test_ordinary_lines_are_ignored(self):
        self.assertIsNone(_classify_bench_gate_line("  [1/9] compute-single\n"))
        self.assertIsNone(_classify_bench_gate_line("gate: no warnings\n"))


if __name__ == "__main__":
    unittest.main()
