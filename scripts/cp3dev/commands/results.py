"""Inspect tracked benchmark tables and local run receipts."""

import re

from cp3dev import workspace as w

SECTION = re.compile(r"<!-- test:([^:]+):start -->\s*(.*?)\s*<!-- test:\1:end -->", re.S)


def sections(suite):
    if suite == "runs":
        root = w.managed("benchmarks", "runs")
        if not root.exists():
            return {}
        return {p.name: p for p in sorted(root.iterdir(), reverse=True) if p.is_dir()}
    path = w.ROOT / "benchmarks" / suite / "results.md"
    return dict(SECTION.findall(path.read_text(encoding="utf-8")))


def run(args):
    entries = sections(args.suite)
    if not args.name:
        print("\n".join(entries) or "No results recorded.")
        return 0
    if args.name not in entries:
        raise w.DevError(f"Unknown result. List available names with cp3dev results {args.suite}")
    if args.suite != "runs":
        print(entries[args.name])
        return 0
    directory = w.managed("benchmarks", "runs", w.named(args.name))
    print(directory)
    for name in ("cp3dev.json", "results.md", "run.json", "meta.txt", "artifacts/actual.txt",
                 "artifacts/run.json", "artifacts/meta.txt"):
        file = w.within(directory / name, directory)
        if file.is_file():
            print(file.read_text(encoding="utf-8"))
    print("Files:", ", ".join(sorted(p.name for p in directory.iterdir())))
    return 0


def register(sub):
    p = sub.add_parser("results", help="List or inspect recorded benchmark results")
    p.add_argument("suite", choices=("custom", "industry", "runs"))
    p.add_argument("name", nargs="?", help="Result section or local run ID")
    p.set_defaults(handler=run)
