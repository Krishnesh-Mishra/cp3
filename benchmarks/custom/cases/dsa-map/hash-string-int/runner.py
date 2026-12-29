#!/usr/bin/env python3
"""hash-string-int case runner.

Build/run/measure logic lives in scripts/benchmarks/custom/benchlib.py; this file
only declares the case config. The suite copies this case into a per-run
cache and executes this runner there (cwd = case cache copy).
"""
import benchlib

CONFIG = {'name': 'hash-string-int',
 'relpath': 'dsa-map/hash-string-int',
 'kind': 'compute',
 'expected': '181169\n34992',
 'languages': ['cpp', 'rust', 'go', 'js', 'python', 'java', 'cp3', 'goose'],
 'omit': {},
 'hello': False,
 'churn': False,
 'server': False}

if __name__ == "__main__":
    raise SystemExit(benchlib.compute_case_main(CONFIG))
