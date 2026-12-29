#!/usr/bin/env python3
"""refcount-churn case runner.

Build/run/measure logic lives in scripts/benchmarks/custom/benchlib.py; this file
only declares the case config. The suite copies this case into a per-run
cache and executes this runner there (cwd = case cache copy).
"""
import benchlib

CONFIG = {'name': 'refcount-churn',
 'relpath': 'memory/refcount-churn',
 'kind': 'compute',
 'expected': '772673190',
 'languages': ['cpp', 'rust', 'go', 'js', 'python', 'java', 'cp3', 'goose'],
 'omit': {'goose': 'goose has no storable shared heap references (value structs; T& is a borrow into an array/local only), so a ring of pool entries would store copies/indices and exercise no retain/release; omitted rather than mis-measured'},
 'hello': False,
 'churn': False,
 'server': False}

if __name__ == "__main__":
    raise SystemExit(benchlib.compute_case_main(CONFIG))
