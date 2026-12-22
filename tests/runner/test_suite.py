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
    parser.add_argument("--cp3c", type=Path, help="compiler passed to every selected test area")
    parser.add_argument("--jobs", type=int, help="parallel workers for conformance areas")
    parser.add_argument("--list-cases", action="store_true",
                        help="list cases in each selected area")
    parser.add_argument("--filter", help="substring filter for each selected area's cases")
    parser.add_argument("--json", action="store_true", help="emit machine-readable output for one selected area")

    suite_args = sys.argv[1:]
    runner_args = []
    if "--" in suite_args:
        separator = suite_args.index("--")
        runner_args = suite_args[separator + 1:]
        suite_args = suite_args[:separator]
    args = parser.parse_args(suite_args)
    if args.jobs is not None and args.jobs < 1:
        parser.error("--jobs must be at least 1")

    runners = {}
    for directory, subdirectories, files in os.walk(AREAS_DIR):
        subdirectories[:] = sorted(
            name for name in subdirectories if name != "cases"
        )
        for filename in sorted(files):
            if filename.startswith("run_") and filename.endswith(".py"):
                path = Path(directory) / filename
                name = path.stem[len("run_"):].replace("_", "-")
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
        if args.json:
            import json
            print(json.dumps(selected, indent=2))
        else:
            print("\n".join(selected))
        return 0

    if args.cp3c:
        if "--cp3c" in runner_args:
            parser.error("provide --cp3c either before or after --")
        runner_args.extend(["--cp3c", str(args.cp3c.resolve())])
    elif "--cp3c" not in runner_args and not args.list_cases and "--list-cases" not in runner_args:
        from run_tests import _find_compiler
        compiler = _find_compiler()
        if compiler:
            runner_args.extend(["--cp3c", str(compiler)])
    if args.list_cases:
        runner_args.append("--list-cases")
    if args.filter is not None:
        if any(arg == "--filter" or arg.startswith("--filter=") for arg in runner_args):
            parser.error("provide --filter either before or after --")
        runner_args.extend(["--filter", args.filter])
    if args.json and "--json" not in runner_args:
        runner_args.append("--json")

    if "--json" in runner_args and len(selected) > 1:
        parser.error("select one area to request JSON output")
    status = 0
    for name in selected:
        if "--json" not in runner_args:
            print(f"== {name} ==", flush=True)
        area_args = list(runner_args)
        if args.jobs is not None and name in {"errors", "executions"}:
            area_args.extend(["--jobs", str(args.jobs)])
        try:
            result = subprocess.run([sys.executable, str(runners[name]), *area_args])
        except OSError as error:
            print(f"could not launch {name}: {error}", file=sys.stderr)
            status = status or 1
            continue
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
