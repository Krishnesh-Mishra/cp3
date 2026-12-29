"""Documentation site tasks from the package manifest."""



from cp3dev import workspace as w


SITE = w.ROOT / "docs/site"


def actions():
    package = SITE / "package.json"
    try:
        scripts = w.read_json(package)["scripts"]
    except (OSError, ValueError, KeyError, TypeError):
        # Unrelated commands must also work in a partial checkout.
        scripts = {}
    return ("install", *scripts, "verify", "typecheck")


def run(args):
    if args.action == "verify":
        cmd = ["node", "scripts/verify-docs.mjs"]
    elif args.action == "typecheck":
        cmd = ["node", "node_modules/typescript/bin/tsc", "--noEmit", "--incremental", "false"]
    elif args.action == "install":
        cmd = ["npm", "ci"]
    else:
        cmd = ["npm", "run", args.action]
        if args.extra:
            cmd.append("--")
    cmd[0] = w.command(cmd[0])
    return w.execute([*cmd, *args.extra], cwd=SITE, dry_run=args.dry_run)


def register(sub):
    p = sub.add_parser("docs", help="Install, develop, build or verify the documentation site",
                       epilog="Pass script arguments after --, e.g. docs dev -- --port 3100")
    p.add_argument("action", choices=actions())
    p.add_argument("--dry-run", action="store_true")
    p.set_defaults(handler=run)
