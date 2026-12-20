#!/usr/bin/env python3
# =============================================================================
# benchmarks/custom/runner/run_suite.py
#
# Comparison-suite runner: builds and runs every benchmark entry available on
# THIS machine and prints comparison tables of real measurements. Nothing here
# is estimated; every number comes from a process this script started and
# stopped itself. Compute rows use each language's native standard library;
# the two HTTP rows use the best available framework per language (Gin, Axum,
# Drogon, Express + Fastify, FastAPI, Undertow) with a dependency-free fallback
# where the local toolchain is unavailable.
#
#   * health-server and health-server-multi: build (if needed), boot->ready
#     ms, /healthz latency p50/p95 over N requests on persistent keep-alive
#     sessions, req/s at fixed concurrency for a few seconds. The multicore
#     row is driven by several client OS processes. Server processes are
#     started and stopped one at a time, together with the process tree each
#     one created (cluster workers, multiprocessing workers). Each language is
#     measured over R independent server runs (default 5): boot and throughput
#     use trial medians, while latency percentiles use all pooled samples.
#   * compute-style tasks (compute-single, compute-single-int, compute-multi,
#     hello-world, string-churn, sha256-churn, buffer-copy, typed-array-sum,
#     math-kernel, word-frequency, object-churn, array-growth, closure-capture,
#     interface-dispatch, generics-mono, json-roundtrip, async-fanout,
#     env-injection, file-roundtrip, path-join, date-format, os-probe): build
#     (if needed), then run R times and report the median wall time, with best,
#     p95 and run-to-run variability alongside it. Outputs are
#     cross-checked across languages and against the independent oracle values
#     (see runner/oracle.py) where one exists. json-roundtrip, async-fanout and
#     sha256-churn omit cpp/rust on purpose (no stdlib JSON surface, no stdlib
#     timer-event loop, no stdlib SHA-256); date-format and os-probe omit rust
#     (no stdlib timezone formatter / hostname+platform probe). The runner
#     prints the reason per row and still gates the remaining languages.
#   * cp3 entries that need unlanded features are attempted like everything
#     else; the compiler's own CP3xxx diagnostic is reported instead of a
#     timing. A CP3002 row is a hard gate failure, not a pending row: the
#     benchmark gate must not look green while a documented language feature
#     is missing. When a feature lands, the entry participates automatically.
#
# Every row also carries measured peak RSS (Windows: kernel PeakWorkingSetSize
# sampled from Python; "-" when the process exits before a sample lands) and
# the size (KiB) of the built executable after stripping a copy where the
# toolchain strip applies ("-" for Node/Python and for rows that never built).
# Every server and compute row carries a direct "vs cp3" comparison: how many
# times slower (or faster) that language is than cp3. Tables are sorted by the
# primary performance metric, fastest first; incomplete rows stay at the bottom.
#
# Performance gate (D67): every runnable row is gated against all five
# references as a time ratio (lower is better for cp3). BIG WARN: cp3 over
# 1.20x cpp/rust, or slower than any of go/js/python at all. WARN: cp3 over
# 1.05x cpp/rust (the D64 5% band is the trigger; 2026-10-19 directive).
# Multi-core rows (compute-multi and the health-server-multi row;
# MULTICORE_TASKS) must additionally be FASTER than cpp: any ratio above 1.00
# warns. Compute references under 10 ms are noise-scale and not gated. D64
# targets cp3 within about 5% of cpp/rust for the native-type tiers; --strict
# turns any tier line into exit code 1. When an attempted row could not build
# or run, the gate verdict is N/A rather than "no warnings": a missing timing
# makes the comparison incomplete, even when nothing crossed a warning tier.
#
# Python 3 stdlib only. Usage:  python run_suite.py [options]
# =============================================================================
from __future__ import annotations

import argparse
import base64
import hashlib
import http.client
import io
import json
import math
import os
import platform
import re
import shutil
import signal
import socket
import statistics
import subprocess
import sys
import tempfile
import textwrap
import threading
import time
import urllib.request
from contextlib import contextmanager
from datetime import datetime
from pathlib import Path

from maven import is_spring_boot_jar, maven_command

HERE = Path(__file__).resolve().parent          # benchmarks/custom/runner
BENCHMARKS = HERE.parents[1]                        # benchmarks
ROOT = BENCHMARKS.parent                        # repo root
CASES = BENCHMARKS / "custom" / "cases"
CACHE = Path(os.environ.get("BENCH_CACHE_DIR", str(HERE / ".cache")))
BUILD = (Path(os.environ["BENCH_CASE_CACHE"]) / ".bench-build"
         if os.environ.get("BENCH_CASE_CACHE") else CACHE / "build")
DEPS = Path(os.environ.get("BENCH_DEPS", str(HERE / ".cache" / "deps")))
ARRAY_SORT_TASKS = {"array-sort", "array-parallel-sort"}
TASK_ALIASES = {"parallel-array-sort": "array-parallel-sort"}

# Split registry: tasks.py (task lists, categories, expected outputs) +
# langs.py (language lists, gate references). Adding a benchmark only
# touches tasks.py + a new cases/ folder; this file only dispatches.
import sys as _sys
_sys.path.insert(0, str(HERE))
try:
    from langs import (  # noqa: E402
        COMPUTE_LANGUAGES as _COMPUTE_LANGS,
        SERVER_LANGUAGES as _SERVER_LANGS,
        GATE_REFERENCES as _GATE_REFS,
        NATIVE_REFERENCES as _NATIVE_REFS,
        MULTICORE_TASKS as _MULTICORE,
        GATE_BIG_NATIVE as _GATE_BIG,
        GATE_WARN_NATIVE as _GATE_WARN,
        GATE_SCRIPT as _GATE_SCRIPT,
        GATE_MULTI as _GATE_MULTI,
        NOISE_FLOOR_MS as _NOISE_FLOOR,
        language_present as _lang_present,
    )
    _REGISTRY_OK = True
except Exception:  # pragma: no cover - fallback keeps suite running without registry
    _REGISTRY_OK = False
    _COMPUTE_LANGS = ["cpp", "rust", "go", "js", "python", "java", "cp3"]
    _SERVER_LANGS = ["cpp", "rust", "go", "js", "js-fastify", "python", "java", "cp3"]
    _GATE_REFS = ("cpp", "rust", "go", "js", "python", "java")
    _NATIVE_REFS = ("cpp", "rust")
    _MULTICORE = {"compute-multi", "health-server-multi"}
    _GATE_BIG, _GATE_WARN, _GATE_SCRIPT, _GATE_MULTI, _NOISE_FLOOR = 1.20, 1.05, 1.00, 1.00, 10.0

# Per-case registry data (expected outputs, omissions) now lives in each
# case's runner.py config; these stubs keep the shared engines working when
# driven by a case runner instead of the old central registry (tasks.py).
_SERVER_TASKS: list[str] = []
_COMPUTE_TASKS: list[str] = []
_TASK_OMIT: dict = {}
_EXPECTED: dict = {}
_CHURN_DEF = 50000
_CHURN_STRESS = 300000
_CHURN_PRESETS = {"default": 50000, "stress": 300000}
_ENV_VAR = "CP3_BENCH_ENV"
_ENV_VAL = "cp3-benchmark-value"
CHURN_DEFAULT_ITERATIONS = _CHURN_DEF
CHURN_EXPECTED = {50000: "852167", 300000: "254546"}


def _find_task_dir(task: str) -> Path:
    return Path(os.environ.get("BENCH_CASE_DIR", str(CASES)))


def _category_of(task: str) -> str:
    return "compute"


def _task_exists(task: str) -> bool:
    return True


CP3C: Path | None = Path(os.environ["BENCH_CP3C"]) if os.environ.get("BENCH_CP3C") else None
EXE = ".exe" if os.name == "nt" else ""
SERVER_PORTS = {
    "health-server": {
        "cpp": 18080,
        "rust": 18081,
        "go": 18082,
        "js": 18083,
        "python": 18084,
        # std/process (argv) and std/network have landed, so the cp3 entry
        # takes its port from argv[1] like every other language.
        "cp3": 18085,
        "java": 18086,
        "js-fastify": 18087,
        "dotnet": 18088,
        "goose": 18089,
    },
    "health-server-multi": {
        "cpp": 18090,
        "rust": 18091,
        "go": 18092,
        "js": 18093,
        "python": 18094,
        "cp3": 18095,
        "java": 18096,
        "js-fastify": 18097,
        "dotnet": 18098,
        "goose": 18099,
    },
    # New stdlib-only server tasks (languages: COMPUTE_LANGUAGES order).
    "json-post-route": {
        "cpp": 18200, "rust": 18201, "go": 18202, "js": 18203,
        "python": 18204, "java": 18205, "cp3": 18206, "goose": 18207,
    },
    "keepalive-connections": {
        "cpp": 18210, "rust": 18211, "go": 18212, "js": 18213,
        "python": 18214, "java": 18215, "cp3": 18216, "goose": 18217,
    },
    "large-response": {
        "cpp": 18220, "rust": 18221, "go": 18222, "js": 18223,
        "python": 18224, "java": 18225, "cp3": 18226, "goose": 18227,
    },
    "static-files": {
        "cpp": 18230, "rust": 18231, "go": 18232, "js": 18233,
        "python": 18234, "java": 18235, "cp3": 18236, "goose": 18237,
    },
    "websocket-echo": {
        "cpp": 18240, "rust": 18241, "go": 18242, "js": 18243,
        "python": 18244, "java": 18245, "cp3": 18246, "goose": 18247,
    },
    "latency-rss": {
        "cpp": 18250, "rust": 18251, "go": 18252, "js": 18253,
        "python": 18254, "java": 18255, "cp3": 18256, "goose": 18257,
    },
}
# Stdlib-only server tasks with task-specific contracts/probes (see
# server_contract_probe); they use the compute language set, unlike the
# framework-based health rows.
NEW_SERVER_TASKS = {"json-post-route", "keepalive-connections", "large-response",
                    "static-files", "websocket-echo", "latency-rss"}
# Compute rows keep the native standard library for each language. Server rows
# add the framework rows: Java (Spring Boot preferred, Undertow fallback),
# .NET (Kestrel) and a second JS row for Fastify. Express is the `js` row.
COMPUTE_LANGUAGES = _COMPUTE_LANGS
SERVER_LANGUAGES = _SERVER_LANGS
LANGUAGES = COMPUTE_LANGUAGES  # kept for callers that need a default ordering
CURRENT_LANGUAGES = COMPUTE_LANGUAGES  # set per task loop for progress UI

# Framework dependencies live outside git under benchmarks/custom/runner/.cache/deps. The
# runner discovers them if the setup scripts have been run; if not, it falls
# back to the dependency-free entry where one exists.
JAVA_DEPS = DEPS / "java" / "undertow"


def default_vcpkg_root() -> Path:
    """VCPKG_ROOT when set, otherwise the usual local install locations."""
    env = os.environ.get("VCPKG_ROOT")
    if env:
        return Path(env)
    candidates = [
        Path(r"C:\vcpkg"),
        Path.home() / "dev" / "vcpkg",
        Path.home() / "vcpkg",
    ]
    for candidate in candidates:
        if (candidate / "vcpkg.exe").exists():
            return candidate
    return candidates[0]


VCPKG_ROOT = default_vcpkg_root()
DROGON_PREFIX = Path(os.environ.get(
    "DROGON_PREFIX", str(VCPKG_ROOT / "installed" / "x64-windows")))
SERVER_RUST_BIN = {
    "health-server": "health-server-rust",
    "health-server-multi": "health-server-multi-rust",
}

SERVER_TASKS = _SERVER_TASKS
COMPUTE_TASKS = _COMPUTE_TASKS
ALL_TASKS = SERVER_TASKS + COMPUTE_TASKS
TASK_OMIT_LANGUAGES = _TASK_OMIT if _REGISTRY_OK else {}
CHURN_DEFAULT_ITERATIONS = _CHURN_DEF if _REGISTRY_OK else 50000
CHURN_STRESS_ITERATIONS = _CHURN_STRESS if _REGISTRY_OK else 300000
CHURN_SCALE_PRESETS = _CHURN_PRESETS if _REGISTRY_OK else {"default": 50000, "stress": 300000}
ENV_INJECTION_VARIABLE = _ENV_VAR if _REGISTRY_OK else "CP3_BENCH_ENV"
ENV_INJECTION_VALUE = _ENV_VAL if _REGISTRY_OK else "cp3-benchmark-value"
EXPECTED = _EXPECTED if _REGISTRY_OK else {}
CHURN_EXPECTED = {CHURN_DEFAULT_ITERATIONS: "852167", CHURN_STRESS_ITERATIONS: "254546"}
GATE_BIG_NATIVE = _GATE_BIG
GATE_WARN_NATIVE = _GATE_WARN
GATE_SCRIPT = _GATE_SCRIPT
GATE_MULTI = _GATE_MULTI
NOISE_FLOOR_MS = _NOISE_FLOOR
GATE_REFERENCES = _GATE_REFS
NATIVE_REFERENCES = _NATIVE_REFS
MULTICORE_TASKS = _MULTICORE

GATE_BIG_NATIVE = _GATE_BIG
GATE_WARN_NATIVE = _GATE_WARN
GATE_SCRIPT = _GATE_SCRIPT
GATE_MULTI = _GATE_MULTI
NOISE_FLOOR_MS = _NOISE_FLOOR
GATE_REFERENCES = _GATE_REFS
NATIVE_REFERENCES = _NATIVE_REFS
MULTICORE_TASKS = _MULTICORE
GATE_TARGET = ("D64 target: cp3 within about 5% of cpp/rust (WARN over 1.05x); "
               "BIG WARN over 1.20x cpp/rust or slower than go/js/python/java/dotnet/goose at all; "
               "multi-core rows must be faster than cpp")

# Registry omits (calc/interp) merge in on top of the legacy block above.
if _REGISTRY_OK:
    for _k, _v in _TASK_OMIT.items():
        TASK_OMIT_LANGUAGES.setdefault(_k, _v)

GATE_WARNINGS: list[str] = []   # tier lines (BIG WARN / WARN), printed at the end
GATE_NOTES: list[str] = []      # noise-scale notes, printed with the gate block
LOAD_PROCS: list = []   # live load-client processes, killed on Ctrl+C
TASK_SECTIONS: dict = {}   # task -> (stamp, text) for results.md
GATE_BLOCKERS: list[str] = []   # compiler blockers and incorrect results
GATE_NOT_RUN: list[str] = []    # attempted rows that produced no measurement


# --------------------------------------------------------------------------
# small helpers
# --------------------------------------------------------------------------
def percentile(values: list[float], p: float) -> float:
    if not values:
        return float("nan")
    ordered = sorted(values)
    index = round((p / 100.0) * (len(ordered) - 1))
    return ordered[max(0, min(len(ordered) - 1, index))]


def median(values: list[float]) -> float | None:
    """Conventional median; unlike a best-of measurement this resists outliers."""
    return statistics.median(values) if values else None


def cv_percent(values: list[float]) -> float | None:
    """Sample coefficient of variation, as a percentage of the mean."""
    if len(values) < 2:
        return None
    average = statistics.fmean(values)
    if average == 0:
        return None
    return statistics.stdev(values) / abs(average) * 100.0


def cv_cell(values: list[float]) -> str:
    value = cv_percent(values)
    return f"{value:.1f}" if value is not None else "-"


def first_diagnostic(text: str) -> str:
    lines = text.replace("\r", "").split("\n")
    for line in lines:
        if "error:" in line or "error[" in line or line.startswith("[ERROR] "):
            return line.strip()
    for line in lines:
        if "error" in line or "CP3" in line:
            return line.strip()
    return text.strip().split("\n")[0][:160] if text.strip() else "failed"


# Goose is vendored under benchmarks/custom/runner/goose/ so the suite is self-contained
# (no manual PATH install step). `have("goose")` checks this dir first.
GOOSE_VENDORED: Path = HERE / "goose" / ("goose.exe" if os.name == "nt" else "goose")


def have(tool: str) -> bool:
    if tool == "goose" and GOOSE_VENDORED.exists():
        return True
    return shutil.which(tool) is not None


def up_to_date(output: Path, source: Path) -> bool:
    """True when output exists and is at least as new as its source."""
    return output.exists() and output.stat().st_mtime >= source.stat().st_mtime


def run_command(argv: list[str], cwd: Path | None = None, timeout: float = 300.0,
                env: dict[str, str] | None = None):
    """subprocess.run with a guaranteed-bounded wait: on timeout the child is
    killed and the wait for it is itself bounded, so the suite can never hang."""
    process = subprocess.Popen(
        argv, cwd=cwd, stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True,
        encoding="utf-8", errors="replace", env=env,
    )
    try:
        out, err = process.communicate(timeout=timeout)
        return subprocess.CompletedProcess(argv, process.returncode, out, err)
    except subprocess.TimeoutExpired:
        process.kill()
        try:
            out, err = process.communicate(timeout=15)
        except subprocess.TimeoutExpired:
            out, err = "", ""
        err = (err or "") + f"\n[runner] command timed out after {timeout:g}s and was killed"
        return subprocess.CompletedProcess(argv, -1, out or "", err)


_RUST_TARGET: str | None = None
_RUST_TARGET_READY = False


def rust_target() -> str | None:
    """Optional cargo/rustc `--target` for this machine, or None.

    A Windows rustc host is normally `x86_64-pc-windows-msvc`, whose linker is
    `link.exe` plus the Windows SDK import libraries. Some machines have rustc
    but neither (only MinGW gcc), so use the GNU target when its std is
    installed. Machines with a visible MSVC linker keep the host default. The
    probe runs once per suite process.
    """
    global _RUST_TARGET, _RUST_TARGET_READY
    if _RUST_TARGET_READY:
        return _RUST_TARGET
    _RUST_TARGET_READY = True
    if os.name != "nt":
        return _RUST_TARGET
    try:
        info = run_command(["rustc", "-vV"], timeout=30)
        sysroot = run_command(["rustc", "--print", "sysroot"], timeout=30)
    except OSError:
        return _RUST_TARGET
    host = next((line[6:].strip() for line in (info.stdout or "").splitlines()
                 if line.startswith("host: ")), "")
    gnu_lib = (Path((sysroot.stdout or "").strip()) / "lib" / "rustlib" /
               "x86_64-pc-windows-gnu" / "lib")
    if (host == "x86_64-pc-windows-msvc" and sysroot.returncode == 0
            and gnu_lib.is_dir() and shutil.which("link.exe") is None
            and shutil.which("gcc") is not None):
        _RUST_TARGET = "x86_64-pc-windows-gnu"
    return _RUST_TARGET


def rust_target_args() -> list[str]:
    target = rust_target()
    return ["--target", target] if target else []


def run_measured(argv: list[str], cwd: Path | None = None, timeout: float = 900.0,
                 env: dict[str, str] | None = None):
    """run_command plus wall time plus peak-RSS sampling of the child process.

    Returns (CompletedProcess, wall_ms, peak_bytes_or_None). The peak is the
    kernel-maintained high-water mark on Windows and Linux. A process that
    exits before it can be sampled has no peak measurement.
    `env` is the complete child environment
    (callers merge over os.environ); None means inherit."""
    start = time.perf_counter()
    process = subprocess.Popen(
        argv, cwd=cwd, stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True,
        encoding="utf-8", errors="replace", env=env
    )
    sampler = RssSampler(process.pid)
    sampler.start()
    try:
        out, err = process.communicate(timeout=timeout)
        wall_ms = (time.perf_counter() - start) * 1000.0
        result = subprocess.CompletedProcess(argv, process.returncode, out, err)
    except subprocess.TimeoutExpired:
        process.kill()
        wall_ms = (time.perf_counter() - start) * 1000.0
        try:
            out, err = process.communicate(timeout=15)
        except subprocess.TimeoutExpired:
            out, err = "", ""
        err = (err or "") + f"\n[runner] command timed out after {timeout:g}s and was killed"
        result = subprocess.CompletedProcess(argv, -1, out or "", err or "")
    finally:
        sampler.stop()
        sampler.join(timeout=5)
    return result, wall_ms, sampler.peak


