"""Run a named collection of Python integration checks."""

import argparse
import json
from pathlib import Path
import subprocess
import sys

from run_tests import _find_compiler


def run_checks(checks: dict[str, Path | tuple[Path | str, ...]], *,
               argv: list[str] | None = None,
               skip_codes: dict[str, frozenset[int]] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--cp3c", type=Path)
    parser.add_argument("--filter", default="")
    parser.add_argument("--list-cases", action="store_true")
    parser.add_argument("--json", action="store_true")
    args = parser.parse_args(argv)
    filters = [part.strip() for part in args.filter.split(",") if part.strip()]
    selected = {name: path for name, path in checks.items()
                if not filters or any(part in name for part in filters)}
    if args.list_cases:
        print(json.dumps(list(selected), indent=2) if args.json else "\n".join(selected))
        return 0
    if not selected:
        parser.error("no checks matched")
    compiler = args.cp3c or _find_compiler()
    if not compiler or not compiler.is_file():
        parser.error("compiler not found; pass --cp3c")

    results = []
    for name, command in selected.items():
        if isinstance(command, Path):
            command = (command,)
        if not args.json:
            print(f"== {name} ==", flush=True)
        try:
            result = subprocess.run(
                [sys.executable, *(str(argument) for argument in command),
                 "--cp3c", str(compiler.resolve())],
                capture_output=args.json, text=True, errors="replace",
            )
        except OSError as error:
            if not args.json:
                print(f"FAIL {name}: {error}", file=sys.stderr)
            results.append({"case": name, "status": "failed", "exitCode": 1,
                            "detail": str(error)})
            continue
        if result.returncode == 130:
            return 130
        status = "passed" if result.returncode == 0 else (
            "skipped" if result.returncode in (skip_codes or {}).get(name, ()) else "failed"
        )
        results.append({
            "case": name, "status": status,
            "exitCode": result.returncode,
            **({"stdout": result.stdout, "stderr": result.stderr} if args.json else {}),
        })
    if args.json:
        print(json.dumps(results, indent=2))
    return int(any(result["status"] == "failed" for result in results))
