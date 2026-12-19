#!/usr/bin/env python3
"""tech-empower/cache case runner (custom protocol driver).

benchlib.compute_case_main / server_case_main cannot drive this case: it
needs throwaway PostgreSQL + Redis containers (PostgreSQL seeded
from seed.sql) that live only for this runner's duration, plus
per-language builds that take a port argument and connect via
CP3_PG_* / CP3_REDIS_* env vars. This runner therefore
performs that sequence itself per language, then emits the same state
protocol + RESULT payload shape the suite expects (task=
tech-empower/cache, table=server, rows, omits), so
benchmarks/custom/runner/run_suite.py renders it with
benchlib.print_server_table unchanged. Row shape required by that
printer:
  {"language", "variant", "build_ms", "boot_ms", "p50", "p95", "rps",
   "errors", "peak_rss_mb", "binary_kb", "note", "attempts",
   "successful_runs", "runs_rps"} (+ "runs_boot_ms", "requests").

Container lifecycle: two uniquely named containers --
(`cp3-te-pg-<pid>-<random4>`, postgres:17 seeded from seed.sql and
`cp3-te-redis-<pid>-<random4>`, redis:7-alpine) -- are created with
`docker run -d`, used for every language in this run, and removed
with `docker rm -f <exact name>` in a finally block. No other
container is ever touched; if a (unique) name somehow already
exists the runner aborts that container's docker setup without
removing anything. Before creating the containers the daemon is
probed; if it is down the runner tries to start Docker (Docker
Desktop on Windows/macOS, the docker service on Linux) and polls
for readiness for up to 180s. Daemon ownership is remembered from
that entry probe: right after the daemon is ready the baseline set
of running containers is captured, and teardown (after our own
containers are removed) shuts Docker down again only if this run
started it at entry and no container outside that baseline is
running then. A daemon that was already running at entry is never
shut down. Only if the docker CLI is missing from PATH, or the
daemon is still not ready after that auto-start attempt, do builds
still get attempted with every attempted row carrying the note
"docker unavailable: ..." -- the runner still emits exactly one
RESULT line and exits 0 rather than crashing without a RESULT.

Standalone (no suite env): BENCH_CASE_DIR defaults to this file's
directory, BENCH_CP3C falls back to the canonical build tree, and
`--selftest --lang <lang>` runs one language and prints a summary to
stderr.

    python runner.py --selftest --lang go
    python runner.py --selftest --lang js --seconds 2 --latency 50 \
        --warmup 10 --concurrency 4
"""
from __future__ import annotations

import argparse
import http.client
import json
import os
import secrets
import shutil
import socket
import string
import subprocess
import sys
import tempfile
import threading
import time
from contextlib import ExitStack
from itertools import cycle
from pathlib import Path

try:
    import benchlib
except ModuleNotFoundError:  # standalone: benchlib lives in benchmarks/custom/runner
    for _ancestor in Path(__file__).resolve().parents:
        for _candidate in (_ancestor / "custom" / "runner", _ancestor / "runner", _ancestor):
            if (_candidate / "benchlib.py").is_file():
                sys.path.insert(0, str(_candidate))
                break
        if "benchlib" in sys.modules:
            break
    import benchlib

CONFIG = {'name': 'cache',
 'relpath': 'tech-empower/cache',
 'kind': 'server',
 'expected': None,
 'languages': ['cpp', 'rust', 'go', 'js', 'java', 'cp3',
               'cpp-drogon', 'rust-axum', 'go-gin', 'js-express'],
 'omit': {},
 'hello': False,
 'churn': False,
 'server': True}

CONTAINER_IMAGE = "postgres:17"
REDIS_CONTAINER_IMAGE = "redis:7-alpine"
DB_NAME = "helloworld"
DB_USER = "postgres"
READY_TIMEOUT_S = 90.0
SERVER_READY_TIMEOUT_S = 30.0
WARMUP_CAP = 1000
DOCKER_PROBE_TIMEOUT_S = 10.0
DOCKER_DAEMON_WAIT_TIMEOUT_S = 180.0
DOCKER_DAEMON_POLL_INTERVAL_S = 3.0
DOCKER_STOP_TIMEOUT_S = 60.0
DOCKER_STOP_POLL_TIMEOUT_S = 60.0
DOCKER_STOP_FALLBACK_POLL_TIMEOUT_S = 15.0
DOCKER_PS_TIMEOUT_S = 30.0
DOCKER_TASKKILL_TIMEOUT_S = 30.0


def _case_dir() -> Path:
    case_dir = Path(os.environ.get("BENCH_CASE_DIR") or Path(__file__).resolve().parent)
    os.environ.setdefault("BENCH_CASE_DIR", str(case_dir))
    return case_dir


def _resolve_cp3c() -> None:
    """Standalone fallback only: the suite sets BENCH_CP3C (import-time)."""
    if benchlib.CP3C is not None and Path(benchlib.CP3C).exists():
        return
    candidate = getattr(benchlib, "_candidate_cp3c", None)
    found = candidate() if candidate is not None else None
    if found is not None:
        benchlib.CP3C = found


# Framework-variant rows: language name -> row["variant"] / base language
# whose toolchain gate applies. Base rows keep variant "cache".
_VARIANT_BY_LANGUAGE = {
    "cpp-drogon": "drogon",
    "rust-axum": "axum",
    "go-gin": "gin",
    "js-express": "express",
}
_VARIANT_BASE_LANGUAGE = {
    "cpp-drogon": "cpp",
    "rust-axum": "rust",
    "go-gin": "go",
    "js-express": "js",
}


def _lang_ok(language: str) -> bool:
    if language in _VARIANT_BY_LANGUAGE:
        if language == "cpp-drogon":
            # DrogonConfig.cmake absence is a fast build-failure row in
            # _build_cpp_drogon, not a skip; cmake is the gate here.
            return bool(shutil.which("cmake"))
        return _lang_ok(_VARIANT_BASE_LANGUAGE[language])
    checker = getattr(benchlib, "_lang_ok", None)
    if checker is not None:
        try:
            return bool(checker(language, server=True))
        except TypeError:
            return bool(checker(language))
    if language == "cp3":
        return benchlib.CP3C is not None and Path(benchlib.CP3C).exists()
    tool = {"cpp": "g++", "rust": "cargo", "go": "go", "js": "node",
            "java": "javac"}.get(language, "")
    return bool(tool and shutil.which(tool))


def _free_port() -> int:
    with socket.socket(socket.AF_INET, socket.SOCK_STREAM) as sock:
        sock.bind(("127.0.0.1", 0))
        return int(sock.getsockname()[1])


def _new_row(language: str) -> dict:
    return {"language": language,
            "variant": _VARIANT_BY_LANGUAGE.get(language, "cache"),
            "build_ms": None,
            "boot_ms": None, "p50": None, "p95": None, "rps": None,
            "requests": 0, "errors": 0, "peak_rss_mb": None,
            "binary_kb": None, "note": "", "attempts": 0,
            "successful_runs": 0, "runs_rps": [], "runs_boot_ms": []}


def _append_note(row: dict, text: str) -> None:
    if not text:
        return
    row["note"] = f"{row['note']}; {text}" if row.get("note") else text


def _is_cached(output: Path, inputs: list[Path]) -> bool:
    checker = getattr(benchlib, "output_current", None)
    try:
        if checker is not None:
            return bool(checker(output, inputs))
        return bool(benchlib.up_to_date(output, inputs[0])) if inputs else output.exists()
    except (OSError, AttributeError):
        return False


# ---------------------------------------------------------------------------
# builds: each returns (ok, make_argv) where make_argv(port) -> argv list.
# On failure row["note"] already holds "build failed: <diagnostic>".
# ---------------------------------------------------------------------------

def _build_failed_note(result) -> str:
    diag = benchlib.first_diagnostic(result.stderr or result.stdout)
    return f"build failed: {diag}"


def _build_cpp(row: dict, case_dir: Path):
    source = case_dir / "cpp" / "main.cpp"
    output = benchlib.BUILD / f"tech-empower-cpp{benchlib.EXE}"
    if _is_cached(output, [source]):
        row["note"] = "build: cached"
    else:
        argv = ["g++", "-O2", "-std=c++17", "-pthread", str(source),
                "-o", str(output)]
        if os.name == "nt":
            argv.append("-lws2_32")
        start = time.perf_counter()
        result = benchlib.run_command(argv, timeout=600)
        row["build_ms"] = (time.perf_counter() - start) * 1000.0
        if result.returncode != 0:
            row["note"] = _build_failed_note(result)
            return False, None
    row["binary_kb"] = benchlib.stripped_size_kb(output)
    return True, lambda port, exe=str(output): [exe, str(port)]


def _build_rust(row: dict, case_dir: Path):
    manifest = case_dir / "rust" / "Cargo.toml"
    source = case_dir / "rust" / "src" / "main.rs"
    target_dir = benchlib.BUILD / "tech-empower-rust-target"
    target_dir.mkdir(parents=True, exist_ok=True)
    triple = ""
    rust_target = getattr(benchlib, "rust_target", None)
    if rust_target is not None:
        try:
            triple = rust_target() or ""
        except Exception:
            triple = ""
    exe = (target_dir / triple / "release" / f"tech-empower-rust{benchlib.EXE}"
           if triple else
           target_dir / "release" / f"tech-empower-rust{benchlib.EXE}")
    inputs = [p for p in (manifest, source, case_dir / "rust" / "Cargo.lock")
              if p.exists()]
    if _is_cached(exe, inputs):
        row["note"] = "build: cached"
    else:
        argv = ["cargo", "build", "--release", "--manifest-path", str(manifest)]
        target_args = getattr(benchlib, "rust_target_args", None)
        if target_args is not None:
            try:
                argv += list(target_args())
            except Exception:
                pass
        env = {**os.environ, "CARGO_TARGET_DIR": str(target_dir)}
        start = time.perf_counter()
        result = benchlib.run_command(argv, timeout=900, env=env)
        row["build_ms"] = (time.perf_counter() - start) * 1000.0
        if result.returncode != 0:
            row["note"] = _build_failed_note(result)
            return False, None
        if not exe.exists():
            finder = getattr(benchlib, "find_built_exe", None)
            found = finder(target_dir, "tech-empower-rust") if finder else None
            if found is not None:
                exe = found
    row["binary_kb"] = benchlib.stripped_size_kb(exe)
    return True, lambda port, exe=str(exe): [exe, str(port)]


