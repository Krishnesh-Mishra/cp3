#!/usr/bin/env python3
"""tech-empower/postgres case runner (custom protocol driver).

benchlib.compute_case_main / server_case_main cannot drive this case: it
needs a throwaway PostgreSQL container, seeded from seed.sql, that lives
only for this runner's duration, plus per-language builds that take a
port argument and connect via CP3_PG_* env vars. This runner therefore
performs that sequence itself per language, then emits the same state
protocol + RESULT payload shape the suite expects (task=
tech-empower/postgres, table=server, rows, omits), so
benchmarks/runner/run_suite.py renders it with
benchlib.print_server_table unchanged. Row shape required by that
printer:
  {"language", "variant", "build_ms", "boot_ms", "p50", "p95", "rps",
   "errors", "peak_rss_mb", "binary_kb", "note", "attempts",
   "successful_runs", "runs_rps"} (+ "runs_boot_ms", "requests").

Container lifecycle: one uniquely named container
(`cp3-te-pg-<pid>-<random4>`) is created with `docker run -d`, seeded,
used for every language in this run, and removed with `docker rm -f
<exact name>` in a finally block. No other container is ever touched;
if the (unique) name somehow already exists the runner aborts docker
setup without removing anything. If the docker CLI/daemon is
unavailable, builds are still attempted and every attempted row carries
the note "docker unavailable: ..." -- the runner still emits exactly
one RESULT line and exits 0 rather than crashing without a RESULT.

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
import html
import http.client
import json
import os
import re
import secrets
import shutil
import socket
import string
import subprocess
import sys
import tempfile
import threading
import time
from pathlib import Path

try:
    import benchlib
except ModuleNotFoundError:  # standalone: benchlib lives in benchmarks/runner
    for _ancestor in Path(__file__).resolve().parents:
        for _candidate in (_ancestor / "runner", _ancestor):
            if (_candidate / "benchlib.py").is_file():
                sys.path.insert(0, str(_candidate))
                break
        if "benchlib" in sys.modules:
            break
    import benchlib

CONFIG = {'name': 'postgres',
 'relpath': 'tech-empower/postgres',
 'kind': 'server',
 'expected': None,
 'languages': ['cpp', 'rust', 'go', 'js', 'java', 'cp3'],
 'omit': {},
 'hello': False,
 'churn': False,
 'server': True}

CONTAINER_IMAGE = "postgres:17"
DB_NAME = "helloworld"
DB_USER = "postgres"
READY_TIMEOUT_S = 90.0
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


def _lang_ok(language: str) -> bool:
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
    return {"language": language, "variant": "postgres", "build_ms": None,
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
    package_dir = entry / ".cp3" / "packages" / "postgres"
    if not package_dir.exists():
        # Best-effort only: a missing/failed install surfaces as the
        # build diagnostic below, never as a runner crash.
        install_tool = (shutil.which("cp3") or shutil.which("cp3c") or
                        (str(benchlib.CP3C) if benchlib.CP3C else "cp3"))
        try:
            subprocess.run(
                [install_tool, "install",
                 "https://github.com/Krishnesh-Mishra/postgres-cp3"],
                cwd=str(entry) if entry.is_dir() else None,
                timeout=180, capture_output=True, text=True,
                errors="replace")
        except Exception as exc:  # non-fatal by design
            print(f"cp3 install https://github.com/Krishnesh-Mishra/"
                  f"postgres-cp3 failed (non-fatal): {exc}",
                  file=sys.stderr, flush=True)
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


def _build_for_language(language: str, case_dir: Path, row: dict):
    benchlib.BUILD.mkdir(parents=True, exist_ok=True)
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
    if language == "js":
        main = case_dir / "js" / "main.mjs"
        return True, lambda port, script=str(main): [
            "node", script, str(port)]
    row["note"] = f"build failed: unsupported language {language!r}"
    return False, None


# ---------------------------------------------------------------------------
# docker lifecycle: exactly one uniquely named container, removed in
# finally; no other container is ever created, stopped or removed.
# ---------------------------------------------------------------------------

def _docker_diag(result: subprocess.CompletedProcess) -> str:
    text = (result.stderr or "") + (result.stdout or "")
    return benchlib.first_diagnostic(text) if text.strip() else (
        f"docker exited {result.returncode}")


def _start_postgres(case_dir: Path) -> tuple[str | None, int | None, str | None, bool]:
    """Returns (container_name, host_port, error, created_by_us)."""
    docker = shutil.which("docker")
    if not docker:
        return None, None, "docker CLI not found on PATH", False
    try:
        probe = subprocess.run(
            [docker, "version", "--format", "{{.Server.Version}}"],
            capture_output=True, text=True, timeout=30)
    except (OSError, subprocess.TimeoutExpired) as exc:
        return None, None, f"docker daemon unavailable: {exc}", False
    if probe.returncode != 0:
        return None, None, f"docker daemon unavailable: {_docker_diag(probe)}", False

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

    pg_port = _free_port()
    print(f"docker: starting {name} ({CONTAINER_IMAGE}) on "
          f"127.0.0.1:{pg_port}", file=sys.stderr, flush=True)
    try:
        run = subprocess.run(
            [docker, "run", "-d", "--name", name,
             "-p", f"127.0.0.1:{pg_port}:5432",
             "-e", "POSTGRES_HOST_AUTH_METHOD=trust",
             "-e", f"POSTGRES_DB={DB_NAME}",
             "-e", f"POSTGRES_USER={DB_USER}",
             CONTAINER_IMAGE],
            capture_output=True, text=True, timeout=180)
    except (OSError, subprocess.TimeoutExpired) as exc:
        return name, pg_port, f"docker run failed: {exc}", True
    # From here on the name passed the collision check, so any container
    # with this exact name is one this run created: the finally-block
    # removal in _stop_postgres is safe (and only ever targets it).
    if run.returncode != 0:
        return name, pg_port, f"docker run failed: {_docker_diag(run)}", True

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
    """Remove ONLY the exact container this run created. Silent except stderr."""
    if not name or not created:
        return
    docker = shutil.which("docker") or "docker"
    try:
        subprocess.run([docker, "rm", "-f", name], capture_output=True,
                       text=True, timeout=60, check=False)
    except Exception as exc:
        print(f"docker: removing {name} failed: {exc}",
              file=sys.stderr, flush=True)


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


def _verify_routes(port: int, container_name: str) -> list[str]:
    """Check all 6 routes; returns one error string per failed check."""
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

    try:
        status, headers, body, _ = _http_get(port, "/db")
        if status != 200:
            errors.append(f"/db status {status}")
        else:
            problem = _world_problem(json.loads(body))
            if problem:
                errors.append(f"/db shape: {problem}")
    except Exception as exc:
        errors.append(f"/db failed: {exc}")

    for queried, expected in (("5", 5), ("0", 1), ("9999", 500)):
        path = f"/queries?queries={queried}"
        try:
            status, _, body, _ = _http_get(port, path)
            if status != 200:
                errors.append(f"{path} status {status}")
                continue
            rows = json.loads(body)
            if not isinstance(rows, list) or len(rows) != expected:
                got = len(rows) if isinstance(rows, list) else type(rows).__name__
                errors.append(f"{path} length {got} != {expected}")
                continue
            problem = next((_world_problem(r) for r in rows if _world_problem(r)),
                           None)
            if problem:
                errors.append(f"{path} element shape: {problem}")
        except Exception as exc:
            errors.append(f"{path} failed: {exc}")

    try:
        status, headers, body, _ = _http_get(port, "/fortunes")
        if status != 200:
            errors.append(f"/fortunes status {status}")
        elif _media_type(headers) != "text/html":
            errors.append(f"/fortunes content-type "
                          f"{headers.get('content-type')!r} != text/html")
        else:
            pairs = re.findall(
                r"<tr>\s*<td>(.*?)</td>\s*<td>(.*?)</td>\s*</tr>",
                body, flags=re.IGNORECASE | re.DOTALL)
            if len(pairs) != 13:
                errors.append(f"/fortunes rows {len(pairs)} != 13")
            ids = [html.unescape(i).strip() for i, _ in pairs]
            messages = [html.unescape(m).strip() for _, m in pairs]
            added = [m for i, m in zip(ids, messages) if i == "0"]
            if added != ["Additional fortune added at request time."]:
                errors.append("/fortunes missing Additional fortune with id 0")
            if messages != sorted(messages):
                errors.append("/fortunes messages not sorted ascending")
    except Exception as exc:
        errors.append(f"/fortunes failed: {exc}")

    try:
        status, _, body, _ = _http_get(port, "/updates?queries=3")
        if status != 200:
            errors.append(f"/updates?queries=3 status {status}")
        else:
            rows = json.loads(body)
            if not isinstance(rows, list) or len(rows) != 3:
                got = len(rows) if isinstance(rows, list) else type(rows).__name__
                errors.append(f"/updates?queries=3 length {got} != 3")
            else:
                problem = next(
                    (_world_problem(r) for r in rows if _world_problem(r)), None)
                if problem:
                    errors.append(f"/updates?queries=3 element shape: {problem}")
                else:
                    # Persistence: one returned (id, randomNumber) must
                    # match what is actually stored in PostgreSQL.
                    first = rows[0]
                    docker = shutil.which("docker") or "docker"
                    check = subprocess.run(
                        [docker, "exec", container_name, "psql",
                         "-U", DB_USER, "-d", DB_NAME, "-Atc",
                         f"SELECT randomnumber FROM world WHERE id={first['id']};"],
                        capture_output=True, text=True, timeout=30)
                    if check.returncode != 0:
                        errors.append(
                            f"/updates persistence check failed: "
                            f"{benchlib.first_diagnostic(check.stderr or check.stdout)}")
                    else:
                        stored = (check.stdout or "").strip().splitlines()
                        try:
                            stored_number = int(stored[-1].strip()) if stored else None
                        except ValueError:
                            stored_number = None
                        if stored_number != first["randomNumber"]:
                            errors.append(
                                f"/updates not persisted for id {first['id']}: "
                                f"returned {first['randomNumber']}, DB has "
                                f"{stored_number!r}")
    except Exception as exc:
        errors.append(f"/updates failed: {exc}")

    return errors


# ---------------------------------------------------------------------------
# measurement: warmup, closed-loop throughput on /plaintext, sequential
# latency on /json (p50/p95).
# ---------------------------------------------------------------------------

def _session(port: int):
    session_cls = getattr(benchlib, "Session", None)
    if session_cls is not None:
        return session_cls(port)
    return None  # caller falls back to fresh _http_get calls


def _measure(port: int, args) -> tuple[float | None, float | None, float | None,
                                       int, int]:
    """Returns (rps, p50, p95, error_count, ok_requests)."""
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
    load_ok = load_err = 0
    if seconds > 0:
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

    p50 = benchlib.median(latencies) if latencies else None
    p95 = benchlib.percentile(latencies, 95) if latencies else None
    if p95 is not None and p95 != p95:  # NaN guard (empty percentile)
        p95 = None
    return rps, p50, p95, errors, ok_requests


# ---------------------------------------------------------------------------
# per-language trial
# ---------------------------------------------------------------------------

def run_trial(language: str, case_dir: Path, args,
              container_name: str, pg_port: int) -> dict:
    row = _new_row(language)
    ok, make_argv = _build_for_language(language, case_dir, row)
    if not ok or make_argv is None:
        return row  # benchlib rows keep attempts=0/successful_runs=0 here

    port = _free_port()
    env = {**os.environ,
           "CP3_PG_HOST": "127.0.0.1",
           "CP3_PG_PORT": str(pg_port),
           "CP3_PG_DB": DB_NAME,
           "CP3_PG_USER": DB_USER,
           "CP3_PG_PASSWORD": "postgres",
           "PORT": str(port)}

    benchlib.BUILD.mkdir(parents=True, exist_ok=True)
    log_fd, log_name = tempfile.mkstemp(
        prefix=f"tech-empower-postgres-{language}-", suffix=".log",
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
            start_new_session=(os.name != "nt"))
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

        verification_errors = _verify_routes(port, container_name)
        rps, p50, p95, load_errors, ok_requests = _measure(port, args)

        row["errors"] = len(verification_errors) + load_errors
        row["requests"] = ok_requests
        row["rps"] = rps
        row["runs_rps"] = [rps] if rps is not None else []
        row["p50"] = p50
        row["p95"] = p95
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
        return row
    finally:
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
        description="tech-empower/postgres: TechEmpower JSON/plaintext/db/"
                    "queries/fortunes/updates against a throwaway PostgreSQL")
    case_parser = getattr(benchlib, "_case_parser", None)
    if case_parser is not None:
        parser = case_parser()
        parser.description = ("tech-empower/postgres: TechEmpower routes "
                              "against a throwaway PostgreSQL container")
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

    _resolve_cp3c()
    case_dir = _case_dir()
    benchlib.BUILD.mkdir(parents=True, exist_ok=True)
    print("state:started", flush=True)

    languages = ([args.lang] if getattr(args, "lang", None)
                 else list(CONFIG["languages"]))
    omits_config = CONFIG.get("omit") or {}
    rows: list[dict] = []
    omit_list: list[dict] = []

    container_name: str | None = None
    pg_port: int | None = None
    created = False
    docker_error: str | None = None
    try:
        container_name, pg_port, docker_error, created = _start_postgres(case_dir)
        if docker_error is not None:
            print(f"docker: unavailable/problem: {docker_error}",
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
                row = run_trial(language, case_dir, args,
                                container_name or "", pg_port or 5432)
            rows.append(row)
            if getattr(args, "selftest", False):
                print(f"selftest {language}: rps={row.get('rps')} "
                      f"boot_ms={row.get('boot_ms')} p50={row.get('p50')} "
                      f"p95={row.get('p95')} errors={row.get('errors')} "
                      f"note={row.get('note')!r}",
                      file=sys.stderr, flush=True)
    finally:
        # Only ever the exact container this run created (never any other).
        _stop_postgres(container_name, created)

    print("state:done", flush=True)
    payload = {"task": CONFIG["relpath"], "name": CONFIG["name"],
               "table": "server", "rows": rows, "omits": omit_list}
    print("RESULT " + json.dumps(payload), flush=True)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
