#!/usr/bin/env python3
"""giant-repo-dev-reload case runner.

Build/run/measure logic lives in scripts/benchmarks/custom/benchlib.py; this file
only declares the case config. The suite copies this case into a per-run
cache and executes this runner there (cwd = case cache copy).
"""
import benchlib

CONFIG = {'name': 'giant-repo-dev-reload',
 'relpath': 'compute/giant-repo-dev-reload',
 'kind': 'devreload',
 'expected': 'Hello, world!',
 'languages': ['cpp', 'rust', 'go', 'js', 'python', 'java', 'cp3'],
 'omit': {'goose': 'goose entry not authored for this task yet'},
 'hello': False,
 'churn': False,
 'server': False}

if __name__ == "__main__":
    raise SystemExit(benchlib.compute_case_main(CONFIG))
