#!/usr/bin/env python3
"""async-cancellation case runner.

Build/run/measure logic lives in scripts/benchmarks/custom/benchlib.py; this file
only declares the case config. The suite copies this case into a per-run
cache and executes this runner there (cwd = case cache copy).
"""
import benchlib

CONFIG = {'name': 'async-cancellation',
 'relpath': 'compute/async-cancellation',
 'kind': 'compute',
 'expected': 'fired_sum=625000000\ncancelled=25000\nfinally=50000',
 'languages': ['go', 'js', 'python', 'java', 'cp3'],
 'omit': {'cpp': 'no timers or event loop in the C++ standard library; a file would hand-roll both',
          'rust': 'no timers or executor in Rust std; adding tokio/async-std compares '
                  'dependencies',
          'goose': 'vendored stdlib has only blocking os.sleep_ms, no timer scheduler '
                   'or task/thread surface; 50,000 concurrent cancellable waits are '
                   'infeasible on a single blocking thread'},
 'hello': False,
 'churn': False,
 'server': False}

if __name__ == "__main__":
    raise SystemExit(benchlib.compute_case_main(CONFIG))
