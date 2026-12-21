"""Run the test areas that publish a run_<area>.py entry point."""

import argparse
import os
from pathlib import Path
import subprocess
import sys


AREAS_DIR = Path(__file__).resolve().parents[1] / "areas"


def main() -> int:
    parser = argparse.ArgumentParser(
        description=__doc__,
        epilog="Arguments after -- are forwarded to each selected area runner.",
    )
    parser.add_argument("--area", action="append", metavar="NAME",
                        help="select an area by its name (repeat to select multiple)")
    parser.add_argument("--list-areas", action="store_true",
                        help="list the discovered areas")

    suite_args = sys.argv[1:]
    runner_args = []
    if "--" in suite_args:
        separator = suite_args.index("--")
        runner_args = suite_args[separator + 1:]
        suite_args = suite_args[:separator]
    args = parser.parse_args(suite_args)

    runners = {}
    for directory, subdirectories, files in os.walk(AREAS_DIR):
        subdirectories[:] = sorted(
            name for name in subdirectories if name != "cases"
        )
        for filename in sorted(files):
            if filename.startswith("run_") and filename.endswith(".py"):
                path = Path(directory) / filename
                name = path.stem[len("run_"):]
                if name in runners:
                    parser.error(f"duplicate area {name!r}: {runners[name]} and {path}")
                runners[name] = path
    if not runners:
        parser.error(f"no area runners found in {AREAS_DIR}")

    selected = args.area or sorted(runners)
    for name in selected:
        if name not in runners:
            parser.error(f"unknown area {name!r}")
    if args.list_areas:
        print("\n".join(selected))
        return 0

    if "--json" in runner_args and len(selected) > 1:
        parser.error("select one area to request JSON output")
    status = 0
    for name in selected:
        result = subprocess.run([sys.executable, str(runners[name]), *runner_args])
        if result.returncode == 130:
            return 130
        if result.returncode and not status:
            status = result.returncode
    return status


if __name__ == "__main__":
    try:
        sys.exit(main())
    except KeyboardInterrupt:
        sys.exit(130)