def _build_go(row: dict, case_dir: Path):
    go_dir = case_dir / "go"
    output = benchlib.BUILD / f"tech-empower-go{benchlib.EXE}"
    inputs = [p for p in (go_dir / "main.go", go_dir / "go.mod",
                          go_dir / "go.sum") if p.exists()]
    if _is_cached(output, inputs):
        row["note"] = "build: cached"
    else:
        start = time.perf_counter()
        result = benchlib.run_command(
            ["go", "build", "-o", str(output), "."], cwd=go_dir, timeout=600)
        row["build_ms"] = (time.perf_counter() - start) * 1000.0
        if result.returncode != 0:
            row["note"] = _build_failed_note(result)
            return False, None
    row["binary_kb"] = benchlib.stripped_size_kb(output)
    return True, lambda port, exe=str(output): [exe, str(port)]


def _build_java(row: dict, case_dir: Path):
    source = case_dir / "java" / "Main.java"
    outdir = benchlib.BUILD / "tech-empower-java-classes"
    class_file = outdir / "Main.class"
    if _is_cached(class_file, [source]):
        row["note"] = "build: cached"
    else:
        outdir.mkdir(parents=True, exist_ok=True)
        start = time.perf_counter()
        result = benchlib.run_command(
            ["javac", "-d", str(outdir), str(source)], timeout=300)
        row["build_ms"] = (time.perf_counter() - start) * 1000.0
        if result.returncode != 0:
            row["note"] = _build_failed_note(result)
            return False, None
    row["binary_kb"] = benchlib.stripped_size_kb(class_file)
    return True, lambda port, classes=str(outdir): [
        "java", "-cp", classes, "Main", str(port)]


def _build_cp3(row: dict, case_dir: Path):
    entry = case_dir / "cp3"
    if benchlib.CP3C is None:
        row["note"] = "build failed: cp3c not available"
        return False, None
    try:
        benchlib.install_cp3_release_package(
            entry, "postgres", "0.4.0",
            "e9a6617e1483a37c573ede1b69cab3ec5615454e17f8aee46a49fab6a0fbce93")
        benchlib.install_cp3_release_package(
            entry, "redis", "0.3.0",
            "7d08815503aab2d54f02a0e11d770a1021876a7cd16e4dad62879bddb98c3e92")
    except (OSError, ValueError, subprocess.TimeoutExpired) as exc:
        row["note"] = f"database package install failed: {exc}"
        return False, None
    start = time.perf_counter()
    ok, detail = benchlib.try_cp3_build(entry)
    row["build_ms"] = (time.perf_counter() - start) * 1000.0
    if not ok:
        row["note"] = f"build failed: {detail}"
        return False, None
    row["binary_kb"] = benchlib.stripped_size_kb(Path(detail))
    return True, lambda port, exe=str(detail): [exe, str(port)]


def _gnu_rust_toolchain() -> str | None:
    """Installed ``*-x86_64-pc-windows-gnu`` rustup toolchain, if any."""
    if os.name != "nt" or shutil.which("rustup") is None:
        return None
    try:
        result = benchlib.run_command(["rustup", "toolchain", "list"],
                                       timeout=60)
    except Exception:
        return None
    if result.returncode != 0:
        return None
    matches = []
    for line in (result.stdout or "").splitlines():
        token = line.strip().split()[0] if line.strip() else ""
        if token.endswith("-x86_64-pc-windows-gnu"):
            matches.append(token)
    if not matches:
        return None
    for token in matches:
        if token.startswith("stable-"):
            return token
    return matches[0]


def _build_rust_axum(row: dict, case_dir: Path):
    axum_dir = case_dir / "rust" / "axum"
    manifest = axum_dir / "Cargo.toml"
    source = axum_dir / "src" / "main.rs"
    target_dir = benchlib.BUILD / "tech-empower-rust-axum-target"
    if os.name == "nt" and os.environ.get("BENCH_CACHE_DIR"):
        # MinGW dlltool cannot write Cargo import libraries past MAX_PATH.
        target_dir = Path(os.environ["BENCH_CACHE_DIR"]) / "axum-cache"
    target_dir.mkdir(parents=True, exist_ok=True)
    inputs = [p for p in (manifest, source, axum_dir / "Cargo.lock")
              if p.exists()]

    # On Windows, prefer a GNU-host rustup toolchain: axum's build scripts
    # (and sqlx's) run on the host and need a working host linker, but the
    # MSVC host's link.exe may be missing while MinGW gcc is present. The
    # GNU toolchain + gcc linker keeps those build scripts runnable; without
    # one, fall back to the benchlib rust target logic on this manifest.
    gnu_toolchain = _gnu_rust_toolchain() if os.name == "nt" else None
    if gnu_toolchain:
        exe = (target_dir / "x86_64-pc-windows-gnu" / "release"
               / f"tech-empower-rust-axum{benchlib.EXE}")
        argv = ["cargo", f"+{gnu_toolchain}", "build", "--release",
                "--target", "x86_64-pc-windows-gnu",
                "--manifest-path", str(manifest)]
    elif os.name == "nt":
        triple = ""
        rust_target = getattr(benchlib, "rust_target", None)
        if rust_target is not None:
            try:
                triple = rust_target() or ""
            except Exception:
                triple = ""
        exe = (target_dir / triple / "release"
               / f"tech-empower-rust-axum{benchlib.EXE}"
               if triple else
               target_dir / "release"
               / f"tech-empower-rust-axum{benchlib.EXE}")
        argv = ["cargo", "build", "--release", "--manifest-path",
                str(manifest)]
        target_args = getattr(benchlib, "rust_target_args", None)
        if target_args is not None:
            try:
                argv += list(target_args())
            except Exception:
                pass
    else:
        exe = (target_dir / "release"
               / f"tech-empower-rust-axum{benchlib.EXE}")
        argv = ["cargo", "build", "--release", "--manifest-path",
                str(manifest)]

    if _is_cached(exe, inputs):
        row["note"] = "build: cached"
    else:
        env = {**os.environ, "CARGO_TARGET_DIR": str(target_dir)}
        if gnu_toolchain:
            env.setdefault("CARGO_TARGET_X86_64_PC_WINDOWS_GNU_LINKER",
                           "gcc")
        start = time.perf_counter()
        result = benchlib.run_command(argv, timeout=900, env=env)
        row["build_ms"] = (time.perf_counter() - start) * 1000.0
        if result.returncode != 0:
            row["note"] = _build_failed_note(result)
            return False, None
        if not exe.exists():
            finder = getattr(benchlib, "find_built_exe", None)
            found = finder(target_dir, "tech-empower-rust-axum") \
                if finder else None
            if found is not None:
                exe = found
    row["binary_kb"] = benchlib.stripped_size_kb(exe)
    return True, lambda port, exe=str(exe): [exe, str(port)]


def _build_go_gin(row: dict, case_dir: Path):
    gin_dir = case_dir / "go" / "gin"
    output = benchlib.BUILD / f"tech-empower-go-gin{benchlib.EXE}"
    inputs = [p for p in (gin_dir / "main.go", gin_dir / "go.mod",
                          gin_dir / "go.sum") if p.exists()]
    if _is_cached(output, inputs):
        row["note"] = "build: cached"
    else:
        start = time.perf_counter()
        result = benchlib.run_command(
            ["go", "build", "-o", str(output), "."], cwd=gin_dir,
            timeout=600)
        row["build_ms"] = (time.perf_counter() - start) * 1000.0
        if result.returncode != 0:
            row["note"] = _build_failed_note(result)
            return False, None
    row["binary_kb"] = benchlib.stripped_size_kb(output)
    return True, lambda port, exe=str(output): [exe, str(port)]


def _build_js_express(row: dict, case_dir: Path):
    express_dir = case_dir / "js" / "express"
    main = express_dir / "main.mjs"
    dependencies = express_dir / "node_modules"
    if (dependencies / "express" / "index.js").is_file() and _is_cached(
            dependencies / ".package-lock.json", [express_dir / "package-lock.json"]):
        row["note"] = "build: cached"
    else:
        npm = shutil.which("npm") or "npm"
        start = time.perf_counter()
        result = benchlib.run_command(
            [npm, "ci", "--omit=dev"], cwd=express_dir, timeout=300)
        row["build_ms"] = (time.perf_counter() - start) * 1000.0
        if result.returncode != 0:
            row["note"] = _build_failed_note(result)
            return False, None
    row["binary_kb"] = None
    return True, lambda port, script=str(main): [
        "node", script, str(port)]


def _drogon_prefix_from_config(config: Path, candidate: Path) -> Path:
    parts = config.parent.parts
    # <prefix>/share/drogon/DrogonConfig.cmake or
    # <prefix>/lib/cmake/drogon/DrogonConfig.cmake -> <prefix>
    if len(parts) >= 2 and parts[-1] == "drogon":
        if parts[-2] == "share":
            return Path(*parts[:-2]) if len(parts) > 2 else candidate
        if parts[-2] == "cmake":
            return Path(*parts[:-3]) if len(parts) > 3 else candidate
    return candidate


