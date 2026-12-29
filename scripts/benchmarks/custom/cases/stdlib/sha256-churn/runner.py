#!/usr/bin/env python3
"""sha256-churn case runner.

Build/run/measure logic lives in scripts/benchmarks/custom/benchlib.py; this file
only declares the case config. The suite copies this case into a per-run
cache and executes this runner there (cwd = case cache copy).
"""
import benchlib

CONFIG = {'name': 'sha256-churn',
 'relpath': 'stdlib/sha256-churn',
 'kind': 'compute',
 'expected': '218229',
 'languages': ['go', 'js', 'python', 'java', 'cp3'],
 'omit': {'cpp': 'no SHA-256 in the C++ standard library; vendoring a hash implementation compares '
                 'dependencies',
          'rust': 'no SHA-256 in Rust std without a crate; adding sha2 compares dependencies'},
 'hello': False,
 'churn': False,
 'server': False}

if __name__ == "__main__":
    raise SystemExit(benchlib.compute_case_main(CONFIG))
