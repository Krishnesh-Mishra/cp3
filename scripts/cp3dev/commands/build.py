from __future__ import annotations

import json
import os
from pathlib import Path
import shutil
import subprocess
import sys

from cp3dev import workspace as w


CONFIGS = {"release": "Release", "debug": "Debug", "relwithdebinfo": "RelWithDebInfo"}


def cache_values(path):
    result = {}
    if path.is_file():
        for line in path.read_text(encoding="utf-8", errors="replace").splitlines():
            if not line.startswith(("//", "#")) and ":" in line and "=" in line:
                key, value = line.split("=", 1)
                result[key.split(":", 1)[0]] = value
    return result


def signature(target, config, cxx=None):
    if target != w.host_target():
        raise w.DevError(f"Native build required for {target}; run cp3dev on that OS/architecture (Linux via WSL).")
    compiler = cxx or os.getenv("CXX") or ("g++" if os.name == "nt" else "c++")
    compiler = w.command(compiler)
    result = subprocess.run([compiler, "--version"], capture_output=True, text=True, errors="replace")
    if result.returncode:
        raise w.DevError(f"Cannot identify toolchain {compiler}")
    return {"target": target, "configuration": CONFIGS[config], "generator": "Ninja", "compiler": compiler,
            "compiler_version": result.stdout.splitlines()[0], "source": str(w.ROOT),
            "cmake": w.command("cmake"), "ninja": w.command("ninja"),
            "environment_flags": {key: os.environ.get(key, "") for key in ("CXXFLAGS", "CPPFLAGS", "LDFLAGS", "CMAKE_TOOLCHAIN_FILE", "CMAKE_GENERATOR_PLATFORM", "CMAKE_GENERATOR_TOOLSET")}}


def equal_path(left, right):
    return bool(left) and Path(left).resolve() == Path(right).resolve()


def verify_cache(directory, sig):
    cache = cache_values(directory / "CMakeCache.txt")
    if not cache:
        if any(directory.iterdir()):
            raise w.DevError(f"Unmanaged or incomplete build: {directory}; inspect it or use --fresh.")
        return
    expected = {"CMAKE_BUILD_TYPE": sig["configuration"], "CMAKE_GENERATOR": sig["generator"]}
    for key, value in expected.items():
        if cache.get(key) != value:
            raise w.DevError(f"Build configuration mismatch: {key}={cache.get(key)!r}, expected {value!r}. Use --fresh after review.")
    for key, value in (("CMAKE_CXX_COMPILER", sig["compiler"]), ("CMAKE_HOME_DIRECTORY", sig["source"]), ("CMAKE_MAKE_PROGRAM", sig["ninja"])):
        if not equal_path(cache.get(key), value):
            raise w.DevError(f"Build path/tool mismatch: {key}={cache.get(key)!r}, expected {value!r}.")
    receipt = directory / ".cp3dev.json"
    if not receipt.exists() or w.read_json(receipt).get("signature") != sig:
        raise w.DevError(f"Missing or incompatible workspace receipt: {directory}; use --fresh after review.")


def build(target, config="release", *, jobs=None, scratch=None, fresh=False, cxx=None, dry_run=False):
    directory = w.compiler_dir(target, config, scratch)
    sig = signature(target, config, cxx)
    if os.getenv("CMAKE_TOOLCHAIN_FILE"):
        raise w.DevError("External CMAKE_TOOLCHAIN_FILE is not supported by native cp3dev builds.")
    if jobs is None:
        jobs = min(os.cpu_count() or 1, 20)
    if jobs < 1:
        raise w.DevError("--jobs must be positive")
    if directory.exists() and not fresh:
        verify_cache(directory, sig)
    if fresh:
        print(f"Fresh build: {directory}")
        if not dry_run and directory.exists():
            w.safe_remove(directory, w.BUILD)
    configure = [sig["cmake"], "-S", w.ROOT, "-B", directory, "-G", "Ninja", f"-DCMAKE_BUILD_TYPE={sig['configuration']}",
                 f"-DCMAKE_CXX_COMPILER={sig['compiler']}", f"-DCMAKE_MAKE_PROGRAM={sig['ninja']}"]
    compile_command = [sig["cmake"], "--build", directory, "--parallel", str(jobs)]
    if dry_run:
        w.execute(configure, dry_run=True)
        w.execute(compile_command, dry_run=True)
        return 0
    directory.mkdir(parents=True, exist_ok=True)
    receipt = directory / ".cp3dev.json"
    # Receipt precedes configure so an interrupted build is never labelled successful.
    record = {"signature": sig, "state": "building", "started": w.now(), "revision": w.git("rev-parse", "HEAD")}
    w.write_json(receipt, record)
    try:
        w.checked(configure)
        verify_cache(directory, sig)
        w.checked(compile_command)
        binary = w.executable(directory, target)
        if not binary.is_file():
            raise w.DevError(f"Build did not produce {binary}")
        record.update(state="success", completed=w.now(), compiler_sha256=w.sha256(binary), compiler_bytes=binary.stat().st_size)
        print(f"Compiler: {binary}")
    except BaseException:
        record.update(state="failed", completed=w.now())
        raise
    finally:
        w.write_json(receipt, record)
    return 0


def require_compiler(target, config, scratch=None, *, jobs=None, dry_run=False):
    if target != w.host_target():
        raise w.DevError(f"Run on native target {target}.")
    # Incremental CMake build also picks up changed working-tree sources, not only Git HEAD.
    build(target, config, scratch=scratch, jobs=jobs, dry_run=dry_run)
    return w.executable(w.compiler_dir(target, config, scratch), target)
