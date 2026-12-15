#!/usr/bin/env python3
# =============================================================================
# tests/scale/run_scale_gates.py - scale / acceptance gates for the cp3
# concurrency work (the designs' gates that golden-output tests cannot
# express). Standalone runner, Python 3 stdlib only, modelled on the
# subprocess conventions of tests/network/run_network_suite.py
# (timeout-bounded subprocess.run / tracked Popen servers, terminate ->
# tree-kill escalation, wait-for-port readiness, one JSON evidence
# document, nonzero exit unless every executed gate passes).
#
# Gates
# -----
#   scale    examples/server-multithreaded (reused as-is, via
#            `cp3c run src/index.cp3 -- <N>`) at each --workers count:
#            startup -> load -> shutdown, repeated cycles (5 per count,
#            3 at N=50; --cycles overrides). Per cycle: startup ms
#            (spawn -> first HTTP 200), process-tree RSS and thread
#            count at ready, RSS/worker, sequential /counter load plus
#            a concurrent /healthz burst, and a distribution probe:
#            with N>1 workers a single serving listener returns a
#            strictly monotonic 1..hits counter sequence, while real
#            distribution shows repeated per-worker values. On Windows
#            the current build collapses N>1 binds onto one effective
#            listener (see examples/server-multithreaded/README.md
#            "Windows distribution caveat"), so N>1 cycles honestly
#            FAIL the distribution sub-check until the common-port
#            distribution work lands and is proven; startup/load/
#            shutdown sub-results are still recorded per cycle.
#   hammer   Generic HTTP hammer probe: --hammer-concurrency (default
#            20) threads hammer one URL for --hammer-seconds (default
#            10s) per round x3 (--cycles overrides rounds). This is the
#            TechEmpower `/cached-queries?queries=20` entry pattern
#            expressed as a probe against a running server URL
#            (--hammer-url / $SCALE_HAMMER_URL, default path
#            /cached-queries?queries=20). With no external URL the
#            harness boots server-multithreaded itself and hammers
#            /healthz (or --hammer-path). Records requests, transport
#            errors, status counts, latency percentiles, rps.
#   counts   Redis CLIENT LIST / PostgreSQL pg_stat_activity connection
#            counts: baseline -> (+1 positive-control connection held
#            by the harness: count must rise by exactly 1) -> server
#            run -> after shutdown return-to-baseline. Sources, in
#            order: external URLs from $SCALE_REDIS_URL / $SCALE_PG_URL
#            (RESP over a socket for Redis; a `psql` binary if present
#            for PostgreSQL), else harness-started Docker containers
#            with unique per-run names (redis:7-alpine, postgres:17,
#            sampled via `docker exec` only on those exact names).
#            The harness NEVER touches containers it did not start.
#            Note: examples/server-multithreaded has no external
#            clients, so its correct during-run delta is 0; this gate
#            proves the measurement pipeline (positive control) and
#            return-to-baseline on both services. Per-worker pooling
#            counts need a client-bearing fixture/app.
#   leak     OS thread count + open-socket count of the server process
#            tree: at ready, after a load burst + idle settle, and
#            after shutdown (pids gone, port refuses, no LISTENING
#            socket on the port), across 3 fresh cycles. Windows
#            methodology (stdlib ctypes only): Toolhelp32 snapshot for
#            process tree + per-process thread counts, psapi
#            GetProcessMemoryInfo for working sets, iphelp
#            GetExtendedTcpTable (AF_INET, OWNER_PID_ALL, plus
#            best-effort AF_INET6) for sockets owned by tree pids,
#            with a `netstat -ano` parse as fallback. POSIX: /proc
#            scan / status. Unavailable metrics are reported, not
#            invented: the affected sub-check is BLOCKED.
#   msg      Per-sender FIFO verification (cases/msg/): a supervisor
#            spawns N file-workers over the EXISTING Worker typed
#            channel; each sends M sequenced messages; the supervisor
#            verifies per-sender order (zero loss/dup/reorder) and the
#            harness independently recomputes the expected totals from
#            the fixture's printed SENDER/SUMMARY lines.
#   atomics  Cross-worker shared counter via the locked design API
#            (std/concurrency SharedResource.getOrCreate +
#            Atomics.add/load; cases/atomics/): N workers perform a
#            known mixed add/sub sequence; the final total must be
#            EXACTLY N*(adds-subs). EXPECTED BLOCKED until that API
#            lands: the gate scans src/std for the symbols in
#            non-comment code and runs `cp3c check` on the fixture,
#            reporting BLOCKED with both evidences (at time of
#            writing: CP3304 "module 'std/concurrency' does not export
#            'Atomics' / 'SharedResource'" from the binary, while
#            SharedResource sema is landing in-tree unbuilt and
#            Atomics does not exist yet). If the symbols land but the
#            fixture no longer compiles against them, that is an
#            honest FAIL with the compiler evidence (fixture needs
#            alignment to the landed surface).
#
# CLI
# ---
#   --gate <scale|hammer|counts|leak|msg|atomics|all>  (default all)
#   --workers <list>   comma list, default "1,2,20,50". `scale` runs
#                      every count; `msg`/`atomics` run every count;
#                      `leak`/`hammer`(self-booted)/`counts` use the
#                      second value if present else the first (so a
#                      bare `--workers 2` pins every gate to 2).
#   --cycles <int>     override cycle/round counts (scale cycles per
#                      worker count; hammer rounds; leak cycles).
#   --cp3c <path>      default build/windows-release/bin/cp3c.exe
#                      (build/bin/cp3c.exe off Windows).
#   --out <file>       also write the JSON evidence document there.
#   --allow-blocked    exit 0 when the only non-PASS gates are BLOCKED.
#   Gate-specific: --startup-timeout, --hammer-url, --hammer-path,
#   --hammer-seconds, --hammer-concurrency, --msg-per-worker,
#   --msg-timeout, --counts-mode {auto,docker,external}.
#
# Output: human progress goes to stderr; exactly one JSON evidence
# document goes to stdout (and to --out). Exit codes: 0 = every
# executed gate PASS (or BLOCKED-only with --allow-blocked);
# 1 = at least one FAIL; 2 = no FAIL but at least one BLOCKED without
# --allow-blocked (argparse errors also exit 2).
#
# Process safety: the harness only ever signals processes it spawned
# itself (tracked Popen objects and their recorded descendant pids,
# killed by exact pid with `taskkill /PID <pid> /T /F` on Windows) and
# only ever removes Docker containers it started under unique names.
# No name-based process kills, no indefinite waits: every spawn,
# probe, hammer thread and verifier run has a deadline.
# =============================================================================
from __future__ import annotations

import argparse
import ctypes
import http.client
import json
import os
import re
import secrets
import shutil
import socket
import subprocess
import sys
import threading
import time
import traceback
import urllib.parse
from dataclasses import dataclass, field
from datetime import datetime, timezone
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]
CASES = HERE / "cases"
EXAMPLE_DIR = ROOT / "examples" / "server-multithreaded"
EXAMPLE_ENTRY = "src/index.cp3"
IS_WINDOWS = os.name == "nt"
EXE = ".exe" if IS_WINDOWS else ""
DEFAULT_CP3C = (ROOT / "build" / "windows-release" / "bin" / f"cp3c{EXE}"
                if IS_WINDOWS else ROOT / "build" / "bin" / f"cp3c{EXE}")
GATE_ORDER = ["msg", "atomics", "scale", "leak", "hammer", "counts"]
DEFAULT_WORKERS = [1, 2, 20, 50]

# Docker images for G-counts (already present locally on the dev box;
# a pull is attempted with a bounded timeout if missing).
REDIS_IMAGE = "redis:7-alpine"
PG_IMAGE = "postgres:17"
PG_USER = "scaleprobe"
PG_DB = "scaleprobe"
PG_PASSWORD = "scaleprobe"


def log(text: str) -> None:
    print(text, file=sys.stderr, flush=True)


def now_iso() -> str:
    return datetime.now(timezone.utc).isoformat(timespec="seconds")


def elapsed_ms(start: float) -> float:
    return round((time.monotonic() - start) * 1000.0, 1)


# =============================================================================
# small helpers
# =============================================================================
def free_port() -> int:
    """Ask the OS for an ephemeral port (bind 0), then release it."""
    with socket.socket(socket.AF_INET, socket.SOCK_STREAM) as sock:
        sock.bind(("127.0.0.1", 0))
        return int(sock.getsockname()[1])


def port_accepting(port: int, timeout: float = 0.4) -> bool:
    try:
        with socket.create_connection(("127.0.0.1", port), timeout=timeout):
            return True
    except OSError:
        return False


def http_get_port(port: int, path: str, timeout: float = 5.0):
    """One fresh-connection GET to 127.0.0.1:<port>. Returns
    (status|None, body, elapsed_ms, error|None)."""
    start = time.monotonic()
    conn = http.client.HTTPConnection("127.0.0.1", port, timeout=timeout)
    try:
        conn.request("GET", path, headers={"Connection": "close"})
        resp = conn.getresponse()
        body = resp.read().decode("utf-8", "replace")
        return resp.status, body, elapsed_ms(start), None
    except (OSError, http.client.HTTPException, TimeoutError) as exc:
        return None, "", elapsed_ms(start), f"{type(exc).__name__}: {exc}"
    finally:
        conn.close()


def http_get_url(url: str, timeout: float = 10.0):
    """One fresh-connection GET to an absolute http(s) URL."""
    start = time.monotonic()
    parts = urllib.parse.urlsplit(url)
    path = parts.path or "/"
    if parts.query:
        path += "?" + parts.query
    conn_cls = (http.client.HTTPSConnection if parts.scheme == "https"
                else http.client.HTTPConnection)
    conn = conn_cls(parts.hostname, parts.port or (443 if parts.scheme == "https" else 80),
                    timeout=timeout)
    try:
        conn.request("GET", path, headers={"Connection": "close"})
        resp = conn.getresponse()
        body = resp.read().decode("utf-8", "replace")
        return resp.status, body, elapsed_ms(start), None
    except (OSError, http.client.HTTPException, TimeoutError) as exc:
        return None, "", elapsed_ms(start), f"{type(exc).__name__}: {exc}"
    finally:
        conn.close()


def parse_counter_value(body: str):
    try:
        value = json.loads(body).get("counter")
        return int(value) if isinstance(value, (int, float)) else None
    except (ValueError, AttributeError):
        return None


def percentile(sorted_values: list, pct: float):
    if not sorted_values:
        return None
    index = min(len(sorted_values) - 1, int(round(pct / 100.0 * (len(sorted_values) - 1))))
    return sorted_values[index]


def first_error_lines(text: str, limit: int = 3) -> list:
    lines = []
    for raw in (text or "").replace("\r\n", "\n").split("\n"):
        stripped = raw.strip()
        if "error:" in stripped or stripped.startswith("error"):
            lines.append(re.sub(r"\s+", " ", stripped)[:300])
            if len(lines) >= limit:
                break
    if not lines:
        for raw in (text or "").replace("\r\n", "\n").split("\n"):
            if raw.strip():
                lines.append(raw.strip()[:300])
                break
    return lines


