#!/usr/bin/env python3
"""http-client-concurrent case runner (custom protocol driver).

benchlib.compute_case_main cannot drive this case: the workload needs a
long-lived mock HTTP server owned by the runner process (not a server
entry per language) and each client entry takes that server's ephemeral
port as argv[1].  This runner therefore starts a stdlib
ThreadingHTTPServer in its own process on 127.0.0.1 port 0, builds each
client entry once, runs it `reps` times against the mock, then shuts the
server down in a finally block.  It emits the same state protocol +
RESULT payload shape as compute_case_main (task=network/http-client-concurrent,
table=compute, header, expected, rows, omits), so run_suite.py renders it
with benchlib.print_compute_table unchanged.  Row shape mirrors
run_compute_trial exactly:
  {"language", "build_ms", "runs_ms", "output", "note",
   "peak_rss_mb", "binary_kb"} (+ "output_error" on output mismatch,
   plus an extra "match" bool).  On mismatch runs_ms is cleared and
   output_error carries the observed stdout, exactly like
   run_compute_trial.

Builds reuse benchlib helpers/patterns with the usual suite semantics:
BENCH_CASE_DIR is this case's (cache-copied) directory and builds land
in benchlib.BUILD (BENCH_CASE_CACHE/.bench-build under the suite).
One benchlib helper gap is worked around here: compute_build_spec's
cpp argv omits `-lws2_32`, which the hand-framed Winsock cpp client
needs on Windows; the cpp build below mirrors
prepare_new_server_entry's cpp argv instead.  No benchlib API accepts a
runner-owned server or a dynamically assigned port, which is why this
driver is custom (same pattern as durable-checkpoint).

Mock server contract (identical constants in every client, see README):
  GET /item?i=N -> 200 text/plain, body `item-{N}-{chk(N)}` with correct
    Content-Length, HTTP/1.1, where chk(N) = (N*31+7) % 1000003.
  Anything else -> 400/404 text/plain (clients only send valid /item).

Standalone (no suite env): BENCH_CASE_DIR defaults to this file's
directory, BENCH_CP3C falls back to the canonical build tree.

    BENCH_CASE_DIR=<copy> BENCH_CASE_CACHE=<copy> \
    BENCH_CP3C=<cp3c> PYTHONPATH=scripts/benchmarks/custom \
    python runner.py --reps 1
"""
from __future__ import annotations

import argparse
import json
import os
import shutil
import sys
import threading
import time
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path
from urllib.parse import parse_qs, urlparse

import benchlib

NAME = "http-client-concurrent"
RELPATH = "network/http-client-concurrent"
REQUESTS = 2500
WAVE = 32
CHK_MOD = 1000003
FOLD_MOD = 1000000007


def chk(n):
    return (n * 31 + 7) % CHK_MOD


# Expected output derived mechanically from the workload constants;
# keep the literal check in the README (96853750 for these constants).
EXPECTED_FOLD = sum(chk(n) for n in range(REQUESTS)) % FOLD_MOD
EXPECTED = f"{REQUESTS}\nfold={EXPECTED_FOLD}"

GOOSE_OMIT = ("goose vendored stdlib has no http/tcp/socket client module "
              "(scripts/benchmarks/custom/goose/stdlib: base64, binary, csv, "
              "dictionary, exception, json, math, os, regex, std, vec); "
              "omitted rather than faked")

CONFIG = {'name': NAME,
 'relpath': RELPATH,
 'kind': 'compute',
 'expected': EXPECTED,
 'languages': ['cpp', 'rust', 'go', 'js', 'python', 'java', 'cp3', 'goose'],
 'omit': {'goose': GOOSE_OMIT},
 'hello': False,
 'churn': False,
 'server': False,
 'requests': REQUESTS,
 'wave': WAVE}

HEADER = (f"expected = {EXPECTED} | outbound concurrent HTTP client: "
          f"{REQUESTS} GET /item requests in waves of {WAVE} concurrent, "
          f"chk(N)=(N*31+7)%1000003, fold=sum(chk)%1000000007")


