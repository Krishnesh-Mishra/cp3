"""Exercise wizard interactions using prompt_toolkit's virtual terminal."""

from contextlib import redirect_stdout
import io
import unittest
from unittest.mock import patch

from cp3dev import cli, workspace as w
from cp3dev.commands import docs


class WizardTests(unittest.TestCase):
    def test_keyboard_cleanup_choices(self):
        try:
            from prompt_toolkit.input import create_pipe_input
            from prompt_toolkit.output import DummyOutput
            from prompt_toolkit.application.current import create_app_session
        except ImportError:
            self.skipTest("Optional wizard dependencies are not installed")
        from cp3dev.ui import wizard
        for menu in ("test\rall\r", "bench\rcustom\rall\r\r\r"):
            for keep in (False, True):
                with self.subTest(menu=menu, keep=keep), create_pipe_input() as keys, create_app_session(
                        input=keys, output=DummyOutput()), redirect_stdout(io.StringIO()):
                    keys.send_text(menu + ("\x1b[B" if keep else "") + "\r\x04")
                    calls = []

                    def invoke(argv, **kwargs):
                        calls.append(argv)
                        raise EOFError

                    wizard.wizard(invoke)
                    self.assertEqual(len(calls), 1)
                    args = cli.parser().parse_args(calls[0])
                    self.assertEqual(args.keep_output, keep)

    def test_output_policy(self):
        try:
            from cp3dev.ui import wizard
        except ModuleNotFoundError:
            self.skipTest("Optional wizard dependencies are not installed")
        for argv in (["test", "executions"], ["benchmark", "custom"]):
            with patch.object(wizard, "choose", side_effect=lambda _, choices, **kw: choices[0]):
                self.assertEqual(wizard.output_policy(argv.copy()), argv)
            with patch.object(wizard, "choose", return_value="Keep for debugging"):
                self.assertEqual(wizard.output_policy([*argv, "--", "x"]), [*argv, "--keep-output", "--", "x"])

    def test_docs_dev_prompt(self):
        try:
            from prompt_toolkit.input import create_pipe_input
            from prompt_toolkit.output import DummyOutput
            from prompt_toolkit.application.current import create_app_session
        except ImportError:
            self.skipTest("Optional wizard dependencies are not installed")
        from cp3dev.ui import wizard
        for flags in ("", "--port 3100"):
            with self.subTest(flags=flags), create_pipe_input() as keys, create_app_session(
                    input=keys, output=DummyOutput()), patch.object(w, "execute", return_value=0) as execute, \
                    patch.object(w, "command", return_value="npm"), redirect_stdout(io.StringIO()):
                keys.send_text("docu\rdev\r" + flags + "\r\x04")
                self.assertEqual(wizard.wizard(cli.main), 0)
                expected = ["npm", "run", "dev"]
                if flags:
                    expected.extend(["--", "--port", "3100"])
                execute.assert_called_once_with(expected, cwd=docs.SITE, dry_run=False)
