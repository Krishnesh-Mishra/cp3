#!/usr/bin/env python3
"""interp case runner.

Build/run/measure logic lives in scripts/benchmarks/custom/benchlib.py; this file
only declares the case config. The suite copies this case into a per-run
cache and executes this runner there (cwd = case cache copy).
"""
import benchlib

CONFIG = {'name': 'interp',
 'relpath': 'dsa-object/interp',
 'kind': 'compute',
 'expected': '24\n914237',
 'languages': ['cpp', 'rust', 'go', 'js', 'python', 'java', 'cp3', 'goose'],
 'omit': {'rust': 'no virtual dispatch in Rust; enum + match is the idiomatic analogue (kept for '
                  'cross-language comparison but listed here to match exception-cost)',
          'go': 'no inheritance in Go; interface + type-switch is the idiomatic analogue',
          'goose': 'goose entry not authored for this task yet'},
 'hello': False,
 'churn': False,
 'server': False}

if __name__ == "__main__":
    raise SystemExit(benchlib.compute_case_main(CONFIG))
