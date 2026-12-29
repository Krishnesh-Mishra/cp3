#!/usr/bin/env python3
"""os-probe case runner.

Build/run/measure logic lives in scripts/benchmarks/custom/benchlib.py; this file
only declares the case config. The suite copies this case into a per-run
cache and executes this runner there (cwd = case cache copy).
"""
import benchlib

CONFIG = {'name': 'os-probe',
 'relpath': 'stdlib/os-probe',
 'kind': 'compute',
 'expected': '208981',
 'languages': ['cpp', 'go', 'js', 'python', 'java', 'cp3'],
 'omit': {'rust': 'no hostname/platform probe in Rust std without libc or a crate; hand-rolling it '
                  'compares bindings'},
 'hello': False,
 'churn': False,
 'server': False}

if __name__ == "__main__":
    raise SystemExit(benchlib.compute_case_main(CONFIG))
