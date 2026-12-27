#!/usr/bin/env python3
"""Run the industry suite; pass a suite name for upstream-specific launchers."""
from pathlib import Path
import subprocess
import sys

HERE = Path(__file__).resolve().parent
CASES = HERE.parent / "cases"
SHARED = HERE.parents[1] / "custom" / "runner"
LAUNCHERS = {}
for case in sorted(CASES.iterdir()):
    if case.is_dir():
        for name in ("run.py", "verify.py"):
            if (case / name).is_file():
                LAUNCHERS[case.name] = name
                break


def main():
    # On Windows, a redirected PowerShell stream can default to cp1252.
    for stream in (sys.stdout, sys.stderr):
        if hasattr(stream, "reconfigure"):
            stream.reconfigure(encoding="utf-8")
    args = sys.argv[1:]
    if args and args[0] in LAUNCHERS:
        suite = args[0]
        return subprocess.call([sys.executable, str(CASES / suite / LAUNCHERS[suite]), *args[1:]])
    if args and args[0] == "tech-empower":
        sys.argv.pop(1)
        sys.path.insert(0, str(SHARED))
        from run_suite import main as run_suite
        return run_suite("industry")
    from industry_suite import run
    return run(args)


if __name__ == "__main__":
    sys.exit(main())