def time_wait_count() -> int | None:
    """Windows only: how many sockets are in TIME_WAIT right now.

    A very high count (thousands) means some earlier tool hammered fresh TCP
    connections and the ephemeral port range is still congested; new
    connections can then fail with WSAEADDRINUSE through no fault of the
    servers. The suite uses persistent keep-alive connections precisely to
    avoid creating that pressure itself, but it cannot undo someone else's.
    """
    if os.name != "nt":
        return None
    try:
        result = run_command(["netstat", "-an"], timeout=60)
    except OSError:
        return None
    if result.returncode != 0:
        return None
    return sum(1 for line in result.stdout.splitlines() if "TIME_WAIT" in line)


def probe_version(argv: list[str]) -> str:
    try:
        result = run_command(argv, timeout=20)
    except (OSError, subprocess.TimeoutExpired):
        return "missing"
    if result.returncode != 0:
        return "error"
    text = (result.stdout or result.stderr).strip().splitlines()
    return text[0] if text else "?"


# --------------------------------------------------------------------------
# peak RSS sampling (Windows and Linux kernel counters)
# --------------------------------------------------------------------------
try:
    import ctypes
    from ctypes import wintypes

    class _ProcessMemoryCounters(ctypes.Structure):
        _fields_ = [
            ("cb", wintypes.DWORD),
            ("PageFaultCount", wintypes.DWORD),
            ("PeakWorkingSetSize", ctypes.c_size_t),
            ("WorkingSetSize", ctypes.c_size_t),
            ("QuotaPeakPagedPoolUsage", ctypes.c_size_t),
            ("QuotaPagedPoolUsage", ctypes.c_size_t),
            ("QuotaPeakNonPagedPoolUsage", ctypes.c_size_t),
            ("QuotaNonPagedPoolUsage", ctypes.c_size_t),
            ("PagefileUsage", ctypes.c_size_t),
            ("PeakPagefileUsage", ctypes.c_size_t),
        ]
except Exception:  # pragma: no cover - non-Windows without wintypes
    _ProcessMemoryCounters = None


def peak_working_set(pid: int) -> int | None:
    """Kernel-maintained peak working set of a live process, or None."""
    if sys.platform == "linux":
        try:
            for line in Path(f"/proc/{pid}/status").read_text().splitlines():
                if line.startswith("VmHWM:"):
                    return int(line.split()[1]) * 1024
        except (OSError, ValueError, UnicodeError):
            pass
        return None
    if os.name != "nt" or _ProcessMemoryCounters is None:
        return None
    try:
        kernel32 = ctypes.windll.kernel32
        psapi = ctypes.windll.psapi
        handle = 0
        for access in (0x1000, 0x0400 | 0x0010):  # QUERY_LIMITED, QUERY|VM_READ
            handle = kernel32.OpenProcess(access, False, pid)
            if handle:
                break
        if not handle:
            return None
        try:
            counters = _ProcessMemoryCounters()
            counters.cb = ctypes.sizeof(_ProcessMemoryCounters)
            if psapi.GetProcessMemoryInfo(handle, ctypes.byref(counters), counters.cb):
                return int(counters.PeakWorkingSetSize)
            return None
        finally:
            kernel32.CloseHandle(handle)
    except Exception:
        return None


class RssSampler(threading.Thread):
    """Samples a live process's peak working set until stopped.

    PeakWorkingSetSize is maintained by the kernel, so the last successful
    sample before exit is the process's true peak; if the process exits before
    the first sample lands, the report says '-'."""

    def __init__(self, pid: int):
        super().__init__(daemon=True)
        self.pid = pid
        self.peak: int | None = None
        self._stopped = threading.Event()

    def run(self):
        interval = 0.002
        while not self._stopped.is_set():
            value = peak_working_set(self.pid)
            if value is not None and (self.peak is None or value > self.peak):
                self.peak = value
            if self._stopped.wait(interval):
                break
            interval = min(interval * 1.5, 0.02)

    def stop(self):
        self._stopped.set()


def stripped_size_kb(binary: Path | None) -> float | None:
    """KiB of the built executable after stripping a COPY where strip applies.

    The binary that runs is never modified. When the toolchain 'strip' is
    missing or rejects the file (some Go builds), the as-built size is
    reported; both cases are honest and the README says which is which."""
    if binary is None or not binary.exists():
        return None
    size = binary.stat().st_size
    strip = shutil.which("strip")
    if strip:
        copy = BUILD / f"stripped-{binary.name}"
        try:
            shutil.copyfile(binary, copy)
            result = run_command([strip, str(copy)], timeout=60)
            if result.returncode == 0 and copy.exists():
                size = copy.stat().st_size
        except OSError:
            pass
        finally:
            try:
                copy.unlink()
            except OSError:
                pass
    return size / 1024.0


# --------------------------------------------------------------------------
# HTTP client bits: one-shot probe (fresh connection) + keep-alive load sessions
# --------------------------------------------------------------------------
def http_get(port: int, path: str = "/healthz", timeout: float = 5.0):
    """One-shot request on a fresh connection; used only for boot probing."""
    start = time.perf_counter()
    conn = http.client.HTTPConnection("127.0.0.1", port, timeout=timeout)
    try:
        conn.request("GET", path)
        response = conn.getresponse()
        body = response.read().decode("utf-8", "replace")
        status = response.status
    finally:
        conn.close()
    return status, body, (time.perf_counter() - start) * 1000.0


class Session:
    """One persistent HTTP/1.1 (keep-alive) connection to a server.

    The load phases use one Session per client: this is how real load
    generators (wrk, ab, hey) drive servers by default, and it avoids the
    Windows client-side pathology where a rapid stream of fresh TCP
    connections exhausts ephemeral ports (WSAEADDRINUSE / WinError 10048)
    while the server is perfectly healthy. A server that closed the
    connection between requests is reconnected to once, transparently.
    """

    def __init__(self, port: int, timeout: float = 5.0):
        self.port = port
        self.timeout = timeout
        self.conn = None

    def close(self):
        if self.conn is not None:
            self.conn.close()
            self.conn = None

    def _connect(self):
        self.conn = http.client.HTTPConnection("127.0.0.1", self.port, timeout=self.timeout)

    def get(self, path: str = "/healthz"):
        """Returns (status, body, round-trip milliseconds)."""
        if self.conn is None:
            self._connect()
        for attempt in (0, 1):
            start = time.perf_counter()
            try:
                self.conn.request("GET", path)
                response = self.conn.getresponse()
                body = response.read().decode("utf-8", "replace")
                return response.status, body, (time.perf_counter() - start) * 1000.0
            except (OSError, http.client.HTTPException):
                self.close()
                if attempt == 1:
                    raise
                self._connect()

    def request_bytes(self, method: str, path: str, body: bytes | None = None,
                      content_type: str | None = None):
        """Returns (status, headers-lowercased, body bytes, round-trip ms)."""
        if self.conn is None:
            self._connect()
        for attempt in (0, 1):
            start = time.perf_counter()
            try:
                headers = {"Content-Type": content_type} if content_type else {}
                self.conn.request(method, path, body=body, headers=headers)
                response = self.conn.getresponse()
                data = response.read()
                hdrs = {k.lower(): v for k, v in response.getheaders()}
                return response.status, hdrs, data, (time.perf_counter() - start) * 1000.0
            except (OSError, http.client.HTTPException):
                self.close()
                if attempt == 1:
                    raise
                self._connect()


def wait_until_ready(port: int, process: subprocess.Popen, started: float,
                     deadline_s: float = 20.0) -> float:
    """Returns boot->ready milliseconds, or -1 if the server never answered."""
    while time.perf_counter() - started < deadline_s:
        if process.poll() is not None:
            return -1.0
        try:
            # An unopened loopback port can use the full timeout on Windows.
            # Poll frequently enough to distinguish fast-starting servers.
            status, _, _ = http_get(port, "/healthz", timeout=0.02)
            if status == 200:
                return (time.perf_counter() - started) * 1000.0
        except (OSError, http.client.HTTPException):
            pass
        time.sleep(0.005)
    return -1.0


# --------------------------------------------------------------------------
# server trials
# --------------------------------------------------------------------------
def newest_mtime(paths: list[Path]) -> float:
    return max((path.stat().st_mtime for path in paths if path.exists()), default=0.0)


def output_current(output: Path, inputs: list[Path]) -> bool:
    return output.exists() and output.stat().st_mtime >= newest_mtime(inputs)


def find_built_exe(root: Path, preferred: str | None = None) -> Path | None:
    """Newest executable under a build tree, preferring a known target name."""
    candidates = [path for path in root.rglob(f"*{EXE}")
                  if path.is_file() and path.stat().st_size > 0]
    if preferred:
        named = [path for path in candidates if path.stem == preferred]
        if not named:
            return None
        candidates = named
    return max(candidates, key=lambda path: path.stat().st_mtime, default=None)


def java_classpath() -> str:
    jars = sorted(JAVA_DEPS.glob("*.jar"))
    return os.pathsep.join(str(jar) for jar in jars)


def python_server_executable() -> Path:
    """The FastAPI venv interpreter when the setup script has been run."""
    candidates = [
        DEPS / "python" / "Scripts" / "python.exe",
        DEPS / "python" / "bin" / "python",
    ]
    for candidate in candidates:
        if candidate.exists():
            return candidate
    return Path(sys.executable)


def prepare_server_entry(language: str, task: str, port: int,
                         row: dict) -> tuple[bool, list[str], str, str]:
    """Build and return (ok, argv, variant, note) for a non-cp3 server row."""
    base = _find_task_dir(task) if _REGISTRY_OK else (CASES / task)
    stem = task
    note = ""

    if language == "cpp":
        cpp_dir = base / "cpp"
        cmake_file = cpp_dir / "CMakeLists.txt"
        drogon_source = cpp_dir / "drogon_main.cpp"
        if cmake_file.exists() and drogon_source.exists() and DROGON_PREFIX.exists():
            build_dir = BUILD / f"{stem}-cpp-drogon"
            target = f"{stem}-drogon"
            output = find_built_exe(build_dir, target)
            inputs = [cmake_file, drogon_source]
            if output is None or not output_current(output, inputs):
                start = time.perf_counter()
                toolchain = VCPKG_ROOT / "scripts" / "buildsystems" / "vcpkg.cmake"
                configure = [
                    "cmake", "-S", str(cpp_dir), "-B", str(build_dir),
                    "-G", "Visual Studio 18 2026", "-A", "x64",
                    "-DCMAKE_BUILD_TYPE=Release",
                    f"-DCMAKE_PREFIX_PATH={DROGON_PREFIX}",
                ]
                if toolchain.exists():
                    configure.append(f"-DCMAKE_TOOLCHAIN_FILE={toolchain}")
                result = run_command(configure, timeout=600)
                if result.returncode != 0:
                    note = f"Drogon configure failed: {first_diagnostic(result.stderr or result.stdout)}"
                else:
                    result = run_command(
                        ["cmake", "--build", str(build_dir), "--config", "Release"],
                        timeout=1200)
                    if result.returncode != 0:
                        note = f"Drogon build failed: {first_diagnostic(result.stderr or result.stdout)}"
                row["build_ms"] = (time.perf_counter() - start) * 1000.0
                output = find_built_exe(build_dir, target)
            else:
                note = "build: cached"
            if output is not None and not note.startswith("Drogon"):
                row["binary_kb"] = stripped_size_kb(output)
                return True, [str(output), str(port)], "Drogon (MSVC, best C++ HTTP)", note
            note = (note + "; " if note else "") + "falling back to raw sockets"
        # Dependency-free fallback: keep the benchmark runnable even when the
        # Drogon/vcpkg toolchain is not present.
        output = BUILD / f"{stem}-cpp{EXE}"
        source = cpp_dir / "main.cpp"
        if not output_current(output, [source]):
            start = time.perf_counter()
            argv = ["g++", "-std=c++20", "-O2", "-o", str(output), str(source)]
            if os.name == "nt":
                argv.append("-lws2_32")
            result = run_command(argv)
            row["build_ms"] = (time.perf_counter() - start) * 1000.0
            if result.returncode != 0:
                return False, [], "", f"build failed: {first_diagnostic(result.stderr or result.stdout)}"
        else:
            note = "build: cached"
        row["binary_kb"] = stripped_size_kb(output)
        return True, [str(output), str(port)], "raw sockets (Drogon unavailable)", note

    if language == "rust":
        rust_dir = base / "rust"
        cargo_file = rust_dir / "Cargo.toml"
        source = rust_dir / "src" / "main.rs"
        if not source.exists():
            source = rust_dir / "main.rs"
        if cargo_file.exists():
            binary_name = SERVER_RUST_BIN[task]
            target = rust_target()
            target_dir = (rust_dir / "target" / target if target
                          else rust_dir / "target")
            output = target_dir / "release" / f"{binary_name}{EXE}"
            inputs = [cargo_file, source, rust_dir / "Cargo.lock"]
            if not output_current(output, inputs):
                start = time.perf_counter()
                argv = ["cargo", "build", "--release", *rust_target_args()]
                result = run_command(argv, cwd=rust_dir, timeout=900)
                row["build_ms"] = (time.perf_counter() - start) * 1000.0
                if result.returncode != 0:
                    return False, [], "", f"build failed: {first_diagnostic(result.stderr or result.stdout)}"
            else:
                note = "build: cached"
            row["binary_kb"] = stripped_size_kb(output)
            return True, [str(output), str(port)], "Axum + Tokio (best Rust HTTP)", note
        output = BUILD / f"{stem}-rust{EXE}"
        if not output_current(output, [source]):
            start = time.perf_counter()
            result = run_command(["rustc", "-O", *rust_target_args(),
                                  "-o", str(output), str(source)])
            row["build_ms"] = (time.perf_counter() - start) * 1000.0
            if result.returncode != 0:
                return False, [], "", f"build failed: {first_diagnostic(result.stderr or result.stdout)}"
        else:
            note = "build: cached"
        row["binary_kb"] = stripped_size_kb(output)
        return True, [str(output), str(port)], "std::net (Axum unavailable)", note

    if language == "go":
        go_dir = base / "go"
        output = BUILD / f"{stem}-go{EXE}"
        source = go_dir / "main.go"
        inputs = [source, go_dir / "go.mod", go_dir / "go.sum"]
        if not output_current(output, inputs):
            start = time.perf_counter()
            if (go_dir / "go.mod").exists():
                argv = ["go", "build", "-o", str(output), "."]
                cwd = go_dir
            else:
                argv = ["go", "build", "-o", str(output), str(source)]
                cwd = None
            result = run_command(argv, cwd=cwd, timeout=600)
            row["build_ms"] = (time.perf_counter() - start) * 1000.0
            if result.returncode != 0:
                return False, [], "", f"build failed: {first_diagnostic(result.stderr or result.stdout)}"
        else:
            note = "build: cached"
        row["binary_kb"] = stripped_size_kb(output)
        return True, [str(output), str(port)], "Gin (best Go HTTP)", note

    if language == "java":
        # Prefer Spring Boot (java-spring/) when present; Undertow fallback.
        spring_dir = base / "java-spring"
        spring_jar = spring_dir / "target" / f"{stem}-spring.jar"
        pom = spring_dir / "pom.xml"
        if pom.is_file():
            javac = shutil.which("javac")
            if not javac:
                return False, [], "", "not runnable yet: Spring Boot requires a JDK with javac on PATH"
            java_root = Path(javac).resolve().parent.parent
            java = java_root / "bin" / ("java.exe" if os.name == "nt" else "java")
            inputs = [pom, *(file for file in (spring_dir / "src").rglob("*") if file.is_file())]
            if not output_current(spring_jar, inputs) or not is_spring_boot_jar(spring_jar):
                start = time.perf_counter()
                try:
                    maven = maven_command(DEPS)
                except (OSError, ValueError) as exc:
                    return False, [], "", f"not runnable yet: Spring Boot requires Maven ({exc})"
                argv = [maven, "-q", f"-Dmaven.repo.local={DEPS / 'maven-repository'}",
                        "-DskipTests", "clean", "package"]
                env = {**os.environ, "JAVA_HOME": str(java_root)}
                result = run_command(argv, cwd=spring_dir, timeout=1200, env=env)
                row["build_ms"] = (time.perf_counter() - start) * 1000.0
                if result.returncode != 0:
                    return False, [], "", f"build failed: Spring Boot: {first_diagnostic(result.stderr or result.stdout)}"
                if not is_spring_boot_jar(spring_jar):
                    return False, [], "", f"build failed: Spring Boot JAR '{spring_jar.name}' was not created"
            else:
                note = "build: cached"
            row["binary_kb"] = stripped_size_kb(spring_jar)
            return (True, [str(java), "-jar", str(spring_jar), f"--server.port={port}"],
                    "Spring Boot (Tomcat, best Java HTTP)", note)
        source = base / "java" / "Main.java"
        outdir = BUILD / f"{stem}-java-server"
        class_file = outdir / "Main.class"
        if not JAVA_DEPS.is_dir() or not any(JAVA_DEPS.glob("*.jar")):
            return False, [], "", "Java server deps missing: run benchmarks/custom/runner/setup-java-undertow.ps1"
        cp = java_classpath()
        if not output_current(class_file, [source, *JAVA_DEPS.glob("*.jar")]):
            start = time.perf_counter()
            outdir.mkdir(parents=True, exist_ok=True)
            result = run_command(["javac", "-cp", cp, "-d", str(outdir), str(source)], timeout=300)
            row["build_ms"] = (time.perf_counter() - start) * 1000.0
            if result.returncode != 0:
                return False, [], "", f"build failed: {first_diagnostic(result.stderr or result.stdout)}"
        else:
            note = "build: cached"
        row["binary_kb"] = stripped_size_kb(class_file)
        return True, ["java", "-cp", os.pathsep.join([str(outdir), cp]), "Main", str(port)], (
            "Undertow (best Java HTTP)"), note

    if language == "dotnet":
        csproj = base / "dotnet" / f"{stem}.csproj"
        if not csproj.exists():
            return False, [], "", "dotnet entry missing"
        dll = base / "dotnet" / "bin" / "Release" / "net8.0" / f"{stem}.dll"
        if not dll.exists():
            start = time.perf_counter()
            result = run_command(["dotnet", "publish", "-c", "Release", "-o", str(base / "dotnet" / "publish")],
                                 cwd=base / "dotnet", timeout=900)
            row["build_ms"] = (time.perf_counter() - start) * 1000.0
            if result.returncode != 0:
                return False, [], "", f"dotnet publish failed: {first_diagnostic(result.stderr or result.stdout)}"
            dll = base / "dotnet" / "publish" / f"{stem}.dll"
        row["binary_kb"] = stripped_size_kb(dll) if dll.exists() else None
        return True, ["dotnet", str(dll), str(port)], "ASP.NET Core (Kestrel)", note

    if language == "goose":
        return False, [], "", "goose server not supported (compute only)"

    if language == "js":
        express = base / "js" / "express" / "server.mjs"
        if express.exists() and (base / "js" / "express" / "node_modules").is_dir():
            return True, ["node", str(express), str(port)], "Express (installed)", ""
        return True, ["node", str(base / "js" / "main.mjs"), str(port)], (
            "node:cluster" if task.endswith("-multi") else "node:http (zero-dep)"), ""

    if language == "js-fastify":
        fastify = base / "js" / "fastify" / "server.mjs"
        if not fastify.is_file():
            return False, [], "", "Fastify server entry missing"
        if not (fastify.parent / "node_modules" / "fastify" / "package.json").is_file():
            npm = shutil.which("npm.cmd" if os.name == "nt" else "npm")
            if npm is None:
                return False, [], "", "Fastify install requires npm"
            installed = run_command([npm, "ci", "--no-audit", "--no-fund"],
                                    cwd=fastify.parent, timeout=180)
            if installed.returncode != 0:
                return False, [], "", f"Fastify install failed: {first_diagnostic(installed.stderr)}"
        return True, ["node", str(fastify), str(port)], "Fastify (installed)", ""

    if language == "python":
        fastapi = base / "python" / "fastapi" / "main.py"
        python = python_server_executable()
        if fastapi.exists() and python != Path(sys.executable):
            return True, [str(python), str(fastapi), str(port)], (
                "FastAPI + Uvicorn (workers)" if task.endswith("-multi")
                else "FastAPI + Uvicorn"), ""
        return True, [sys.executable, str(base / "python" / "main.py"), str(port)], (
            "multiprocessing (shared socket)" if task.endswith("-multi")
            else "http.server (threaded; FastAPI venv missing)"), ""

    raise ValueError(language)


