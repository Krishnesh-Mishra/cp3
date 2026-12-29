#!/usr/bin/env python3
"""timer-density case runner.

Build/run/measure logic lives in scripts/benchmarks/custom/benchlib.py; this file
only declares the case config. The suite copies this case into a per-run
cache and executes this runner there (cwd = case cache copy).
"""
import benchlib

CONFIG = {'name': 'timer-density',
 'relpath': 'compute/timer-density',
 'kind': 'compute',
 'expected': 'fired=133333 sum=13333266667',
 'languages': ['go', 'js', 'python', 'java', 'cp3'],
 'omit': {'cpp': 'no timers or event loop in the C++ standard library; a file would hand-roll both',
          'rust': 'no timers or executor in Rust std; adding tokio/async-std compares '
                  'dependencies',
          'goose': 'vendored stdlib has only blocking os.sleep_ms, no timer scheduler; '
                   'thread-per-timer at 200,000 timers is infeasible'},
 'hello': False,
 'churn': False,
 'server': False}

if __name__ == "__main__":
    raise SystemExit(benchlib.compute_case_main(CONFIG))
