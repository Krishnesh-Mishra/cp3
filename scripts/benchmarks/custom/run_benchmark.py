#!/usr/bin/env python3
"""Run the custom benchmark suite. Use --help for options and examples."""
import os
import sys
from pathlib import Path


def main() -> int:
    cache = Path(__file__).resolve().parents[3] / "build/cache/python"
    sys.pycache_prefix = os.environ.setdefault("PYTHONPYCACHEPREFIX", str(cache))
    from run_suite import main as run_suite

    return run_suite("custom")


if __name__ == "__main__":
    sys.exit(main())
