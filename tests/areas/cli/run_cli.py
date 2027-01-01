"""Run CLI, package resolution, and native-project checks."""

import argparse
from pathlib import Path
import sys

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parents[1] / "runner"))
from area_checks import run_checks

if __name__ == "__main__":
    options = argparse.ArgumentParser(add_help=False)
    options.add_argument("--stage", type=Path)
    options.add_argument("--run-watch", action="store_true")
    options.add_argument("--command-filter", help="Run matching command cases, including slow ones")
    options.add_argument("--command-jobs", type=int, help="Limit concurrent CLI command cases")
    options.add_argument("--command-timeout", type=float, help="Default timeout per CLI command case in seconds")
    args, remaining = options.parse_known_args()
    cases = HERE / "cases"
    commands = cases / "commands/cli_tests.py"
    if args.command_filter:
        commands = (commands, "--full", "--filter", args.command_filter)
        if not any(arg == "--filter" or arg.startswith("--filter=") for arg in remaining):
            remaining.extend(["--filter", "commands"])
    for flag, value in (("--jobs", args.command_jobs), ("--timeout", args.command_timeout)):
        if value is not None:
            command_args = commands if isinstance(commands, tuple) else (commands,)
            commands = (*command_args, flag, str(value))
    scenarios = cases / "packages/scenarios"
    package_runner = scenarios / "v0.2.5/runner.py"
    distribution = cases / "distribution/verify_distribution.py"
    watch = cases / "development/run_watch.py"
    sys.exit(run_checks({
        "commands": commands,
        "run-command": (
            HERE.parents[1] / "runner/run_tests.py", "--cases", cases / "run-command",
            "--no-package-tests",
        ),
        "debugger": cases / "debugger/dap_check.py",
        "development": cases / "development/v0.2.5/runner.py",
        "development-watch": (watch, "--run") if args.run_watch else watch,
        "distribution": (distribution, "--stage", args.stage) if args.stage else distribution,
        "native-projects": cases / "native-projects/native_projects_check.py",
        "native-only": cases / "native-projects/native_only_check.py",
        "scoped-github": cases / "packages/scoped_github_check.py",
        "scoped-packages": cases / "packages/scoped_packages_check.py",
        "package-scenarios-v0.2.5": package_runner,
        "package-scenarios-v0.2.6": (package_runner, "--cases", scenarios / "v0.2.6/cases"),
        "package-scenarios-v0.3.0": (package_runner, "--cases", scenarios / "v0.3.0/cases"),
    }, argv=remaining, skip_codes={"debugger": frozenset({3})}))