def _case_dir() -> Path:
    case_dir = Path(os.environ.get("BENCH_CASE_DIR") or Path(__file__).resolve().parents[6] / "benchmarks/custom/cases/network/http-client-concurrent")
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
        return bool(checker(language))
    if language == "cp3":
        return benchlib.CP3C is not None and Path(benchlib.CP3C).exists()
    if language == "python":
        return True
    tool = {"cpp": "g++", "rust": "rustc", "go": "go", "js": "node",
            "java": "javac", "goose": "goose"}.get(language, "")
    return bool(tool and shutil.which(tool))


class Handler(BaseHTTPRequestHandler):
    protocol_version = "HTTP/1.1"

    def log_message(self, format, *args):
        pass

    def respond(self, status, text):
        body = text.encode("utf-8")
        self.send_response(status)
        self.send_header("Content-Type", "text/plain")
        self.send_header("Content-Length", str(len(body)))
        self.end_headers()
        if self.command != "HEAD":
            try:
                self.wfile.write(body)
            except (BrokenPipeError, ConnectionResetError, OSError):
                pass

    def do_GET(self):
        parsed = urlparse(self.path)
        if parsed.path != "/item":
            self.respond(404, "not found")
            return
        values = parse_qs(parsed.query).get("i", [])
        try:
            n = int(values[0]) if values else -1
            if n < 0 or str(n) != values[0].strip():
                raise ValueError("bad i")
        except (ValueError, IndexError):
            self.respond(400, "bad request")
            return
        self.respond(200, f"item-{n}-{chk(n)}")


class Server(ThreadingHTTPServer):
    daemon_threads = True
    # Waves open up to 32 connections at once; the socketserver default
    # backlog (5) would refuse most of that burst.
    request_queue_size = 1024

    def handle_error(self, request, client_address):
        pass


def _is_built(row, output, inputs, argv, timeout=600):
    """benchlib build-cache pattern: True on success/cached, else False."""
    source = inputs[0] if isinstance(inputs, (list, tuple)) and inputs else inputs
    if output is not None and source is not None and benchlib.up_to_date(output, source):
        row["note"] = "build: cached"
        return True
    start = time.perf_counter()
    result = benchlib.run_command(argv, timeout=timeout)
    row["build_ms"] = (time.perf_counter() - start) * 1000.0
    if result.returncode != 0:
        row["note"] = (f"build failed: "
                       f"{benchlib.first_diagnostic(result.stderr or result.stdout)}")
        return False
    return True


def _build_argv(language, case_dir, row):
    """Build once (benchlib patterns); return argv_base or None."""
    benchlib.BUILD.mkdir(parents=True, exist_ok=True)
    exe = getattr(benchlib, "EXE", ".exe" if os.name == "nt" else "")
    if language == "cp3":
        start = time.perf_counter()
        ok, detail = benchlib.try_cp3_build(case_dir / "cp3")
        row["build_ms"] = (time.perf_counter() - start) * 1000.0
        if not ok:
            row["note"] = f"not runnable yet: {detail}"
            return None
        row["binary_kb"] = benchlib.stripped_size_kb(Path(detail))
        return [detail]
    if language == "cpp":
        # Mirrors prepare_new_server_entry (compute_build_spec omits the
        # `-lws2_32` this Winsock client links on Windows).
        source = case_dir / "cpp" / "main.cpp"
        output = benchlib.BUILD / f"{NAME}-cpp{exe}"
        argv = ["g++", "-std=c++20", "-O3", "-o", str(output), str(source)]
        if os.name == "nt":
            argv.append("-lws2_32")
        if not _is_built(row, output, [source], argv):
            return None
        row["binary_kb"] = benchlib.stripped_size_kb(output)
        return [str(output)]
    if language == "rust":
        source = case_dir / "rust" / "main.rs"
        output = benchlib.BUILD / f"{NAME}-rust{exe}"
        argv = ["rustc", "-C", "opt-level=3", *benchlib.rust_target_args(),
                "-o", str(output), str(source)]
        if not _is_built(row, output, [source], argv):
            return None
        row["binary_kb"] = benchlib.stripped_size_kb(output)
        return [str(output)]
    if language == "go":
        source = case_dir / "go" / "main.go"
        output = benchlib.BUILD / f"{NAME}-go{exe}"
        # No go.mod in this layout: build the single file, exactly like
        # compute_build_spec's go branch.
        argv = ["go", "build", "-o", str(output), str(source)]
        if not _is_built(row, output, [source], argv):
            return None
        row["binary_kb"] = benchlib.stripped_size_kb(output)
        return [str(output)]
    if language == "java":
        source = case_dir / "java" / "Main.java"
        outdir = benchlib.BUILD / f"{NAME}-java"
        class_file = outdir / "Main.class"
        if benchlib.up_to_date(class_file, source):
            row["note"] = "build: cached"
        else:
            outdir.mkdir(parents=True, exist_ok=True)
            if not _is_built(row, None, [],
                             ["javac", "-d", str(outdir), str(source)],
                             timeout=300):
                return None
        row["binary_kb"] = benchlib.stripped_size_kb(class_file)
        return ["java", "-cp", str(outdir), "Main"]
    if language == "js":
        return ["node", str(case_dir / "js" / "main.mjs")]
    if language == "python":
        return [sys.executable, str(case_dir / "python" / "main.py")]
    row["note"] = f"no build path for {language}"
    return None


