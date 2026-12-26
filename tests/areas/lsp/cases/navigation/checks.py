"""Definitions, symbols, and signature help in the intelligence scenario."""

import os

from support.client import locations, position, start_line
from support.fixtures import IMPORT_MAIN, MAIN, UTIL

def check_definition(report, session, main_uri, import_uri, util_path):
    response = session.request("textDocument/definition", {
        "textDocument": {"uri": main_uri},
        "position": position(MAIN, "total = add", 8),
    })
    found = locations(response)
    report.check(
        "definition: call jumps to same-file function",
        len(found) == 1
        and found[0].get("uri", "").lower().endswith("intel_main.cp3"),
        found,
    )
    report.check(
        "definition: same-file range is the function name",
        start_line(response) == position(MAIN, "function add", 9),
        start_line(response),
    )

    response = session.request("textDocument/definition", {
        "textDocument": {"uri": import_uri},
        "position": position(IMPORT_MAIN, "combine", 0, 1),
    })
    found = locations(response)
    report.check(
        "definition: local import jumps to the exported declaration",
        len(found) == 1
        and found[0].get("uri", "").lower().endswith("intel_util.cp3"),
        found,
    )
    report.check(
        "definition: imported range is the exported name",
        start_line(response) == position(UTIL, "export function combine", 16),
        start_line(response),
    )

    response = session.request("textDocument/definition", {
        "textDocument": {"uri": main_uri},
        "position": position(MAIN, "Math.abs", 2),
    })
    report.check("definition: std import answers no location",
                 locations(response) == [], response.get("result"))

    response = session.request("textDocument/definition", {
        "textDocument": {"uri": main_uri},
        "position": {"line": 0, "character": 0},
    })
    report.check("definition: keyword answers no location",
                 locations(response) == [], response.get("result"))

    # The definition target is not open: the server must read it from disk to
    # render the range (the hook's readFile path).
    report.check("definition: target file exists on disk",
                 os.path.isfile(util_path), util_path)


def check_symbols(report, session, main_uri, util_uri, util_path):
    response = session.request("textDocument/documentSymbol", {
        "textDocument": {"uri": main_uri},
    })
    symbols = response.get("result")
    if not isinstance(symbols, list):
        report.check("documentSymbol: returns a list", False, symbols)
        return
    by_name = {entry.get("name"): entry for entry in symbols
               if isinstance(entry, dict)}
    report.check(
        "documentSymbol: declarations listed",
        all(name in by_name for name in
            ("s", "n", "add", "total", "m", "p", "text", "up")),
        sorted(by_name),
    )
    report.check(
        "documentSymbol: kinds match (function 12, const 14, let 13)",
        by_name.get("add", {}).get("kind") == 12
        and by_name.get("s", {}).get("kind") == 14
        and by_name.get("n", {}).get("kind") == 13,
        {name: by_name.get(name, {}).get("kind") for name in ("add", "s", "n")},
    )

    session.notify("textDocument/didOpen", {
        "textDocument": {
            "uri": util_uri,
            "languageId": "cp3",
            "version": 1,
            "text": UTIL,
        },
    })
    response = session.request("workspace/symbol", {"query": "combine"})
    symbols = response.get("result")
    found = [entry for entry in symbols if isinstance(entry, dict)] \
        if isinstance(symbols, list) else []
    report.check(
        "workspaceSymbol: open-file declaration found",
        len(found) == 1
        and found[0].get("name") == "combine"
        and found[0].get("location", {}).get("uri", "").lower().endswith(
            "intel_util.cp3"),
        found,
    )
    response = session.request("workspace/symbol", {"query": "zzzz-no-symbol"})
    report.check("workspaceSymbol: unknown query answers an empty list",
                 response.get("result") == [], response.get("result"))
    report.check("workspaceSymbol: fixture on disk", os.path.isfile(util_path),
                 util_path)


def check_signature(report, session, main_uri):
    response = session.request("textDocument/signatureHelp", {
        "textDocument": {"uri": main_uri},
        "position": position(MAIN, "add(n, 3)", 4),
    })
    result = response.get("result")
    signature = {}
    if isinstance(result, dict) and isinstance(result.get("signatures"), list):
        if result["signatures"]:
            signature = result["signatures"][0]
    report.check(
        "signatureHelp: function label is the callee type",
        signature.get("label") == "add(a: f64, b: f64): f64",
        signature,
    )
    parameters = signature.get("parameters")
    report.check(
        "signatureHelp: two f64 parameters",
        isinstance(parameters, list) and len(parameters) == 2
        and parameters[0].get("label") == "a: f64"
        and parameters[1].get("label") == "b: f64",
        parameters,
    )
    report.check("signatureHelp: first parameter active",
                 result.get("activeParameter") == 0 if isinstance(result, dict)
                 else False, result)

    response = session.request("textDocument/signatureHelp", {
        "textDocument": {"uri": main_uri},
        "position": position(MAIN, "add(n, 3)", 7),
    })
    result = response.get("result")
    report.check(
        "signatureHelp: second parameter active after the comma",
        isinstance(result, dict) and result.get("activeParameter") == 1,
        result,
    )

    response = session.request("textDocument/signatureHelp", {
        "textDocument": {"uri": main_uri},
        "position": position(MAIN, "const s", 6),
    })
    report.check("signatureHelp: outside a call answers null",
                 response.get("result") is None, response.get("result"))
