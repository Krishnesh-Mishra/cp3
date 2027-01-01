"""Run package graph installation, publication, and restore against cp3c."""

import argparse
import io
import json
import shutil
import subprocess
import sys
import tarfile
import tempfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[3] / "lsp" / "cases"))
from support.client import Session


def check_definition(compiler, consumer):
    lsp = Session(str(compiler), str(consumer))
    try:
        lsp.request("initialize", {"processId": None, "rootUri": consumer.as_uri(), "capabilities": {}})
        lsp.notify("initialized", {})
        installed = consumer / ".cp3/packages/embedded"
        paths = (
            (consumer / "src/index.cp3", installed / "helper/2.0.0/src/index.cp3"),
            (installed / "wrapper/1.0.0/src/index.cp3",
             installed / "wrapper/1.0.0/.cp3/packages/embedded/helper/1.0.0/src/index.cp3"),
        )
        for source, expected in paths:
            content = source.read_text(encoding="utf-8")
            lsp.notify("textDocument/didOpen", {"textDocument": {
                "uri": source.as_uri(), "languageId": "cp3", "version": 1, "text": content,
            }})
            line, column = next((i, row.index("value()")) for i, row in enumerate(content.splitlines())
                                if "value()" in row)
            response = lsp.request("textDocument/definition", {
                "textDocument": {"uri": source.as_uri()}, "position": {"line": line, "character": column},
            })
            locations = response.get("result") or []
            assert any(location["uri"].casefold() == expected.as_uri().casefold() for location in locations), response
    finally:
        lsp.shutdown()