def install_cp3_release_package(entry: Path, name: str, version: str,
                                sha256: str) -> None:
    """Ensure a benchmark project uses the intended published package."""
    state = entry / ".cp3"
    manifest = state / "packages" / name / "package.json"
    lock = state / "lock.json"
    if manifest.is_file() and lock.is_file():
        packages = json.loads(lock.read_text(encoding="utf-8")).get("packages", {})
        installed = packages.get(name, {})
        if (installed.get("version") == version
                and installed.get("integrity") == f"sha256:{sha256}"):
            return

    filename = f"{name}.cp3pak"
    url = (f"https://github.com/Krishnesh-Mishra/{name}-cp3/"
           f"releases/download/v{version}/{filename}")
    downloads = state / "benchmark-packages" / f"{name}-{version}"
    downloads.mkdir(parents=True, exist_ok=True)
    archive = downloads / filename
    with tempfile.TemporaryDirectory(dir=downloads) as directory:
        downloaded = Path(directory) / filename
        with urllib.request.urlopen(url, timeout=60) as response, downloaded.open("wb") as handle:
            shutil.copyfileobj(response, handle)
        if hashlib.sha256(downloaded.read_bytes()).hexdigest() != sha256:
            raise ValueError(f"{filename} v{version}: checksum mismatch")
        downloaded.replace(archive)
    result = run_command([str(CP3C), "install", str(archive), "--json"],
                         cwd=entry, timeout=180)
    if result.returncode:
        raise ValueError(first_diagnostic(result.stderr or result.stdout))


def try_cp3_build(entry: Path) -> tuple[bool, str]:
    """Build a cp3 entry. Returns (ok, diagnostic-or-exe-path)."""
    # Keep the generated C++ and the runtime it calls inspectable for every
    # benchmark build: .cp3/build/_runtime/ is a show-only mirror created
    # once; it does not change the measured executable.
    result = run_command([str(CP3C), "build", "src/index.cp3", "--show-runtime"],
                         cwd=entry)
    if result.returncode != 0:
        # A fresh `cp3c --show-runtime` mirror can fail in several ways
        # (copy conflicts, duplicate include roots surfacing as C++ overload
        # errors in the mirrored headers). The mirror is show-only and does
        # not affect the measured executable, so retry WITHOUT it rather
        # than drop the row; report the plain build's diagnostic if that
        # also fails. Compiler bug family; remove this fallback once cp3c
        # de-duplicates include roots in the mirror.
        GATE_NOTES.append(
            f"note: {entry.parent.name}: `cp3c build --show-runtime` failed; "
            "measured with a plain build")
        result = run_command([str(CP3C), "build", "src/index.cp3"], cwd=entry)
        if result.returncode != 0:
            return False, first_diagnostic(result.stderr or result.stdout)
    executable = entry / ".cp3" / "out" / f"index{EXE}"
    if executable.is_file():
        return True, str(executable)
    return False, f"build succeeded but {executable} was not found"


def run_interruptible(run) -> int:
    """Let finally blocks finish after the first console interrupt."""
    report = not os.environ.get("BENCH_RUN_ID")
    signals = [signal.SIGINT]
    if os.name == "nt":
        signals.append(signal.SIGBREAK)
    previous = {sig: signal.getsignal(sig) for sig in signals}

    def interrupt(_signum, _frame):
        for sig in signals:
            signal.signal(sig, signal.SIG_IGN)
        if report:
            print("[runner] Shutting down. Waiting for benchmark cleanup...", flush=True)
        raise KeyboardInterrupt

    try:
        for sig in signals:
            signal.signal(sig, interrupt)
        return run()
    except KeyboardInterrupt:
        if report:
            print("[runner] Benchmark cancelled.", flush=True)
        return 130
    finally:
        for sig, handler in previous.items():
            signal.signal(sig, handler)


def find_k6() -> str | None:
    """Resolve the explicit override, PATH, or a repository-local installation."""
    name = "k6.exe" if os.name == "nt" else "k6"
    configured = os.environ.get("K6_PATH") or shutil.which(name)
    local = ROOT / "build" / "tools" / "k6" / name
    return configured or (str(local) if local.is_file() else None)


@contextmanager
def finish_docker_start():
    """Finish a Docker start request before unwinding to container cleanup."""
    signals = [signal.SIGINT]
    if os.name == "nt":
        signals.append(signal.SIGBREAK)
    previous = {sig: signal.getsignal(sig) for sig in signals}
    pending = None

    def defer(signum, _frame):
        nonlocal pending
        pending = signum

    try:
        for sig in signals:
            signal.signal(sig, defer)
        yield
    finally:
        for sig, handler in previous.items():
            signal.signal(sig, handler)
        if pending is not None:
            handler = previous[pending]
            if callable(handler):
                handler(pending, None)
            else:
                raise KeyboardInterrupt


def remove_benchmark_container(docker: str, name: str) -> None:
    """Stop and remove an owned container and its anonymous volumes."""
    print(f"docker: stopping {name}", file=sys.stderr, flush=True)
    try:
        subprocess.run([docker, "stop", "-t", "5", name],
                       capture_output=True, text=True, timeout=15)
    except (OSError, subprocess.TimeoutExpired) as exc:
        print(f"docker: stopping {name} failed: {exc}", file=sys.stderr, flush=True)
    try:
        removed = subprocess.run([docker, "rm", "-f", "-v", name],
                                 capture_output=True, text=True, timeout=30)
        if removed.returncode == 0:
            print(f"docker: removed {name}", file=sys.stderr, flush=True)
        elif "No such container" not in removed.stderr:
            print(f"docker: removing {name} failed: {removed.stderr.strip()}",
                  file=sys.stderr, flush=True)
    except (OSError, subprocess.TimeoutExpired) as exc:
        print(f"docker: removing {name} failed: {exc}", file=sys.stderr, flush=True)


def kill_process_tree(process: subprocess.Popen) -> None:
    """Stop a server process and any children it started (cluster/multiprocessing)."""
    if process.poll() is not None:
        return
    if os.name == "nt":
        subprocess.run(["taskkill", "/F", "/T", "/PID", str(process.pid)],
                       capture_output=True)
    else:
        try:
            os.killpg(os.getpgid(process.pid), signal.SIGKILL)
        except OSError:
            process.kill()
    try:
        process.wait(timeout=15)
    except subprocess.TimeoutExpired:
        process.kill()


def run_multi_client_load(port: int, seconds: float, concurrency: int,
                          clients: int, path: str = "/healthz",
                          client: str = "raw", method: str = "GET",
                          body: bytes = b"") -> tuple[int, int, list[str]]:
    """Drive the server from several separate client OS processes.

    Each process owns `concurrency` keep-alive connections and runs for the
    same fixed window, starting at a shared epoch time. `client` is "raw" (the
    multicore row) or "http" (the single-core row's established http.client
    probe). Returns (ok, err, failure_notes); the caller divides ok by
    `seconds`.
    """
    script = HERE / "server_load.py"
    start_at = time.time() + 0.8
    procs: list[subprocess.Popen] = []
    for _ in range(max(1, clients)):
        procs.append(subprocess.Popen(
            [sys.executable, str(script), "--port", str(port),
             "--seconds", f"{seconds:g}", "--concurrency", str(concurrency),
             "--start-at", f"{start_at:.6f}", "--path", path,
             "--client", client, "--method", method,
             "--body", body.decode("ascii")],
            stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True))
    LOAD_PROCS[:] = procs
    ok = err = 0
    failures: list[str] = []
    deadline = start_at + seconds + 60.0
    for process in procs:
        try:
            out, error_text = process.communicate(
                timeout=max(1.0, deadline - time.time()))
        except subprocess.TimeoutExpired:
            kill_process_tree(process)
            out, error_text = "", "[runner] load process timed out and was killed"
        payload = None
        for line in reversed((out or "").strip().splitlines()):
            try:
                payload = json.loads(line)
                break
            except json.JSONDecodeError:
                continue
        if payload is None:
            failures.append(first_diagnostic(error_text or out or "load process failed"))
            continue
        ok += int(payload.get("ok", 0))
        err += int(payload.get("err", 0))
    return ok, err, failures


def prepare_new_server_entry(language: str, task: str, port: int,
                             row: dict) -> tuple[bool, list[str], str, str]:
    """Build a stdlib-only entry for the new server tasks.

    Returns (ok, argv, variant, note) like prepare_server_entry. The entries
    are single-file programs in the compute layout (cpp/main.cpp,
    rust/main.rs, go/main.go, java/Main.java, js/main.mjs, python/main.py,
    goose/main.goose), each taking the port as argv[1].
    """
    base = _find_task_dir(task) if _REGISTRY_OK else (CASES / task)

    def build(output: Path, inputs: list[Path], argv: list[str],
              cwd: Path | None = None, timeout: int = 600) -> tuple[bool, str]:
        if output_current(output, inputs):
            return True, "build: cached"
        start = time.perf_counter()
        result = run_command(argv, cwd=cwd, timeout=timeout)
        row["build_ms"] = (time.perf_counter() - start) * 1000.0
        if result.returncode != 0:
            return False, f"build failed: {first_diagnostic(result.stderr or result.stdout)}"
        return True, ""

    if language == "cpp":
        source = base / "cpp" / "main.cpp"
        output = BUILD / f"{task}-cpp{EXE}"
        argv = ["g++", "-std=c++20", "-O2", "-o", str(output), str(source)]
        if os.name == "nt":
            argv.append("-lws2_32")
        ok, note = build(output, [source], argv)
        if not ok:
            return False, [], "", note
        row["binary_kb"] = stripped_size_kb(output)
        return True, [str(output), str(port)], "raw sockets (stdlib)", note
    if language == "rust":
        source = base / "rust" / "main.rs"
        output = BUILD / f"{task}-rust{EXE}"
        ok, note = build(output, [source],
                         ["rustc", "-O", *rust_target_args(), "-o", str(output), str(source)])
        if not ok:
            return False, [], "", note
        row["binary_kb"] = stripped_size_kb(output)
        return True, [str(output), str(port)], "std::net (stdlib)", note
    if language == "go":
        go_dir = base / "go"
        source = go_dir / "main.go"
        output = BUILD / f"{task}-go{EXE}"
        inputs = [source, go_dir / "go.mod", go_dir / "go.sum"]
        if (go_dir / "go.mod").exists():
            ok, note = build(output, inputs, ["go", "build", "-o", str(output), "."], cwd=go_dir)
        else:
            ok, note = build(output, inputs, ["go", "build", "-o", str(output), str(source)])
        if not ok:
            return False, [], "", note
        row["binary_kb"] = stripped_size_kb(output)
        return True, [str(output), str(port)], "net/http (stdlib)", note
    if language == "java":
        source = base / "java" / "Main.java"
        outdir = BUILD / f"{task}-java-server"
        class_file = outdir / "Main.class"
        if output_current(class_file, [source]):
            note = "build: cached"
        else:
            start = time.perf_counter()
            outdir.mkdir(parents=True, exist_ok=True)
            result = run_command(["javac", "-d", str(outdir), str(source)], timeout=300)
            row["build_ms"] = (time.perf_counter() - start) * 1000.0
            if result.returncode != 0:
                return False, [], "", f"build failed: {first_diagnostic(result.stderr or result.stdout)}"
            note = ""
        row["binary_kb"] = stripped_size_kb(class_file)
        return True, ["java", "-cp", str(outdir), "Main", str(port)], "JDK HttpServer (stdlib)", note
    if language == "js":
        return True, ["node", str(base / "js" / "main.mjs"), str(port)], "node:http (stdlib)", ""
    if language == "python":
        return True, [sys.executable, str(base / "python" / "main.py"), str(port)], "http.server (stdlib)", ""
    if language == "goose":
        source = base / "goose" / "main.goose"
        output = BUILD / f"{task}-goose{EXE}"
        ok, note = build(output, [source],
                         [str(GOOSE_VENDORED), "build", "-o", str(output), str(source)])
        if not ok:
            return False, [], "", note
        row["binary_kb"] = stripped_size_kb(output)
        return True, [str(output), str(port)], "goose stdlib (attempt)", note
    raise ValueError(language)


def prepare_server_trial(language: str, task: str) -> tuple[dict, list[str]]:
    base = _find_task_dir(task) if _REGISTRY_OK else (CASES / task)
    row: dict = {"language": language, "variant": "", "build_ms": None,
                 "boot_ms": None, "p50": None, "p95": None, "rps": None,
                 "requests": 0, "errors": 0, "peak_rss_mb": None,
                 "binary_kb": None, "note": "", "latencies": []}
    port = SERVER_PORTS[task][language]

    if language == "cp3":
        entry = base / "cp3"
        start = time.perf_counter()
        ok, detail = try_cp3_build(entry)
        row["build_ms"] = (time.perf_counter() - start) * 1000.0
        if not ok:
            row["note"] = f"not runnable yet: {detail}"
            if "CP3002" in detail:
                GATE_BLOCKERS.append(f"CP3002 BLOCKER {task}: {detail}")
            return row, []
        argv, variant = [detail, str(port)], f"std/network, os.cpus() loops" \
            if task.endswith("-multi") else "std/network (spec)"
        row["variant"] = variant
        row["binary_kb"] = stripped_size_kb(Path(detail))
    else:
        preparer = prepare_new_server_entry if task in NEW_SERVER_TASKS else prepare_server_entry
        ok, argv, variant, detail = preparer(language, task, port, row)
        row["variant"] = variant
        row["note"] = detail
        if not ok:
            return row, []
    return row, argv


# --------------------------------------------------------------------------
# new stdlib server tasks: contract probes and task-specific load phases
# --------------------------------------------------------------------------
NEW_SERVER_ENDPOINTS = {
    "json-post-route": ("POST", "/echo", b'{"name":"ada","score":41,"ok":true}'),
    "large-response": ("GET", "/big", b""),
    "static-files": ("GET", "/static/hello.txt", b""),
    "keepalive-connections": ("GET", "/healthz", b""),
}


def _fold_bytes(data: bytes) -> int:
    total = 0
    for value in data:
        total = (total * 31 + value) % 65521
    return total


def _ws_accept(key: str) -> str:
    digest = hashlib.sha1(
        (key + "258EAFA5-E914-47DA-95CA-C5AB0DC85B11").encode("ascii")).digest()
    return base64.b64encode(digest).decode("ascii")


def _ws_send(sock: socket.socket, opcode: int, payload: bytes) -> None:
    header = bytes([0x80 | opcode])
    n = len(payload)
    if n < 126:
        header += bytes([0x80 | n])
    elif n <= 0xFFFF:
        header += bytes([0x80 | 126]) + n.to_bytes(2, "big")
    else:
        header += bytes([0x80 | 127]) + n.to_bytes(8, "big")
    mask = b"\x01\x02\x03\x04"
    masked = bytes(b ^ mask[i % 4] for i, b in enumerate(payload))
    sock.sendall(header + mask + masked)


def _ws_read_exact(sock: socket.socket, buf: bytearray, n: int) -> bytes:
    while len(buf) < n:
        chunk = sock.recv(65536)
        if not chunk:
            raise ConnectionError("server closed websocket")
        buf.extend(chunk)
    out = bytes(buf[:n])
    del buf[:n]
    return out


def _ws_read_one(sock: socket.socket, buf: bytearray) -> tuple[bool, int, bytes]:
    head = _ws_read_exact(sock, buf, 2)
    fin = bool(head[0] & 0x80)
    opcode = head[0] & 0x0F
    masked = head[1] & 0x80
    length = head[1] & 0x7F
    if length == 126:
        length = int.from_bytes(_ws_read_exact(sock, buf, 2), "big")
    elif length == 127:
        length = int.from_bytes(_ws_read_exact(sock, buf, 8), "big")
    mask = _ws_read_exact(sock, buf, 4) if masked else None
    payload = bytearray(_ws_read_exact(sock, buf, length)) if length else bytearray()
    if mask is not None:
        for i in range(length):
            payload[i] ^= mask[i % 4]
    return fin, opcode, bytes(payload)


def _ws_read_message(sock: socket.socket, buf: bytearray) -> tuple[int, bytes]:
    fin, opcode, data = _ws_read_one(sock, buf)
    if opcode == 0x9 or opcode == 0x8:
        return opcode, data
    while not fin:
        fin, _, more = _ws_read_one(sock, buf)
        data += more
    return opcode, data


def _ws_connect(port: int):
    key = "dGhlIHNhbXBsZSBub25jZQ=="
    sock = socket.create_connection(("127.0.0.1", port), timeout=10.0)
    sock.settimeout(10.0)
    request = (
        "GET /ws HTTP/1.1\r\n"
        "Host: 127.0.0.1\r\n"
        "Upgrade: websocket\r\n"
        "Connection: Upgrade\r\n"
        f"Sec-WebSocket-Key: {key}\r\n"
        "Sec-WebSocket-Version: 13\r\n"
        "\r\n"
    ).encode("ascii")
    sock.sendall(request)
    buf = bytearray()
    while b"\r\n\r\n" not in buf:
        chunk = sock.recv(65536)
        if not chunk:
            raise ConnectionError("server closed during handshake")
        buf.extend(chunk)
    head_end = buf.index(b"\r\n\r\n")
    head = bytes(buf[:head_end]).decode("latin1")
    del buf[:head_end + 4]
    lines = head.split("\r\n")
    status = int(lines[0].split()[1]) if len(lines[0].split()) > 1 else 0
    headers = {}
    for line in lines[1:]:
        name, _, value = line.partition(":")
        headers[name.strip().lower()] = value.strip()
    return sock, buf, status, headers, key


def ws_probe(port: int) -> tuple[int, str]:
    """Handshake + one text/binary/ping/close exchange. Returns (errors, detail)."""
    fails: list[str] = []
    try:
        sock, buf, status, headers, key = _ws_connect(port)
    except (OSError, ConnectionError, ValueError) as exc:
        return 1, f"ws connect failed: {exc}"
    try:
        if status != 101:
            fails.append(f"ws handshake status {status} != 101")
            return len(fails), "; ".join(fails)
        if headers.get("sec-websocket-accept") != _ws_accept(key):
            fails.append("ws accept key mismatch")
        exchanges = [
            (0x1, b"hello", 0x1, b"hello", "text echo"),
            (0x2, bytes(range(256)), 0x2, bytes(range(256)), "binary echo"),
            (0x9, b"hi", 0xA, b"hi", "ping->pong"),
        ]
        for opcode, payload, want_op, want_data, label in exchanges:
            _ws_send(sock, opcode, payload)
            got_op, got_data = _ws_read_message(sock, buf)
            if got_op != want_op or got_data != want_data:
                fails.append(f"{label} mismatch (opcode {got_op}, {len(got_data)} bytes)")
        _ws_send(sock, 0x8, b"")
        got_op, _ = _ws_read_message(sock, buf)
        if got_op != 0x8:
            fails.append(f"close reply opcode {got_op} != 8")
    except (OSError, ConnectionError, ValueError) as exc:
        fails.append(f"ws exchange failed: {exc}")
    finally:
        try:
            sock.close()
        except OSError:
            pass
    return len(fails), "; ".join(fails[:4])


