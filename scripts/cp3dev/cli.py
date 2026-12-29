"""The only public developer CLI; commands and wizard share dispatch."""
from __future__ import annotations

import argparse
import os
import sys

from cp3dev import workspace as w
from cp3dev.commands import build, maintenance, organize, tasks


TARGETS = ("windows-x64", "windows-arm64", "linux-x64", "linux-arm64")


def positive(value):
    n = int(value)
    if n < 1: raise argparse.ArgumentTypeError("must be positive")
    return n


def build_options(parser, *, scratch=True, config=True):
    parser.add_argument("--target", choices=TARGETS, default=w.host_target())
    if config:
        group = parser.add_mutually_exclusive_group()
        group.add_argument("--config", choices=tuple(build.CONFIGS), default="release")
        group.add_argument("--release", dest="config", action="store_const", const="release")
        group.add_argument("--debug", dest="config", action="store_const", const="debug")
    if scratch: parser.add_argument("--scratch", metavar="NAME")
    parser.add_argument("--jobs", type=positive)
    parser.add_argument("--dry-run", action="store_true", help="Show commands without executing them")


def parser():
    root = argparse.ArgumentParser(prog="cp3dev", description="CP3 developer orchestration: run without arguments for the interactive wizard.", allow_abbrev=False)
    sub = root.add_subparsers(dest="command")
    p = sub.add_parser("init", help="Initialize managed workspace directories and check prerequisites")
    p.add_argument("--dry-run", action="store_true")
    p = sub.add_parser("build", help="Build the native compiler in a validated workspace")
    build_options(p)
    p.add_argument("--fresh", action="store_true", help="Discard and rebuild only the selected compiler tree")
    p.add_argument("--cxx", help="Explicit C++ compiler path; changing it requires --fresh")
    p = sub.add_parser("test", help="Run existing CP3 conformance and tooling test areas")
    build_options(p)
    p.add_argument("area", nargs="*", help="Optional area names, e.g. executions errors cli")
    p.add_argument("--filter")
    p.add_argument("--list-areas", action="store_true")
    p.add_argument("--list-cases", action="store_true")
    p.add_argument("--keep-output", action="store_true", help="Keep generated test outputs even after a full successful suite")
    p = sub.add_parser("benchmark", aliases=["bench"], help="Run existing benchmark suites")
    build_options(p)
    p.add_argument("suite", nargs="?", choices=("custom", "industry", "standalone"), default="custom")
    p.add_argument("--only", help="Comma-separated benchmark cases/suites")
    p.add_argument("--reps", type=positive)
    p.add_argument("--seconds", type=positive)
    p.add_argument("--strict", action="store_true")
    p.add_argument("--list", action="store_true")
    p.add_argument("--case")
    p.add_argument("--language")
    p = sub.add_parser("release", help="Prepare, build, package or verify a release")
    build_options(p, scratch=False, config=False)
    p.add_argument("action", choices=("prepare", "build", "package", "verify", "publish"), nargs="?", default="package")
    p = sub.add_parser("scratch", help="Create, list, locate, and explicitly finish isolated scratch workspaces")
    p.add_argument("action", choices=("create", "list", "path", "finish"))
    p.add_argument("name", nargs="?")
    p.add_argument("--purpose")
    p.add_argument("--yes", action="store_true")
    p.add_argument("--dry-run", action="store_true")
    p = sub.add_parser("organize", help="Group loose build files older than 24 hours by purpose")
    p.add_argument("--restore", metavar="ID", help="Reverse a build/legacy move plan")
    p.add_argument("--verbose", action="store_true", help="Show every path")
    p.add_argument("--apply", action="store_true", help="Move the files after reviewing the preview")
    p = sub.add_parser("clean", help="Preview narrowly scoped cleanup; --apply executes it")
    p.add_argument("category", choices=("tests", "compiler", "cache", "scratch", "benchmarks", "legacy-scripts", "all-generated"), nargs="?", default="all-generated")
    p.add_argument("--target", choices=TARGETS, default=w.host_target())
    p.add_argument("--config", choices=tuple(build.CONFIGS), default="release")
    p.add_argument("--apply", action="store_true")
    p.add_argument("--yes", action="store_true")
    p = sub.add_parser("cache", help="Inspect or prune managed caches")
    p.add_argument("action", choices=("stats", "prune"), nargs="?", default="stats")
    p.add_argument("--apply", action="store_true")
    p.add_argument("--yes", action="store_true")
    p = sub.add_parser("status", help="Show managed builds and protected worktrees")
    p.add_argument("--disk", action="store_true", help="Measure disk consumption (may take time)")
    sub.add_parser("doctor", help="Validate prerequisites and managed build configurations")
    p = sub.add_parser("version", help="Show, check or synchronize compiler version")
    p.add_argument("action", choices=("show", "check", "sync"), nargs="?", default="show")
    p.add_argument("--dry-run", action="store_true")
    return root


def dispatch(args, confirm=maintenance.confirm):
    command = args.command
    if command == "init":
        for part in ("compiler", "cache", "tests", "benchmarks", "release", "scratch", "logs"):
            path = w.managed(part)
            if not args.dry_run: path.mkdir(parents=True, exist_ok=True)
            print(path)
        return maintenance.doctor(args)
    if command == "organize":
        return organize.organize(args)
    if command == "build":
        return build.build(args.target, args.config, scratch=args.scratch, jobs=args.jobs, fresh=args.fresh, cxx=args.cxx, dry_run=args.dry_run)
    if command == "test": return tasks.test(args)
    if command in {"benchmark", "bench"}: return tasks.benchmark(args)
    if command == "release": return tasks.release(args)
    if command == "scratch": return maintenance.scratch(args, confirm)
    if command == "clean": return maintenance.clean(args, confirm)
    if command == "cache":
        if args.action == "stats":
            path = w.managed("cache")
            for child in sorted(path.iterdir()) if path.exists() else []:
                print(maintenance.human_path(child))
            return 0
        args.category = "cache"
        return maintenance.clean(args, confirm)
    if command == "status": return maintenance.status(args)
    if command == "doctor": return maintenance.doctor(args)
    if command == "version": return tasks.version(args)
    return 2


def read_only(args):
    return (getattr(args, "dry_run", False) or args.command in {"status", "doctor"}
            or (args.command == "test" and (args.list_areas or args.list_cases))
            or (args.command in {"benchmark", "bench"} and args.list)
            or (args.command in {"clean", "organize"} and not args.apply)
            or (args.command == "cache" and (args.action == "stats" or not args.apply))
            or (args.command == "scratch" and args.action in {"list", "path"})
            or (args.command == "version" and args.action != "sync")
            or (args.command == "release" and args.action in {"verify", "publish"}))


def main(argv=None, *, confirm=maintenance.confirm):
    p = parser()
    args = p.parse_args(argv)
    try:
        if not args.command:
            if not sys.stdin.isatty() or not sys.stdout.isatty():
                p.print_help()
                return 0
            try:
                from cp3dev.wizard import wizard
            except ImportError as exc:
                if not (exc.name or "").startswith(("prompt_toolkit", "wcwidth")):
                    raise
                raise w.DevError(
                    "Install the interactive wizard with "
                    "python -m pip install -r scripts/cp3dev/requirements.txt"
                ) from exc
            return wizard(main)
        if read_only(args): return dispatch(args, confirm)
        with w.lock(): return dispatch(args, confirm)
    except (w.DevError, OSError, ValueError) as exc:
        print(f"cp3dev: {exc}", file=sys.stderr)
        return 1
    except KeyboardInterrupt:
        print("\ncp3dev: cancelled", file=sys.stderr)
        return 130
