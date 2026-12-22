"""Completion assertions for semantic event-name and emitter contexts."""

from support.client import completion_items, item_documentation, labels, position
from support.fixtures import CONSOLE_EVENT_STRING, EMITTER_MEMBER, EMITTER_STRING_ARGUMENT

def check_semantic_completion(report, session, event_uri, string_uri,
                              emitter_uri):
    response = session.request("textDocument/completion", {
        "textDocument": {"uri": event_uri},
        "position": position(CONSOLE_EVENT_STRING, '"keyp', len('"keyp')),
    })
    items = completion_items(response)
    found = labels(items)
    report.check(
        "completion: console.on string argument offers only documented events",
        items is not None and set(found) == {"keypress", "line", "close"},
        found,
    )
    keypress = next((item for item in items or []
                     if item.get("label") == "keypress"), {})
    report.check(
        "completion: event literal explains when it fires",
        "each key" in item_documentation(keypress),
        keypress,
    )

    response = session.request("textDocument/completion", {
        "textDocument": {"uri": string_uri},
        "position": position(EMITTER_STRING_ARGUMENT, "Strin", len("Strin")),
    })
    items = completion_items(response)
    string_item = next((item for item in items or []
                        if item.get("label") == "String"), {})
    report.check(
        "completion: string argument offers String(value) with a usable call snippet",
        bool(string_item) and string_item.get("insertText") == "String(${1:value})"
        and string_item.get("insertTextFormat") == 2,
        string_item,
    )

    response = session.request("textDocument/completion", {
        "textDocument": {"uri": emitter_uri},
        "position": position(EMITTER_MEMBER, "ev.\n", len("ev.")),
    })
    items = completion_items(response)
    found = labels(items)
    report.check(
        "completion: EventEmitter instance offers its event methods",
        items is not None and all(name in found for name in
                                  ("on", "once", "off", "emit")),
        found,
    )
