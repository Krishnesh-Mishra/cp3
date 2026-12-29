#!/usr/bin/env python3
"""date-format case runner.

Build/run/measure logic lives in scripts/benchmarks/custom/benchlib.py; this file
only declares the case config. The suite copies this case into a per-run
cache and executes this runner there (cwd = case cache copy).
"""
import benchlib

CONFIG = {'name': 'date-format',
 'relpath': 'stdlib/date-format',
 'kind': 'compute',
 'expected': '796897',
 'languages': ['cpp', 'go', 'js', 'python', 'java', 'cp3'],
 'omit': {'rust': 'no timezone-aware date formatting in Rust std without a crate; adding chrono '
                  'compares dependencies'},
 'hello': False,
 'churn': False,
 'server': False}

if __name__ == "__main__":
    raise SystemExit(benchlib.compute_case_main(CONFIG))
