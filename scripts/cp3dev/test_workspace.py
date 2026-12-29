"""Exercise maintenance commands without changing the checkout's build tree."""
from contextlib import redirect_stdout
import io
import os
from pathlib import Path
import sys
import tempfile
import unittest
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from cp3dev import cli, workspace as w
from cp3dev.commands import organize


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


if __name__ == "__main__":
    unittest.main()
