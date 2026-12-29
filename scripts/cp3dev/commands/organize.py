"""Preview, group and restore loose files and explicitly selected legacy outputs."""
from collections import Counter
import os
from pathlib import Path
import stat
import time

from cp3dev import workspace as w


GROUPS = {
    "logs": {".log", ".stderr", ".stdout"},
    "scripts": {".py", ".ps1", ".sh", ".cmd", ".bat"},
    "reports": {".json", ".md", ".txt", ".png"},
    "probes": {".cp3", ".hpp", ".patch"},
    "archives": {".zip", ".gz", ".tar", ".vsix"},
    "binaries": {".exe", ".o", ".rmeta"},
}
RESERVED = {
    "benchmarks", "bin", "cache", "cmakefiles", "compiler", "db-local", "dev",
    "game-official-fixtures", "industry-windows-gmp", "legacy", "lib", "linux-release",
    "logs", "nativejson-windows", "out", "release", "scratch", "src", "tests",
    "toolchains", "tools", "windows-debug", "windows-release",
}
BENCHMARKS = w.ROOT / "benchmarks"
OLD_RUNNERS = ("custom/runner", "industry/runner")
LAYOUT = {
    "retired": ("dagcheck", "jsdoc-audit", "linux-release", "windows-release", "shared-test",
                "tech-empower-041", "v040", "windows-v0.2.6-src", "native-paths"),
    "packages": ("release-v0.2.6", "release-v0.3.0"),
    "benchmark-inputs": ("game-official-fixtures", "industry-windows-gmp", "redis-8.12.2-windows"),
}


def loose_files(cutoff):
    for path in sorted(w.BUILD.iterdir()):
        if path.name == "CMakeCache.txt" or path.is_symlink() or not path.is_file():
            continue
        group = next((name for name, extensions in GROUPS.items()
                      if path.suffix.lower() in extensions), None)
        if group and path.stat().st_mtime < cutoff:
            yield group, path.name


def benchmark_files():
    # Limit migration to Git-ignored generated entries. Reject stale source
    # edits in the previous runner directories before moving either tree.
    for name in OLD_RUNNERS:
        if (BENCHMARKS / name).exists():
            if w.git("ls-files", "-co", "--exclude-standard", "--", f"benchmarks/{name}"):
                raise w.DevError(f"Source files still present in benchmarks/{name}")
            if name == "custom/runner":
                deps = BENCHMARKS / name / ".cache/deps"
                if deps.is_dir():
                    for child in sorted(deps.iterdir()):
                        yield "dependencies", child.name
            yield "benchmark-cache", name
    ignored = w.git("ls-files", "-oi", "--exclude-standard", "--directory", "-z", "--", "benchmarks")
    for value in ignored.split("\0"):
        if not value:
            continue
        path = Path(value).relative_to("benchmarks")
        if any(path.is_relative_to(name) for name in OLD_RUNNERS):
            continue
        if path.name in {"__pycache__", ".cp3", "main.exe"} or (
            path.parent.name == "dotnet" and path.name in {"bin", "obj", "publish"}
        ):
            yield "benchmark-cache", path.as_posix()


def locations(root, group, name):
    path = Path(name)
    if group in LAYOUT:
        if name not in LAYOUT[group]:
            raise w.DevError("Unknown migration entry")
        original = w.managed(name)
        if group == "packages":
            return original, w.managed("release", name.removeprefix("release-"), "archive")
        if group == "benchmark-inputs":
            return original, w.managed("cache", "benchmarks", "deps", name)
        return original, w.within(root / group / name, root)
    if group == "benchmark-cache":
        if path.as_posix() not in OLD_RUNNERS and path.name not in {
            "__pycache__", ".cp3", "main.exe", "bin", "obj", "publish"
        }:
            raise w.DevError("Invalid benchmark cache entry")
        return w.within(BENCHMARKS / path, BENCHMARKS), w.within(root / group / path, root)
    if path.name != name or name.lower() == "cmakecache.txt":
        raise w.DevError("Invalid legacy move entry")
    if group == "dependencies":
        original = BENCHMARKS / "custom/runner/.cache/deps" / w.named(name)
        return w.within(original, BENCHMARKS), w.managed("cache", "benchmarks", "deps", name)
    if group == "workspaces":
        if w.named(name).lower() in RESERVED:
            raise w.DevError(f"Protected build directory: {name}")
    elif group not in GROUPS or path.suffix.lower() not in GROUPS[group]:
        raise w.DevError("Invalid legacy move entry")
    return w.managed(name), w.within(root / group / name, root)


