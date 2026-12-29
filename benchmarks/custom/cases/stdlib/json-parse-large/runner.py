#!/usr/bin/env python3
"""json-parse-large case runner.

Build/run/measure logic lives in scripts/benchmarks/custom/benchlib.py; this file
only declares the case config. The suite copies this case into a per-run
cache and executes this runner there (cwd = case cache copy).
"""
import benchlib

CONFIG = {'name': 'json-parse-large',
 'relpath': 'stdlib/json-parse-large',
 'kind': 'compute',
 'expected': '613781',
 'languages': ['go', 'js', 'python', 'java', 'cp3'],
 'omit': {'cpp': 'no JSON in the C++ standard library; a dependency-free file would vendor a '
                 'parser',
          'rust': 'no JSON in Rust std without a crate; adding serde_json compares dependencies'},
 'hello': False,
 'churn': False,
 'server': False}

if __name__ == "__main__":
    raise SystemExit(benchlib.compute_case_main(CONFIG))