# =============================================================================
# process-tree metrics (Windows ctypes; POSIX /proc fallback)
# =============================================================================
_SNAPSHOT_CACHE = {"at": 0.0, "rows": None}


def snapshot_processes(force: bool = False):
    """All processes as [{pid, ppid, threads, name}]. Windows: Toolhelp32.
    POSIX: /proc. None when unavailable."""
    now = time.monotonic()
    if not force and _SNAPSHOT_CACHE["rows"] is not None and now - _SNAPSHOT_CACHE["at"] < 0.25:
        return _SNAPSHOT_CACHE["rows"]
    rows = None
    if IS_WINDOWS:
        rows = _snapshot_windows()
    else:
        rows = _snapshot_posix()
    _SNAPSHOT_CACHE.update(at=now, rows=rows)
    return rows


def _snapshot_windows():
    try:
        kernel32 = ctypes.windll.kernel32
        TH32CS_SNAPPROCESS = 0x00000002

        class PROCESSENTRY32W(ctypes.Structure):
            _fields_ = [
                ("dwSize", ctypes.c_ulong), ("cntUsage", ctypes.c_ulong),
                ("th32ProcessID", ctypes.c_ulong), ("th32DefaultHeapID", ctypes.c_void_p),
                ("th32ModuleID", ctypes.c_ulong), ("cntThreads", ctypes.c_ulong),
                ("th32ParentProcessID", ctypes.c_ulong), ("pcPriClassBase", ctypes.c_long),
                ("dwFlags", ctypes.c_ulong), ("szExeFile", ctypes.c_wchar * 260),
            ]

        snap = kernel32.CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0)
        if snap in (0, -1):
            return None
        rows = []
        entry = PROCESSENTRY32W()
        entry.dwSize = ctypes.sizeof(entry)
        ok = kernel32.Process32FirstW(snap, ctypes.byref(entry))
        while ok:
            rows.append({"pid": int(entry.th32ProcessID), "ppid": int(entry.th32ParentProcessID),
                         "threads": int(entry.cntThreads), "name": entry.szExeFile})
            entry.dwSize = ctypes.sizeof(entry)
            ok = kernel32.Process32NextW(snap, ctypes.byref(entry))
        kernel32.CloseHandle(snap)
        return rows
    except (OSError, AttributeError):
        return None


def _snapshot_posix():
    rows = []
    try:
        for name in os.listdir("/proc"):
            if not name.isdigit():
                continue
            try:
                stat = Path(f"/proc/{name}/stat").read_text(encoding="utf-8", errors="replace")
                after = stat[stat.rfind(")") + 2:].split()
                ppid = int(after[1])
                threads = int(after[17])
                comm = stat[stat.find("(") + 1:stat.rfind(")")]
                rows.append({"pid": int(name), "ppid": ppid, "threads": threads, "name": comm})
            except (OSError, ValueError, IndexError):
                continue
        return rows
    except OSError:
        return None


def process_tree_pids(root_pid: int) -> list:
    """Root pid plus all descendants (BFS over a fresh snapshot)."""
    rows = snapshot_processes(force=True)
    if rows is None:
        return [root_pid] if pid_alive(root_pid) else []
    children = {}
    alive = set()
    for row in rows:
        alive.add(row["pid"])
        children.setdefault(row["ppid"], []).append(row["pid"])
    if root_pid not in alive:
        return []
    order = [root_pid]
    queue = [root_pid]
    while queue:
        current = queue.pop(0)
        for child in children.get(current, []):
            order.append(child)
            queue.append(child)
    return order


def pid_alive(pid: int) -> bool:
    rows = snapshot_processes()
    if rows is not None:
        return any(row["pid"] == pid for row in rows)
    if not IS_WINDOWS:
        return os.path.exists(f"/proc/{pid}")
    return False


def _working_set_windows(pid: int):
    """(working_set_bytes, private_bytes) via psapi, or (None, None)."""
    try:
        kernel32 = ctypes.windll.kernel32
        PROCESS_QUERY_INFORMATION = 0x0400
        PROCESS_VM_READ = 0x0010

        class PROCESS_MEMORY_COUNTERS(ctypes.Structure):
            _fields_ = [
                ("cb", ctypes.c_ulong), ("PageFaultCount", ctypes.c_ulong),
                ("PeakWorkingSetSize", ctypes.c_size_t), ("WorkingSetSize", ctypes.c_size_t),
                ("QuotaPeakPagedPoolUsage", ctypes.c_size_t), ("QuotaPagedPoolUsage", ctypes.c_size_t),
                ("QuotaPeakNonPagedPoolUsage", ctypes.c_size_t), ("QuotaNonPagedPoolUsage", ctypes.c_size_t),
                ("PagefileUsage", ctypes.c_size_t), ("PeakPagefileUsage", ctypes.c_size_t),
            ]

        handle = kernel32.OpenProcess(PROCESS_QUERY_INFORMATION | PROCESS_VM_READ, False, pid)
        if not handle:
            return None, None
        try:
            counters = PROCESS_MEMORY_COUNTERS()
            counters.cb = ctypes.sizeof(counters)
            for lib_name in ("psapi", "kernel32"):
                try:
                    lib = getattr(ctypes.windll, lib_name)
                    fn = getattr(lib, "GetProcessMemoryInfo", None) or getattr(lib, "K32GetProcessMemoryInfo", None)
                except AttributeError:
                    fn = None
                if fn and fn(handle, ctypes.byref(counters), ctypes.sizeof(counters)):
                    return int(counters.WorkingSetSize), int(counters.PagefileUsage)
            return None, None
        finally:
            kernel32.CloseHandle(handle)
    except (OSError, AttributeError):
        return None, None


def _working_set_posix(pid: int):
    try:
        for line in Path(f"/proc/{pid}/status").read_text(encoding="utf-8", errors="replace").splitlines():
            if line.startswith("VmRSS:"):
                return int(line.split()[1]) * 1024, None
    except (OSError, ValueError, IndexError):
        pass
    return None, None


def tree_metrics(root_pid: int):
    """Threads + memory summed over the root's process tree.

    Methodology: Toolhelp32 snapshot (per-process thread counts) +
    psapi GetProcessMemoryInfo working sets on Windows; /proc on
    POSIX. Workers in server-multithreaded are threads of ONE server
    process, so tree totals are dominated by that process; the tree
    shape also covers the `cp3c run` wrapper -> built-exe chain.
    Returns None when no snapshot is obtainable."""
    pids = process_tree_pids(root_pid)
    if not pids:
        return None
    rows = snapshot_processes() or []
    by_pid = {row["pid"]: row for row in rows}
    total_threads = 0
    total_ws = 0
    total_private = 0
    per_pid = []
    ws_known = False
    for pid in pids:
        threads = by_pid.get(pid, {}).get("threads")
        if threads is not None:
            total_threads += threads
        ws, private = (_working_set_windows(pid) if IS_WINDOWS else _working_set_posix(pid))
        if ws is not None:
            ws_known = True
            total_ws += ws
            if private is not None:
                total_private += private
        per_pid.append({"pid": pid, "name": by_pid.get(pid, {}).get("name"),
                        "threads": threads, "working_set_bytes": ws})
    return {
        "pids": pids,
        "threads": total_threads,
        "working_set_bytes": total_ws if ws_known else None,
        "private_bytes": total_private if (ws_known and total_private) else None,
        "per_pid": per_pid,
        "methodology": ("Toolhelp32 snapshot thread counts + psapi GetProcessMemoryInfo "
                        "working sets, summed over the spawned process tree"
                        if IS_WINDOWS else "/proc stat threads + VmRSS over the spawned tree"),
    }


class _MibTcpRowOwnerPid(ctypes.Structure):
    _fields_ = [("dwState", ctypes.c_ulong), ("dwLocalAddr", ctypes.c_ulong),
                ("dwLocalPort", ctypes.c_ulong), ("dwRemoteAddr", ctypes.c_ulong),
                ("dwRemotePort", ctypes.c_ulong), ("dwOwningPid", ctypes.c_ulong)]


def _decode_mib_port(raw: int) -> int:
    # dwLocalPort stores the port in network byte order in the low word.
    return ((raw & 0xFF) << 8) | ((raw >> 8) & 0xFF)


def _tcp_table_windows(address_family: int):
    """Rows of MIB_TCPTABLE_OWNER_PID[_ALL] via iphelp GetExtendedTcpTable.
    Returns list of (state, local_port, owning_pid) or None on failure.
    Table class 5 (TCP_TABLE_OWNER_PID_ALL): verified live on this SDK by
    locating the harness's own listening socket -- class 4 returned the
    owner-pid-only subset (no LISTEN rows)."""
    try:
        iphelp = ctypes.WinDLL("iphlpapi")
        size = ctypes.c_ulong(0)
        fn = iphelp.GetExtendedTcpTable
        fn.argtypes = [ctypes.c_void_p, ctypes.POINTER(ctypes.c_ulong), ctypes.c_bool,
                       ctypes.c_ulong, ctypes.c_ulong, ctypes.c_ulong]
        fn.restype = ctypes.c_ulong
        ret = fn(None, ctypes.byref(size), False, address_family, 5, 0)
        if ret != 122 or size.value == 0:  # ERROR_INSUFFICIENT_BUFFER
            return None
        buffer = ctypes.create_string_buffer(size.value)
        ret = fn(buffer, ctypes.byref(size), False, address_family, 5, 0)
        if ret != 0:
            return None
        count = ctypes.cast(buffer, ctypes.POINTER(ctypes.c_ulong)).contents.value
        base = ctypes.addressof(buffer) + ctypes.sizeof(ctypes.c_ulong)
        rows = []
        row_size = ctypes.sizeof(_MibTcpRowOwnerPid) if address_family == 2 else None
        if address_family == 2:
            for index in range(count):
                row = ctypes.cast(base + index * row_size,
                                  ctypes.POINTER(_MibTcpRowOwnerPid)).contents
                rows.append((int(row.dwState), _decode_mib_port(int(row.dwLocalPort)),
                             int(row.dwOwningPid)))
            return rows

        class MibTcp6Row(ctypes.Structure):
            _fields_ = [("dwState", ctypes.c_ulong), ("ucLocalAddr", ctypes.c_ubyte * 16),
                        ("dwLocalScopeId", ctypes.c_ulong), ("dwLocalPort", ctypes.c_ulong),
                        ("ucRemoteAddr", ctypes.c_ubyte * 16), ("dwRemoteScopeId", ctypes.c_ulong),
                        ("dwRemotePort", ctypes.c_ulong), ("dwOwningPid", ctypes.c_ulong)]

        stride = ctypes.sizeof(MibTcp6Row)
        for index in range(count):
            row = ctypes.cast(base + index * stride, ctypes.POINTER(MibTcp6Row)).contents
            rows.append((int(row.dwState), _decode_mib_port(int(row.dwLocalPort)),
                         int(row.dwOwningPid)))
        return rows
    except (OSError, AttributeError, ValueError):
        return None