def _find_drogon_prefix() -> Path | None:
    """Prefix containing DrogonConfig.cmake, or None when not installed."""
    candidates: list[Path] = []

    def _add(value) -> None:
        if value:
            candidate = Path(value)
            if candidate not in candidates:
                candidates.append(candidate)

    _add(os.environ.get("DROGON_PREFIX"))
    _add(getattr(benchlib, "DROGON_PREFIX", None))
    _add(getattr(benchlib, "VCPKG_ROOT", None))
    vcpkg_root_fn = getattr(benchlib, "default_vcpkg_root", None)
    if vcpkg_root_fn is not None:
        try:
            _add(vcpkg_root_fn())
        except Exception:
            pass
    # CMAKE_PREFIX_PATH env entries (also covers a drogon prefix dir given
    # directly, whose share/drogon/DrogonConfig.cmake we probe below).
    for entry in (os.environ.get("CMAKE_PREFIX_PATH") or "").split(
            os.pathsep):
        if entry.strip():
            _add(entry.strip())
    for root in (Path(r"C:\vcpkg"), Path.home() / "vcpkg",
                 Path.home() / "dev" / "vcpkg"):
        _add(root / "installed" / "x64-windows")
        # MinGW is this machine's usable toolchain (no MSVC cl.exe/vcvarsall),
        # so a drogon[x64-mingw-static] install is searched too.
        _add(root / "installed" / "x64-mingw-static")
        _add(root)
    _add(Path(r"C:\vcpkg\installed\x64-windows"))
    _add(Path.home() / "vcpkg" / "installed" / "x64-windows")
    _add(Path.home() / "dev" / "vcpkg" / "installed" / "x64-windows")
    _add(Path.home() / "dev" / "vcpkg" / "installed" / "x64-mingw-static")

    # VCPKG_ROOT itself is not a prefix; its installed tree is.
    expanded: list[Path] = []
    for candidate in candidates:
        expanded.append(candidate)
        for triplet in ("x64-windows", "x64-mingw-static"):
            installed = candidate / "installed" / triplet
            if installed not in expanded:
                expanded.append(installed)

    for candidate in expanded:
        for config in (candidate / "share" / "drogon" / "DrogonConfig.cmake",
                       candidate / "lib" / "cmake" / "drogon"
                       / "DrogonConfig.cmake",
                       candidate / "DrogonConfig.cmake"):
            try:
                if config.is_file():
                    return _drogon_prefix_from_config(config, candidate)
            except OSError:
                continue
        # Bounded fallback: only the usual cmake config trees, never a
        # whole-tree walk of a (possibly huge) vcpkg checkout.
        for subtree in (candidate / "share", candidate / "lib"):
            try:
                if subtree.is_dir():
                    for config in subtree.rglob("DrogonConfig.cmake"):
                        return _drogon_prefix_from_config(config, candidate)
            except OSError:
                continue
    return None


def _find_cpp_drogon_exe(build_dir: Path) -> Path | None:
    name = f"tech-empower-cpp-drogon{benchlib.EXE}"
    for candidate in (build_dir / "Release" / name, build_dir / name):
        if candidate.is_file():
            return candidate
    finder = getattr(benchlib, "find_built_exe", None)
    if finder is not None:
        try:
            found = finder(build_dir, "tech-empower-cpp-drogon")
        except Exception:
            found = None
        if found is not None:
            return found
    matches = sorted(build_dir.rglob(name)) if build_dir.is_dir() else []
    return matches[0] if matches else None


def _build_cpp_drogon(row: dict, case_dir: Path):
    source_dir = case_dir / "cpp" / "drogon"
    prefix = _find_drogon_prefix()
    if prefix is None:
        # Fast path: do not invoke cmake at all when Drogon is absent.
        row["note"] = (
            "build failed: drogon not installed (DrogonConfig.cmake not "
            "found; install with: vcpkg install drogon:x64-windows)")
        return False, None
    build_dir = benchlib.BUILD / "tech-empower-cpp-drogon-build"
    build_dir.mkdir(parents=True, exist_ok=True)
    inputs = [p for p in (source_dir / "CMakeLists.txt",
                          source_dir / "main.cpp") if p.exists()]
    exe = _find_cpp_drogon_exe(build_dir)
    if exe is not None and _is_cached(exe, inputs):
        row["note"] = "build: cached"
    else:
        start = time.perf_counter()
        result = benchlib.run_command(
            ["cmake", "-S", str(source_dir), "-B", str(build_dir),
             f"-DCMAKE_PREFIX_PATH={prefix}"], timeout=600)
        if result.returncode == 0:
            result = benchlib.run_command(
                ["cmake", "--build", str(build_dir), "--config", "Release"],
                timeout=900)
        row["build_ms"] = (time.perf_counter() - start) * 1000.0
        if result.returncode != 0:
            row["note"] = _build_failed_note(result)
            return False, None
        exe = _find_cpp_drogon_exe(build_dir)
        if exe is None:
            row["note"] = (
                "build failed: tech-empower-cpp-drogon executable not "
                f"found under {build_dir}")
            return False, None
    row["binary_kb"] = benchlib.stripped_size_kb(exe)
    return True, lambda port, exe=str(exe): [exe, str(port)]


def _build_for_language(language: str, case_dir: Path, row: dict):
    benchlib.BUILD.mkdir(parents=True, exist_ok=True)
    if language == "cp3":
        print("build: cp3 ... (first build can take a minute or two)",
              file=sys.stderr, flush=True)
    else:
        print(f"build: {language} ...", file=sys.stderr, flush=True)
    if language == "cpp":
        return _build_cpp(row, case_dir)
    if language == "rust":
        return _build_rust(row, case_dir)
    if language == "go":
        return _build_go(row, case_dir)
    if language == "java":
        return _build_java(row, case_dir)
    if language == "cp3":
        return _build_cp3(row, case_dir)
    if language == "cpp-drogon":
        return _build_cpp_drogon(row, case_dir)
    if language == "rust-axum":
        return _build_rust_axum(row, case_dir)
    if language == "go-gin":
        return _build_go_gin(row, case_dir)
    if language == "js-express":
        return _build_js_express(row, case_dir)
    if language == "js":
        main = case_dir / "js" / "main.mjs"
        return True, lambda port, script=str(main): [
            "node", script, str(port)]
    row["note"] = f"build failed: unsupported language {language!r}"
    return False, None


# ---------------------------------------------------------------------------
# docker lifecycle: exactly two uniquely named containers (PostgreSQL +
# Redis), both removed in the finally block; no other container is ever
# created, stopped or removed. The daemon itself is shut down at
# teardown only if this run started it (down at entry) and nothing
# outside the baseline running set captured at readiness is running
# then; see _teardown_docker_daemon.
# ---------------------------------------------------------------------------

def _docker_diag(result: subprocess.CompletedProcess) -> str:
    text = (result.stderr or "") + (result.stdout or "")
    return benchlib.first_diagnostic(text) if text.strip() else (
        f"docker exited {result.returncode}")


class _DockerLifecycle:
    """Daemon ownership state threaded from the entry probe to teardown.

    was_running is None until the entry probe runs. started_by_runner
    is True only when the daemon was down at entry and became ready
    after this run's start attempt. baseline_containers is the set of
    running containers captured right after readiness (pre-existing
    containers Docker auto-restarts on daemon start count as baseline);
    None means the capture failed or never happened, in which case
    teardown leaves Docker running. A plain class (not a dataclass) so
    the module also loads cleanly under spec-based test loaders that
    do not register it in sys.modules first.
    """

    def __init__(self, docker: str | None = None,
                 was_running: bool | None = None,
                 started_by_runner: bool = False,
                 daemon_ready: bool = False,
                 baseline_containers: set[str] | None = None) -> None:
        self.docker = docker
        self.was_running = was_running
        self.started_by_runner = started_by_runner
        self.daemon_ready = daemon_ready
        self.baseline_containers = baseline_containers


def _probe_docker_daemon(docker: str,
                         timeout: float = DOCKER_PROBE_TIMEOUT_S
                         ) -> tuple[bool, str]:
    """(ready, diagnostic-or-'') for one short `docker version` probe."""
    try:
        probe = subprocess.run(
            [docker, "version", "--format", "{{.Server.Version}}"],
            capture_output=True, text=True, timeout=timeout)
    except (OSError, subprocess.TimeoutExpired) as exc:
        return False, str(exc)
    if probe.returncode != 0:
        return False, _docker_diag(probe)
    return True, ""


def _find_docker_desktop_exe(docker: str) -> Path | None:
    """Locate Docker Desktop.exe relative to the docker CLI, then default."""
    candidates: list[Path] = []
    try:
        docker_path = Path(docker).absolute()
    except (OSError, ValueError):
        docker_path = Path(docker)
    # The CLI lives in ...\Docker\Docker\resources\bin\docker.exe and the
    # Desktop exe in ...\Docker\Docker\Docker Desktop.exe, i.e. three
    # levels up from bin\. Try that canonical derivation (and the
    # shallower "<cli-dir>\..\" derivations) first -- a different
    # "Docker Desktop.exe" also exists under resources\ on real
    # installs and must not win -- then every ancestor (and
    # <ancestor>\Docker\...); only existence is trusted.
    candidates.append(
        docker_path.parent.parent.parent / "Docker Desktop.exe")
    candidates.append(docker_path.parent.parent / "Docker Desktop.exe")
    candidates.append(docker_path.parent / "Docker Desktop.exe")
    for ancestor in docker_path.parents:
        candidates.append(ancestor / "Docker Desktop.exe")
        candidates.append(ancestor / "Docker" / "Docker Desktop.exe")
    candidates.append(
        Path("C:/Program Files/Docker/Docker/Docker Desktop.exe"))
    seen: set[Path] = set()
    for candidate in candidates:
        if candidate in seen:
            continue
        seen.add(candidate)
        try:
            if candidate.is_file():
                return candidate
        except OSError:
            continue
    return None


