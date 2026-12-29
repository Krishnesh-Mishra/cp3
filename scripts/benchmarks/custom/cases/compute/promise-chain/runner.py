#!/usr/bin/env python3
"""promise-chain case runner.

Build/run/measure logic lives in scripts/benchmarks/custom/benchlib.py; this file
only declares the case config. The suite copies this case into a per-run
cache and executes this runner there (cwd = case cache copy).
"""
import benchlib

CONFIG = {'name': 'promise-chain',
 'relpath': 'compute/promise-chain',
 'kind': 'compute',
 'expected': 'final=2000000\nside=2000000',
 'languages': ['cpp', 'rust', 'go', 'js', 'python', 'java', 'cp3'],
 'omit': {'goose': 'vendored Goose has no closures/function values and no '
                   'heap references for a self-referential future (see '
                   'callback-emitter: "Goose has no closures"); a then(fn) '
                   'future cannot be expressed, and an index-pool simulation '
                   'would hardcode the continuation instead of chaining it'},
 'hello': False,
 'churn': False,
 'server': False}

if __name__ == "__main__":
    raise SystemExit(benchlib.compute_case_main(CONFIG))
