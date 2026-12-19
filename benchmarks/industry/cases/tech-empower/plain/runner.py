#!/usr/bin/env python3
"""tech-empower/plain case runner (custom protocol driver).

The PLAIN case needs no database: the entries serve only the two
database-free TechEmpower routes (/plaintext and /json, plus a 404
fallback), so this runner needs NO Docker, NO PostgreSQL and NO Redis
at all -- there is no container lifecycle, no seeding, and servers are
started with no CP3_PG_*/CP3_REDIS_* environment. Per-language builds
take a port argument; this runner builds each entry, boots it on a
free loopback port, verifies /plaintext (exact body + text/plain) and
/json (exact object + application/json), measures /plaintext
throughput and sequential /json latency, then emits the same state
protocol + RESULT payload shape the suite expects (task=
tech-empower/plain, table=server, rows, omits), so
benchmarks/custom/runner/run_suite.py renders it with
benchlib.print_server_table unchanged. Row shape required by that
printer:
  {"language", "variant", "build_ms", "boot_ms", "p50", "p95", "rps",
   "errors", "peak_rss_mb", "binary_kb", "note", "attempts",
   "successful_runs", "runs_rps"} (+ "runs_boot_ms", "requests").
One row per language, with variant="plain" for the base entries.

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
import shutil
import socket
import subprocess
import sys
import tempfile
import threading
import time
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

CONFIG = {'name': 'plain',
 'relpath': 'tech-empower/plain',
 'kind': 'server',
 'expected': None,
 'languages': ['cpp', 'rust', 'go', 'js', 'java', 'cp3',
               'cpp-drogon', 'rust-axum', 'go-gin', 'js-express'],
 'omit': {},
 'hello': False,
 'churn': False,
 'server': True}

SERVER_READY_TIMEOUT_S = 30.0
WARMUP_CAP = 1000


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
# whose toolchain gate applies. Base rows keep variant "plain".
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
            "variant": _VARIANT_BY_LANGUAGE.get(language, "plain"),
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
    output = benchlib.BUILD / f"tech-empower-plain-cpp{benchlib.EXE}"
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
    target_dir = benchlib.BUILD / "tech-empower-plain-rust-target"
    target_dir.mkdir(parents=True, exist_ok=True)
    triple = ""
    rust_target = getattr(benchlib, "rust_target", None)
    if rust_target is not None:
        try:
            triple = rust_target() or ""
        except Exception:
            triple = ""
    exe = (target_dir / triple / "release" / f"tech-empower-plain-rust{benchlib.EXE}"
           if triple else
           target_dir / "release" / f"tech-empower-plain-rust{benchlib.EXE}")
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
            found = finder(target_dir, "tech-empower-plain-rust") if finder else None
            if found is not None:
                exe = found
    row["binary_kb"] = benchlib.stripped_size_kb(exe)
    return True, lambda port, exe=str(exe): [exe, str(port)]


def _build_go(row: dict, case_dir: Path):
    go_dir = case_dir / "go"
    output = benchlib.BUILD / f"tech-empower-plain-go{benchlib.EXE}"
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
    outdir = benchlib.BUILD / "tech-empower-plain-java-classes"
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
    target_dir = benchlib.BUILD / "tech-empower-plain-rust-axum-target"
    if os.name == "nt" and os.environ.get("BENCH_CACHE_DIR"):
        # MinGW dlltool cannot write Cargo import libraries past MAX_PATH.
        target_dir = Path(os.environ["BENCH_CACHE_DIR"]) / "axum-plain"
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
               / f"tech-empower-plain-rust-axum{benchlib.EXE}")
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
               / f"tech-empower-plain-rust-axum{benchlib.EXE}"
               if triple else
               target_dir / "release"
               / f"tech-empower-plain-rust-axum{benchlib.EXE}")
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
               / f"tech-empower-plain-rust-axum{benchlib.EXE}")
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
            found = finder(target_dir, "tech-empower-plain-rust-axum") \
                if finder else None
            if found is not None:
                exe = found
    row["binary_kb"] = benchlib.stripped_size_kb(exe)
    return True, lambda port, exe=str(exe): [exe, str(port)]


def _build_go_gin(row: dict, case_dir: Path):
    gin_dir = case_dir / "go" / "gin"
    output = benchlib.BUILD / f"tech-empower-plain-go-gin{benchlib.EXE}"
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
    name = f"tech-empower-plain-cpp-drogon{benchlib.EXE}"
    for candidate in (build_dir / "Release" / name, build_dir / name):
        if candidate.is_file():
            return candidate
    finder = getattr(benchlib, "find_built_exe", None)
    if finder is not None:
        try:
            found = finder(build_dir, "tech-empower-plain-cpp-drogon")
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
    build_dir = benchlib.BUILD / "tech-empower-plain-cpp-drogon-build"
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
                "build failed: tech-empower-plain-cpp-drogon executable not "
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
            status, _, body, _ = _http_get(port, "/plaintext", timeout=0.1)
            if status == 200 and body == "Hello, World!":
                return (time.perf_counter() - started) * 1000.0
        except (OSError, http.client.HTTPException):
            pass
        time.sleep(0.05)
    return None


def _verify_routes(port: int) -> list[str]:
    """Check /plaintext and /json; returns one error string per failed check."""
    errors: list[str] = []

    try:
        status, headers, body, _ = _http_get(port, "/plaintext")
        if status != 200:
            errors.append(f"/plaintext status {status}")
        elif body != "Hello, World!":
            errors.append(f"/plaintext body {body!r} != 'Hello, World!'")
        elif _media_type(headers) != "text/plain":
            errors.append(f"/plaintext content-type "
                          f"{headers.get('content-type')!r} != text/plain")
    except Exception as exc:
        errors.append(f"/plaintext request failed: {exc}")

    try:
        status, headers, body, _ = _http_get(port, "/json")
        if status != 200:
            errors.append(f"/json status {status}")
        elif _media_type(headers) != "application/json":
            errors.append(f"/json content-type "
                          f"{headers.get('content-type')!r} != application/json")
        else:
            parsed = json.loads(body)
            if parsed != {"message": "Hello, World!"}:
                errors.append(f"/json body {parsed!r} != "
                              f"{{'message': 'Hello, World!'}}")
    except Exception as exc:
        errors.append(f"/json failed: {exc}")

    return errors


# ---------------------------------------------------------------------------
# measurement: warmup, throughput on /plaintext (k6 via load/k6.js
# when available, else the Python closed-loop threads below),
# sequential latency on /json (p50/p95).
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
    """One constant-VU k6 run on /plaintext.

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
                "--env", "ROUTE=plaintext",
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

    Throughput comes from k6 (load/k6.js) when k6 is available, else
    from the Python thread load generator; warmup and the sequential
    /json latency (row p50/p95) are always Python, unchanged.
    """
    errors = 0
    ok_requests = 0

    warmup = max(0, min(int(getattr(args, "warmup", 100) or 0), WARMUP_CAP))
    seconds = float(getattr(args, "seconds", 10.0) or 0.0)
    concurrency = max(1, int(getattr(args, "concurrency", 8) or 1))
    latency_count = max(0, int(getattr(args, "latency", 300) or 0))

    session = _session(port)
    try:
        for _ in range(warmup):
            try:
                if session is not None:
                    session.get("/plaintext")
                else:
                    _http_get(port, "/plaintext", timeout=5.0)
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
                        status, body, _ms = sess.get("/plaintext")
                    else:
                        status, _, body, _ms = _http_get(
                            port, "/plaintext", timeout=5.0)
                    if status == 200 and body == "Hello, World!":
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
                    status, _body, ms = session.get("/json")
                else:
                    status, _, _body, ms = _http_get(port, "/json", timeout=5.0)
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

def run_trial(language: str, case_dir: Path, args, prepared: dict, make_argv) -> dict:
    row = dict(prepared)
    port = _free_port()
    # Plain case: servers get no CP3_PG_*/CP3_REDIS_* env at all (the
    # entries do not read them); strip any inherited copies defensively.
    env = {k: v for k, v in os.environ.items()
           if not k.startswith(("CP3_PG_", "CP3_REDIS_"))}
    env["PORT"] = str(port)

    benchlib.BUILD.mkdir(parents=True, exist_ok=True)
    log_fd, log_name = tempfile.mkstemp(
        prefix=f"tech-empower-plain-{language}-", suffix=".log",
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

        verification_errors = _verify_routes(port)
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
            f"{getattr(args, 'seconds', 0):g}s on /plaintext, "
            f"{getattr(args, 'latency', 0)} latency reqs on /json")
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


# ---------------------------------------------------------------------------
# main (durable-checkpoint pattern: CONFIG + custom main + state protocol)
# ---------------------------------------------------------------------------

def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(
        description="tech-empower/plain: TechEmpower plaintext/json (no database)")
    case_parser = getattr(benchlib, "_case_parser", None)
    if case_parser is not None:
        parser = case_parser()
        parser.set_defaults(reps=1)
        parser.description = ("tech-empower/plain: TechEmpower plaintext/json "
                              "(no database)")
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
    benchlib.BUILD.mkdir(parents=True, exist_ok=True)
    print("state:started", flush=True)

    languages = ([args.lang] if getattr(args, "lang", None)
                 else list(CONFIG["languages"]))
    omits_config = CONFIG.get("omit") or {}
    rows: list[dict] = []
    omit_list: list[dict] = []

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
        row = _new_row(language)
        ok, make_argv = _build_for_language(language, case_dir, row)
        if ok and make_argv is not None:
            [row] = benchlib.repeat_http_trials(
                args.reps, lambda: [run_trial(language, case_dir, args, row, make_argv)])
        rows.append(row)
        if getattr(args, "selftest", False):
            print(f"selftest {language}: rps={row.get('rps')} "
                  f"boot_ms={row.get('boot_ms')} p50={row.get('p50')} "
                  f"p95={row.get('p95')} errors={row.get('errors')} "
                  f"note={row.get('note')!r}",
                  file=sys.stderr, flush=True)

    print("state:done", flush=True)
    payload = {"task": CONFIG["relpath"], "name": CONFIG["name"],
               "table": "server", "rows": rows, "omits": omit_list}
    print("RESULT " + json.dumps(payload), flush=True)
    return 0


if __name__ == "__main__":
    raise SystemExit(benchlib.run_interruptible(main))