def _try_start_docker_daemon(docker: str) -> None:
    """Best-effort daemon start (platform-split); failures are ignored.

    KeyboardInterrupt is deliberately not caught (BaseException, not
    Exception) so Ctrl+C during the wait propagates after cleanup.
    """
    try:
        if sys.platform.startswith("win"):
            exe = _find_docker_desktop_exe(docker)
            if exe is None:
                print("docker: starting Docker Desktop... not found "
                      "(Docker Desktop.exe not located)", file=sys.stderr,
                      flush=True)
                return
            print(f"docker: starting Docker Desktop... ({exe})",
                  file=sys.stderr, flush=True)
            kwargs: dict = {}
            if os.name == "nt":
                kwargs["creationflags"] = subprocess.DETACHED_PROCESS
            subprocess.Popen(
                [str(exe)], stdout=subprocess.DEVNULL,
                stderr=subprocess.DEVNULL, stdin=subprocess.DEVNULL,
                close_fds=True, **kwargs)
        elif sys.platform == "darwin":
            print("docker: starting Docker Desktop...", file=sys.stderr,
                  flush=True)
            subprocess.Popen(
                ["open", "-a", "Docker"], stdout=subprocess.DEVNULL,
                stderr=subprocess.DEVNULL, stdin=subprocess.DEVNULL)
        else:
            print("docker: starting Docker daemon...", file=sys.stderr,
                  flush=True)
            for argv in (["systemctl", "start", "docker"],
                         ["service", "docker", "start"]):
                try:
                    result = subprocess.run(
                        argv, stdout=subprocess.DEVNULL,
                        stderr=subprocess.DEVNULL, stdin=subprocess.DEVNULL,
                        timeout=60)
                except (OSError, subprocess.TimeoutExpired):
                    continue
                if result.returncode == 0:
                    break
    except (OSError, subprocess.SubprocessError) as exc:
        print(f"docker: failed to start Docker automatically: {exc}",
              file=sys.stderr, flush=True)


def _ensure_docker_daemon(docker: str | None,
                          timeout_s: float = DOCKER_DAEMON_WAIT_TIMEOUT_S,
                          poll_interval_s: float = (
                              DOCKER_DAEMON_POLL_INTERVAL_S),
                          probe_timeout_s: float = (
                              DOCKER_PROBE_TIMEOUT_S),
                          lifecycle: _DockerLifecycle | None = None
                          ) -> str | None:
    """Return None once the daemon answers, else an unavailable-row error.

    Probes first; if down, attempts an automatic start and then polls
    every ~poll_interval_s for up to timeout_s. timeout/poll/probe are
    injectable so tests can exercise the wait/timeout path quickly.
    When lifecycle is given it is populated: was_running from the
    entry probe (before any start attempt), daemon_ready, and
    started_by_runner = (not was_running) and ready after our start.
    """
    if not docker:
        return "docker CLI not found on PATH"
    if lifecycle is not None:
        lifecycle.docker = docker
    ready, diag = _probe_docker_daemon(docker, timeout=probe_timeout_s)
    if lifecycle is not None:
        lifecycle.was_running = ready
    if ready:
        if lifecycle is not None:
            lifecycle.daemon_ready = True
            lifecycle.started_by_runner = False
        return None
    print(f"docker: daemon unavailable ({diag}); attempting to start it",
          file=sys.stderr, flush=True)
    _try_start_docker_daemon(docker)
    deadline = time.perf_counter() + timeout_s
    while time.perf_counter() < deadline:
        print("docker: waiting for daemon...", file=sys.stderr, flush=True)
        remaining = deadline - time.perf_counter()
        if remaining <= 0:
            break
        time.sleep(min(poll_interval_s, remaining))
        ready, diag = _probe_docker_daemon(docker, timeout=probe_timeout_s)
        if ready:
            print("docker: daemon ready", file=sys.stderr, flush=True)
            if lifecycle is not None:
                lifecycle.daemon_ready = True
                lifecycle.started_by_runner = True
            return None
    if lifecycle is not None:
        lifecycle.daemon_ready = False
        lifecycle.started_by_runner = False
    return (f"docker daemon unavailable: {diag}; auto-start timed out "
            f"after {timeout_s:g}s waiting for the daemon to become "
            f"ready (attempted to start Docker automatically)")


def _list_running_containers(docker: str,
                             timeout: float = DOCKER_PS_TIMEOUT_S
                             ) -> set[str] | None:
    """Running container names via `docker ps`, or None if listing fails."""
    try:
        listing = subprocess.run(
            [docker, "ps", "--format", "{{.Names}}"],
            capture_output=True, text=True, timeout=timeout)
    except (OSError, subprocess.TimeoutExpired) as exc:
        print(f"docker: listing running containers failed: {exc}",
              file=sys.stderr, flush=True)
        return None
    if listing.returncode != 0:
        print(f"docker: listing running containers failed: "
              f"{_docker_diag(listing)}", file=sys.stderr, flush=True)
        return None
    return {line.strip() for line in (listing.stdout or "").splitlines()
            if line.strip()}


def _wait_for_docker_daemon_down(docker: str,
                                 timeout_s: float,
                                 poll_interval_s: float,
                                 probe_timeout_s: float) -> bool:
    """Poll the probe until the daemon is down or timeout_s elapses."""
    deadline = time.perf_counter() + timeout_s
    while True:
        ready, _diag = _probe_docker_daemon(docker, timeout=probe_timeout_s)
        if not ready:
            return True
        remaining = deadline - time.perf_counter()
        if remaining <= 0:
            return False
        time.sleep(min(poll_interval_s, remaining))


def _run_docker_stop_command(argv: list[str], timeout: float) -> None:
    """Best-effort stop command (no shell); logs the outcome only."""
    label = " ".join(argv)
    print(f"docker: {label} ...", file=sys.stderr, flush=True)
    try:
        result = subprocess.run(argv, capture_output=True, text=True,
                                timeout=timeout)
    except (OSError, subprocess.TimeoutExpired) as exc:
        print(f"docker: {label} failed: {exc}", file=sys.stderr,
              flush=True)
        return
    if result.returncode == 0:
        print(f"docker: {label} succeeded", file=sys.stderr, flush=True)
    else:
        print(f"docker: {label} failed: {_docker_diag(result)}",
              file=sys.stderr, flush=True)


def _shutdown_docker_daemon(
        docker: str,
        stop_timeout_s: float = DOCKER_STOP_TIMEOUT_S,
        poll_timeout_s: float = DOCKER_STOP_POLL_TIMEOUT_S,
        poll_interval_s: float = DOCKER_DAEMON_POLL_INTERVAL_S,
        probe_timeout_s: float = DOCKER_PROBE_TIMEOUT_S,
        fallback_poll_timeout_s: float = (
            DOCKER_STOP_FALLBACK_POLL_TIMEOUT_S)) -> bool:
    """Shut down a daemon this run started; True iff probe shows it down.

    First `docker desktop stop` (capture, ~stop_timeout_s), then poll
    the probe for up to poll_timeout_s. If still up, a platform
    fallback runs (Windows: taskkill the Docker Desktop process tree
    by image name only; macOS: osascript quit; Linux: systemctl stop
    docker) followed by a shorter poll. Failures are warnings only.
    """
    print("docker: shutting down Docker Desktop (started by this "
          "run)...", file=sys.stderr, flush=True)
    _run_docker_stop_command([docker, "desktop", "stop"],
                             timeout=stop_timeout_s)
    if _wait_for_docker_daemon_down(docker, timeout_s=poll_timeout_s,
                                    poll_interval_s=poll_interval_s,
                                    probe_timeout_s=probe_timeout_s):
        print("docker: daemon stopped", file=sys.stderr, flush=True)
        return True
    print("docker: daemon still up after 'docker desktop stop'; "
          "trying fallback shutdown...", file=sys.stderr, flush=True)
    if sys.platform.startswith("win"):
        for image in ("Docker Desktop.exe", "com.docker.backend.exe",
                      "com.docker.build.exe"):
            _run_docker_stop_command(["taskkill", "/F", "/IM", image],
                                     timeout=DOCKER_TASKKILL_TIMEOUT_S)
    elif sys.platform == "darwin":
        _run_docker_stop_command(
            ["osascript", "-e", 'quit app "Docker"'],
            timeout=stop_timeout_s)
    else:
        _run_docker_stop_command(["systemctl", "stop", "docker"],
                                 timeout=stop_timeout_s)
    if _wait_for_docker_daemon_down(
            docker, timeout_s=fallback_poll_timeout_s,
            poll_interval_s=poll_interval_s,
            probe_timeout_s=probe_timeout_s):
        print("docker: daemon stopped", file=sys.stderr, flush=True)
        return True
    print("docker: WARNING: failed to stop Docker daemon; leaving it "
          "running", file=sys.stderr, flush=True)
    return False


