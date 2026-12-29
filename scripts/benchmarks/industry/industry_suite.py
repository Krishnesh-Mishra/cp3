"""Local, verified industry profiles. Upstream-specific launchers stay available."""
import argparse
from datetime import datetime
import hashlib
import json
import os
from pathlib import Path
import platform
import shutil
import subprocess
import sys
import tempfile
from live_results import LiveResults

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[2]
CASES = ROOT / "benchmarks/industry/cases"


def dependency(name):
    managed = ROOT / "build/cache/benchmarks/deps" / name
    old = ROOT / "build" / name
    return old if old.exists() and not managed.exists() else managed


def catalog():
    manifest = json.loads((CASES / "benchmarks-game/manifest.json").read_text())
    return {
        "benchmarks-game": [row["id"] for row in manifest["active"]],
        "kostya": ["base64", "bench-b", "mandel-b", "json", "matmul", "primes"],
        "nativejson": ["dom", "public-projection"],
        "wrk2": ["plain"],
        "memtier": ["resp2"],
        "tech-empower": sorted(p.parent.name for p in (CASES / "tech-empower").glob("*/runner.py") if p.is_file()),
    }


def select(groups, tokens):
    selected = set()
    for token in filter(None, map(str.strip, tokens.split(","))):
        matches = [f"{suite}/{case}" for suite, cases in groups.items() for case in cases
                   if token in (suite, f"{suite}/{case}")]
        if not matches:
            matches = [f"{suite}/{token}" for suite, cases in groups.items() if token in cases]
            if len(matches) > 1 and token == "plain":
                matches = ["tech-empower/plain"]  # preserve the original --only plain
        if not matches:
            raise ValueError(f"unknown industry case {token!r}")
        selected.update(matches)
    return selected


def jobs(args, selected, out, compiler):
    common = ["--cp3c", compiler, "--cp3-root", ROOT, "--reps", args.reps]
    for suite, cases in catalog().items():
        names = [name for name in cases if f"{suite}/{name}" in selected]
        if not names:
            continue
        case_flags = [flag for name in names for flag in ("--case", name)]
        path = HERE / "cases" / suite
        if suite == "benchmarks-game":
            yield suite, [path / "run.py", *case_flags, *common, "--fixtures", args.fixtures,
                          "--work", out / "game", *(["--fetch-small"] if args.fetch_small else [])]
        elif suite == "kostya":
            yield suite, [path / "verify.py", *case_flags, *common, "--report", out / "kostya.json"]
        elif suite == "nativejson":
            if "dom" in names:
                yield "nativejson-dom", [path / "run.py", "--mode", "check", "--upstream", args.nativejson,
                    "--output", out / suite, "--cxx", args.cxx, "--reps", args.reps]
            if "public-projection" in names:
                yield "nativejson-projection", [path / "smoke.py", "--upstream", args.nativejson,
                    "--cp3c", compiler, "--reps", args.reps, "--output", out / suite]
        elif suite == "wrk2":
            yield suite, [path / "run.py", "--portable", *common, "--out", out / suite,
                          "--duration", args.duration, "--warmup", args.wrk_warmup]
        elif suite == "memtier":
            yield suite, [path / "run.py", "--portable", *common, "--out", out / suite,
                          *(["--redis-package", args.redis_package] if args.redis_package else []),
                          *(["--redis-server-bin", args.redis_server_bin] if args.redis_server_bin else [])]
        else:
            yield suite, [HERE / "run_benchmark.py", suite, "--only", ",".join(names),
                          "--cp3c", compiler, "--reps", args.reps, "--seconds", args.seconds,
                          "--concurrency", args.concurrency, "--warmup", args.warmup,
                          "--results", out / suite, *(["--strict"] if args.strict else []),
                          *(["--show-runs"] if args.show_runs else [])]


class Parser(argparse.ArgumentParser):
    def error(self, message):
        hints = [f"  {action.option_strings[0]}  {action.help}" for action in self._actions
                 if action.dest in ("only", "skip", "seconds")]
        self.exit(2, "\n".join([f"error: {message}", *hints, self.epilog, "Use --help for all options."]) + "\n")


def rust_toolchain(env):
    """Respect explicit Rust choices. Use installed GNU Rust when MSVC lacks its linker."""
    if os.name != "nt" or env.get("RUSTUP_TOOLCHAIN") or shutil.which("link.exe") or not shutil.which("rustup"):
        return
    active = subprocess.run(["rustup", "show", "active-toolchain"], capture_output=True, text=True, timeout=10)
    if active.stdout.strip() != "stable-x86_64-pc-windows-msvc (default)":
        return
    gnu = "stable-x86_64-pc-windows-gnu"
    installed = subprocess.run(["rustup", "toolchain", "list"], capture_output=True, text=True, timeout=10)
    if gnu in installed.stdout.split() and shutil.which("gcc"):
        env["RUSTUP_TOOLCHAIN"] = gnu
        print(f"Rust | {gnu} (MSVC linker unavailable)", flush=True)


def provenance(compiler):
    """Record the executable identity and benchmark source state alongside timings."""
    with open(compiler, "rb") as binary:
        digest = hashlib.file_digest(binary, "sha256").hexdigest()
    info = dict(host=platform.platform(), cpu=platform.processor(), logical_cpus=os.cpu_count(),
                python=platform.python_version(), cp3c_sha256=digest)
    if shutil.which("git"):
        for key, command in [("revision", ["rev-parse", "HEAD"]),
                             ("benchmark_changes", ["status", "--porcelain", "--", "benchmarks/industry",
                                                    "scripts/benchmarks"])]:
            result = subprocess.run(["git", *command], cwd=ROOT, capture_output=True, text=True, timeout=10)
            if not result.returncode:
                info[key] = result.stdout.strip()
    return info


