#!/usr/bin/env python3
"""Benchmark suite conductor.

Discovers cases by their runner.py under benchmarks/<suite>/cases/, spawns each case runner as a subprocess with a
per-run cache directory (seeded from the previous run), streams its
`state:*` progress lines live, and collects its final `RESULT <json>`
line. This file knows nothing about how any individual benchmark works:
build/run/measure logic lives in benchlib.py (shared engines) and in
each case's own runner.py. The suite owns only discovery, caching,
aggregation, the performance gate, table rendering (via benchlib
printers) and results.md.

Case runner protocol:
  env:    BENCH_CASE_DIR / BENCH_CASE_CACHE (working copy of the case),
          BENCH_CACHE_DIR (this run's cache root), BENCH_CP3C (snapshot),
          BENCH_GOOSE, BENCH_DEPS, BENCH_RUN_ID, PYTHONPATH (this dir)
  stdout: `state:started`, `state:running-lang:<lang>`,
          `state:omit-lang:<lang>:<reason>`, `state:skip-lang:<lang>`,
          `state:done`, finally one line `RESULT <one-line JSON>`
"""
from __future__ import annotations

import argparse
import json
import os
import platform
import queue
import re
import secrets
import shutil
import signal
import subprocess
import sys
import threading
import time
from datetime import datetime
from pathlib import Path

HERE = Path(__file__).resolve().parent
BENCHMARKS = HERE.parents[2] / "benchmarks"
ROOT = BENCHMARKS.parent
sys.path.insert(0, str(HERE))

import benchlib as bl  # noqa: E402

ROOTS = ("custom", "industry")
TASK_ALIASES = {"parallel-array-sort": "array-parallel-sort"}
ARTIFACT_DIRS = {".cp3", ".cache", "target", "__pycache__", ".bench-build", "node_modules"}
RUN_ID_RE = re.compile(r"^\d{8}T\d{6}-[0-9a-f]+$")


class SuiteArgumentParser(argparse.ArgumentParser):
    def error(self, message):
        self.print_help(sys.stderr)
        self.exit(2, f"\n{self.prog}: error: {message}\n")


class Case:
    def __init__(self, root_name: str, rel_parts: tuple[str, ...], runner: Path):
        self.root_name = root_name
        self.parts = rel_parts
        self.relpath = "/".join(rel_parts)
        self.name = rel_parts[-1]
        self.runner = runner
        self.source_dir = runner.parent


def discover_cases(root_names=ROOTS) -> list[Case]:
    cases: list[Case] = []
    for root_name in root_names:
        root = BENCHMARKS / root_name / "cases"
        if not root.is_dir():
            continue
        for runner in (*root.glob("*/runner.py"), *root.glob("*/*/runner.py")):
            rel = runner.parent.relative_to(root)
            if not runner.is_file():
                continue
            cases.append(Case(root_name, tuple(rel.parts), runner))
    cases.sort(key=lambda c: (0 if c.parts[0] == "network" else 1, c.relpath))
    return cases


def match_cases(cases: list[Case], tokens: list[str]) -> tuple[list[Case], list[str]]:
    wanted: list[Case] = []
    unknown: list[str] = []
    for token in tokens:
        token = TASK_ALIASES.get(token, token)
        hits = [c for c in cases
                if token in (c.name, c.relpath, f"{c.root_name}/{c.relpath}")]
        if not hits:
            unknown.append(token)
        for hit in hits:
            if hit not in wanted:
                wanted.append(hit)
    return wanted, unknown


def rust_host_env() -> dict[str, str]:
    """Use the installed GNU host on Windows when the MSVC linker is missing."""
    if (os.name != "nt" or os.environ.get("RUSTUP_TOOLCHAIN")
            or shutil.which("link.exe") or not shutil.which("gcc")
            or not shutil.which("rustup")):
        return {}
    installed = bl.run_command(["rustup", "toolchain", "list"], timeout=20)
    if installed.returncode:
        return {}
    for line in installed.stdout.splitlines():
        if line.startswith("stable-x86_64-pc-windows-gnu"):
            return {"RUSTUP_TOOLCHAIN": "stable-x86_64-pc-windows-gnu"}
    return {}


