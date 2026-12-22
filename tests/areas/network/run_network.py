"""Run independent HTTP, WebSocket, TLS, and compression checks."""

import argparse
import json
from pathlib import Path
import subprocess
import sys

from support.suite import EXE, PHASES, PORT_SMOKE, ROOT, Suite, compiler_provenance

FETCH_POOL = "FETCH-POOL"


def main(argv=None) -> int:
    parser = argparse.ArgumentParser(
        description="network verification suite for std/network (permanent)")
    parser.add_argument("--cp3c", default=str(ROOT / "build" / "bin" / f"cp3c{EXE}"),
                        help="path to the cp3c under test")
    parser.add_argument("--only", "--filter", default="",
                        help="comma list of phases to run: " + ",".join([*PHASES, FETCH_POOL]))
    parser.add_argument("--json", action="store_true",
                        help="print one JSON document instead of the human output")
    parser.add_argument("--list-cases", action="store_true", help="list verification phases")
    parser.add_argument("--results", default="",
                        help="directory for raw logs, checks.json and run.txt")
    parser.add_argument("--skip-pending", action="store_true",
                        help="skip the known runtime-gap checks (B20)")
    parser.add_argument("--smoke-bench-server", action="store_true",
                        help="run only the benchmarks/custom/cases/network/health-server/cp3 smoke")
    parser.add_argument("--smoke-port", type=int, default=PORT_SMOKE,
                        help=f"port for the smoke (default {PORT_SMOKE}; never 8080)")
    parser.add_argument("--scratch", default="",
                        help="scratch directory for the smoke copies "
                             "(default build/scratch/net-suite/smoke)")
    parser.add_argument("--per-check-timeout", type=float, default=120.0)
    parser.add_argument("--overall-timeout", type=float, default=300.0)
    args = parser.parse_args(argv)

    if args.list_cases:
        names = [*PHASES, FETCH_POOL]
        print(json.dumps(names, indent=2) if args.json else "\n".join(names))
        return 0

    cp3c = Path(args.cp3c).resolve()
    if not cp3c.is_file():
        sys.stderr.write(f"run_network_suite: cp3c not found: {cp3c}\n")
        return 2
    if args.smoke_bench_server and args.smoke_port == 8080:
        sys.stderr.write("run_network_suite: --smoke-port 8080 is off limits\n")
        return 2

    suite = Suite(cp3c, Path(args.results) if args.results else None,
                  args.per_check_timeout, args.overall_timeout,
                  args.skip_pending, args.json)
    try:
        if args.smoke_bench_server:
            scratch = (Path(args.scratch) if args.scratch
                       else ROOT / "build" / "scratch" / "net-suite" / "smoke")
            suite.emit(f"compiler: {json.dumps(compiler_provenance(cp3c))}")
            suite.run_smoke(args.smoke_port, scratch)
        else:
            wanted = [p.strip().upper() for p in args.only.split(",") if p.strip()]
            unknown = [p for p in wanted if p not in (*PHASES, FETCH_POOL)]
            if unknown:
                sys.stderr.write(f"run_network_suite: unknown phase(s): {','.join(unknown)}; "
                                 f"known: {','.join(PHASES)}\n")
                return 2
            selected = wanted or PHASES
            suite.emit(f"network suite: phases {','.join(selected)} | cp3c {cp3c}")
            suite.emit(f"compiler: {json.dumps(compiler_provenance(cp3c))}")
            for phase in PHASES:
                if phase not in selected:
                    continue
                if suite.remaining() < 3:
                    suite.add(f"{phase}0", f"phase {phase} skipped", "FAIL",
                              "overall budget exhausted")
                    continue
                {"A": suite.phase_a, "B": suite.phase_b, "C": suite.phase_c,
                 "D": suite.phase_d, "S": suite.phase_s, "G": suite.phase_g,
                 "T": suite.phase_t, "Z": suite.phase_z}[phase]()
            if not wanted or FETCH_POOL in wanted:
                probe = Path(__file__).resolve().parent / "cases/http/fetch_pool_check.py"
                try:
                    result = subprocess.run(
                        [sys.executable, str(probe), "--cp3c", str(cp3c)],
                        capture_output=True, text=True, errors="replace",
                        timeout=max(1, suite.remaining()),
                    )
                    suite.add("POOL", "fetch connection reuse", "PASS" if result.returncode == 0 else "FAIL",
                              (result.stdout + result.stderr).strip())
                except subprocess.TimeoutExpired:
                    suite.add("POOL", "fetch connection reuse", "FAIL", "overall budget exhausted")
    finally:
        suite.cleanup()

    payload = suite.summary()
    if args.json:
        print(json.dumps(payload, indent=2))
    return 0 if payload["summary"]["ok"] else 1


if __name__ == "__main__":
    sys.exit(main())