def _tcp_rows_netstat():
    """Fallback: parse `netstat -ano` (Windows). Rows: (state_text, local_port, pid)."""
    try:
        proc = subprocess.run(["netstat", "-ano"], capture_output=True, encoding="utf-8",
                              errors="replace", timeout=30)
    except (OSError, subprocess.TimeoutExpired):
        return None
    rows = []
    for line in (proc.stdout or "").splitlines():
        parts = line.split()
        if len(parts) >= 5 and parts[0] == "TCP" and parts[1].endswith(tuple("0123456789")):
            try:
                local_port = int(parts[1].rsplit(":", 1)[1].rsplit("]", 1)[-1])
                pid = int(parts[4])
            except (ValueError, IndexError):
                continue
            rows.append(((parts[3] if len(parts) > 3 else ""), local_port, pid))
    return rows


def tcp_counts_for_pids(pids):
    """Open TCP sockets owned by the given pids.

    Windows: GetExtendedTcpTable(owner-pid-all) for AF_INET and,
    best-effort, AF_INET6; `netstat -ano` parse as fallback when the
    ctypes path yields nothing. Returns None when no method works
    (callers must report BLOCKED for the socket sub-check, not guess).
    """
    wanted = set(pids)
    if IS_WINDOWS:
        rows4 = _tcp_table_windows(2)
        rows6 = _tcp_table_windows(23)
        if rows4 is not None:
            mine = [(s, p, pid) for (s, p, pid) in rows4 if pid in wanted]
            mine6 = [(s, p, pid) for (s, p, pid) in (rows6 or []) if pid in wanted]
            return {
                "total": len(mine) + len(mine6),
                "ipv4": len(mine), "ipv6": len(mine6),
                "listening_ports": sorted({p for (s, p, _pid) in mine + mine6 if s == 2}),
                "methodology": "iphelp GetExtendedTcpTable TCP_TABLE_OWNER_PID_ALL "
                               "(AF_INET + best-effort AF_INET6), rows filtered by owning pid",
            }
        fallback = _tcp_rows_netstat()
        if fallback is not None:
            mine = [(s, p, pid) for (s, p, pid) in fallback if pid in wanted]
            return {"total": len(mine), "ipv4": len(mine), "ipv6": 0,
                    "listening_ports": sorted({p for (s, p, _pid) in mine if str(s) == "LISTENING"}),
                    "methodology": "netstat -ano parse, rows filtered by owning pid "
                                   "(GetExtendedTcpTable unavailable)"}
        return None
    return None  # POSIX pid-scoped socket attribution not implemented; honest None.


# =============================================================================
# spawned-process management (exact pids only)
# =============================================================================
class OutputCollector:
    """Daemon reader thread draining a Popen's merged stdout/stderr."""

    def __init__(self, proc):
        self.lines: list = []
        self._lock = threading.Lock()
        self._thread = threading.Thread(target=self._drain, args=(proc,),
                                        name="scale-gate-output", daemon=True)
        self._thread.start()

    def _drain(self, proc) -> None:
        try:
            for line in proc.stdout:  # type: ignore[union-attr]
                with self._lock:
                    if len(self.lines) < 20000:
                        self.lines.append(line.rstrip("\r\n"))
        except (ValueError, OSError):
            pass

    def snapshot(self) -> list:
        with self._lock:
            return list(self.lines)

    def tail(self, count: int = 40) -> str:
        return "\n".join(self.snapshot()[-count:])

    def join(self, timeout: float = 3.0) -> None:
        self._thread.join(timeout=timeout)


SPAWNED_PROCS: list = []          # every Popen this harness started
SPAWNED_CONTAINERS: list = []     # every docker container name it started


def register_proc(proc) -> None:
    SPAWNED_PROCS.append(proc)


def kill_tree(proc, grace: float = 4.0) -> dict:
    """Terminate exactly the process tree rooted at a harness-spawned
    Popen. Escalation: terminate() -> `taskkill /PID <root> /T /F` ->
    per-recorded-descendant taskkill -> kill(). Descendants are
    snapshotted BEFORE any signal so stragglers can be swept by exact
    pid. Never kills by process name."""
    evidence = {"root_pid": proc.pid, "methods": [], "remaining_pids": []}
    known = process_tree_pids(proc.pid) or [proc.pid]
    evidence["known_pids"] = known
    if proc.poll() is None:
        try:
            proc.terminate()
            evidence["methods"].append("terminate(root)")
            proc.wait(timeout=grace)
        except subprocess.TimeoutExpired:
            pass
        except OSError as exc:
            evidence["methods"].append(f"terminate failed: {exc}")
    if proc.poll() is None or any(pid_alive(pid) for pid in known):
        if IS_WINDOWS:
            for target in [proc.pid] + [pid for pid in known if pid != proc.pid and pid_alive(pid)]:
                try:
                    done = subprocess.run(["taskkill", "/PID", str(target), "/T", "/F"],
                                          capture_output=True, timeout=30)
                    evidence["methods"].append(
                        f"taskkill /PID {target} /T /F rc={done.returncode}")
                except (OSError, subprocess.TimeoutExpired) as exc:
                    evidence["methods"].append(f"taskkill {target} failed: {exc}")
        try:
            proc.wait(timeout=10)
        except subprocess.TimeoutExpired:
            pass
    if proc.poll() is None:
        try:
            proc.kill()
            evidence["methods"].append("kill(root)")
            proc.wait(timeout=5)
        except (OSError, subprocess.TimeoutExpired) as exc:
            evidence["methods"].append(f"kill failed: {exc}")
    evidence["remaining_pids"] = [pid for pid in known if pid_alive(pid)]
    evidence["root_exited"] = proc.poll() is not None
    return evidence


def sweep_all_spawned() -> None:
    for proc in reversed(SPAWNED_PROCS):
        try:
            if proc.poll() is None:
                kill_tree(proc)
        except Exception:  # noqa: BLE001 - cleanup must never raise
            pass
    for name in list(SPAWNED_CONTAINERS):
        docker_remove_container(name)


def run_and_collect(argv, cwd, timeout: float, env=None):
    """Run a short-lived command with a hard deadline; returns
    (returncode|None, stdout, stderr, timed_out). On timeout the
    exact spawned tree is killed."""
    start = time.monotonic()
    try:
        proc = subprocess.Popen(argv, cwd=str(cwd), env=env,
                                stdout=subprocess.PIPE, stderr=subprocess.PIPE,
                                encoding="utf-8", errors="replace")
    except OSError as exc:
        return None, "", f"could not start {argv[0]}: {exc}", False
    register_proc(proc)
    try:
        out, err = proc.communicate(timeout=timeout)
        return proc.returncode, out or "", err or "", False
    except subprocess.TimeoutExpired:
        kill_tree(proc)
        try:
            out, err = proc.communicate(timeout=10)
        except subprocess.TimeoutExpired:
            out, err = "", ""
        return None, out or "", err or "", True
    finally:
        _ = start


# =============================================================================
# server-multithreaded session helpers
# =============================================================================
@dataclass
class ServerRun:
    proc: object
    collector: OutputCollector
    port: int
    workers: int
    startup_ms: float


def start_multithreaded(cp3c: Path, workers: int, port: int, startup_timeout: float):
    """Boot examples/server-multithreaded at `workers` threads on
    `port` via `cp3c run`. Returns (ServerRun|None, detail)."""
    env = dict(os.environ)
    env["PORT"] = str(port)
    argv = [str(cp3c), "run", EXAMPLE_ENTRY, "--", str(workers)]
    start = time.monotonic()
    try:
        proc = subprocess.Popen(argv, cwd=str(EXAMPLE_DIR), env=env,
                                stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                                encoding="utf-8", errors="replace", bufsize=1)
    except OSError as exc:
        return None, f"could not spawn cp3c: {exc}"
    register_proc(proc)
    collector = OutputCollector(proc)
    deadline = start + startup_timeout
    while time.monotonic() < deadline:
        if proc.poll() is not None:
            collector.join(2)
            return None, (f"process exited rc={proc.returncode} before ready; "
                          f"output tail: {' | '.join(collector.snapshot()[-4:])[:600]}")
        status, _body, _ms, error = http_get_port(port, "/healthz", timeout=2.0)
        if status == 200:
            return ServerRun(proc, collector, port, workers, elapsed_ms(start)), "ready"
        _ = error
        time.sleep(0.1)
    tail = " | ".join(collector.snapshot()[-4:])[:600]
    kill_tree(proc)
    collector.join(2)
    return None, f"not ready within {startup_timeout:g}s on port {port}; tail: {tail}"


def counter_load(port: int, hits: int):
    """Sequential fresh-connection GET /counter. Returns
    (values, errors) with values in arrival order."""
    values = []
    errors = 0
    for _ in range(hits):
        status, body, _ms, error = http_get_port(port, "/counter", timeout=10.0)
        value = parse_counter_value(body) if status == 200 else None
        if value is None:
            errors += 1
            _ = error
        else:
            values.append(value)
    return values, errors


def burst_load(port: int, path: str, threads: int, per_thread: int, timeout_each: float = 10.0):
    """Concurrent fresh-connection GETs. Returns
    {ok, errors, statuses, elapsed_ms}."""
    counts = {"ok": 0, "errors": 0}
    statuses: dict = {}
    lock = threading.Lock()

    def worker() -> None:
        for _ in range(per_thread):
            status, _body, _ms, error = http_get_port(port, path, timeout=timeout_each)
            with lock:
                if status is None:
                    counts["errors"] += 1
                else:
                    statuses[status] = statuses.get(status, 0) + 1
                    if status == 200:
                        counts["ok"] += 1
                    else:
                        counts["errors"] += 1

    start = time.monotonic()
    pool = [threading.Thread(target=worker, daemon=True, name="scale-burst") for _ in range(threads)]
    for thread in pool:
        thread.start()
    deadline = start + threads * per_thread * timeout_each + 30
    for thread in pool:
        thread.join(timeout=max(1.0, deadline - time.monotonic()))
    counts["elapsed_ms"] = elapsed_ms(start)
    counts["statuses"] = statuses
    counts["stuck_threads"] = sum(1 for t in pool if t.is_alive())
    return counts


def shutdown_server(run: ServerRun) -> dict:
    """Kill the exact tree, then verify: root gone, recorded pids
    gone, port refuses connections."""
    kill_evidence = kill_tree(run.proc)
    run.collector.join(3)
    port_closed_at = time.monotonic()
    closed = False
    while time.monotonic() - port_closed_at < 3.0:
        if not port_accepting(run.port, timeout=0.3):
            closed = True
            break
        time.sleep(0.1)
    clean_pids = all(not pid_alive(pid) for pid in kill_evidence.get("known_pids", []))
    return {
        **kill_evidence,
        "port_closed": closed,
        "known_pids_gone": clean_pids,
        "clean": bool(kill_evidence.get("root_exited") and closed and clean_pids
                      and not kill_evidence.get("remaining_pids")),
        "output_tail": run.collector.tail(15),
    }


