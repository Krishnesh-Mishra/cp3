#!/usr/bin/env python3
"""async-task-density case runner.

Build/run/measure logic lives in scripts/benchmarks/custom/benchlib.py; this file
only declares the case config. The suite copies this case into a per-run
cache and executes this runner there (cwd = case cache copy).
"""
import benchlib

CONFIG = {'name': 'async-task-density',
 'relpath': 'memory/async-task-density',
 'kind': 'compute',
 'expected': '80000\n462999973',
 'languages': ['go', 'js', 'python', 'java', 'cp3'],
 'omit': {'cpp': 'no timers or event loop in the C++ standard library; a file would hand-roll both, and 80,000 concurrent frames would need 80,000 OS threads',
          'rust': 'no timers or executor in Rust std; adding tokio/async-std compares '
                  'dependencies, and 80,000 concurrent frames would need 80,000 OS '
                  'threads in std',
          'goose': 'no async/await coroutine surface in the vendored goose stdlib; '
                   'the existing goose async entry (bounded-async-queue) uses '
                   'thread_spawn OS-thread workers with typed queues (6 threads), '
                   'so 80,000 concurrent frames are infeasible'},
 'hello': False,
 'churn': False,
 'server': False}

if __name__ == "__main__":
    raise SystemExit(benchlib.compute_case_main(CONFIG))
