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
    parser.add_argument("--cp3c", type=Path, help="compiler used by the watch scenario")
    parser.add_argument("--run", action="store_true", help="run the manual watch scenario")
    args = parser.parse_args()
    filters = [part.strip() for part in args.filter.split(",") if part.strip()]
    checks = ["dev-watch"] if not filters or any(part in "dev-watch" for part in filters) else []
    if args.list_cases:
        print(json.dumps(checks, indent=2) if args.json else "\n".join(checks))
        return 0
    if not args.run or os.name != "nt":
        reason = "Windows development-watch requires --area cli -- --run-watch"
        if args.json:
            print(json.dumps([{"case": name, "status": "skipped", "detail": reason}
                              for name in checks], indent=2))
        else:
            print(f"{reason}; skipped.")
        return 0
    if not checks:
        parser.error("no checks matched")
    script = Path(__file__).resolve().parent / "dev_watch.ps1"
    command = ["pwsh", "-NoProfile", "-File", str(script)]
    if args.cp3c:
        command.extend(["-Compiler", str(args.cp3c.resolve())])
    result = subprocess.run(command,
                            capture_output=args.json, text=True, errors="replace")
    if args.json:
        print(json.dumps([{"case": "dev-watch",
                           "status": "passed" if result.returncode == 0 else "failed",
                           "exitCode": result.returncode, "stdout": result.stdout,
                           "stderr": result.stderr}], indent=2))
    return result.returncode


if __name__ == "__main__":
    sys.exit(main())
