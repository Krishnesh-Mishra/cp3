"""Common argparse types and target settings."""

import argparse

from cp3dev import workspace as w

CONFIGS = {"release": "Release", "debug": "Debug", "relwithdebinfo": "RelWithDebInfo"}
TARGETS = ("windows-x64", "windows-arm64", "linux-x64", "linux-arm64")


def positive(value):
    n = int(value)
    if n < 1:
        raise argparse.ArgumentTypeError("must be positive")
    return n


def build_options(parser, *, scratch=True, config=True):
    parser.add_argument("--target", choices=TARGETS, default=w.host_target())
    if config:
        group = parser.add_mutually_exclusive_group()
        group.add_argument("--config", choices=tuple(CONFIGS), default="release")
        group.add_argument("--release", dest="config", action="store_const", const="release")
        group.add_argument("--debug", dest="config", action="store_const", const="debug")
    if scratch:
        parser.add_argument("--scratch", metavar="NAME")
    parser.add_argument("--jobs", type=positive)
    parser.add_argument("--dry-run", action="store_true", help="Show commands without executing them")
