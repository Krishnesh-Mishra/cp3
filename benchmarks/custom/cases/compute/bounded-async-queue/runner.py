#!/usr/bin/env python3
"""bounded-async-queue case runner.

Build/run/measure logic lives in scripts/benchmarks/custom/benchlib.py; this file
only declares the case config. The suite copies this case into a per-run
cache and executes this runner there (cwd = case cache copy).
"""
import benchlib

CONFIG = {'name': 'bounded-async-queue',
 'relpath': 'compute/bounded-async-queue',
 'kind': 'compute',
 'expected': '1000000\n499999500000',
 'languages': ['cpp', 'rust', 'go', 'js', 'python', 'java', 'cp3', 'goose'],
 'omit': {},
 'hello': False,
 'churn': False,
 'server': False}

if __name__ == "__main__":
    raise SystemExit(benchlib.compute_case_main(CONFIG))
