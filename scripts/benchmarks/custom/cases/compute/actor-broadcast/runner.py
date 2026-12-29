#!/usr/bin/env python3
"""actor-broadcast case runner.

Build/run/measure logic lives in scripts/benchmarks/custom/benchlib.py; this file
only declares the case config. The suite copies this case into a per-run
cache and executes this runner there (cwd = case cache copy).
"""
import benchlib

CONFIG = {'name': 'actor-broadcast',
 'relpath': 'compute/actor-broadcast',
 'kind': 'compute',
 'expected': '30000\n540893951',
 'languages': ['go', 'js', 'python', 'java', 'cp3', 'goose'],
 'omit': {'cpp': 'no timers or event loop in the C++ standard library; a file would hand-roll both',
          'rust': 'no timers or executor in Rust std; adding tokio/async-std compares '
                  'dependencies'},
 'hello': False,
 'churn': False,
 'server': False}

if __name__ == "__main__":
    raise SystemExit(benchlib.compute_case_main(CONFIG))