def inspect_tree(path, cutoff=None):
    if cutoff and os.stat(path, follow_symlinks=False).st_mtime >= cutoff:
        raise w.DevError(f"Recently modified directory: {path}")
    total = 0
    with os.scandir(path) as entries:
        for entry in entries:
            info = entry.stat(follow_symlinks=False)
            if entry.is_symlink() or getattr(info, "st_file_attributes", 0) & stat.FILE_ATTRIBUTE_REPARSE_POINT:
                raise w.DevError(f"Redirected path: {entry.path}")
            if entry.name.lower() in {".git", "pg_version", ".cp3dev.json"}:
                raise w.DevError(f"Protected directory: {entry.path}")
            if cutoff and (info.st_mtime >= cutoff or entry.name == "CMakeCache.txt"):
                raise w.DevError(f"Recent or path-dependent build: {entry.path}")
            if entry.is_dir(follow_symlinks=False):
                total += inspect_tree(entry.path, cutoff)
            else:
                total += info.st_size
    return total


def move_plans():
    plans = []
    for manifest in w.managed("legacy").glob("*/moves.json"):
        root = manifest.parent
        entries = w.read_json(w.within(manifest, root))["files"]
        if any((locations(root, group, name)[1] if group in LAYOUT else root / group / name).exists()
               for group, name in entries if group != "dependencies"):
            plans.append(w.named(root.name))
    return sorted(plans, reverse=True)


def organize(args):
    if args.list:
        plans = move_plans()
        for name in plans:
            record = w.read_json(w.managed("legacy", name, "moves.json"))
            counts = Counter(group for group, _ in record["files"])
            print(name, " ", ", ".join(f"{n} {group}" for group, n in sorted(counts.items())))
        if not plans:
            print("No saved move plans.")
        return 0
    cutoff = time.time() - 24 * 3600
    run = w.named(args.restore) if args.restore else w.run_id()
    root = w.managed("legacy", run)
    manifest = w.managed("legacy", run, "moves.json")
    if args.restore:
        entries = list(reversed(w.read_json(manifest)["files"]))
    elif args.archive:
        entries = [("workspaces", name) for name in dict.fromkeys(args.archive)]
    elif args.benchmark_cache:
        entries = list(benchmark_files())
    elif args.layout:
        entries = [(group, name) for group, names in LAYOUT.items() for name in names if w.managed(name).exists()]
    else:
        entries = list(loose_files(cutoff)) if w.BUILD.exists() else []

    plan = []
    sizes = Counter()
    counts = Counter()
    worktrees = w.protected_worktrees()
    for group, name in entries:
        original, archived = locations(root, group, name)
        source, destination = (archived, original) if args.restore else (original, archived)
        if args.restore and not source.exists() and destination.exists():
            continue  # A partial move or restore can be resumed.
        if not source.exists() or source.is_symlink() or destination.exists() or destination.is_symlink():
            raise w.DevError(f"Missing source or conflicting destination: {source} -> {destination}")
        for endpoint in (source, destination):
            if any(endpoint.is_relative_to(p) or p.is_relative_to(endpoint) for p in worktrees):
                raise w.DevError(f"Registered Git worktree protected: {endpoint}")
        if group == "workspaces" and not source.is_dir():
            raise w.DevError(f"Expected a directory: {source}")
        if source.is_dir():
            if group in GROUPS:
                raise w.DevError(f"Expected a file: {source}")
            size = inspect_tree(source, cutoff if args.archive else None)
        else:
            size = source.stat().st_size
        plan.append((source, destination))
        counts[group] += 1
        sizes[group] += size
        if args.verbose or group == "workspaces" or args.layout:
            print(f"{source.relative_to(w.ROOT)} -> {destination.relative_to(w.ROOT)}")
    for group in sorted(counts):
        if args.benchmark_cache and group == "benchmark-cache":
            # The dependency subtrees move separately before their old parent.
            sizes[group] -= sizes["dependencies"]
        print(f"{group:16} {counts[group]:4} entries  {w.human(sizes[group]):>12}")
    if not plan:
        print("No eligible files.")
        return 0
    if not args.apply:
        print("Preview only. Use --verbose for paths and --apply to move.")
        return 0
    if not args.restore:
        root.mkdir(parents=True, exist_ok=False)
        w.write_json(manifest, {"created": w.now(), "files": entries})
    print(f"Move plan: {manifest}", flush=True)
    for source, destination in plan:
        destination.parent.mkdir(parents=True, exist_ok=True)
        if destination.exists() or destination.is_symlink():
            raise w.DevError(f"Destination appeared during move: {destination}")
        source.rename(destination)
    print(f"Moved {len(plan)} entries.")
    return 0


def register(sub):
    p = sub.add_parser("organize", help="Group old loose build files or archive selected experiments")
    mode = p.add_mutually_exclusive_group()
    mode.add_argument("--list", action="store_true", help="List saved move plans and their original entry counts")
    mode.add_argument("--layout", action="store_true", help="Group reviewed old workspaces, releases and benchmark inputs")
    mode.add_argument("--restore", metavar="ID", help="Reverse a build/legacy move plan")
    mode.add_argument("--archive", nargs="+", metavar="NAME", help="Archive reviewed inactive build directories")
    mode.add_argument("--benchmark-cache", action="store_true", help="Migrate ignored benchmark artifacts")
    p.add_argument("--verbose", action="store_true", help="Show every path")
    p.add_argument("--apply", action="store_true", help="Move the files after reviewing the preview")
    p.set_defaults(handler=organize)
