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
    return {
        **os.environ, "CP3_ROOT": str(w.ROOT), "CP3_NO_UPDATE_CHECK": "1",
        "PYTHONPYCACHEPREFIX": str(w.managed("cache", "python")), "PYTHONIOENCODING": "utf-8",
    }


TEST_SUITE = "tests/runner/test_suite.py"
SITE = w.ROOT / "docs/site"
TOOLS = {
    "build-matrix": "vendor/tools/build-matrix.py",
    "prerequisites": "vendor/tools/check-prerequisites.py",
    "lint-layout": "vendor/tools/lint_layout.py",
    "diagnostics": "vendor/tools/check_diagnostics.py",
    "cycle-stats": "vendor/tools/cycle_stats.py",
    "fuzz-graphs": "vendor/tools/fuzz_graphs.py",
    "bundle-toolchain": "vendor/tools/bundle-toolchain.py",
    "benchmark-tests": "scripts/benchmarks/custom/test_run_suite.py",
    "workspace-tests": "scripts/cp3dev/test_workspace.py",
    "nativejson-tests": "scripts/benchmarks/industry/cases/nativejson/test_report.py",
    "test-runner-tests": "tests/runner/test_bounded_process.py",
    "benchmark-oracle": "scripts/benchmarks/custom/oracle.py",
    "setup-java": "scripts/benchmarks/custom/setup-java-undertow.ps1",
    "setup-drogon": "scripts/benchmarks/custom/setup-drogon.ps1",
    "setup-wrk2": "scripts/benchmarks/industry/cases/wrk2/build-wrk2.sh",
}


def docs_actions():
    package = SITE / "package.json"
    try:
        scripts = w.read_json(package)["scripts"]
    except (OSError, ValueError, KeyError, TypeError):
        # Unrelated commands must also work in a partial checkout.
        scripts = {}
    return ("install", *scripts, "verify", "typecheck")


def docs(args):
    if args.action == "verify":
        cmd = ["node", "scripts/verify-docs.mjs"]
    elif args.action == "typecheck":
        cmd = ["node", "node_modules/typescript/bin/tsc", "--noEmit", "--incremental", "false"]
    elif args.action == "install":
        cmd = ["npm", "ci"]
    else:
        cmd = ["npm", "run", args.action]
        if args.extra:
            cmd.append("--")
    cmd[0] = w.command(cmd[0])
    return w.execute([*cmd, *args.extra], cwd=SITE, dry_run=args.dry_run)


def tool(args):
    script = w.ROOT / TOOLS[args.name]
    interpreter = {
        ".py": [sys.executable],
        ".ps1": ["powershell", "-NoProfile", "-File"],
        ".sh": ["bash"],
    }[script.suffix]
    return w.execute([*interpreter, script, *args.extra], dry_run=args.dry_run)


def compiler_for(args):
    if args.cp3c:
        path = Path(args.cp3c)
        path = path if path.is_absolute() else w.ROOT / path
        if not path.is_file() and not args.dry_run:
            raise w.DevError(f"Compiler not found: {path}")
        return path.resolve()
    return require_compiler(args.target, args.config, args.scratch,
                            jobs=args.jobs, dry_run=args.dry_run)


def compiler(args):
    binary = compiler_for(args)
    cwd = w.managed("scratch", w.named(args.cwd)) if args.cwd else w.ROOT
    if args.cwd and not (cwd / ".cp3dev.json").is_file():
        raise w.DevError(f"Unknown scratch workspace: {args.cwd}")
    return w.execute([binary, *args.extra], env=environment(), cwd=cwd, dry_run=args.dry_run)


def test(args):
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
    if not inspection and "--cp3c" not in args.extra:
        argv.extend(["--cp3c", compiler_for(args)])
    if args.extra:
        argv.extend(["--", *args.extra])
    if inspection or args.dry_run:
        return python(TEST_SUITE, *argv, env=environment(), dry_run=args.dry_run, quiet=inspection or args.json)
    from cp3dev.commands.maintenance import discard_outputs, test_outputs
    root = w.ROOT / "tests" / "areas"
    # Multiple cases can share a package root. Wait until all workers exit,
    # and leave outputs retained by earlier --keep-output runs alone.
    before = set(test_outputs(root)) if not args.keep_output else set()
    try:
        env = environment()
        env["CP3DEV_KEEP_TEST_OUTPUT"] = "1" if args.keep_output else "0"
        result = python(TEST_SUITE, *argv, env=env, quiet=args.json)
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