def _start_postgres(case_dir: Path,
                    _pending_created: list | None = None,
                    _lifecycle: _DockerLifecycle | None = None
                    ) -> tuple[str | None, int | None, str | None, bool]:
    """Returns (container_name, host_port, error, created_by_us)."""
    docker = shutil.which("docker")
    if not docker:
        return None, None, "docker CLI not found on PATH", False
    # Auto-start the daemon if it is down (waits up to 180s) before
    # creating any container; only a CLI-missing/timeout error here
    # degrades to the build-only unavailable rows. The lifecycle
    # object (when given) records the entry probe taken inside
    # _ensure_docker_daemon, before any start attempt.
    with benchlib.finish_docker_start():
        ensure_error = _ensure_docker_daemon(docker, lifecycle=_lifecycle)
    if ensure_error is not None:
        return None, None, ensure_error, False

    # Baseline: snapshot the running containers now that the daemon is
    # ready and before our container exists. Containers Docker
    # auto-restarted on daemon start are part of this baseline, i.e.
    # pre-existing; teardown compares against it to detect containers
    # somebody else started during our run.
    if _lifecycle is not None:
        _lifecycle.docker = docker
        _lifecycle.baseline_containers = _list_running_containers(docker)
        if _lifecycle.baseline_containers is None:
            print("docker: WARNING: could not capture baseline running "
                  "containers; teardown will leave Docker running",
                  file=sys.stderr, flush=True)
        else:
            baseline_names = ", ".join(
                sorted(_lifecycle.baseline_containers))
            print(f"docker: baseline running containers: "
                  f"{baseline_names or '(none)'}", file=sys.stderr,
                  flush=True)

    suffix = "".join(
        secrets.choice(string.ascii_lowercase + string.digits) for _ in range(4))
    name = f"cp3-te-pg-{os.getpid()}-{suffix}"

    try:
        listing = subprocess.run([docker, "ps", "-a", "--format", "{{.Names}}"],
                                 capture_output=True, text=True, timeout=30)
    except (OSError, subprocess.TimeoutExpired) as exc:
        return name, None, f"docker unavailable: {exc}", False
    if listing.returncode != 0:
        return name, None, f"docker unavailable: {_docker_diag(listing)}", False
    existing = {line.strip() for line in (listing.stdout or "").splitlines()}
    if name in existing:
        # Abort: this name is not ours to remove.
        return name, None, f"container name {name} already exists", False

    # From here the exact name is ours to remove. Register it before
    # creating anything so main()'s finally can still remove it if
    # Ctrl+C interrupts creation/seeding before this function returns
    # (main's own variables would not be assigned yet in that window).
    if _pending_created is not None:
        _pending_created.append((name, True))
    pg_port = _free_port()
    print(f"docker: starting {name} ({CONTAINER_IMAGE}) on "
          f"127.0.0.1:{pg_port}", file=sys.stderr, flush=True)
    try:
        with benchlib.finish_docker_start():
            run = subprocess.run(
                [docker, "run", "-d", "--name", name,
                 "-p", f"127.0.0.1:{pg_port}:5432",
                 "-e", "POSTGRES_HOST_AUTH_METHOD=trust",
                 "-e", f"POSTGRES_DB={DB_NAME}",
                 "-e", f"POSTGRES_USER={DB_USER}",
                 CONTAINER_IMAGE],
                capture_output=True, text=True, timeout=180,
                creationflags=subprocess.CREATE_NEW_PROCESS_GROUP if os.name == "nt" else 0,
                start_new_session=os.name != "nt")
    except (OSError, subprocess.TimeoutExpired) as exc:
        return name, pg_port, f"docker run failed: {exc}", True
    # From here on the name passed the collision check, so any container
    # with this exact name is one this run created: the finally-block
    # removal in _stop_postgres is safe (and only ever targets it).
    if run.returncode != 0:
        return name, pg_port, f"docker run failed: {_docker_diag(run)}", True
    print(f"docker: created {name}", file=sys.stderr, flush=True)

    deadline = time.perf_counter() + READY_TIMEOUT_S
    while time.perf_counter() < deadline:
        try:
            ready = subprocess.run(
                [docker, "exec", name, "pg_isready",
                 "-U", DB_USER, "-d", DB_NAME],
                capture_output=True, text=True, timeout=15)
            if ready.returncode == 0:
                break
        except (OSError, subprocess.TimeoutExpired):
            pass
        time.sleep(0.5)
    else:
        return name, pg_port, (
            f"PostgreSQL in {name} not ready within {READY_TIMEOUT_S:g}s "
            f"(pg_isready)"), True
    print(f"docker: {name} ready; seeding", file=sys.stderr, flush=True)

    seed = case_dir / "seed.sql"
    if not seed.is_file():
        return name, pg_port, f"seed.sql missing: {seed}", True
    try:
        cp = subprocess.run([docker, "cp", str(seed), f"{name}:/tmp/seed.sql"],
                            capture_output=True, text=True, timeout=60)
        if cp.returncode != 0:
            return name, pg_port, f"docker cp seed.sql failed: {_docker_diag(cp)}", True
        # Retry: pg_isready can succeed against the entrypoint's temporary
        # init server, after which the socket briefly vanishes while the
        # real server starts. seed.sql drops/recreates its tables, so
        # re-running it after such a transient failure is safe.
        psql = None
        seed_deadline = time.perf_counter() + 30.0
        while True:
            psql = subprocess.run(
                [docker, "exec", name, "psql", "-U", DB_USER, "-d", DB_NAME,
                 "-v", "ON_ERROR_STOP=1", "-f", "/tmp/seed.sql"],
                capture_output=True, text=True, timeout=120)
            if psql.returncode == 0 or time.perf_counter() >= seed_deadline:
                break
            time.sleep(0.5)
        if psql.returncode != 0:
            return name, pg_port, f"seed failed: {_docker_diag(psql)}", True
    except (OSError, subprocess.TimeoutExpired) as exc:
        return name, pg_port, f"seeding failed: {exc}", True
    print(f"docker: {name} seeded", file=sys.stderr, flush=True)
    return name, pg_port, None, True


def _stop_postgres(name: str | None, created: bool) -> None:
    """Remove ONLY the exact container this run created (stderr logging)."""
    if not name or not created:
        return
    docker = shutil.which("docker") or "docker"
    benchlib.remove_benchmark_container(docker, name)


def _remove_container(name: str | None, created: bool) -> None:
    """Remove ONLY the exact container this run created (stderr logging)."""
    _stop_postgres(name, created)


def _start_redis(port_count: int, _pending_created: list | None = None
                 ) -> tuple[str | None, list[int], str | None, bool]:
    """Returns (container_name, host_ports, error, created_by_us).

    Assumes the daemon was already ensured and the baseline running set
    captured by _start_postgres (called only after it succeeded), so the
    conditional daemon-shutdown lifecycle is threaded exactly once.
    """
    docker = shutil.which("docker")
    if not docker:
        return None, [], "docker CLI not found on PATH", False

    suffix = "".join(
        secrets.choice(string.ascii_lowercase + string.digits) for _ in range(4))
    name = f"cp3-te-redis-{os.getpid()}-{suffix}"

    try:
        listing = subprocess.run([docker, "ps", "-a", "--format", "{{.Names}}"],
                                 capture_output=True, text=True, timeout=30)
    except (OSError, subprocess.TimeoutExpired) as exc:
        return name, [], f"docker unavailable: {exc}", False
    if listing.returncode != 0:
        return name, [], f"docker unavailable: {_docker_diag(listing)}", False
    existing = {line.strip() for line in (listing.stdout or "").splitlines()}
    if name in existing:
        # Abort: this name is not ours to remove.
        return name, [], f"container name {name} already exists", False

    # From here the exact name is ours to remove. Register it before
    # creating anything so main()'s finally can still remove it if
    # Ctrl+C interrupts creation before this function returns.
    if _pending_created is not None:
        _pending_created.append((name, True))
    ports = []
    try:
        with ExitStack() as reservations:
            for _ in range(port_count):
                listener = reservations.enter_context(socket.socket())
                listener.bind(("127.0.0.1", 0))
                ports.append(listener.getsockname()[1])
        print(f"docker: starting {name} ({REDIS_CONTAINER_IMAGE}) with "
              f"{len(ports)} loopback binding(s)", file=sys.stderr, flush=True)
        bindings = [arg for port in ports for arg in ("-p", f"127.0.0.1:{port}:6379")]
        with benchlib.finish_docker_start():
            run = subprocess.run(
                [docker, "run", "-d", "--name", name, *bindings, REDIS_CONTAINER_IMAGE],
                capture_output=True, text=True, timeout=180,
                creationflags=subprocess.CREATE_NEW_PROCESS_GROUP if os.name == "nt" else 0,
                start_new_session=os.name != "nt")
    except (OSError, subprocess.TimeoutExpired) as exc:
        return name, ports, f"docker run failed: {exc}", True
    if run.returncode != 0:
        return name, ports, f"docker run failed: {_docker_diag(run)}", True
    print(f"docker: created {name}", file=sys.stderr, flush=True)

    deadline = time.perf_counter() + READY_TIMEOUT_S
    while time.perf_counter() < deadline:
        try:
            ready = subprocess.run(
                [docker, "exec", name, "redis-cli", "PING"],
                capture_output=True, text=True, timeout=15)
            if ready.returncode == 0 and "PONG" in (ready.stdout or ""):
                break
        except (OSError, subprocess.TimeoutExpired):
            pass
        time.sleep(0.5)
    else:
        return name, ports, (
            f"Redis in {name} not ready within {READY_TIMEOUT_S:g}s "
            f"(redis-cli PING)"), True
    print(f"docker: {name} ready", file=sys.stderr, flush=True)
    return name, ports, None, True


