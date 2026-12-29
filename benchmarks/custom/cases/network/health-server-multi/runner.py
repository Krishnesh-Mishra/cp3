#!/usr/bin/env python3
"""health-server-multi case runner.

Build/run/measure logic lives in scripts/benchmarks/custom/benchlib.py; this file
only declares the case config. The suite copies this case into a per-run
cache and executes this runner there (cwd = case cache copy).
"""
import benchlib

CONFIG = {'name': 'health-server-multi',
 'relpath': 'network/health-server-multi',
 'kind': 'server',
 'expected': None,
 'languages': ['cpp', 'rust', 'go', 'js', 'js-fastify', 'python', 'java', 'dotnet', 'cp3'],
 'omit': {},
 'hello': False,
 'churn': False,
 'server': True}

if __name__ == "__main__":
    raise SystemExit(benchlib.server_case_main(CONFIG))
