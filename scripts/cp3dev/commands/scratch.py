"""Create and retire isolated workspaces."""

import os

from cp3dev import workspace as w


def scratch(args, confirm):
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


def register(sub):
    p = sub.add_parser("scratch", help="Create, list, locate, and explicitly finish isolated scratch workspaces")
    p.add_argument("action", choices=("create", "list", "path", "finish"))
    p.add_argument("name", nargs="?")
    p.add_argument("--purpose")
    p.add_argument("--yes", action="store_true")
    p.add_argument("--dry-run", action="store_true")
    p.set_defaults(handler=scratch, needs_confirm=True)
