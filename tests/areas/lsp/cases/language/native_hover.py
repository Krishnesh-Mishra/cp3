#!/usr/bin/env python3
"""Check CP3 types and original declarations in native hover responses."""

import argparse
import shutil
from pathlib import Path
import subprocess
import tempfile

import sys
sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from support.client import REPO, Session, completion_items, hover_value, position


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--cp3c", required=True, type=Path)
    args = parser.parse_args()
    compiler = args.cp3c.resolve()
    fixtures = Path(REPO) / "tests" / "areas" / "native-install" / "sdk" / "include" / "native_cases"
    scratch = Path(REPO) / "build" / "scratch"
    scratch.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(prefix="native-hover-", dir=scratch) as directory:
        work = Path(directory)
        (work / "config").mkdir(parents=True, exist_ok=True)
        (work / "config/package.json").write_text('{"name":"native-hover","main":"main.cp3"}', encoding="utf-8")
        (work / "guarded.h").write_bytes((fixtures / "guarded.h").read_bytes())
        (work / "layout.h").write_bytes((fixtures / "layout.h").read_bytes())
        (work / "registrations.h").write_bytes((fixtures / "registrations.h").read_bytes())
        for header in ("header_tree.h", "network.h", "tcp.h", "forward.h", "forward_api.h"):
            shutil.copyfile(fixtures / header, work / header)
        shutil.copytree(fixtures / "extra", work / "extra")
        for name in ("guarded", "layout", "registrations", "header_tree", "forward"):
            subprocess.run([str(compiler), "native-install", str(work / f"{name}.h"), "--name", name],
                           cwd=work, check=True, timeout=60, capture_output=True)
        source = ('import native "guarded" as sdk;\n'
                  'import native "layout" as layout;\n'
                  'import native "registrations" as events;\n'
                  'import native "header_tree" as tree;\n'
                  'import native "forward" as provider;\n'
                  'const size = provider.lookup_size(provider.get_lookup(), 1);\n'
                  'const sent = tree.header.network.header.tcp.fixture_tree_send(1);\n'
                  'const listener = events.register_transform((n: i32): i32 => n);\n'
                  'events.unregister_transform();\n'
                  'listener.release();\n'
                  'const total = sdk.sum(1, 2);\n'
                  'const point = sdk.FixturePoint({x: 1.0, y: 2.0});\n'
                  'const x = point.x;\n'
                  'const value = layout.fixture_layout_value(1);\n'
                  'const window = layout.fixture_layout_window();\n'
                  'const samples = window.samples;\n'
                  'const measured = layout.fixture_layout_measure(3);\n')
        path = work / "main.cp3"
        path.write_text(source, encoding="utf-8")
        uri = path.as_uri()
        session = Session(str(compiler), work)
        try:
            session.request("initialize", {"rootUri": work.as_uri(), "capabilities": {}})
            session.notify("initialized", {})
            session.notify("textDocument/didOpen", {"textDocument": {
                "uri": uri, "languageId": "cp3", "version": 1, "text": source,
            }})
            for token, offset, expected in (
                ("tcp.fixture_tree_send", 4, ("fixture_tree_send(", "int fixture_tree_send(int value)")),
                ("provider.lookup_size", 9, ("native function pointer or null", "int lookup_size(Lookup")),
                ("events.register_transform", 7, ("NativeCallbackRegistration<i32>", "int register_transform")),
                ("const listener", 6, ("NativeCallbackRegistration<i32>",)),
                ("sdk.sum", 4, ("sum(", "int fixture_sum(int left, int right)")),
                ("const total", 6, ("total: i32", "int fixture_sum")),
                ("const point", 6, ("FixturePoint", "struct FixturePoint")),
                ("point.x", 6, ("x: f64", "double x")),
                ("const value", 6, ("FixtureRawValue", "union FixtureRawValue")),
                ("window.samples", 7, ("NativeArray<i32>", "int samples[3]")),
                ("layout.fixture_layout_measure", 7, ("low: i32", "high: f64", "double *out_high")),
            ):
                result = session.request("textDocument/hover", {
                    "textDocument": {"uri": uri}, "position": position(source, token, offset),
                })
                value = hover_value(result)
                if any(text not in value for text in expected):
                    raise AssertionError(f"Hover for {token!r} should include {expected!r}, got {value!r}")
            items = session.request("textDocument/completion", {
                "textDocument": {"uri": uri}, "position": position(source, "listener.release", 9),
            })
            labels = {item["label"] for item in completion_items(items)}
            if not {"result", "release"}.issubset(labels):
                raise AssertionError(f"Missing callback registration members: {labels}")
            response = session.request("textDocument/completion", {
                "textDocument": {"uri": uri}, "position": position(source, "tcp.fixture_tree_send", 4),
            })
            labels = {item["label"] for item in completion_items(response)}
            if not {"fixture_tree_send", "TcpStatus", "TCP_OFFSET"}.issubset(labels):
                raise AssertionError(f"Missing nested header declarations: {labels}")
        finally:
            session.shutdown()
    print("PASS native declaration hover")


if __name__ == "__main__":
    main()