def websocket_load_phase(port: int, seconds: float):
    """Echo round-trips on one connection for `seconds`; latencies capped."""
    latencies: list[float] = []
    ok = err = 0
    start = time.perf_counter()
    try:
        sock, buf, status, _headers, _key = _ws_connect(port)
    except (OSError, ConnectionError, ValueError):
        return 0, 1, [], time.perf_counter() - start
    if status != 101:
        sock.close()
        return 0, 1, [], time.perf_counter() - start
    deadline = start + seconds
    i = 0
    try:
        while time.perf_counter() < deadline:
            payload = f"msg{i}".encode("ascii")
            t0 = time.perf_counter()
            _ws_send(sock, 0x1, payload)
            opcode, data = _ws_read_message(sock, buf)
            ms = (time.perf_counter() - t0) * 1000.0
            if opcode == 0x1 and data == payload:
                ok += 1
                if len(latencies) < 5000:
                    latencies.append(ms)
            else:
                err += 1
                break
            i += 1
        try:
            _ws_send(sock, 0x8, b"")
        except OSError:
            pass
    except (OSError, ConnectionError, ValueError):
        err += 1
    finally:
        try:
            sock.close()
        except OSError:
            pass
    return ok, err, latencies, time.perf_counter() - start


def server_contract_probe(task: str, port: int) -> tuple[int, str]:
    """Task-specific correctness checks beyond GET /healthz (new server tasks)."""
    fails: list[str] = []

    def expect(label: str, status: int, body: bytes, want_status: int,
               want_body: bytes | None = None, headers: dict | None = None,
               want_cl: str | None = None) -> None:
        if status != want_status:
            fails.append(f"{label}: status {status} != {want_status}")
            return
        if want_body is not None and body != want_body:
            fails.append(f"{label}: body mismatch ({len(body)} bytes, want {len(want_body)})")
        if want_cl is not None and (headers or {}).get("content-length") != want_cl:
            fails.append(f"{label}: Content-Length {(headers or {}).get('content-length')!r} != {want_cl!r}")

    session = Session(port, timeout=10.0)
    try:
        status, _h, body, _ms = session.request_bytes("GET", "/healthz")
        expect("healthz", status, body, 200, b"ok")
        if task == "json-post-route":
            cases = [
                (b'{"name":"ada","score":41,"ok":true}', 200, b'{"name":"ada","score":42,"ok":true}'),
                (b'{"name":"bo","score":-5,"ok":false}', 200, b'{"name":"bo","score":-4,"ok":false}'),
                (b"{}", 400, b"bad request"),
            ]
            for payload, want_status, want_body in cases:
                status, _h, body, _ms = session.request_bytes(
                    "POST", "/echo", payload, "application/json")
                expect(f"echo {payload[:24]!r}", status, body, want_status, want_body)
            status, _h, body, _ms = session.request_bytes("GET", "/nope")
            expect("nope", status, body, 404, b"not found")
        elif task == "large-response":
            status, headers, body, _ms = session.request_bytes("GET", "/big")
            expect("big", status, body, 200, None, headers, "1048576")
            if status == 200 and (len(body) != 1048576 or _fold_bytes(body) != 18807):
                fails.append(f"big: len/fold mismatch (len={len(body)}, fold={_fold_bytes(body)})")
            status, _h, body, _ms = session.request_bytes("GET", "/nope")
            expect("nope", status, body, 404, b"not found")
        elif task == "static-files":
            status, headers, body, _ms = session.request_bytes("GET", "/static/hello.txt")
            expect("hello.txt", status, body, 200, b"hello from static\n", headers, "18")
            status, headers, body, _ms = session.request_bytes("GET", "/static/data.bin")
            expect("data.bin", status, body, 200, None, headers, "65536")
            if status == 200 and (len(body) != 65536 or _fold_bytes(body) != 59621):
                fails.append(f"data.bin: len/fold mismatch (len={len(body)}, fold={_fold_bytes(body)})")
            status, _h, body, _ms = session.request_bytes("GET", "/static/../hello.txt")
            expect("traversal", status, body, 404, b"not found")
            status, _h, body, _ms = session.request_bytes("POST", "/static/hello.txt", b"")
            expect("post-static", status, body, 404, b"not found")
        elif task == "keepalive-connections":
            status, _h, body, _ms = session.request_bytes("GET", "/count")
            try:
                count_now = int(body.decode("ascii").strip())
                if count_now < 1:
                    fails.append(f"count: {count_now} < 1")
            except ValueError:
                fails.append(f"count: unparseable body {body[:24]!r}")
            if status != 200:
                fails.append(f"count: status {status} != 200")
            status, _h, body, _ms = session.request_bytes("POST", "/healthz", b"")
            expect("post-healthz", status, body, 404, b"not found")
            status, _h, body, _ms = session.request_bytes("GET", "/nope")
            expect("nope", status, body, 404, b"not found")
        elif task == "latency-rss":
            status, _h, body, _ms = session.request_bytes("GET", "/")
            expect("root", status, body, 200, b"health-server ok")
            status, _h, body, _ms = session.request_bytes("POST", "/healthz", b"")
            expect("post-healthz", status, body, 404, b"not found")
            status, _h, body, _ms = session.request_bytes("GET", "/nope")
            expect("nope", status, body, 404, b"not found")
        elif task == "websocket-echo":
            status, _h, body, _ms = session.request_bytes("GET", "/nope")
            expect("nope", status, body, 404, b"not found")
            ws_errors, ws_detail = ws_probe(port)
            if ws_errors:
                fails.append(f"ws: {ws_detail}")
    except (OSError, http.client.HTTPException, ValueError) as exc:
        fails.append(f"probe connection failed: {exc}")
    finally:
        session.close()
    return len(fails), "; ".join(fails[:4])


def keepalive_load(port: int, count: int = 10000):
    """Open `count` simultaneous keep-alive connections, sample /count while
    all are open, then read the first response on each. Returns
    (ok, err, max_count_observed, elapsed_seconds, note).

    `elapsed_seconds` covers the open+probe+read phase only. Before opening,
    if the Windows TIME_WAIT count is congested (>= 2000), wait bounded (30s,
    polling time_wait_count()) for ephemeral ports to drain: earlier
    languages' 10k-connection phases leave ~10k client sockets in TIME_WAIT
    for 120s, so opening immediately can fail with WSAEADDRINUSE (10048)
    through no fault of the server under test. On timeout, proceed anyway
    (partial results) and say so in `note`.

    If opening fails partway (OSError from create_connection/sendall), the
    already-opened sockets are still probed and read and counted; the
    never-opened remainder counts in `err` and is reported separately in
    `note` ("" when everything opened)."""
    socks: list[socket.socket] = []
    ok = err = 0
    max_count = 0
    open_failure: OSError | None = None
    notes: list[str] = []

    # Bounded TIME_WAIT drain wait (Windows only; time_wait_count() is None
    # elsewhere). The wait itself is harness setup, not load, so the timer
    # starts after it.
    tw = time_wait_count()
    if tw is not None and tw >= 2000:
        wait_start = time.perf_counter()
        first_tw = tw
        while tw is not None and tw >= 2000 and time.perf_counter() - wait_start < 30.0:
            time.sleep(2.0)
            tw = time_wait_count()
        waited_s = time.perf_counter() - wait_start
        drained = tw is not None and tw < 2000
        msg = (f"waited for TIME_WAIT drain before opening {count} conns: "
               f"{first_tw} -> {tw} in {waited_s:.1f}s"
               + ("" if drained else " (bounded wait exhausted; proceeding anyway)"))
        print(f"[runner] keepalive_load: {msg}", flush=True)
        notes.append(msg)

    start = time.perf_counter()
    try:
        for _ in range(count):
            sock: socket.socket | None = None
            try:
                sock = socket.create_connection(("127.0.0.1", port), timeout=15.0)
                sock.settimeout(20.0)
                sock.sendall(b"GET /healthz HTTP/1.1\r\nHost: 127.0.0.1\r\n"
                             b"Connection: keep-alive\r\n\r\n")
            except OSError as exc:
                # Partial open: stop opening (remaining attempts would each
                # risk a long timeout against an exhausted port pool), but
                # keep and read back the sockets already opened below.
                if open_failure is None:
                    open_failure = exc
                if sock is not None:
                    try:
                        sock.close()
                    except OSError:
                        pass
                break
            socks.append(sock)
        try:
            status, body, _ms = http_get(port, "/count", timeout=15.0)
            if status == 200:
                max_count = int(body.strip())
        except (OSError, http.client.HTTPException, ValueError):
            pass
        for sock in socks:
            try:
                stream = sock.makefile("rb")
                status_line = stream.readline().decode("latin1")
                headers = {}
                while True:
                    line = stream.readline()
                    if line in (b"\r\n", b"\n", b""):
                        break
                    name, _, value = line.decode("latin1").partition(":")
                    headers[name.strip().lower()] = value.strip()
                data = stream.read(int(headers.get("content-length", "0")))
                if " 200 " in status_line and data == b"ok":
                    ok += 1
                else:
                    err += 1
            except (OSError, ValueError):
                err += 1
    finally:
        for sock in socks:
            try:
                sock.close()
            except OSError:
                pass
    unopened = max(0, count - len(socks))
    err += unopened
    if unopened:
        notes.append(f"open failures: {unopened} ({open_failure!r})")
    return ok, err, max_count, time.perf_counter() - start, "; ".join(notes)


def _process_memory_mb(pid: int):
    """(working_set_mb, peak_working_set_mb) via psapi on Windows, else None."""
    if os.name != "nt":
        return None
    try:
        import ctypes

        class PMC(ctypes.Structure):
            _fields_ = [("cb", ctypes.c_ulong), ("PageFaultCount", ctypes.c_ulong),
                        ("PeakWorkingSetSize", ctypes.c_size_t),
                        ("WorkingSetSize", ctypes.c_size_t),
                        ("QuotaPeakPagedPoolUsage", ctypes.c_size_t),
                        ("QuotaPagedPoolUsage", ctypes.c_size_t),
                        ("QuotaPeakNonPagedPoolUsage", ctypes.c_size_t),
                        ("QuotaNonPagedPoolUsage", ctypes.c_size_t),
                        ("PagefileUsage", ctypes.c_size_t),
                        ("PeakPagefileUsage", ctypes.c_size_t)]

        kernel32 = ctypes.windll.kernel32
        psapi = ctypes.windll.psapi
        handle = kernel32.OpenProcess(0x1000, False, pid)
        if not handle:
            return None
        try:
            counters = PMC()
            counters.cb = ctypes.sizeof(PMC)
            if not psapi.GetProcessMemoryInfo(handle, ctypes.byref(counters), counters.cb):
                return None
            return (counters.WorkingSetSize / 1048576.0,
                    counters.PeakWorkingSetSize / 1048576.0)
        finally:
            kernel32.CloseHandle(handle)
    except (OSError, AttributeError):
        return None


def latency_soak(port: int, pid: int, seconds: float = 120.0, conns: int = 8,
                 warmup_per: int = 200):
    """Sustained-load soak: `conns` keep-alive workers loop GET /healthz for
    `seconds` after per-connection warmup, recording latencies; a sampler
    thread records working set every 5 s. Returns the trial fragment."""
    latencies: list[float] = []
    counts = {"ok": 0, "err": 0}
    lock = threading.Lock()
    samples: list[tuple[float, float, float]] = []
    stop = threading.Event()
    started = time.perf_counter()

    def sampler() -> None:
        while not stop.is_set():
            values = _process_memory_mb(pid)
            if values is not None:
                samples.append((time.perf_counter() - started, values[0], values[1]))
            stop.wait(5.0)

    barrier = threading.Barrier(conns + 1)
    begin = threading.Event()
    deadline: list[float] = [0.0]

    def worker() -> None:
        session = Session(port, timeout=30.0)
        try:
            for _ in range(warmup_per):
                try:
                    session.get("/healthz")
                except (OSError, http.client.HTTPException):
                    pass
            barrier.wait()
            begin.wait()
            local_ok = local_err = 0
            while time.perf_counter() < deadline[0]:
                try:
                    status, _body, ms = session.get("/healthz")
                    latencies.append(ms)
                    if status == 200:
                        local_ok += 1
                    else:
                        local_err += 1
                except (OSError, http.client.HTTPException):
                    local_err += 1
            with lock:
                counts["ok"] += local_ok
                counts["err"] += local_err
        finally:
            session.close()

    sampler_thread = threading.Thread(target=sampler, daemon=True)
    sampler_thread.start()
    threads = [threading.Thread(target=worker) for _ in range(conns)]
    for thread in threads:
        thread.start()
    barrier.wait()
    deadline[0] = time.perf_counter() + seconds
    begin.set()
    for thread in threads:
        thread.join(timeout=seconds + 180)
    stop.set()
    sampler_thread.join(timeout=10)
    final = _process_memory_mb(pid)
    if final is not None:
        samples.append((time.perf_counter() - started, final[0], final[1]))
    steady = [mb for (elapsed, mb, _pk) in samples if elapsed >= 30.0] or [mb for (_t, mb, _p) in samples]
    rss_start = samples[0][1] if samples else None
    rss_end = samples[-1][1] if samples else None
    rss_peak = max((pk for (_t, _m, pk) in samples), default=None)
    if final is not None:
        rss_peak = max(rss_peak or 0.0, final[1])
    return {
        "seconds": seconds,
        "latencies": latencies,
        "p50": median(latencies) if latencies else None,
        "p95": percentile(latencies, 95) if latencies else None,
        "p99": percentile(latencies, 99) if latencies else None,
        "p999": percentile(latencies, 99.9) if latencies else None,
        "requests": counts["ok"],
        "errors": counts["err"],
        "rps": counts["ok"] / seconds if seconds > 0 else float("nan"),
        "rss_start_mb": rss_start,
        "rss_median_mb": median(steady) if steady else None,
        "rss_peak_mb": rss_peak,
        "rss_end_mb": rss_end,
        "rss_growth_mb": (rss_end - rss_start) if (rss_start is not None and rss_end is not None) else None,
    }


def run_server_trial(language: str, task: str, latency_count: int, warmup: int,
                     seconds: float, concurrency: int, prepared: dict, argv: list[str],
                     clients: int = 4, single_clients: int = 2) -> dict:
    base = _find_task_dir(task) if _REGISTRY_OK else (CASES / task)
    port = SERVER_PORTS[task][language]
    row = dict(prepared)
    log_path = BUILD / f"{task}-{language}.log"
    with open(log_path, "wb") as log:
        started = time.perf_counter()
        process = subprocess.Popen(
            argv, stdout=log, stderr=subprocess.STDOUT, cwd=base,
            start_new_session=(os.name != "nt"))
        sampler = RssSampler(process.pid)
        sampler.start()
        try:
            boot_ms = wait_until_ready(port, process, started)
            if boot_ms < 0:
                row["note"] = f"never became ready (exit={process.poll()})"
                return row
            row["boot_ms"] = boot_ms

            probe_errors = 0
            probe_detail = ""
            if task in NEW_SERVER_TASKS:
                probe_errors, probe_detail = server_contract_probe(task, port)

            session = Session(port)
            for _ in range(warmup):
                try:
                    session.get("/healthz")
                except (OSError, http.client.HTTPException):
                    pass

            if task == "latency-rss":
                session.close()
                frag = latency_soak(port, process.pid)
                latencies = frag.pop("latencies")
                row["latencies"] = latencies
                row.update(frag)
                row["errors"] = probe_errors + frag["errors"]

                def _num(value, fmt="{:.3f}"):
                    return fmt.format(value) if value is not None else "-"

                details = (f"probe errors={probe_errors} ({probe_detail}); soak {frag.get('seconds', 120):g}s x 8 conns, "
                           f"p99={_num(frag.get('p99'))}ms p99.9={_num(frag.get('p999'))}ms, "
                           f"rss start={_num(frag.get('rss_start_mb'), '{:.1f}')} "
                           f"median={_num(frag.get('rss_median_mb'), '{:.1f}')} "
                           f"peak={_num(frag.get('rss_peak_mb'), '{:.1f}')} "
                           f"end={_num(frag.get('rss_end_mb'), '{:.1f}')} "
                           f"growth={_num(frag.get('rss_growth_mb'), '{:.1f}')} MB")
                row["note"] = f"{row['note']}, {details}" if row["note"] else details
            elif task == "websocket-echo":
                session.close()
                ws_ok, ws_err, ws_lat, _ws_elapsed = websocket_load_phase(port, seconds)
                row["latencies"] = ws_lat
                row["p50"] = median(ws_lat) if ws_lat else None
                row["p95"] = percentile(ws_lat, 95) if ws_lat else None
                row["requests"] = ws_ok
                row["errors"] = probe_errors + ws_err
                row["rps"] = ws_ok / seconds if seconds > 0 else float("nan")
                details = (f"probe errors={probe_errors} ({probe_detail}); ws echo load {seconds:g}s, "
                           f"{len(ws_lat)} latency echoes")
                row["note"] = f"{row['note']}, {details}" if row["note"] else details
            else:
                method, path, body = NEW_SERVER_ENDPOINTS.get(task, ("GET", "/healthz", b""))
                lat_count = min(latency_count, 30) if task == "large-response" else latency_count
                latencies = []
                errors = 0
                for _ in range(lat_count):
                    try:
                        if task in NEW_SERVER_TASKS:
                            status, _h, _data, ms = session.request_bytes(
                                method, path, body or None,
                                "application/json" if body else None)
                        else:
                            status, _, ms = session.get("/healthz")
                        if status != 200:
                            errors += 1
                        latencies.append(ms)
                    except (OSError, http.client.HTTPException):
                        errors += 1
                session.close()
                row["latencies"] = latencies
                row["p50"] = median(latencies)
                row["p95"] = percentile(latencies, 95)

                if task == "keepalive-connections":
                    k_ok, k_err, k_max, k_elapsed, k_note = keepalive_load(port, 10000)
                    row["requests"] = k_ok
                    row["errors"] = probe_errors + errors + k_err
                    row["rps"] = k_ok / k_elapsed if k_elapsed > 0 else float("nan")
                    details = (f"probe errors={probe_errors} ({probe_detail}); warmup {warmup}, "
                               f"{len(latencies)} latency reqs, keepalive 10000 conns "
                               f"maxCount={k_max} in {k_elapsed:.1f}s")
                    if k_note:
                        details += f"; {k_note}"
                    row["note"] = f"{row['note']}, {details}" if row["note"] else details
                else:
                    if task.endswith("-multi"):
                        load_clients = clients
                        load_client = "raw"
                    else:
                        load_clients = single_clients
                        load_client = "http"
                    load_ok, load_err, failures = run_multi_client_load(
                        port, seconds, concurrency, load_clients, path=path,
                        client=load_client, method=method, body=body)
                    row["requests"] = load_ok
                    row["errors"] = probe_errors + errors + load_err
                    row["rps"] = load_ok / seconds if seconds > 0 else float("nan")
                    details = (f"warmup {warmup}, {len(latencies)} latency reqs, "
                               f"{load_clients} client procs x {concurrency} conns x "
                               f"{seconds:g}s ({load_client})")
                    if probe_errors:
                        details = f"probe errors={probe_errors} ({probe_detail}); " + details
                    if failures:
                        details += f", load failures: {'; '.join(failures[:2])}"
                    row["note"] = f"{row['note']}, {details}" if row["note"] else details
        finally:
            sampler.stop()
            sampler.join(timeout=5)
            if sampler.peak is not None:
                row["peak_rss_mb"] = sampler.peak / 1048576.0
            # Only ever the process tree this script started.
            kill_process_tree(process)
    return row


