"""Group old loose build artifacts with a recoverable, per-run move plan."""
from collections import Counter
from pathlib import Path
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


def candidates():
    cutoff = time.time() - 24 * 3600
    for path in sorted(w.BUILD.iterdir()):
        if path.name == "CMakeCache.txt" or path.is_symlink() or not path.is_file():
            continue
        group = next((name for name, extensions in GROUPS.items()
                      if path.suffix.lower() in extensions), None)
        if group and path.stat().st_mtime < cutoff:
            yield group, path.name


def organize(args):
    if not w.BUILD.exists():
        print("No build directory.")
        return 0
    run = w.named(args.restore) if args.restore else w.run_id()
    root = w.managed("legacy", run)
    manifest = w.managed("legacy", run, "moves.json")
    if args.restore:
        entries = w.read_json(manifest)["files"]
    else:
        entries = list(candidates())
    plan = []
    sizes = Counter()
    counts = Counter()
    for group, name in entries:
        if (group not in GROUPS or Path(name).name != name or name == "CMakeCache.txt"
                or Path(name).suffix.lower() not in GROUPS[group]):
            raise w.DevError("Invalid legacy move entry")
        original = w.managed(name)
        archived = w.managed("legacy", run, group, name)
        source, destination = (archived, original) if args.restore else (original, archived)
        if args.restore and not source.exists() and destination.is_file():
            continue  # A partial move or restore can be resumed.
        if not source.is_file() or source.is_symlink() or destination.exists() or destination.is_symlink():
            raise w.DevError(f"Missing source or conflicting destination: {source} -> {destination}")
        plan.append((source, destination))
        counts[group] += 1
        sizes[group] += source.stat().st_size
        if args.verbose:
            print(f"{source.relative_to(w.ROOT)} -> {destination.relative_to(w.ROOT)}")
    for group in sorted(counts):
        print(f"{group:12} {counts[group]:4} files  {w.human(sizes[group]):>12}")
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
    print(f"Moved {len(plan)} files to {w.BUILD if args.restore else root}")
    return 0
