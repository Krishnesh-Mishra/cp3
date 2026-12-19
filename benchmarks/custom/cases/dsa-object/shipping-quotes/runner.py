#!/usr/bin/env python3
"""Case definition; shared runner handles builds and measurements."""
import benchlib

CONFIG = {
    "name": "shipping-quotes",
    "relpath": "dsa-object/shipping-quotes",
    "kind": "compute",
    "expected": "4919964972",
    "languages": ["cpp", "rust", "go", "js", "python", "java", "cp3", "goose"],
    "omit": {},
    "hello": False,
    "churn": False,
    "server": False,
}

if __name__ == "__main__":
    raise SystemExit(benchlib.compute_case_main(CONFIG))