def run(argv):
    p = Parser(allow_abbrev=False, description=__doc__,
               epilog="./cp3dev benchmark industry --only kostya,tech-empower/cache --reps 3")
    p.add_argument("--only", default="", help="Run only these comma-separated case names or suites.")
    p.add_argument("--except", dest="skip", default="", help="Skip these comma-separated case names or suites.")
    p.add_argument("--list", action="store_true")
    p.add_argument("--reps", type=int, default=3)
    p.add_argument("--results", type=Path, help="New directory for logs and receipts")
    p.add_argument("--cp3c", default="cp3c")
    p.add_argument("--seconds", type=float, default=10, help="Each k6 load in seconds (default: 10)")
    p.add_argument("--warmup", type=int, default=100, help="k6 warmup requests")
    p.add_argument("--concurrency", type=int, default=8)
    p.add_argument("--show-runs", action="store_true")
    p.add_argument("--verbose", action="store_true", help="Also stream raw runner logs")
    p.add_argument("--strict", action="store_true")
    p.add_argument("--fixtures", type=Path, default=dependency("game-official-fixtures"))
    p.add_argument("--fetch-small", action="store_true")
    p.add_argument("--nativejson", type=Path, default=dependency("nativejson-windows"))
    p.add_argument("--cxx", default=os.getenv("CXX") or ("g++" if os.name == "nt" else "clang++"))
    p.add_argument("--redis-package", type=Path, help="Override the locked Redis dependency with a local checkout or .cp3pak")
    p.add_argument("--redis-server-bin", type=Path)
    p.add_argument("--duration", type=int, default=35, help="Portable HTTP measurement seconds")
    p.add_argument("--wrk-warmup", type=int, default=15, help="Portable HTTP warmup seconds")
    args = p.parse_args(argv)
    groups = catalog()
    try:
        chosen = select(groups, args.only or ",".join(groups)) - select(groups, args.skip)
    except ValueError as exc:
        p.error(str(exc))
    if not chosen:
        p.error("no cases selected")
    if args.list:
        print("\n".join(sorted(chosen)))
        return 0
    if not 1 <= args.reps <= 10 or not 0.001 <= args.seconds <= 3600 or args.concurrency < 1 or args.warmup < 0:
        p.error("use 1..10 repetitions and valid HTTP settings")
    if not 1 <= args.duration <= 90 or not 1 <= args.wrk_warmup <= 90:
        p.error("portable HTTP durations must be 1..90 seconds")
    compiler = shutil.which(args.cp3c)
    if not compiler:
        p.error("provide a matching --cp3c executable")
    if args.results:
        out = args.results.resolve()
        if out.exists():
            p.error(f"choose a new results directory, already exists: {out}")
        out.mkdir(parents=True)
    else:
        out = Path(tempfile.mkdtemp(prefix="cp3-industry-"))
    env = dict(os.environ, CP3_ROOT=str(ROOT), PYTHONIOENCODING="utf-8", CP3_INDUSTRY_ROWS="1")
    if any(case.startswith(("benchmarks-game/", "kostya/")) for case in chosen):
        rust_toolchain(env)
    gmp = dependency("industry-windows-gmp") / "ucrt64"
    if os.name == "nt" and gmp.is_dir():
        env.setdefault("GMP_ROOT", str(gmp))
    receipt = dict(**provenance(compiler), start=datetime.now().isoformat(), cases=sorted(chosen),
                   reps=args.reps, rust_toolchain=env.get("RUSTUP_TOOLCHAIN"), jobs=[])
    receipt_path = out / "run.json"
    receipt_path.write_text(json.dumps(receipt, indent=2), encoding="utf-8")
    planned = list(jobs(args, chosen, out, compiler))
    print(f"Industry benchmarks | {len(chosen)} cases | {args.reps} repetitions", flush=True)
    if any(case.startswith("wrk2/") for case in chosen):
        print(f"WRK2 | {args.wrk_warmup}s warmup + {args.duration}s measurement per trial", flush=True)
    for index, (name, command) in enumerate(planned, 1):
        cmd = [sys.executable, "-u", *map(str, command)]
        print(f"\n[{index}/{len(planned)}] {name}", flush=True)
        table = LiveResults(sys.stdout)
        last_message = ""
        with (out / f"{name}.log").open("x", encoding="utf-8") as log:
            with subprocess.Popen(cmd, stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                                  env=env, text=True, encoding="utf-8", errors="replace") as proc:
                for line in proc.stdout:
                    if table.consume(line):
                        continue
                    log.write(line)
                    log.flush()
                    if line.strip():
                        last_message = line.strip()
                    if args.verbose or line.startswith(("Building ", "RESP2 ", "Performance withheld")):
                        print(line, end="", flush=True)
                code = proc.wait()
        receipt["jobs"].append(dict(name=name, command=cmd, exit=code))
        receipt_path.write_text(json.dumps(receipt, indent=2), encoding="utf-8")
        if code and not table.count and last_message:
            print(last_message[:200], flush=True)
        print(f"FAIL  {name} (exit {code})  See {name}.log" if code else f"PASS  {name}", flush=True)
        if code in (130, -2, 3221225786):
            return 130
    receipt["finished"] = datetime.now().isoformat()
    receipt["passed"] = all(item["exit"] == 0 for item in receipt["jobs"])
    failed = [item["name"] for item in receipt["jobs"] if item["exit"]]
    print(f"\n{len(planned)-len(failed)}/{len(planned)} jobs passed" +
          (f" | Failed: {', '.join(failed)}" if failed else ""), flush=True)
    receipt_path.write_text(json.dumps(receipt, indent=2), encoding="utf-8")
    return int(not receipt["passed"])
