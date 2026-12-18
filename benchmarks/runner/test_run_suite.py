import json
import subprocess
import tempfile
import unittest
from pathlib import Path
from unittest.mock import patch

import benchlib as runner
from run_suite import write_tech_empower_results


class BenchmarkTrialsTest(unittest.TestCase):
    def test_tech_empower_publishes_only_a_complete_snapshot(self):
        with tempfile.TemporaryDirectory(dir=runner.BENCHMARKS) as folder:
            result_path = Path(folder) / "results.json"
            result_path.write_text('{"previous": true}', encoding="utf-8")
            cases = {
                case: {
                    "task": f"tech-empower/{case}",
                    "rows": [{
                        "language": "cp3", "variant": variant, "rps": 25,
                        "requests": 100, "errors": 0, "p50": 0.2, "note": "load=k6",
                    }],
                }
                for case, variant in (
                    ("plain", "plain"), ("postgres", "postgres-queries"), ("cache", "cache")
                )
            }
            self.assertFalse(write_tech_empower_results(
                result_path, {"plain": cases["plain"]}, seconds=4, concurrency=20,
            ))
            self.assertEqual(json.loads(result_path.read_text(encoding="utf-8")), {"previous": True})
            self.assertTrue(write_tech_empower_results(result_path, cases, seconds=4, concurrency=20))
            snapshot = json.loads(result_path.read_text(encoding="utf-8"))
            self.assertEqual(snapshot["load"], {"method": "k6", "duration_seconds": 4, "concurrency": 20})
            self.assertEqual(
                [snapshot["cases"][case]["rows"][0]["path"] for case in cases],
                ["/plaintext", "/queries?queries=20", "/cached-queries?queries=20"],
            )

    def test_server_repetitions_reuse_one_build(self):
        prepared = {"language": "cp3", "note": "build: cached", "build_ms": 5}
        trial = {**prepared, "boot_ms": 2, "rps": 1000, "requests": 1000,
                 "errors": 0, "latencies": [0.1, 0.2], "peak_rss_mb": 5}
        with patch.object(runner, "prepare_server_trial",
                          return_value=(prepared, ["server"])) as prepare, \
             patch.object(runner, "run_server_trial", return_value=trial) as run:
            row = runner.run_server_repeated("cp3", "health-server", 10, 2, 0, 1, 2)
        prepare.assert_called_once_with("cp3", "health-server")
        self.assertEqual(run.call_count, 10)
        self.assertEqual(row["successful_runs"], 10)
        self.assertEqual(row["requests"], 10000)

    def test_reload_with_even_reps_reports_committed_output(self):
        with tempfile.TemporaryDirectory(dir=runner.BENCHMARKS) as folder:
            root = Path(folder)
            source = root / "fixture/python/main.py"
            source.parent.mkdir(parents=True)
            source.write_text('print("Hello, world!")\n', encoding="utf-8")
            relative = {"python": "main.py"}
            with patch.object(runner, "BUILD", root / "scratch"), \
                 patch.object(runner, "_find_task_dir", return_value=root / "fixture"), \
                 patch.object(runner, "_DEV_RELOAD_SOURCE_REL", relative):
                row = runner.run_dev_reload_trial("python", "dev-reload", 2, Path("cp3c"))
            self.assertEqual(row["note"], "")
            self.assertEqual(len(row["runs_ms"]), 2)
            self.assertEqual(row["output"], "Hello, world!")

    def test_compute_rejects_bad_sample_before_it_can_be_overwritten(self):
        def sample(output):
            return subprocess.CompletedProcess([], 0, output, ""), 1.0, None

        with patch.object(runner, "compute_build_spec", return_value=None), \
             patch.object(runner, "compute_run_argv", return_value=["benchmark"]), \
             patch.object(runner, "run_measured",
                          side_effect=[sample("42"), sample("wrong"), sample("42")]) as run:
            row = runner.run_compute_trial("python", "hello-world", 3, Path("cp3c"),
                                           expected="42")
        self.assertEqual(run.call_count, 2)
        self.assertEqual(row["runs_ms"], [])
        self.assertEqual(row["output_error"], "run 2: output 'wrong'; expected '42'")


if __name__ == "__main__":
    unittest.main()
