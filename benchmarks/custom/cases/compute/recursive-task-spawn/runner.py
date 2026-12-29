#!/usr/bin/env python3
"""recursive-task-spawn case runner.

Build/run/measure logic lives in scripts/benchmarks/custom/benchlib.py; this file
only declares the case config. The suite copies this case into a per-run
cache and executes this runner there (cwd = case cache copy).
"""
import benchlib

CONFIG = {'name': 'recursive-task-spawn',
 'relpath': 'compute/recursive-task-spawn',
 'kind': 'compute',
 'expected': 'phaseA=599700820\nphaseB=0',
 'languages': ['go', 'js', 'python', 'java', 'cp3'],
 'omit': {'cpp': 'no timers or executor in the C++ standard library; a file would hand-roll both, and std::thread per task is infeasible at 88,573 tasks',
          'rust': 'no timers or executor in Rust std; adding tokio/async-std compares '
                  'dependencies, and std::thread per task is infeasible at 88,573 tasks',
          'goose': 'vendored stdlib has only blocking os.sleep_ms, no timer scheduler '
                   'or lightweight tasks; thread-per-task at 88,573 nodes is infeasible'},
 'hello': False,
 'churn': False,
 'server': False}

if __name__ == "__main__":
    raise SystemExit(benchlib.compute_case_main(CONFIG))
