"""Keyboard-driven front end for the same commands used by scripts."""
from __future__ import annotations

import json
import os
import shlex
import subprocess
import sys

from prompt_toolkit import Application, PromptSession
from prompt_toolkit.key_binding import KeyBindings
from prompt_toolkit.keys import Keys
from prompt_toolkit.layout import HSplit, Layout, Window
from prompt_toolkit.layout.controls import FormattedTextControl
from prompt_toolkit.styles import Style
from prompt_toolkit.validation import Validator

from cp3dev import workspace as w
from cp3dev.commands import benchmarks, organize, tasks
from cp3dev.commands.build import CONFIGS

STYLE = Style.from_dict({
    "brand": "bold ansicyan",
    "title": "bold",
    "selected": "bg:ansicyan ansiblack bold",
    "hint": "ansibrightblack",
})

OPERATIONS = (
    "Build compiler", "Run tests", "Run benchmarks", "Inspect results",
    "Documentation site", "Run compiler", "Release management",
    "Scratch workspaces", "Organize build files", "Clean workspace",
    "Cache management", "Status / disk usage", "Doctor", "Version",
    "Repository tools", "Initialize workspace", "Custom cp3dev command",
)


class Back(Exception):
    """Cancel a pending selection without executing its command."""


def navigation():
    keys = KeyBindings()

    @keys.add("escape", eager=True)
    def back(event):
        event.app.exit(exception=Back())

    @keys.add("c-c")
    @keys.add("c-d")
    def exit_wizard(event):
        event.app.exit(exception=EOFError())

    return keys


def choose(title, options, *, default=None, root=False, searchable=True, multiple=False):
    options = list(options)
    if not options:
        print("No entries available.")
        raise Back()
    visible = options
    selected = set()
    index = options.index(default) if default in options else 0
    query = ""
    keys = navigation()

    @keys.add("up")
    @keys.add("down")
    def move(event):
        nonlocal index
        if visible:
            step = -1 if event.key_sequence[0].key == Keys.Up else 1
            index = (index + step) % len(visible)

    @keys.add("enter")
    def select(event):
        if selected:
            event.app.exit(result=[item for item in options if item in selected])
        elif visible:
            item = visible[index]
            event.app.exit(result=[item] if multiple else item)

    if multiple:
        @keys.add(" ")
        def toggle(event):
            if visible:
                selected.symmetric_difference_update([visible[index]])

    if searchable:
        @keys.add("backspace")
        @keys.add("<any>")
        def search(event):
            nonlocal query, visible, index
            if event.key_sequence[0].key == Keys.ControlH:
                query = query[:-1]
            elif event.data and event.data.isprintable():
                query += event.data
            else:
                return
            visible = [item for item in options if query.casefold() in item.casefold()]
            index = 0

    def header():
        return [
            ("class:brand", " CP3  "), ("class:title", title),
            ("class:hint", f"   {w.host_target()}"),
            ("class:title", f"   {len(selected)} selected" if selected else ""),
            ("class:brand", f"   / {query}" if query else ""),
        ]

    def rows():
        if not visible:
            return [("class:hint", "    No matches. Backspace to edit.")]
        result = []
        for position, item in enumerate(visible):
            if position:
                result.append(("", "\n"))
            if multiple:
                item = ("[x] " if item in selected else "[ ] ") + item
            if position == index:
                result.append(("[SetCursorPosition]", ""))
                result.append(("class:selected", f"  › {item}  "))
            else:
                result.append(("", f"    {item}"))
        return result

    hint = " ↑↓ Move   Enter Select   Esc " + ("Exit" if root else "Back")
    if multiple:
        hint += "   Space Toggle"
    if searchable:
        hint += "   Type to filter"
    menu = FormattedTextControl(rows, focusable=True, show_cursor=False)
    layout = Layout(HSplit([
        Window(FormattedTextControl(header), height=1),
        Window(menu, dont_extend_height=True),
        Window(FormattedTextControl([("class:hint", hint)]), dont_extend_height=True, wrap_lines=True),
    ]), focused_element=menu)
    return Application(
        layout=layout, key_bindings=keys, style=STYLE, erase_when_done=True,
    ).run()


def field(title, *, required=False):
    validator = None
    if required:
        validator = Validator.from_callable(
            lambda value: bool(value.strip()), error_message="Enter a value or press Esc."
        )
    return PromptSession(erase_when_done=True).prompt(
        [("class:brand", " CP3  "), ("class:title", title), ("class:hint", "   Esc Back  ")],
        key_bindings=navigation(), style=STYLE, validator=validator,
        validate_while_typing=False,
    ).strip()


def confirm(question, yes=False):
    # Filtering must never turn a destructive action into the default.
    if choose(question, ("Cancel", "Proceed"), searchable=False) == "Cancel":
        print("Cancelled.")
        return False
    return True


def arguments(label):
    value = field(label + " (optional)")
    lexer = shlex.shlex(value, posix=True)
    lexer.whitespace_split = True
    lexer.commenters = ""
    if os.name == "nt":
        lexer.escape = ""
    return list(lexer)


def test_command():
    runner = [sys.executable, w.ROOT / tasks.TEST_SUITE]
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
    argv.extend(arguments("Options such as --reps 3 or --seconds 5"))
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
        return ["results", suite, choose("Result", benchmarks.sections(suite))]
    if action == "Documentation site":
        operation = choose("Documentation", tasks.docs_actions(), default="dev")
        argv = ["docs", operation]
        if operation == "dev":
            flags = arguments("Dev server flags, e.g. --port 3100")
            if flags:
                argv.extend(["--", *flags])
        return argv
    if action == "Run compiler":
        return ["compiler", "--", *(arguments("Compiler arguments") or ["--help"])]
    if action == "Repository tools":
        name = choose("Repository tools", sorted(tasks.TOOLS))
        return ["tool", name, "--", *arguments("Tool arguments")]
    if action == "Custom cp3dev command":
        return arguments("cp3dev") or ["--help"]
    if action == "Release management":
        return ["release", choose("Release", ("prepare", "build", "package", "verify"))]
    if action == "Scratch workspaces":
        return scratch_command()
    if action == "Organize build files":
        argv = ["organize"]
        mode = choose("Organize", ("Group loose files", "Archive inactive folders",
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
        if invoke([*argv, "--verbose"]) or not confirm("Move these files?"):
            raise Back()
        return [*argv, "--apply"]
    if action == "Clean workspace":
        category = choose("Review cleanup", ("tests", "compiler", "cache", "legacy-scripts", "all-generated"))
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
