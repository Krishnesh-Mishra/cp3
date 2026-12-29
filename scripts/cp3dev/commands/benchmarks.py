"""Run benchmark suites and preserve their result files."""
from __future__ import annotations

from pathlib import Path
import shutil
import subprocess
import sys

from cp3dev import workspace as w
from cp3dev.commands.build import cache_values
from cp3dev.commands.compiler import compiler_for, compiler_option
from cp3dev.options import build_options, positive
from cp3dev.process import environment, run_python

RUNNERS = w.ROOT / "scripts/benchmarks"
STANDALONE = {"pcm-gain": ("cp3",), "string-list": ("fresh", "named")}
PEERS = ("cpp", "go", "rust", "python", "java")


def launcher(suite):
    return RUNNERS / suite / ("run.py" if suite == "standalone" else "run_benchmark.py")


def cases(suite):
    if suite == "standalone":
        return list(STANDALONE)
    return subprocess.check_output(
        [sys.executable, launcher(suite), "--list"], cwd=w.ROOT, text=True, encoding="utf-8"
    ).splitlines()


def compiler_details(binary):
    if not binary:
        return None
    binary = w.ROOT / binary
    result = {"path": str(binary), "sha256": w.sha256(binary)}
    directory = binary.parent.parent
    marker = directory / ".cp3dev.json"
    if marker.is_file():
        record = w.read_json(marker)
        if record.get("compiler_sha256") == result["sha256"]:
            result.update(revision=record["revision"], signature=record["signature"])
            cache = cache_values(directory / "CMakeCache.txt")
            config = cache.get("CMAKE_BUILD_TYPE", "").upper()
            result["flags"] = {key: cache[key] for key in (
                "CMAKE_CXX_FLAGS", "CMAKE_CXX_FLAGS_" + config,
                "CMAKE_EXE_LINKER_FLAGS", "CMAKE_EXE_LINKER_FLAGS_" + config,
            ) if key in cache}
    return result


def flags(args):
    options = []
    for flag, value in (("--only", args.only), ("--except", args.exclude),
                        ("--reps", args.reps), ("--seconds", args.seconds)):
        if value is not None:
            options.extend([flag, str(value)])
    if args.strict:
        options.append("--strict")
    return options


def command(args, run_dir):
    """Return the suite arguments and the compiler used for this run."""
    options = flags(args)
    extra = list(args.extra)
    output = Path(args.results) if args.results else run_dir / "work" / "output"
    inspection = args.list or any(flag in extra for flag in ("--list", "-h", "--help"))
    if args.suite == "standalone":
        if inspection:
            return ["--help"], None
        if args.case not in STANDALONE or args.language not in (*STANDALONE[args.case], *PEERS):
            raise w.DevError("Choose --case pcm-gain or string-list and a matching --language")
        if options:
            raise w.DevError("Standalone checks use --case and --language. Pass --build-only to compile.")
        argv = [args.case, args.language, output]
        binary = None
        if args.language in STANDALONE[args.case]:
            binary = compiler_for(args)
            argv.extend(["--cp3c", binary])
        return [*argv, *extra], binary

    prefix = []
    if args.suite == "industry" and extra and not extra[0].startswith("-"):
        prefix = [extra.pop(0)]
    if args.list and "--list" not in extra:
        extra.append("--list")
    if prefix and prefix != ["tech-empower"]:
        # Each upstream project owns its CLI, including the output directory.
        if args.results or args.cp3c or args.case or args.language:
            raise w.DevError("Pass upstream options together, e.g. bench industry -- kostya --case base64")
        if "--list" in extra and prefix != ["benchmarks-game"]:
            raise w.DevError("Use bench industry --list for the full catalog")
        compiler = option_value(extra, "--cp3c")
        return [*prefix, *options, *extra], compiler

    if args.case and not (args.list or "--list" in extra):
        if args.only or args.exclude or args.strict:
            raise w.DevError("Use --only for a suite or --case for an individual driver")
        if args.suite == "industry":
            prefix = ["tech-empower"]
        options = ["--driver", args.case, *options]
        if args.language:
            options.extend(["--lang", args.language])
    elif args.language:
        raise w.DevError("Select a case with --case before specifying --language")
    if inspection:
        return [*prefix, *options, *extra], None

    compiler = option_value(extra, "--cp3c")
    argv = list(prefix)
    if not option_value(extra, "--results"):
        argv.extend(["--results", output])
    if not compiler:
        compiler = compiler_for(args)
        argv.extend(["--cp3c", compiler])
    return [*argv, *options, *extra], compiler


