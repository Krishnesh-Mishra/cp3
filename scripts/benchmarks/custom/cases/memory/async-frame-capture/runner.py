#!/usr/bin/env python3
"""async-frame-capture case runner.

Build/run/measure logic lives in scripts/benchmarks/custom/benchlib.py; this file
only declares the case config. The suite copies this case into a per-run
cache and executes this runner there (cwd = case cache copy).
"""
import benchlib

CONFIG = {'name': 'async-frame-capture',
 'relpath': 'memory/async-frame-capture',
 'kind': 'compute',
 'expected': '795404',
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