def run_server_repeated(language: str, task: str, reps: int, latency_count: int,
                        warmup: int, seconds: float, concurrency: int,
                        clients: int = 4, single_clients: int = 2) -> dict:
    """Run independent server processes and combine their measured trials.

    Boot and throughput use medians across trials. Latency percentiles are
    calculated over the pooled latency requests from every successful trial,
    which uses all samples instead of averaging percentiles. A failed attempt
    remains visible in the attempt/error counts rather than disappearing.
    """
    prepared, argv = prepare_server_trial(language, task)
    if not argv:
        return {**prepared, "attempts": 0, "successful_runs": 0}

    trials: list[dict] = []
    for _ in range(reps):
        trial = run_server_trial(
            language, task, latency_count, warmup, seconds, concurrency, prepared, argv,
            clients=clients, single_clients=single_clients)
        trials.append(trial)

    # Preserve the last diagnostic when nothing ran; otherwise use the first
    # successful trial as the template for static fields such as the variant.
    # A partial-open trial (keepalive_load could not open every socket,
    # e.g. ephemeral-port exhaustion) has a boot time and an rps, but its
    # rps counts only the connections that opened over a shorter elapsed
    # window, so it must not enter the median as a good run.
    good = [trial for trial in trials
            if trial["boot_ms"] is not None and trial["rps"] is not None
            and "open failures:" not in trial.get("note", "")]
    row = dict(good[0] if good else trials[-1])
    row["attempts"] = len(trials)
    row["successful_runs"] = len(good)
    row["runs_boot_ms"] = [trial["boot_ms"] for trial in good]
    row["runs_rps"] = [trial["rps"] for trial in good]
    row["requests"] = sum(trial["requests"] for trial in trials)
    row["errors"] = sum(trial["errors"] for trial in trials)
    row["latencies"] = [value for trial in good for value in trial["latencies"]]

    if good:
        row["boot_ms"] = median(row["runs_boot_ms"])
        row["rps"] = median(row["runs_rps"])
        row["p50"] = median(row["latencies"])
        row["p95"] = percentile(row["latencies"], 95)
        rss_values = [trial["peak_rss_mb"] for trial in good
                      if trial["peak_rss_mb"] is not None]
        row["peak_rss_mb"] = median(rss_values)
        detail = next((trial["note"] for trial in reversed(good)
                       if "warmup " in trial["note"]), "")
        prefix = detail.split(", warmup ", 1)[0] if ", warmup " in detail else ""
        run_detail = "warmup " + detail.split(", warmup ", 1)[1] if ", warmup " in detail else detail
        row["note"] = (f"{prefix}, " if prefix else "") + run_detail
        if len(good) != len(trials):
            failure = next((trial["note"] for trial in trials
                            if trial["boot_ms"] is None
                            or "open failures:" in trial.get("note", "")),
                           "trial failed")
            row["note"] += f"; {len(trials) - len(good)} failed attempt(s): {failure}"
    return row


def repeat_http_trials(reps: int, run_trial) -> list[dict]:
    """Run independent HTTP trials and summarize each route separately."""
    by_variant: dict[str, list[dict]] = {}
    for index in range(reps):
        if reps > 1:
            print(f"trial: {index + 1}/{reps}", file=sys.stderr, flush=True)
        for row in run_trial():
            by_variant.setdefault(row["variant"], []).append(row)

    summary = []
    for trials in by_variant.values():
        measured = [row for row in trials if row["rps"] is not None]
        row = dict(measured[0] if measured else trials[-1])
        row.pop("latencies", None)
        row["build_ms"] = trials[0]["build_ms"]
        row["attempts"] = sum(trial["attempts"] for trial in trials)
        row["successful_runs"] = len(measured)
        row["requests"] = sum(trial["requests"] for trial in trials)
        row["errors"] = sum(trial["errors"] for trial in trials)
        row["runs_boot_ms"] = [trial["boot_ms"] for trial in trials if trial["boot_ms"] is not None]
        row["runs_rps"] = [trial["rps"] for trial in measured]
        latencies = [value for trial in trials for value in trial.get("latencies", [])]
        row["boot_ms"] = median(row["runs_boot_ms"])
        row["rps"] = median(row["runs_rps"])
        row["p50"] = median(latencies)
        row["p95"] = percentile(latencies, 95) if latencies else None
        row["peak_rss_mb"] = median([trial["peak_rss_mb"] for trial in trials
                                     if trial["peak_rss_mb"] is not None])
        failures = [trial["note"] for trial in trials if not trial["successful_runs"]]
        row["note"] = "; ".join(dict.fromkeys(filter(None, [row["note"], *failures])))
        summary.append(row)
    return summary


# --------------------------------------------------------------------------
# compute trials
# --------------------------------------------------------------------------
def compute_build_spec(language: str, task: str) -> tuple[list[str], Path, Path] | None:
    """(build argv, output binary, source file), or None when there is no build step."""
    base = _find_task_dir(task) if _REGISTRY_OK else (CASES / task)
    if language == "cpp":
        output = BUILD / f"{task}-cpp{EXE}"
        return (["g++", "-std=c++20", "-O3", "-o", str(output), str(base / "cpp" / "main.cpp")],
                output, base / "cpp" / "main.cpp")
    if language == "rust":
        output = BUILD / f"{task}-rust{EXE}"
        return (
        ["rustc", "-C", "opt-level=3", *rust_target_args(),
         "-o", str(output), str(base / "rust" / "main.rs")],
        output,
        base / "rust" / "main.rs",)

    if language == "go":
        output = BUILD / f"{task}-go{EXE}"
        return (["go", "build", "-o", str(output), str(base / "go" / "main.go")],
                output, base / "go" / "main.go")
    if language == "java":
        output = BUILD / f"{task}-java" / "Main.class"
        source = base / "java" / "Main.java"
        outdir = output.parent
        outdir.mkdir(parents=True, exist_ok=True)
        return (["javac", "-d", str(outdir), str(source)], output, source)
    if language == "goose":
        output = BUILD / f"{task}-goose{EXE}"
        source = base / "goose" / "main.goose"
        return ([str(GOOSE_VENDORED), "build", "-o", str(output), str(source)], output, source)
    if language == "dotnet":
        output = BUILD / f"{task}-dotnet" / "app.dll"
        return None
    return None


def compute_run_argv(language: str, task: str, extra: tuple[str, ...] = ()) -> list[str]:
    base = _find_task_dir(task) if _REGISTRY_OK else (CASES / task)
    if language == "cpp":
        return [str(BUILD / f"{task}-cpp{EXE}"), *extra]
    if language == "rust":
        return [str(BUILD / f"{task}-rust{EXE}"), *extra]
    if language == "go":
        return [str(BUILD / f"{task}-go{EXE}"), *extra]
    if language == "js":
        return ["node", str(base / "js" / "main.mjs"), *extra]
    if language == "python":
        return [sys.executable, str(base / "python" / "main.py"), *extra]
    if language == "java":
        return ["java", "-cp", str(BUILD / f"{task}-java"), "Main", *extra]
    if language == "goose":
        return [str(BUILD / f"{task}-goose{EXE}"), *extra]
    raise ValueError(language)


def prepare_cp3_churn_variant(entry: Path, iterations: int) -> Path:
    """Build cp3's string-churn entry at a non-default scale.

    The cp3 entry keeps the workload size as a compile-time constant. This
    writes a copy of the entry under .cache/build with ONLY that constant
    substituted (the same workload, one pinned number changed) and returns the
    generated entry directory. The committed source is untouched and is used
    directly at the default scale."""
    source_path = entry / "src" / "index.cp3"
    text = source_path.read_text(encoding="utf-8")
    pattern = re.compile(r"const ITERATIONS = \d+;")
    if not pattern.search(text):
        raise SystemExit(f"[runner] cannot find the ITERATIONS constant in {source_path}")
    replaced = pattern.sub(f"const ITERATIONS = {iterations};", text, count=1)
    target = BUILD / "string-churn-cp3-variant"
    (target / "src").mkdir(parents=True, exist_ok=True)
    (target / "src" / "index.cp3").write_text(replaced, encoding="utf-8")
    package = entry / "package.json"
    if package.exists():
        shutil.copyfile(package, target / "package.json")
    return target


_DEV_RELOAD_SOURCE_REL = {
    "cp3": "src/index.cp3",
    "cpp": "main.cpp",
    "go": "main.go",
    "rust": "main.rs",
    "js": "main.mjs",
    "python": "main.py",
    "java": "Main.java",
}

# Per-task overrides for the file the trial flips. giant-repo-dev-reload's
# flip target is the deep leaf module (src/lib/base/b0) that carries the
# string, so the edit exercises the whole import chain (cp3 rebuild, JS ESM
# parse, Python import) instead of just the entry. The committed fixture is
# src/-rooted: src/index (entry) with src/lib/{base,mid,app} beneath it; the
# Rust fixture keeps the crate layout (src/{base,mid,app}).
_DEV_RELOAD_SOURCE_REL_BY_TASK = {
    "giant-repo-dev-reload": {
        "cp3": "src/lib/base/b0.cp3",
        "cpp": "src/lib/base/b0.hpp",
        "rust": "src/base/b0.rs",
        "go": "src/lib/base/b0.go",
        "js": "src/lib/base/b0.mjs",
        "python": "src/lib/base/b0.py",
        "java": "src/lib/base/B0.java",
    },
}

# The runnable entry per language per task. The trial always reruns the
# ENTRY (the thing that prints) - never the file it edits. Only dev-reload's
# entry is its edit target (single-file benchmark); giant-repo-dev-reload
# edits a deep leaf module instead.
_DEV_RELOAD_ENTRY_REL_BY_TASK = {
    "giant-repo-dev-reload": {
        "cp3": "src/index.cp3",
        "cpp": "src/main.cpp",
        "rust": "src/main.rs",
        "go": "src/main.go",
        "js": "src/index.mjs",
        "python": "src/index.py",
        "java": "src/Main.java",
    },
}


def run_dev_reload_trial(language: str, task: str, reps: int,
                         cp3c: Path) -> dict:
    """Measure one edit -> build -> rerun cycle per language (dev-reload).

    Each iteration flips the `Hello, world!` / `Hi, world!` string in a scratch
    copy of the committed source, then times the whole cycle (edit -> build
    -> run -> exit) as the user feels it in a dev loop (`cp3 run`, an
    incremental Rust/C++ rebuild, `go run`, plain `node`/`python`).

    The scratch copy under .cache/build/dev-reload/<lang> is what compiles,
    so the committed source is never modified and stale caches cannot pass
    output validation."""
    base = _find_task_dir(task) if _REGISTRY_OK else (CASES / task)
    row: dict = {"language": language, "build_ms": None, "runs_ms": [],
                 "output": None, "note": "", "peak_rss_mb": None,
                 "binary_kb": None}
    scratch = BUILD / task / language
    if scratch.exists():
        shutil.rmtree(scratch)
    shutil.copytree(base / language, scratch,
                    ignore=shutil.ignore_patterns(".cp3", "bin", "obj"))
    task_overrides = _DEV_RELOAD_SOURCE_REL_BY_TASK.get(task, {})
    relpath = task_overrides.get(language) or _DEV_RELOAD_SOURCE_REL.get(language)
    if relpath is None:
        row["note"] = f"no dev-reload path for {language}"
        return row
    # The trial reruns the module graph's runnable entry. On single-file
    # tasks the flipped file IS that entry (classic dev-reload); on
    # giant-repo-dev-reload the flip target is a deep leaf module and the
    # entry is separate - running the flipped leaf directly prints nothing.
    entry_overrides = _DEV_RELOAD_ENTRY_REL_BY_TASK.get(task, {})
    entry_rel = entry_overrides.get(language)
    if entry_rel is None:
        if task_overrides.get(language):
            row["note"] = f"no entry override for {language} (task {task})"
            return row
        entry_rel = relpath  # single-file task: the flip target is the entry
    entry_path = scratch / entry_rel
    source_path = scratch / relpath
    original = source_path.read_text(encoding="utf-8")
    if "Hello, world!" not in original:
        row["note"] = "source does not contain the 'Hello, world!' anchor"
        source_path.write_text(original, encoding="utf-8")
        return row
    variant = original.replace("Hello, world!", "Hi, world!")
    build_exe = BUILD / f"dev-reload-{language}{EXE}"
    edit_times = []
    try:
        for edit in range(reps):
            # Even edits use the committed source, odd edits use the variant.
            write_variant = original if edit % 2 == 0 else variant
            source_path.write_text(write_variant, encoding="utf-8")
            expected = "Hello, world!" if edit % 2 == 0 else "Hi, world!"
            start = time.perf_counter()
            if language == "cp3":
                result = run_command([str(cp3c), "run", entry_rel], cwd=scratch)
            elif language == "cpp":
                result = run_command(["g++", "-std=c++20", "-O3", "-o",
                                      str(build_exe), str(entry_path)])
                if result.returncode != 0:
                    row["note"] = f"build failed: {first_diagnostic(result.stderr or result.stdout)}"
                    return row
                result = run_command([str(build_exe)])
            elif language == "rust":
                result = run_command(["rustc", "-C", "opt-level=3", *rust_target_args(),
                                      "-o", str(build_exe), str(entry_path)])
                if result.returncode != 0:
                    row["note"] = f"build failed: {first_diagnostic(result.stderr or result.stdout)}"
                    return row
                result = run_command([str(build_exe)])
            elif language == "go":
                # The module root is the scratch copy (classic dev-reload is
                # a lone main.go with no go.mod; giant-repo-dev-reload has
                # go.mod there and imports its own src/lib/... packages, so
                # module resolution must happen with the module root as cwd).
                result = run_command(["go", "build", "-o",
                                      str(build_exe), str(entry_path)],
                                     cwd=scratch)
                if result.returncode != 0:
                    row["note"] = f"build failed: {first_diagnostic(result.stderr or result.stdout)}"
                    return row
                result = run_command([str(build_exe)])
            elif language == "java":
                outdir = BUILD / f"dev-reload-{language}"
                outdir.mkdir(parents=True, exist_ok=True)
                java_sources = list((scratch).rglob("*.java"))
                result = run_command(["javac", "-d", str(outdir),
                                      *[str(p) for p in java_sources]])
                if result.returncode != 0:
                    row["note"] = f"build failed: {first_diagnostic(result.stderr or result.stdout)}"
                    return row
                result = run_command(["java", "-cp", str(outdir), "Main"])
            elif language == "js":
                result = run_command(["node", str(entry_path)])
            elif language == "python":
                result = run_command([sys.executable, str(entry_path)])
            else:
                row["note"] = f"no dev-reload path for {language}"
                return row
            wall = (time.perf_counter() - start) * 1000.0
            out = (result.stdout or "").strip()
            if result.returncode != 0:
                row["note"] = f"run failed: {first_diagnostic(result.stderr or result.stdout)}"
                return row
            if out != expected:
                row["output_error"] = f"edit {edit + 1}: output {out!r}; expected {expected!r}"
                return row
            edit_times.append(wall)
            if edit % 2 == 0:
                row["output"] = out
    finally:
        source_path.write_text(original, encoding="utf-8")
    row["runs_ms"] = edit_times
    if edit_times:
        row["build_ms"] = edit_times[0]
    return row


def run_compute_trial(language: str, task: str, reps: int, cp3c: Path,
                      extra: tuple[str, ...] = (), cp3_entry: Path | None = None,
                      expected: str | None = None) -> dict:
    base = _find_task_dir(task) if _REGISTRY_OK else (CASES / task)
    row: dict = {"language": language, "build_ms": None, "runs_ms": [],
                 "output": None, "note": "", "peak_rss_mb": None, "binary_kb": None}

    if language == "cp3":
        entry = cp3_entry if cp3_entry is not None else (base / "cp3")
        start = time.perf_counter()
        ok, detail = try_cp3_build(entry)
        row["build_ms"] = (time.perf_counter() - start) * 1000.0
        if not ok:
            row["note"] = f"not runnable yet: {detail}"
            if "CP3002" in detail:
                GATE_BLOCKERS.append(f"CP3002 BLOCKER {task}: {detail}")
            return row
        argv = [detail]
        row["binary_kb"] = stripped_size_kb(Path(detail))
    else:
        build = compute_build_spec(language, task)
        if build is not None:
            build_argv, output, source = build
            if up_to_date(output, source):
                row["note"] = "build: cached"
            else:
                start = time.perf_counter()
                result = run_command(build_argv)
                row["build_ms"] = (time.perf_counter() - start) * 1000.0
                if result.returncode != 0:
                    row["note"] = f"build failed: {first_diagnostic(result.stderr or result.stdout)}"
                    return row
            row["binary_kb"] = stripped_size_kb(output)
        argv = compute_run_argv(language, task, extra)

    if task in ARRAY_SORT_TASKS:
        # Give freshly linked and cached binaries the same first launch, even
        # when --reps 1 is selected. Each measured sample still spawns a process.
        warmup = run_command(argv, timeout=900)
        if warmup.returncode != 0:
            row["note"] = f"run failed: {first_diagnostic(warmup.stderr or warmup.stdout)}"
            return row

    for sample in range(reps):
        child_env = None
        if task == "env-injection":
            child_env = os.environ.copy()
            child_env[ENV_INJECTION_VARIABLE] = ENV_INJECTION_VALUE
        result, wall_ms, peak = run_measured(argv, timeout=900, env=child_env)
        if result.returncode != 0:
            row["note"] = f"run failed: {first_diagnostic(result.stderr or result.stdout)}"
            row["runs_ms"].clear()
            return row
        out = (result.stdout or "").strip()
        oracle = expected if expected is not None else row["output"]
        if oracle is not None and out != oracle:
            row["output_error"] = f"run {sample + 1}: output {out!r}; expected {oracle!r}"
            row["runs_ms"].clear()
            return row
        row["runs_ms"].append(wall_ms)
        row["output"] = out
        if peak is not None:
            row["peak_rss_mb"] = max(row["peak_rss_mb"] or 0.0, peak / 1048576.0)
    return row


# --------------------------------------------------------------------------
# gate + ratio bookkeeping (no printing here)
# --------------------------------------------------------------------------
def median_ms_of(rows: list[dict], language: str) -> float | None:
    row = next((r for r in rows if r["language"] == language), None)
    if row is None or not row["runs_ms"]:
        return None
    return median(row["runs_ms"])


def gate_row(task: str, cp3_value: float | None,
             references: dict[str, float | None], unit: str) -> None:
    """Fill the tiered performance gate for one runnable task row (D67).

    Values are milliseconds (unit "ms") or requests per second (unit "rps").
    Ratios are time ratios, lower is better for cp3. BIG WARN when cp3 is over
    1.20x cpp/rust or slower than any of go/js/python at all; WARN when cp3 is
    over 1.10x cpp/rust but under the big tier. Compute rows whose reference
    median is under NOISE_FLOOR_MS are noted "noise-scale, ratio not gated"
    instead of tiered, so spawn jitter cannot flap the gate."""
    if cp3_value is None:
        return
    for language in GATE_REFERENCES:
        reference = references.get(language)
        if not reference:
            continue
        ratio = reference / cp3_value if unit == "rps" else cp3_value / reference
        if unit == "ms" and reference < NOISE_FLOOR_MS:
            if ratio > GATE_SCRIPT:
                GATE_NOTES.append(
                    f"note: {task}: cp3 {cp3_value:.1f} ms vs {language} "
                    f"{reference:.1f} ms is noise-scale, ratio not gated")
            continue
        if unit == "ms":
            subject = (f"cp3 {cp3_value:.0f} ms is {ratio:.2f}x {language} "
                       f"({reference:.0f} ms)")
        else:
            subject = (f"cp3 {cp3_value:.0f} req/s is {ratio:.2f}x slower than "
                       f"{language} ({reference:.0f} req/s)")
        if task in MULTICORE_TASKS and language == "cpp":
            # User directive 2026-10-19: cp3 ships TBB, so parallel rows must
            # beat the cpp comparator outright. Ties and losses both warn.
            if ratio > GATE_MULTI:
                tier = ("BIG WARN (fix this)" if ratio > GATE_BIG_NATIVE
                        else "WARN")
                GATE_WARNINGS.append(
                    f"{tier} multi-core {task}: {subject}; multi-core rows must "
                    f"be faster than cpp (target < {GATE_MULTI:.2f}x)")
            continue
        if language in NATIVE_REFERENCES:
            if ratio > GATE_BIG_NATIVE:
                GATE_WARNINGS.append(
                    f"BIG WARN (fix this): {task}: {subject}, tripwire {GATE_BIG_NATIVE:.2f}x")
            elif ratio > GATE_WARN_NATIVE:
                GATE_WARNINGS.append(
                    f"WARN {task}: {subject}, watch {GATE_WARN_NATIVE:.2f}x")
        elif ratio > GATE_SCRIPT:
            GATE_WARNINGS.append(
                f"BIG WARN (fix this): {task}: {subject}, tripwire {GATE_SCRIPT:.2f}x")


