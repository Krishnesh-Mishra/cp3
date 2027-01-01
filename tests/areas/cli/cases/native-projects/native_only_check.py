"""End-to-end checks for native-only projects, packages, and LSP."""

import argparse
import io
import json
from pathlib import Path
import subprocess
import sys
import tarfile
import tempfile

sys.path.insert(0, str(Path(__file__).resolve().parents[3] / "lsp" / "cases"))
from support.client import Session, hover_value


def write_json(path, value):
    path.write_text(json.dumps(value), encoding="utf-8")


def check_lsp(compiler, root, source):
    text = (
        "const n = 1;\n"
        "const x = 1.0;\n"
        "const size = [n].length;\n"
        "const legacy: number = 1;\n"
    )
    uri = source.as_uri()
    session = Session(str(compiler), root)
    try:
        session.request("initialize", {"rootUri": root.as_uri(), "capabilities": {}})
        session.notify("initialized", {})
        document = {"uri": uri}
        session.notify(
            "textDocument/didOpen",
            {"textDocument": {**document, "languageId": "cp3", "version": 1, "text": text}},
        )
        for line, expected in enumerate(("i32", "f64", "usize")):
            response = session.request("textDocument/hover", {
                "textDocument": document,
                "position": {"line": line, "character": 6},
            })
            contents = hover_value(response)
            assert expected in contents, (expected, contents)
        diagnostics = [
            entry
            for event in session.notifications
            if event.get("method") == "textDocument/publishDiagnostics"
            for entry in event["params"]["diagnostics"]
        ]
        assert any(entry["code"] == "CP3414" and "Use 'f64'" in entry["message"] for entry in diagnostics), diagnostics
    finally:
        session.shutdown()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--cp3c", type=Path, required=True)
    compiler = parser.parse_args().cp3c.resolve()

    def run(root, *args, error=None):
        proc = subprocess.run(
            [str(compiler), *map(str, args)], cwd=root,
            check=False, capture_output=True, text=True, timeout=180,
        )
        if error is None:
            assert proc.returncode == 0, proc.stderr + proc.stdout
        else:
            assert proc.returncode != 0 and error in proc.stderr + proc.stdout, proc
        return proc.stdout

    with tempfile.TemporaryDirectory(prefix="cp3-native-only-") as directory:
        root = Path(directory).resolve()
        app = root / "native-app"
        run(root, "init", app, "--yes", "--type-system", "native",
            error="unknown option '--type-system'")
        assert not app.exists()
        run(root, "init", app, "--yes")
        manifest_path = app / "config/package.json"
        manifest = json.loads(manifest_path.read_text(encoding="utf-8"))
        assert "typeSystem" not in manifest
        main_file = app / manifest["main"]
        assert "Hello from native-app!" in run(app, "run", main_file)
        check_lsp(compiler, app, main_file)

        write_json(manifest_path, {**manifest, "typeSystem": "native"})
        run(app, "check", main_file, error='unsupported field "typeSystem"')
        write_json(manifest_path, manifest)

        package = root / "native-roundtrip"
        run(root, "init", package, "--yes", "--type", "package")
        package_main = package / "src" / "index.cp3"
        package_main.write_text(
            "function roundtrip(value: u64): u64 { return value; }\n"
            "export { roundtrip };\n",
            encoding="utf-8",
        )
        run(package, "build", package_main)
        archive, = package.rglob("*.cp3pak")
        with tarfile.open(archive) as packed:
            metadata = json.load(packed.extractfile("cp3pak.json"))
        assert metadata["formatVersion"] == 4, metadata
        run(app, "install", archive)
        main_file.write_text(
            'import { roundtrip } from "native-roundtrip";\n'
            'import console from "std/console";\n'
            'console.log(roundtrip(9007199254740993).toString());\n',
            encoding="utf-8",
        )
        assert run(app, "run", main_file).strip() == "9007199254740993"

        old_metadata = {**metadata, "formatVersion": 2}
        installed = app / ".cp3" / "packages" / "embedded" / "native-roundtrip" / "1.0.0" / "cp3pak.json"
        assert installed.is_file(), installed
        write_json(installed, old_metadata)
        run(app, "check", main_file, error="unsupported .cp3pak formatVersion 2")

        old_archive = root / "legacy.cp3pak"
        with tarfile.open(archive) as packed, tarfile.open(
            old_archive, "w:gz", format=tarfile.USTAR_FORMAT
        ) as old:
            for member in packed:
                if member.name == "cp3pak.json":
                    contents = json.dumps(old_metadata).encode()
                    member.size = len(contents)
                    old.addfile(member, io.BytesIO(contents))
                else:
                    old.addfile(member, packed.extractfile(member))
        run(app, "install", old_archive, error="unsupported .cp3pak formatVersion 2")
    print("Native-only project, LSP, and package checks passed.")


if __name__ == "__main__":
    main()
