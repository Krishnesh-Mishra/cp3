#!/usr/bin/env python3
"""utf8-text case runner.

Build/run/measure logic lives in scripts/benchmarks/custom/benchlib.py; this file
only declares the case config. The suite copies this case into a per-run
cache and executes this runner there (cwd = case cache copy).
"""
import benchlib

CONFIG = {'name': 'utf8-text',
 'relpath': 'dsa-string/utf8-text',
 'kind': 'compute',
 'expected': '78156718',
 'languages': ['cpp', 'rust', 'go', 'js', 'python', 'java', 'cp3'],
 'omit': {},
 'hello': False,
 'churn': False,
 'server': False}

if __name__ == "__main__":
    raise SystemExit(benchlib.compute_case_main(CONFIG))
