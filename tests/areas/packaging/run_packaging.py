"""Verify an assembled CP3 distribution."""

import argparse
import json
from pathlib import Path
import subprocess
import sys

HERE = Path(__file__).resolve().parent


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--stage", type=Path, help="path to an assembled installation")
    parser.add_argument("--cp3c", type=Path, help="compiler inside an assembled installation")
    parser.add_argument("--filter", default="")
    parser.add_argument("--list-cases", action="store_true")
    parser.add_argument("--json", action="store_true")
    args = parser.parse_args()
    checks = {"bundled-toolchain": "verify_bundled_toolchain.py",
              "editor-install": "verify_editor_install.py"}
    selected = {name: file for name, file in checks.items()
                if not args.filter or args.filter in name}
    if args.list_cases:
        print(json.dumps(list(selected), indent=2) if args.json else "\n".join(selected))
        return 0
    stage = args.stage
    if stage is None:
        print("Packaging checks require --stage <assembled installation>; skipped.")
        return 0
    if not stage.is_dir():
        parser.error("stage must be an assembled installation directory")
    results = []
    for name, file in selected.items():
        result = subprocess.run(
            [sys.executable, str(HERE / "cases" / file), str(stage.resolve())],
            capture_output=args.json, text=True,
        )
        results.append({"case": name, "exitCode": result.returncode,
                        **({"stdout": result.stdout, "stderr": result.stderr} if args.json else {})})
    if args.json:
        print(json.dumps(results, indent=2))
    return int(any(result["exitCode"] for result in results))


if __name__ == "__main__":
    sys.exit(main())
