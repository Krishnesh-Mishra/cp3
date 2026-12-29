"""The single ordered list of developer command modules."""

from cp3dev.commands import (
    benchmarks, build, compiler, diagnostics, docs, maintenance,
    organize, release, results, scratch, testing, tools,
)


COMMAND_MODULES = (
    diagnostics, build, compiler, testing, benchmarks, results, docs, tools,
    release, scratch, organize, maintenance,
)


def register_commands(subparsers) -> None:
    for module in COMMAND_MODULES:
        module.register(subparsers)
