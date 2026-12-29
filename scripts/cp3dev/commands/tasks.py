"""Adapt existing tested corpus, benchmark and packaging implementations."""
from __future__ import annotations

import os
from pathlib import Path
import sys

from cp3dev import workspace as w
from cp3dev.commands.build import require_compiler


def python(relative, *args, **kwargs):
    return w.execute([sys.executable, w.ROOT / relative, *args], **kwargs)


def environment():
    return {**os.environ, "CP3_ROOT": str(w.ROOT), "CP3_NO_UPDATE_CHECK": "1", "PYTHONPYCACHEPREFIX": str(w.managed("cache", "python"))}


def test(args):
    if args.list_areas:
        return python("tests/runner/test_suite.py", "--list-areas")
    binary = require_compiler(args.target, args.config, args.scratch, jobs=args.jobs, dry_run=args.dry_run)
    argv = ["--cp3c", binary]
    if args.area:
        for area in args.area:
            argv += ["--area", area]
    if args.filter:
        argv += ["--filter", args.filter]
    if args.jobs:
        argv += ["--jobs", str(args.jobs)]
    if args.list_cases:
        argv += ["--list-cases"]
    result = python("tests/runner/test_suite.py", *argv, env=environment(), dry_run=args.dry_run)
    if not args.dry_run and not args.list_cases:
        w.write_json(w.managed("tests", "runs", w.run_id() + ".json"), {"completed": w.now(), "target": args.target, "config": args.config, "areas": args.area, "filter": args.filter, "exit_code": result})
    # Only clean generated test outputs, and only after an entire unfiltered suite passes.
    # Keep all artifacts on failure or a targeted run so diagnostics remain reproducible.
    if not result and not args.keep_output and not args.area and not args.filter and not args.list_cases and not args.dry_run:
        from cp3dev.commands.maintenance import clean_tests
        clean_tests(apply=True)
    return result


def benchmark(args):
    suite = args.suite
    if args.list:
        if suite == "standalone":
            print("pcm-gain, string-list")
            return 0
        return python(f"benchmarks/{suite}/runner/run_benchmark.py", "--list")
    binary = require_compiler(args.target, args.config, args.scratch, jobs=args.jobs, dry_run=args.dry_run)
    directory = w.managed("benchmarks", "runs", w.run_id())
    env = environment()
    env["CP3DEV_BENCH_CACHE"] = str(w.managed("cache", "benchmarks"))
    if suite == "standalone":
        if not args.case or not args.language:
            raise w.DevError("Standalone benchmark needs --case and --language")
        return python("benchmarks/standalone/run.py", args.case, args.language, directory, "--cp3c", binary, env=env, dry_run=args.dry_run)
    argv = ["--cp3c", binary, "--results", directory]
    if args.only:
        argv += ["--only", args.only]
    if args.reps:
        argv += ["--reps", str(args.reps)]
    if args.seconds:
        argv += ["--seconds", str(args.seconds)]
    if args.strict:
        argv += ["--strict"]
    return python(f"benchmarks/{suite}/runner/run_benchmark.py", *argv, env=env, dry_run=args.dry_run)


def version(args):
    value = (w.ROOT / "version.txt").read_text().strip()
    print(value)
    if args.action == "check":
        return python("vendor/tools/update-version.py", "--check")
    if args.action == "sync":
        return python("vendor/tools/update-version.py", dry_run=args.dry_run)
    return 0


def release(args):
    value = (w.ROOT / "version.txt").read_text().strip()
    if not value or any(c not in "0123456789abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ.-" for c in value):
        raise w.DevError("Invalid version.txt")
    directory = w.managed("release", "v" + value, args.target)
    if args.action == "verify":
        if not directory.is_dir():
            raise w.DevError(f"No release found: {directory}")
        sums = directory / "SHA256SUMS.txt"
        if not sums.is_file():
            raise w.DevError("No release checksums found")
        for line in sums.read_text(encoding="utf-8-sig").splitlines():
            if not line.strip(): continue
            digest, filename = line.split(maxsplit=1)
            path = w.within(directory / filename.lstrip("*"), directory)
            if not path.is_file() or w.sha256(path) != digest.lower():
                raise w.DevError(f"Integrity check failed: {path}")
            print(f"Verified {path.name}")
        return 0
    if args.action == "prepare":
        return python("vendor/tools/update-version.py", dry_run=args.dry_run)
    if args.action == "publish":
        raise w.DevError("Publishing is intentionally not automatic. Verify the package and publish through the approved release channel.")
    # Sync version before compilation, then use the native packaging scripts without their legacy build defaults.
    w.checked([sys.executable, w.ROOT / "vendor/tools/update-version.py"], dry_run=args.dry_run)
    binary = require_compiler(args.target, "release", jobs=args.jobs, dry_run=args.dry_run)
    if args.action == "build":
        return 0
    if args.target.startswith("windows-"):
        powershell = w.command("powershell")
        arch = args.target.split("-", 1)[1]
        base = [powershell, "-NoProfile", "-File"]
        w.checked([*base, w.ROOT / "dist/packaging/windows/package.ps1", "-BuildDir", binary.parent.parent, "-OutDir", directory, "-Version", value, "-Arch", arch], dry_run=args.dry_run)
        w.checked([*base, w.ROOT / "dist/packaging/windows/build-msi.ps1", "-StageDir", directory / "cp3", "-OutDir", directory, "-Version", value, "-Arch", arch], dry_run=args.dry_run)
        if not args.dry_run:
            artifact = directory / f"cp3-{value}-{args.target}.msi"
            (directory / "SHA256SUMS.txt").write_text(f"{w.sha256(artifact)}  {artifact.name}\n", encoding="utf-8")
    else:
        w.checked([w.command("bash"), w.ROOT / "dist/packaging/linux/package.sh", "--build-dir", binary.parent.parent, "--out-dir", directory], dry_run=args.dry_run)
    if not args.dry_run:
        w.write_json(directory / "cp3dev-release.json", {"version": value, "target": args.target, "revision": w.git("rev-parse", "HEAD"), "completed": w.now()})
    return 0