def _link_tree(src: Path, dst: Path) -> None:
    for root, _dirs, files in os.walk(src):
        rel = Path(root).relative_to(src)
        out = dst / rel
        out.mkdir(parents=True, exist_ok=True)
        for name in files:
            source = Path(root) / name
            target = out / name
            try:
                os.link(source, target)
            except OSError:
                shutil.copy2(source, target)


def _sync_case(source: Path, dest: Path) -> None:
    """Copy changed/new source files over the seeded dest; remove stale ones.

    Artifact directories (build outputs from the seeded previous run) are
    left untouched so unchanged builds are reused. Writes go through a
    temp file + os.replace so hardlinked seeded files are never modified
    in place (that would corrupt the previous run's copy).
    """
    wanted: set[Path] = set()
    for root, dirs, files in os.walk(source):
        dirs[:] = [d for d in dirs if d not in ARTIFACT_DIRS]
        rel = Path(root).relative_to(source)
        for name in files:
            src_file = Path(root) / name
            dst_file = dest / rel / name
            wanted.add(dst_file)
            try:
                st = dst_file.stat()
                ss = src_file.stat()
                if st.st_size == ss.st_size and int(st.st_mtime) == int(ss.st_mtime):
                    continue
            except OSError:
                pass
            dst_file.parent.mkdir(parents=True, exist_ok=True)
            tmp = dst_file.with_suffix(dst_file.suffix + ".tmpbench")
            shutil.copy2(src_file, tmp)
            os.replace(tmp, dst_file)
    if dest.is_dir():
        for root, dirs, files in os.walk(dest):
            dirs[:] = [d for d in dirs if d not in ARTIFACT_DIRS]
            for name in files:
                dst_file = Path(root) / name
                if dst_file not in wanted:
                    dst_file.unlink(missing_ok=True)


def _forward_flags(args) -> list[str]:
    flags = ["--seconds", f"{args.seconds:g}",
             "--concurrency", str(args.concurrency),
             "--clients", str(args.clients),
             "--single-clients", str(args.single_clients),
             "--latency", str(args.latency),
             "--warmup", str(args.warmup),
             "--churn-scale", args.churn_scale]
    if args.reps is not None:
        flags += ["--reps", str(args.reps)]
    if args.hello_reps is not None:
        flags += ["--hello-reps", str(args.hello_reps)]
    return flags


def case_environment(env_extra):
    env = dict(os.environ)
    env.update(env_extra)
    env["PYTHONIOENCODING"] = "utf-8"
    env["PYTHONPATH"] = str(HERE) + (os.pathsep + env["PYTHONPATH"] if env.get("PYTHONPATH") else "")
    return env


def run_driver(args, cases, parser):
    """Run a single driver, including its own self-test and language switches."""
    if not args.driver:
        parser.error("expected a case path after --driver")
    name, *options = args.driver
    matched, _ = match_cases(cases, [name])
    if len(matched) != 1:
        parser.error(f"choose one case from --list, got {name!r}")
    case = matched[0]
    command = [sys.executable, case.runner, *options]
    if "--help" in options or "-h" in options:
        return subprocess.call(command, env=case_environment({}))
    if not args.results:
        parser.error("a new --results directory is required for a case driver")
    work = Path(args.results).resolve()
    work.mkdir(parents=True, exist_ok=False)
    _sync_case(case.source_dir, work)
    env = case_environment({
        "BENCH_CP3C": str(Path(args.cp3c).resolve()) if args.cp3c else "",
        "BENCH_CASE_DIR": str(work), "BENCH_CASE_CACHE": str(work),
        "BENCH_CACHE_DIR": str(work), "BENCH_DEPS": str(bl.DEPS),
        "BENCH_GOOSE": str(bl.GOOSE_VENDORED), **rust_host_env(),
    })
    return subprocess.call(command, cwd=work, env=env)