def _teardown_docker_daemon(
        lifecycle: _DockerLifecycle | None,
        stop_timeout_s: float = DOCKER_STOP_TIMEOUT_S,
        poll_timeout_s: float = DOCKER_STOP_POLL_TIMEOUT_S,
        poll_interval_s: float = DOCKER_DAEMON_POLL_INTERVAL_S,
        probe_timeout_s: float = DOCKER_PROBE_TIMEOUT_S,
        fallback_poll_timeout_s: float = (
            DOCKER_STOP_FALLBACK_POLL_TIMEOUT_S)) -> None:
    """Conditionally shut Docker down; call after our container is removed.

    Only a daemon this run started (down at entry, ready after our
    start attempt) is shut down, and only when no running container
    outside the baseline captured at readiness exists then -- if
    somebody else started work during our run, Docker is left running
    with a stderr warning. A daemon that was already running at entry
    is never shut down. If the daemon never came up there is nothing
    to close. Failures warn only; they never affect the exit code. The
    timeouts are injectable so stub tests stay fast.
    """
    if lifecycle is None:
        return
    if lifecycle.was_running:
        print("docker: was already running; leaving it on",
              file=sys.stderr, flush=True)
        return
    if not lifecycle.started_by_runner:
        return  # CLI missing / daemon never came up: nothing to close.
    docker = lifecycle.docker or shutil.which("docker")
    if not docker:
        print("docker: WARNING: Docker was started by this run but the "
              "CLI is no longer available; leaving it running",
              file=sys.stderr, flush=True)
        return
    if lifecycle.baseline_containers is None:
        print("docker: WARNING: baseline container list was not "
              "captured; leaving Docker running (started by this run)",
              file=sys.stderr, flush=True)
        return
    current = _list_running_containers(docker)
    if current is None:
        print("docker: WARNING: could not list running containers; "
              "leaving Docker running (started by this run)",
              file=sys.stderr, flush=True)
        return
    foreign = current - lifecycle.baseline_containers
    if foreign:
        print(f"docker: leaving Docker running because container(s) "
              f"started during this run are still running: "
              f"{', '.join(sorted(foreign))} (Docker was started by "
              f"this run, but will not be shut down)",
              file=sys.stderr, flush=True)
        return
    _shutdown_docker_daemon(
        docker, stop_timeout_s=stop_timeout_s,
        poll_timeout_s=poll_timeout_s, poll_interval_s=poll_interval_s,
        probe_timeout_s=probe_timeout_s,
        fallback_poll_timeout_s=fallback_poll_timeout_s)


# ---------------------------------------------------------------------------
# HTTP helpers / route verification
# ---------------------------------------------------------------------------

def _http_get(port: int, path: str, timeout: float = 10.0):
    """(status, headers-lowercased, body-text, elapsed-ms) on a fresh conn."""
    start = time.perf_counter()
    conn = http.client.HTTPConnection("127.0.0.1", port, timeout=timeout)
    try:
        conn.request("GET", path)
        response = conn.getresponse()
        body = response.read().decode("utf-8", "replace")
        headers = {k.lower(): v for k, v in response.getheaders()}
        return response.status, headers, body, (time.perf_counter() - start) * 1000.0
    finally:
        conn.close()


def _media_type(headers: dict) -> str:
    return headers.get("content-type", "").split(";")[0].strip().lower()


def _wait_ready(proc: subprocess.Popen, port: int, started: float,
                timeout: float = SERVER_READY_TIMEOUT_S) -> float | None:
    while time.perf_counter() - started < timeout:
        if proc.poll() is not None:
            return None
        try:
            # Short timeout: an unopened loopback port can consume the
            # full timeout on Windows, inflating boot_ms (benchlib does
            # the same for its /healthz poll).
            status, _, body, _ = _http_get(
                port, "/cached-queries?queries=1", timeout=0.1)
            if status == 200:
                try:
                    rows = json.loads(body)
                except ValueError:
                    rows = None
                if (isinstance(rows, list) and len(rows) == 1
                        and _world_problem(rows[0]) is None):
                    return (time.perf_counter() - started) * 1000.0
        except (OSError, http.client.HTTPException):
            pass
        time.sleep(0.05)
    return None


def _world_problem(obj) -> str | None:
    if not isinstance(obj, dict):
        return f"not an object: {obj!r:.80}"
    wid, number = obj.get("id"), obj.get("randomNumber")
    if (not isinstance(wid, int) or isinstance(wid, bool)
            or not 1 <= wid <= 10000):
        return f"id out of range: {wid!r}"
    if (not isinstance(number, int) or isinstance(number, bool)
            or not 1 <= number <= 10000):
        return f"randomNumber out of range: {number!r}"
    return None


def _verify_routes(port: int, container_name: str,
                   redis_name: str | None = None) -> list[str]:
    """Check /cached-queries only; returns one error string per failure.

    container_name (the PostgreSQL container) is accepted for call-site
    compatibility; this case cross-checks the Redis container instead of
    PostgreSQL persistence. Cached values persist across the repeat
    call, which is fine: both calls must return len-5 shape-valid rows
    and the first returned world must be present in Redis.
    """
    errors: list[str] = []
    first_rows = None

    try:
        status, headers, body, _ = _http_get(
            port, "/cached-queries?queries=5")
        if status != 200:
            errors.append(f"/cached-queries?queries=5 status {status}")
        elif _media_type(headers) != "application/json":
            errors.append(f"/cached-queries?queries=5 content-type "
                          f"{headers.get('content-type')!r} != application/json")
        else:
            rows = json.loads(body)
            if not isinstance(rows, list) or len(rows) != 5:
                got = len(rows) if isinstance(rows, list) else type(rows).__name__
                errors.append(f"/cached-queries?queries=5 length {got} != 5")
            else:
                problem = next((_world_problem(r) for r in rows
                                if _world_problem(r)), None)
                if problem:
                    errors.append(
                        f"/cached-queries?queries=5 element shape: {problem}")
                else:
                    first_rows = rows
    except Exception as exc:
        errors.append(f"/cached-queries?queries=5 failed: {exc}")

    # Repeat call: cached values persist; still len 5 + shapes.
    try:
        status, _, body, _ = _http_get(port, "/cached-queries?queries=5")
        if status != 200:
            errors.append(f"repeat /cached-queries?queries=5 status {status}")
        else:
            rows = json.loads(body)
            if not isinstance(rows, list) or len(rows) != 5:
                got = len(rows) if isinstance(rows, list) else type(rows).__name__
                errors.append(f"repeat /cached-queries?queries=5 length {got} != 5")
            else:
                problem = next((_world_problem(r) for r in rows
                                if _world_problem(r)), None)
                if problem:
                    errors.append(
                        f"repeat /cached-queries?queries=5 element shape: {problem}")
    except Exception as exc:
        errors.append(f"repeat /cached-queries?queries=5 failed: {exc}")

    # Redis cross-check: the first returned world must be cached under
    # world:<id> with exactly the returned randomNumber.
    if first_rows is not None and redis_name:
        first = first_rows[0]
        try:
            docker = shutil.which("docker") or "docker"
            check = subprocess.run(
                [docker, "exec", redis_name, "redis-cli", "GET",
                 f"world:{first['id']}"],
                capture_output=True, text=True, timeout=30)
            if check.returncode != 0:
                errors.append(
                    f"redis cross-check failed: "
                    f"{benchlib.first_diagnostic(check.stderr or check.stdout)}")
            else:
                stored = (check.stdout or "").strip().splitlines()
                try:
                    stored_number = int(stored[-1].strip()) if stored else None
                except ValueError:
                    stored_number = None
                if stored_number != first["randomNumber"]:
                    errors.append(
                        f"redis cross-check mismatch for world:{first['id']}: "
                        f"returned {first['randomNumber']}, redis has "
                        f"{stored_number!r}")
        except Exception as exc:
            errors.append(f"redis cross-check failed: {exc}")

    # Clamp: queries=0 -> len 1.
    try:
        status, _, body, _ = _http_get(port, "/cached-queries?queries=0")
        if status != 200:
            errors.append(f"/cached-queries?queries=0 status {status}")
        else:
            rows = json.loads(body)
            if not isinstance(rows, list) or len(rows) != 1:
                got = len(rows) if isinstance(rows, list) else type(rows).__name__
                errors.append(f"/cached-queries?queries=0 length {got} != 1")
            else:
                problem = _world_problem(rows[0])
                if problem:
                    errors.append(f"/cached-queries?queries=0 element shape: {problem}")
    except Exception as exc:
        errors.append(f"/cached-queries?queries=0 failed: {exc}")

    # 404 fallback: unknown paths are not served.
    try:
        status, _, _, _ = _http_get(port, "/no-such-route")
        if status != 404:
            errors.append(f"/no-such-route status {status} != 404")
    except Exception as exc:
        errors.append(f"/no-such-route (404 fallback) failed: {exc}")

    return errors


# ---------------------------------------------------------------------------
# measurement: warmup, throughput on /cached-queries?queries=20 (k6 via
# load/k6.js ROUTE=cached-queries QUERIES=20 when available, else the
# Python closed-loop threads below), sequential latency on
# /cached-queries?queries=1 (p50/p95).
# ---------------------------------------------------------------------------

def _session(port: int):
    session_cls = getattr(benchlib, "Session", None)
    if session_cls is not None:
        return session_cls(port)
    return None  # caller falls back to fresh _http_get calls


