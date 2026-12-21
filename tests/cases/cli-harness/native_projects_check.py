"""Verify author-managed native source builds and packaged SDK ownership."""

import argparse
import json
import shutil
import subprocess
import tarfile
import tempfile
from pathlib import Path


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--cp3c", type=Path, required=True)
    args = parser.parse_args()
    compiler = args.cp3c.resolve()

    def run(root, *command, error=None):
        result = subprocess.run([compiler, *command], cwd=root, text=True,
                                capture_output=True, timeout=180)
        if error is None:
            assert result.returncode == 0, (command, result.stdout, result.stderr)
        else:
            assert result.returncode != 0 and error in result.stderr, (command, result.stdout, result.stderr)
        return result.stdout.strip()

    scratch = Path.cwd() / "build"
    scratch.mkdir(exist_ok=True)
    with tempfile.TemporaryDirectory(prefix="ns-", dir=scratch) as temp:
        work = Path(temp)
        author = work / "author"
        consumer = work / "consumer"
        for root, name, kind in ((author, "wrapper", "package"),
                                 (consumer, "app", "application")):
            (root / "src").mkdir(parents=True)
            manifest = {"name": name, "version": "1.0.0", "main": "src/index.cp3", "type": kind}
            (root / "package.json").write_text(json.dumps(manifest), encoding="utf-8")

        run(author, "init-native", "--name", "sdk", "--language", "c", "--bundle-source", "--yes")
        (author / "src/index.cp3").write_text(
            'import native "sdk" as sdk;\n'
            'export function sum(): i32 { return sdk.cp3_sdk_add(2, 3); }\n', encoding="utf-8")
        run(author, "build")
        native_metadata = author / ".cp3/native/sdk/native.json"
        initial = native_metadata.stat().st_mtime_ns
        run(author, "build")
        assert native_metadata.stat().st_mtime_ns == initial, "unchanged native source was rebuilt"

        artifact = author / ".cp3/out/wrapper.cp3pak"
        with tarfile.open(artifact) as archive:
            names = archive.getnames()
            assert "native/sdk/native-project.json" in names
            assert "native/sdk/src/sdk.c" in names
            assert not any(name.startswith(".cp3/native/sdk/targets/") for name in names)

        (consumer / "src/index.cp3").write_text(
            'import console from "std/console";\n'
            'import { sum } from "wrapper";\n'
            'console.log(sum());\n', encoding="utf-8")
        run(consumer, "install", str(artifact))
        assert run(consumer, "run") == "5"
        installed = consumer / ".cp3/packages/embedded/wrapper/1.0.0"
        assert not (installed / ".cp3/native/sdk/targets").exists()
        run(consumer, "install")  # Derived artifacts must preserve the installed snapshot's hash.

        other = work / "other"
        (other / "src").mkdir(parents=True)
        (other / "package.json").write_text(json.dumps({
            "name": "other", "version": "1.0.0", "main": "src/index.cp3", "type": "package",
        }), encoding="utf-8")
        run(other, "init-native", "--name", "sdk", "--language", "c", "--bundle-source", "--yes")
        header = other / "native/sdk/include/sdk.h"
        header.write_text(header.read_text(encoding="utf-8").replace("int", "double"), encoding="utf-8")
        implementation = other / "native/sdk/src/sdk.c"
        implementation.write_text(implementation.read_text(encoding="utf-8")
                                  .replace("int", "double").replace("left + right", "left * right"), encoding="utf-8")
        (other / "src/index.cp3").write_text(
            'import native "sdk" as sdk;\n'
            'export function product(): f64 { return sdk.cp3_sdk_add(2.5, 3.0); }\n', encoding="utf-8")
        run(other, "build")
        run(consumer, "install", str(other / ".cp3/out/other.cp3pak"))
        entry = consumer / "src/index.cp3"
        entry.write_text(entry.read_text(encoding="utf-8") +
                         'import { product } from "other";\nconsole.log(product());\n', encoding="utf-8")
        assert run(consumer, "run").splitlines() == ["5", "7.5"]

        source = author / "native/sdk/src/sdk.c"
        code = source.read_text(encoding="utf-8")
        assert "left + right" in code
        source.write_text(code.replace("left + right", "left + right + 1"), encoding="utf-8")
        run(author, "build")
        assert native_metadata.stat().st_mtime_ns != initial, "changed native source did not rebuild"
        initial_metadata = native_metadata.read_bytes()
        native_metadata.write_bytes(initial_metadata + b"\n")
        run(author, "install", error="integrity does not match lock.json")
        native_metadata.write_bytes(initial_metadata)
        run(author, "install")

        sdk = author / "native/sdk"
        native_project = sdk / "native-project.json"
        configuration = json.loads(native_project.read_text(encoding="utf-8"))
        installed_targets = json.loads(native_metadata.read_text(encoding="utf-8"))["targets"]
        target = next(iter(installed_targets))
        variant = installed_targets[target]
        declared = configuration["targets"][target]
        compiled = native_metadata.parent / "targets" / target
        for group in ("linkLibraries", "runtimeLibraries"):
            for filename in declared[group]:
                match = next(path for path in variant[group] if Path(path).name == Path(filename).name)
                destination = sdk / "fixture" / filename
                destination.parent.mkdir(parents=True, exist_ok=True)
                shutil.copyfile(compiled / match, destination)

        configuration["buildMode"] = "external"
        configuration["scripts"] = {"build": "python build_sdk.py"}
        declared["outputDir"] = "prepared/sdk"
        native_project.write_text(json.dumps(configuration), encoding="utf-8")
        script = sdk / "build_sdk.py"
        script.write_text(
            'from os import environ\nfrom shutil import copytree\n'
            'copytree("fixture", environ["CP3_NATIVE_OUT"], dirs_exist_ok=True)\n', encoding="utf-8")
        run(author, "build")
        for filename in declared["runtimeLibraries"]:
            assert (sdk / "prepared/sdk" / filename).is_file()
        last_good = native_metadata.read_bytes()
        script.write_text('raise SystemExit(1)\n', encoding="utf-8")
        run(author, "build", error="native build script failed")
        assert native_metadata.read_bytes() == last_good
        for filename in declared["runtimeLibraries"]:
            assert (sdk / "prepared/sdk" / filename).is_file()

    print("PASS native source project build, reuse, packaging, consumer compilation and invalidation")


if __name__ == "__main__":
    main()
