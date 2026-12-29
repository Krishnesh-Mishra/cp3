"""Named repository helpers and their interpreters."""

import sys

from cp3dev import workspace as w


TOOLS = {
    "build-matrix": "vendor/tools/build-matrix.py",
    "prerequisites": "vendor/tools/check-prerequisites.py",
    "lint-layout": "vendor/tools/lint_layout.py",
    "diagnostics": "vendor/tools/check_diagnostics.py",
    "cycle-stats": "vendor/tools/cycle_stats.py",
    "fuzz-graphs": "vendor/tools/fuzz_graphs.py",
    "bundle-toolchain": "vendor/tools/bundle-toolchain.py",
    "benchmark-tests": "scripts/benchmarks/custom/test_run_suite.py",
    "nativejson-tests": "scripts/benchmarks/industry/cases/nativejson/test_report.py",
    "test-runner-tests": "tests/runner/test_bounded_process.py",
    "benchmark-oracle": "scripts/benchmarks/custom/oracle.py",
    "setup-java": "scripts/benchmarks/custom/setup-java-undertow.ps1",
    "setup-drogon": "scripts/benchmarks/custom/setup-drogon.ps1",
    "setup-wrk2": "scripts/benchmarks/industry/cases/wrk2/build-wrk2.sh",
}


NAMES = sorted([*TOOLS, "workspace-tests"])


def run(args):
    if args.name == "workspace-tests":
        return w.execute([sys.executable, "-B", "-m", "unittest", "discover", "-s", "tests", *args.extra],
                         cwd=w.ROOT / "scripts", dry_run=args.dry_run)
    script = w.ROOT / TOOLS[args.name]
    interpreter = {
        ".py": [sys.executable],
        ".ps1": ["powershell", "-NoProfile", "-File"],
        ".sh": ["bash"],
    }[script.suffix]
    return w.execute([*interpreter, script, *args.extra], dry_run=args.dry_run)


def register(sub):
    p = sub.add_parser("tool", help="Run repository helpers with their original flags after --")
    p.add_argument("name", choices=NAMES)
    p.add_argument("--dry-run", action="store_true")
    p.set_defaults(handler=run)
