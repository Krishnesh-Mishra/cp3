"""Completion assertions for scope, statement, class and type contexts."""

from support.client import completion_items, item_documentation, labels, position
from support.fixtures import (
    CLASS_BODY, NESTED, NO_TRY, PARAM_LIST, PARTIAL_STATEMENT, SCOPE,
    TRY_BLOCK, TYPE_POS,
)

def check_context_completion(report, session, scope_uri, try_uri, notry_uri,
                             class_uri, param_uri, type_uri, nested_uri,
                             partial_uri):
    # The reported screenshot: the cursor is in an expression position.
    response = session.request("textDocument/completion", {
        "textDocument": {"uri": scope_uri},
        "position": position(SCOPE, "console.log(", 12),
    })
    items = completion_items(response)
    found = labels(items)
    illegal = ("finally", "catch", "abstract", "private", "implements",
               "public", "protected", "static", "get", "set", "interface",
               "enum", "as", "of", "in", "let", "const", "var", "class")
    report.check(
        "completion: an expression position offers no illegal keyword",
        items is not None and not any(name in found for name in illegal),
        found,
    )
    report.check(
        "completion: an expression position offers the local declared above",
        items is not None and "a" in found and "b" in found,
        found,
    )
    report.check(
        "completion: an expression position offers the imported name",
        items is not None and "console" in found,
        found,
    )
    report.check(
        "completion: the local scope leads the popup",
        items is not None and bool(found) and found[0] in ("a", "b"),
        found,
    )
    details = {}
    for item in items or []:
        details[item.get("label")] = item.get("detail")
    report.check("completion: a local carries the type the compiler inferred",
                 details.get("a") == "i32", details)
    report.check("completion: the import carries its module",
                 details.get("console") == 'imported from "std/console"',
                 details)

    # Inside a try block, `catch` and `finally` are the keywords that belong.
    response = session.request("textDocument/completion", {
        "textDocument": {"uri": try_uri},
        "position": position(TRY_BLOCK, "    \n", 4),
    })
    items = completion_items(response)
    found = labels(items)
    report.check(
        "completion: inside a try block offers catch and finally",
        items is not None and "catch" in found and "finally" in found,
        found,
    )
    report.check(
        "completion: inside a try block offers no class-member modifier",
        items is not None and not any(name in found for name in
                                      ("private", "public", "protected",
                                       "static", "get", "set")),
        found,
    )

    # Outside a try block they cannot appear.
    response = session.request("textDocument/completion", {
        "textDocument": {"uri": notry_uri},
        "position": position(NO_TRY, "  \n", 2),
    })
    items = completion_items(response)
    found = labels(items)
    report.check(
        "completion: outside a try block offers no catch or finally",
        items is not None and "catch" not in found and "finally" not in found,
        found,
    )

    response = session.request("textDocument/completion", {
        "textDocument": {"uri": partial_uri},
        "position": position(PARTIAL_STATEMENT, "re\n", 2),
    })
    items = completion_items(response)
    found = labels(items)
    report.check(
        "completion: a partial statement keeps return and const suggestions",
        items is not None and "return" in found and "const" in found,
        found,
    )

    # A class body offers the member modifiers, not the statement keywords.
    response = session.request("textDocument/completion", {
        "textDocument": {"uri": class_uri},
        "position": position(CLASS_BODY, "  \n", 2),
    })
    items = completion_items(response)
    found = labels(items)
    report.check(
        "completion: a class body offers the member modifiers",
        items is not None and "private" in found and "static" in found,
        found,
    )
    report.check(
        "completion: a class body offers no statement keyword",
        items is not None and not any(name in found for name in
                                      ("let", "const", "var", "if", "while",
                                       "return", "import")),
        found,
    )

    # A parameter list offers only `ref`.
    response = session.request("textDocument/completion", {
        "textDocument": {"uri": param_uri},
        "position": position(PARAM_LIST, "add(", 4),
    })
    items = completion_items(response)
    found = labels(items)
    report.check(
        "completion: a parameter list offers ref and no statement keyword",
        items is not None and "ref" in found and not any(
            name in found for name in ("let", "const", "if", "return", "class")),
        found,
    )

    # A type position offers the names that name a type, and nothing else.
    response = session.request("textDocument/completion", {
        "textDocument": {"uri": type_uri},
        "position": position(TYPE_POS, "use(c:", 6),
    })
    items = completion_items(response)
    found = labels(items)
    report.check(
        "completion: a type position offers declarations and primitive types",
        items is not None and all(name in found for name in
                                  ("Counter", "Shape", "f64", "string",
                                   "bool", "undefined")),
        found,
    )
    report.check(
        "completion: a type position offers no value or statement keyword",
        items is not None and not any(name in found for name in
                                      ("count", "use", "let", "const")),
        found,
    )
    number_item = next((item for item in items or []
                        if item.get("label") == "f64"), {})
    report.check(
        "completion: built-in type explains itself",
        "64-bit floating-point" in item_documentation(number_item), number_item,
    )

    # The nearest scope leads: the inner local before the outer one.
    response = session.request("textDocument/completion", {
        "textDocument": {"uri": nested_uri},
        "position": position(NESTED, "    \n", 4),
    })
    items = completion_items(response)
    found = labels(items)
    report.check(
        "completion: the nearest scope leads the popup",
        items is not None and len(found) > 1 and found[0] == "inner"
        and found[1] == "outer",
        found,
    )
