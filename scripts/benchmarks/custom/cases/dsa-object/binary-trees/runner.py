#!/usr/bin/env python3
"""binary-trees case runner.

Build/run/measure logic lives in scripts/benchmarks/custom/benchlib.py; this file
only declares the case config. The suite copies this case into a per-run
cache and executes this runner there (cwd = case cache copy).
"""
import benchlib

CONFIG = {'name': 'binary-trees',
 'relpath': 'dsa-object/binary-trees',
 'kind': 'compute',
 'expected': '1348958',
 'languages': ['cpp', 'rust', 'go', 'js', 'python', 'java', 'cp3'],
 'omit': {},
 'hello': False,
 'churn': False,
 'server': False}

if __name__ == "__main__":
    raise SystemExit(benchlib.compute_case_main(CONFIG))
