#!/usr/bin/env python3
"""Exercise an installed CP3 toolchain with no development tools on PATH."""

import argparse
import json
import os
from pathlib import Path
import subprocess
import tempfile


def verify(stage):
    windows = os.name == "nt"
    compiler = stage / "bin" / ("cp3c.exe" if windows else "cp3c")
    version = (stage / "toolchain" / "version.txt").read_text().strip()
    env = os.environ.copy()
    for name in ("CP3_ROOT", "CP3_TOOLCHAIN", "CP3_LIBCLANG", "CP3_MINGW_ROOT",
                 "CP3_MINGW_ROOT_ARM64", "CP3_NATIVE_SDK_PATH", "CPATH",
                 "CPLUS_INCLUDE_PATH", "C_INCLUDE_PATH", "LIBRARY_PATH",
                 "LD_LIBRARY_PATH", "INCLUDE", "LIB", "LIBPATH"):
        env.pop(name, None)
    paths = [str(compiler.parent)]
    if windows:
        paths.append(str(Path(env["SYSTEMROOT"]) / "System32"))
    env["PATH"] = os.pathsep.join(paths)

    with tempfile.TemporaryDirectory(prefix="cp3 bundled smoke ", dir=stage.parent) as tmp:
        work = Path(tmp)
        env["CP3_CONFIG_DIR"] = str(work / "config")

        def get(*args, expected):
            result = subprocess.run(args, cwd=work, env=env, capture_output=True,
                                    text=True, timeout=180)
            combined = result.stdout + result.stderr
            if result.returncode or expected not in combined:
                raise RuntimeError(f"{args} exited {result.returncode}\n{combined}")
            return combined

        (work / "package.json").write_text(json.dumps({
            "name": "bundled-smoke",
            "typeSystem": "native",
            "toolchain": {"id": "clang", "version": "16.0.0", "policy": "latest"},
        }), encoding="utf-8")
        (work / "main.cp3").write_text(
            'import console from "std/console";\nconsole.log("bundled CP3");\n',
            encoding="utf-8")
        (work / "probe.hpp").write_text(
            '#include <cstdint>\nstd::uint64_t cp3_probe(std::uint64_t);\n',
            encoding="utf-8")

        get(compiler, "toolchain", "current", expected="from bundled toolchain")
        get(compiler, "toolchain", expected="from bundled toolchain")
        get(compiler, "toolchain", "current", "--toolchain", f"clang@{version}",
            "--strict-toolchain", expected="from bundled toolchain")
        get(compiler, "run", "main.cp3", expected="bundled CP3")
        get(compiler, "build", "main.cp3", "--release", "--verbose",
            expected=str(stage / "toolchain" / "bin"))
        executable = work / ".cp3" / "out" / ("main.exe" if windows else "main")
        get(executable, expected="bundled CP3")
        libclang = stage / "toolchain" / (
            "bin/libclang.dll" if windows else "lib/libclang.so")
        get(compiler, "native-install", "probe.hpp", "--name", "probe", "--verbose",
            expected=f"cp3c: libclang: {libclang}")
        binding = (work / ".cp3" / "native" / "probe" / "index.cp3").read_text(
            encoding="utf-8")
        if "cp3_probe(" not in binding or "): u64" not in binding:
            raise RuntimeError(f"unexpected generated native signature\n{binding}")
    print(f"Clang {version}: bundled selection, run, release build and native-install passed")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("stage", type=Path)
    verify(parser.parse_args().stage.resolve())
