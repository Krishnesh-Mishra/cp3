"""Run package graph installation, publication, and restore against cp3c."""

import argparse
import json
import shutil
import subprocess
import tarfile
import tempfile
from pathlib import Path


def project(parent, folder, name, version, source, *, package=True, **extra):
    root = parent / folder
    (root / "src").mkdir(parents=True)
    manifest = {"name": name, "version": version, "main": "src/index.cp3", **extra}
    if package:
        manifest["type"] = "package"
    (root / "package.json").write_text(json.dumps(manifest), encoding="utf-8")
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
                        "export function oldHelper(): i32 { return 1; }\n")
        second = project(work, "second", "helper", "2.0.0",
                         "export function newHelper(): i32 { return 2; }\n")
        wrapper = project(work, "wrapper", "wrapper", "1.0.0",
                          'import { oldHelper } from "helper";\n'
                          'export function wrap(): i32 { return oldHelper(); }\n')
        consumer = project(work, "consumer", "consumer", "1.0.0",
                           'import console from "std/console";\n'
                           'import { wrap } from "wrapper";\n'
                           'import { newHelper } from "helper";\n'
                           'console.log(wrap() + newHelper());\n', package=False)
        run(wrapper, "install", str(first), "--version", "^1.0.0")
        run(wrapper, "build")
        artifact = wrapper / ".cp3/out/wrapper.cp3pak"
        with tarfile.open(artifact) as archive:
            names = archive.getnames()
            assert names[0] == "cp3pak.json" and "package.json" not in names
            assert ".cp3/packages/embedded/helper/1.0.0/cp3pak.json" in names
        run(consumer, "install", str(artifact))
        run(consumer, "install", str(second))
        run(consumer, "check")
        graph = json.loads(run(consumer, "tree", "--json"))
        assert graph["root"]["dependencies"] == {
            "helper": "embedded/helper/2.0.0", "wrapper": "embedded/wrapper/1.0.0"}
        assert graph["packages"]["embedded/wrapper/1.0.0"]["dependencies"]["helper"].endswith(
            "/embedded/helper/1.0.0")
        before = (consumer / "lock.json").read_bytes()
        run(consumer, "install", str(first), error="another source")
        assert (consumer / "lock.json").read_bytes() == before
        run(consumer, "install", str(first), "--name", "helper-old")
        run(consumer, "remove", "helper-old")
        assert not (consumer / ".cp3/packages/embedded/helper-old/1.0.0").exists()
        clone = work / "clone"
        shutil.copytree(consumer, clone)
        artifact.unlink()
        run(clone, "install")
        run(clone, "check")
        (clone / ".cp3/packages/embedded/helper/2.0.0/src/index.cp3").write_text(
            "export function newHelper(): i32 { return 99; }\n", encoding="utf-8")
        run(clone, "install", error="integrity mismatch")
    print("PASS scoped package install, pack, check, restore, collision, removal, and integrity")


if __name__ == "__main__":
    main()
