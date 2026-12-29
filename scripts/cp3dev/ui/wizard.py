"""Compose CLI arguments from interactive choices."""

import json
import os
import shlex
import subprocess
import sys

from cp3dev import workspace as w
from cp3dev.commands import benchmarks, docs, organize, results, testing, tools
from cp3dev.options import CONFIGS
from cp3dev.ui.controls import Back, arguments, choose, confirm, field


OPERATIONS = (
    "Build compiler", "Run tests", "Run benchmarks", "Inspect results",
    "Documentation site", "Run compiler", "Release management",
    "Scratch workspaces", "Organize build files", "Clean workspace",
    "Cache management", "Status / disk usage", "Doctor", "Version",
    "Repository tools", "Initialize workspace", "Custom cp3dev command",
)


def test_command():
    runner = [sys.executable, w.ROOT / testing.TEST_SUITE]
    areas = subprocess.check_output([*runner, "--list-areas"], text=True).splitlines()
    scope = choose("Tests", ("Select areas", "All areas", "List cases", "Area options"))
    if scope == "All areas":
        return ["test"]
    if scope == "Area options":
        return ["test", choose("Test area", areas), "--", "--help"]
    selected = choose("Test areas", areas, multiple=True)
    argv = ["test", *selected]
    if scope == "List cases":
        return [*argv, "--list-cases"]
    modes = ["Run selected areas", "Filter by name", "Custom options"]
    if len(selected) == 1:
        modes.insert(1, "Pick cases")
    mode = choose("Test selection", modes)
    if mode == "Filter by name":
        argv.append("--filter=" + field("Case filter", required=True))
    if mode == "Pick cases":
        listing = [*runner, "--area", selected[0], "--list-cases", "--json"]
        names = json.loads(subprocess.check_output(listing, text=True))
        chosen = choose("Test cases", names, multiple=True)
        argv.append("--filter=" + ",".join(chosen))
    if mode == "Custom options":
        argv.extend(arguments("Test flags (use -- before area flags)"))
    return argv


def benchmark_command():
    suite = choose("Benchmark suite", ("custom", "industry", "standalone"))
    argv = ["benchmark", suite]
    if suite == "standalone":
        case = choose("Case", benchmarks.STANDALONE)
        language = choose("Language", (*benchmarks.STANDALONE[case], *benchmarks.PEERS))
        argv.extend(["--case", case, "--language", language])
        if choose("Standalone", ("Build and verify", "Build only")) == "Build only":
            argv.append("--build-only")
        return argv
    mode = choose("Benchmarks", ("Pick cases", "All cases", "Runner options", "Custom command"))
    if mode == "Runner options":
        return [*argv, "--", "--help"]
    if mode == "Custom command":
        options = arguments("Benchmark flags")
        return [*argv, *options] if options else [*argv, "--", "--help"]
    if mode == "Pick cases":
        chosen = choose("Benchmark cases", benchmarks.cases(suite), multiple=True)
        argv.extend(["--only", ",".join(chosen)])
    destination = choose("Save results", ("Local run only", "Update benchmark tables"))
    if destination == "Local run only":
        argv.append("--local")
    options = arguments("Options such as --reps 3 or --seconds 5")
    argv.extend(options)
    return argv


def scratch_command():
    action = choose("Scratch workspaces", ("list", "create", "path", "finish"))
    if action == "list":
        return ["scratch", action]
    if action == "create":
        name = w.named(field("Workspace name", required=True))
    else:
        names = sorted(p.parent.name for p in w.managed("scratch").glob("*/.cp3dev.json"))
        if not names:
            print("No managed scratch workspaces.")
            raise Back()
        name = choose("Workspace to " + ("discard" if action == "finish" else "locate"), names)
    return ["scratch", action, name]


