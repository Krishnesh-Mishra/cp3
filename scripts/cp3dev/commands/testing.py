"""Run test areas and collect outputs from non-conformance runners."""

import sys

from cp3dev import workspace as w
from cp3dev.commands.compiler import compiler_for, compiler_option
from cp3dev.options import build_options
from cp3dev.output_cleanup import discard_outputs, test_outputs
from cp3dev.process import environment, run_python


TEST_SUITE = "tests/runner/test_suite.py"


def run(args):
    argv = []
    for area in args.area:
        argv.extend(["--area", area])
    if args.filter:
        argv.append("--filter=" + args.filter)
    if args.jobs:
        argv.extend(["--jobs", str(args.jobs)])
    if args.json:
        argv.append("--json")
    if args.list_areas:
        argv.append("--list-areas")
    if args.list_cases:
        argv.append("--list-cases")
    inspection = args.list_areas or args.list_cases or any(
        flag in args.extra for flag in ("--list-cases", "--help", "-h")
    )
    binary = None
    if not inspection and "--cp3c" not in args.extra:
        binary = compiler_for(args)
        argv.extend(["--cp3c", binary])
    if args.extra:
        argv.extend(["--", *args.extra])
    if inspection or args.dry_run:
        return run_python(TEST_SUITE, *argv, env=environment(), dry_run=args.dry_run, quiet=inspection or args.json)
    root = w.ROOT / "tests" / "areas"
    # Multiple cases can share a package root. Wait until all workers exit,
    # and leave outputs retained by earlier --keep-output runs alone.
    before = set(test_outputs(root)) if not args.keep_output else set()
    try:
        env = environment(binary)
        env["CP3DEV_KEEP_TEST_OUTPUT"] = "1" if args.keep_output else "0"
        result = run_python(TEST_SUITE, *argv, env=env, quiet=args.json)
    finally:
        if not args.keep_output:
            generated = [p for p in test_outputs(root) if p not in before]
            if generated:
                discard_outputs(generated, root)
                print(f"Cleaned {len(generated)} generated test directories.", file=sys.stderr)
    w.write_json(w.managed("tests", "runs", w.run_id() + ".json"), {
        "completed": w.now(), "target": args.target, "config": args.config,
        "areas": args.area, "filter": args.filter, "arguments": args.extra, "exit_code": result,
    })
    return result


def register(sub):
    p = sub.add_parser("test", help="Run tests", epilog="Pass area-specific options after --, e.g. test cli -- --help")
    build_options(p)
    p.add_argument("area", nargs="*", help="Optional area names, e.g. executions errors cli")
    p.add_argument("--filter")
    p.add_argument("--list-areas", action="store_true")
    p.add_argument("--list-cases", action="store_true")
    p.add_argument("--json", action="store_true")
    compiler_option(p)
    p.add_argument("--keep-output", action="store_true", help="Keep generated test outputs for debugging")
    p.set_defaults(handler=run)
