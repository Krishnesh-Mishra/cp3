#!/usr/bin/env python3
"""Exercise overlapping moves of a signed scalar rank window."""
import benchlib

CONFIG = {
    "name": "rolling-rank-window",
    "relpath": "dsa-array/rolling-rank-window",
    "kind": "compute",
    "expected": "473258\n-248792",
    "languages": ["cpp", "rust", "go", "js", "python", "java", "cp3"],
}

if __name__ == "__main__":
    raise SystemExit(benchlib.compute_case_main(CONFIG))
