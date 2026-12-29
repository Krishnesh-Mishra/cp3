"""Workspace lifecycle, non-destructive inspection, and guarded cleanup."""
from __future__ import annotations

import os
from pathlib import Path
import shutil
import sys
import zipfile

from cp3dev import workspace as w


def confirm(prompt, yes=False):
    if yes:
        return True
    if not sys.stdin.isatty():
        raise w.DevError("Destructive operations require --yes in non-interactive mode.")
    return input(prompt + " [y/N] ").strip().lower() in {"y", "yes"}


def scratch(args, confirm=confirm):
    base = w.managed("scratch")
    if args.action == "list":
        if base.exists():
            for path in sorted(base.iterdir()):
                marker = path / ".cp3dev.json"
                if marker.is_file():
                    value = w.read_json(marker)
                    print(f"{path.name:30} {value['created']}  {w.human(w.size_of(path))}  {value.get('purpose', '')}")
        return 0
    if not args.name:
        raise w.DevError("Scratch operations require a workspace name.")
    path = w.managed("scratch", w.named(args.name))
    if args.action == "create":
        if path.exists():
            raise w.DevError(f"Scratch already exists: {path}")
        if not args.dry_run:
            path.mkdir(parents=True)
            w.write_json(path / ".cp3dev.json", {"name": args.name, "created": w.now(), "purpose": args.purpose or "", "owner": os.getenv("USERNAME") or os.getenv("USER") or "unknown", "revision": w.git("rev-parse", "HEAD")})
        print(path)
        return 0
    marker = path / ".cp3dev.json"
    if not marker.is_file():
        raise w.DevError(f"Not a managed scratch workspace: {path}")
    if args.action == "path":
        print(path)
        return 0
    print(f"Finish {path}: {w.human(w.size_of(path))}. This discards the workspace; promote important files first.")
    if args.dry_run or not confirm("Discard this scratch workspace?", args.yes):
        return 0
    receipt = w.read_json(marker)
    receipt.update(finished=w.now(), discarded_bytes=w.size_of(path))
    w.safe_remove(path, base)
    w.write_json(w.managed(".cp3dev", "history", "scratch-" + w.run_id() + ".json"), receipt)
    return 0


def test_outputs(root):
    if not root.is_dir():
        return []
    found = []
    for directory, dirs, files in os.walk(root, followlinks=False):
        if ".git" in dirs or ".git" in files:
            dirs.clear()
            continue
        if os.name == "nt" and hasattr(os.path, "isjunction"):
            dirs[:] = [name for name in dirs if not os.path.isjunction(os.path.join(directory, name))]
        if ".cp3" in dirs:
            dirs.remove(".cp3")
            state = Path(directory) / ".cp3"
            if state.resolve() != state:
                continue
            for child in ("build", "cache", "out"):
                path = state / child
                if path.is_dir() and path.resolve() == path:
                    found.append(path)
    return found


def discard_outputs(paths, root, *, worktrees=None):
    if worktrees is None:
        worktrees = w.protected_worktrees()
    for path in paths:
        w.safe_remove(path, root, worktrees=worktrees)
    for state in {path.parent for path in paths}:
        if state.is_dir() and not any(state.iterdir()):
            state.rmdir()


def clean_tests(apply=False, root=None):
    root = root or w.ROOT / "tests" / "areas"
    paths = test_outputs(root)
    total = sum(w.size_of(path) for path in paths)
    print(f"Generated test outputs: {len(paths)} directories, {w.human(total)}")
    if apply:
        discard_outputs(paths, root)
    return total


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
    import hashlib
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
    if category in {"benchmarks", "all-generated"}:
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


def status(args):
    print(f"CP3 {(w.ROOT / 'version.txt').read_text().strip()}  |  {w.host_target()}")
    print(f"Repository: {w.ROOT}")
    if args.disk:
        print("Logical sizes (hard-linked files counted at each path)", flush=True)
        if w.BUILD.is_dir() and w.BUILD.resolve() == w.BUILD:
            sizes = {}
            for path in w.BUILD.iterdir():
                name = path.name if path.is_dir() else "(loose files)"
                sizes[name] = sizes.get(name, 0) + w.size_of(path)
            print(f"{w.human(sum(sizes.values())):>12}  build")
            for name in sorted(sizes, key=sizes.get, reverse=True)[:10]:
                print(f"  {w.human(sizes[name]):>12}  {name}")
        for root in (w.ROOT / "tests", w.ROOT / "benchmarks", w.ROOT / "docs", w.ROOT / "dist"):
            if root.exists(): print(f"{human_path(root)}")
    for directory in (w.managed("compiler"), w.managed("scratch")):
        if directory.exists():
            for marker in directory.glob("*/*/.cp3dev.json" if directory.name == "compiler" else "*/.cp3dev.json"):
                value = w.read_json(marker)
                print(f"{marker.parent.relative_to(w.ROOT)}: {value.get('state', 'active')}")
    print("Registered secondary worktrees:")
    for path in w.protected_worktrees(): print(f"  {path}")
    return 0


def human_path(path):
    return f"{w.human(w.size_of(path)):>12}  {path.relative_to(w.ROOT)}"


def doctor(args):
    print(f"Python {sys.version.split()[0]} | {w.host_target()}")
    missing = []
    for name in ("git", "cmake", "ninja", "g++" if os.name == "nt" else "c++", "clang++"):
        path = shutil.which(name)
        if name == "clang++" and not path and os.name == "nt":
            llvm = Path(os.environ.get("ProgramFiles", "C:/Program Files")) / "LLVM/bin/clang++.exe"
            if llvm.is_file():
                path = str(llvm)
        print(f"{'OK' if path else 'MISSING':8} {name:10} {path or ''}")
        if not path: missing.append(name)
    for marker in w.managed("compiler").glob("*/*/CMakeCache.txt"):
        from cp3dev.commands.build import signature, verify_cache
        try:
            verify_cache(marker.parent, signature(marker.parent.parent.name, marker.parent.name))
            print(f"OK       {marker.parent.relative_to(w.ROOT)}")
        except w.DevError as exc:
            print(f"WARNING  {exc}")
            missing.append(str(marker))
    for old in (w.BUILD / "CMakeCache.txt", w.BUILD / "windows-release", w.BUILD / "linux-release"):
        if old.exists(): print(f"LEGACY   {old.relative_to(w.ROOT)} (not used by cp3dev)")
    return int(bool(missing))