def register_gate(task: str, cp3_value: float | None, cpp_value: float | None,
                  rust_value: float | None, go_value: float | None = None,
                  js_value: float | None = None,
                  python_value: float | None = None,
                  java_value: float | None = None) -> None:
    """Fill the tiered performance gate for one compute row (D67)."""
    gate_row(task, cp3_value, {"cpp": cpp_value, "rust": rust_value,
                               "go": go_value, "js": js_value,
                               "python": python_value, "java": java_value}, unit="ms")


def cp3_comparison(value: float | None, cp3_value: float | None,
                   higher_is_better: bool = False) -> str:
    """Describe a row's speed relative to cp3 in unambiguous words.

    For elapsed time, row / cp3 > 1 means the row is slower. For throughput,
    cp3 / row > 1 means the row is slower. Values below parity are inverted so
    the displayed multiplier is always at least 1x and labelled "faster".
    """
    if value is None or cp3_value is None or value <= 0 or cp3_value <= 0:
        return "-"
    ratio = cp3_value / value if higher_is_better else value / cp3_value
    if math.isclose(ratio, 1.0, rel_tol=0.0, abs_tol=0.0005):
        return "1.00x"
    if ratio > 1.0:
        return f"{ratio:.2f}x slower"
    return f"{1.0 / ratio:.2f}x faster"


def rss_cell(row: dict) -> str:
    return f"{row['peak_rss_mb']:.1f}" if row["peak_rss_mb"] is not None else "-"


def binary_cell(row: dict) -> str:
    return f"{row['binary_kb']:.0f}" if row["binary_kb"] is not None else "-"


# --------------------------------------------------------------------------
# terminal UI -- presentation only. Nothing in this section starts a process,
# takes a measurement, or changes a number; it only decides how rows look.
#
#   * colour + unicode are auto-detected (tty, encoding); NO_COLOR disables
#     colour, FORCE_COLOR forces it; piped output degrades to plain text
#   * the --results file always receives plain text (escape codes stripped)
#   * tables shrink to the terminal width: the speed bar is dropped first,
#     then long cells are ellipsised and their full text is printed below
# --------------------------------------------------------------------------
ANSI_RE = re.compile(r"\x1b\[[0-9;?]*[A-Za-z]")


class _Ui:
    """Terminal capabilities, decided once by ui_setup()."""
    color = False        # emit ANSI styling
    unicode = False      # box-drawing / block glyphs (else ASCII)
    live = False         # in-place progress line (needs a colour tty)
    width = 120          # terminal columns
    wrap = 120           # wrap width for prose lines
    out = None           # the real terminal stream (never the results tee)
    live_dirty = False   # a live line is currently on screen
    show_runs = False    # print every raw repetition when --show-runs is used


UI = _Ui()

SGR = {
    "bold": "1",
    "dim": "38;5;245",
    "red": "38;5;203",
    "green": "38;5;114",
    "yellow": "38;5;221",
    "blue": "38;5;75",
    "magenta": "38;5;213",
    "cyan": "38;5;80",
    "orange": "38;5;208",
    "white": "38;5;255",
}
LANG_STYLE = {
    "cpp": "blue", "rust": "orange", "go": "cyan",
    "js": "yellow", "js-fastify": "yellow", "python": "green",
    "java": "red", "java-spring": "red", "dotnet": "blue",
    "cp3": "magenta", "goose": "cyan",
}

GLYPH_UNI = {
    "h": "─", "thin": "┈", "tl": "╭", "tr": "╮", "bl": "╰", "br": "╯", "v": "│",
    "title": "◆", "run": "▶", "ok": "✓", "bad": "✗", "warn": "▲", "info": "·",
    "ell": "…", "cur": "▸", "pend": "·", "fill": "█", "track": "·", "mark": "│",
    "over": "»", "arrow": "↳", "partial": "▏▎▍▌▋▊▉", "sep": " · ",
}
GLYPH_ASCII = {
    "h": "-", "thin": ".", "tl": "+", "tr": "+", "bl": "+", "br": "+", "v": "|",
    "title": "*", "run": ">", "ok": "+", "bad": "x", "warn": "!", "info": "-",
    "ell": "..", "cur": ">", "pend": ".", "fill": "#", "track": ".", "mark": "|",
    "over": ">", "arrow": "->", "partial": "", "sep": " | ",
}


def g(name: str) -> str:
    return (GLYPH_UNI if UI.unicode else GLYPH_ASCII)[name]


def paint(text: str, *styles: str) -> str:
    if not UI.color or not styles or not text:
        return text
    codes = ";".join(SGR[style] for style in styles)
    return f"\x1b[{codes}m{text}\x1b[0m"


def _enable_windows_vt() -> bool:
    """Turn on ANSI escape processing for the Windows console."""
    try:
        import ctypes as _ctypes
        kernel32 = _ctypes.windll.kernel32
        handle = kernel32.GetStdHandle(-11)  # STD_OUTPUT_HANDLE
        mode = _ctypes.c_uint32()
        if not kernel32.GetConsoleMode(handle, _ctypes.byref(mode)):
            return False
        if mode.value & 0x0004:
            return True
        return bool(kernel32.SetConsoleMode(handle, mode.value | 0x0004))
    except Exception:
        return False


def ui_setup(stream) -> None:
    UI.out = stream
    try:
        is_tty = bool(stream.isatty())
    except Exception:
        is_tty = False
    encoding = (getattr(stream, "encoding", None) or "").lower()
    UI.unicode = "utf" in encoding
    color = is_tty
    if os.environ.get("NO_COLOR") or os.environ.get("TERM") == "dumb":
        color = False
    elif os.environ.get("FORCE_COLOR"):
        color = True
    if color and is_tty and os.name == "nt":
        color = _enable_windows_vt()
    UI.color = color
    UI.live = bool(color and is_tty)
    UI.width = shutil.get_terminal_size(fallback=(120 if is_tty else 140, 30)).columns
    UI.wrap = min(UI.width, 130)


def live_clear() -> None:
    if UI.live and UI.live_dirty and UI.out is not None:
        UI.out.write("\r\x1b[2K")
        UI.out.flush()
        UI.live_dirty = False


def live_status(text: str) -> None:
    UI.out.write("\r\x1b[2K" + text)
    UI.out.flush()
    UI.live_dirty = True


def shorten(text: str, width: int) -> str:
    if len(text) <= width:
        return text
    ell = g("ell")
    if width <= len(ell):
        return text[:width]
    return text[: width - len(ell)] + ell


def cell(text: str, *styles: str, rendered: str | None = None):
    """A table cell: (plain text, styles, optional pre-rendered string)."""
    return (text, styles, rendered)


class Col:
    def __init__(self, key: str, header: str, align: str = "r", flex: bool = False,
                 min_width: int = 0, optional: bool = False):
        self.key = key
        self.header = header
        self.align = align
        self.flex = flex
        self.min_width = min_width
        self.optional = optional


def render_table(columns: list[Col], rows: list, indent: int = 2, gap: int = 2) -> None:
    """Print a rule-style table sized to the terminal.

    `rows` holds dicts {"label", "cells", "styles"}; a None entry draws a thin
    separator. Optional columns are dropped first when the table is too wide,
    then flexible columns are ellipsised; ellipsised text is listed in full
    underneath so nothing is lost."""
    cols = list(columns)
    widths: dict[str, int] = {}
    for col in cols:
        width = len(col.header)
        for row in rows:
            if row is not None and col.key in row["cells"]:
                width = max(width, len(row["cells"][col.key][0]))
        widths[col.key] = width

    def total() -> int:
        return indent + sum(widths[c.key] for c in cols) + gap * (len(cols) - 1)

    available = max(40, UI.width - 2)
    while total() > available:
        optional = [c for c in cols if c.optional]
        if not optional:
            break
        cols.remove(optional[-1])
    # shrink flexible columns toward their minimum first; only on a very narrow
    # terminal go below it (hard floor of 6) rather than letting rows wrap
    for floor in (None, 6):
        while total() > available:
            flexible = [c for c in cols if c.flex and
                        widths[c.key] > (c.min_width if floor is None else floor)]
            if not flexible:
                break
            widest = max(flexible, key=lambda c: widths[c.key])
            widths[widest.key] -= 1

    span = total() - indent
    lead = " " * indent
    joiner = " " * gap

    def join(parts: list[str]) -> str:
        return lead + joiner.join(parts)

    header_parts = []
    for col in cols:
        text = shorten(col.header, widths[col.key])
        pad = " " * (widths[col.key] - len(text))
        header_parts.append(pad + paint(text, "bold", "dim") if col.align == "r"
                            else paint(text, "bold", "dim") + pad)
    print(join(header_parts).rstrip())
    print(lead + paint(g("h") * span, "dim"))

    truncated: list[tuple[str, str, str]] = []
    for row in rows:
        if row is None:
            print(lead + paint(g("thin") * span, "dim"))
            continue
        parts = []
        for index, col in enumerate(cols):
            text, styles, rendered = row["cells"].get(col.key, ("", (), None))
            width = widths[col.key]
            if len(text) > width:
                shown = shorten(text, width)
                truncated.append((row["label"], col.header, text))
                body = paint(shown, *(tuple(row.get("styles", ())) + tuple(styles)))
            elif rendered is not None:
                shown, body = text, rendered
            else:
                shown = text
                body = paint(shown, *(tuple(row.get("styles", ())) + tuple(styles)))
            pad = " " * (width - len(shown))
            if col.align == "r":
                parts.append(pad + body)
            else:
                parts.append(body if index == len(cols) - 1 else body + pad)
        print(join(parts).rstrip())
    for label, header, full in truncated:
        print(f"{lead}  {paint(g('arrow'), 'dim')} {paint(label, 'dim')} "
              f"{paint(header + ':', 'dim')} {paint(full, 'dim')}")


def banner(title: str, subtitle: str = "") -> None:
    """One-line section heading; long explanations belong in --help, not here."""
    print()
    prefix = f"  {g('title')} {title}"
    if subtitle:
        room = max(20, UI.wrap - len(prefix) - 3)
        print(f"  {paint(g('title'), 'cyan')} {paint(title, 'bold', 'white')}"
              f"  {paint(shorten(subtitle, room), 'dim')}")
    else:
        print(f"  {paint(g('title'), 'cyan')} {paint(title, 'bold', 'white')}")


def note_line(tag: str, tag_styles: tuple, text: str, text_styles: tuple = ("dim",),
              indent: int = 4) -> None:
    """A tagged, hanging-indent prose line (wraps to the terminal)."""
    prefix_len = indent + len(tag) + 2
    width = max(30, UI.wrap - prefix_len)
    lines = textwrap.wrap(text, width=width, break_on_hyphens=False) or [""]
    for number, line in enumerate(lines):
        if number == 0:
            print(" " * indent + paint(tag, *tag_styles) + "  " + paint(line, *text_styles))
        else:
            print(" " * prefix_len + paint(line, *text_styles))


def box(lines: list[tuple[str, tuple]], border: str = "cyan") -> None:
    inner = max(len(text) for text, _ in lines)
    edge = g("h") * (inner + 4)
    print("  " + paint(g("tl") + edge + g("tr"), border))
    for text, styles in lines:
        print("  " + paint(g("v"), border) + "  " + paint(text, *styles)
              + " " * (inner - len(text)) + "  " + paint(g("v"), border))
    print("  " + paint(g("bl") + edge + g("br"), border))


def bar(fraction: float | None, width: int, style: str) -> tuple[str, str]:
    """Horizontal bar -> (plain, rendered) of identical visible width."""
    fraction = 0.0 if fraction is None else max(0.0, min(1.0, fraction))
    if UI.unicode:
        eighths = int(round(fraction * width * 8))
        if fraction > 0:
            eighths = max(1, eighths)
        full, part = divmod(eighths, 8)
        filled = g("fill") * full + (g("partial")[part - 1] if part else "")
    else:
        count = int(round(fraction * width))
        if fraction > 0:
            count = max(1, count)
        filled = g("fill") * count
    empty = g("track") * (width - len(filled))
    return filled + empty, paint(filled, style) + paint(empty, "dim")


def best_langs(values: dict, higher: bool = False) -> set:
    """Languages holding the best value of a column (needs 2+ values)."""
    present = {key: value for key, value in values.items() if value is not None}
    if len(present) < 2:
        return set()
    target = max(present.values()) if higher else min(present.values())
    return {key for key, value in present.items() if value == target}


def value_cell(text: str, is_best: bool = False):
    if text == "-":
        return cell(text, "dim")
    return cell(text, "green") if is_best else cell(text)


def build_cell(row: dict, cached: bool):
    ms = row["build_ms"]
    if ms is not None:
        return cell(f"{ms / 1000:.1f} s" if ms >= 1000 else f"{ms:.0f} ms")
    if cached:
        return cell("cached", "dim")
    return cell("-", "dim")


def language_style(language: str) -> str:
    return LANG_STYLE.get(language, LANG_STYLE.get(language.partition("-")[0], "white"))


def lang_cell(language: str):
    return cell(language, language_style(language), "bold")


PROBLEM_PREFIXES = ("not runnable", "build failed", "run failed", "never became ready")


def split_note(note: str) -> tuple[bool, str]:
    """('build: cached' flag, remaining note text)."""
    text = note or ""
    cached = False
    if text.startswith("build: cached"):
        cached = True
        text = text[len("build: cached"):].lstrip(",; ")
    return cached, text


def print_row_notes(rows: list[dict]) -> None:
    """Failures first (red/yellow), then shared run details once (grey)."""
    problems: list[tuple[str, str]] = []
    details: dict[str, list[str]] = {}
    for row in rows:
        _, rest = split_note(row["note"])
        if not rest:
            continue
        if rest.startswith(PROBLEM_PREFIXES):
            problems.append((row["language"], rest))
        else:
            details.setdefault(rest, []).append(row["language"])
    for language, text in problems:
        hard = "CP3002" in text or not text.startswith("not runnable")
        style = "red" if hard else "yellow"
        glyph = g("bad") if hard else g("warn")
        note_line(f"{glyph} {language}", (style, "bold"), text, (style,))
    if UI.show_runs:
        for text, languages in details.items():
            scope = "" if len(languages) == len(rows) else ", ".join(languages) + ": "
            note_line(g("info"), ("dim",), scope + text.replace(", ", g("sep")))


def announce_run(task: str, language: str, index: int, total: int, reps: int) -> None:
    """One compact progress entry per language, not one per repetition."""
    if not UI.live:
        print(f"  {g('run')} {task}: {language} x{reps} ...", flush=True)
        return
    current = CURRENT_LANGUAGES.index(language)
    parts = []
    for position, name in enumerate(CURRENT_LANGUAGES):
        if position < current:
            parts.append(paint(g("ok"), "green") + " " + paint(name, "dim"))
        elif position == current:
            style = language_style(name)
            parts.append(paint(g("cur"), style) + " " + paint(name, style, "bold"))
        else:
            parts.append(paint(g("pend"), "dim") + " " + paint(name, "dim"))
    live_status(f"  {paint(g('run'), 'cyan')} {paint(f'{index}/{total}', 'dim')}  "
                f"{paint(task, 'bold')} {paint(f'x{reps}', 'dim')}  " + "  ".join(parts))


def announce_skip(language: str) -> None:
    live_clear()
    note_line(f"{g('warn')} skip", ("yellow",), f"{language}: toolchain not found on PATH",
              ("yellow",), indent=2)


def announce_omit(task: str, language: str, reason: str) -> None:
    live_clear()
    note_line(f"{g('info')} omit", ("dim",), f"{task}: {language}: {reason}", ("dim",), indent=2)