# =============================================================================
# gate result plumbing
# =============================================================================
@dataclass
class GateResult:
    gate: str
    status: str = "FAIL"          # PASS | FAIL | BLOCKED
    summary: str = ""
    checks: list = field(default_factory=list)
    data: dict = field(default_factory=dict)
    started_at: str = field(default_factory=now_iso)
    elapsed_s: float = 0.0
    _start: float = field(default_factory=time.monotonic, repr=False)

    def check(self, cid: str, name: str, status: str, detail: str = "", data=None) -> None:
        entry = {"id": cid, "name": name, "status": status, "detail": detail}
        if data is not None:
            entry["data"] = data
        self.checks.append(entry)
        log(f"[{self.gate}] {status} {cid} {name}" + (f" - {detail}" if detail else ""))

    def finish(self, status: str, summary: str) -> "GateResult":
        self.status = status
        self.summary = summary
        self.elapsed_s = round(time.monotonic() - self._start, 1)
        log(f"[{self.gate}] => {status}: {summary} ({self.elapsed_s}s)")
        return self

    def to_dict(self) -> dict:
        return {"gate": self.gate, "status": self.status, "summary": self.summary,
                "started_at": self.started_at, "elapsed_s": round(time.monotonic() - self._start, 1) if self.elapsed_s == 0 else self.elapsed_s,
                "checks": self.checks, "data": self.data}


def pick_single(workers: list) -> int:
    """Single-N gates: second value when present (default list -> 2),
    else the only/first value."""
    return workers[1] if len(workers) > 1 else workers[0]


def require_cp3c(cp3c: Path, gate: GateResult) -> bool:
    if cp3c.is_file():
        return True
    gate.check(f"{gate.gate}.cp3c", "cp3c binary present", "FAIL",
               f"not found at {cp3c} (pass --cp3c)")
    return False


# =============================================================================
# G-scale
# =============================================================================
def gate_scale(args, cp3c: Path, workers: list) -> GateResult:
    gate = GateResult("scale")
    if not require_cp3c(cp3c, gate):
        return gate.finish("FAIL", f"cp3c missing at {cp3c}")
    if not (EXAMPLE_DIR / EXAMPLE_ENTRY).is_file():
        return gate.finish("FAIL", f"examples/server-multithreaded entry missing: {EXAMPLE_DIR / EXAMPLE_ENTRY}")
    per_n: dict = {}
    gate_failed = False
    for n in workers:
        cycles = args.cycles if args.cycles else (3 if n >= 50 else 5)
        hits = max(12, min(60, 2 * n))
        burst_threads = min(20, max(2, n))
        cycle_rows = []
        consecutive_start_failures = 0
        for cycle in range(1, cycles + 1):
            run = None
            detail = ""
            for attempt in range(2):  # one fresh-port retry on early exit
                port = free_port()
                run, detail = start_multithreaded(cp3c, n, port, args.startup_timeout)
                if run is not None:
                    break
                log(f"[scale] n={n} cycle={cycle} attempt={attempt + 1} start failed: {detail}")
            cid = f"scale.n{n}.c{cycle}"
            if run is None:
                gate.check(f"{cid}.startup", f"N={n} cycle {cycle}: startup", "FAIL", detail)
                cycle_rows.append({"cycle": cycle, "started": False, "detail": detail})
                gate_failed = True
                consecutive_start_failures += 1
                if consecutive_start_failures >= 2:
                    gate.check(f"{cid}.abort", f"N={n}: abort remaining cycles after 2 start failures",
                               "FAIL", "consecutive startup failures; skipping remaining cycles for this N")
                    break
                continue
            consecutive_start_failures = 0
            metrics_ready = tree_metrics(run.proc.pid)
            values, counter_errors = counter_load(run.port, hits)
            burst = burst_load(run.port, "/healthz", burst_threads, 3)
            # Distribution probe (fresh server, counter starts at 1 per worker):
            # one effective listener -> strictly 1..hits monotonic.
            distributed = None
            if n > 1:
                distributed = bool(values) and (len(set(values)) < len(values)
                                                or max(values) < hits)
            metrics_loaded = tree_metrics(run.proc.pid)
            stop = shutdown_server(run)
            load_ok = counter_errors == 0 and burst["errors"] == 0 and burst["stuck_threads"] == 0
            dist_ok = distributed is not False  # None (N=1) counts as ok
            cycle_ok = load_ok and dist_ok and stop["clean"]
            gate.check(f"{cid}.startup", f"N={n} cycle {cycle}: startup->ready",
                       "PASS", f"{run.startup_ms:.0f} ms on port {run.port}",
                       {"startup_ms": run.startup_ms, "port": run.port})
            gate.check(f"{cid}.load", f"N={n} cycle {cycle}: load",
                       "PASS" if load_ok else "FAIL",
                       f"/counter {len(values)}/{hits} ok (errors={counter_errors}); "
                       f"burst /healthz ok={burst['ok']} errors={burst['errors']} "
                       f"statuses={burst['statuses']} in {burst['elapsed_ms']:.0f} ms",
                       {"counter_values": values, "counter_errors": counter_errors,
                        "burst": burst})
            if n > 1:
                gate.check(f"{cid}.distribution", f"N={n} cycle {cycle}: common-port distribution",
                           "PASS" if distributed else "FAIL",
                           ("repeated per-worker counter values observed (distribution works)"
                            if distributed else
                            f"single-listener collapse: /counter strictly monotonic {values} "
                            f"at N={n} (Windows common-port distribution not in effect)"),
                           {"counter_values": values, "distributed": distributed})
            gate.check(f"{cid}.shutdown", f"N={n} cycle {cycle}: shutdown clean",
                       "PASS" if stop["clean"] else "FAIL",
                       f"methods={stop['methods']} port_closed={stop['port_closed']} "
                       f"pids_gone={stop['known_pids_gone']} remaining={stop['remaining_pids']}",
                       {"known_pids": stop.get("known_pids"), "methods": stop["methods"]})
            ws_ready = (metrics_ready or {}).get("working_set_bytes")
            cycle_rows.append({
                "cycle": cycle, "started": True, "ok": cycle_ok,
                "startup_ms": run.startup_ms, "port": run.port,
                "counter_values": values, "distributed": distributed,
                "rss_bytes_at_ready": ws_ready,
                "rss_per_worker_bytes": (round(ws_ready / n) if isinstance(ws_ready, int) else None),
                "threads_at_ready": (metrics_ready or {}).get("threads"),
                "threads_after_load": (metrics_loaded or {}).get("threads"),
                "load_ok": load_ok, "shutdown_clean": stop["clean"],
            })
            if not cycle_ok:
                gate_failed = True
        per_n[str(n)] = {
            "workers": n, "cycles_run": len(cycle_rows), "cycles": cycle_rows,
            "startup_ms": [r.get("startup_ms") for r in cycle_rows if r.get("startup_ms") is not None],
            "rss_per_worker_bytes": [r.get("rss_per_worker_bytes") for r in cycle_rows],
            "distribution_observed_in_any_cycle": any(r.get("distributed") for r in cycle_rows),
        }
    gate.data = {"per_worker_count": per_n,
                 "methodology": "startup = spawn -> first HTTP 200 on /healthz (includes cp3c run build/cache on cycle 1); "
                                "RSS/threads = process-tree sums (see tree_metrics); distribution via /counter sequence shape"}
    if gate_failed:
        collapsed = [n for n, info in per_n.items()
                     if int(n) > 1 and not info["distribution_observed_in_any_cycle"]
                     and any(r.get("started") for r in info["cycles"])]
        extra = (f"; N>1 distribution collapsed to one listener at N={','.join(collapsed)}"
                 if collapsed else "")
        return gate.finish("FAIL", f"scale gate failed (see checks){extra}")
    return gate.finish("PASS", f"all worker counts {workers} completed startup/load/shutdown x cycles")


# =============================================================================
# G-leak
# =============================================================================
LEAK_THREAD_TOLERANCE_FLOOR = 4
LEAK_SOCKET_TOLERANCE_FLOOR = 8


def gate_leak(args, cp3c: Path, workers: list) -> GateResult:
    gate = GateResult("leak")
    if not require_cp3c(cp3c, gate):
        return gate.finish("FAIL", f"cp3c missing at {cp3c}")
    n = pick_single(workers)
    cycles = args.cycles if args.cycles else 3
    rows = []
    gate_failed = False
    gate_blocked = False
    prev_ready_threads = None
    for cycle in range(1, cycles + 1):
        port = free_port()
        run, detail = start_multithreaded(cp3c, n, port, args.startup_timeout)
        cid = f"leak.c{cycle}"
        if run is None:
            gate.check(f"{cid}.startup", f"cycle {cycle}: startup (N={n})", "FAIL", detail)
            gate_failed = True
            rows.append({"cycle": cycle, "started": False, "detail": detail})
            continue
        tree_pids = process_tree_pids(run.proc.pid)
        metrics0 = tree_metrics(run.proc.pid)
        sockets0 = tcp_counts_for_pids(tree_pids)
        burst = burst_load(run.port, "/healthz", min(20, max(4, 2 * n)), 5)
        time.sleep(2.0)  # idle settle: transient per-connection threads/sockets should drain
        tree_pids_after = process_tree_pids(run.proc.pid)
        metrics1 = tree_metrics(run.proc.pid)
        sockets1 = tcp_counts_for_pids(tree_pids_after or tree_pids)
        old_pids = list(tree_pids)
        stop = shutdown_server(run)
        sockets_after = tcp_counts_for_pids(old_pids)
        threads0 = (metrics0 or {}).get("threads")
        threads1 = (metrics1 or {}).get("threads")
        sock0 = (sockets0 or {}).get("total")
        sock1 = (sockets1 or {}).get("total")
        thread_delta = (threads1 - threads0) if isinstance(threads0, int) and isinstance(threads1, int) else None
        socket_delta = (sock1 - sock0) if isinstance(sock0, int) and isinstance(sock1, int) else None
        thread_tol = max(LEAK_THREAD_TOLERANCE_FLOOR, int(round(0.25 * threads0)) if isinstance(threads0, int) else 0)
        socket_tol = max(LEAK_SOCKET_TOLERANCE_FLOOR, 4 * n)
        threads_ok = thread_delta is not None and thread_delta <= thread_tol
        sockets_ok = socket_delta is not None and socket_delta <= socket_tol
        cross_ok = True
        if prev_ready_threads is not None and isinstance(threads0, int):
            cross_ok = (threads0 - prev_ready_threads) <= max(thread_tol, LEAK_THREAD_TOLERANCE_FLOOR)
        if isinstance(threads0, int):
            prev_ready_threads = threads0
        port_listening_after = port in ((sockets_after or {}).get("listening_ports") or [])
        after_ok = bool(stop["clean"]) and not port_listening_after
        if metrics0 is None or metrics1 is None:
            gate.check(f"{cid}.threads", f"cycle {cycle}: thread count before/after load", "BLOCKED",
                       "process-tree metrics unavailable on this platform")
            threads_ok = None
            gate_blocked = True
        else:
            gate.check(f"{cid}.threads", f"cycle {cycle}: thread count before/after load",
                       "PASS" if threads_ok else "FAIL",
                       f"threads at ready={threads0}, after load+settle={threads1}, "
                       f"delta={thread_delta} (tolerance <={thread_tol}); cross-cycle ready growth ok={cross_ok}",
                       {"threads_at_ready": threads0, "threads_after_load": threads1,
                        "delta": thread_delta, "tolerance": thread_tol})
        if sockets0 is None or sockets1 is None:
            gate.check(f"{cid}.sockets", f"cycle {cycle}: open sockets before/after load", "BLOCKED",
                       "pid-scoped TCP table unavailable (no GetExtendedTcpTable/netstat result)")
            sockets_ok = None
            gate_blocked = True
        else:
            gate.check(f"{cid}.sockets", f"cycle {cycle}: open sockets before/after load",
                       "PASS" if sockets_ok else "FAIL",
                       f"sockets at ready={sock0}, after load+settle={sock1}, delta={socket_delta} "
                       f"(tolerance <={socket_tol}); methodology: {sockets1.get('methodology') if sockets1 else '?'}",
                       {"sockets_at_ready": sock0, "sockets_after_load": sock1,
                        "delta": socket_delta, "tolerance": socket_tol,
                        "listening_ports_at_ready": (sockets0 or {}).get("listening_ports")})
        gate.check(f"{cid}.shutdown", f"cycle {cycle}: no leaked process/socket after shutdown",
                   "PASS" if after_ok else "FAIL",
                   f"clean={stop['clean']} port_closed={stop['port_closed']} "
                   f"pids_gone={stop['known_pids_gone']} listening_on_port_after={port_listening_after} "
                   f"sockets_for_old_pids_after={(sockets_after or {}).get('total')}",
                   {"known_pids": stop.get("known_pids"), "methods": stop["methods"]})
        cycle_ok = (threads_ok is True and sockets_ok is True and cross_ok and after_ok
                    and burst["errors"] == 0 and burst["stuck_threads"] == 0)
        if threads_ok is None or sockets_ok is None:
            cycle_ok = False  # blocked, not pass; verdict resolved below
        if not cycle_ok and threads_ok is not None and sockets_ok is not None:
            gate_failed = True
        rows.append({"cycle": cycle, "started": True, "workers": n, "port": port,
                     "threads_at_ready": threads0, "threads_after_load": threads1,
                     "thread_delta": thread_delta,
                     "sockets_at_ready": sock0, "sockets_after_load": sock1,
                     "socket_delta": socket_delta, "shutdown_clean": stop["clean"],
                     "burst_errors": burst["errors"]})
    gate.data = {"cycles": rows,
                 "methodology": "per-cycle pid-scoped tree metrics at ready vs after-load+2s-settle vs post-shutdown; "
                                "tolerances in checks. Fresh process per cycle, so cross-cycle ready-thread "
                                "growth would indicate leaked harness-side state, and post-shutdown checks "
                                "prove nothing survives our own tree kill."}
    if gate_blocked and not gate_failed:
        return gate.finish("BLOCKED", "leak metrics unavailable on this platform (see checks)")
    if gate_failed or any(r.get("started") and not r.get("shutdown_clean") for r in rows):
        return gate.finish("FAIL", f"leak gate failed at N={n} (see checks)")
    if any(r.get("threads_at_ready") is None or r.get("sockets_at_ready") is None for r in rows if r.get("started")):
        return gate.finish("BLOCKED", "leak metrics unavailable on this platform (see checks)")
    return gate.finish("PASS", f"threads/sockets stable under load and clean after shutdown x{cycles} at N={n}")


