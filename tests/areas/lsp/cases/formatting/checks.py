"""Compare LSP formatting with command-line formatting."""

import os
import subprocess

from support.client import file_uri, write_fixture
from support.fixtures import BROKEN_STRING, MESSY

def check_formatting(report, session, cp3c, work, evidence):
    path = write_fixture(work, "intel_format.cp3", MESSY)
    uri = file_uri(path)
    session.notify("textDocument/didOpen", {
        "textDocument": {
            "uri": uri,
            "languageId": "cp3",
            "version": 1,
            "text": MESSY,
        },
    })
    response = session.request("textDocument/formatting", {
        "textDocument": {"uri": uri},
        "options": {"tabSize": 2, "insertSpaces": True},
    })
    edits = response.get("result")
    report.check(
        "formatting: one whole-document edit",
        isinstance(edits, list) and len(edits) == 1
        and isinstance(edits[0], dict)
        and isinstance(edits[0].get("newText"), str),
        edits,
    )
    new_text = edits[0].get("newText", "") if isinstance(edits, list) and edits \
        else ""

    fmt = subprocess.run([cp3c, "fmt", path], capture_output=True, timeout=120)
    with open(path, "rb") as handle:
        on_disk = handle.read()
    report.check("formatting: cp3c fmt succeeded", fmt.returncode == 0,
                 fmt.stderr.decode("utf-8", "replace"))
    report.check(
        "formatting: LSP bytes equal cp3c fmt bytes",
        on_disk == new_text.encode("utf-8"),
        "lsp=%r disk=%r" % (new_text, on_disk),
    )

    session.notify("textDocument/didChange", {
        "textDocument": {"uri": uri, "version": 2},
        "contentChanges": [{"text": on_disk.decode("utf-8")}],
    })
    response = session.request("textDocument/formatting", {
        "textDocument": {"uri": uri},
        "options": {"tabSize": 2, "insertSpaces": True},
    })
    report.check("formatting: formatted document yields no edits",
                 response.get("result") == [], response.get("result"))

    broken = os.path.join(work, "intel_broken_string.cp3")
    fmt = subprocess.run([cp3c, "fmt", broken], capture_output=True,
                         timeout=120)
    report.check("formatting: cp3c fmt refuses lexical errors",
                 fmt.returncode != 0, fmt.returncode)
    session.notify("textDocument/didOpen", {
        "textDocument": {
            "uri": file_uri(broken),
            "languageId": "cp3",
            "version": 1,
            "text": BROKEN_STRING,
        },
    })
    response = session.request("textDocument/formatting", {
        "textDocument": {"uri": file_uri(broken)},
        "options": {"tabSize": 2, "insertSpaces": True},
    })
    report.check("formatting: lexical-error document yields no edits",
                 response.get("result") == [], response.get("result"))
    with open(os.path.join(evidence, "formatted.cp3"), "wb") as handle:
        handle.write(on_disk)
