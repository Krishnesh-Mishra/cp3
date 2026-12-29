"""Exercise the registered CLI and compiler selection without building a compiler."""

import os
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest
from unittest.mock import patch

from cp3dev import cli, workspace
from cp3dev.commands import benchmarks, compiler, docs, tools
from cp3dev.process import environment


class CommandTests(unittest.TestCase):
    def test_commands_have_handlers(self):
        parser = cli.parser()
        for command in (
            "init", "status", "doctor", "build", "compiler", "test", "bench", "benchmark",
            "results runs", "docs dev", "tool workspace-tests", "release verify",
            "scratch list", "organize", "clean tests", "cache stats", "version",
        ):
            with self.subTest(command=command):
                args = parser.parse_args(command.split())
                self.assertTrue(callable(args.handler))
        self.assertIs(parser.parse_args(["bench"]).handler, benchmarks.run)
        self.assertIs(parser.parse_args(["docs", "build"]).handler, docs.run)

    def test_tool_paths_exist(self):
        for name, path in tools.TOOLS.items():
            with self.subTest(name=name):
                self.assertTrue((workspace.ROOT / path).is_file(), path)

    def test_no_wizard_dependency_for_direct_commands(self):
        result = subprocess.run(
            [sys.executable, "-B", "-S", "-m", "cp3dev", "--help"],
            cwd=workspace.ROOT / "scripts", capture_output=True, text=True,
        )
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertIn("benchmark", result.stdout)

    def test_environment_is_scoped_to_child_processes(self):
        parser = cli.parser()
        with tempfile.TemporaryDirectory() as directory:
            one = Path(directory).resolve() / "compiler one"
            two = one.with_name("compiler two")
            one.touch()
            two.touch()
            with patch.dict(os.environ, CP3C=str(one)):
                original_path = os.environ["PATH"]
                for name in ("test", "bench", "compiler"):
                    self.assertEqual(compiler.compiler_for(parser.parse_args([name])), one)
                    args = parser.parse_args([name, "--cp3c", str(two)])
                    self.assertEqual(compiler.compiler_for(args), two)
                child = environment(two)
                self.assertEqual(child["CP3_ROOT"], str(workspace.ROOT))
                self.assertEqual(child["CP3C"], str(two))
                self.assertEqual(child["PATH"].split(os.pathsep)[0], str(two.parent))
                self.assertEqual(os.environ["PATH"], original_path)
                self.assertEqual(os.environ["CP3C"], str(one))