# =============================================================================
# G-hammer
# =============================================================================
def _hammer_round(url: str, concurrency: int, seconds: float):
    """`concurrency` threads loop fresh-connection GETs until the
    deadline. Daemon threads + per-request timeouts guarantee the
    round ends even against a hung server."""
    stop_at = time.monotonic() + seconds
    latencies: list = []
    status_counts: dict = {}
    errors = {"transport": 0, "http_non200": 0}
    lock = threading.Lock()

    def worker() -> None:
        while time.monotonic() < stop_at:
            status, _body, ms, error = http_get_url(url, timeout=10.0)
            with lock:
                if status is None:
                    errors["transport"] += 1
                    _ = error
                else:
                    status_counts[status] = status_counts.get(status, 0) + 1
                    latencies.append(ms)
                    if status != 200:
                        errors["http_non200"] += 1

    pool = [threading.Thread(target=worker, daemon=True, name="scale-hammer")
            for _ in range(concurrency)]
    start = time.monotonic()
    for thread in pool:
        thread.start()
    for thread in pool:
        thread.join(timeout=seconds + 15)
    elapsed = time.monotonic() - start
    latencies.sort()
    total = sum(status_counts.values()) + errors["transport"]
    ok200 = status_counts.get(200, 0)
    return {
        "url": url, "concurrency": concurrency, "seconds_target": seconds,
        "elapsed_s": round(elapsed, 2),
        "requests": total, "ok_200": ok200,
        "transport_errors": errors["transport"], "http_non200": errors["http_non200"],
        "status_counts": status_counts,
        "rps": round(total / elapsed, 1) if elapsed > 0 else 0,
        "latency_ms": {"p50": percentile(latencies, 50), "p95": percentile(latencies, 95),
                       "p99": percentile(latencies, 99), "max": latencies[-1] if latencies else None},
        "stuck_threads": sum(1 for t in pool if t.is_alive()),
    }


def gate_hammer(args, cp3c: Path, workers: list) -> GateResult:
    gate = GateResult("hammer")
    rounds = args.cycles if args.cycles else 3
    external_url = args.hammer_url or os.environ.get("SCALE_HAMMER_URL", "")
    run = None
    url = ""
    self_booted = False
    if external_url:
        if "://" not in external_url:
            external_url = "http://" + external_url
        parts = urllib.parse.urlsplit(external_url)
        has_path = parts.path not in ("", "/") or bool(parts.query)
        wanted_path = args.hammer_path or "/cached-queries?queries=20"
        if has_path:
            url = external_url  # full target URL as given (TechEmpower-style)
        else:
            url = external_url.rstrip("/") + (wanted_path if wanted_path.startswith("/")
                                              else "/" + wanted_path)
        log(f"[hammer] external target: {url}")
    else:
        if not require_cp3c(cp3c, gate):
            return gate.finish("FAIL", f"cp3c missing at {cp3c}")
        n = pick_single(workers)
        port = free_port()
        run, detail = start_multithreaded(cp3c, n, port, args.startup_timeout)
        if run is None:
            gate.check("hammer.startup", "hammer self-booted server startup", "FAIL", detail)
            return gate.finish("FAIL", f"could not boot hammer target server: {detail}")
        self_booted = True
        path = args.hammer_path or "/healthz"
        url = f"http://127.0.0.1:{port}{path if path.startswith('/') else '/' + path}"
        gate.check("hammer.startup", "hammer self-booted server startup", "PASS",
                   f"N={n} port={port} startup={run.startup_ms:.0f} ms; hammering {url}")
    round_rows = []
    gate_failed = False
    try:
        for rnd in range(1, rounds + 1):
            result = _hammer_round(url, args.hammer_concurrency, args.hammer_seconds)
            total = result["requests"]
            ok_ratio = (result["ok_200"] / total) if total else 0.0
            round_ok = (result["transport_errors"] == 0 and result["stuck_threads"] == 0
                        and ok_ratio >= 0.99 and total > 0)
            gate.check(f"hammer.r{rnd}", f"round {rnd}: {args.hammer_concurrency}-way x {args.hammer_seconds:g}s",
                       "PASS" if round_ok else "FAIL",
                       f"requests={total} ok200={result['ok_200']} transport_errors={result['transport_errors']} "
                       f"non200={result['http_non200']} statuses={result['status_counts']} "
                       f"rps={result['rps']} p50={result['latency_ms']['p50']}ms "
                       f"p95={result['latency_ms']['p95']}ms max={result['latency_ms']['max']}ms "
                       f"stuck={result['stuck_threads']}",
                       result)
            round_rows.append(result)
            if not round_ok:
                gate_failed = True
    finally:
        if run is not None:
            stop = shutdown_server(run)
            gate.check("hammer.shutdown", "hammer server shutdown", "PASS" if stop["clean"] else "FAIL",
                       f"clean={stop['clean']} port_closed={stop['port_closed']}")
            if not stop["clean"]:
                gate_failed = True
    gate.data = {"rounds": round_rows, "self_booted": self_booted, "url": url,
                 "concurrency": args.hammer_concurrency, "seconds_per_round": args.hammer_seconds,
                 "pass_rule": "zero transport errors, zero stuck threads, >=99% HTTP 200 per round"}
    if gate_failed:
        return gate.finish("FAIL", f"hammer gate failed against {url} (see checks)")
    total_rps = [r["rps"] for r in round_rows]
    return gate.finish("PASS", f"{args.hammer_concurrency}-way hammer clean x{rounds} rounds against {url}; rps={total_rps}")


# =============================================================================
# G-counts
# =============================================================================
def docker_run(args_list, timeout: float = 60):
    try:
        return subprocess.run(["docker"] + args_list, capture_output=True,
                              encoding="utf-8", errors="replace", timeout=timeout)
    except (OSError, subprocess.TimeoutExpired) as exc:
        return exc


def docker_remove_container(name: str) -> None:
    if not name:
        return
    try:
        subprocess.run(["docker", "rm", "-f", name], capture_output=True, timeout=30)
    except (OSError, subprocess.TimeoutExpired):
        pass
    if name in SPAWNED_CONTAINERS:
        SPAWNED_CONTAINERS.remove(name)


def redis_count_resp(host: str, port: int, password: str = "", timeout: float = 10.0):
    """CLIENT LIST line count over a RESP socket (stdlib only)."""
    with socket.create_connection((host, port), timeout=timeout) as sock:
        sock.settimeout(timeout)
        if password:
            sock.sendall(f"AUTH {password}\r\n".encode())
            _resp_read_line(sock)
        sock.sendall(b"CLIENT LIST\r\n")
        # Bulk-string reply: $<len>\r\n<payload>\r\n ; read header then payload.
        header = _resp_read_line(sock)
        if not header.startswith(b"$"):
            raise OSError(f"unexpected CLIENT LIST reply header: {header[:80]!r}")
        try:
            length = int(header[1:])
        except ValueError as exc:
            raise OSError(f"bad CLIENT LIST length header: {header[:80]!r}") from exc
        payload = b""
        while len(payload) < length + 2:
            chunk = sock.recv(65536)
            if not chunk:
                break
            payload += chunk
        text = payload[:length].decode("utf-8", "replace")
        return len([line for line in text.splitlines() if line.strip()])


def _resp_read_line(sock) -> bytes:
    buffer = b""
    while not buffer.endswith(b"\r\n") and len(buffer) < 65536:
        chunk = sock.recv(1)
        if not chunk:
            break
        buffer += chunk
    return buffer.rstrip(b"\r\n")


def pg_count_psql(conninfo_args: list, timeout: float = 30):
    """Connection count via psql stdin-free one-shot query."""
    proc = subprocess.run(["psql"] + conninfo_args + ["-tAc",
                         "SELECT count(*) FROM pg_stat_activity"],
                          capture_output=True, encoding="utf-8", errors="replace", timeout=timeout)
    if proc.returncode != 0:
        raise OSError((proc.stderr or proc.stdout or "psql failed").strip()[:300])
    return int((proc.stdout or "0").strip().splitlines()[-1].strip())