def run_case(case: Case, flags: list[str], env_extra: dict, index: int, total: int):
    """Spawn one case runner, stream its state lines, return its RESULT dict."""
    env = case_environment(env_extra)
    result = None
    proc = subprocess.Popen(
        [sys.executable, str(case.runner), *flags],
        cwd=str(Path(env_extra["BENCH_CASE_DIR"])),
        stdout=subprocess.PIPE, stderr=subprocess.STDOUT, encoding="utf-8", errors="replace",
        bufsize=1, env=env,
        creationflags=subprocess.CREATE_NEW_PROCESS_GROUP if os.name == "nt" else 0,
        start_new_session=os.name != "nt")
    lines = queue.Queue()

    def read_output():
        try:
            with proc.stdout:
                for line in proc.stdout:
                    lines.put(line)
        finally:
            lines.put(None)

    # A blocking pipe read on Windows can delay Ctrl+C until the child speaks.
    threading.Thread(target=read_output, daemon=True).start()
    try:
        print(f"  [{index}/{total}] {case.relpath}", flush=True)
        while True:
            try:
                line = lines.get(timeout=0.2)
            except queue.Empty:
                continue
            if line is None:
                break
            text = line.rstrip("\n")
            if text.startswith("RESULT "):
                try:
                    result = json.loads(text[len("RESULT "):])
                except json.JSONDecodeError as exc:
                    print(f"  ! {case.name}: unparseable RESULT ({exc})")
            elif text.startswith("state:running-lang:"):
                lang = text.split(":", 2)[-1]
                print(f"  > {case.name}: {lang} ...", flush=True)
            elif text.startswith("state:omit-lang:"):
                print(f"  omit {case.name}: {text[len('state:omit-lang:'):]}", flush=True)
            elif text.startswith("state:skip-lang:"):
                print(f"  skip {case.name}: {text[len('state:skip-lang:'):]} toolchain not available",
                      flush=True)
            elif text.strip():
                print(f"  | {text}", flush=True)
        if proc.wait() and case.root_name == "industry":
            print(f"  ! {case.name}: runner exited {proc.returncode}")
            return None
    except KeyboardInterrupt:
        try:
            if proc.poll() is None:
                proc.send_signal(signal.CTRL_BREAK_EVENT if os.name == "nt" else signal.SIGINT)
        except OSError as exc:
            print(f"[runner] Could not signal the benchmark: {exc}", flush=True)

        # Docker creation and teardown both have their own bounded waits.
        deadline = time.monotonic() + 480
        while True:
            if time.monotonic() >= deadline:
                break
            try:
                line = lines.get(timeout=0.2)
            except queue.Empty:
                continue
            if line is None:
                break
            if not line.startswith("RESULT "):
                print(f"  | {line.rstrip()}", flush=True)
        try:
            proc.wait(timeout=max(0, deadline - time.monotonic()))
        except subprocess.TimeoutExpired:
            print("[runner] Benchmark cleanup timed out. Check for leftover resources.", flush=True)
            bl.kill_process_tree(proc)
        raise
    return result


def main(root_name: str = "custom") -> int:
    return bl.run_interruptible(lambda: _run_suite(root_name))


