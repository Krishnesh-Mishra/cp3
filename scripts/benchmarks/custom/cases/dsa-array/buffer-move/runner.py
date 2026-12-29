#!/usr/bin/env python3
"""Measure overlap-safe byte window moves over fixed mutable buffers."""
import benchlib

CONFIG = {
    "name": "buffer-move",
    "relpath": "dsa-array/buffer-move",
    "kind": "compute",
    "expected": "257668282\n383339895",
    "languages": ["cpp", "rust", "go", "js", "python", "java", "cp3", "goose"],
}
if __name__ == "__main__":
    raise SystemExit(benchlib.compute_case_main(CONFIG))
