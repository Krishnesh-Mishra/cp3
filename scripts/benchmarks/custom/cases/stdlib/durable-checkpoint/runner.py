#!/usr/bin/env python3
"""durable-checkpoint case runner (custom protocol driver).

benchlib.compute_case_main cannot drive this case: the entry's `write`
mode commits COMMIT_FIRST records, prints READY, then blocks forever --
the measurement is spawn write -> read READY -> hard-kill the process
tree (benchlib.kill_process_tree) -> spawn recover -> final output.
This runner therefore performs that sequence itself per language, then
emits the same state protocol + RESULT payload shape as
compute_case_main (task=stdlib/durable-checkpoint, table=compute,
header, expected, rows, omits), so scripts/benchmarks/custom/run_suite.py
renders it with benchlib.print_compute_table unchanged. Row shape
mirrors run_compute_trial exactly:
  {"language", "build_ms", "runs_ms", "output", "note",
   "peak_rss_mb", "binary_kb"} (+ "output_error" on output mismatch).

Builds reuse benchlib helpers with the usual suite semantics:
BENCH_CASE_DIR is this case's (cache-copied) directory and builds land
in benchlib.BUILD. The checkpoint log lives in a per-language temp
workdir (cwd of both children) and is deleted afterwards; the write
child is killed in a finally block so it never outlives a failure.

Standalone (no suite env): BENCH_CASE_DIR defaults to this file's
directory, BENCH_CP3C falls back to the canonical build tree, and
`--selftest --lang <lang>` runs one language and prints its row.

    python runner.py --selftest --lang python
"""
from __future__ import annotations

import argparse
import json
import os
import queue
import shutil
import subprocess
import sys
import tempfile
import threading
import time
from pathlib import Path

import benchlib

TOTAL = 20000
COMMIT_FIRST = 10000
READY_LINE = f"READY {COMMIT_FIRST}"
LOG_NAME = "checkpoint.log"
EXPECTED = "20000\n993378"

CONFIG = {'name': 'durable-checkpoint',
 'relpath': 'stdlib/durable-checkpoint',
 'kind': 'compute',
 'expected': EXPECTED,
 'languages': ['cpp', 'rust', 'go', 'js', 'python', 'java', 'cp3', 'goose'],
 'omit': {},
 'hello': False,
 'churn': False,
 'server': False,
 'total': TOTAL,
 'commit_first': COMMIT_FIRST}

HEADER = (f"expected = {EXPECTED} | kill-and-recover checkpoint: "
          f"{COMMIT_FIRST} fsync commits, hard-kill, recover to {TOTAL} records")


def _case_dir() -> Path:
    case_dir = Path(os.environ.get("BENCH_CASE_DIR") or Path(__file__).resolve().parents[6] / "benchmarks/custom/cases/stdlib/durable-checkpoint")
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


def _await_ready(proc: subprocess.Popen, timeout: float = 180.0) -> bool:
    """Read the write child's stdout until READY <n>; False on EOF/timeout."""
    lines: queue.Queue = queue.Queue()

    def reader() -> None:
        try:
            for line in proc.stdout or []:
                lines.put(line)
        except (OSError, ValueError):
            pass
        lines.put(None)

    threading.Thread(target=reader, daemon=True).start()
    deadline = time.perf_counter() + timeout
    while time.perf_counter() < deadline:
        try:
            line = lines.get(timeout=max(0.1, deadline - time.perf_counter()))
        except queue.Empty:
            return False
        if line is None:
            return False
        if line.strip() == READY_LINE:
            return True
    return False


def _count_log(path: Path) -> int | None:
    try:
        with open(path, encoding="utf-8", errors="replace") as handle:
            return sum(1 for line in handle if line.strip())
    except OSError:
        return None


