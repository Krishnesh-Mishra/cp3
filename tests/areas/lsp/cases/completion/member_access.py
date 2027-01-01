"""Completion assertions for members, imports, partial and broken sources."""

from support.client import completion_items, item_documentation, labels, position
from support.fixtures import (
    BROKEN_STRING, CONCURRENCY_MEMBER, IMPORT_SPEC, LOCAL_SPEC, MEMBER, NETWORK_REQUEST_MEMBER,
    NETWORK_RESPONSE_MEMBER, NETWORK_SERVER_MEMBER, OBJECT_MEMBER,
    OBJECT_PARTIAL_MEMBER,
)

def check_completion(report, session, member_uri, concurrency_uri, object_uri,
                     object_partial_uri, server_uri, request_uri, response_uri,
                     broken_dot_uri, broken_string_uri, spec_uri, local_uri,
                     main_uri, stdlib_partial_uri, stdlib_type_partial_uri):
    response = session.request("textDocument/completion", {
        "textDocument": {"uri": member_uri},
        "position": position(MEMBER, "const probeMath = Math.", 23),
    })
    items = completion_items(response)
    found = labels(items)
    report.check(
        "completion: Math. offers std/math members",
        items is not None and "abs" in found and "ceil" in found
        and "PI" in found,
        found,
    )
    report.check(
        "completion: Math. offers nothing from other namespaces",
        items is not None and "join" not in found and "toUpperCase" not in found,
        found,
    )

    for marker, required, forbidden in [
        ("probeAsync = parallel.", {"run", "for", "map", "reduce", "isIdle", "whenIdle"}, {"onIdle"}),
        ("probeSync = syncParallel.", {"run", "for", "map", "reduce"}, {"isIdle", "whenIdle"}),
        ("probePool = jobs.", {"run", "info", "broadcast", "warm", "resize", "close"}, {"request"}),
        ("probeStatus = jobs.info.", {"size", "active", "idle", "pending"}, {"run"}),
        ("probeSlot = slot.", {"id", "onTask", "on", "emit", "onClose"}, {"onRequest"}),
        ("probeReply = req.", {"data", "settled", "return", "reject"}, {"onTask"}),
    ]:
        response = session.request("textDocument/completion", {
            "textDocument": {"uri": concurrency_uri},
            "position": position(CONCURRENCY_MEMBER, marker, len(marker)),
        })
        result = set(labels(completion_items(response)))
        report.check("completion: concurrency members for " + marker,
                     required <= result and result.isdisjoint(forbidden), sorted(result))

    response = session.request("textDocument/completion", {
        "textDocument": {"uri": member_uri},
        "position": position(MEMBER, "const probePath = path.", 23),
    })
    items = completion_items(response)
    found = labels(items)
    report.check(
        "completion: path. offers std/path members",
        items is not None and "join" in found and "dirname" in found,
        found,
    )
    report.check(
        "completion: path. filters invalid members",
        items is not None and "abs" not in found,
        found,
    )

    response = session.request("textDocument/completion", {
        "textDocument": {"uri": member_uri},
        "position": position(MEMBER, "const probeText = text.", 23),
    })
    items = completion_items(response)
    found = labels(items)
    report.check(
        "completion: string receiver offers string members",
        items is not None and "toUpperCase" in found and "length" in found,
        found,
    )
    report.check(
        "completion: string receiver filters array members",
        items is not None and "push" not in found and "abs" not in found,
        found,
    )

    response = session.request("textDocument/completion", {
        "textDocument": {"uri": object_uri},
        "position": position(OBJECT_MEMBER, "Obj.\n", 4),
    })
    items = completion_items(response)
    found = labels(items)
    report.check(
        "completion: object literal receiver offers its declared properties",
        items is not None and "name" in found and "toUpperCase" not in found,
        found,
    )

    response = session.request("textDocument/completion", {
        "textDocument": {"uri": object_partial_uri},
        "position": position(OBJECT_PARTIAL_MEMBER, "Obj.na\n", 6),
    })
    items = completion_items(response)
    found = labels(items)
    report.check(
        "completion: object property completion works during partial identifier typing",
        items is not None and "name" in found,
        found,
    )

    response = session.request("textDocument/completion", {
        "textDocument": {"uri": server_uri},
        "position": position(NETWORK_SERVER_MEMBER, "app.\n", 4),
    })
    items = completion_items(response)
    found = labels(items)
    report.check(
        "completion: typed network server offers every supported HTTP route method",
        items is not None and all(name in found for name in
                                  ("get", "post", "put", "delete", "patch",
                                   "head", "options", "any", "use", "listen",
                                   "close")),
        found,
    )

    response = session.request("textDocument/completion", {
        "textDocument": {"uri": request_uri},
        "position": position(NETWORK_REQUEST_MEMBER, "  req.\n", 6),
    })
    items = completion_items(response)
    found = labels(items)
    report.check(
        "completion: HTTP request callback has a typed request surface",
        items is not None and all(name in found for name in
                                  ("method", "path", "params", "query",
                                   "headers", "text", "json")),
        found,
    )
    request_text = next((item for item in items or []
                         if item.get("label") == "text"), {})
    report.check(
        "completion: HTTP request method explains its behavior",
        "full request body as text" in item_documentation(request_text),
        request_text,
    )

    response = session.request("textDocument/completion", {
        "textDocument": {"uri": response_uri},
        "position": position(NETWORK_RESPONSE_MEMBER, "  res.\n", 6),
    })
    items = completion_items(response)
    found = labels(items)
    report.check(
        "completion: HTTP response callback has a typed response surface",
        items is not None and all(name in found for name in
                                  ("status", "header", "text", "json", "send",
                                   "write", "end")),
        found,
    )
    response_write = next((item for item in items or []
                           if item.get("label") == "write"), {})
    report.check(
        "completion: HTTP response write documents accepted byte/text chunks",
        "raw Buffer bytes" in item_documentation(response_write),
        response_write,
    )

    response = session.request("textDocument/completion", {
        "textDocument": {"uri": broken_dot_uri},
        "position": {"line": 0, "character": len("const x = .")},
    })
    items = completion_items(response)
    report.check("completion: stray dot is a well-formed empty list",
                 items == [], items)

    response = session.request("textDocument/completion", {
        "textDocument": {"uri": broken_string_uri},
        "position": {"line": 0, "character": len(BROKEN_STRING.rstrip("\n"))},
    })
    items = completion_items(response)
    report.check(
        "completion: unterminated string is a well-formed empty list",
        items == [], items)

    response = session.request("textDocument/completion", {
        "textDocument": {"uri": spec_uri},
        "position": {"line": 0, "character": len(IMPORT_SPEC)},
    })
    items = completion_items(response)
    found = labels(items)
    report.check(
        "completion: import specifier offers std modules",
        items is not None and "std/math" in found and "std/path" in found
        and "std/console" in found,
        found,
    )

    response = session.request("textDocument/completion", {
        "textDocument": {"uri": local_uri},
        "position": {"line": 0, "character": len(LOCAL_SPEC)},
    })
    items = completion_items(response)
    report.check("completion: relative specifier answers nothing (no disk scan)",
                 items == [], items)

    response = session.request("textDocument/completion", {
        "textDocument": {"uri": main_uri},
        "position": {"line": 0, "character": 0},
    })
    items = completion_items(response)
    found = labels(items)
    report.check(
        "completion: top level offers declarations and keywords",
        items is not None and all(name in found for name in
                                  ("add", "s", "function", "class", "import",
                                   "const")),
        found,
    )


    response = session.request("textDocument/completion", {
        "textDocument": {"uri": stdlib_partial_uri},
        "position": {"line": 0, "character": len("consol")},
    })
    items = completion_items(response)
    found = labels(items)
    for label in ("parallel", "syncParallel", "WorkerPool"):
        entry = next((it for it in (items or []) if it.get("label") == label), {})
        expected = 'import { ' + label + ' } from "std/concurrency"'
        report.check("completion: auto-import " + label,
                     any(expected in e.get("newText", "") for e in entry.get("additionalTextEdits", [])),
                     entry)
    console_entry = next((it for it in (items or []) if it.get("label") == "console"),
                          None)
    has_console_import_edit = (
        console_entry is not None and
        any("import console from \"std/console\"" in e.get("newText", "")
            for e in console_entry.get("additionalTextEdits", []))
    )
    report.check(
        "completion: bare stdlib 'console' carries an auto-import additionalTextEdits",
        items is not None and "console" in found and has_console_import_edit,
        items,
    )

    response = session.request("textDocument/completion", {
        "textDocument": {"uri": stdlib_type_partial_uri},
        "position": {"line": 0, "character": len("const x: ")},
    })
    items = completion_items(response)
    found = labels(items)
    buffer_entry = next((it for it in (items or []) if it.get("label") == "Buffer"),
                        None)
    has_buffer_import_edit = (
        buffer_entry is not None and
        any("std/data" in e.get("newText", "")
            for e in buffer_entry.get("additionalTextEdits", []))
    )
    report.check(
        "completion: type position offers builtin Buffer with no auto-import edit",
        items is not None and "Buffer" in found and not has_buffer_import_edit,
        items,
    )
