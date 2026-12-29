#!/usr/bin/env python3
"""async-task-churn case runner.

Build/run/measure logic lives in scripts/benchmarks/custom/benchlib.py; this file
only declares the case config. The suite copies this case into a per-run
cache and executes this runner there (cwd = case cache copy).
"""
import benchlib

CONFIG = {'name': 'async-task-churn',
 'relpath': 'compute/async-task-churn',
 'kind': 'compute',
 'expected': '242898696',
 'languages': ['go', 'js', 'python', 'java', 'cp3'],
 'omit': {'cpp': 'no executor or event loop in the C++ standard library; a '
                 'stdlib-only file would hand-roll a scheduler, and '
                 'thread-per-iteration at 600,000 sequential iterations is a '
                 'different mechanism',
          'rust': 'no executor in Rust std; adding tokio/async-std compares '
                  'dependencies, and thread-per-iteration at 600,000 '
                  'sequential iterations is a different mechanism',
          'goose': 'no async/await coroutine surface in the vendored goose '
                   'stdlib; the existing goose async entry '
                   '(bounded-async-queue) uses thread_spawn OS-thread '
                   'workers with typed queues (6 threads), so 600,000 '
                   'sequential fresh OS-thread tasks are a different, '
                   'infeasible mechanism'},
 'hello': False,
 'churn': False,
 'server': False}

if __name__ == "__main__":
    raise SystemExit(benchlib.compute_case_main(CONFIG))
