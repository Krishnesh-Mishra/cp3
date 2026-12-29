"""Keyboard-driven selection, confirmation and text fields."""

import os
import shlex

from prompt_toolkit import Application, PromptSession
from prompt_toolkit.key_binding import KeyBindings
from prompt_toolkit.keys import Keys
from prompt_toolkit.layout import HSplit, Layout, Window
from prompt_toolkit.layout.controls import FormattedTextControl
from prompt_toolkit.styles import Style
from prompt_toolkit.validation import Validator

from cp3dev import workspace as w


STYLE = Style.from_dict({
    "brand": "bold ansicyan",
    "title": "bold",
    "selected": "bg:ansicyan ansiblack bold",
    "hint": "ansibrightblack",
})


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
