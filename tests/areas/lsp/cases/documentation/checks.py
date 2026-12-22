"""Documentation displayed by hover, completion and signature help."""

from support.client import (
    completion_items, hover_value, item_documentation, labels, position,
    signature_documentation,
)
from support.fixtures import DOCUMENTED, DOC_STD

def check_documentation(report, session, uri, std_uri):
    """The documentation the editor shows: hover, completion, signature help."""
    response = session.request("textDocument/hover", {
        "textDocument": {"uri": uri},
        "position": position(DOCUMENTED, "function add", 9),
    })
    value = hover_value(response)
    report.check(
        "hover: a documented function shows its description",
        "Adds two numbers." in value,
        value,
    )
    report.check(
        "hover: a documented function shows its @param list",
        "The first number." in value and "The second number." in value,
        value,
    )
    report.check(
        "hover: a documented function shows its @returns text",
        "The sum of a and b." in value,
        value,
    )

    response = session.request("textDocument/hover", {
        "textDocument": {"uri": uri},
        "position": position(DOCUMENTED, "add(1, 2)", 1),
    })
    value = hover_value(response)
    report.check(
        "hover: the call site shows the documentation too",
        "Adds two numbers." in value and "The first number." in value,
        value,
    )

    response = session.request("textDocument/hover", {
        "textDocument": {"uri": uri},
        "position": position(DOCUMENTED, "function greet", 9),
    })
    value = hover_value(response)
    report.check(
        "hover: a `///` documented function shows its description",
        "Greets the world." in value,
        value,
    )

    response = session.request("textDocument/hover", {
        "textDocument": {"uri": uri},
        "position": position(DOCUMENTED, "function speak", 9),
    })
    value = hover_value(response)
    report.check(
        "hover: a documented method shows its description",
        "Greets the given name." in value,
        value,
    )

    # The std surface: the documented signature and the description.
    response = session.request("textDocument/hover", {
        "textDocument": {"uri": std_uri},
        "position": position(DOC_STD, "console.log", 8),
    })
    value = hover_value(response)
    report.check(
        "hover: console.log shows the std documentation",
        "console.log(" in value and "stdout" in value,
        value,
    )
    response = session.request("textDocument/hover", {
        "textDocument": {"uri": std_uri},
        "position": position(DOC_STD, "Math.abs", 5),
    })
    value = hover_value(response)
    report.check(
        "hover: Math.abs shows the documented signature",
        "Math.abs(x: f64): f64" in value,
        value,
    )

    # The completion popup: every std member carries its documentation.
    for probe, namespace in (("const probeConsole = console.", "console"),
                             ("const probeMath = Math.", "Math"),
                             ("const probePath = path.", "path")):
        response = session.request("textDocument/completion", {
            "textDocument": {"uri": std_uri},
            "position": position(DOC_STD, probe, len(probe)),
        })
        items = completion_items(response)
        found = labels(items)
        report.check(
            "completion: %s. offers its members" % namespace,
            items is not None and len(found) > 0,
            found,
        )
        missing = [name for name, item in zip(found, items or [])
                   if not item_documentation(item)]
        report.check(
            "completion: every %s member carries documentation" % namespace,
            items is not None and not missing,
            missing,
        )

    response = session.request("textDocument/completion", {
        "textDocument": {"uri": std_uri},
        "position": position(DOC_STD, "const probeConsole = console.",
                             len("const probeConsole = console.")),
    })
    items = completion_items(response) or []
    log_doc = ""
    for item in items:
        if item.get("label") == "log":
            log_doc = item_documentation(item)
    report.check(
        "completion: the log member documents what it prints",
        "stdout" in log_doc,
        log_doc,
    )

    # The signature help: the callee's documentation and its parameters.
    response = session.request("textDocument/signatureHelp", {
        "textDocument": {"uri": uri},
        "position": position(DOCUMENTED, "add(1, 2)", 4),
    })
    documentation = signature_documentation(response)
    report.check(
        "signatureHelp: the callee's documentation is shown",
        "Adds two numbers." in documentation,
        documentation,
    )
    result = response.get("result")
    parameters = []
    if isinstance(result, dict) and isinstance(result.get("signatures"), list):
        if result["signatures"]:
            parameters = result["signatures"][0].get("parameters") or []
    documented = [
        item for item in parameters
        if isinstance(item, dict) and item.get("documentation")
    ]
    report.check(
        "signatureHelp: the parameters carry their documentation",
        len(documented) == 2,
        parameters,
    )