def _parse_k6_summary(summary, seconds: float):
    """(rps, requests, failed) from a k6 --summary-export dict, or None.

    rps prefers http_reqs count / duration_seconds, then the http_reqs
    rate value, then count / the requested duration. Failed requests
    are rate * count from http_req_failed (its `fails` counter when no
    rate is present). Anything unusable returns None (caller falls
    back to the Python load generator).
    """
    if not isinstance(summary, dict):
        return None
    metrics = summary.get("metrics")
    if not isinstance(metrics, dict):
        return None
    reqs = metrics.get("http_reqs")
    values = reqs.get("values") if isinstance(reqs, dict) else None
    if not isinstance(values, dict):
        # Tolerate a flat metric shape (count/rate directly on the
        # metric) from other k6 versions.
        values = reqs if isinstance(reqs, dict) else None
    if not isinstance(values, dict):
        return None
    try:
        count = int(values.get("count") or 0)
    except (TypeError, ValueError):
        return None
    if count <= 0:
        return None
    duration = values.get("duration_seconds")
    if duration is None:
        duration = summary.get("duration_seconds")
    try:
        duration = float(duration) if duration is not None else None
    except (TypeError, ValueError):
        duration = None
    if duration is not None and duration > 0:
        rps = count / duration
    elif values.get("rate") is not None:
        try:
            rps = float(values["rate"])
        except (TypeError, ValueError):
            return None
    elif seconds > 0:
        rps = count / seconds
    else:
        return None
    failed_metric = metrics.get("http_req_failed")
    failed_values = (failed_metric.get("values")
                     if isinstance(failed_metric, dict) else None)
    wrapped = isinstance(failed_values, dict)
    if not wrapped:
        # Flat shape (k6 v2): the rate is under "value", not "rate",
        # and its passes/fails counters do NOT mean failed-request
        # counts, so they must not be used as such.
        failed_values = (failed_metric
                         if isinstance(failed_metric, dict) else None)
    failed = 0
    if isinstance(failed_values, dict):
        rate_value = failed_values.get("rate")
        if rate_value is None and not wrapped:
            rate_value = failed_values.get("value")
        try:
            if rate_value is not None:
                failed = int(round(float(rate_value) * count))
            elif wrapped and failed_values.get("fails") is not None:
                failed = int(failed_values["fails"])
        except (TypeError, ValueError):
            failed = 0
    failed = max(0, min(failed, count))
    successful = count - failed
    return rps * successful / count, successful, failed


def _run_k6_load(port: int, seconds: float, concurrency: int):
    """One constant-VU k6 run on /cached-queries?queries=20.

    Returns (rps, requests, failed, diag). rps is None when k6 is
    unavailable or the run/summary is unusable, in which case diag
    explains why and the caller falls back to the Python load
    generator. A non-zero k6 exit (e.g. its http_req_failed threshold
    tripping) with a parseable summary still returns the parsed
    numbers, so its failed requests count as errors.
    """
    k6 = benchlib.find_k6()
    if not k6:
        return None, 0, 0, "k6 not found (set K6_PATH or put k6 on PATH)"
    script = _case_dir() / "load" / "k6.js"
    if not script.is_file():
        return None, 0, 0, f"k6 script missing: {script}"
    fd, tmp_name = tempfile.mkstemp(prefix="tech-empower-k6-", suffix=".json")
    os.close(fd)
    summary_path = Path(tmp_name)
    try:
        argv = [k6, "run", "--quiet",
                "--env", f"BASE_URL=http://127.0.0.1:{port}",
                "--env", "ROUTE=cached-queries",
                "--env", "QUERIES=20",
                "--env", f"VUS={concurrency}",
                "--env", f"DURATION={seconds:g}s",
                "--summary-export", str(summary_path),
                str(script)]
        try:
            # stdin=DEVNULL: k6 must never block on the runner's
            # terminal/pipe (prompts, script-from-stdin detection).
            result = subprocess.run(
                argv, capture_output=True, stdin=subprocess.DEVNULL,
                text=True, encoding="utf-8", errors="replace",
                timeout=seconds + 120)
        except (OSError, subprocess.TimeoutExpired) as exc:
            return None, 0, 0, f"k6 run failed: {exc}"
        diag = benchlib.first_diagnostic(
            (result.stderr or "") + (result.stdout or "")) or ""
        try:
            summary = json.loads(
                summary_path.read_text(encoding="utf-8", errors="replace"))
        except (OSError, ValueError) as exc:
            return None, 0, 0, (
                f"k6 exited {result.returncode}"
                f"{': ' + diag if diag else ''}; "
                f"summary parse failed: {exc}")
        parsed = _parse_k6_summary(summary, seconds)
        if parsed is None:
            return None, 0, 0, (
                f"k6 exited {result.returncode}"
                f"{': ' + diag if diag else ''}; "
                f"summary missing usable http_reqs metrics")
        if result.returncode != 0:
            print(f"load: k6 exited {result.returncode}; using its "
                  f"parseable summary (failed requests count as errors)",
                  file=sys.stderr, flush=True)
        rps, count, failed = parsed
        return rps, count, failed, ""
    finally:
        try:
            summary_path.unlink()
        except OSError:
            pass


def _measure(port: int, args) -> tuple[float | None, list[float], int, int, str]:
    """Returns (rps, latency samples, errors, ok_requests, load_method).

    Throughput comes from k6 (load/k6.js, ROUTE=cached-queries
    QUERIES=20) when k6 is available, else from the Python thread load
    generator on the same path; warmup and the sequential
    /cached-queries?queries=1 latency (row p50/p95) are always Python.
    """
    errors = 0
    ok_requests = 0

    warmup = max(0, min(int(getattr(args, "warmup", 100) or 0), WARMUP_CAP))
    seconds = float(getattr(args, "seconds", 10.0) or 0.0)
    concurrency = max(1, int(getattr(args, "concurrency", 8) or 1))
    latency_count = max(0, int(getattr(args, "latency", 300) or 0))

    def _cached20_ok(status: int, body: str) -> bool:
        if status != 200:
            return False
        try:
            rows = json.loads(body)
        except ValueError:
            return False
        return (isinstance(rows, list) and len(rows) == 20
                and all(_world_problem(r) is None for r in rows))

    session = _session(port)
    try:
        for _ in range(warmup):
            try:
                if session is not None:
                    session.get("/cached-queries?queries=1")
                else:
                    _http_get(port, "/cached-queries?queries=1", timeout=5.0)
            except Exception:
                if session is not None:
                    session.close()
    finally:
        if session is not None:
            session.close()

    # Closed-loop throughput: each thread owns one keep-alive session
    # (benchlib.Session reconnects once transparently) and loops until
    # the deadline; failures count as errors, never as throughput.
    per_thread: list[tuple[int, int]] = [(0, 0)] * concurrency

    def worker(index: int, deadline: float) -> None:
        good = bad = 0
        sess = _session(port)
        try:
            while time.perf_counter() < deadline:
                try:
                    if sess is not None:
                        status, body, _ms = sess.get(
                            "/cached-queries?queries=20")
                    else:
                        status, _, body, _ms = _http_get(
                            port, "/cached-queries?queries=20", timeout=5.0)
                    if _cached20_ok(status, body):
                        good += 1
                    else:
                        bad += 1
                except Exception:
                    bad += 1
                    if sess is not None:
                        sess.close()
        finally:
            if sess is not None:
                sess.close()
            per_thread[index] = (good, bad)

    rps: float | None = None
    load_method = "python"
    if seconds > 0:
        k6_rps, k6_count, k6_failed, k6_diag = _run_k6_load(
            port, seconds, concurrency)
        if k6_rps is not None:
            rps = k6_rps
            ok_requests += k6_count
            errors += k6_failed
            load_method = "k6"
            print(f"load: using k6 (requests={k6_count}, "
                  f"failed={k6_failed}, rps={rps})",
                  file=sys.stderr, flush=True)
        else:
            # Python fallback, exactly the closed-loop thread load
            # below; a loadgen failure must never crash the trial.
            print(f"load: k6 not available/failed ({k6_diag}); "
                  f"using python load", file=sys.stderr, flush=True)
            start = time.perf_counter()
            deadline = start + seconds
            threads = [threading.Thread(target=worker, args=(i, deadline),
                                        daemon=True)
                       for i in range(concurrency)]
            for thread in threads:
                thread.start()
            for thread in threads:
                thread.join()
            load_ok = sum(good for good, _ in per_thread)
            load_err = sum(bad for _, bad in per_thread)
            errors += load_err
            ok_requests += load_ok
            rps = load_ok / seconds if seconds > 0 else None

    latencies: list[float] = []
    session = _session(port)
    try:
        for _ in range(latency_count):
            try:
                if session is not None:
                    status, _body, ms = session.get(
                        "/cached-queries?queries=1")
                else:
                    status, _, _body, ms = _http_get(
                        port, "/cached-queries?queries=1", timeout=5.0)
                latencies.append(ms)
                if status != 200:
                    errors += 1
            except Exception:
                errors += 1
    finally:
        if session is not None:
            session.close()

    return rps, latencies, errors, ok_requests, load_method


# ---------------------------------------------------------------------------
# per-language trial
# ---------------------------------------------------------------------------

