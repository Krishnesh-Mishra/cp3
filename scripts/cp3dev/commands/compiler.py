"""Resolve and invoke the selected compiler."""

from argparse import Namespace
import os
from pathlib import Path

from cp3dev import workspace as w
from cp3dev.commands.build import require_compiler
from cp3dev.options import build_options
from cp3dev.process import environment


def compiler_for(args: Namespace) -> Path:
    """Explicit option, then CP3C, then the validated managed build."""
    override = args.cp3c or os.environ.get("CP3C")
    if override:
        path = Path(override)
        path = path if path.is_absolute() else w.ROOT / path
        if not path.is_file() and not args.dry_run:
            raise w.DevError(f"Compiler not found: {path}")
        return path.resolve()
    return require_compiler(args.target, args.config, args.scratch,
                            jobs=args.jobs, dry_run=args.dry_run)


def run(args):
    binary = compiler_for(args)
    cwd = w.managed("scratch", w.named(args.cwd)) if args.cwd else w.ROOT
    if args.cwd and not (cwd / ".cp3dev.json").is_file():
        raise w.DevError(f"Unknown scratch workspace: {args.cwd}")
    return w.execute([binary, *args.extra], env=environment(binary), cwd=cwd, dry_run=args.dry_run)


def register(sub):
    p = sub.add_parser("compiler", help="Run the compiler with its arguments after --")
    build_options(p)
    compiler_option(p)
    p.add_argument("--cwd", metavar="TASK", help="Run inside a managed scratch workspace")
    p.set_defaults(handler=run)


def compiler_option(parser):
    parser.add_argument("--cp3c", help="Use this compiler instead of CP3C or the managed build")
