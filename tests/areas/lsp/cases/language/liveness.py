"""Check that repeated requests at line boundaries remain well formed."""

def hover_ok(result):
    return result is None or (
        isinstance(result, dict) and isinstance(result.get("contents"), dict))


def completion_ok(result):
    return isinstance(result, dict) and isinstance(result.get("items"), list)


def definition_ok(result):
    return result is None or isinstance(result, list)


def check_sweep(report, session, main_uri, text):
    lines = text.split("\n")
    line_count = text.count("\n") + (0 if text.endswith("\n") else 1)
    positions = []
    for line in range(line_count):
        content = lines[line] if line < len(lines) else ""
        positions.append({"line": line, "character": 0})
        positions.append({"line": line, "character": len(content)})
    methods = (
        ("textDocument/hover", hover_ok),
        ("textDocument/completion", completion_ok),
        ("textDocument/definition", definition_ok),
    )
    for method, accept in methods:
        failures = []
        for spot in positions:
            response = session.request(method, {
                "textDocument": {"uri": main_uri},
                "position": spot,
            })
            if "error" in response or not accept(response.get("result")):
                failures.append((spot, response.get("error"),
                                 response.get("result")))
        report.check(
            "sweep: %s well-formed at %d line boundaries"
            % (method.rsplit("/", 1)[-1], len(positions)),
            not failures,
            failures[:3],
        )
    return len(positions)
