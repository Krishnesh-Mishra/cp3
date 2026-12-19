#!/usr/bin/env python3
"""The one command that runs the whole benchmark suite.

    python benchmarks/custom/runner/run_benchmark.py

This is a thin forwarding wrapper: it passes every argument straight through
to the engine, benchmarks/custom/runner/run_suite.py, which builds, runs and measures
every benchmark task on this machine and prints the full comparison. The
engine is the only implementation; this wrapper exists so the suite has one
documented entry point.

Useful flags (documented in benchmarks/README.md):
    --only <task[,task...]>   run a subset of tasks
    --reps N                  independent compute and HTTP trials per entry
    --cp3c PATH               cp3 compiler binary (default: the platform's canonical
                            build tree — build/windows-release/bin/cp3c.exe on
                            Windows, build/linux-release/bin/cp3c elsewhere;
                            auto-built if missing)
    --strict                  exit 1 when the gate prints any WARN or BIG WARN
    --hello-reps N            hello-world runs (default 15; best and median)
    --churn-scale VALUE       string-churn scale: default, stress or an integer
    --results DIR             tee the raw output into DIR/run.txt + DIR/meta.txt

Examples:
    python benchmarks/custom/runner/run_benchmark.py
    python benchmarks/custom/runner/run_benchmark.py --only hello-world,string-churn
    python benchmarks/custom/runner/run_benchmark.py --churn-scale stress
    python benchmarks/custom/runner/run_benchmark.py --reps 3 --cp3c build/windows-release/bin/cp3c.exe --strict
"""
from __future__ import annotations

import os
import subprocess
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
BENCHMARKS = HERE.parent
ENGINE = HERE / "run_suite.py"
PYCACHE = HERE / ".cache" / "pycache"


def main() -> int:
    env = os.environ.copy()
    env.setdefault("PYTHONPYCACHEPREFIX", str(PYCACHE))
    proc = subprocess.Popen([sys.executable, str(ENGINE), *sys.argv[1:]], env=env)
    try:
        return proc.wait()
    except KeyboardInterrupt:
        try:
            return proc.wait(timeout=60)
        except (KeyboardInterrupt, subprocess.TimeoutExpired):
            proc.kill()
            return 130


if __name__ == "__main__":
    sys.exit(main())
