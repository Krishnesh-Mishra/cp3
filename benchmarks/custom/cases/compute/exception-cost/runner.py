#!/usr/bin/env python3
"""exception-cost case runner.

Build/run/measure logic lives in scripts/benchmarks/custom/benchlib.py; this file
only declares the case config. The suite copies this case into a per-run
cache and executes this runner there (cwd = case cache copy).
"""
import benchlib

CONFIG = {'name': 'exception-cost',
 'relpath': 'compute/exception-cost',
 'kind': 'compute',
 'expected': '446742259 446742259',
 'languages': ['cpp', 'js', 'python', 'java', 'cp3'],
 'omit': {'rust': 'no exceptions in Rust; Result is the returned-value path, not throw/catch',
          'go': 'no exceptions in Go; error values are the returned-value path, not throw/catch'},
 'hello': False,
 'churn': False,
 'server': False}

if __name__ == "__main__":
    raise SystemExit(benchlib.compute_case_main(CONFIG))