def _wait_until(predicate, timeout: float, interval: float = 0.5):
    deadline = time.monotonic() + timeout
    last = None
    while time.monotonic() < deadline:
        try:
            last = predicate()
            if last:
                return last
        except Exception:  # noqa: BLE001 - readiness probes tolerate transient errors
            pass
        time.sleep(interval)
    return last


def gate_counts(args, cp3c: Path, workers: list) -> GateResult:
    gate = GateResult("counts")
    env_redis = os.environ.get("SCALE_REDIS_URL", "").strip()
    env_pg = os.environ.get("SCALE_PG_URL", "").strip()
    mode = args.counts_mode
    services: list = []   # dicts: kind redis|pg, label, count_fn, control_fn, ...
    containers_started: list = []
    blocked_notes: list = []
    run_id = f"{os.getpid()}-{int(time.time()) % 100000:05d}-{secrets.token_hex(3)}"

    def start_docker_redis():
        name = f"cp3-scale-{run_id}-redis"
        port = free_port()
        inspect = docker_run(["image", "inspect", REDIS_IMAGE], timeout=30)
        if not isinstance(inspect, subprocess.CompletedProcess) or inspect.returncode != 0:
            pull = docker_run(["pull", REDIS_IMAGE], timeout=180)
            if not isinstance(pull, subprocess.CompletedProcess) or pull.returncode != 0:
                blocked_notes.append(f"redis image {REDIS_IMAGE} unavailable and pull failed: "
                                     f"{getattr(pull, 'stderr', pull)[:200] if pull else 'docker error'}")
                return None
        started = docker_run(["run", "-d", "--name", name, "-p", f"127.0.0.1:{port}:6379",
                              REDIS_IMAGE], timeout=120)
        if not isinstance(started, subprocess.CompletedProcess) or started.returncode != 0:
            blocked_notes.append(f"redis container start failed: {(started.stderr or '')[:200] if isinstance(started, subprocess.CompletedProcess) else started}")
            return None
        SPAWNED_CONTAINERS.append(name)
        containers_started.append(name)

        def count_fn():
            proc = docker_run(["exec", name, "redis-cli", "CLIENT", "LIST"], timeout=30)
            if not isinstance(proc, subprocess.CompletedProcess) or proc.returncode != 0:
                raise OSError(f"redis-cli CLIENT LIST failed: {getattr(proc, 'stderr', proc)}")
            return len([ln for ln in (proc.stdout or "").splitlines() if ln.strip()])

        def control_fn():
            held = socket.create_connection(("127.0.0.1", port), timeout=10)
            return held  # caller closes

        ready = _wait_until(lambda: count_fn() >= 0, timeout=60)
        if ready is None:
            blocked_notes.append(f"redis container {name} never became ready")
            return None
        return {"kind": "redis", "label": f"docker {name} (127.0.0.1:{port})",
                "count_fn": count_fn, "control": ("socket", port), "container": name}

    def start_docker_pg():
        name = f"cp3-scale-{run_id}-pg"
        port = free_port()
        inspect = docker_run(["image", "inspect", PG_IMAGE], timeout=30)
        if not isinstance(inspect, subprocess.CompletedProcess) or inspect.returncode != 0:
            pull = docker_run(["pull", PG_IMAGE], timeout=300)
            if not isinstance(pull, subprocess.CompletedProcess) or pull.returncode != 0:
                blocked_notes.append(f"postgres image {PG_IMAGE} unavailable and pull failed")
                return None
        env_args = ["-e", f"POSTGRES_USER={PG_USER}", "-e", f"POSTGRES_PASSWORD={PG_PASSWORD}",
                    "-e", f"POSTGRES_DB={PG_DB}"]
        started = docker_run(["run", "-d", "--name", name] + env_args +
                             ["-p", f"127.0.0.1:{port}:5432", PG_IMAGE], timeout=120)
        if not isinstance(started, subprocess.CompletedProcess) or started.returncode != 0:
            blocked_notes.append(f"postgres container start failed: {(started.stderr or '')[:200] if isinstance(started, subprocess.CompletedProcess) else started}")
            return None
        SPAWNED_CONTAINERS.append(name)
        containers_started.append(name)
        conn = ["-h", "127.0.0.1", "-p", str(port), "-U", PG_USER, "-d", PG_DB]
        env = dict(os.environ)
        env["PGPASSWORD"] = PG_PASSWORD

        def count_fn():
            proc = subprocess.run(["docker", "exec", "-e", f"PGPASSWORD={PG_PASSWORD}", name,
                                   "psql", "-U", PG_USER, "-d", PG_DB, "-tAc",
                                   "SELECT count(*) FROM pg_stat_activity"],
                                  capture_output=True, encoding="utf-8", errors="replace", timeout=30)
            if proc.returncode != 0:
                raise OSError(f"pg count query failed: {(proc.stderr or proc.stdout or '')[:300]}")
            return int((proc.stdout or "0").strip().splitlines()[-1].strip())

        def ready_fn():
            proc = docker_run(["exec", name, "pg_isready", "-U", PG_USER, "-d", PG_DB], timeout=15)
            return isinstance(proc, subprocess.CompletedProcess) and proc.returncode == 0

        if not _wait_until(ready_fn, timeout=90):
            blocked_notes.append(f"postgres container {name} never became ready")
            return None
        return {"kind": "pg", "label": f"docker {name} (127.0.0.1:{port})",
                "count_fn": count_fn, "control": ("pg_sleep", name), "container": name,
                "env": env}

    def external_redis(url: str):
        parts = urllib.parse.urlsplit(url if "://" in url else "redis://" + url)
        host = parts.hostname or "127.0.0.1"
        port = parts.port or 6379
        password = parts.password or ""

        def count_fn():
            return redis_count_resp(host, port, password)

        return {"kind": "redis", "label": f"external redis {host}:{port}",
                "count_fn": count_fn, "control": ("socket", (host, port, password))}

    def external_pg(url: str):
        if shutil.which("psql") is None:
            blocked_notes.append("external PostgreSQL configured but no `psql` binary on PATH")
            return None

        def count_fn():
            return pg_count_psql([url])

        return {"kind": "pg", "label": "external postgres (psql)", "count_fn": count_fn,
                "control": ("psql_sleep", url)}

    docker_ok = False
    docker_detail = ""
    if mode in ("auto", "docker") and not (env_redis and env_pg):
        info = docker_run(["info", "--format", "{{.ServerVersion}}"], timeout=20)
        if isinstance(info, subprocess.CompletedProcess) and info.returncode == 0:
            docker_ok = True
            docker_detail = (info.stdout or "").strip()
        elif isinstance(info, subprocess.CompletedProcess):
            docker_detail = f"docker info rc={info.returncode}: {(info.stderr or info.stdout or '')[:200]}"
        else:
            docker_detail = f"docker unavailable: {info}"
    try:
        if env_redis:
            svc = external_redis(env_redis)
            if svc:
                services.append(svc)
        elif mode in ("auto", "docker") and docker_ok:
            svc = start_docker_redis()
            if svc:
                services.append(svc)
        if env_pg:
            svc = external_pg(env_pg)
            if svc:
                services.append(svc)
        elif mode in ("auto", "docker") and docker_ok:
            svc = start_docker_pg()
            if svc:
                services.append(svc)
    except Exception as exc:  # noqa: BLE001 - recorded as evidence below
        blocked_notes.append(f"service setup raised {type(exc).__name__}: {exc}")

    if not services:
        gate.check("counts.setup", "connection-count services available", "BLOCKED",
                   f"no usable Redis/PostgreSQL source: docker={docker_detail}; "
                   f"SCALE_REDIS_URL={'set' if env_redis else 'unset'} SCALE_PG_URL={'set' if env_pg else 'unset'}; "
                   + "; ".join(blocked_notes))
        gate.data = {"mode": mode, "docker": docker_detail, "containers_started": containers_started,
                     "blocked_notes": blocked_notes}
        for name in containers_started:
            docker_remove_container(name)
        return gate.finish("BLOCKED", "no Redis/PostgreSQL count source (docker unavailable and no external envs)")

    gate_failed = False
    gate_blocked = bool(blocked_notes)
    if blocked_notes:
        gate.check("counts.setup", "all count services available", "BLOCKED", "; ".join(blocked_notes))
    results: dict = {}
    server_run = None
    try:
        for svc in services:
            kind = svc["kind"]
            try:
                baseline = svc["count_fn"]()
            except Exception as exc:  # noqa: BLE001
                gate.check(f"counts.{kind}.baseline", f"{svc['label']}: baseline count", "BLOCKED",
                           f"{type(exc).__name__}: {exc}")
                gate_blocked = True
                continue
            entry = {"label": svc["label"], "baseline": baseline}
            # Positive control: harness holds one extra connection; count must rise by exactly 1.
            held = None
            sleeper = None
            try:
                if svc["control"][0] == "socket":
                    target = svc["control"][1]
                    if isinstance(target, tuple):
                        held = socket.create_connection((target[0], target[1]), timeout=10)
                    else:
                        held = socket.create_connection(("127.0.0.1", target), timeout=10)
                    time.sleep(0.5)
                    during_control = svc["count_fn"]()
                    entry["control_during"] = during_control
                    control_ok = during_control == baseline + 1
                    gate.check(f"counts.{kind}.control", f"{svc['label']}: +1 positive control",
                               "PASS" if control_ok else "FAIL",
                               f"baseline={baseline} with held harness connection={during_control} (expect {baseline + 1})")
                    if not control_ok:
                        gate_failed = True
                    held.close()
                    held = None
                    back = _wait_until(lambda: svc["count_fn"]() == baseline, timeout=10)
                    entry["control_after"] = svc["count_fn"]()
                    if not back:
                        gate.check(f"counts.{kind}.control_return", f"{svc['label']}: control release returns to baseline",
                                   "FAIL", f"count did not return to {baseline} within 10s (now {entry['control_after']})")
                        gate_failed = True
                elif svc["control"][0] == "pg_sleep":
                    name = svc["control"][1]
                    sleeper = subprocess.Popen(
                        ["docker", "exec", name, "psql", "-U", PG_USER, "-d", PG_DB, "-tAc",
                         "SELECT pg_sleep(8)"], stdout=subprocess.PIPE, stderr=subprocess.PIPE)
                    register_proc(sleeper)
                    time.sleep(2.0)
                    during_control = svc["count_fn"]()
                    entry["control_during"] = during_control
                    control_ok = during_control == baseline + 1
                    gate.check(f"counts.{kind}.control", f"{svc['label']}: +1 positive control (pg_sleep backend)",
                               "PASS" if control_ok else "FAIL",
                               f"baseline={baseline} during pg_sleep={during_control} (expect {baseline + 1})")
                    if not control_ok:
                        gate_failed = True
                    try:
                        sleeper.wait(timeout=15)
                    except subprocess.TimeoutExpired:
                        kill_tree(sleeper)
                    back = _wait_until(lambda: svc["count_fn"]() == baseline, timeout=10)
                    entry["control_after"] = svc["count_fn"]()
                    if not back:
                        gate.check(f"counts.{kind}.control_return", f"{svc['label']}: control release returns to baseline",
                                   "FAIL", f"count did not return to {baseline} within 10s (now {entry['control_after']})")
                        gate_failed = True
                elif svc["control"][0] == "psql_sleep":
                    url = svc["control"][1]
                    sleeper = subprocess.Popen(["psql", url, "-tAc", "SELECT pg_sleep(8)"],
                                               stdout=subprocess.PIPE, stderr=subprocess.PIPE)
                    register_proc(sleeper)
                    time.sleep(2.0)
                    during_control = svc["count_fn"]()
                    entry["control_during"] = during_control
                    control_ok = during_control == baseline + 1
                    gate.check(f"counts.{kind}.control", f"{svc['label']}: +1 positive control (pg_sleep backend)",
                               "PASS" if control_ok else "FAIL",
                               f"baseline={baseline} during pg_sleep={during_control} (expect {baseline + 1})")
                    if not control_ok:
                        gate_failed = True
                    try:
                        sleeper.wait(timeout=15)
                    except subprocess.TimeoutExpired:
                        kill_tree(sleeper)
                    _wait_until(lambda: svc["count_fn"]() == baseline, timeout=10)
                    entry["control_after"] = svc["count_fn"]()
            except Exception as exc:  # noqa: BLE001
                gate.check(f"counts.{kind}.control", f"{svc['label']}: +1 positive control", "BLOCKED",
                           f"{type(exc).__name__}: {exc}")
                gate_blocked = True
                entry["control_error"] = str(exc)
            finally:
                if held is not None:
                    held.close()
                if sleeper is not None and sleeper.poll() is None:
                    kill_tree(sleeper)
            results[kind] = {"svc": svc, "entry": entry}

        # Server run: examples/server-multithreaded has no DB clients, so the
        # correct during-run delta is 0. This exercises the full
        # baseline -> run -> shutdown -> baseline loop on real services.
        measured = {kind: info for kind, info in results.items()
                    if "baseline" in info["entry"]}
        if measured and require_cp3c(cp3c, gate):
            n = pick_single(workers)
            port = free_port()
            server_run, detail = start_multithreaded(cp3c, n, port, args.startup_timeout)
            if server_run is None:
                gate.check("counts.server", "server boot for during-run delta", "FAIL", detail)
                gate_failed = True
            else:
                for kind, info in measured.items():
                    try:
                        during = info["svc"]["count_fn"]()
                        info["entry"]["during_server"] = during
                        info["entry"]["server_delta"] = during - info["entry"]["baseline"]
                    except Exception as exc:  # noqa: BLE001
                        gate.check(f"counts.{kind}.during", f"{info['svc']['label']}: during-run count",
                                   "BLOCKED", f"{type(exc).__name__}: {exc}")
                        gate_blocked = True
                stop = shutdown_server(server_run)
                server_run = None
                gate.check("counts.server", "server boot/load/shutdown for delta measurement",
                           "PASS" if stop["clean"] else "FAIL",
                           f"N={n} clean_shutdown={stop['clean']} port_closed={stop['port_closed']}")
                if not stop["clean"]:
                    gate_failed = True
                for kind, info in measured.items():
                    entry = info["entry"]
                    try:
                        after = info["svc"]["count_fn"]()
                    except Exception as exc:  # noqa: BLE001
                        gate.check(f"counts.{kind}.return", f"{info['svc']['label']}: return-to-baseline after shutdown",
                                   "BLOCKED", f"{type(exc).__name__}: {exc}")
                        gate_blocked = True
                        continue
                    entry["after_shutdown"] = after
                    back_ok = after == entry["baseline"]
                    delta_ok = entry.get("server_delta") in (0, None)
                    gate.check(f"counts.{kind}.return", f"{info['svc']['label']}: return-to-baseline after shutdown",
                               "PASS" if (back_ok and delta_ok) else "FAIL",
                               f"baseline={entry['baseline']} during_server={entry.get('during_server')} "
                               f"server_delta={entry.get('server_delta')} (clientless example: expect 0) "
                               f"after_shutdown={after}",
                               entry)
                    if not (back_ok and delta_ok):
                        gate_failed = True
        elif measured:
            gate_blocked = True
    finally:
        if server_run is not None:
            shutdown_server(server_run)
        for name in containers_started:
            docker_remove_container(name)
    cleanup_ok = all(name not in SPAWNED_CONTAINERS for name in containers_started)
    gate.data = {
        "services": {kind: info["entry"] for kind, info in results.items()},
        "containers_started": containers_started,
        "containers_cleaned": cleanup_ok,
        "blocked_notes": blocked_notes,
        "note": "server-multithreaded example opens no Redis/PG connections (expected server_delta=0); "
                "the +1 positive controls prove the counters themselves move and return.",
    }
    if gate_failed:
        return gate.finish("FAIL", "connection-count gate failed (see checks)")
    if gate_blocked or len({info["svc"]["kind"] for info in results.values()}) < 2:
        return gate.finish("BLOCKED", "count gate incomplete: only "
                         f"{sorted(info['svc']['kind'] for info in results.values())} measured"
                         + ("; " + "; ".join(blocked_notes) if blocked_notes else ""))
    return gate.finish("PASS", "both services: +1 control exact, server delta 0 (clientless example), "
                     "return-to-baseline after shutdown; harness containers removed")