def _run_suite(root_name: str) -> int:
    only, excluded = (
        ("tech-empower/cache,tech-empower/postgres", "tech-empower/cache")
        if root_name == "industry"
        else ("compute/hello-world,network/health-server", "compute/hello-world")
    )
    command = f"./cp3dev benchmark {root_name}"
    suite = "TechEmpower" if root_name == "industry" else "custom"
    parser = SuiteArgumentParser(
        description=f"Run the {suite} benchmark suite. All its cases run by default.",
        formatter_class=argparse.RawDescriptionHelpFormatter,
        allow_abbrev=False,
        epilog=(f"Examples (from the repository root):\n"
                f"  {command} --list\n"
                f"  {command} --only {only} --reps 3 --seconds 10\n"
                f"  {command} --except {excluded}"),
    )
    parser.add_argument("--list", action="store_true",
                        help="Show available cases and exit before building or running them.")
    parser.add_argument("--only", metavar="CASES", default="",
                        help="Run only these comma-separated case names or category/case paths. Use --list to find paths.")
    parser.add_argument("--except", dest="skip", metavar="CASES", default="",
                        help="Skip these comma-separated case names or paths, including any selected by --only.")
    parser.add_argument("--seconds", type=float, default=10.0,
                        help="How long each HTTP throughput measurement runs, in seconds (default: 10).")
    parser.add_argument("--concurrency", type=int, default=8,
                        help="Concurrent load (k6 virtual users, default: 8; custom cases apply the client multiplier).")
    parser.add_argument("--clients", type=int, default=4,
                        help="k6 VU multiplier for custom multicore HTTP cases (default: 4).")
    parser.add_argument("--single-clients", type=int, default=2,
                        help="k6 VU multiplier for custom single-core server cases (default: 2).")
    parser.add_argument("--latency", type=int, default=300,
                        help="Requests sent separately to measure HTTP latency (default: 300).")
    parser.add_argument("--warmup", type=int, default=100,
                        help="HTTP requests sent before the timed measurements (default: 100).")
    parser.add_argument("--reps", type=bl.positive_int,
                        help="Measured trials per language (default: 1 for custom servers, 15 otherwise).")
    parser.add_argument("--hello-reps", type=bl.positive_int, default=None,
                        help="Override --reps for the custom Hello World case only.")
    parser.add_argument("--show-runs", action="store_true",
                        help="Show individual measurements, implementation variants, and build details in the summary.")
    parser.add_argument("--churn-scale", default="default",
                        help="Set the custom string-churn workload to default, stress, or a positive iteration count.")
    parser.add_argument("--cp3c", metavar="PATH", default=None,
                        help="Use this CP3 compiler executable. By default, find or build the platform's release compiler.")
    parser.add_argument("--strict", action="store_true",
                        help="Exit with code 1 if the performance checks report any warning.")
    parser.add_argument("--results", metavar="DIR", default="",
                        help="Also save console output to run.txt and run settings to meta.txt in this directory.")
    parser.add_argument("--driver", nargs=argparse.REMAINDER, help=argparse.SUPPRESS)
    args = parser.parse_args()
    cases = discover_cases((root_name,))
    if args.list:
        for case in cases:
            print(case.relpath)
        return 0
    if args.driver is not None:
        return run_driver(args, cases, parser)

    # Custom server drivers default to a single load test. Leave this
    # unspecified unless the user requested repeated trials.
    if root_name != "custom" and args.reps is None:
        args.reps = 15
    flags = _forward_flags(args)
    args.reps = args.reps or 15
    bl.CP3C = bl.resolve_cp3c(args.cp3c)
    cp3c = bl.CP3C
    cp3c_ok, cp3c_detail = bl.preflight_cp3c(cp3c)
    if cp3c is None:
        print("[runner] cp3c: MISSING (not found and could not be built)")
    elif cp3c_ok:
        print(f"[runner] cp3c: {cp3c} (preflight ok: compiled and ran "
              f"console.log('Hello World'))")
    else:
        print(f"[runner] cp3c: {cp3c} (preflight FAILED: {cp3c_detail})")

    known = [c.relpath for c in cases]
    if args.only.strip():
        tokens = [p.strip() for p in args.only.split(",") if p.strip()]
        selected, unknown = match_cases(cases, tokens)
        if unknown:
            print(f"[runner] unknown task(s): {', '.join(unknown)}")
            print(f"[runner] known tasks: {', '.join(known)}")
            return 2
    else:
        selected = list(cases)
    if args.skip.strip():
        skip_tokens = [p.strip() for p in args.skip.split(",") if p.strip()]
        skip_cases, bad_skip = match_cases(cases, skip_tokens)
        if bad_skip:
            print(f"[runner] unknown --except task(s): {', '.join(bad_skip)}")
            print(f"[runner] known tasks: {', '.join(known)}")
            return 2
        selected = [c for c in selected if c not in skip_cases]
    if not selected:
        print("[runner] nothing left to run after --except")
        return 2

    churn_iterations, churn_label = bl.resolve_churn_scale(args.churn_scale)

    # Per-run cache under build/cache/benchmarks/custom/<run-id>/, seeded from the
    # previous run dir so unchanged build artifacts are reused.
    cache_root = bl.CACHE_ROOT / root_name
    cache_root.mkdir(parents=True, exist_ok=True)
    deps_dir = bl.DEPS
    deps_dir.mkdir(parents=True, exist_ok=True)
    run_id = datetime.now().strftime("%Y%m%dT%H%M%S") + "-" + secrets.token_hex(3)
    run_dir = cache_root / run_id
    (run_dir / "compiler").mkdir(parents=True, exist_ok=True)
    (run_dir / "cases").mkdir(parents=True, exist_ok=True)
    previous_dirs = sorted(d for d in cache_root.iterdir()
                           if d.is_dir() and RUN_ID_RE.match(d.name) and d.name != run_id)
    seed_dir = previous_dirs[-1] if previous_dirs else None
    cp3c_snapshot = None
    cp3_root = None
    if cp3c is not None and Path(cp3c).is_file():
        compiler = Path(cp3c).resolve()
        cp3c_snapshot = run_dir / "compiler" / compiler.name
        shutil.copy2(compiler, cp3c_snapshot)
        if not os.environ.get("CP3_ROOT"):
            # Moving an installed compiler must keep it attached to its bundled runtime.
            cp3_root = next((parent for parent in compiler.parents[:4]
                             if (parent / "src" / "std").is_dir()
                             and (parent / "src" / "runtime").is_dir()), None)

    original_stdout = sys.stdout
    bl.ui_setup(original_stdout)
    bl.UI.show_runs = args.show_runs
    results_log = None
    if args.results:
        results_dir = Path(args.results)
        results_dir.mkdir(parents=True, exist_ok=True)
        meta = [
            f"invoked: {datetime.now().isoformat(timespec='seconds')}",
            f"run id: {run_id}",
            f"argv: {sys.argv}",
            f"cwd: {os.getcwd()}",
            f"runner: python {platform.python_version()} ({sys.executable})",
            f"machine: {platform.platform()}",
            f"string-churn scale: {churn_label} ({churn_iterations} iterations)",
            f"repetitions: {args.reps} (hello-world: {args.hello_reps or args.reps})",
            *bl.cp3c_provenance(),
        ]
        (results_dir / "meta.txt").write_text("\n".join(meta) + "\n", encoding="utf-8")
        results_log = open(results_dir / "run.txt", "w", encoding="utf-8", newline="")
        sys.stdout = bl.Tee(original_stdout, results_log)

    completed = False
    industry_failure = False
    if root_name == "industry":
        sys.path.insert(0, str(HERE.parent / "industry"))
        from industry_results import record_tech_empower
    CASE_CACHE_ROOT = run_dir / "cases"
    try:
        probes = [
            ("g++", ["g++", "--version"]), ("rustc", ["rustc", "--version"]),
            ("cargo", ["cargo", "--version"]),
            ("go", ["go", "version"]), ("node", ["node", "--version"]),
            ("python", [sys.executable, "--version"]),
            ("java", ["java", "-version"]), ("javac", ["javac", "-version"]),
            ("cmake", ["cmake", "--version"]),
            *([("cp3c", [str(cp3c), "version"])] if cp3c_ok
              else [("cp3c", ["python", "-c", "import sys; sys.exit(1)"])]),
            ("dotnet", ["dotnet", "--version"]), ("goose", [str(bl.GOOSE_VENDORED), "--help"]),
        ]
        bl.print_header(platform.processor() or platform.machine(), probes, args.reps)
        waiting = bl.time_wait_count()
        if waiting is not None and waiting > 4000:
            bl.print_time_wait_warning(waiting)
        print(f"[runner] run id: {run_id} (cache: {run_dir})")

        rust_env = rust_host_env()
        if rust_env:
            print(f"[runner] Rust toolchain: {rust_env['RUSTUP_TOOLCHAIN']}")
        total = len(selected)
        for index, case in enumerate(selected, 1):
            case_cache = CASE_CACHE_ROOT / case.relpath
            seed_case = (seed_dir / "cases" / case.relpath) if seed_dir else None
            if seed_case is not None and seed_case.is_dir() and not case_cache.exists():
                _link_tree(seed_case, case_cache)
            case_cache.mkdir(parents=True, exist_ok=True)
            _sync_case(case.source_dir, case_cache)
            env_extra = {
                "BENCH_RUN_ID": run_id,
                "BENCH_CACHE_DIR": str(run_dir),
                "BENCH_CASE_DIR": str(case_cache),
                "BENCH_CASE_CACHE": str(case_cache),
                "BENCH_GOOSE": str(bl.GOOSE_VENDORED),
                "BENCH_DEPS": str(deps_dir),
                **rust_env,
            }
            if cp3c_snapshot is not None:
                env_extra["BENCH_CP3C"] = str(cp3c_snapshot)
            if cp3_root is not None:
                env_extra["CP3_ROOT"] = str(cp3_root)
            result = run_case(case, flags, env_extra, index, total)
            if result is None:
                industry_failure |= root_name == "industry"
                print(f"  ! {case.name}: runner produced no RESULT")
                bl.GATE_NOT_RUN.append(f"{case.name}: runner failed")
                continue
            rows = result.get("rows") or []
            if case.root_name == "industry" and case.parts[0] == "tech-empower":
                if args.results:
                    (results_dir / f"{case.name}.json").write_text(
                        json.dumps(result, indent=2) + "\n", encoding="utf-8")
                if not record_tech_empower(case.name, result, args.seconds, args.concurrency, reps=args.reps):
                    industry_failure = True
            for omit in result.get("omits") or []:
                if omit.get("kind") == "skip":
                    bl.GATE_NOT_RUN.append(f"{case.name}: {omit.get('language')}: toolchain not available")
            for row in rows:
                note = row.get("note") or ""
                if "CP3002" in note:
                    detail = note.removeprefix("not runnable yet: ")
                    bl.GATE_BLOCKERS.append(f"CP3002 BLOCKER {case.name}: {detail}")
            bl.CURRENT_LANGUAGES = [r.get("language") for r in rows] or [c.name for c in cases]
            header = result.get("header") or ""
            expected = result.get("expected")
            table = result.get("table") or "compute"
            if table == "report":
                report_path = (case_cache / ".bench-build" / "report.json")
                report_path.parent.mkdir(exist_ok=True)
                # Cached files from the previous run can be hard links.
                temp = report_path.with_suffix(".tmp")
                temp.write_text(json.dumps(result, indent=2) + "\n", encoding="utf-8")
                temp.replace(report_path)
                if args.results:
                    shutil.copyfile(report_path, results_dir / f"{case.name}.json")
                bl.record_task(case.name, lambda: bl.print_report(case.name, result))
            elif table == "server":
                if case.root_name == "industry":
                    groups = {}
                    for row in rows:
                        route = row.get("route") or ("cached-queries" if case.name == "cache"
                                                     else row["variant"].removeprefix("postgres-"))
                        groups.setdefault(route, []).append(row)
                    for route, group in groups.items():
                        label = f"{case.name}/{route}"
                        bl.record_task(label, lambda group=group, label=label:
                                       bl.print_server_table(label, group, per_trial=True))
                else:
                    bl.record_task(case.name, lambda rows=rows: bl.print_server_table(case.name, rows))
            elif table == "hello":
                bl.record_task(case.name, lambda rows=rows: bl.print_hello_table(
                    case.name, rows, header, expected=expected))
            else:
                bl.record_task(case.name, lambda rows=rows: bl.print_compute_table(
                    case.name, rows, header, expected=expected))

        bl.print_gate()
        completed = True
    finally:
        bl.live_clear()
        if results_log is not None:
            sys.stdout = original_stdout
            results_log.close()
        if completed:
            # Prune run dirs older than the seed source (keep current + seed).
            keep = {run_dir.name, seed_dir.name} if seed_dir else {run_dir.name}
            for old in cache_root.iterdir():
                if old.is_dir() and RUN_ID_RE.match(old.name) and old.name not in keep:
                    shutil.rmtree(old, ignore_errors=True)
        else:
            try:
                shutil.rmtree(run_dir)
            except OSError as exc:
                print(f"[runner] Could not remove the cancelled run cache {run_dir}: {exc}",
                      file=original_stdout, flush=True)
        bl.ALL_TASKS = [c.name for c in cases]
        if completed and root_name == "custom" and bl.TASK_SECTIONS:
            try:
                bl.write_task_sections(bl.TASK_SECTIONS, sys.argv)
            except Exception as exc:
                print(f"[runner] results.md sections not updated: {exc}", file=original_stdout)
    if bl.GATE_BLOCKERS or industry_failure:
        return 1
    if args.strict and bl.GATE_WARNINGS:
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