# --------------------------------------------------------------------------
# reporting
# --------------------------------------------------------------------------
def print_header(cpu_text: str, probes: list, reps: int) -> None:
    """Compact run manifest: environment and toolchains without a page of prose."""
    stamp = datetime.now().isoformat(timespec="seconds")
    print(f"\n  {paint('BENCHMARK SUITE', 'bold', 'white')}  "
          f"{paint(stamp + g('sep') + f'{reps} runs/test', 'dim')}")
    print(f"  {paint('machine', 'dim')}  {shorten(cpu_text, 45)}"
          f"{g('sep')}{os.cpu_count()} logical CPUs")
    print(f"  {paint('os', 'dim')}      {shorten(platform.platform(), 70)}"
          f"{g('sep')}Python {platform.python_version()}")

    entries = []
    for name, argv in probes:
        version = probe_version(argv)
        good = version not in ("missing", "error")
        mark = paint(g("ok"), "green") if good else paint(g("bad"), "red", "bold")
        text = shorten(version, 28)
        text = paint(text, "dim") if good else paint(text, "red")
        entries.append(f"{mark}{paint(name, language_style(name))} {text}")
    per_line = max(1, min(3, (UI.width - 4) // 42))
    for start in range(0, len(entries), per_line):
        print("  " + paint(" | ", "dim").join(entries[start:start + per_line]))
    print(f"  {paint('method', 'dim')}  median headline; best/p95/CV retained; "
          f"HTTP uses keep-alive")


def print_time_wait_warning(waiting: int) -> None:
    print()
    note_line(f"{g('warn')} warn", ("yellow", "bold"),
              f"{waiting} sockets are in TIME_WAIT; a previous fresh-connection "
              "tool may still be congesting ephemeral ports -- failures below may "
              "be that, not the servers. Wait a couple of minutes and rerun for "
              "clean numbers.", ("yellow",), indent=2)


def print_report(task: str, report: dict) -> None:
    """Render case-defined units that do not fit a wall-time or server table."""
    banner(task, report["header"])
    for table in report["tables"]:
        if table.get("title"):
            print("  " + table["title"])
        columns = [Col(key, key, "l" if i == 0 else "r")
                   for i, key in enumerate(table["columns"])]
        rows = [{"label": str(values[0]),
                 "cells": {col.key: cell(str(value))
                           for col, value in zip(columns, values, strict=True)}}
                for values in table["values"]]
        render_table(columns, rows)
    for note in report.get("notes", []):
        print("  " + note)
    for failure in report.get("failures", []):
        GATE_BLOCKERS.append(f"FAIL {task}: {failure}")


def print_server_table(task: str, rows: list[dict]) -> None:
    live_clear()
    banner(task, "median boot/req/s; pooled latency p50/p95; CV = run-to-run variation %")
    cp3_row = next((r for r in rows if r["language"] == "cp3"), None)
    cp3_rps = cp3_row["rps"] if cp3_row and cp3_row["rps"] else None
    references = {name: next((r["rps"] for r in rows
                              if r["language"] == name and r["rps"]), None)
                  for name in GATE_REFERENCES}
    gate_row(task, cp3_rps, references, unit="rps")

    ran = {r["language"]: r["boot_ms"] is not None for r in rows}
    for row in rows:
        if not ran[row["language"]]:
            GATE_NOT_RUN.append(
                f"{task}: {row['language']}: {row.get('note') or 'no run'}")
    best_boot = best_langs({r["language"]: r["boot_ms"] for r in rows})
    best_p50 = best_langs({r["language"]: r["p50"] for r in rows})
    best_p95 = best_langs({r["language"]: r["p95"] for r in rows})
    best_rps = best_langs({r["language"]: r["rps"] for r in rows if ran[r["language"]]},
                          higher=True)
    best_rss = best_langs({r["language"]: r["peak_rss_mb"] for r in rows})
    best_bin = best_langs({r["language"]: r["binary_kb"] for r in rows})

    columns = [Col("lang", "lang", "l")]
    if UI.show_runs:
        columns += [Col("variant", "variant", "l", flex=True, min_width=14),
                    Col("build", "build", optional=True)]
    columns += [
        Col("ok", "ok/run"), Col("boot", "boot ms"), Col("p50", "p50 ms"),
        Col("p95", "p95 ms"), Col("rps", "req/s"), Col("cv", "RPS CV%"),
        Col("errors", "errors"), Col("vs_cp3", "vs cp3"),
        Col("rss", "RSS MiB", optional=True), Col("bin", "bin KiB", optional=True),
    ]
    # Higher throughput is faster. Failed/incomplete rows always sort last.
    display_rows = sorted(rows, key=lambda r: (not bool(r["rps"]), -(r["rps"] or 0.0)))
    table_rows: list = []
    for row in display_rows:
        language = row["language"]
        cached, _ = split_note(row["note"])
        is_cp3 = language == "cp3"
        attempts = row.get("attempts", 1 if ran[language] else 0)
        successful = row.get("successful_runs", 1 if ran[language] else 0)
        cells = {
            "lang": lang_cell(language),
            "variant": cell(row["variant"] or "-", "dim"),
            "build": build_cell(row, cached),
            "ok": cell(f"{successful}/{attempts}",
                       "green" if successful and successful == attempts else "yellow"),
            "errors": value_cell(str(row["errors"])),
            "rss": value_cell(rss_cell(row), language in best_rss),
            "bin": value_cell(binary_cell(row), language in best_bin),
        }
        if row["errors"]:
            cells["errors"] = cell(str(row["errors"]), "yellow", "bold")
        if ran[language]:
            cells["boot"] = value_cell(f"{row['boot_ms']:.1f}", language in best_boot)
            cells["p50"] = value_cell(f"{row['p50']:.2f}" if row["p50"] is not None else "-",
                                     language in best_p50)
            cells["p95"] = value_cell(f"{row['p95']:.2f}" if row["p95"] is not None else "-",
                                     language in best_p95)
            cells["rps"] = (value_cell(f"{row['rps']:,.0f}", language in best_rps)
                            if row["rps"] is not None else cell("no run", "red", "bold"))
            cells["cv"] = cell(cv_cell(row.get("runs_rps", [])), "dim")
        else:
            for key in ("boot", "p50", "p95", "cv"):
                cells[key] = cell("-", "dim")
            cells["rps"] = cell("no run", "red", "bold")
        comparison = cp3_comparison(row["rps"] if ran[language] else None,
                                    cp3_rps, higher_is_better=True)
        cells["vs_cp3"] = cell("baseline" if is_cp3 and comparison != "-" else comparison)
        table_rows.append({"label": language, "cells": cells,
                           "styles": ("bold",) if is_cp3 else ()})
    render_table(columns, table_rows)
    print_row_notes(rows)
    if task == "latency-rss":
        for row in display_rows:
            if ran[row["language"]]:
                def _detail_num(value, fmt="{:.3f}"):
                    return fmt.format(value) if value is not None else "-"

                note_line(g("info"), ("dim",),
                          f"{row['language']} p99={_detail_num(row.get('p99'))}ms "
                          f"p99.9={_detail_num(row.get('p999'))}ms "
                          f"rss start={_detail_num(row.get('rss_start_mb'), '{:.1f}')} "
                          f"median={_detail_num(row.get('rss_median_mb'), '{:.1f}')} "
                          f"end={_detail_num(row.get('rss_end_mb'), '{:.1f}')} "
                          f"growth={_detail_num(row.get('rss_growth_mb'), '{:.1f}')} MB")
    if UI.show_runs:
        for row in display_rows:
            if ran[row["language"]]:
                boots = "/".join(f"{value:.1f}" for value in row.get("runs_boot_ms", []))
                throughputs = "/".join(f"{value:.0f}" for value in row.get("runs_rps", []))
                note_line(g("info"), ("dim",),
                          f"{row['language']} boot: {boots} ms{g('sep')}req/s: {throughputs}")


def _print_compute_like(task: str, rows: list[dict], header_text: str,
                        expected: str | None, with_median: bool) -> None:
    live_clear()
    banner(task, header_text + " | median/best/p95 ms; CV = variation %")
    reference_values = {name: median_ms_of(rows, name) for name in GATE_REFERENCES}
    cp3_median = median_ms_of(rows, "cp3")
    register_gate(task, cp3_median, reference_values["cpp"],
                  reference_values["rust"], reference_values["go"], reference_values["js"],
                  reference_values["python"], reference_values["java"])
    for row in rows:
        if not row["runs_ms"]:
            GATE_NOT_RUN.append(
                f"{task}: {row['language']}: {row.get('note') or 'no run'}")

    medians = {r["language"]: (median(r["runs_ms"]) if r["runs_ms"] else None)
               for r in rows}
    bests = {r["language"]: (min(r["runs_ms"]) if r["runs_ms"] else None) for r in rows}
    p95s = {r["language"]: (percentile(r["runs_ms"], 95) if r["runs_ms"] else None)
            for r in rows}
    best_median = best_langs(medians)
    best_best = best_langs(bests)
    best_p95 = best_langs(p95s)
    best_rss = best_langs({r["language"]: r["peak_rss_mb"] for r in rows})
    best_bin = best_langs({r["language"]: r["binary_kb"] for r in rows})

    def ms(value: float) -> str:
        return f"{value:.2f}" if value < 100 else f"{value:.1f}"

    columns = [Col("lang", "lang", "l")]
    if UI.show_runs:
        columns.append(Col("build", "build", optional=True))
    columns += [
        Col("median", "median ms"), Col("best", "best ms"), Col("p95", "p95 ms"),
        Col("cv", "CV%"), Col("vs_cp3", "vs cp3"),
        Col("rss", "RSS MiB", optional=True), Col("bin", "bin KiB", optional=True),
    ]

    # Lower elapsed time is faster. Failed/incomplete rows always sort last.
    display_rows = sorted(rows, key=lambda r: (not bool(r["runs_ms"]),
                                               medians[r["language"]] or math.inf))
    table_rows: list = []
    for row in display_rows:
        language = row["language"]
        cached, _ = split_note(row["note"])
        is_cp3 = language == "cp3"
        cells = {
            "lang": lang_cell(language),
            "build": build_cell(row, cached),
            "rss": value_cell(rss_cell(row), language in best_rss),
            "bin": value_cell(binary_cell(row), language in best_bin),
        }
        if row["runs_ms"]:
            cells["median"] = value_cell(ms(medians[language]), language in best_median)
            cells["best"] = value_cell(ms(bests[language]), language in best_best)
            cells["p95"] = value_cell(ms(p95s[language]), language in best_p95)
            cells["cv"] = cell(cv_cell(row["runs_ms"]), "dim")
        else:
            for key in ("median", "best", "p95", "cv"):
                cells[key] = cell("-", "dim")
        comparison = cp3_comparison(medians[language], cp3_median)
        cells["vs_cp3"] = cell("baseline" if is_cp3 and comparison != "-" else comparison)
        table_rows.append({"label": language, "cells": cells,
                           "styles": ("bold",) if is_cp3 else ()})
    render_table(columns, table_rows)
    print_row_notes(rows)

    completed = [row for row in rows if row["runs_ms"]]
    outputs = {row["output"] for row in completed}
    mismatches = [row for row in completed
                  if (expected is not None and row["output"] != expected)
                  or (expected is None and len(outputs) > 1
                      and row["output"] != completed[0]["output"])]
    output_errors = [f"{row['language']} {row['output_error']}"
                     for row in rows if "output_error" in row]
    if mismatches or output_errors:
        for row in mismatches:
            oracle = expected if expected is not None else completed[0]["output"]
            output_errors.append(f"{row['language']} output {row['output']!r}; expected {oracle!r}")
        for error in output_errors:
            GATE_BLOCKERS.append(f"output mismatch {task}: {error}")
            note_line(g("bad"), ("red", "bold"), error, ("red",))
    elif completed:
        target = f"oracle {expected!r}" if expected is not None else "across languages"
        note_line(g("ok"), ("green",),
                  f"output verified: {len(completed)}/{len(completed)} match {target}",
                  ("dim",))
    if UI.show_runs:
        for row in completed:
            raw = "/".join(ms(value) for value in row["runs_ms"])
            note_line(g("info"), ("dim",), f"{row['language']} runs: {raw} ms")


def print_compute_table(task: str, rows: list[dict], header_text: str,
                        expected: str | None = None) -> None:
    _print_compute_like(task, rows, header_text, expected, with_median=False)


def print_hello_table(task: str, rows: list[dict], header_text: str,
                      expected: str | None = None) -> None:
    _print_compute_like(task, rows, header_text, expected, with_median=True)


def print_gate() -> None:
    live_clear()
    banner("performance gate", GATE_TARGET)
    print("  " + paint(g("h") * max(10, min(UI.wrap, 110) - 2), "dim"))
    for blocker in GATE_BLOCKERS:
        note_line(f"{g('bad')} BLOCKER".ljust(10), ("red", "bold"),
                  re.sub(r"^CP3002 BLOCKER\s*", "", blocker), ("red",), indent=2)
    tier_re = re.compile(r"^(BIG WARN(?: \(fix this\))?|WARN):?\s*")
    for warning in GATE_WARNINGS:
        big = warning.startswith("BIG WARN")
        tag = f"{g('warn')} {'BIG WARN' if big else 'WARN'}".ljust(10)
        note_line(tag, ("red", "bold") if big else ("yellow", "bold"),
                  tier_re.sub("", warning, count=1),
                  ("red",) if big else ("yellow",), indent=2)
    for note in GATE_NOTES:
        note_line(g("info").ljust(10), ("dim",), re.sub(r"^note:\s*", "", note),
                  ("dim",), indent=2)
    print("  " + paint(g("h") * max(10, min(UI.wrap, 110) - 2), "dim"))
    if GATE_BLOCKERS:
        verdict = f"gate: {len(GATE_BLOCKERS)} compiler or output blocker(s)"
        print(f"  {paint(g('bad'), 'red', 'bold')} {paint(verdict, 'red', 'bold')}")
    elif GATE_WARNINGS:
        big = sum(1 for warning in GATE_WARNINGS if warning.startswith("BIG WARN "))
        plain = len(GATE_WARNINGS) - big
        verdict = (f"gate: {big} BIG WARN(s), {plain} WARN(s); "
                   f"rerun with --strict to fail on warnings")
        if GATE_NOT_RUN:
            verdict += f"; {len(GATE_NOT_RUN)} row(s) did not run"
        print(f"  {paint(g('warn'), 'yellow', 'bold')} {paint(verdict, 'yellow', 'bold')}")
    elif GATE_NOT_RUN:
        verdict = (f"gate: N/A; {len(GATE_NOT_RUN)} row(s) did not run, "
                   f"so the comparison is incomplete")
        print(f"  {paint(g('info'), 'yellow', 'bold')} {paint(verdict, 'yellow', 'bold')}")
    else:
        print(f"  {paint(g('ok'), 'green', 'bold')} {paint('gate: no warnings', 'green', 'bold')}")
    print()


def cp3c_provenance() -> list[str]:
    """Provenance lines for the compiler binary, recorded in meta.txt.

    The SHA-256 pins the exact compiler that produced a labeled run (uppercase
    to match the convention in the README and the report); the mtime uses the
    same local timestamp shape as the `invoked` line."""
    if CP3C is None or not Path(CP3C).is_file():
        return [f"cp3c: {CP3C}", "cp3c sha256: (not found)", "cp3c mtime: (not found)"]
    digest = hashlib.sha256()
    with open(CP3C, "rb") as handle:
        for chunk in iter(lambda: handle.read(1 << 20), b""):
            digest.update(chunk)
    mtime = datetime.fromtimestamp(Path(CP3C).stat().st_mtime).isoformat(timespec="seconds")
    return [f"cp3c: {CP3C}", f"cp3c sha256: {digest.hexdigest().upper()}",
            f"cp3c mtime: {mtime}"]


# --------------------------------------------------------------------------
# main
# --------------------------------------------------------------------------
class Tee:
    """Writes everywhere the runner prints: console plus any capture sinks.

    The console keeps colour; every secondary sink is plain text."""

    def __init__(self, primary, *secondaries):
        self.primary = primary
        self.secondaries = secondaries

    def write(self, text: str):
        self.primary.write(text)
        clean = ANSI_RE.sub("", text)
        for sink in self.secondaries:
            sink.write(clean)

    def flush(self):
        self.primary.flush()
        for sink in self.secondaries:
            sink.flush()


RESULTS_MD = BENCHMARKS / "custom" / "results.md"


LATEST_TASKS_START = "<!-- latest-by-test:start -->"
LATEST_TASKS_END = "<!-- latest-by-test:end -->"


def record_task(task: str, printer) -> None:
    """Run a table printer and keep its plain text for the per-test section of results.md."""
    buffer = io.StringIO()
    previous = sys.stdout
    sys.stdout = Tee(previous, buffer)
    try:
        printer()
    finally:
        sys.stdout = previous
    gate = [line for line in GATE_BLOCKERS + GATE_WARNINGS + GATE_NOTES if f" {task}: " in line]
    text = buffer.getvalue().strip("\n")
    if gate:
        text += "\n\n" + "\n".join("gate: " + line for line in gate)
    TASK_SECTIONS[task] = (datetime.now().isoformat(timespec="seconds"), text)


def write_task_sections(sections: dict, argv: list[str]) -> None:
    """Rewrite only the per-test sections of results.md that this run measured."""
    display = list(argv)
    if display:
        display[0] = "benchmarks/custom/runner/run_benchmark.py"
    command = "python " + " ".join(display)
    text = RESULTS_MD.read_text(encoding="utf-8") if RESULTS_MD.exists() else "# Benchmark results\n"
    block_re = re.compile(r"<!-- test:([a-z0-9-]+):start -->.*?<!-- test:\1:end -->", re.DOTALL)
    region_re = re.compile(re.escape(LATEST_TASKS_START) + r"(.*?)" + re.escape(LATEST_TASKS_END), re.DOTALL)
    match = region_re.search(text)
    blocks = {m.group(1): m.group(0) for m in block_re.finditer(match.group(1))} if match else {}
    for task, (stamp, body) in sections.items():
        blocks[task] = (f"<!-- test:{task}:start -->\n### {task}\n_Updated {stamp} by `{command}`._\n\n```text\n{body}\n```\n<!-- test:{task}:end -->")
    ordered = [blocks[name] for name in ALL_TASKS if name in blocks]
    ordered += [block for name, block in blocks.items() if name not in ALL_TASKS]
    region = LATEST_TASKS_START + "\n" + "\n\n".join(ordered) + "\n" + LATEST_TASKS_END
    if match:
        text = text[:match.start()] + region + text[match.end():]
    else:
        text = text.rstrip() + "\n\n## Latest results by test\n\n" + region + "\n"
    temporary = RESULTS_MD.with_suffix(".tmp")
    temporary.write_text(text, encoding="utf-8", newline="\n")
    temporary.replace(RESULTS_MD)


def resolve_churn_scale(text: str) -> tuple[int, str]:
    if text in CHURN_SCALE_PRESETS:
        return CHURN_SCALE_PRESETS[text], text
    try:
        iterations = int(text)
    except ValueError:
        iterations = 0
    if iterations > 0:
        return iterations, f"custom ({iterations})"
    raise SystemExit(
        f"[runner] --churn-scale expects default, stress or a positive integer, got {text!r}")


def positive_int(text: str) -> int:
    try:
        value = int(text)
    except ValueError as exc:
        raise argparse.ArgumentTypeError("expected a positive integer") from exc
    if value < 1:
        raise argparse.ArgumentTypeError("expected a positive integer")
    return value


def _default_build_dir() -> Path:
    """The canonical build tree for this host platform (Windows vs POSIX)."""
    if os.name == "nt":
        return ROOT / "build" / "windows-release"
    return ROOT / "build" / "linux-release"


def _candidate_cp3c() -> Path | None:
    exe = "cp3c.exe" if os.name == "nt" else "cp3c"
    cands = [_default_build_dir() / "bin" / exe, ROOT / "build" / "bin" / exe]
    for cand in cands:
        if cand.is_file():
            return cand.resolve()
    return None


def resolve_cp3c(path_arg: Path | None = None) -> Path | None:
    """The cp3c to benchmark against.

    Explicit --cp3c is honored exactly as given (never rebuilt silently).
    Without one, the platform's canonical build tree is searched; if nothing
    is found there the compiler is configured and built first (Ninja when
    available, $CP3C_BUILD_PARALLEL jobs or 20).
    """
    if path_arg is not None:
        return Path(path_arg)
    found = _candidate_cp3c()
    if found is not None:
        return found
    import shutil
    import subprocess
    build_dir = _default_build_dir()
    parallel = os.environ.get("CP3C_BUILD_PARALLEL", "20")
    generator = ["-G", "Ninja"] if shutil.which("ninja") else []
    configure = ["cmake", "-S", str(ROOT), "-B", str(build_dir),
                 *generator, "-DCMAKE_BUILD_TYPE=Release"]
    print(f"[runner] cp3c not found; configuring and building in {build_dir}")
    print(f"[runner]   {' '.join(configure)}")
    if subprocess.run(configure, cwd=str(ROOT)).returncode != 0:
        print("[runner] error: cmake configure failed")
        return None
    build = ["cmake", "--build", str(build_dir), "--parallel", parallel]
    print(f"[runner]   {' '.join(build)}")
    if subprocess.run(build, cwd=str(ROOT)).returncode != 0:
        print("[runner] error: cmake build failed")
        return None
    return _candidate_cp3c()


def preflight_cp3c(path: Path | None) -> tuple[bool, str]:
    """Compile and run a probe program to prove the compiler works.

    Mirrors tests/runner/run_tests.py's preflight: before any benchmark rows
    run, the compiler must compile and run a trivial console.log('Hello
    World') program. Returns (ok, detail)."""
    if path is None:
        return False, "not found"
    if not Path(path).is_file():
        return False, f"not found at {path}"
    try:
        with tempfile.TemporaryDirectory(prefix="cp3-bench-preflight-") as tmpdir:
            probe = Path(tmpdir) / "preflight.cp3"
            probe.write_text(
                'import console from "std/console";\nconsole.log("Hello World");\n',
                encoding="utf-8")
            with subprocess.Popen(
                [str(path), "run", str(probe)],
                stdout=subprocess.PIPE, stderr=subprocess.PIPE,
                creationflags=subprocess.CREATE_NEW_PROCESS_GROUP if os.name == "nt" else 0,
                start_new_session=os.name != "nt",
            ) as proc:
                try:
                    stdout, stderr = proc.communicate(timeout=300)
                except (KeyboardInterrupt, subprocess.TimeoutExpired):
                    kill_process_tree(proc)
                    raise
    except subprocess.TimeoutExpired:
        return False, "probe timed out after 300s"
    except OSError as exc:
        return False, f"probe failed to start ({exc})"
    if proc.returncode != 0:
        tail = (stderr or stdout or b"").decode("utf-8", "replace").strip()
        tail = tail.splitlines()[-1] if tail else "no output"
        return False, f"probe exited {proc.returncode} ({tail})"
    out = stdout.decode("utf-8", "replace")
    if out.strip() != "Hello World":
        return False, f"probe printed {out.strip()!r} instead of 'Hello World'"
    return True, ""


# --------------------------------------------------------------------------
# Per-case runner protocol: benchmarks/custom|industry/**/runner.py calls
# compute_case_main / server_case_main with a CONFIG dict. State lines are
# streamed on stdout; the final line is `RESULT <json>` for the suite.
# --------------------------------------------------------------------------
_SPECIAL_HEADERS = {
    "compute-single": " (total Collatz steps for 1..1,000,000)",
    "compute-single-int": " (total Collatz steps for 1..1,000,000)",
    "compute-multi": " (same total split across all cores)",
    "json-roundtrip": " | 20,000 parse+stringify round trips of one 310-byte record",
    "async-fanout": " | 10,000-timer fan-out joined at once, then 10,000 chained awaits",
    "binary-trees": " | full binary trees to depth 13, recursive build and check",
    "map-churn": " | 100,000-key hash map, delete/reinsert/update churn",
    "utf8-text": " | 417,792-byte UTF-8 text, 32 manual decode rounds",
    "regex-scan": " | 240,000-byte text, global [0-9]+ scan, 8 rounds",
    "json-parse-large": " | 204,472-byte JSON record, 20 parse rounds",
    "deep-recursion": " | 5,000-deep recursion, 200 rounds",
    "exception-cost": " | 1,000,000 throw/catch vs sentinel-return iterations",
    "file-big": " | 8 MiB file, 8 write/read rounds",
}


def _case_parser() -> argparse.ArgumentParser:
    parser = argparse.ArgumentParser()
    parser.add_argument("--reps", type=int, default=15)
    parser.add_argument("--hello-reps", type=int, default=None)
    parser.add_argument("--seconds", type=float, default=10.0)
    parser.add_argument("--concurrency", type=int, default=8)
    parser.add_argument("--clients", type=int, default=4)
    parser.add_argument("--single-clients", type=int, default=2)
    parser.add_argument("--latency", type=int, default=300)
    parser.add_argument("--warmup", type=int, default=100)
    parser.add_argument("--churn-scale", default="default")
    return parser


def _lang_ok(language: str, server: bool = False) -> bool:
    if language == "cp3":
        return CP3C is not None and Path(CP3C).exists()
    if language in ("goose", "dotnet"):
        return have(language)
    if language in ("js", "js-fastify"):
        return have("node")
    if language == "python":
        return True
    if language == "java":
        return have("java") and have("javac")
    if language == "rust" and server:
        return have("cargo")
    return have({"cpp": "g++", "rust": "rustc", "go": "go"}.get(language, ""))


def _compute_header(name: str, expected, reps: int, churn_info=None) -> str:
    if name == "hello-world":
        return f"expected = {expected} | spawn -> exit wall time; {reps} runs"
    if name in ("dev-reload", "giant-repo-dev-reload"):
        return (f"expected = {expected} | one edit -> build -> rerun cycle; "
                f"median/best/p95 across {reps} alternating edits")
    if churn_info is not None:
        oracle_text, label, iterations = churn_info
        return f"expected = {oracle_text} | scale: {label} ({iterations} iterations)"
    suffix = _SPECIAL_HEADERS.get(name)
    if suffix is not None:
        return f"expected = {expected}{suffix}"
    if expected is not None:
        return f"expected = {expected} | cross-language checksum"
    return f"cross-check only (no oracle yet) | {name}"


def compute_case_main(config: dict) -> int:
    args = _case_parser().parse_args()
    name = config["name"]
    expected = config.get("expected")
    omits = config.get("omit") or {}
    case_dir = Path(os.environ["BENCH_CASE_DIR"])
    BUILD.mkdir(parents=True, exist_ok=True)
    print("state:started", flush=True)
    is_devreload = config.get("kind") == "devreload"
    reps = (args.hello_reps or args.reps) if (config.get("hello") or is_devreload) else args.reps
    extra: tuple[str, ...] = ()
    cp3_entry = None
    churn_info = None
    if config.get("churn"):
        iterations, label = resolve_churn_scale(args.churn_scale)
        extra = (str(iterations),)
        if iterations != CHURN_DEFAULT_ITERATIONS:
            cp3_entry = prepare_cp3_churn_variant(case_dir / "cp3", iterations)
        expected = CHURN_EXPECTED.get(iterations)
        churn_info = (expected if expected is not None else "cross-check only (custom scale)",
                      label, iterations)
    header = _compute_header(name, expected, reps, churn_info)
    global CURRENT_LANGUAGES
    CURRENT_LANGUAGES = list(config["languages"])
    rows: list[dict] = []
    omit_list: list[dict] = []
    for language in config["languages"]:
        if language in omits:
            print(f"state:omit-lang:{language}:{omits[language]}", flush=True)
            omit_list.append({"language": language, "reason": omits[language], "kind": "omit"})
            continue
        if language == "goose" and not (case_dir / "goose" / "main.goose").is_file():
            reason = "goose entry not authored for this task yet"
            print(f"state:omit-lang:goose:{reason}", flush=True)
            omit_list.append({"language": "goose", "reason": reason, "kind": "omit"})
            continue
        if not _lang_ok(language):
            print(f"state:skip-lang:{language}", flush=True)
            omit_list.append({"language": language, "reason": "toolchain not available",
                              "kind": "skip"})
            continue
        print(f"state:running-lang:{language}", flush=True)
        if is_devreload:
            row = run_dev_reload_trial(language, name, reps, CP3C)
        else:
            row = run_compute_trial(language, name, reps, CP3C, extra=extra,
                                    cp3_entry=cp3_entry, expected=expected)
        rows.append(row)
    print("state:done", flush=True)
    payload = {"task": config["relpath"], "name": name,
               "table": "hello" if config.get("hello") else "compute",
               "header": header, "expected": expected, "rows": rows, "omits": omit_list}
    print("RESULT " + json.dumps(payload), flush=True)
    return 0


def server_case_main(config: dict) -> int:
    args = _case_parser().parse_args()
    name = config["name"]
    print("state:started", flush=True)
    BUILD.mkdir(parents=True, exist_ok=True)
    # Network/server trials always run once, whatever --reps says.
    reps_eff = 1
    global CURRENT_LANGUAGES
    CURRENT_LANGUAGES = list(config["languages"])
    rows: list[dict] = []
    omit_list: list[dict] = []
    for language in config["languages"]:
        if not _lang_ok(language, server=bool(config.get("server"))):
            print(f"state:skip-lang:{language}", flush=True)
            omit_list.append({"language": language, "reason": "toolchain not available",
                              "kind": "skip"})
            continue
        print(f"state:running-lang:{language}", flush=True)
        row = run_server_repeated(language, name, reps_eff, args.latency, args.warmup,
                                  args.seconds, args.concurrency,
                                  clients=args.clients, single_clients=args.single_clients)
        row = {k: v for k, v in row.items() if k != "latencies"}
        rows.append(row)
    print("state:done", flush=True)
    payload = {"task": config["relpath"], "name": name, "table": "server",
               "rows": rows, "omits": omit_list}
    print("RESULT " + json.dumps(payload), flush=True)
    return 0


def main() -> int:
    parser = argparse.ArgumentParser(
        description="benchmarks comparison suite (single entry point: benchmarks/custom/runner/run_benchmark.py)")
    parser.add_argument("--only", default="", help="comma list of: " + ",".join(ALL_TASKS))
    parser.add_argument("--except", dest="skip", default="", help="comma list of tests to skip (same names as --only)")
    parser.add_argument("--seconds", type=float, default=10.0, help="throughput phase seconds per server")
    parser.add_argument("--concurrency", type=int, default=8, help="throughput phase connections")
    parser.add_argument("--clients", type=int, default=4,
                        help="client OS processes for the multicore server row (default 4)")
    parser.add_argument("--single-clients", type=int, default=2,
                        help="client OS processes for the single-core server row (default 2)")
    parser.add_argument("--latency", type=int, default=300, help="latency phase request count")
    parser.add_argument("--warmup", type=int, default=100, help="warmup requests before measuring")
    parser.add_argument("--reps", type=positive_int, default=15,
                        help="independent measured runs per test/language (default: 15)")
    parser.add_argument("--hello-reps", type=positive_int, default=None,
                        help="optional hello-world override; otherwise uses --reps")
    parser.add_argument("--show-runs", action="store_true",
                        help="also show raw repetitions, variants and build details")
    parser.add_argument("--churn-scale", default="default",
                        help="string-churn scale: default, stress or a positive integer")
    parser.add_argument("--cp3c", default=None,
                        help="path to cp3c (default: the platform's canonical build "
                             "tree — build/windows-release/bin/cp3c.exe on Windows, "
                             "build/linux-release/bin/cp3c elsewhere; auto-built if missing)")
    parser.add_argument("--strict", action="store_true",
                        help="exit 1 when the performance gate prints any WARN or BIG WARN")
    parser.add_argument("--results", default="",
                        help="directory to tee the raw output into (run.txt + meta.txt)")
    args = parser.parse_args()

    global CP3C
    CP3C = resolve_cp3c(args.cp3c)
    cp3c = CP3C
    CP3C_OK, CP3C_DETAIL = preflight_cp3c(CP3C)

    # Print the resolved compiler + preflight verdict up front, so a
    # misconfigured box is obvious before the suite starts.
    if CP3C is None:
        print("[runner] cp3c: MISSING (not found and could not be built)")
    elif CP3C_OK:
        print(f"[runner] cp3c: {CP3C} (preflight ok: compiled and ran "
              f"console.log('Hello World'))")
    else:
        print(f"[runner] cp3c: {CP3C} (preflight FAILED: {CP3C_DETAIL})")
    BUILD.mkdir(parents=True, exist_ok=True)

    if args.only.strip():
        wanted = [TASK_ALIASES.get(part, part) for part in map(str.strip, args.only.split(",")) if part]
        unknown = [name for name in wanted if name not in ALL_TASKS]
        if unknown:
            print(f"[runner] unknown task(s): {', '.join(unknown)}")
            print(f"[runner] known tasks: {', '.join(ALL_TASKS)}")
            return 2
    else:
        wanted = list(ALL_TASKS)

    skipped = [TASK_ALIASES.get(part, part) for part in map(str.strip, args.skip.split(",")) if part]
    bad_skip = [name for name in skipped if name not in ALL_TASKS]
    if bad_skip:
        print(f"[runner] unknown --except task(s): {', '.join(bad_skip)}")
        print(f"[runner] known tasks: {', '.join(ALL_TASKS)}")
        return 2
    wanted = [name for name in wanted if name not in skipped]
    if not wanted:
        print("[runner] nothing left to run after --except")
        return 2
    churn_iterations, churn_label = resolve_churn_scale(args.churn_scale)

    original_stdout = sys.stdout
    ui_setup(original_stdout)
    UI.show_runs = args.show_runs
    results_log = None
    if args.results:
        results_dir = Path(args.results)
        results_dir.mkdir(parents=True, exist_ok=True)
        meta = [
            f"invoked: {datetime.now().isoformat(timespec='seconds')}",
            f"argv: {sys.argv}",
            f"cwd: {os.getcwd()}",
            f"runner: python {platform.python_version()} ({sys.executable})",
            f"machine: {platform.platform()}",
            f"string-churn scale: {churn_label} ({churn_iterations} iterations)",
            f"repetitions: {args.reps} (hello-world: {args.hello_reps or args.reps})",
            *cp3c_provenance(),
        ]
        (results_dir / "meta.txt").write_text("\n".join(meta) + "\n", encoding="utf-8")
        results_log = open(results_dir / "run.txt", "w", encoding="utf-8", newline="")
        sys.stdout = Tee(original_stdout, results_log)

    completed = False
    try:
        probes = [
            ("g++", ["g++", "--version"]), ("rustc", ["rustc", "--version"]),
            ("cargo", ["cargo", "--version"]),
            ("go", ["go", "version"]), ("node", ["node", "--version"]),
            ("python", [sys.executable, "--version"]),
            ("java", ["java", "-version"]), ("javac", ["javac", "-version"]),
            ("cmake", ["cmake", "--version"]),
            *([("cp3c", [str(cp3c), "version"])] if CP3C_OK
              else [("cp3c", ["python", "-c", "import sys; sys.exit(1)"])]),
            ("dotnet", ["dotnet", "--version"]), ("goose", [str(GOOSE_VENDORED), "--help"]),
        ]
        print_header(platform.processor() or platform.machine(), probes, args.reps)
        waiting = time_wait_count()
        if waiting is not None and waiting > 4000:
            print_time_wait_warning(waiting)

        def present(language: str, server: bool = False) -> bool:
            if language == "cp3":
                return CP3C_OK and cp3c is not None and cp3c.exists()
            if language in ("goose", "dotnet"):
                return have(language)
            if language == "js":
                return have("node")
            if language == "js-fastify":
                return have("node") and (_find_task_dir("health-server") / "js" / "fastify").exists()
            if language == "python":
                return True
            if language == "java":
                return have("java") and have("javac")
            if language == "rust" and server:
                return have("cargo")
            return have({"cpp": "g++", "rust": "rustc", "go": "go"}[language])

        task_total = sum(1 for name in ALL_TASKS if name in wanted)
        task_index = 0

        global CURRENT_LANGUAGES
        for task in SERVER_TASKS:
            if task not in wanted:
                continue
            task_index += 1
            task_languages = COMPUTE_LANGUAGES if task in NEW_SERVER_TASKS else SERVER_LANGUAGES
            CURRENT_LANGUAGES = task_languages
            # Network/server trials always run once per language, whatever
            # --reps says (compute trials still honor it): repeating them
            # would multiply their (already long) cost without adding
            # information beyond the repeated health-style trials.
            reps_eff = 1
            rows = []
            for language in task_languages:
                if not present(language, server=task not in NEW_SERVER_TASKS):
                    announce_skip(language)
                    GATE_NOT_RUN.append(f"{task}: {language}: toolchain not available")
                    continue
                announce_run(task, language, task_index, task_total, reps_eff)
                rows.append(run_server_repeated(
                    language, task, reps_eff, args.latency, args.warmup,
                    args.seconds, args.concurrency,
                    clients=args.clients, single_clients=args.single_clients))
            record_task(task, lambda: print_server_table(task, rows))

        for task in COMPUTE_TASKS:
            if task not in wanted:
                continue
            if not _task_exists(task):
                print(f"  {g('info')} {task}: pending (no cases folder yet) -- skipped")
                continue
            task_index += 1
            CURRENT_LANGUAGES = COMPUTE_LANGUAGES
            extra: tuple[str, ...] = ()
            cp3_entry = None
            expected = EXPECTED.get(task)
            reps = args.reps
            if task == "hello-world":
                reps = args.hello_reps or args.reps
                header = (f"expected = {EXPECTED[task]} | spawn -> exit wall time; "
                          f"{reps} runs")
            elif task == "dev-reload" or task == "giant-repo-dev-reload":
                reps = args.hello_reps or args.reps
                header = (f"expected = {EXPECTED[task]} | one edit -> build -> rerun cycle; "
                          f"median/best/p95 across {reps} alternating edits")
            elif task == "string-churn":
                extra = (str(churn_iterations),)
                if churn_iterations != CHURN_DEFAULT_ITERATIONS:
                    cp3_entry = prepare_cp3_churn_variant(CASES / task / "cp3", churn_iterations)
                expected = CHURN_EXPECTED.get(churn_iterations)
                oracle_text = expected if expected is not None else "cross-check only (custom scale)"
                header = (f"expected = {oracle_text} | scale: {churn_label} "
                          f"({churn_iterations} iterations)")
            elif task in ("compute-single", "compute-single-int"):
                header = f"expected = {EXPECTED[task]} (total Collatz steps for 1..1,000,000)"
            elif task == "compute-multi":
                header = f"expected = {EXPECTED[task]} (same total split across all cores)"
            elif task == "json-roundtrip":
                header = (f"expected = {EXPECTED[task]} | 20,000 parse+stringify "
                          f"round trips of one 310-byte record")
            elif task == "async-fanout":
                header = (f"expected = {EXPECTED[task]} | 10,000-timer fan-out joined "
                          f"at once, then 10,000 chained awaits")
            elif task == "binary-trees":
                header = (f"expected = {EXPECTED[task]} | full binary trees to depth 13, "
                          f"recursive build and check")
            elif task == "map-churn":
                header = (f"expected = {EXPECTED[task]} | 100,000-key hash map, "
                          f"delete/reinsert/update churn")
            elif task == "utf8-text":
                header = (f"expected = {EXPECTED[task]} | 417,792-byte UTF-8 text, "
                          f"32 manual decode rounds")
            elif task == "regex-scan":
                header = (f"expected = {EXPECTED[task]} | 240,000-byte text, "
                          f"global [0-9]+ scan, 8 rounds")
            elif task == "json-parse-large":
                header = (f"expected = {EXPECTED[task]} | 204,472-byte JSON record, "
                          f"20 parse rounds")
            elif task == "deep-recursion":
                header = (f"expected = {EXPECTED[task]} | 5,000-deep recursion, "
                          f"200 rounds")
            elif task == "exception-cost":
                header = (f"expected = {EXPECTED[task]} | 1,000,000 throw/catch vs "
                          f"sentinel-return iterations")
            elif task == "file-big":
                header = (f"expected = {EXPECTED[task]} | 8 MiB file, "
                          f"8 write/read rounds")
            else:
                _exp = EXPECTED.get(task)
                header = (f"expected = {_exp} | cross-language checksum" if _exp is not None
                          else f"cross-check only (no oracle yet) | {task}")
                expected = _exp
            rows = []
            omitted = TASK_OMIT_LANGUAGES.get(task, {})
            task_base = _find_task_dir(task) if _REGISTRY_OK else (CASES / task)
            for language in COMPUTE_LANGUAGES:
                if language in omitted:
                    announce_omit(task, language, omitted[language])
                    continue
                if language == "goose" and not (task_base / "goose" / "main.goose").is_file():
                    # goose entries are authored per task; a task without one
                    # must not show up as a build failure.
                    announce_omit(task, language, "goose entry not authored for this task yet")
                    continue
                if not present(language):
                    announce_skip(language)
                    GATE_NOT_RUN.append(f"{task}: {language}: toolchain not available")
                    continue
                announce_run(task, language, task_index, task_total, reps)
                if task == "dev-reload" or task == "giant-repo-dev-reload":
                    rows.append(run_dev_reload_trial(language, task, reps, cp3c))
                else:
                    rows.append(run_compute_trial(language, task, reps, cp3c,
                                                  extra=extra, cp3_entry=cp3_entry,
                                                  expected=expected))
            if task == "hello-world":
                record_task(task, lambda: print_hello_table(task, rows, header, expected=expected))
            else:
                record_task(task, lambda: print_compute_table(task, rows, header, expected=expected))

        print_gate()
        completed = True
    finally:
        live_clear()
        if results_log is not None:
            sys.stdout = original_stdout
            results_log.close()
        if TASK_SECTIONS:
            try:
                write_task_sections(TASK_SECTIONS, sys.argv)
            except Exception as exc:
                print(f"[runner] results.md sections not updated: {exc}", file=original_stdout)

    if GATE_BLOCKERS:
        return 1
    if args.strict and GATE_WARNINGS:
        return 1
    return 0


if __name__ == "__main__":
    try:
        sys.exit(main())
    except KeyboardInterrupt:
        for proc in LOAD_PROCS:
            try:
                proc.kill()
            except OSError:
                pass
        live_clear()
        print("\n  interrupted (Ctrl+C): servers and load clients stopped; finished tests were saved to results.md")
        sys.exit(130)
