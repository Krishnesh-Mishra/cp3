#!/usr/bin/env python3
"""subprocess-streaming case runner.

Build/run/measure logic lives in scripts/benchmarks/custom/benchlib.py; this file
only declares the case config. The suite copies this case into a per-run
cache and executes this runner there (cwd = case cache copy).
"""
import benchlib

CONFIG = {'name': 'subprocess-streaming',
 'relpath': 'stdlib/subprocess-streaming',
 'kind': 'compute',
 'expected': 'stdout_bytes=331 stderr_bytes=331 byte_fold=41634 exit3_count=48 killed_nonzero=1',
 'languages': ['cpp', 'rust', 'go', 'js', 'python', 'java', 'cp3', 'goose'],
 'omit': {'goose': 'vendored goose stdlib has no process spawn or pipe-streaming surface '
                   '(scripts/benchmarks/custom/goose/stdlib/os.goose covers files, env, stdio '
                   'and time only; there is no process module)'},
 'hello': False,
 'churn': False,
 'server': False}

if __name__ == "__main__":
    raise SystemExit(benchlib.compute_case_main(CONFIG))
