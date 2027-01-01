#!/usr/bin/env python3
"""Run the integrated LSP provider checks over a single real session.

The checks write PASS/FAIL lines and save the complete JSON-RPC transcript
to the evidence directory.
"""

import argparse
import os
import shutil
import sys

from completion.context import check_context_completion
from completion.member_access import check_completion
from completion.semantic import check_semantic_completion
from documentation.checks import check_documentation
from documentation.rich import check_rich_documentation
from documentation.runtime_output import check_doc_comment_output
from formatting.checks import check_formatting
from language.checks import check_capabilities, check_hover, check_language_diagnostics
from language.liveness import check_sweep
from navigation.checks import check_definition, check_signature, check_symbols
from support.client import (
    REPO, Report, Session, diagnostics_for, file_uri, hover_value, position,
    write_fixture,
)
from support.fixtures import (
    ASSIGNMENT_DIAGNOSTICS, BROKEN_DOT, BROKEN_STRING, CALLBACK_DIAGNOSTICS,
    CLASS_BODY, CONSOLE_EVENT_STRING, DOCUMENTED, DOC_STD, EMITTER_MEMBER,
    EMITTER_STRING_ARGUMENT, IMPORT_MAIN, IMPORT_SPEC, LOCAL_SPEC, MAIN,
    CONCURRENCY_MEMBER, MEMBER, NESTED, NETWORK_REQUEST_MEMBER, NETWORK_RESPONSE_MEMBER,
    NETWORK_SERVER_MEMBER, NO_TRY, OBJECT_MEMBER, OBJECT_PARTIAL_MEMBER,
    OBJECT_SHADOW, PARAM_LIST, PARTIAL_STATEMENT, RESERVED_IDENTIFIER,
    SCOPE, STDLIB_PARTIAL, STDLIB_TYPE_PARTIAL, TRY_BLOCK, TYPE_POS, UTIL,
)