# =============================================================================
# G-msg
# =============================================================================
def parse_pipe_lines(text: str) -> dict:
    """Parse KEY|k=v|k=v fixture lines into {prefix: [{fields}]}."""
    parsed: dict = {}
    for raw in (text or "").replace("\r\n", "\n").split("\n"):
        line = raw.strip()
        if "|" not in line:
            continue
        parts = line.split("|")
        fields = {}
        for part in parts[1:]:
            if "=" in part:
                key, value = part.split("=", 1)
                fields[key.strip()] = value.strip()
        parsed.setdefault(parts[0].strip(), []).append(fields)
    return parsed


def run_fixture(cp3c: Path, entry: Path, cwd: Path, extra_args: list, timeout: float):
    """cp3c run a fixture with deadline + tree kill on timeout.
    Returns (returncode|None, stdout, stderr, timed_out, elapsed_s)."""
    argv = [str(cp3c), "run", str(entry)] + extra_args
    start = time.monotonic()
    try:
        proc = subprocess.Popen(argv, cwd=str(cwd), stdout=subprocess.PIPE,
                                stderr=subprocess.STDOUT, encoding="utf-8", errors="replace", bufsize=1)
    except OSError as exc:
        return None, "", f"could not spawn cp3c: {exc}", False, round(time.monotonic() - start, 1)
    register_proc(proc)
    collector = OutputCollector(proc)
    try:
        proc.wait(timeout=timeout)
        timed_out = False
    except subprocess.TimeoutExpired:
        timed_out = True
        kill_tree(proc)
    collector.join(5)
    lines = collector.snapshot()
    # stderr is merged into stdout (STDOUT) so a chatty fixture can
    # never deadlock on an unread pipe; the third return value is
    # kept for call-shape symmetry with run_and_collect.
    return proc.returncode, "\n".join(lines), "", timed_out, round(time.monotonic() - start, 1)


def gate_msg(args, cp3c: Path, workers: list) -> GateResult:
    gate = GateResult("msg")
    if not require_cp3c(cp3c, gate):
        return gate.finish("FAIL", f"cp3c missing at {cp3c}")
    supervisor = CASES / "msg" / "supervisor.cp3"
    if not supervisor.is_file():
        return gate.finish("FAIL", f"msg fixture missing: {supervisor}")
    per_worker = args.msg_per_worker
    if per_worker >= 1000000:
        return gate.finish("FAIL", f"--msg-per-worker {per_worker} exceeds packing base 1000000")
    gate_failed = False
    rows = []
    for n in workers:
        timeout = max(args.msg_timeout, 60 + 10 * n)
        rc, out, _err, timed_out, elapsed = run_fixture(
            cp3c, supervisor, CASES / "msg", ["--", str(n), str(per_worker)], timeout)
        parsed = parse_pipe_lines(out)
        expected_total = n * per_worker
        cid = f"msg.n{n}"
        tail = " | ".join(out.replace("\r\n", "\n").split("\n")[-5:])[:500]
        if timed_out:
            gate.check(f"{cid}.run", f"N={n}: fixture completes within {timeout:g}s", "FAIL",
                       f"timed out after {elapsed}s (tree killed); output tail: {tail}")
            gate_failed = True
            rows.append({"workers": n, "timed_out": True})
            continue
        ready = (parsed.get("READY") or [{}])[0]
        senders = parsed.get("SENDER") or []
        summaries = parsed.get("SUMMARY") or []
        summary = summaries[0] if summaries else {}
        sender_ok = (len(senders) == n
                     and all(s.get("received") == str(per_worker) and s.get("ok") == "true" for s in senders)
                     and sorted(int(s["id"]) for s in senders if s.get("id", "").isdigit())
                     == list(range(n)))
        summary_ok = (summary.get("total") == str(expected_total)
                      and summary.get("violations") == "0"
                      and summary.get("workers") == str(n)
                      and summary.get("per_worker") == str(per_worker))
        ready_ok = ready.get("workers") == str(n) and ready.get("per_worker") == str(per_worker)
        run_ok = rc == 0 and ready_ok and sender_ok and summary_ok
        gate.check(f"{cid}.run", f"N={n} x {per_worker}: per-sender FIFO, zero loss/dup",
                   "PASS" if run_ok else "FAIL",
                   f"rc={rc} elapsed={elapsed}s ready_ok={ready_ok} senders_reported={len(senders)}/{n} "
                   f"sender_ok={sender_ok} summary={summary} expected_total={expected_total}"
                   + ("" if run_ok else f"; output tail: {tail}"),
                   {"rc": rc, "elapsed_s": elapsed, "summary": summary,
                    "senders": senders, "expected_total": expected_total})
        rows.append({"workers": n, "per_worker": per_worker, "rc": rc, "elapsed_s": elapsed,
                     "senders_reported": len(senders), "summary": summary})
        if not run_ok:
            gate_failed = True
    gate.data = {"runs": rows,
                 "methodology": "harness recomputes expected totals (N*M, per-sender received==M) independently "
                                "of the fixture's own SUMMARY verdict; fixture exit code must also be 0"}
    if gate_failed:
        return gate.finish("FAIL", "per-sender FIFO verification failed (see checks)")
    return gate.finish("PASS", f"per-sender FIFO exact (zero loss/dup/reorder) for every --workers count {workers}")


# =============================================================================
# G-atomics
# =============================================================================
ATOMICS_ADDS = 1000
ATOMICS_SUBS = 250


