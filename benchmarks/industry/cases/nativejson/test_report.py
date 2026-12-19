"""Lightweight tests of the launcher gates; nothing here is benchmark data."""
import contextlib
import io
from pathlib import Path
import tempfile
import unittest

import run


class ReportTests(unittest.TestCase):
    @staticmethod
    def conformance():
        return [{"Type": phase, "Library": run.NAME, "Test": case, "Result": "true"}
                for phase, cases in run.PIN["conformance"].items() for case in cases]

    @staticmethod
    def performance():
        return [{"Type": f"{i}. {phase}", "Library": run.NAME, "Filename": file, "Time (ms)": "1.0"}
                for i, phase in enumerate(run.PHASES, 1) for file in run.PIN["performance"]]

    def test_partial_or_duplicate_conformance_does_not_report(self):
        rows = self.conformance()
        with self.assertRaises(ValueError):
            run.report_conformance(rows[:-1], {})
        with self.assertRaises(ValueError):
            run.report_conformance(rows + rows[-1:], {})

    def test_false_conformance_retains_exact_case(self):
        rows = self.conformance()
        rows[-1]["Result"] = "false"
        info = {}
        with contextlib.redirect_stdout(io.StringIO()):
            self.assertFalse(run.report_conformance(rows, info))
        self.assertEqual(info["conformance"]["4. Roundtrip"]["failures"], ["roundtrip27"])

    def test_integer_precision_is_from_original_tokens(self):
        with tempfile.TemporaryDirectory() as scratch:
            raw = Path(scratch) / "test.json"
            raw.write_text("[0,9007199254740992,9007199254740993,9007199254740994,1.0]")
            self.assertEqual(run.integer_precision(raw),
                             {"tokens": 4, "not_exact_in_binary64": 1})

    def test_performance_requires_all_types_for_all_documents(self):
        rows = self.performance()
        info = {}
        run.report_performance(rows, info)
        self.assertEqual(len(info["runtime_ms"]), 12)
        with self.assertRaises(ValueError):
            run.report_performance(rows[:-1], {})
        rows[0]["Time (ms)"] = "nan"
        with self.assertRaises(ValueError):
            run.report_performance(rows, {})


if __name__ == "__main__":
    unittest.main()