def run_trial(language, case_dir, port, reps):
    row = {"language": language, "build_ms": None, "runs_ms": [],
           "output": None, "note": "", "peak_rss_mb": None,
           "binary_kb": None, "match": False}
    argv_base = _build_argv(language, case_dir, row)
    if argv_base is None:
        return row
    argv = [*argv_base, str(port)]
    for sample in range(reps):
        result, wall_ms, peak = benchlib.run_measured(argv, timeout=300)
        if result.returncode != 0:
            row["note"] = (f"run failed: "
                           f"{benchlib.first_diagnostic(result.stderr or result.stdout)}")
            row["runs_ms"].clear()
            return row
        out = (result.stdout or "").replace("\r\n", "\n").replace("\r", "\n").strip()
        if out != EXPECTED:
            row["output_error"] = f"run {sample + 1}: output {out!r}; expected {EXPECTED!r}"
            row["runs_ms"].clear()
            return row
        row["runs_ms"].append(wall_ms)
        row["output"] = out
        row["match"] = True
        if peak is not None:
            row["peak_rss_mb"] = max(row["peak_rss_mb"] or 0.0, peak / 1048576.0)
    return row


def main(argv=None) -> int:
    parser = getattr(benchlib, "_case_parser", None)()
    if parser is None:  # pragma: no cover - benchlib always ships it today
        parser = argparse.ArgumentParser()
        parser.add_argument("--reps", type=int, default=1)
    parser.description = "http-client-concurrent: runner-owned mock server, waves of concurrent clients"
    args, _unknown = parser.parse_known_args(argv)
    reps = getattr(args, "reps", 1) or 1

    _resolve_cp3c()
    case_dir = _case_dir()
    benchlib.BUILD.mkdir(parents=True, exist_ok=True)
    print("state:started", flush=True)

    rows = []
    omit_list = []
    try:
        for language in CONFIG["languages"]:
            if language in CONFIG["omit"]:
                reason = CONFIG["omit"][language]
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
            # Fresh mock server (new ephemeral port) per language: closed
            # sockets from earlier trials sit in TIME_WAIT against the old
            # destination port only, so sequential trials cannot exhaust
            # each other's ephemeral ports (see README).
            server = Server(("127.0.0.1", 0), Handler)
            port = server.server_address[1]
            thread = threading.Thread(
                target=server.serve_forever, kwargs={"poll_interval": 0.05},
                daemon=True)
            thread.start()
            try:
                try:
                    row = run_trial(language, case_dir, port, reps)
                except Exception as exc:  # never lose the server shutdown
                    row = {"language": language, "build_ms": None, "runs_ms": [],
                           "output": None, "note": f"run failed: {exc}",
                           "peak_rss_mb": None, "binary_kb": None, "match": False}
            finally:
                server.shutdown()
                server.server_close()
                thread.join(timeout=10)
            rows.append(row)
    finally:
        pass  # server lifecycle is per-language now (see loop body)

    print("state:done", flush=True)
    payload = {"task": RELPATH, "name": NAME, "table": "compute",
               "header": HEADER, "expected": EXPECTED,
               "rows": rows, "omits": omit_list}
    print("RESULT " + json.dumps(payload), flush=True)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
