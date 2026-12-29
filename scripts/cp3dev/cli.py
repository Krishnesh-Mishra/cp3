"""The only public developer CLI; commands and wizard share dispatch."""
from __future__ import annotations

import argparse
import sys

from cp3dev import workspace as w
from cp3dev.commands.maintenance import confirm as confirm_terminal
from cp3dev.commands.registry import register_commands


def parser() -> argparse.ArgumentParser:
    root = argparse.ArgumentParser(
        prog="cp3dev", description="Run without arguments for the interactive wizard.",
        allow_abbrev=False,
    )
    sub = root.add_subparsers(dest="command")
    register_commands(sub)
    return root


def dispatch(args: argparse.Namespace, confirm=confirm_terminal) -> int:
    if getattr(args, "needs_confirm", False):
        return args.handler(args, confirm)
    return args.handler(args)


def needs_no_build_lock(args: argparse.Namespace) -> bool:
    return (getattr(args, "dry_run", False) or args.command in {"status", "doctor", "results", "docs"}
            or (args.command == "test" and (args.list_areas or args.list_cases or "--help" in args.extra))
            or (args.command in {"benchmark", "bench"} and
                (args.list or any(value in args.extra for value in ("--list", "--help", "-h"))))
            or (args.command in {"clean", "organize"} and not args.apply)
            or (args.command == "cache" and (args.action == "stats" or not args.apply))
            or (args.command == "scratch" and args.action in {"list", "path"})
            or (args.command == "version" and args.action != "sync")
            or (args.command == "release" and args.action in {"verify", "publish"}))


def main(argv=None, *, confirm=confirm_terminal):
    p = parser()
    argv = list(sys.argv[1:] if argv is None else argv)
    extra = []
    if argv and argv[0] in {"test", "bench", "benchmark", "tool", "docs", "compiler"} and "--" in argv:
        separator = argv.index("--")
        extra = argv[separator + 1:]
        argv = argv[:separator]
    if len(argv) > 1 and argv[0] in ("bench", "benchmark") and argv[1] in ("custom", "industry", "standalone"):
        args, runner_options = p.parse_known_args(argv)
        for index, token in enumerate(runner_options):
            if token in ("reps", "seconds", "warmup", "concurrency", "duration", "wrk-warmup") and (
                    index == 0 or runner_options[index - 1].replace(".", "", 1).isdigit()):
                runner_options[index] = "--" + token
        extra = runner_options + extra
    else:
        args = p.parse_args(argv)
    args.extra = extra
    try:
        if not args.command:
            if not sys.stdin.isatty() or not sys.stdout.isatty():
                p.print_help()
                return 0
            try:
                from cp3dev.ui.wizard import wizard
            except ImportError as exc:
                if not (exc.name or "").startswith(("prompt_toolkit", "wcwidth")):
                    raise
                raise w.DevError(
                    "Install the interactive wizard with ./cp3dev init --wizard"
                ) from exc
            return wizard(main)
        if needs_no_build_lock(args):
            return dispatch(args, confirm)
        with w.lock():
            return dispatch(args, confirm)
    except (w.DevError, OSError, ValueError) as exc:
        print(f"cp3dev: {exc}", file=sys.stderr)
        return 1
    except KeyboardInterrupt:
        print("\ncp3dev: cancelled", file=sys.stderr)
        return 130
