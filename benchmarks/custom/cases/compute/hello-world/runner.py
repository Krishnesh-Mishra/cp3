#!/usr/bin/env python3
"""hello-world case runner.

Build/run/measure logic lives in scripts/benchmarks/custom/benchlib.py; this file
only declares the case config. The suite copies this case into a per-run
cache and executes this runner there (cwd = case cache copy).
"""
import benchlib

CONFIG = {'name': 'hello-world',
 'relpath': 'compute/hello-world',
 'kind': 'compute',
 'expected': 'Hello, world!',
 'languages': ['cpp', 'rust', 'go', 'js', 'python', 'java', 'cp3'],
 'omit': {},
 'hello': True,
 'churn': False,
 'server': False}

if __name__ == "__main__":
    raise SystemExit(benchlib.compute_case_main(CONFIG))
