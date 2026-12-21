"""List manual checks and run them only when explicitly selected."""

import argparse
import json
import os
from pathlib import Path
import subprocess
import sys


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--list-cases", action="store_true")
    parser.add_argument("--filter", default="")
    parser.add_argument("--json", action="store_true")
    parser.add_argument("--cp3c", help="accepted for the suite interface")
    parser.add_argument("--run", action="store_true", help="run the manual watch scenario")
    args = parser.parse_args()
    checks = ["dev-watch"] if not args.filter or args.filter in "dev-watch" else []
    if args.list_cases:
        print(json.dumps(checks, indent=2) if args.json else "\n".join(checks))
        return 0
    if not args.run or os.name != "nt":
        print("Manual Windows watch check requires --area manual -- --run; skipped.")
        return 0
    if not checks:
        parser.error("no checks matched")
    script = Path(__file__).resolve().parent / "cases/dev_watch_manual.ps1"
    return subprocess.run(["pwsh", "-NoProfile", "-File", str(script)]).returncode


if __name__ == "__main__":
    sys.exit(main())
