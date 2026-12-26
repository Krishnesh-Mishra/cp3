"""LSP capability, hover, and diagnostic checks."""

from support.client import diagnostics_for, hover_value, position
from support.fixtures import MAIN

def check_capabilities(report, response):
    result = response.get("result")
    caps = result.get("capabilities", {}) if isinstance(result, dict) else {}
    report.check("initialize: full text sync", caps.get("textDocumentSync") == 1)
    completion = caps.get("completionProvider")
    report.check(
        "initialize: completion triggers ., \", :, and @",
        isinstance(completion, dict)
        and completion.get("triggerCharacters") == [".", '"', ":", "@"],
        completion,
    )
    signature = caps.get("signatureHelpProvider")
    report.check(
        "initialize: signature triggers ( and ,",
        isinstance(signature, dict)
        and signature.get("triggerCharacters") == ["(", ","],
        signature,
    )
    for key in ("hoverProvider", "definitionProvider", "documentSymbolProvider", "inlayHintProvider",
                "workspaceSymbolProvider", "documentFormattingProvider"):
        report.check("initialize: " + key, caps.get(key) is True)


def check_hover(report, session, uri):
    response = session.request("textDocument/hover", {
        "textDocument": {"uri": uri},
        "position": position(MAIN, "const s", 6),
    })
    value = hover_value(response)
    report.check("hover: const s = \"x\" is string", "s: string" in value, value)

    response = session.request("textDocument/hover", {
        "textDocument": {"uri": uri},
        "position": position(MAIN, "function add", 9),
    })
    value = hover_value(response)
    report.check(
        "hover: function declaration is its function type",
        "add:" in value and "=> f64" in value,
        value,
    )

    response = session.request("textDocument/hover", {
        "textDocument": {"uri": uri},
        "position": position(MAIN, "Math.abs", 5),
    })
    value = hover_value(response)
    report.check(
        "hover: std member Math.abs is a function",
        "abs:" in value and "=>" in value,
        value,
    )

    response = session.request("textDocument/hover", {
        "textDocument": {"uri": uri},
        "position": {"line": 0, "character": 0},
    })
    report.check("hover: keyword answers null", response.get("result") is None,
                 response.get("result"))


def check_language_diagnostics(report, session, shadow_uri, reserved_uri,
                               assignment_uri, callback_uri):
    report.check(
        "diagnostics: publication identifies the checked document version",
        any(note.get("method") == "textDocument/publishDiagnostics"
            and note["params"].get("uri") == reserved_uri
            and note["params"].get("version") == 1 for note in session.notifications),
    )
    shadow = diagnostics_for(session, shadow_uri)
    report.check(
        "diagnostics: shadowing the JS built-in Object is valid",
        shadow is not None and not any(item.get("severity") == 1 for item in shadow),
        shadow,
    )
    reserved = diagnostics_for(session, reserved_uri)
    report.check(
        "diagnostics: a reserved keyword cannot be a binding name",
        reserved is not None and any(
            item.get("severity") == 1 and "syntax error" in item.get("message", "")
            for item in reserved
        ),
        reserved,
    )
    assignments = diagnostics_for(session, assignment_uri)
    assignment_codes = {
        str(item.get("code", "")) for item in (assignments or [])
        if item.get("severity") == 1
    }
    report.check(
        "diagnostics: incompatible object-property assignment is underlined",
        "CP3401" in assignment_codes,
        assignments,
    )
    report.check(
        "diagnostics: const rebinding is underlined",
        "CP3408" in assignment_codes,
        assignments,
    )
    report.check(
        "diagnostics: assigning one string property value to another is valid",
        assignments is not None and not any(
            item.get("severity") == 1 and
            item.get("range", {}).get("start", {}).get("line") == 1
            for item in assignments
        ),
        assignments,
    )
    callback = diagnostics_for(session, callback_uri)
    callback_errors = [item for item in (callback or [])
                       if item.get("severity") == 1]
    callback_codes = {str(item.get("code", "")) for item in callback_errors}
    report.check(
        "diagnostics: unsupported EventEmitter type arguments are rejected",
        "CP3401" in callback_codes and any("Events map" in item["message"] for item in callback_errors),
        callback,
    )
    extra_param = next((item for item in callback_errors
                        if "callback parameter 'aa'" in item.get("message", "")), None)
    report.check(
        "diagnostics: an event callback's extra required parameter is underlined",
        extra_param is not None and "CP3401" in callback_codes,
        callback,
    )
