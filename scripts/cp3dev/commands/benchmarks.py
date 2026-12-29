"""Run benchmark suites and inspect published sections or local receipts."""
from __future__ import annotations

from pathlib import Path
import re
import shutil
import subprocess
import sys

from cp3dev import workspace as w
from cp3dev.commands import tasks
from cp3dev.commands.build import cache_values

RUNNERS = w.ROOT / "scripts/benchmarks"
STANDALONE = {"pcm-gain": ("cp3",), "string-list": ("fresh", "named")}
PEERS = ("cpp", "go", "rust", "python", "java")
SECTION = re.compile(r"<!-- test:([^:]+):start -->\s*(.*?)\s*<!-- test:\1:end -->", re.S)


def launcher(suite):
    return RUNNERS / suite / ("run.py" if suite == "standalone" else "run_benchmark.py")


def cases(suite):
    if suite == "standalone":
        return list(STANDALONE)
    return subprocess.check_output(
        [sys.executable, launcher(suite), "--list"], cwd=w.ROOT, text=True, encoding="utf-8"
    ).splitlines()


def sections(suite):
    if suite == "runs":
        root = w.managed("benchmarks", "runs")
        if not root.exists():
            return {}
        return {p.name: p for p in sorted(root.iterdir(), reverse=True) if p.is_dir()}
    path = w.ROOT / "benchmarks" / suite / "results.md"
    return dict(SECTION.findall(path.read_text(encoding="utf-8")))


def results(args):
    entries = sections(args.suite)
    if not args.name:
        print("\n".join(entries) or "No results recorded.")
        return 0
    if args.name not in entries:
        raise w.DevError(f"Unknown result. List available names with cp3dev results {args.suite}")
    if args.suite != "runs":
        print(entries[args.name])
        return 0
    directory = w.managed("benchmarks", "runs", w.named(args.name))
    print(directory)
    for name in ("cp3dev.json", "results.md", "run.json", "meta.txt", "artifacts/actual.txt",
                 "artifacts/run.json", "artifacts/meta.txt"):
        file = w.within(directory / name, directory)
        if file.is_file():
            print(file.read_text(encoding="utf-8"))
    print("Files:", ", ".join(sorted(p.name for p in directory.iterdir())))
    return 0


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
            binary = tasks.compiler_for(args)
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
        compiler = tasks.compiler_for(args)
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
    env = tasks.environment()
    env["CP3DEV_BENCH_CACHE"] = str(run_dir / "work" / "cache")
    env["BENCH_DEPS"] = str(w.managed("cache", "benchmarks", "deps"))
    argv, binary = command(args, run_dir)
    if args.dry_run:
        return tasks.python(runner, *argv, dry_run=True)
    if args.list or any(flag in args.extra for flag in ("--list", "-h", "--help")):
        return tasks.python(runner, *argv, env=env, quiet=True)
    receipt = run_dir / "cp3dev.json"
    if args.local:
        env["CP3DEV_RESULTS_MD"] = str(run_dir / "results.md")
    record = {
        "suite": suite, "started": w.now(), "revision": w.git("rev-parse", "HEAD"),
        "target": args.target, "config": args.config, "compiler": compiler_details(binary),
        "arguments": [str(value) for value in argv], "local": args.local,
    }
    w.write_json(receipt, record)
    (run_dir / "work").mkdir()
    print(f"Benchmark run {run_dir.name}", flush=True)
    try:
        code = tasks.python(runner, *argv, env=env)
        record["exit_code"] = code
        return code
    finally:
        record["finished"] = w.now()
        w.write_json(receipt, record)
        finish_work(run_dir, args)