def option_value(argv, name):
    for index, token in enumerate(argv):
        if token.startswith(name + "="):
            return token.split("=", 1)[1]
        if token == name and index + 1 < len(argv):
            return argv[index + 1]
    return None


def finish_work(run_dir, args):
    """Save reports before removing this run's private compiler and build files."""
    work = w.within(run_dir / "work", run_dir)
    output = w.within(work / "output", work)
    if output.is_dir() and (not args.case or args.suite == "standalone"):
        patterns = ("*.json", "*.log", "meta.txt", "run.txt", "actual.txt", "expected.txt",
                    "tech-empower/*.json", "tech-empower/*.txt", "**/verification.json",
                    "**/trials.json", "**/summary.json", "**/receipt.json", "**/build_command.json",
                    "**/result/*.csv", "**/not_a_result.txt")
        for pattern in patterns:
            for path in output.glob(pattern):
                src = w.within(path, output)
                dest = w.within(run_dir / "artifacts" / path.relative_to(output), run_dir)
                dest.parent.mkdir(parents=True, exist_ok=True)
                shutil.copy2(src, dest)
    if work.exists() and not args.keep_output and "--build-only" not in args.extra:
        w.safe_remove(work, run_dir)


def run(args):
    suite = args.suite
    if suite == "standalone" and (args.list or "--list" in args.extra):
        print("\n".join(STANDALONE))
        return 0
    run_dir = w.managed("benchmarks", "runs", w.run_id())
    runner = launcher(suite)
    argv, binary = command(args, run_dir)
    env = environment(binary)
    env["CP3DEV_BENCH_CACHE"] = str(run_dir / "work" / "cache")
    env["BENCH_DEPS"] = str(w.managed("cache", "benchmarks", "deps"))
    if args.dry_run:
        return run_python(runner, *argv, dry_run=True)
    if args.list or any(flag in args.extra for flag in ("--list", "-h", "--help")):
        return run_python(runner, *argv, env=env, quiet=True)
    receipt = run_dir / "cp3dev.json"
    if args.local:
        env["CP3DEV_RESULTS_MD"] = str(run_dir / "results.md")
    record = {
        "suite": suite, "started": w.now(), "revision": w.git("rev-parse", "HEAD"),
        "keep_output": args.keep_output or "--build-only" in args.extra,
        "target": args.target, "config": args.config, "compiler": compiler_details(binary),
        "arguments": [str(value) for value in argv], "local": args.local,
    }
    w.write_json(receipt, record)
    (run_dir / "work").mkdir()
    print(f"Benchmark run {run_dir.name}", flush=True)
    try:
        code = run_python(runner, *argv, env=env, quiet=True)
        record["exit_code"] = code
        return code
    finally:
        record["finished"] = w.now()
        w.write_json(receipt, record)
        try:
            finish_work(run_dir, args)
        finally:
            record["work_remaining"] = (run_dir / "work").exists()
            w.write_json(receipt, record)
            print(f"Reports: {args.results or run_dir / 'artifacts'}" if (run_dir / "artifacts").is_dir()
                  else f"Run record: {receipt}", flush=True)


def register(sub):
    p = sub.add_parser("benchmark", aliases=["bench"], help="Run benchmark suites", allow_abbrev=False,
                       epilog="Full suite options: bench custom -- --help. Upstream launchers: bench industry -- kostya --help")
    build_options(p)
    p.add_argument("suite", nargs="?", choices=("custom", "industry", "standalone"), default="custom")
    p.add_argument("--only", help="Comma-separated benchmark cases/suites")
    p.add_argument("--reps", type=positive)
    p.add_argument("--seconds", type=float)
    p.add_argument("--except", dest="exclude")
    compiler_option(p)
    p.add_argument("--results", help="Override the generated run directory")
    p.add_argument("--local", action="store_true", help="Write Markdown results only to the local run")
    p.add_argument("--keep-output", action="store_true", help="Keep benchmark work files and compiler caches")
    p.add_argument("--strict", action="store_true")
    p.add_argument("--list", action="store_true")
    p.add_argument("--case", help="Standalone case or a custom / TechEmpower case driver")
    p.add_argument("--language")
    p.set_defaults(handler=run)