def project(parent, folder, name, version, source, *, package=True, **extra):
    root = parent / folder
    (root / "src").mkdir(parents=True)
    manifest = {"name": name, "version": version, "main": "src/index.cp3", **extra}
    if package:
        manifest["type"] = "package"
    (root / "config").mkdir(parents=True, exist_ok=True)
    if "build" in manifest:
        (root / "config/build.json").write_text(json.dumps(manifest.pop("build")), encoding="utf-8")
    (root / "config/package.json").write_text(json.dumps(manifest), encoding="utf-8")
    (root / "src/index.cp3").write_text(source, encoding="utf-8")
    return root


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--cp3c", type=Path, required=True)
    args = parser.parse_args()
    compiler = args.cp3c.resolve()

    def run(directory, *command, error=None):
        result = subprocess.run([compiler, *command], cwd=directory,
                                text=True, capture_output=True, timeout=90)
        if error is None:
            assert result.returncode == 0, (command, result.stdout, result.stderr)
        else:
            assert result.returncode != 0 and error in result.stderr, (
                command, result.stdout, result.stderr)
        return result.stdout

    scratch = Path.cwd() / "build"
    scratch.mkdir(exist_ok=True)
    with tempfile.TemporaryDirectory(prefix="scope-", dir=scratch) as temp:
        work = Path(temp)
        first = project(work, "first", "helper", "1.0.0",
                        "export function value(): i32 { return 1; }\n")
        second = project(work, "second", "helper", "2.0.0",
                         "export function value(): i32 { return 2; }\n")
        wrapper = project(work, "wrapper", "wrapper", "1.0.0",
                          'import { value } from "helper";\n'
                          'export function wrap(): i32 { return value(); }\n')
        consumer = project(work, "consumer", "consumer", "1.0.0",
                           'import console from "std/console";\n'
                           'import { wrap } from "wrapper";\n'
                           'import { value } from "helper";\n'
                           'console.log(wrap() + value());\n', package=False)
        # With a long project path, an aborted transaction must still remove
        # its staged inputs, including files beyond the Windows MAX_PATH limit.
        deep = project(work, "rollback-" + "x" * max(1, 189 - len(str(work))),
                       "rollback", "1.0.0", "let x = 1;\n", package=False)
        run(deep, "install", str(first))
        missing = deep / ".cp3/packages/embedded/helper/1.0.0"
        missing.rename(missing.with_name("unavailable"))
        original = (deep / "config/lock.json").read_bytes()
        run(deep, "install", str(second), "--name", "second-helper",
            error="missing committed embedded snapshot")
        assert (deep / "config/lock.json").read_bytes() == original
        assert not any(path.is_dir() for path in (deep / ".cp3/tmp").iterdir())
        run(wrapper, "install", str(first), "--version", "^1.0.0")
        run(wrapper, "build")
        artifact = wrapper / ".cp3/out/wrapper.cp3pak"
        with tarfile.open(artifact) as archive:
            names = archive.getnames()
            assert names[0] == "cp3pak.json" and "package.json" not in names
            assert ".cp3/packages/embedded/helper/1.0.0/cp3pak.json" in names
        linked = project(work, "linked", "linked", "1.0.0",
                         'import console from "std/console";\n'
                         'import { wrap } from "wrapper";\nconsole.log(wrap());\n', package=False)
        run(linked, "link", str(artifact))
        assert run(linked, "run").strip() == "1"
        for folder in ("build", "cache"):
            outputs = linked / ".cp3" / folder
            assert (outputs / "_packages/link/wrapper").is_dir()
            assert not list(outputs.rglob(".cp3")), outputs
        run(linked, "link", str(artifact))
        run(linked, "unlink", "wrapper")
        run(consumer, "install", str(artifact))
        consumer_lock = consumer / "config/lock.json"
        before_second = json.loads(consumer_lock.read_text())
        run(consumer, "install", str(second))
        after_second = json.loads(consumer_lock.read_text())
        for field in ("requirements", "dependencies"):
            assert after_second["root"][field]["wrapper"] == before_second["root"][field]["wrapper"]
        for key, node in before_second["packages"].items():
            assert after_second["packages"][key] == node, key
        run(consumer, "check")
        assert run(consumer, "run").strip() == "3"
        for folder, extension in (("build", "cpp"), ("cache", "o")):
            outputs = consumer / ".cp3" / folder
            assert not list(outputs.rglob(".cp3")), outputs
            for module in ("_packages/embedded/helper/2.0.0/src/index",
                           "_packages/embedded/wrapper/1.0.0/src/index",
                           "_packages/embedded/wrapper/1.0.0/_packages/embedded/helper/1.0.0/src/index"):
                path = outputs / f"{module}.{extension}"
                assert path.is_file(), path
        check_definition(compiler, consumer)
        graph = json.loads(run(consumer, "tree", "--json"))
        assert graph["root"]["dependencies"] == {
            "helper": "embedded/helper/2.0.0", "wrapper": "embedded/wrapper/1.0.0"}
        assert graph["packages"]["embedded/wrapper/1.0.0"]["dependencies"]["helper"].endswith(
            "/embedded/helper/1.0.0")
        lock_path = consumer / "config/lock.json"
        original_lock = lock_path.read_bytes()
        # Recover a lock replacement interrupted before transaction completion.
        stage = consumer / ".cp3/tmp/p12345"
        (stage / "previous").mkdir(parents=True)
        manifest_path = lock_path
        manifest_path.rename(stage / "previous/0")
        manifest_path.write_text('{"name":"interrupted"}', encoding="utf-8")
        journal = stage.parent / "package-transaction.json"
        journal.write_text(json.dumps({"stage": ".cp3/tmp/p12345", "operations": [
            {"from": "lock.json", "to": "config/lock.json", "hadPrevious": True},
        ]}), encoding="utf-8")
        run(consumer, "install")
        assert lock_path.read_bytes() == original_lock
        run(consumer, "install", "--frozen")
        assert lock_path.read_bytes() == original_lock
        assert not journal.exists() and not stage.exists()

        # A graph can contain a real cycle even before its source is loaded.
        # Use referenced keys to exercise the active-path cycle detector.
        cycle = {
            "lockfileVersion": 2,
            "root": {"requirements": {"a": "1.0.0"}, "devDependencies": {}, "dependencies": {"a": "reference/G-123/a/1.0.0"}, "native": {}},
            "packages": {},
        }
        for name, repo, other, other_repo in (("a", "123", "b", "456"), ("b", "456", "a", "123")):
            cycle["packages"][f"reference/G-{repo}/{name}/1.0.0"] = {
                "name": name, "version": "1.0.0", "mode": "reference",
                "origin": {"kind": "github-release", "repositoryId": repo},
                "integrity": "sha256:" + "a" * 64,
                "dependencies": {other: f"reference/G-{other_repo}/{other}/1.0.0"},
            }
        lock_path.write_text(json.dumps(cycle), encoding="utf-8")
        run(consumer, "tree", error="circular package dependency")
        lock_path.write_bytes(original_lock)
        original_manifest = manifest_path.read_text(encoding="utf-8")
        modified_manifest = json.loads(original_manifest)
        modified_manifest["root"]["requirements"]["helper"] = "3.0.0"
        manifest_path.write_text(json.dumps(modified_manifest), encoding="utf-8")
        run(consumer, "check", error="no compatible locked resolution")
        manifest_path.write_text(original_manifest, encoding="utf-8")
        for invalid_version in ("1.0.0+", "1.0.0-01", "99999999999.0.0"):
            run(consumer, "install", str(first), "--version", invalid_version,
                error="invalid version requirement")
        before = (consumer / "config/lock.json").read_bytes()
        run(consumer, "install", str(first), error="another source")
        assert (consumer / "config/lock.json").read_bytes() == before
        run(consumer, "install", str(first), "--name", "helper-old")
        run(consumer, "remove", "helper-old")
        assert not (consumer / ".cp3/packages/embedded/helper-old/1.0.0").exists()
        clone = work / "clone"
        shutil.copytree(consumer, clone)
        artifact.unlink()
        run(clone, "install")
        run(clone, "check")
        (clone / ".cp3/packages/embedded/helper/2.0.0/src/index.cp3").write_text(
            "export function value(): i32 { return 99; }\n", encoding="utf-8")
        run(clone, "install", error="integrity mismatch")

        left = project(work, "class-left", "class-kit", "1.0.0",
                       "export class Box {\n"
                       "  value: i32; constructor() { this.value = 1; }\n"
                       '  async reply(): Promise<string> { return "ok"; }\n'
                       "}\n"
                       "export function make(): Box { return new Box(); }")
        right = project(work, "class-right", "class-kit", "2.0.0",
                        "export class Box { value: i32; constructor() { this.value = 2; } }\n"
                        "export function make(): Box { return new Box(); }")
        classes = project(work, "classes", "class-consumer", "1.0.0",
                          'import console from "std/console";\n'
                          'import { Box, Box as SameBox, make } from "left";\n'
                          'import { Box as OtherBox, make as makeOther } from "right";\n'
                          'const same: Box = new SameBox();\n'
                          'const original: Box = make();\nconst different: OtherBox = makeOther();\n'
                          'console.log(same.value);\nconsole.log(original.value);\n'
                          'console.log(new OtherBox().value);\nconsole.log(different.value);\n', package=False)
        run(classes, "install", str(left), "--name", "left")
        run(classes, "install", str(right), "--name", "right")
        (classes / "src/factory.cp3").write_text(
            'import console from "std/console";\n'
            'import { make } from "left";\n'
            'const box = make();\n'
            'const reply = await box.reply();\n'
            'console.log(reply === "ok", reply !== "other");\n', encoding="utf-8")
        assert run(classes, "run", "src/factory.cp3").strip() == "true true"
        assert run(classes, "run").splitlines() == ["1", "1", "2", "2"]
        class_entry = classes / "src/index.cp3"
        class_entry.write_text(class_entry.read_text(encoding="utf-8") +
                               "const invalid: Box = new OtherBox();\n", encoding="utf-8")
        run(classes, "check", error="type mismatch")

        long_path = "/".join(["asset-" + "a" * 85, "asset-" + "b" * 85, "asset-" + "c" * 85, "data.txt"])
        assets = project(work, "assets", "assets", "1.0.0", "export default 1;\n",
                         build={"files": [long_path]})
        asset = assets / long_path
        asset.parent.mkdir(parents=True)
        asset.write_text("long path payload\n", encoding="utf-8")
        run(assets, "build")
        packed_assets = assets / ".cp3/out/assets.cp3pak"
        with tarfile.open(packed_assets) as archive:
            assert archive.extractfile(long_path).read() == asset.read_bytes()
        run(consumer, "install", str(packed_assets))
        assert (consumer / ".cp3/packages/embedded/assets/1.0.0" / long_path).is_file()

        bad_archive = work / "bad.cp3pak"
        metadata = json.dumps({"formatVersion": 4, "name": "bad", "version": "1.0.0",
                               "type": "package", "main": "src/index.cp3", "native": [], "dependencies": {}})
        for member, error in (("lock.json", "nonportable package member"), ("shim", "unsupported archive member type")):
            with tarfile.open(bad_archive, "w:gz") as archive:
                for name, data in (("cp3pak.json", metadata), ("src/index.cp3", "export default 1;")):
                    encoded = data.encode()
                    info = tarfile.TarInfo(name)
                    info.size = len(encoded)
                    archive.addfile(info, io.BytesIO(encoded))
                info = tarfile.TarInfo(member)
                if member == "shim":
                    info.type = tarfile.SYMTYPE
                    info.linkname = "../outside"
                archive.addfile(info, io.BytesIO(b""))
            run(consumer, "install", str(bad_archive), error=error)
            assert not (consumer / ".cp3/packages/embedded/bad").exists()
    print("PASS scoped package install, pack, check, restore, collision, removal, and integrity")


if __name__ == "__main__":
    main()