def run_trial(language: str, case_dir: Path) -> dict:
    """Build (once, benchlib caching) + one write->kill->recover run."""
    row: dict = {"language": language, "build_ms": None, "runs_ms": [],
                 "output": None, "note": "", "peak_rss_mb": None,
                 "binary_kb": None}
    benchlib.BUILD.mkdir(parents=True, exist_ok=True)

    if language == "cp3":
        start = time.perf_counter()
        ok, detail = benchlib.try_cp3_build(case_dir / "cp3")
        row["build_ms"] = (time.perf_counter() - start) * 1000.0
        if not ok:
            # Mirror run_compute_trial's cp3 failure row; never omit cp3.
            row["note"] = f"not runnable yet: {detail}"
            return row
        argv_base = [detail]
        row["binary_kb"] = benchlib.stripped_size_kb(Path(detail))
    else:
        spec = benchlib.compute_build_spec(language, CONFIG["name"])
        if spec is not None:
            build_argv, output, source = spec
            if benchlib.up_to_date(output, source):
                row["note"] = "build: cached"
            else:
                start = time.perf_counter()
                result = benchlib.run_command(build_argv, timeout=600)
                row["build_ms"] = (time.perf_counter() - start) * 1000.0
                if result.returncode != 0:
                    detail = benchlib.first_diagnostic(result.stderr or result.stdout)
                    row["note"] = f"build failed: {detail}"
                    return row
            row["binary_kb"] = benchlib.stripped_size_kb(output)
        argv_base = benchlib.compute_run_argv(language, CONFIG["name"])

    workdir = Path(tempfile.mkdtemp(prefix=f"durable-checkpoint-{language}-"))
    write_proc: subprocess.Popen | None = None
    try:
        start = time.perf_counter()
        write_proc = subprocess.Popen(
            [*argv_base, "write"], cwd=str(workdir),
            stdout=subprocess.PIPE, stderr=subprocess.PIPE,
            text=True, encoding="utf-8", errors="replace", bufsize=1)
        try:
            ready = _await_ready(write_proc)
        finally:
            # Hard-kill the whole tree, success or failure: the write
            # child blocks forever by design and must never outlive us.
            if write_proc.poll() is None:
                benchlib.kill_process_tree(write_proc)
        if not ready:
            err = ""
            try:
                _, err = write_proc.communicate(timeout=15)
            except subprocess.TimeoutExpired:
                benchlib.kill_process_tree(write_proc)
            row["note"] = ("run failed: write child never printed "
                           f"{READY_LINE!r}: "
                           f"{benchlib.first_diagnostic(err or '')}")
            row["runs_ms"].clear()
            return row

        committed = _count_log(workdir / LOG_NAME)
        if committed != COMMIT_FIRST:
            row["note"] = ("run failed: expected exactly "
                           f"{COMMIT_FIRST} committed records after "
                           f"{READY_LINE}, found {committed}")
            return row

        result = benchlib.run_command([*argv_base, "recover"],
                                      cwd=workdir, timeout=900)
        elapsed_ms = (time.perf_counter() - start) * 1000.0
        if result.returncode != 0:
            row["note"] = ("run failed: "
                           f"{benchlib.first_diagnostic(result.stderr or result.stdout)}")
            row["runs_ms"].clear()
            return row
        out = (result.stdout or "").replace("\r\n", "\n").replace("\r", "\n").strip()
        if out != EXPECTED:
            # Mirror run_compute_trial's mismatch row (printer blockers it).
            row["output_error"] = f"run 1: output {out!r}; expected {EXPECTED!r}"
            row["runs_ms"].clear()
            return row
        row["runs_ms"] = [elapsed_ms]
        row["output"] = out
        return row
    finally:
        if write_proc is not None and write_proc.poll() is None:
            benchlib.kill_process_tree(write_proc)
        shutil.rmtree(workdir, ignore_errors=True)


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    # Accept the suite's forwarded flags exactly like _case_parser does.
    case_parser = getattr(benchlib, "_case_parser", None)
    if case_parser is not None:
        parser = case_parser()
        parser.description = "durable-checkpoint: write -> READY -> kill tree -> recover"
    else:  # pragma: no cover - benchlib always ships _case_parser today
        parser.add_argument("--reps", type=int, default=1)
    parser.add_argument("--selftest", action="store_true",
                        help="standalone single-language verification run")
    parser.add_argument("--lang", default=None,
                        help="run only this language (with --selftest)")
    args, _unknown = parser.parse_known_args(argv)

    _resolve_cp3c()
    case_dir = _case_dir()
    benchlib.BUILD.mkdir(parents=True, exist_ok=True)
    print("state:started", flush=True)

    languages = [args.lang] if getattr(args, "lang", None) else list(CONFIG["languages"])
    omits_config = CONFIG.get("omit") or {}
    rows: list[dict] = []
    omit_list: list[dict] = []
    for language in languages:
        if language in omits_config:
            reason = omits_config[language]
            print(f"state:omit-lang:{language}:{reason}", flush=True)
            omit_list.append({"language": language, "reason": reason, "kind": "omit"})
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
        row = run_trial(language, case_dir)
        rows.append(row)
        if getattr(args, "selftest", False):
            print(f"selftest {language}: runs_ms={row['runs_ms']} "
                  f"output={row['output']!r} note={row['note']!r}", file=sys.stderr, flush=True)

    print("state:done", flush=True)
    payload = {"task": CONFIG["relpath"], "name": CONFIG["name"],
               "table": "compute", "header": HEADER, "expected": EXPECTED,
               "rows": rows, "omits": omit_list}
    print("RESULT " + json.dumps(payload), flush=True)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