def scan_design_api() -> dict:
    """Search src/std for SharedResource / Atomics in non-comment code.
    Comment-only mentions (the roadmap paragraph in
    src/std/concurrency/include/cp3/std/concurrency.hpp) do not count."""
    hits = {"SharedResource": [], "Atomics": []}
    std_root = ROOT / "src" / "std"
    if not std_root.is_dir():
        return {"hits": hits, "scanned_root": str(std_root), "error": "src/std missing"}
    for path in sorted(std_root.rglob("*")):
        if path.suffix not in {".hpp", ".cpp", ".h", ".cp3"} or not path.is_file():
            continue
        try:
            lines = path.read_text(encoding="utf-8", errors="replace").splitlines()
        except OSError:
            continue
        for number, line in enumerate(lines, 1):
            stripped = line.strip()
            if stripped.startswith("//") or stripped.startswith("*"):
                continue
            # Strip trailing // comments crudely for symbol purposes.
            code = line.split("//", 1)[0]
            for symbol in hits:
                if symbol in code:
                    hits[symbol].append(f"{path.relative_to(ROOT)}:{number}")
    return {"hits": {k: v[:20] for k, v in hits.items()}, "scanned_root": "src/std"}


def gate_atomics(args, cp3c: Path, workers: list) -> GateResult:
    gate = GateResult("atomics")
    supervisor = CASES / "atomics" / "supervisor.cp3"
    scan = scan_design_api()
    hits = scan["hits"]
    has_api = bool(hits.get("SharedResource")) and bool(hits.get("Atomics"))
    # Compiler evidence either way (bounded).
    check_rc = None
    check_errors: list = []
    check_detail = "cp3c check not run"
    if cp3c.is_file() and supervisor.is_file():
        check_rc, cout, cerr, ctimeout = run_and_collect(
            [str(cp3c), "check", str(supervisor)], cwd=CASES / "atomics", timeout=180)
        combined = (cerr or "") + "\n" + (cout or "")
        check_errors = first_error_lines(combined)
        check_detail = (f"cp3c check rc={check_rc} timed_out={ctimeout}; "
                        f"errors: {' | '.join(check_errors)[:700] if check_errors else '(none)'}")
    elif not cp3c.is_file():
        check_detail = f"cp3c missing at {cp3c}; check not run"
    else:
        check_detail = f"atomics fixture missing at {supervisor}"
    gate.data = {"tree_scan": scan, "api_present_in_tree": has_api,
                 "compiler_check": check_detail}
    if not has_api:
        gate.check("atomics.api", "SharedResource/Atomics landed in src/std", "BLOCKED",
                   f"non-comment hits: SharedResource={hits.get('SharedResource')} "
                   f"Atomics={hits.get('Atomics')}; {check_detail}")
        return gate.finish("BLOCKED",
                           "SharedResource/Atomics design API has not landed (roadmap-only); "
                           "fixture is written against the locked design spelling and the gate "
                           "will execute automatically once the symbols appear in tree")
    # API present: execute the fixture per worker count and verify exact totals.
    if not require_cp3c(cp3c, gate):
        return gate.finish("BLOCKED", f"design API present but cp3c missing at {cp3c}")
    ns = [n for n in workers if n >= 20] or workers
    gate_failed = False
    rows = []
    for n in ns:
        expected = n * (ATOMICS_ADDS - ATOMICS_SUBS)
        timeout = max(args.msg_timeout, 120 + 10 * n)
        rc, out, _err, timed_out, elapsed = run_fixture(
            cp3c, supervisor, CASES / "atomics",
            ["--", str(n), str(ATOMICS_ADDS), str(ATOMICS_SUBS)], timeout)
        parsed = parse_pipe_lines(out)
        totals = parsed.get("TOTAL") or []
        total_row = totals[0] if totals else {}
        value = total_row.get("value")
        compiled = not any("error:" in ln for ln in out.splitlines())
        ok = (not timed_out and rc == 0 and total_row.get("match") == "true"
              and value == str(expected) and total_row.get("expected") == str(expected))
        if not compiled and not totals:
            gate.check(f"atomics.n{n}", f"N={n}: exact shared-counter total", "FAIL",
                       f"fixture does not compile/run against the landed API (align spellings); "
                       f"rc={rc} timed_out={timed_out}; errors: "
                       f"{' | '.join(first_error_lines(out))[:600]}")
        else:
            gate.check(f"atomics.n{n}", f"N={n}: exact shared-counter total (mixed-op invariant)",
                       "PASS" if ok else "FAIL",
                       f"rc={rc} elapsed={elapsed}s value={value} expected={expected} row={total_row}",
                       {"expected": expected, "row": total_row})
        rows.append({"workers": n, "expected": expected, "value": value, "rc": rc})
        if not ok:
            gate_failed = True
    gate.data["runs"] = rows
    if gate_failed:
        return gate.finish("FAIL", "exact-total verification failed against landed SharedResource/Atomics (see checks)")
    return gate.finish("PASS", f"exact cross-worker shared-counter totals at N={ns} (mixed adds/subs invariant)")


# =============================================================================
# main
# =============================================================================
def parse_workers(text: str) -> list:
    values = []
    for part in text.split(","):
        part = part.strip()
        if not part:
            continue
        value = int(part)
        if value < 1 or value > 500:
            raise argparse.ArgumentTypeError(f"worker count out of range 1..500: {value}")
        if value not in values:
            values.append(value)
    if not values:
        raise argparse.ArgumentTypeError("--workers must name at least one count")
    return values


def compiler_provenance(cp3c: Path) -> dict:
    import hashlib
    info = {"path": str(cp3c), "exists": cp3c.is_file()}
    if cp3c.is_file():
        digest = hashlib.sha256()
        with open(cp3c, "rb") as handle:
            for chunk in iter(lambda: handle.read(1 << 20), b""):
                digest.update(chunk)
        stat = cp3c.stat()
        info.update({"sha256": digest.hexdigest().upper(), "size_bytes": stat.st_size,
                     "mtime": datetime.fromtimestamp(stat.st_mtime, tz=timezone.utc).isoformat(timespec="seconds")})
    return info


GATE_FUNCS = {
    "scale": gate_scale,
    "leak": gate_leak,
    "hammer": gate_hammer,
    "counts": gate_counts,
    "msg": gate_msg,
    "atomics": gate_atomics,
}


def main(argv=None) -> int:
    parser = argparse.ArgumentParser(
        description="scale/acceptance gates for the cp3 concurrency work (stdlib only)")
    parser.add_argument("--gate", default="all",
                        choices=["all"] + GATE_ORDER + ["leak", "hammer", "counts", "scale", "msg", "atomics"],
                        help="gate to run (default: all)")
    parser.add_argument("--workers", default=",".join(str(n) for n in DEFAULT_WORKERS),
                        help="comma list of worker counts (default 1,2,20,50); scale/msg/atomics use every "
                             "value, leak/hammer/counts use the second value if present else the first")
    parser.add_argument("--cycles", type=int, default=0,
                        help="override cycle/round counts (0 = per-gate defaults: scale 5, 3 at N=50; hammer 3; leak 3)")
    parser.add_argument("--cp3c", default=str(DEFAULT_CP3C), help="path to cp3c under test")
    parser.add_argument("--out", default="", help="also write the JSON evidence document to this file")
    parser.add_argument("--allow-blocked", action="store_true",
                        help="exit 0 when the only non-PASS gates are BLOCKED")
    parser.add_argument("--startup-timeout", type=float, default=180.0,
                        help="seconds to wait for server-multithreaded readiness per start (default 180)")
    parser.add_argument("--hammer-url", default="",
                        help="external hammer target base URL or full URL (default: $SCALE_HAMMER_URL, else self-booted server)")
    parser.add_argument("--hammer-path", default="",
                        help="hammer path (default /cached-queries?queries=20 external, /healthz self-booted)")
    parser.add_argument("--hammer-seconds", type=float, default=10.0, help="hammer seconds per round (default 10)")
    parser.add_argument("--hammer-concurrency", type=int, default=20, help="hammer concurrency (default 20)")
    parser.add_argument("--msg-per-worker", type=int, default=200, help="G-msg messages per sender (default 200)")
    parser.add_argument("--msg-timeout", type=float, default=300.0,
                        help="fixture run timeout floor in seconds (default 300; scaled up with worker count)")
    parser.add_argument("--counts-mode", default="auto", choices=["auto", "docker", "external"],
                        help="G-counts source: external env URLs win in auto when set per-service, else harness-started docker")
    args = parser.parse_args(argv)
    try:
        workers = parse_workers(args.workers)
    except (ValueError, argparse.ArgumentTypeError) as exc:
        parser.error(str(exc))
        return 2
    if args.cycles < 0:
        parser.error("--cycles must be >= 0")
        return 2
    selected = GATE_ORDER if args.gate == "all" else [args.gate]
    cp3c = Path(args.cp3c)
    if not cp3c.is_absolute():
        cp3c = (ROOT / cp3c).resolve() if not cp3c.exists() else cp3c.resolve()
    log(f"run_scale_gates: gates={selected} workers={workers} cycles={args.cycles or '(defaults)'} cp3c={cp3c}")
    results = []
    try:
        for name in selected:
            log(f"=== gate {name} ===")
            try:
                result = GATE_FUNCS[name](args, cp3c, workers)
            except Exception:  # noqa: BLE001 - a gate must never crash the harness
                result = GateResult(name)
                result.check(f"{name}.harness", "gate execution", "FAIL",
                             "unexpected harness exception:\n" + traceback.format_exc()[-1500:])
                result.finish("FAIL", f"gate {name} raised unexpectedly (see checks)")
            results.append(result)
    finally:
        sweep_all_spawned()
    leftover = [proc.pid for proc in SPAWNED_PROCS if proc.poll() is None]
    leftover_containers = list(SPAWNED_CONTAINERS)
    passed = sum(1 for r in results if r.status == "PASS")
    failed = sum(1 for r in results if r.status == "FAIL")
    blocked = sum(1 for r in results if r.status == "BLOCKED")
    if failed or leftover or leftover_containers:
        exit_code = 1
    elif blocked and not args.allow_blocked:
        exit_code = 2
    else:
        exit_code = 0
    payload = {
        "harness": "tests/scale/run_scale_gates.py",
        "version": 1,
        "started_at": results[0].started_at if results else now_iso(),
        "cp3c": compiler_provenance(cp3c),
        "args": {"gate": args.gate, "workers": workers, "cycles": args.cycles,
                 "allow_blocked": args.allow_blocked, "startup_timeout": args.startup_timeout,
                 "hammer_url": args.hammer_url or os.environ.get("SCALE_HAMMER_URL", ""),
                 "hammer_path": args.hammer_path, "hammer_seconds": args.hammer_seconds,
                 "hammer_concurrency": args.hammer_concurrency,
                 "msg_per_worker": args.msg_per_worker, "msg_timeout": args.msg_timeout,
                 "counts_mode": args.counts_mode},
        "gates": [r.to_dict() for r in results],
        "cleanup": {"spawned_processes": len(SPAWNED_PROCS), "leftover_pids": leftover,
                    "leftover_containers": leftover_containers},
        "summary": {"pass": passed, "fail": failed, "blocked": blocked,
                    "total": len(results), "ok": exit_code == 0},
        "exit_code": exit_code,
    }
    text = json.dumps(payload, indent=2)
    print(text)
    if args.out:
        Path(args.out).parent.mkdir(parents=True, exist_ok=True)
        Path(args.out).write_text(text + "\n", encoding="utf-8")
    log(f"run_scale_gates: pass={passed} fail={failed} blocked={blocked} exit={exit_code}")
    return exit_code


if __name__ == "__main__":
    raise SystemExit(main())
