import io
import sys
import subprocess
import tempfile
import unittest
from contextlib import redirect_stderr, redirect_stdout
from pathlib import Path
from unittest.mock import patch

import benchlib as runner
from run_suite import _sync_case, discover_cases
sys.path.insert(0, str(runner.HERE.parent / 'industry'))
from industry_results import record_tech_empower, verified_trials
import industry_http
import industry_suite
import live_results


class BenchmarkTrialsTest(unittest.TestCase):
    def test_keepalive_does_not_wait_again_with_a_live_server(self):
        with patch.object(runner, "time_wait_count") as counters, \
                patch.object(runner, "run_network_driver", return_value="{}") as run:
            runner.keepalive_load(8080, Path("driver"))
            counters.assert_not_called()
            run.assert_called_once_with(["driver", "8080", "10000"], 150)

    def test_tcp_capacity_wait_is_bounded_and_outside_the_sample(self):
        with patch("os.name", "nt"), patch.object(runner, "time_wait_count",
                side_effect=[16000, 8000, 16000]), patch.object(runner.time, "sleep") as sleep, \
                redirect_stdout(io.StringIO()):
            runner.wait_for_tcp_capacity(2500)
            sleep.assert_called_once()
            with self.assertRaises(TimeoutError):
                runner.wait_for_tcp_capacity(2500, timeout=0)

    def test_windows_rust_server_uses_short_run_cache_for_build_and_launch(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            case = root / "deep" / "cases" / "health-server"
            (case / "rust").mkdir(parents=True)
            (case / "rust/Cargo.toml").touch()
            cache = root / "cache"
            with patch.object(runner, "_find_task_dir", return_value=case), \
                 patch.object(runner, "_REGISTRY_OK", True), \
                 patch.object(runner, "CACHE_ROOT", cache), \
                 patch.dict("os.environ", CP3DEV_BENCH_CACHE=str(cache)), \
                 patch("os.name", "nt"), \
                 patch.object(runner, "rust_target", return_value="target-triple"), \
                 patch.object(runner, "run_command", return_value=subprocess.CompletedProcess([], 0)) as build, \
                 patch.object(runner, "stripped_size_kb", return_value=1):
                ok, command, _, _ = runner.prepare_server_entry("rust", "health-server", 1234, {})
            self.assertTrue(ok)
            argv = build.call_args.args[0]
            self.assertEqual(argv[argv.index("--target-dir") + 1], str(cache / "cargo"))
            self.assertEqual(Path(command[0]).parent, cache / "cargo/target-triple/release")

    def test_live_rows_include_failures_without_dumping_raw_logs(self):
        events, output = io.StringIO(), io.StringIO()
        with patch.dict("os.environ", CP3_INDUSTRY_ROWS="1"), redirect_stdout(events):
            live_results.emit("DOM", dict(language="cp3", status="failed", note="126/136"))
            live_results.emit("HTTP", dict(language="go", status="pass", median_ms=5))
        table = live_results.LiveResults(output)
        self.assertFalse(table.consume("raw output"))
        for event in events.getvalue().splitlines():
            self.assertTrue(table.consume(event))
        self.assertEqual(output.getvalue().count("Median ms"), 1)
        for term in ("failed", "126/136", "5.000"):
            self.assertIn(term, output.getvalue())

    def test_new_case_is_discovered_from_its_own_runner(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            for suite, group in (("custom", "compute"), ("industry", "tech-empower")):
                case = root / suite / "cases" / group / "new-example"
                case.mkdir(parents=True)
                with patch("run_suite.BENCHMARKS", root):
                    self.assertEqual(discover_cases((suite,)), [])
                    (case / "runner.py").touch()
                    found, = discover_cases((suite,))
                    self.assertEqual(found.relpath, f"{group}/new-example")
                    self.assertEqual(found.source_dir, case)
                    self.assertEqual(found.runner, case / "runner.py")
            manifest = root / "industry/cases/benchmarks-game/manifest.json"
            manifest.parent.mkdir()
            manifest.write_text('{"active":[]}', encoding="utf-8")
            with patch.object(industry_suite, "CASES", root / "industry/cases"):
                self.assertEqual(industry_suite.catalog()["tech-empower"], ["new-example"])

    def test_server_table_accepts_framework_variants(self):
        rows = [
            {"language": language, "variant": language.partition("-")[2],
             "boot_ms": 5, "rps": 1000, "p50": 0.1, "p95": 0.2,
             "build_ms": None, "binary_kb": None, "peak_rss_mb": None,
             "errors": 0, "note": ""}
            for language in ("go-gin", "js-express", "rust-axum", "cpp-drogon", "new-framework")
        ]
        rows[0]["runs_rps"] = [900, 1000, 1500]
        with redirect_stdout(io.StringIO()) as output:
            runner.print_server_table("cache", rows)

        self.assertIn("best rps", output.getvalue())
        self.assertIn("1,500", output.getvalue())
        for row in rows:
            self.assertIn(row["language"], output.getvalue())

    def test_server_driver_honors_language_and_explicit_repetitions(self):
        config = dict(name="sample", relpath="network/sample", languages=["go", "rust"])
        for options, reps in [([], 1), (["--reps", "3"], 3)]:
            with tempfile.TemporaryDirectory() as directory, \
                 patch.object(runner, "BUILD", Path(directory)), \
                 patch.object(runner, "CURRENT_LANGUAGES", []), \
                 patch.object(runner, "_lang_ok", return_value=True), \
                 patch.object(sys, "argv", ["runner", "--lang", "rust", *options]), \
                 patch.object(runner, "run_server_repeated", return_value={}) as run, \
                 redirect_stdout(io.StringIO()):
                self.assertEqual(runner.server_case_main(config), 0)
                run.assert_called_once()
                self.assertEqual(run.call_args.args[:3], ("rust", "sample", reps))

    def test_compute_language_selection_preserves_oracle_and_default_suite(self):
        config = {"name": "sample", "relpath": "compute/sample",
                  "languages": ["cpp", "cp3"], "expected": "42"}
        for options, selected in [([], ["cpp", "cp3"]), (["--lang", "cp3"], ["cp3"])]:
            with self.subTest(options=options), tempfile.TemporaryDirectory() as directory, \
                 patch.dict("os.environ", BENCH_CASE_DIR=directory), \
                 patch.object(runner, "BUILD", Path(directory)), \
                 patch.object(runner, "CURRENT_LANGUAGES", []), \
                 patch.object(runner, "_lang_ok", return_value=True), \
                 patch.object(sys, "argv", ["runner", "--reps", "7", *options]), \
                 patch.object(runner, "run_compute_trial", return_value={}) as run, \
                 redirect_stdout(io.StringIO()):
                self.assertEqual(runner.compute_case_main(config), 0)
                self.assertEqual([call.args[0] for call in run.call_args_list], selected)
                for call in run.call_args_list:
                    self.assertEqual(call.args[1:3], ("sample", 7))
                    self.assertEqual(call.kwargs["expected"], "42")

    def test_http_repetitions_keep_route_medians_separate(self):
        def trial(rps, latencies, route, index):
            return {"variant": route, "boot_ms": 5, "rps": rps,
                    "latencies": latencies, "peak_rss_mb": None,
                    "build_ms": 12 if index == 0 else None,
                    "attempts": 1, "successful_runs": 1,
                    "requests": rps * 10, "errors": index, "note": "load=k6"}

        samples = [[trial(rps, [1, 7] if index == 0 else [4], "db", index),
                    trial(rps * 2, [8], "queries", index)]
                   for index, rps in enumerate((30, 10, 20))]
        with redirect_stderr(io.StringIO()):
            results = runner.repeat_http_trials(3, iter(samples).__next__)

        db, queries = results
        self.assertEqual(db["runs_rps"], [30, 10, 20])
        self.assertEqual((db["rps"], queries["rps"]), (20, 40))
        self.assertEqual((db["p50"], db["build_ms"], db["errors"]), (4, 12, 3))
        self.assertEqual((db["attempts"], db["successful_runs"], db["requests"]), (3, 3, 600))

    def test_http_invalid_body_or_partial_run_cannot_rank(self):
        metrics = {
            "http_reqs": {"values": {"count": 28392, "rate": 2839.2}},
            "http_req_duration": {"values": {"med": 1, "p(95)": 4}},
            "http_req_failed": {"values": {"rate": 0}},
            "checks": {"values": {"passes": 237, "fails": 28155}},
        }
        invalid = industry_http.parse(metrics)
        self.assertEqual((invalid["requests"], invalid["errors"], invalid["rps"]), (237, 28155, None))
        metrics["checks"]["values"]["fails"] = 0
        with self.assertRaises(ValueError):
            industry_http.parse(metrics)
        good = dict(requests=4000, errors=0, rps=400, successful_runs=1, boot_ms=4,
                    p50=3, p95=6, peak_rss_mb=12, note="load=k6")
        failed = dict(good, **invalid, successful_runs=0)
        for group in ([good, good, failed], [good, good]):
            summary = industry_http.summarize(group, 3)
            self.assertEqual(summary["successful_runs"], 2)
            self.assertIsNone(summary["rps"])
            self.assertIsNone(summary["p95"])

    def test_published_median_must_match_all_trials(self):
        base = dict(language="js", variant="plain-json", errors=0, note="load=k6",
                    requests=100, successful_runs=1, boot_ms=1, p50=1.5, p95=4)
        rows = [dict(base, rps=v) for v in (100, 200, 300)]
        summary = industry_http.summarize(rows, 3)
        self.assertTrue(verified_trials(summary, 3))
        self.assertFalse(verified_trials(dict(summary, rps=300), 3))
        self.assertFalse(verified_trials(dict(summary, requests=100), 3))
        self.assertFalse(verified_trials(summary, 4))
        rows[1]["variant"] = "plain-plaintext"
        self.assertFalse(verified_trials(summary, 3))

    def test_industry_selection_includes_every_suite(self):
        groups = industry_suite.catalog()
        self.assertEqual(set(groups), {p.name for p in industry_suite.CASES.iterdir()
                                       if p.is_dir() and not p.name.startswith((".", "_"))})
        chosen = industry_suite.select(groups, "kostya,wrk2/plain,tech-empower/cache")
        self.assertIn("kostya/mandel-b", chosen)
        self.assertIn("wrk2/plain", chosen)
        self.assertIn("tech-empower/cache", chosen)
        self.assertNotIn("tech-empower/plain", chosen)

    def test_case_sync_preserves_cached_node_dependencies(self):
        with tempfile.TemporaryDirectory() as folder:
            root = Path(folder)
            source = root / "source"
            source.mkdir()
            (source / "main.mjs").write_text("import 'express';\n", encoding="utf-8")
            cache = root / "cache"
            dependency = cache / "node_modules" / "express" / "index.js"
            dependency.parent.mkdir(parents=True)
            dependency.write_text("module.exports = {};\n", encoding="utf-8")
            (cache / "stale.mjs").touch()

            _sync_case(source, cache)

            self.assertTrue((cache / "main.mjs").is_file())
            self.assertTrue(dependency.is_file())
            self.assertFalse((cache / "stale.mjs").exists())

    def test_invalid_flag_explains_options_in_both_launchers(self):
        for suite in ("custom", "industry"):
            with self.subTest(suite=suite):
                launcher = runner.HERE.parent / suite / "run_benchmark.py"
                result = subprocess.run([sys.executable, str(launcher), "--a"],
                                        capture_output=True, text=True, timeout=20)
                self.assertEqual(result.returncode, 2)
                self.assertIn("unrecognized arguments: --a", result.stderr)
                self.assertIn("Run only these comma-separated case names", result.stderr)
                self.assertIn("Skip these comma-separated case names", result.stderr)
                self.assertIn("in seconds (default: 10)", " ".join(result.stderr.split()))
                self.assertIn(f"./cp3dev benchmark {suite} --only", result.stderr)

    def test_tech_empower_refreshes_one_case_without_replacing_others(self):
        with tempfile.TemporaryDirectory() as folder:
            result_path = Path(folder) / "results.md"
            case = {"rows": [{"language": "cp3", "variant": "plain", "rps": 25,
                              "requests": 100, "errors": 0, "note": "load=k6",
                              "attempts": 3, "successful_runs": 3}]}
            self.assertTrue(record_tech_empower("plain", case, 4, 20, destination=result_path))
            case["rows"][0]["variant"] = "postgres-queries"
            self.assertTrue(record_tech_empower("postgres", case, 4, 20, destination=result_path))
            case["rows"][0].update(variant="plain", rps=30)
            self.assertTrue(record_tech_empower("plain", case, 5, 30, destination=result_path))
            text = result_path.read_text(encoding="utf-8")
            self.assertEqual(text.count("<!-- test:tech-empower-plain:start -->"), 1)
            self.assertIn("| plaintext | /plaintext | ok | 30 |", text)
            self.assertIn("| queries | /queries?queries=20 | ok | 25 |", text)
            self.assertIn("duration: 5s; concurrency: 30", text)
            self.assertFalse(record_tech_empower("plain", {"rows": []}, 4, 20, destination=result_path))
            self.assertEqual(result_path.read_text(encoding="utf-8"), text)

    def test_discovery_keeps_suites_separate(self):
        custom = discover_cases(("custom",))
        industry = discover_cases(("industry",))
        self.assertIn("buffer-move", [case.name for case in custom])
        self.assertIn("shipping-quotes", [case.name for case in custom])
        self.assertTrue({"plain", "postgres", "cache"} <= {case.name for case in industry})
        self.assertTrue(all(case.root_name == "custom" for case in custom))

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
        with tempfile.TemporaryDirectory() as folder:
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