def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--cp3c", required=True, help="path to cp3c.exe")
    parser.add_argument("--evidence", default=None,
                        help="evidence directory (default: build/scratch/"
                             "rounds/evidence/lsp-intel)")
    args = parser.parse_args()

    cp3c = os.path.abspath(args.cp3c)
    evidence = os.path.abspath(
        args.evidence
        or os.path.join(REPO, "build", "scratch", "rounds", "evidence",
                        "lsp-intel"))
    work = os.path.join(evidence, "work")
    os.makedirs(evidence, exist_ok=True)
    shutil.rmtree(work, ignore_errors=True)
    os.makedirs(work)

    report = Report(os.path.join(evidence, "intel-output.txt"))

    paths = {
        "main": write_fixture(work, "intel_main.cp3", MAIN),
        "member": write_fixture(work, "intel_member.cp3", MEMBER),
        "concurrency": write_fixture(work, "intel_concurrency.cp3", CONCURRENCY_MEMBER),
        "object_member": write_fixture(work, "intel_object_member.cp3", OBJECT_MEMBER),
        "object_partial": write_fixture(work, "intel_object_partial.cp3",
                                         OBJECT_PARTIAL_MEMBER),
        "object_shadow": write_fixture(work, "intel_object_shadow.cp3",
                                        OBJECT_SHADOW),
        "reserved_identifier": write_fixture(work, "intel_reserved_identifier.cp3",
                                              RESERVED_IDENTIFIER),
        "assignment_diagnostics": write_fixture(
            work, "intel_assignment_diagnostics.cp3", ASSIGNMENT_DIAGNOSTICS),
        "callback_diagnostics": write_fixture(
            work, "intel_callback_diagnostics.cp3", CALLBACK_DIAGNOSTICS),
        "network_server": write_fixture(work, "intel_network_server.cp3",
                                         NETWORK_SERVER_MEMBER),
        "network_request": write_fixture(work, "intel_network_request.cp3",
                                          NETWORK_REQUEST_MEMBER),
        "network_response": write_fixture(work, "intel_network_response.cp3",
                                           NETWORK_RESPONSE_MEMBER),
        "util": write_fixture(work, "intel_util.cp3", UTIL),
        "import": write_fixture(work, "intel_import.cp3", IMPORT_MAIN),
        "broken_dot": write_fixture(work, "intel_broken_dot.cp3", BROKEN_DOT),
        "broken_string": write_fixture(work, "intel_broken_string.cp3",
                                       BROKEN_STRING),
        "stdlib_partial": write_fixture(work, "intel_stdlib_partial.cp3",
                                        STDLIB_PARTIAL),
        "stdlib_type_partial": write_fixture(work,
                                             "intel_stdlib_type_partial.cp3",
                                             STDLIB_TYPE_PARTIAL),
        "console_event_string": write_fixture(
            work, "intel_console_event_string.cp3", CONSOLE_EVENT_STRING),
        "emitter_string_argument": write_fixture(
            work, "intel_emitter_string_argument.cp3", EMITTER_STRING_ARGUMENT),
        "emitter_member": write_fixture(
            work, "intel_emitter_member.cp3", EMITTER_MEMBER),
        "spec": write_fixture(work, "intel_import_spec.cp3", IMPORT_SPEC),
        "local": write_fixture(work, "intel_local_spec.cp3", LOCAL_SPEC),
        "scope": write_fixture(work, "intel_scope.cp3", SCOPE),
        "try": write_fixture(work, "intel_try.cp3", TRY_BLOCK),
        "notry": write_fixture(work, "intel_notry.cp3", NO_TRY),
        "partial": write_fixture(work, "intel_partial.cp3", PARTIAL_STATEMENT),
        "class": write_fixture(work, "intel_class.cp3", CLASS_BODY),
        "param": write_fixture(work, "intel_param.cp3", PARAM_LIST),
        "type": write_fixture(work, "intel_type.cp3", TYPE_POS),
        "nested": write_fixture(work, "intel_nested.cp3", NESTED),
        "documented": write_fixture(work, "intel_documented.cp3", DOCUMENTED),
        "std": write_fixture(work, "intel_std_docs.cp3", DOC_STD),
    }
    uris = {key: file_uri(path) for key, path in paths.items()}

    print("cp3c: %s" % cp3c)
    print("evidence: %s" % evidence)
    session = Session(cp3c, work)
    try:
        init = session.request("initialize", {
            "processId": None,
            "rootUri": file_uri(work),
            "capabilities": {},
        })
        check_capabilities(report, init)

        for key, text in (("main", MAIN), ("member", MEMBER),
                          ("concurrency", CONCURRENCY_MEMBER),
                          ("object_member", OBJECT_MEMBER),
                          ("object_partial", OBJECT_PARTIAL_MEMBER),
                          ("object_shadow", OBJECT_SHADOW),
                          ("reserved_identifier", RESERVED_IDENTIFIER),
                          ("assignment_diagnostics", ASSIGNMENT_DIAGNOSTICS),
                          ("callback_diagnostics", CALLBACK_DIAGNOSTICS),
                          ("network_server", NETWORK_SERVER_MEMBER),
                          ("network_request", NETWORK_REQUEST_MEMBER),
                          ("network_response", NETWORK_RESPONSE_MEMBER),
                          ("import", IMPORT_MAIN), ("broken_dot", BROKEN_DOT),
                          ("broken_string", BROKEN_STRING), ("spec", IMPORT_SPEC),
        ("stdlib_partial", STDLIB_PARTIAL),
        ("stdlib_type_partial", STDLIB_TYPE_PARTIAL),
                          ("console_event_string", CONSOLE_EVENT_STRING),
                          ("emitter_string_argument", EMITTER_STRING_ARGUMENT),
                          ("emitter_member", EMITTER_MEMBER),
                          ("local", LOCAL_SPEC), ("scope", SCOPE),
                          ("try", TRY_BLOCK), ("notry", NO_TRY),
                          ("partial", PARTIAL_STATEMENT),
                          ("class", CLASS_BODY), ("param", PARAM_LIST),
                          ("type", TYPE_POS), ("nested", NESTED),
                          ("documented", DOCUMENTED), ("std", DOC_STD)):
            session.notify("textDocument/didOpen", {
                "textDocument": {
                    "uri": uris[key],
                    "languageId": "cp3",
                    "version": 1,
                    "text": text,
                },
            })
        # Barrier: lets the coalesced diagnostics drain before the checks.
        session.request("textDocument/hover", {
            "textDocument": {"uri": uris["main"]},
            "position": {"line": 0, "character": 0},
        })

        source = ("const xs: i32[] = [1];\nconst count = xs.length;\n"
                  "const n = 1;\nconst x = 1.0;\nconst outside = 3;\n")
        hinted = file_uri(write_fixture(work, "hints.cp3", source))
        session.notify("textDocument/didOpen", {"textDocument": {
            "uri": hinted, "version": 1, "languageId": "cp3", "text": source,
        }})
        hints = session.request("textDocument/inlayHint", {
            "textDocument": {"uri": hinted},
            "range": {"start": {"line": 0, "character": 0},
                      "end": {"line": 4, "character": 0}},
        }).get("result") or []
        report.check("inlayHint: unannotated bindings inside the requested range",
                     [(h["position"]["line"], h["position"]["character"], h["label"])
                      for h in hints] == [(1, 11, ": usize"), (2, 7, ": i32"), (3, 7, ": f64")], hints)
        session.notify("textDocument/didClose", {"textDocument": {"uri": hinted}})

        # Keep the squiggle on the spelling the quick fix will replace.
        marker = file_uri(write_fixture(work, "precise_span.cp3", "const n: number = 1.0;\n"))
        session.notify("textDocument/didOpen", {"textDocument": {
            "uri": marker, "version": 9, "languageId": "cp3", "text": "const n: number = 1.0;\n",
        }})
        session.request("textDocument/hover", {
            "textDocument": {"uri": marker}, "position": {"line": 0, "character": 6},
        })
        check_hover(report, session, uris["main"])
        precise = diagnostics_for(session, marker) or []
        report.check("diagnostics: retired type highlights only the annotation",
                     any(d.get("code") == "CP3414" and d["range"] == {
                         "start": {"line": 0, "character": 9},
                         "end": {"line": 0, "character": 15},
                     } for d in precise), precise)
        check_language_diagnostics(report, session, uris["object_shadow"],
                                   uris["reserved_identifier"],
                                   uris["assignment_diagnostics"],
                                   uris["callback_diagnostics"])
        check_completion(report, session, uris["member"], uris["concurrency"],
                         uris["object_member"], uris["object_partial"],
                         uris["network_server"], uris["network_request"],
                         uris["network_response"], uris["broken_dot"],
                         uris["broken_string"], uris["spec"], uris["local"],
                         uris["main"], uris["stdlib_partial"],
                         uris["stdlib_type_partial"])
        check_semantic_completion(report, session,
                                  uris["console_event_string"],
                                  uris["emitter_string_argument"],
                                  uris["emitter_member"])
        check_context_completion(report, session, uris["scope"], uris["try"],
                                 uris["notry"], uris["class"], uris["param"],
                                 uris["type"], uris["nested"], uris["partial"])
        check_definition(report, session, uris["main"], uris["import"],
                         paths["util"])
        check_symbols(report, session, uris["main"], uris["util"],
                      paths["util"])
        check_signature(report, session, uris["main"])
        check_documentation(report, session, uris["documented"], uris["std"])
        check_rich_documentation(report, session, work)
        check_formatting(report, session, cp3c, work, evidence)
        check_sweep(report, session, uris["main"], MAIN)
        check_doc_comment_output(report, cp3c, work)

        # Liveness after the broken documents and the sweep.
        response = session.request("textDocument/hover", {
            "textDocument": {"uri": uris["main"]},
            "position": position(MAIN, "const s", 6),
        })
        report.check("server: still answers after broken files and sweep",
                     "s: string" in hover_value(response), response.get("result"))

        shutdown, exit_code = session.shutdown()
        report.check("shutdown: null result", shutdown.get("result") is None,
                     shutdown.get("result"))
        report.check("exit: clean process exit", exit_code == 0, exit_code)
    except Exception as exc:
        report.check("driver: no exception", False, repr(exc))
        try:
            session.proc.kill()
        except Exception:
            pass
    finally:
        transcript_path = os.path.join(evidence, "intel-transcript.txt")
        with open(transcript_path, "wb") as handle:
            for direction, payload in list(session.transcript):
                marker = b">>> SENT " if direction == "sent" else b"<<< RECV "
                handle.write(marker + str(len(payload)).encode("ascii")
                             + b" bytes\n")
                handle.write(payload)
                handle.write(b"\n---\n")
        with open(os.path.join(evidence, "intel-stderr.txt"), "w",
                  encoding="utf-8", newline="\n") as handle:
            handle.write("".join(session.stderr_lines))
        ok = report.finish()
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())
