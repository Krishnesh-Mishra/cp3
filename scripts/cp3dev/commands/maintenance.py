"""Preview and apply explicit cleanup operations."""

import hashlib
from pathlib import Path
import sys
import zipfile

from cp3dev import workspace as w
from cp3dev.commands.diagnostics import human_path
from cp3dev.options import TARGETS, CONFIGS
from cp3dev.output_cleanup import clean_tests


def confirm(prompt, yes=False):
    if yes:
        return True
    if not sys.stdin.isatty():
        raise w.DevError("Destructive operations require --yes in non-interactive mode.")
    return input(prompt + " [y/N] ").strip().lower() in {"y", "yes"}


def legacy_scripts():
    # Loose build-root scripts are not permanent source. Never descend into a
    # copied checkout, worktree, fixture folder, or toolchain to find scripts.
    return sorted(path for path in w.BUILD.iterdir() if path.is_file() and not path.is_symlink() and path.suffix.lower() in {".py", ".ps1", ".sh", ".cmd", ".bat"}) if w.BUILD.exists() else []


def archive_legacy_scripts(paths):
    if not paths:
        return
    destination = w.managed(".cp3dev", "history", "legacy-scripts-" + w.run_id() + ".zip")
    destination.parent.mkdir(parents=True, exist_ok=True)
    hashes = {path.name: w.sha256(path) for path in paths}
    with zipfile.ZipFile(destination, "x", compression=zipfile.ZIP_DEFLATED) as archive:
        for path in paths:
            archive.write(path, path.name)
    with zipfile.ZipFile(destination) as archive:
        if archive.testzip() is not None or any(hashlib.sha256(archive.read(name)).hexdigest() != digest for name, digest in hashes.items()):
            raise w.DevError("Archive verification failed; original scripts retained.")
    for path in paths:
        if w.sha256(path) != hashes[path.name]:
            raise w.DevError(f"Script changed during backup: {path}; original retained.")
        w.safe_remove(path, w.BUILD)
    print(f"Archived and retired {len(paths)} loose scripts: {destination}")


def clean(args, confirm=confirm):
    category = args.category
    if getattr(args, "test_root", None) is not None and category != "tests":
        raise w.DevError("--test-root requires clean tests")
    if getattr(args, "plan", None) is not None and category != "archived-cache":
        raise w.DevError("--plan requires clean archived-cache")
    if category in {"legacy-builds", "benchmarks"}:
        from cp3dev.commands.retired import clean_outputs
        return clean_outputs(args, confirm)
    if category == "archived-cache":
        from cp3dev.commands.organize import locations
        if not args.plan:
            raise w.DevError("Select a migration with --plan ID")
        root = w.managed("legacy", w.named(args.plan))
        manifest = w.within(root / "moves.json", root)
        record = w.read_json(manifest)
        entries = [pair for pair in record["files"] if pair[0] == "benchmark-cache"]
        paths = [locations(root, *pair)[1] for pair in entries]
        if any(not p.exists() for p in paths):
            raise w.DevError("Incomplete or restored archive, refusing cleanup")
        print(f"{root}: {len(paths)} archived cache entries, {w.human(sum(map(w.size_of, paths)))}")
        if paths and args.apply and confirm("Permanently discard these archived benchmark caches?", args.yes):
            worktrees = w.protected_worktrees()
            for pair, path in zip(entries, paths):
                w.safe_remove(path, root, worktrees=worktrees)
                record["files"].remove(pair)
                record.setdefault("discarded", []).append(pair)
                w.write_json(manifest, record)
        return 0
    # By default, clean is a preview. Explicit --apply is always necessary.
    if category == "tests":
        root = w.ROOT / "tests" / "areas"
        if args.test_root is not None:
            relative = Path(args.test_root)
            if relative.anchor or ".." in relative.parts or relative.name not in {"tests", "cp3-cli-tests"}:
                raise w.DevError("Expected a relative tests or cp3-cli-tests directory under build")
            root = w.managed(relative)
        print(root)
        clean_tests(False, root)
        if args.apply and confirm("Delete only generated test build/cache/out outputs?", args.yes):
            clean_tests(True, root)
        return 0
    if category == "legacy-scripts":
        paths = legacy_scripts()
        print(f"{len(paths)} loose build scripts, {w.human(sum(w.size_of(p) for p in paths))}; an archive will be retained.")
        if args.apply and confirm("Archive and retire these loose scripts?", args.yes):
            archive_legacy_scripts(paths)
        return 0
    # No blanket recursive removal of build: legacy worktrees, data and release
    # evidence may be present. Managed categories below have narrow ownership.
    paths = []
    if category == "compiler":
        directory = w.compiler_dir(args.target, args.config)
        if directory.exists():
            if not (directory / ".cp3dev.json").is_file():
                raise w.DevError(f"Unmanaged compiler tree: {directory}")
            paths.append(directory)
    if category in {"cache", "all-generated"}:
        # Preserve installed dependencies between runs.
        for child in (("python",), ("benchmarks", "custom"), ("benchmarks", "industry")):
            path = w.managed("cache", *child)
            if path.exists(): paths.append(path)
    if category in {"scratch", "all-generated"}:
        base = w.managed("scratch")
        if base.exists():
            print("Active scratch workspaces are never bulk-deleted; use scratch finish NAME.")
    if category == "all-generated":
        # Runs may contain unique performance evidence. Keep results, prune cache only.
        print("Benchmark result receipts are protected; use cache prune for generated cache.")
    if category == "all-generated":
        clean_tests(False)
    for path in paths:
        print(f"{w.human(w.size_of(path)):>12}  {path.relative_to(w.ROOT)}")
    if not paths and category != "all-generated":
        print("No eligible managed outputs.")
    if args.apply and confirm("Remove the listed generated outputs?", args.yes):
        for path in paths:
            w.safe_remove(path, w.BUILD)
        if category == "all-generated": clean_tests(True)
    elif not args.apply:
        print("Preview only; use --apply to execute.")
    return 0


def cache(args, confirm):
    if args.action == "stats":
        path = w.managed("cache")
        for child in sorted(path.iterdir()) if path.exists() else []:
            print(human_path(child))
        return 0
    args.category = "cache"
    return clean(args, confirm)


def register(sub):
    p = sub.add_parser("clean", help="Preview narrowly scoped cleanup; --apply executes it")
    p.add_argument("category", choices=("tests", "compiler", "cache", "scratch", "benchmarks", "legacy-scripts",
                                        "all-generated", "archived-cache", "legacy-builds"),
                   nargs="?", default="all-generated")
    p.add_argument("--test-root", help="For clean tests, a tests or cp3-cli-tests directory relative to build")
    p.add_argument("--plan", help="For clean archived-cache, the benchmark cache migration ID")
    p.add_argument("--target", choices=TARGETS, default=w.host_target())
    p.add_argument("--config", choices=tuple(CONFIGS), default="release")
    p.add_argument("--apply", action="store_true")
    p.add_argument("--yes", action="store_true")
    p.set_defaults(handler=clean, needs_confirm=True)

    p = sub.add_parser("cache", help="Inspect or prune managed caches")
    p.add_argument("action", choices=("stats", "prune"), nargs="?", default="stats")
    p.add_argument("--apply", action="store_true")
    p.add_argument("--yes", action="store_true")
    p.set_defaults(handler=cache, needs_confirm=True)
