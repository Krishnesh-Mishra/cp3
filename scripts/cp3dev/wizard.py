"""Keyboard-driven front end for the same commands used by scripts."""
from __future__ import annotations

import os
import shlex
import subprocess
import sys

from prompt_toolkit import Application, prompt
from prompt_toolkit.key_binding import KeyBindings
from prompt_toolkit.keys import Keys
from prompt_toolkit.layout import HSplit, Layout, Window
from prompt_toolkit.layout.controls import FormattedTextControl
from prompt_toolkit.styles import Style
from prompt_toolkit.validation import Validator

from cp3dev import workspace as w
from cp3dev.commands.build import CONFIGS

STYLE = Style.from_dict({
    "brand": "bold ansicyan",
    "title": "bold",
    "selected": "bg:ansicyan ansiblack bold",
    "hint": "ansibrightblack",
})

OPERATIONS = (
    "Build compiler", "Run tests", "Run benchmarks", "Release management",
    "Scratch workspaces", "Clean workspace", "Cache management",
    "Status / disk usage", "Doctor", "Version", "Initialize workspace",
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


def choose(title, options, *, default=None, root=False, searchable=True):
    options = list(options)
    visible = options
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
        if visible:
            event.app.exit(result=visible[index])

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
            ("class:brand", f"   / {query}" if query else ""),
        ]

    def rows():
        if not visible:
            return [("class:hint", "    No matches. Backspace to edit.")]
        result = []
        for position, item in enumerate(visible):
            if position:
                result.append(("", "\n"))
            if position == index:
                result.append(("[SetCursorPosition]", ""))
                result.append(("class:selected", f"  › {item}  "))
            else:
                result.append(("", f"    {item}"))
        return result

    hint = " ↑↓ Move   Enter Select   Esc " + ("Exit" if root else "Back")
    if searchable:
        hint += "   Type to filter"
    menu = FormattedTextControl(rows, focusable=True, show_cursor=False)
    layout = Layout(HSplit([
        Window(FormattedTextControl(header), height=1),
        Window(menu, dont_extend_height=True),
        Window(FormattedTextControl([("class:hint", hint)]), height=1),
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
    return prompt(
        [("class:brand", " CP3  "), ("class:title", title + "  ")],
        key_bindings=navigation(), style=STYLE, validator=validator,
        validate_while_typing=False, erase_when_done=True,
    ).strip()


def confirm(question, yes=False):
    # Filtering must never turn a destructive action into the default.
    if choose(question, ("Cancel", "Proceed"), searchable=False) == "Cancel":
        print("Cancelled.")
        return False
    return True


def test_command():
    areas = subprocess.check_output(
        [sys.executable, w.ROOT / "tests/runner/test_suite.py", "--list-areas"],
        text=True,
    ).splitlines()
    area = choose("Test area", ["All areas", *areas, "Multiple areas"])
    selected = []
    if area == "Multiple areas":
        selected = field("Area names, separated by spaces", required=True).split()
        if not set(selected).issubset(areas):
            raise w.DevError("Select from " + ", ".join(areas))
    elif area != "All areas":
        selected = [area]
    value = field("Case filter (Enter for all)")
    argv = ["test", *selected]
    if value:
        argv.append("--filter=" + value)
    return argv


def benchmark_command():
    suite = choose("Benchmark suite", ("custom", "industry", "standalone"))
    if suite == "standalone":
        case = choose("Case", ("pcm-gain", "string-list"))
        clients = ["cp3"] if case == "pcm-gain" else ["fresh", "named"]
        language = choose("Language", [*clients, "cpp", "go", "rust", "python", "java"])
        return ["benchmark", suite, "--case", case, "--language", language]
    value = field("Cases, comma-separated (Enter for all)")
    argv = ["benchmark", suite]
    if value:
        argv.append("--only=" + value)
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


def command(action):
    if action == "Build compiler":
        return ["build", "--config", choose("Configuration", CONFIGS)]
    if action == "Run tests":
        return test_command()
    if action == "Run benchmarks":
        return benchmark_command()
    if action == "Release management":
        return ["release", choose("Release", ("prepare", "build", "package", "verify"))]
    if action == "Scratch workspaces":
        return scratch_command()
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
            argv = command(action)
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
        except (w.DevError, subprocess.CalledProcessError) as exc:
            print(f"cp3dev: {exc}", file=sys.stderr)
        except SystemExit as exc:
            print(f"Invalid operation (exit {exc.code})")
