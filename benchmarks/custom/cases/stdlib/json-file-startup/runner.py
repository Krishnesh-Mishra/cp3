#!/usr/bin/env python3
"""Run the JSON file startup benchmark with the custom compute runner."""

import json
from pathlib import Path

import benchlib
from langs import COMPUTE_LANGUAGES

FIXTURE = Path(__file__).with_name("sample.json")

CONFIG = {
    "name": "json-file-startup",
    "relpath": "stdlib/json-file-startup",
    "kind": "compute",
    "expected": json.dumps(json.loads(FIXTURE.read_text(encoding="utf-8")), separators=(",", ":")),
    "languages": [*COMPUTE_LANGUAGES, "dotnet"],
}

if __name__ == "__main__":
    raise SystemExit(benchlib.compute_case_main(CONFIG))
