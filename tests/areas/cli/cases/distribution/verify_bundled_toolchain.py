#!/usr/bin/env python3
"""Exercise an installed CP3 toolchain with no development tools on PATH."""

import argparse
import json
import os
from pathlib import Path
import re
import shutil
import subprocess
import tempfile

# Oldest supported glibc for every glibc-based distro (Debian, Ubuntu,
# Arch, Kali, ...); keep in sync with vendor/tools/bundle-toolchain.py.
# The pinned Clang 21 libraries already require 2.38, so nothing bundled
# may require more - v0.4.0's libedit/libtinfo needed 2.42 and broke on
# Debian 13 (glibc 2.41). Raise deliberately with CP3_MAX_GLIBC.
OLDEST_SUPPORTED_GLIBC = (2, 38)


def _max_glibc():
    raw = os.environ.get("CP3_MAX_GLIBC", "").strip()
    if not raw:
        return OLDEST_SUPPORTED_GLIBC
    match = re.fullmatch(r"(\d+)\.(\d+)", raw)
    if not match:
        raise RuntimeError(f"CP3_MAX_GLIBC must be <major>.<minor>, got {raw!r}")
    return (int(match.group(1)), int(match.group(2)))


def _elf_glibc_floor(path):
    """Highest GLIBC_x.y version requirement of an ELF file, or None."""
    if shutil.which("readelf"):
        try:
            text = subprocess.check_output(
                ["readelf", "-V", str(path)], text=True, stderr=subprocess.STDOUT
            )
        except (OSError, subprocess.CalledProcessError):
            text = ""
        versions = [(int(a), int(b)) for a, b in re.findall(r"GLIBC_(\d+)\.(\d+)", text)]
        if versions:
            return max(versions)
    try:
        data = path.read_bytes()
    except OSError:
        return None
    versions = [(int(a), int(b)) for a, b in re.findall(rb"GLIBC_(\d+)\.(\d+)", data)]
    return max(versions) if versions else None


def check_glibc_floor(stage):
    """Fail if the bundled toolchain needs newer than the oldest supported glibc."""
    if os.name == "nt":
        return None
    toolchain = stage / "toolchain"
    floor = None
    floor_file = toolchain / "glibc-min.txt"
    if floor_file.is_file():
        match = re.fullmatch(r"(\d+)\.(\d+)", floor_file.read_text().strip())
        if match:
            floor = (int(match.group(1)), int(match.group(2)))
    if floor is None:
        candidates = [toolchain / "bin" / name for name in ("clang++", "ld.lld")]
        candidates += [p for p in sorted((toolchain / "lib").glob("*.so*")) if p.is_file()]
        versions = [v for p in candidates if p.is_file() for v in [_elf_glibc_floor(p)] if v]
        floor = max(versions) if versions else None
    if floor is None:
        return None
    limit = _max_glibc()
    if floor > limit:
        raise RuntimeError(
            f"bundled binaries require glibc {floor[0]}.{floor[1]}, above the "
            f"oldest supported glibc {limit[0]}.{limit[1]} (distro-agnostic: "
            f"any glibc distro at that version must run this package)"
        )
    return floor


def verify(stage):
    windows = os.name == "nt"
    compiler = stage / "bin" / ("cp3c.exe" if windows else "cp3c")
    version = (stage / "toolchain" / "version.txt").read_text().strip()
    glibc_floor = check_glibc_floor(stage)
    env = os.environ.copy()
    for name in ("CP3_ROOT", "CP3_LIBCLANG", "CP3_MINGW_ROOT",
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

        (work / "config").mkdir(parents=True, exist_ok=True)
        (work / "config/package.json").write_text(json.dumps({
            "name": "bundled-smoke",
        }), encoding="utf-8")
        (work / "main.cp3").write_text(
            'import console from "std/console";\nconsole.log("bundled CP3");\n',
            encoding="utf-8")
        (work / "probe.hpp").write_text(
            '#include <cstdint>\nstd::uint64_t cp3_probe(std::uint64_t);\n',
            encoding="utf-8")

        report = get(compiler, "run", "main.cp3", "--verbose", expected="bundled CP3")
        if "toolchain source: bundled" not in report or f"Clang {version}" not in report:
            raise RuntimeError(f"unexpected compiler for bundled run: {report}")
        get(compiler, "build", "main.cp3", "--release", "--verbose",
            expected=str(stage / "toolchain" / "bin"))
        executable = work / ".cp3" / "out" / ("main.exe" if windows else "main")
        get(executable, expected="bundled CP3")
        libclang = stage / "toolchain" / (
            "bin/libclang.dll" if windows else "lib/libclang.so")
        get(compiler, "native-install", "probe.hpp", "--name", "probe", "--verbose",
            "--dry-run", expected=f"cp3c: libclang: {libclang}")
        get(compiler, "native-install", "probe.hpp", "--name", "probe",
            expected="binding 'probe'")
        binding = (work / ".cp3" / "native" / "probe" / "index.cp3").read_text(
            encoding="utf-8")
        if "cp3_probe(" not in binding or "): u64" not in binding:
            raise RuntimeError(f"unexpected generated native signature\n{binding}")
        # Exercise the SDK authoring path with only shipped programs on PATH.
        get(compiler, "init-native", "--name", "sensor", "--language", "c", "--yes",
            expected="initialized native source project")
        (work / "main.cp3").write_text(
            'import console from "std/console";\nimport native "sensor" as sensor;\n'
            'console.log(sensor.cp3_sensor_add(20, 22));\n', encoding="utf-8")
        get(compiler, "run", "main.cp3", expected="42")
        source = work / "native" / "sensor" / "src" / "sensor.c"
        source.write_text(source.read_text(encoding="utf-8").replace(
            "left + right", "left + right + 1"), encoding="utf-8")
        get(compiler, "run", "main.cp3", expected="43")
    suffix = f"; glibc floor {glibc_floor[0]}.{glibc_floor[1]}" if glibc_floor else ""
    print(f"Clang {version}: bundled selection, run, release build and native-install passed{suffix}")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("stage", type=Path)
    verify(parser.parse_args().stage.resolve())
