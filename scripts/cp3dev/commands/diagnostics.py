"""Workspace initialization, health checks and storage reports."""

import os
from pathlib import Path
import shutil
import sys

from cp3dev import workspace as w


def initialize(args):
    if args.wizard:
        w.checked([sys.executable, "-m", "pip", "install", "-r", "scripts/cp3dev/requirements.txt"],
                  dry_run=args.dry_run)
    for part in ("compiler", "cache", "tests", "benchmarks", "release", "scratch", "logs"):
        path = w.managed(part)
        if not args.dry_run: path.mkdir(parents=True, exist_ok=True)
        print(path)
    return doctor(args)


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


def register(sub):
    p = sub.add_parser("init", help="Initialize managed workspace directories and check prerequisites")
    p.add_argument("--dry-run", action="store_true")
    p.add_argument("--wizard", action="store_true", help="Install the terminal UI dependencies")
    p.set_defaults(handler=initialize)

    p = sub.add_parser("status", help="Show managed builds and protected worktrees")
    p.add_argument("--disk", action="store_true", help="Measure disk consumption (may take time)")
    p.set_defaults(handler=status)

    p = sub.add_parser("doctor", help="Validate prerequisites and managed build configurations")
    p.set_defaults(handler=doctor)
