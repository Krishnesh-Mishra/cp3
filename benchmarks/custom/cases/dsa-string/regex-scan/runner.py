#!/usr/bin/env python3
"""regex-scan case runner.

Build/run/measure logic lives in scripts/benchmarks/custom/benchlib.py; this file
only declares the case config. The suite copies this case into a per-run
cache and executes this runner there (cwd = case cache copy).
"""
import benchlib

CONFIG = {'name': 'regex-scan',
 'relpath': 'dsa-string/regex-scan',
 'kind': 'compute',
 'expected': '735703090',
 'languages': ['cpp', 'go', 'js', 'python', 'java', 'cp3'],
 'omit': {'rust': 'no regex engine in Rust std; adding the regex crate compares dependencies'},
 'hello': False,
 'churn': False,
 'server': False}

if __name__ == "__main__":
    raise SystemExit(benchlib.compute_case_main(CONFIG))
