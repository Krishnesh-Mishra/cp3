"""Exercise maintenance commands without changing the checkout's build tree."""
from contextlib import redirect_stdout
import io
import os
from pathlib import Path
import sys
import tempfile
import unittest
from unittest.mock import patch

from cp3dev import cli, workspace as w
from cp3dev.commands import benchmarks, organize, testing


class WorkspaceTests(unittest.TestCase):
    def setUp(self):
        folder = tempfile.TemporaryDirectory()
        self.addCleanup(folder.cleanup)
        self.root = Path(folder.name).resolve()
        self.build = self.root / "build"
        self.build.mkdir()
        for context in (patch.object(w, "ROOT", self.root), patch.object(w, "BUILD", self.build),
                        patch.object(w, "protected_worktrees", return_value=[]),
                        redirect_stdout(io.StringIO())):
            context.__enter__()
            self.addCleanup(context.__exit__, None, None, None)

    def test_finished_run_cleanup_requires_explicit_discard(self):
        for name, metadata in [("old", {}), ("active", {"keep_output": False}),
                               ("keep", {"finished": "now", "keep_output": True}),
                               ("discard", {"finished": "now", "keep_output": False})]:
            run = self.build / "benchmarks" / "runs" / name
            (run / "work").mkdir(parents=True)
            w.write_json(run / "cp3dev.json", metadata)
        self.assertEqual(cli.main(["clean", "benchmarks"]), 0)
        self.assertTrue((run / "work").exists())
        self.assertEqual(cli.main(["clean", "benchmarks", "--apply", "--yes"]), 0)
        for folder in run.parent.iterdir():
            self.assertEqual((folder / "work").exists(), folder.name != "discard")
            self.assertTrue((folder / "cp3dev.json").exists())

    def test_layout_round_trip(self):
        old = self.build / "game-official-fixtures"
        old.mkdir()
        (old / "sample").write_text("fixture")
        self.assertEqual(cli.main(["organize", "--layout", "--apply"]), 0)
        self.assertTrue((self.build / "cache/benchmarks/deps" / old.name / "sample").exists())
        plan, = organize.move_plans()
        self.assertEqual(cli.main(["organize", "--restore", plan, "--apply"]), 0)
        self.assertEqual((old / "sample").read_text(), "fixture")

    def test_preview_move_and_restore(self):
        log = self.build / "probe.log"
        log.write_bytes(b"test output")
        os.utime(log, (1000000000, 1000000000))
        self.assertEqual(cli.main(["organize"]), 0)
        self.assertTrue(log.exists())
        self.assertEqual(cli.main(["organize", "--apply"]), 0)
        self.assertFalse(log.exists())
        plan, = organize.move_plans()
        self.assertEqual(cli.main(["organize", "--restore", plan, "--apply"]), 0)
        self.assertEqual(log.read_bytes(), b"test output")

    def test_filtered_run_cleans_new_outputs_even_on_failure(self):
        areas = self.root / "tests/areas"
        state = areas / "executions/example/.cp3"
        kept = areas / "executions/other/.cp3/build"
        kept.mkdir(parents=True)
        compiler = self.root / "cp3c"
        compiler.touch()

        def failed_run(*args, **kwargs):
            for name in ("build", "cache", "out", "packages"):
                (state / name).mkdir(parents=True, exist_ok=True)
            (state / "lock.json").touch()
            return 7

        argv = ["test", "executions", "--filter", "example", "--cp3c", str(compiler)]
        with patch.object(testing, "run_python", failed_run):
            self.assertEqual(cli.main(argv), 7)
            self.assertEqual({p.name for p in state.iterdir()}, {"packages", "lock.json"})
            self.assertTrue(kept.is_dir())
            self.assertEqual(cli.main([*argv, "--keep-output"]), 7)
            self.assertTrue((state / "out").is_dir())

    def test_protected_worktree_prevents_archive(self):
        folder = self.build / "experiment"
        folder.mkdir()
        os.utime(folder, (1000000000, 1000000000))
        args = cli.parser().parse_args(["organize", "--archive", folder.name, "--apply"])
        with patch.object(w, "protected_worktrees", return_value=[folder / "checkout"]):
            with self.assertRaisesRegex(w.DevError, "worktree"):
                organize.organize(args)
        self.assertTrue(folder.is_dir())
        self.assertFalse(organize.move_plans())

    def test_cache_prune_preserves_dependencies(self):
        base = self.build / "cache" / "benchmarks"
        for child in ("custom", "industry", "deps"):
            (base / child).mkdir(parents=True)
        self.assertEqual(cli.main(["cache", "prune", "--apply", "--yes"]), 0)
        self.assertEqual(list(base.iterdir()), [base / "deps"])

    def test_benchmark_cleanup_preserves_reports(self):
        for keep in (True, False):
            run = self.build / str(keep)
            output = run / "work/output"
            output.mkdir(parents=True)
            (output / "actual.txt").write_text("ok")
            (output / "binary.exe").touch()
            args = cli.parser().parse_args(["bench", "standalone", "--case", "pcm-gain"])
            args.keep_output, args.extra = keep, []
            benchmarks.finish_work(run, args)
            self.assertEqual((run / "artifacts/actual.txt").read_text(), "ok")
            self.assertEqual(output.exists(), keep)


if __name__ == "__main__":
    unittest.main()
