"""Regression tests for cancellation and separate output capture in the runner."""

import sys
import threading
import time
import unittest
import tempfile
from pathlib import Path
from types import SimpleNamespace
from unittest.mock import patch
import run_tests

from run_tests import _run_bounded


class StdoutTests(unittest.TestCase):
    def test_exact_output(self):
        for value, expected in [
            ("no newline", "no newline"), ([], ""), ([""], "\n"),
            ([" a ", "", "b"], " a \n\nb\n"),
            ([{"name": "a", "lines": []}, {"name": "b", "lines": ["1"]}], "a\nb\n1\n"),
        ]:
            self.assertEqual(run_tests.decode_stdout(value), expected)

    def test_invalid_formats(self):
        section = {"name": "a", "lines": []}
        for value in [None, {}, [1], ["a\nb"], ["a", section], [section, "b"],
                      [{}], [dict(section, lines=[False])], [dict(section, name="")]]:
            with self.subTest(value=value), self.assertRaises(ValueError):
                run_tests.decode_stdout(value)

    def test_section_mismatch(self):
        value = [{"name": "a", "lines": []}, {"name": "b", "lines": ["1"]}]
        for actual in ["a\nb\n", "a\nb\n1", "a\nb\n2\n"]:
            message = run_tests.stdout_mismatch(value, run_tests.decode_stdout(value), actual)
            self.assertIn("section 'b', line 1", message)


class BoundedProcessTests(unittest.TestCase):
    def test_cleanup_happens_before_next_case_in_same_project(self):
        with tempfile.TemporaryDirectory() as temp:
            root = Path(temp).resolve()
            main = root / "main.cp3"
            main.touch()
            state = root / ".cp3"
            case = SimpleNamespace(cp3_path=main, spec={"mode": "run"})

            def compile_case(*args):
                self.assertFalse(state.exists())
                (state / "build").mkdir(parents=True)
                (state / "build/test.o").touch()
                return "done"

            with patch.object(run_tests, "AREAS_DIR", root), patch.object(run_tests, "_evaluate", compile_case), \
                    patch.dict(run_tests.os.environ, CP3DEV_KEEP_TEST_OUTPUT="0"):
                for _ in range(2):
                    self.assertEqual(run_tests.evaluate(case, None, 10), "done")
                    self.assertFalse(state.exists())
                run_tests.os.environ["CP3DEV_KEEP_TEST_OUTPUT"] = "1"
                run_tests.evaluate(case, None, 10)
                self.assertTrue((state / "build/test.o").is_file())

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
