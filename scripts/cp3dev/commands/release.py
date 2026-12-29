"""Synchronize versions, package releases and verify checksums."""

import sys

from cp3dev import workspace as w
from cp3dev.commands.build import require_compiler
from cp3dev.options import build_options
from cp3dev.process import run_python


def version(args):
    value = (w.ROOT / "version.txt").read_text().strip()
    print(value)
    if args.action == "check":
        return run_python("vendor/tools/update-version.py", "--check")
    if args.action == "sync":
        return run_python("vendor/tools/update-version.py", dry_run=args.dry_run)
    return 0


def run(args):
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
        return run_python("vendor/tools/update-version.py", dry_run=args.dry_run)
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


def register(sub):
    p = sub.add_parser("release", help="Prepare, build, package or verify a release")
    build_options(p, scratch=False, config=False)
    p.add_argument("action", choices=("prepare", "build", "package", "verify", "publish"), nargs="?", default="package")
    p.set_defaults(handler=run)

    p = sub.add_parser("version", help="Show, check or synchronize compiler version")
    p.add_argument("action", choices=("show", "check", "sync"), nargs="?", default="show")
    p.add_argument("--dry-run", action="store_true")
    p.set_defaults(handler=version)
