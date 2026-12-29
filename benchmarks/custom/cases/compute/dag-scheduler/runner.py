#!/usr/bin/env python3
"""dag-scheduler case runner.

Build/run/measure logic lives in scripts/benchmarks/custom/benchlib.py; this file
only declares the case config. The suite copies this case into a per-run
cache and executes this runner there (cwd = case cache copy).
"""
import benchlib

CONFIG = {'name': 'dag-scheduler',
 'relpath': 'compute/dag-scheduler',
 'kind': 'compute',
 'expected': '884640088\n276470458',
 'languages': ['go', 'js', 'python', 'java', 'cp3'],
 'omit': {'cpp': 'no async task runtime in the C++ standard library; a wave '
                 'executor would hand-roll threads/event loop (std::thread per '
                 'wave task is not the lightweight task surface this row measures)',
          'rust': 'no async executor in Rust std; adding tokio/async-std compares '
                  'dependencies',
          'goose': 'vendored goose stdlib has thread_spawn over typed queues but no '
                   'async task/Promise surface and no shared mutable state across '
                   'threads; per-wave execution would be one thread spawn plus a '
                   'queue round trip per task'},
 'hello': False,
 'churn': False,
 'server': False}

if __name__ == "__main__":
    raise SystemExit(benchlib.compute_case_main(CONFIG))