def run_trial(language: str, case_dir: Path, args, prepared: dict, make_argv,
              container_name: str, pg_port: int,
              redis_name: str | None = None,
              redis_port: int | None = None) -> dict:
    row = dict(prepared)
    port = _free_port()
    env = {**os.environ,
           "CP3_PG_HOST": "127.0.0.1",
           "CP3_PG_PORT": str(pg_port),
           "CP3_PG_DB": DB_NAME,
           "CP3_PG_USER": DB_USER,
           "CP3_PG_PASSWORD": "postgres",
           "CP3_REDIS_HOST": "127.0.0.1",
           "CP3_REDIS_PORT": str(redis_port if redis_port is not None else 6379),
           "PORT": str(port)}

    benchlib.BUILD.mkdir(parents=True, exist_ok=True)
    log_fd, log_name = tempfile.mkstemp(
        prefix=f"tech-empower-cache-{language}-", suffix=".log",
        dir=str(benchlib.BUILD))
    log_path = Path(log_name)
    log_handle = os.fdopen(log_fd, "wb")
    proc: subprocess.Popen | None = None
    sampler = None
    boot_failed = False
    try:
        started = time.perf_counter()
        proc = subprocess.Popen(
            make_argv(port), stdout=log_handle, stderr=subprocess.STDOUT,
            env=env, cwd=str(case_dir),
            start_new_session=os.name != "nt",
            creationflags=subprocess.CREATE_NEW_PROCESS_GROUP if os.name == "nt" else 0)
        sampler_cls = getattr(benchlib, "RssSampler", None)
        if sampler_cls is not None:
            sampler = sampler_cls(proc.pid)
            sampler.start()

        boot_ms = _wait_ready(proc, port, started)
        row["attempts"] = 1
        if boot_ms is None:
            boot_failed = True
            row["errors"] += 1
            _append_note(row, f"never became ready within "
                              f"{SERVER_READY_TIMEOUT_S:g}s "
                              f"(exit={proc.poll()})")
            return row
        row["boot_ms"] = boot_ms
        row["runs_boot_ms"] = [boot_ms]

        verification_errors = _verify_routes(port, container_name, redis_name)
        rps, latencies, load_errors, ok_requests, load_method = _measure(
            port, args)

        row["errors"] = len(verification_errors) + load_errors
        row["requests"] = ok_requests
        row["rps"] = rps
        row["runs_rps"] = [rps] if rps is not None else []
        row["latencies"] = latencies
        row["successful_runs"] = 1 if rps is not None else 0

        details = []
        if verification_errors:
            shown = "; ".join(verification_errors[:3])
            details.append(f"verification errors={len(verification_errors)} "
                           f"({shown})")
        details.append(
            f"warmup {min(max(0, int(getattr(args, 'warmup', 0) or 0)), WARMUP_CAP)}, "
            f"throughput {getattr(args, 'concurrency', 8)} threads x "
            f"{getattr(args, 'seconds', 0):g}s on "
            f"/cached-queries?queries=20, "
            f"{getattr(args, 'latency', 0)} latency reqs on "
            f"/cached-queries?queries=1")
        if load_errors:
            details.append(f"load errors={load_errors}")
        _append_note(row, "; ".join(details))
        if load_method == "k6":
            _append_note(row, "load=k6")
        return row
    finally:
        # Covers KeyboardInterrupt too: the server tree is killed here
        # and the interrupt then propagates (no fake RESULT is emitted).
        if sampler is not None:
            try:
                sampler.stop()
                sampler.join(timeout=5)
                if getattr(sampler, "peak", None) is not None:
                    row["peak_rss_mb"] = sampler.peak / 1048576.0
            except Exception:
                pass
        if proc is not None and proc.poll() is None:
            try:
                benchlib.kill_process_tree(proc)
            except Exception as exc:
                print(f"{language}: kill_process_tree failed: {exc}",
                      file=sys.stderr, flush=True)
        try:
            log_handle.close()
        except Exception:
            pass
        if boot_failed:
            try:
                text = log_path.read_text(encoding="utf-8", errors="replace")
                _append_note(row, f"log: {benchlib.first_diagnostic(text)}")
            except OSError:
                pass


def _docker_unavailable_row(language: str, case_dir: Path,
                            docker_error: str) -> dict:
    """Build-only row used when docker is unavailable at startup."""
    row = _new_row(language)
    _build_for_language(language, case_dir, row)
    prefix = f"docker unavailable: {docker_error}"
    row["note"] = f"{prefix}; {row['note']}" if row.get("note") else prefix
    return row


# ---------------------------------------------------------------------------
# main (durable-checkpoint pattern: CONFIG + custom main + state protocol)
# ---------------------------------------------------------------------------

def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(
        description="tech-empower/cache: TechEmpower cached-queries "
                    "against throwaway PostgreSQL + Redis containers")
    case_parser = getattr(benchlib, "_case_parser", None)
    if case_parser is not None:
        parser = case_parser()
        parser.set_defaults(reps=1)
        parser.description = ("tech-empower/cache: TechEmpower "
                              "cached-queries against throwaway "
                              "PostgreSQL + Redis containers")
    else:  # pragma: no cover - benchlib always ships _case_parser today
        parser.add_argument("--reps", type=int, default=1)
        parser.add_argument("--seconds", type=float, default=10.0)
        parser.add_argument("--concurrency", type=int, default=8)
        parser.add_argument("--latency", type=int, default=300)
        parser.add_argument("--warmup", type=int, default=100)
    parser.add_argument("--selftest", action="store_true",
                        help="standalone single-language verification run")
    parser.add_argument("--lang", default=None,
                        help="run only this language (with --selftest)")
    args, _unknown = parser.parse_known_args(argv)
    if args.reps < 1:
        parser.error("--reps must be positive")

    _resolve_cp3c()
    case_dir = _case_dir()
    # Isolate build outputs per case: standalone runs of the sibling
    # tech-empower cases share benchlib.BUILD with identical exe names
    # (tech-empower-go.exe, ...), so a sibling's newer exe would
    # otherwise be picked up here as "fresh" by the mtime cache check.
    if benchlib.BUILD.name != "tech-empower-cache":
        benchlib.BUILD = benchlib.BUILD / "tech-empower-cache"
    benchlib.BUILD.mkdir(parents=True, exist_ok=True)
    print("state:started", flush=True)

    languages = ([args.lang] if getattr(args, "lang", None)
                 else list(CONFIG["languages"]))
    omits_config = CONFIG.get("omit") or {}
    rows: list[dict] = []
    omit_list: list[dict] = []

    container_name: str | None = None
    pg_port: int | None = None
    redis_name: str | None = None
    redis_port = cycle(())
    created = False
    redis_created = False
    docker_error: str | None = None
    pending_created: list[tuple[str, bool]] = []
    docker_lifecycle = _DockerLifecycle()
    try:
        container_name, pg_port, docker_error, created = _start_postgres(
            case_dir, _pending_created=pending_created,
            _lifecycle=docker_lifecycle)
        if docker_error is not None:
            print(f"docker: unavailable/problem: {docker_error}",
                  file=sys.stderr, flush=True)
        if docker_error is None:
            # Second container, on the already-ensured daemon (baseline
            # already captured by _start_postgres); a Redis failure
            # degrades to the same build-only unavailable rows.
            # Rotating the destination port on Windows keeps one trial's
            # TIME_WAIT sockets from consuming the next trial's Redis ports.
            # Every binding still reaches the same Redis dataset.
            port_count = min(32, len(languages) * args.reps) if os.name == "nt" else 1
            redis_name, ports, redis_error, redis_created = \
                _start_redis(port_count, _pending_created=pending_created)
            redis_port = cycle(ports)
            if redis_error is not None:
                docker_error = redis_error
                print(f"docker: unavailable/problem: {redis_error}",
                      file=sys.stderr, flush=True)

        for language in languages:
            if language in omits_config:
                reason = omits_config[language]
                print(f"state:omit-lang:{language}:{reason}", flush=True)
                omit_list.append({"language": language, "reason": reason,
                                  "kind": "omit"})
                continue
            if not _lang_ok(language):
                print(f"state:skip-lang:{language}", flush=True)
                omit_list.append({"language": language,
                                  "reason": "toolchain not available",
                                  "kind": "skip"})
                continue
            print(f"state:running-lang:{language}", flush=True)
            if docker_error is not None:
                row = _docker_unavailable_row(language, case_dir, docker_error)
            else:
                row = _new_row(language)
                ok, make_argv = _build_for_language(language, case_dir, row)
                if ok and make_argv is not None:
                    [row] = benchlib.repeat_http_trials(
                        args.reps, lambda: [run_trial(
                            language, case_dir, args, row, make_argv,
                            container_name or "", pg_port or 5432, redis_name, next(redis_port))])
            rows.append(row)
            if getattr(args, "selftest", False):
                print(f"selftest {language}: rps={row.get('rps')} "
                      f"boot_ms={row.get('boot_ms')} p50={row.get('p50')} "
                      f"p95={row.get('p95')} errors={row.get('errors')} "
                      f"note={row.get('note')!r}",
                      file=sys.stderr, flush=True)
    finally:
        # Only ever the exact containers this run created (never any other).
        # Runs on KeyboardInterrupt too; the interrupt then propagates
        # past the RESULT emission below instead of becoming a fake RESULT.
        # pending_created covers Ctrl+C during container startup itself
        # (_start_postgres / _start_redis), before main()'s own variables
        # could be assigned above.
        _to_remove: list[str] = []
        if created and container_name:
            _to_remove.append(container_name)
        if redis_created and redis_name:
            _to_remove.append(redis_name)
        for _name, _created in pending_created:
            if _created and _name and _name not in _to_remove:
                _to_remove.append(_name)
        for _name in _to_remove:
            _remove_container(_name, True)
        # Docker shutdown is last and conditional: only a daemon this
        # run started at entry is closed, and only when no baseline-
        # foreign container is running (see _teardown_docker_daemon).
        # Runs on KeyboardInterrupt too, after container removal; the
        # interrupt then propagates as before.
        _teardown_docker_daemon(docker_lifecycle)

    print("state:done", flush=True)
    payload = {"task": CONFIG["relpath"], "name": CONFIG["name"],
               "table": "server", "rows": rows, "omits": omit_list}
    print("RESULT " + json.dumps(payload), flush=True)
    return 0


if __name__ == "__main__":
    raise SystemExit(benchlib.run_interruptible(main))