def output_policy(argv):
    if any(flag in argv for flag in ("--help", "-h", "--list", "--list-cases", "--list-areas",
                                     "--dry-run", "--keep-output", "--build-only")):
        return argv
    if choose("Generated files after the run", ("Clean temporary files", "Keep for debugging"),
              searchable=False) == "Keep for debugging":
        argv.insert(argv.index("--") if "--" in argv else len(argv), "--keep-output")
    return argv


def command(action, invoke):
    if action == "Build compiler":
        return ["build", "--config", choose("Configuration", CONFIGS)]
    if action == "Run tests":
        return output_policy(test_command())
    if action == "Run benchmarks":
        return output_policy(benchmark_command())
    if action == "Inspect results":
        suite = choose("Results", ("custom", "industry", "runs"))
        return ["results", suite, choose("Result", results.sections(suite))]
    if action == "Documentation site":
        operation = choose("Documentation", docs.actions(), default="dev")
        argv = ["docs", operation]
        if operation == "dev":
            flags = arguments("Dev server flags, e.g. --port 3100")
            if flags:
                argv.extend(["--", *flags])
        return argv
    if action == "Run compiler":
        return ["compiler", "--", *(arguments("Compiler arguments") or ["--help"])]
    if action == "Repository tools":
        name = choose("Repository tools", tools.NAMES)
        return ["tool", name, "--", *arguments("Tool arguments")]
    if action == "Custom cp3dev command":
        return arguments("cp3dev") or ["--help"]
    if action == "Release management":
        return ["release", choose("Release", ("prepare", "build", "package", "verify"))]
    if action == "Scratch workspaces":
        return scratch_command()
    if action == "Organize build files":
        argv = ["organize"]
        mode = choose("Organize", ("Group loose files", "Organize legacy layout", "Archive inactive folders",
                                  "Migrate benchmark caches",
                                  "List move plans", "Restore a previous move"))
        if mode == "List move plans":
            return [*argv, "--list"]
        if mode == "Restore a previous move":
            argv.extend(["--restore", choose("Move plan", organize.move_plans())])
        elif mode == "Archive inactive folders":
            names = arguments("Folder names under build to review")
            if not names:
                raise Back()
            argv.extend(["--archive", *(w.named(name) for name in names)])
        elif mode == "Migrate benchmark caches":
            argv.append("--benchmark-cache")
        elif mode == "Organize legacy layout":
            argv.append("--layout")
        if invoke([*argv, "--verbose"]) or not confirm("Move these files?"):
            raise Back()
        return [*argv, "--apply"]
    if action == "Clean workspace":
        category = choose("Review cleanup", ("tests", "compiler", "cache", "benchmarks", "legacy-builds",
                                             "legacy-scripts", "all-generated"))
        argv = ["clean", category]
        if category == "compiler":
            argv.extend(["--config", choose("Configuration", CONFIGS)])
        return [*argv, "--apply"]
    if action == "Cache management":
        operation = choose("Cache", ("stats", "prune"))
        return ["cache", operation] + (["--apply"] if operation == "prune" else [])
    if action == "Version":
        return ["version", choose("Version", ("show", "check", "sync"))]
    return {
        "Status / disk usage": ["status", "--disk"],
        "Doctor": ["doctor"],
        "Initialize workspace": ["init"],
    }[action]


def wizard(invoke):
    previous = None
    while True:
        try:
            action = choose("Developer tools", OPERATIONS, default=previous, root=True)
        except (Back, EOFError):
            return 0
        previous = action
        try:
            argv = command(action, invoke)
            line = (".\\cp3dev.cmd " + subprocess.list2cmdline(argv) if os.name == "nt"
                    else "./cp3dev " + shlex.join(argv))
            print(f"\n{line}", flush=True)
            result = invoke(argv, confirm=confirm)
            if result:
                print(f"Command exited with code {result}.")
        except Back:
            continue
        except EOFError:
            return 0
        except (w.DevError, OSError, ValueError, subprocess.CalledProcessError) as exc:
            print(f"cp3dev: {exc}", file=sys.stderr)
        except SystemExit as exc:
            if exc.code:
                print(f"Invalid operation (exit {exc.code})")
