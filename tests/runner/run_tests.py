#!/usr/bin/env python3
# =============================================================================
# tests/runner/run_tests.py - the cp3c test harness.
#
# Discovers every tests/cases/**/<name>.expect.json, pairs it with the sibling
# <name>.cp3, runs cp3c, and compares the result against the frozen schema
# documented in tests/cases/README.md.
#
# A supported program exits 0, a real compile error exits 1, and a usage error
# exits 2. A case that exits any other way is a normal failure.
#
# Cases living under a `_ambiguous/` directory are *open-question markers*, not
# assertions (see docs/rough/DECISIONS.md, "Harness policy for `_ambiguous/` cases"). They
# are discovered and reported in their own `ambiguous` bucket with the question
# text pulled from `error.contains`, and are never counted as pass/fail and
# never affect the exit code. Pass --strict-ambiguous to run them as ordinary
# cases instead (used when a resolution lands and a marker is promoted into its
# parent category).
#
# Usage:
#   python tests/runner/run_tests.py [--cp3c PATH] [--cases DIR]
#                                    [--filter SUBSTR] [--json] [--verbose]
#                                    [--strict-ambiguous]
#                                    [--write-registry [PATH]]
#                                    [--no-bench] [--bench-args "ARGS"]
#                                    [--jobs N] [--progress | --no-progress]
#
# --cp3c is optional: the platform's canonical build tree is searched
# (build/windows-release/bin/cp3c.exe on Windows, build/linux-release/bin/cp3c
# elsewhere, plus the legacy build/bin layout). If no compiler is found, the
# runner configures and builds one into that tree (Ninja when available, jobs
# = $CP3C_BUILD_PARALLEL or 20) before running the corpus. An explicit --cp3c
# is honored exactly as given and is never silently rebuilt.
#
# Before running cases, the runner resolves the compiler, compiles and runs
# a console.log("Hello World") probe, and prints the result
# ("preflight: ok (...)"). A failing probe aborts with exit code 2 before any
# case runs.
#
# Beta one is Clang-only. The corpus runs once against the Clang that cp3c
# resolves (the saved choice, or auto-detected newest usable install); there is
# no compiler matrix.
#
# Interactive runs show a live one-line status (completed/total, pass/fail/skip
# counts, elapsed time, estimated time left and ETA). It is redrawn about once
# per second and the previous text is overwritten, so the terminal does not
# fill with status lines. The display is on automatically when stdout is a
# terminal; --progress forces it, --no-progress disables it, and --json always
# disables it so the JSON stays parseable.
#
# --jobs N runs the corpus pass with up to N cp3c subprocesses in flight at
# once (stdlib only, ThreadPoolExecutor plus a small dispatcher). The default
# is one per logical CPU (at least one): the C++ compiler is the expensive
# child, so a larger machine can be saturated. If memory/process pressure does
# make a parallel compile fail or time out, the runner retries those cases
# serially (see retry_transient_failures), so the default can use every core.
# --jobs 1 is the unchanged sequential path and any N >= 1 is accepted. Each
# case still runs exactly the same command
# with the same cwd and timeout, and per-case outcomes
# are buffered and printed in the same order the sequential runner prints them,
# so the per-case lines, the `_ambiguous/` listing and the summary stay
# deterministic and each case's output is attributable to that case. Run-mode
# cases are parallelised across project roots only: cp3c writes its build
# intermediates (shared runtime objects, build manifest) into
# `<projectRoot>/.cp3/`, so two building cases from the same root are never in
# flight together (that would race on those files); check-mode cases are
# frontend-only and never occupy a root, and different roots are fully
# independent. The bench pass stays sequential
# (`benchmarks/runner/run_benchmark.py` is a pinned measurement suite), so --jobs only
# affects the corpus pass.
#
# After the corpus pass the cross-language benchmark suite
# (benchmarks/runner/run_benchmark.py) runs automatically (D67), streams its output,
# and re-prints the performance-gate WARN / BIG WARN lines at the end.
# --no-bench skips the bench pass; --bench is still accepted as an explicit
# (now redundant) request; --json skips the bench pass with a note.
#
# Exit code: 0 when no case failed (all passed or all skipped), 1 otherwise.
# =============================================================================
from __future__ import annotations

import argparse
import fnmatch
import json
import os
import signal
import platform
import re
import shlex
import shutil
import subprocess
import sys
import tempfile
import threading
import time
from concurrent.futures import FIRST_COMPLETED, ThreadPoolExecutor, wait
from dataclasses import dataclass, field
from pathlib import Path
from typing import Optional

# --- Open-question markers ---------------------------------------------------
# Any path with this directory segment is a marker, not an assertion.
AMBIGUOUS_DIR = "_ambiguous"
# The question text is carried verbatim in `error.contains`, prefixed with
# "AMBIGUOUS:". Strip that prefix for display/registry purposes.
_AMBIGUOUS_PREFIX = re.compile(r"^\s*AMBIGUOUS\s*[:\-]\s*", re.IGNORECASE)
DEFAULT_REGISTRY = "AMBIGUITIES.md"

REPO_ROOT = Path(__file__).resolve().parents[2]

# --- Diagnostic-line parsing -------------------------------------------------
# Canonical diagnostic line shape the CLI is expected to emit:
#   <path>:<line>:<col>: <severity>: <CODE>: <message>
# The loose pattern is a tolerant fallback for any line that carries both a
# :line:col: location and a CP3xxxx code in some other order.
_CANONICAL = re.compile(
    r"^(?P<path>.+?):(?P<line>\d+):(?P<col>\d+):\s*"
    r"(?P<sev>[A-Za-z]+):\s*(?P<code>CP3[0-9A-Za-z]+)\b(?P<rest>.*)$"
)
# Fallback pieces, applied to any line the canonical shape does not match.
_CODE_ANYWHERE = re.compile(r"CP3[0-9A-Za-z]+")
_LOCATION = re.compile(r"(?<![0-9A-Za-z])(?P<line>\d+):(?P<col>\d+)(?![0-9])")


def _normalize_newlines(text: str) -> str:
    return text.replace("\r\n", "\n").replace("\r", "\n")


def _decode(data: Optional[bytes]) -> str:
    if not data:
        return ""
    return _normalize_newlines(data.decode("utf-8", errors="replace"))


@dataclass
class Diagnostic:
    line: Optional[int]
    col: Optional[int]
    code: Optional[str]
    text: str


def parse_diagnostics(output: str) -> list[Diagnostic]:
    found: list[Diagnostic] = []
    for raw in output.splitlines():
        line = raw.rstrip("\n")
        if not line.strip():
            continue
        m = _CANONICAL.match(line)
        if m:
            found.append(
                Diagnostic(
                    int(m.group("line")),
                    int(m.group("col")),
                    m.group("code"),
                    line,
                )
            )
            continue
        code_m = _CODE_ANYWHERE.search(line)
        if code_m:
            loc_m = _LOCATION.search(line)
            found.append(
                Diagnostic(
                    int(loc_m.group("line")) if loc_m else None,
                    int(loc_m.group("col")) if loc_m else None,
                    code_m.group(0),
                    line,
                )
            )
    return found


def _code_pattern_to_regex(pattern: str) -> re.Pattern[str]:
    # 'x'/'X'/'?' match one character; '*' matches any run. A run of two or
    # more wildcard characters is treated as "any run" - this is what makes the
    # frozen placeholder code "CP3xxxx" match a real code such as "CP3408"
    # (which has only three digits). Everything else is literal.
    out = []
    i = 0
    while i < len(pattern):
        ch = pattern[i]
        if ch == "*":
            out.append(".*")
        elif ch in "xX?":
            run = 0
            while i < len(pattern) and pattern[i] in "xX?":
                run += 1
                i += 1
            out.append(".*" if run >= 2 else ".")
            continue
        else:
            out.append(re.escape(ch))
        i += 1
    return re.compile("^" + "".join(out) + "$")


def diagnostic_matches(expected: dict, diag: Diagnostic) -> bool:
    code = expected.get("code")
    if code:
        if not diag.code or not _code_pattern_to_regex(str(code)).match(diag.code):
            return False
    want_line = expected.get("line")
    if want_line is not None:
        if diag.line != int(want_line):
            return False
    want_col = expected.get("col")
    if want_col is not None:
        if diag.col != int(want_col):
            return False
    contains = expected.get("contains")
    if contains:
        if str(contains) not in diag.text:
            return False
    return True


def is_ambiguous_parts(parts: tuple[str, ...]) -> bool:
    """True when a relative path contains an exact `_ambiguous` segment."""
    return AMBIGUOUS_DIR in parts


def extract_question(spec: dict) -> str:
    """Pull the open question out of a marker's `error.contains`.

    The spec-test agents wrote `{"error": {"contains": "AMBIGUOUS: <question>"}}`.
    Returns the question text with the `AMBIGUOUS:` prefix removed, or a
    descriptive placeholder when the marker is malformed.
    """
    err = spec.get("error")
    raw = ""
    if isinstance(err, dict) and err.get("contains") is not None:
        raw = str(err.get("contains"))
    elif isinstance(err, str):
        raw = err
    elif err is not None:
        raw = str(err)
    text = _AMBIGUOUS_PREFIX.sub("", raw).strip()
    return text or "(no question text)"


def _md_cell(text: str) -> str:
    """Make text safe for a single Markdown table cell."""
    return " ".join(text.split()).replace("|", "\\|")


def render_registry(markers: list["Case"], cases_dir: Path) -> str:
    """Render the AMBIGUITIES.md registry, grouped by category."""
    groups: dict[str, list[tuple[str, str]]] = {}
    for case in markers:
        try:
            rel = case.expect_path.relative_to(cases_dir).as_posix()
        except ValueError:  # pragma: no cover - defensive
            rel = case.expect_path.as_posix()
        # Category = the marker's parent folder chain minus the `_ambiguous` part.
        parent = [p for p in Path(rel).parts[:-1] if p != AMBIGUOUS_DIR]
        group = "/".join(parent) or "(root)"
        groups.setdefault(group, []).append((rel, case.question))

    out: list[str] = []
    out.append("# cp3c open spec questions (`_ambiguous/` registry)")
    out.append("")
    out.append(
        "Every file below is an **open-question marker**, not a conformance "
        "assertion: it records a point the spec does not pin down. The harness "
        "(`tests/runner/run_tests.py`) discovers them, reports them in a separate "
        "`ambiguous` bucket, and never counts them as pass or fail."
    )
    out.append("")
    out.append(
        "This file is generated. Regenerate it with:"
    )
    out.append("")
    out.append("```bash")
    out.append("python tests/runner/run_tests.py --write-registry")
    out.append("```")
    out.append("")
    out.append(f"**Total markers: {len(markers)}** across {len(groups)} categor"
               f"{'y' if len(groups) == 1 else 'ies'}.")
    out.append("")
    out.append("| Category | Markers |")
    out.append("| --- | ---: |")
    for group in sorted(groups):
        out.append(f"| `{group}` | {len(groups[group])} |")
    out.append(f"| **Total** | **{len(markers)}** |")
    out.append("")

    for group in sorted(groups):
        out.append(f"## `{group}`")
        out.append("")
        out.append("| case file | question |")
        out.append("| --- | --- |")
        for rel, question in sorted(groups[group]):
            out.append(f"| `{rel}` | {_md_cell(question)} |")
        out.append("")

    return "\n".join(out).rstrip() + "\n"


# --- Case model --------------------------------------------------------------
@dataclass
class Case:
    category: str
    name: str
    cp3_path: Path
    expect_path: Path
    spec: dict = field(default_factory=dict)
    ambiguous: bool = False
    question: str = ""

    @property
    def display(self) -> str:
        return f"{self.category}/{self.name}" if self.category else self.name


@dataclass
class Outcome:
    case: Case
    status: str  # "passed" | "failed" | "skipped" | "ambiguous"
    detail: str = ""


def _format_duration(seconds: float) -> str:
    """Compact human-readable duration for the live status line."""
    total = max(0, int(seconds + 0.5))
    hours, rem = divmod(total, 3600)
    minutes, secs = divmod(rem, 60)
    if hours:
        return f"{hours}h {minutes:02d}m"
    if minutes:
        return f"{minutes}m {secs:02d}s"
    return f"{secs}s"


class LiveProgress:
    """One-line live status for an interactive corpus run.

    The reporter owns the bottom line of the terminal. It redraws about once a
    second, using `\\r` and padding over the previous text rather than ANSI
    escape codes, so it also works in the classic Windows console. The display
    is disabled when stdout is not a terminal (or when --json is used), which
    keeps redirected output and machine-readable output clean. `--progress`
    forces it on for a non-terminal stream.
    """

    def __init__(
        self,
        stream=None,
        interval: float = 1.0,
        enabled: Optional[bool] = None,
    ) -> None:
        self._stream = stream or sys.stdout
        self._enabled = (
            self._stream.isatty() if enabled is None else bool(enabled)
        )
        self._interval = interval
        self._lock = threading.Lock()
        self._stop = threading.Event()
        self._thread: Optional[threading.Thread] = None
        self._active = False
        self._started = 0.0
        self._label = ""
        self._total = 0
        self._completed = 0
        self._passed = 0
        self._failed = 0
        self._skipped = 0
        self._inflight = 0
        self._current = ""
        self._last_len = 0

    @property
    def enabled(self) -> bool:
        return self._enabled

    def begin(self, label: str, total: int) -> None:
        """Start (or restart) the reporter for one phase."""
        if not self._enabled or total <= 0:
            return
        old = self._thread
        if old is not None and old.is_alive():
            self._stop.set()
            old.join(timeout=2.0)
        with self._lock:
            self._label = label
            self._total = total
            self._completed = 0
            self._passed = 0
            self._failed = 0
            self._skipped = 0
            self._inflight = 0
            self._current = ""
            self._last_len = 0
            self._started = time.monotonic()
            self._stop.clear()
            self._active = True
        self._thread = threading.Thread(
            target=self._run, name="cp3-test-progress", daemon=True
        )
        self._thread.start()

    def advance(self, status: str) -> None:
        """Record one finished case."""
        if not self._enabled:
            return
        with self._lock:
            self._completed += 1
            if status == "passed":
                self._passed += 1
            elif status == "failed":
                self._failed += 1
            elif status == "skipped":
                self._skipped += 1

    def set_inflight(self, count: int, current: str = "") -> None:
        """Publish how many cases are running (and, serially, which one)."""
        if not self._enabled:
            return
        with self._lock:
            self._inflight = max(0, count)
            self._current = current

    def message(self, text: str) -> None:
        """Print a normal line without losing the live status."""
        if not self._enabled:
            print(text, file=sys.stderr, flush=True)
            return
        with self._lock:
            self._clear_line_locked()
            self._stream.write(text + "\n")
            self._stream.flush()
            if self._active:
                self._render_locked()

    def finish(self) -> None:
        """Stop redrawing, leave the final status line in place, then newline."""
        if not self._enabled:
            return
        with self._lock:
            if not self._active:
                return
            self._active = False
        self._stop.set()
        thread = self._thread
        if thread is not None:
            thread.join(timeout=2.0)
        with self._lock:
            self._render_locked()
            self._stream.write("\n")
            self._stream.flush()
            self._last_len = 0
        self._thread = None

    def _run(self) -> None:
        while not self._stop.is_set():
            with self._lock:
                if self._active:
                    self._render_locked()
            self._stop.wait(self._interval)

    @staticmethod
    def _terminal_width() -> int:
        try:
            columns = shutil.get_terminal_size((120, 24)).columns
        except OSError:  # pragma: no cover - defensive
            columns = 120
        # Leave the final column alone: writing it can scroll the console.
        return max(20, columns - 1)

    def _clear_line_locked(self) -> None:
        if self._last_len <= 0:
            return
        count = min(self._last_len, self._terminal_width())
        self._stream.write("\r" + " " * count + "\r")
        self._stream.flush()
        self._last_len = 0

    def _status_text_locked(self) -> str:
        elapsed = max(0.0, time.monotonic() - self._started)
        total = self._total
        done = min(self._completed, total)
        percent = (100.0 * done / total) if total else 100.0
        parts = [
            f"{self._label} {done}/{total} ({percent:.1f}%)",
            f"pass {self._passed} fail {self._failed} skip {self._skipped}",
            f"elapsed {_format_duration(elapsed)}",
        ]
        if done >= total:
            parts.append("left 0s")
        elif done > 0 and elapsed > 0:
            rate = done / elapsed
            remaining = (total - done) / rate
            parts.append(f"left ~{_format_duration(remaining)}")
            eta = time.strftime("%H:%M:%S", time.localtime(time.time() + remaining))
            parts.append(f"eta {eta}")
        else:
            parts.append("left --")
        if self._inflight:
            parts.append(f"{self._inflight} running")
        if self._current:
            parts.append(f"now {self._current}")
        return " | ".join(parts)

    def _render_locked(self) -> None:
        text = self._status_text_locked()
        width = self._terminal_width()
        if len(text) > width:
            text = text[: max(0, width - 3)] + "..."
        clear = min(max(self._last_len, len(text)), width)
        self._stream.write("\r" + text + " " * (clear - len(text)))
        self._stream.flush()
        self._last_len = len(text)


def discover_cases(cases_dir: Path, filter_substr: Optional[str],
                   progress: Optional[callable] = None,
                   ) -> tuple[list[Case], list[str]]:
    """Returns (cases, discovery_warnings). Never raises.

    A case is a folder that holds `main.cp3` (the program) and `output.json`
    (its expectation). The folder's name is the case's name; the folder chain
    above it is the case's category.
    """
    cases: list[Case] = []
    warnings: list[str] = []
    if not cases_dir.exists():
        warnings.append(f"cases directory not found: {cases_dir}")
        return cases, warnings

    def _p(msg: str) -> None:
        if progress is not None:
            progress(msg)

    # Two layouts are understood while the corpus migrates:
    #   <case>/main.cp3 + <case>/output.json            (the fixed-name layout)
    #   <name>.cp3 + <name>.expect.json                 (the flat layout)
    _p("scanning for output.json files...")
    expect_paths = list(cases_dir.rglob("output.json"))
    _p(f"  {len(expect_paths)} found")
    _p("scanning for *.expect.json files...")
    expect_paths2 = list(cases_dir.rglob("*.expect.json"))
    _p(f"  {len(expect_paths2)} found")
    discovered: list[tuple[Path, str, Path]] = []
    for expect_path in expect_paths:
        discovered.append((expect_path, expect_path.parent.name,
                           expect_path.parent / "main.cp3"))
    for expect_path in expect_paths2:
        stem = expect_path.name[: -len(".expect.json")]
        discovered.append((expect_path, stem, expect_path.parent / (stem + ".cp3")))
    discovered.sort(key=lambda item: item[0].as_posix())

    for expect_path, stem, cp3_path in discovered:
        rel = expect_path.relative_to(cases_dir)
        rel_str = str(rel).replace("\\", "/")
        if filter_substr:
            # Comma-separated list: a case matches when ANY substring hits.
            needles = [s.strip() for s in filter_substr.split(",") if s.strip()]
            if needles and not any(n in rel_str for n in needles):
                continue

        category = str(rel.parent).replace("\\", "/")
        if category == ".":
            category = ""

        spec: dict = {}
        try:
            spec = json.loads(expect_path.read_text(encoding="utf-8-sig"))
            if not isinstance(spec, dict):
                warnings.append(f"{rel_str}: expected a JSON object")
                spec = {}
        except (OSError, ValueError) as exc:
            warnings.append(f"{rel_str}: could not read/parse expect JSON ({exc})")

        ambiguous = is_ambiguous_parts(rel.parts)
        question = extract_question(spec) if ambiguous else ""
        cases.append(
            Case(category, stem, cp3_path, expect_path, spec, ambiguous, question)
        )
    return cases, warnings


def _default_compiler_build_dir() -> Path:
    """The canonical build tree for this host platform (Windows vs POSIX)."""
    if os.name == "nt":
        return REPO_ROOT / "build" / "windows-release"
    return REPO_ROOT / "build" / "linux-release"


def _default_compiler_candidates() -> list[Path]:
    """Per-platform candidates, plus the legacy build/bin layout."""
    exe = "cp3c.exe" if os.name == "nt" else "cp3c"
    candidates = [_default_compiler_build_dir() / "bin" / exe]
    candidates.append(REPO_ROOT / "build" / "bin" / exe)  # legacy layout
    return candidates


def _find_compiler() -> Optional[Path]:
    for candidate in _default_compiler_candidates():
        if candidate.is_file():
            return candidate.resolve()
    return None


def _try_build_compiler() -> Optional[Path]:
    """Configure and build the compiler into the canonical tree.

    Invoked only when no cp3c can be found and the user did not pin one with
    --cp3c. Prints progress to stderr so --json stdout stays parseable.
    """
    build_dir = _default_compiler_build_dir()
    generator = ["-G", "Ninja"] if shutil.which("ninja") else []
    parallel = os.environ.get("CP3C_BUILD_PARALLEL", "20")
    configure = ["cmake", "-S", str(REPO_ROOT), "-B", str(build_dir),
                 *generator, "-DCMAKE_BUILD_TYPE=Release"]
    print(f"cp3c not found; configuring and building it in {build_dir}",
          file=sys.stderr, flush=True)
    print(f"  {' '.join(configure)}", file=sys.stderr, flush=True)
    proc = subprocess.run(configure, cwd=str(REPO_ROOT))
    if proc.returncode != 0:
        print(f"error: cmake configure failed (exit {proc.returncode}); "
              f"no cp3c to run the corpus", file=sys.stderr, flush=True)
        return None
    build = ["cmake", "--build", str(build_dir), "--parallel", parallel]
    print(f"  {' '.join(build)}", file=sys.stderr, flush=True)
    proc = subprocess.run(build, cwd=str(REPO_ROOT))
    if proc.returncode != 0:
        print(f"error: cmake build failed (exit {proc.returncode}); "
              f"no cp3c to run the corpus", file=sys.stderr, flush=True)
        return None
    return _find_compiler()


def _resolve_compiler(path_arg: Optional[str]) -> Optional[Path]:
    """The cp3c to run the corpus against.

    Explicit --cp3c is honored exactly as given (with a `.exe` fallback on
    Windows); a missing explicit path is reported, never silently rebuilt.
    With no --cp3c, the platform's canonical build tree is searched, and if
    nothing is found there the compiler is configured and built on the spot.
    """
    print("  locating cp3c...", flush=True)
    if path_arg:
        candidate = Path(path_arg)
        if candidate.is_file():
            return candidate.resolve()
        # Allow "--cp3c build/bin/cp3c" without the extension on Windows.
        if os.name == "nt":
            with_exe = (
                candidate.with_suffix(candidate.suffix + ".exe")
                if candidate.suffix
                else Path(str(candidate) + ".exe")
            )
            if with_exe.is_file():
                return with_exe.resolve()
        return None
    found = _find_compiler()
    if found is not None:
        print(f"  found {found}", flush=True)
        return found
    return _try_build_compiler()


def _stop_process_tree(proc: subprocess.Popen) -> None:
    if sys.platform == "win32":
        try:
            subprocess.run(
                ["taskkill", "/F", "/T", "/PID", str(proc.pid)],
                stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, timeout=5)
        except (OSError, subprocess.TimeoutExpired):
            pass
        if proc.poll() is None:
            proc.kill()
    else:
        try:
            os.killpg(proc.pid, signal.SIGKILL)
        except ProcessLookupError:
            pass
    try:
        proc.wait(timeout=2)
    except subprocess.TimeoutExpired:
        pass


def _run_bounded(cmd: list[str], cwd, timeout: float,
                 cancelled: Optional[threading.Event] = None):
    # Children of cp3c can inherit output handles. Files let us reap the
    # compiler without waiting for a grandchild to close a pipe.
    windows = sys.platform == "win32"
    with tempfile.TemporaryFile() as out, tempfile.TemporaryFile() as err:
        proc = subprocess.Popen(
            cmd, cwd=cwd, stdin=subprocess.DEVNULL, stdout=out, stderr=err,
            creationflags=subprocess.CREATE_NEW_PROCESS_GROUP if windows else 0,
            start_new_session=not windows,
        )
        deadline = time.monotonic() + timeout
        rc = None
        try:
            while cancelled is None or not cancelled.is_set():
                remaining = deadline - time.monotonic()
                if remaining <= 0:
                    break
                try:
                    rc = proc.wait(timeout=min(remaining, 0.25))
                    break
                except subprocess.TimeoutExpired:
                    continue
        finally:
            if rc is None:
                _stop_process_tree(proc)
        out.seek(0)
        err.seek(0)
        return rc, out.read(), err.read()


def preflight(compiler: Path, timeout: float = 90.0) -> tuple[bool, str]:
    """Compile and run a minimal probe program before the corpus scan.

    Returns (ok, detail). The probe exercises exactly what the corpus will
    rely on: parse + typecheck + codegen + link + run. A cold incremental
    cache makes the first preflight slow; that is expected.
    """
    with tempfile.TemporaryDirectory(prefix="cp3-preflight-",
                                     ignore_cleanup_errors=True) as directory:
        return _run_preflight(compiler, Path(directory), timeout)


def _run_preflight(compiler: Path, tmpdir: Path, timeout: float) -> tuple[bool, str]:
    probe = tmpdir / "preflight.cp3"
    try:
        probe.write_text(
            'import console from "std/console";\nconsole.log("Hello World");\n',
            encoding="utf-8")
    except OSError as exc:
        return False, f"could not write probe to {tmpdir} ({exc})"
    try:
        rc, out, err = _run_bounded(
            [str(compiler), "run", str(probe)], tmpdir, timeout)
    except OSError as exc:
        return False, f"probe failed to start ({exc})"
    if rc is None:
        return False, f"probe timed out after {timeout:g}s"
    stdout = _decode(out)
    stderr = _decode(err)
    if rc != 0:
        tail = (stderr.strip() or stdout.strip()).splitlines()
        detail = next((line for line in tail if "error:" in line), tail[-1] if tail else "")
        return False, f"probe exited {rc}" + (f" ({detail.strip()})" if detail else "")
    if stdout != "Hello World\n" and stdout.rstrip("\r\n") != "Hello World":
        return False, f"probe printed {stdout!r} instead of 'Hello World'"
    return True, ""


def evaluate(case: Case, compiler: Path, timeout: float,
             cancelled: Optional[threading.Event] = None) -> Outcome:
    mode = case.spec.get("mode", "check")
    if mode not in ("run", "check"):
        mode = "check"

    if not case.cp3_path.is_file():
        return Outcome(case, "failed", f"missing source file: {case.cp3_path}")

    if cancelled is not None and cancelled.is_set():
        return Outcome(case, "skipped", "interrupted")
    cmd = [str(compiler), mode, str(case.cp3_path.resolve())]
    try:
        rc, out, err = _run_bounded(cmd, case.cp3_path.parent, timeout, cancelled)
    except FileNotFoundError:
        return Outcome(case, "skipped", "cp3c executable not found")
    except OSError as exc:  # pragma: no cover - defensive
        return Outcome(case, "skipped", f"could not run cp3c ({exc})")
    if rc is None:
        if cancelled is not None and cancelled.is_set():
            return Outcome(case, "skipped", "interrupted")
        return Outcome(case, "failed", f"timed out after {timeout:g}s")

    stdout = _decode(out)
    stderr = _decode(err)
    combined = stdout + "\n" + stderr
    exit_code = rc

    expected_error = case.spec.get("error")
    expected_stdout = _normalize_newlines(str(case.spec.get("stdout", "")))
    expected_exit = case.spec.get("exitCode", 0)

    # --- error cases ----------------------------------------------------------
    if expected_error is not None:
        if expected_exit is not None and exit_code != int(expected_exit):
            return Outcome(
                case,
                "failed",
                f"expected exit {expected_exit}, got {exit_code}",
            )
        if exit_code == 0:
            return Outcome(case, "failed", "expected a compile error, got exit 0")

        diags = parse_diagnostics(combined)
        for diag in diags:
            if diagnostic_matches(expected_error, diag):
                return Outcome(case, "passed")
        if not diags:
            return Outcome(
                case,
                "failed",
                "expected an error diagnostic, but none was found on stdout/stderr",
            )
        wanted = json.dumps(expected_error, sort_keys=True)
        got = "; ".join(d.text.strip() for d in diags[:4])
        return Outcome(case, "failed", f"no diagnostic matched {wanted} (got: {got})")

    # --- success cases --------------------------------------------------------
    if exit_code != int(expected_exit):
        tail = (stderr.strip() or stdout.strip()).splitlines()
        detail = next((line for line in tail if "error:" in line), tail[-1] if tail else "")
        hint = f" ({detail})" if detail else ""
        return Outcome(case, "failed", f"expected exit {expected_exit}, got {exit_code}{hint}")

    if stdout != expected_stdout:
        return Outcome(
            case,
            "failed",
            f"stdout mismatch: expected {expected_stdout!r}, got {stdout!r}",
        )

    return Outcome(case, "passed")


def project_root_of(case: Case) -> Path:
    """The directory cp3c treats as the case's project root.

    Mirrors cp3::cli::findProjectRoot(): the nearest ancestor of the case file
    (starting with its own directory) that holds a package.json, or the case's
    own directory when there is none. cp3c writes its build intermediates to
    `<projectRoot>/.cp3/` (shared runtime objects, build manifest), so the
    parallel runner schedules at most one case per returned directory at a
    time.
    """
    first = case.cp3_path.parent
    probe = first
    while True:
        if (probe / "package.json").is_file():
            return probe
        parent = probe.parent
        if parent == probe:
            return first
        probe = parent


_ANSI_RE = re.compile(r"\x1b\[[0-9;]*m")


def _classify_bench_gate_line(line: str) -> Optional[str]:
    """Classify one streamed benchmark line for the local gate summary.

    benchlib prints gate rows indented, prefixed with a glyph and (on a TTY)
    ANSI colour, so a column-0 ``startswith("WARN")`` check misses every
    printed gate line. Strip ANSI codes and leading whitespace/glyph, then
    match the tier word at the start. Returns ``"blocker"``, ``"big"``,
    ``"warn"``, ``"noise"`` or None.

    Noise-scale notes (a reference median under benchlib's noise floor, ratio
    deliberately not gated) get their own bucket: they are timing noise, not
    CP3 regressions, and must never read as warnings in this summary. The
    tiering itself (medians over repetitions, thresholds) lives in
    ``benchmarks/runner``; this classifier only keeps the local summary
    faithful to what the suite printed.
    """
    text = _ANSI_RE.sub("", line).lstrip()
    # Candidates: the line itself, and the line after benchlib's one-glyph
    # prefix token ("▲ BIG WARN ...", ASCII mode "x BLOCKER ...").
    candidates = [text]
    parts = text.split(None, 1)
    if len(parts) == 2:
        candidates.append(parts[1])
    for cand in candidates:
        if cand.startswith("BLOCKER"):
            return "blocker"
        if cand.startswith("BIG WARN"):
            return "big"
        if cand.startswith("WARN"):
            return "warn"
    if "is noise-scale, ratio not gated" in text:
        return "noise"
    return None


def run_benchmarks(extra_args: str) -> int:
    """Run benchmarks/runner/run_benchmark.py, stream its output, re-print gate lines.

    The benchmark suite is a separate, long-running measurement pass: it builds
    and runs every language entry, so it runs by default after the corpus pass
    (D67) and --no-bench skips it. Its output is streamed live; WARN and
    BIG WARN lines from the performance gate are collected and re-printed in a
    compact block at the end so gate regressions cannot scroll away.
    extra_args is split shell-style; it is empty unless --bench-args was given.
    Returns the bench exit code (0 for a clean run, 1 for a gate/error failure).
    """
    script = REPO_ROOT / "benchmarks" / "runner" / "run_benchmark.py"
    argv = [sys.executable, str(script)] + shlex.split(extra_args)
    print()
    print("== benchmarks ==")
    print(f"  command: {' '.join(argv)}")
    print()
    gate_buckets: dict[str, list[str]] = {
        "blocker": [], "big": [], "warn": [], "noise": [],
    }
    if not script.is_file():
        print(f"  error: {script} not found", file=sys.stderr)
        return 1
    try:
        process = subprocess.Popen(
            argv,
            stdout=subprocess.PIPE,
            stderr=subprocess.STDOUT,
            text=True,
        )
    except OSError as exc:
        print(f"  error: could not start benchmarks ({exc})", file=sys.stderr)
        return 1
    assert process.stdout is not None
    for line in process.stdout:
        print(line, end="")
        tier = _classify_bench_gate_line(line)
        if tier is not None:
            gate_buckets[tier].append(_ANSI_RE.sub("", line).strip())
    exit_code = process.wait()
    print()
    blockers = len(gate_buckets["blocker"])
    big = len(gate_buckets["big"])
    plain = len(gate_buckets["warn"])
    noise = len(gate_buckets["noise"])
    if blockers or big or plain or noise:
        print(f"  bench gate: {blockers} BLOCKER(s), {big} BIG WARN(s), "
              f"{plain} WARN(s), {noise} noise-scale note(s) not gated "
              f"(performance gate, see benchmarks/README.md)")
        for tier in ("blocker", "big", "warn"):
            for warning in gate_buckets[tier]:
                print(f"    {warning}")
    else:
        print("  bench gate: no warnings")
    if exit_code != 0:
        print(f"  bench suite exited with code {exit_code}")
    return exit_code


def run_package_tests(extra_args: str) -> int:
    """Run tests/cases/legacy/v0.2.5/package-test/runner.py, stream its output.

    The packaging corpus drives a *scenario* per case (build a package, pack
    it, install it, consume it from another project), which the language
    corpus cannot express - one case there is one command. It lives in its
    own suite and runs after the corpus pass; --no-package-tests skips it.
    Returns the suite's exit code (0 for a clean run, 1 for a failure).
    """
    script = REPO_ROOT / "tests" / "cases" / "legacy" / "v0.2.5" / "package-test" / "runner.py"
    argv = [sys.executable, str(script)] + shlex.split(extra_args)
    print()
    print("== packaging ==")
    print(f"  command: {' '.join(argv)}")
    print()
    if not script.is_file():
        print(f"  error: {script} not found", file=sys.stderr)
        return 1
    try:
        process = subprocess.Popen(
            argv,
            stdout=subprocess.PIPE,
            stderr=subprocess.STDOUT,
            text=True,
        )
    except OSError as exc:
        print(f"  error: could not start the packaging suite ({exc})", file=sys.stderr)
        return 1
    assert process.stdout is not None
    for line in process.stdout:
        print(line, end="")
    exit_code = process.wait()
    if exit_code != 0:
        print(f"  packaging suite exited with code {exit_code}")
    return exit_code


def main(argv: Optional[list[str]] = None) -> int:
    parser = argparse.ArgumentParser(
        description="cp3c test harness (discovers tests/cases/**/*.expect.json)."
    )
    parser.add_argument("--cp3c", default=None, help="path to the cp3c executable")
    parser.add_argument(
        "--cases",
        default=str(REPO_ROOT / "tests" / "cases"),
        help="root directory containing case folders (default: tests/cases)",
    )
    parser.add_argument("--filter", dest="filter_substr", default=None,
                        help="only run cases whose relative path contains SUBSTR "
                             "(comma-separated list matches any of the substrings)")
    parser.add_argument("--json", action="store_true", help="emit machine-readable JSON")
    parser.add_argument("--verbose", "-v", action="store_true",
                        help="print every case, not just failures")
    parser.add_argument("--strict-ambiguous", dest="strict_ambiguous", action="store_true",
                        help="run `_ambiguous/` markers as ordinary cases (opt-in; they "
                             "then count as pass/fail and can affect the exit code)")
    parser.add_argument("--write-registry", dest="write_registry", nargs="?", const="",
                        default=None, metavar="PATH",
                        help="write the `_ambiguous/` marker registry and exit "
                             "(default: tests/cases/AMBIGUITIES.md)")
    parser.add_argument("--timeout", type=float, default=300.0,
                        help="per-case timeout in seconds (default: 300)")
    default_jobs = max(1, os.cpu_count() or 1)
    parser.add_argument("--jobs", type=int, default=default_jobs, metavar="N",
                        help="run up to N cases concurrently during the corpus "
                             "pass (default: %(default)s, one per logical CPU; "
                             "pass 1 for the strictly sequential runner, or any "
                             "other N). Run-mode cases that share a project root "
                             "run one at a time (cp3c builds into a shared "
                             ".cp3/ there); check cases and different roots run "
                             "in parallel. Output order and content do not "
                             "depend on N; the bench pass always runs "
                             "sequentially. Transient compile/timeout failures "
                             "are retried serially.")
    parser.add_argument("--progress", dest="progress", action="store_true",
                        default=None,
                        help="force the live one-line progress display (default: on "
                             "when stdout is a terminal, off otherwise)")
    parser.add_argument("--no-progress", dest="progress", action="store_false",
                        help="disable the live progress display")
    parser.add_argument("--bench", action="store_true",
                        help="run the benchmark suite after the corpus pass (now the "
                             "default; kept as an explicit, redundant request)")
    parser.add_argument("--no-bench", dest="no_bench", action="store_true",
                        help="skip the benchmark suite pass (it runs by default "
                             "after the corpus pass)")
    parser.add_argument("--bench-args", dest="bench_args", default="", metavar="ARGS",
                        help="extra arguments forwarded to benchmarks/runner/run_benchmark.py "
                             "when the bench pass runs (e.g. --only hello-world)")
    parser.add_argument("--no-package-tests", dest="no_package_tests", action="store_true",
                        help="skip the packaging suite pass (tests/cases/legacy/v0.2.5/package-test); "
                             "it runs by default after the corpus pass")
    parser.add_argument("--package-test-args", dest="package_test_args", default="",
                        metavar="ARGS",
                        help="extra arguments forwarded to tests/cases/legacy/v0.2.5/package-test/runner.py "
                             "when the packaging pass runs (e.g. --filter pak)")
    args = parser.parse_args(argv)

    if args.jobs < 1:
        parser.error("--jobs must be at least 1")

    cases_dir = Path(args.cases)
    if not args.json:
        print(f"scanning {cases_dir}...", flush=True)
    def _scan_progress(msg: str) -> None:
        if not args.json:
            print(msg, flush=True)
    try:
        cases, warnings = discover_cases(cases_dir, args.filter_substr, _scan_progress)
    except KeyboardInterrupt:
        print("\ninterrupted during test discovery", file=sys.stderr)
        return 130
    if not args.json:
        amb = sum(1 for c in cases if c.ambiguous)
        if args.strict_ambiguous:
            print(f"  found {len(cases)} case(s)", flush=True)
        else:
            print(f"  found {len(cases)} case(s) ({len(cases) - amb} to assert, {amb} ambiguous markers)", flush=True)

    # --- registry generation (opt-in side effect, then exit; needs no compiler)
    if args.write_registry is not None:
        markers = [c for c in cases if c.ambiguous]
        dest = Path(args.write_registry) if args.write_registry else cases_dir / DEFAULT_REGISTRY
        try:
            dest.write_text(render_registry(markers, cases_dir), encoding="utf-8")
        except OSError as exc:
            print(f"error: could not write registry to {dest} ({exc})", file=sys.stderr)
            return 1
        print(f"wrote {len(markers)} ambiguity marker(s) to {dest}")
        return 0

    if not args.json:
        print("  preflight: locating cp3c and running the Hello-World probe...", flush=True)
    try:
        compiler = _resolve_compiler(args.cp3c)
        compiler_missing = compiler is None or not compiler.is_file()
        if compiler_missing:
            preflight_ok, preflight_detail = False, "cp3c executable not found"
        else:
            preflight_ok, preflight_detail = preflight(compiler, args.timeout)
    except KeyboardInterrupt:
        print("\ninterrupted during preflight", file=sys.stderr)
        return 130
    cancelled = threading.Event()

    ordinary_cases = (
        cases if args.strict_ambiguous else [c for c in cases if not c.ambiguous]
    )
    ambiguous_cases = [] if args.strict_ambiguous else [c for c in cases if c.ambiguous]
    progress = LiveProgress(enabled=False if args.json else args.progress)
    partial_outcomes: list[Outcome] = []

    def run_as_ordinary_serial(
        selected: list[Case],
        progress: Optional[LiveProgress] = None,
    ) -> list[Outcome]:
        sink: list[Outcome] = []
        for case in selected:
            if progress is not None:
                progress.set_inflight(1, case.display)
            if compiler_missing:
                outcome = Outcome(case, "skipped", missing_reason)
            else:
                outcome = evaluate(case, compiler, args.timeout)
            sink.append(outcome)
            partial_outcomes.append(outcome)
            if progress is not None:
                progress.advance(outcome.status)
                progress.set_inflight(0)
        return sink

    def run_as_ordinary_parallel(
        selected: list[Case],
        progress: Optional[LiveProgress] = None,
        jobs: Optional[int] = None,
    ) -> list[Outcome]:
        # Bounded pool, one cp3c subprocess per case - the same command, cwd
        # and timeout the sequential path uses. Cases are parallelised across
        # build roots: cp3c writes shared intermediates (runtime objects,
        # build manifest) into `<projectRoot>/.cp3/`, so two run-mode cases
        # from the same root must not overlap (ld would read an object file
        # while another cp3c writes it); `check` cases write nothing and never
        # occupy a root. Within a root run cases therefore run one after
        # another, exactly as in the sequential runner; different roots run
        # fully in parallel. Workers only return Outcome records (they never
        # print), and outcomes are collected per submission index, so the
        # emitted lines are byte-identical to a sequential run no matter which
        # case finishes first.
        thread_count = jobs if jobs is not None else args.jobs
        count = len(selected)
        if compiler_missing or thread_count <= 1 or count <= 1:
            return run_as_ordinary_serial(selected, progress)
        timeout = args.timeout
        # Only `run` cases involve the toolchain and the shared `<root>/.cp3/`
        # build directory; `check` cases are frontend-only (pure reads) and
        # never occupy a root. A `None` root therefore means "always free".
        root_cache: dict[Path, Path] = {}

        def root_of(case: Case) -> Path:
            parent = case.cp3_path.parent
            root = root_cache.get(parent)
            if root is None:
                root = project_root_of(case)
                root_cache[parent] = root
            return root

        roots = [
            root_of(case) if case.spec.get("mode", "check") == "run" else None
            for case in selected
        ]
        pending = list(range(count))
        busy_roots: set[Path] = set()
        inflight: dict = {}
        collected: dict[int, Outcome] = {}

        def start_more(pool: ThreadPoolExecutor) -> None:
            scan = 0
            while len(inflight) < thread_count and scan < len(pending):
                index = pending[scan]
                root = roots[index]
                if root is not None and root in busy_roots:
                    scan += 1
                    continue
                pending.pop(scan)
                if root is not None:
                    busy_roots.add(root)
                future = pool.submit(evaluate, selected[index], compiler, timeout, cancelled)
                inflight[future] = index

        with ThreadPoolExecutor(max_workers=min(thread_count, count)) as pool:
            try:
                start_more(pool)
                if progress is not None:
                    progress.set_inflight(len(inflight))
                while inflight:
                    done, _ = wait(list(inflight), return_when=FIRST_COMPLETED)
                    for future in done:
                        index = inflight.pop(future)
                        root = roots[index]
                        if root is not None:
                            busy_roots.discard(root)
                        outcome = future.result()
                        collected[index] = outcome
                        partial_outcomes.append(outcome)
                        if progress is not None:
                            progress.advance(outcome.status)
                    start_more(pool)
                    if progress is not None:
                        progress.set_inflight(len(inflight))
            except KeyboardInterrupt:
                cancelled.set()
                for future in inflight:
                    future.cancel()
                raise
        return [collected[i] for i in range(count)]

    def run_as_ordinary(
        selected: list[Case],
        progress: Optional[LiveProgress] = None,
    ) -> list[Outcome]:
        if compiler_missing or args.jobs <= 1 or len(selected) <= 1:
            return run_as_ordinary_serial(selected, progress)
        return run_as_ordinary_parallel(selected, progress)

    def retry_transient_failures(outcomes: list[Outcome]) -> list[Outcome]:
        # Rerun every failing case, in three tiers of decreasing parallelism,
        # wiping the case's .cp3 first each time:
        #   1. the same --jobs the corpus pass used;
        #   2. ceil(--jobs / 4) — covers cold-cache build timeouts under load;
        #   3. pure serial — covers anything that only fails under any load.
        # A case that ships stale intermediates (an object built by an older
        # compiler, a dangling link stamp, an outdated cached exe) used to
        # fail with a stdout mismatch or a link error indistinguishable from
        # a pressure failure; wiping first makes those recover. A case that
        # still fails in all three tiers is deterministic.
        def wipe(case):
            shutil.rmtree(case.cp3_path.parent / ".cp3", ignore_errors=True)
        # A case only gets retried when its failure could come from build,
        # link or run load (stale intermediates, a mid-cleanup exe, an
        # oversubscribed link flap) - i.e. a run-mode case that did NOT fail
        # the C++ compile step. Check-mode failures (diagnostic assertions)
        # and deterministic compile failures carry a compiler diagnostics
        # signature and rebuild into the identical outcome, so retrying them
        # three times with a wiped .cp3 is pure waste: each retry pays a full
        # cold rebuild (PCH + runtime mirror), which is what made the corpus
        # take hours with a handful of deterministically failing fixtures.
        def retryable(o: Outcome) -> bool:
            return o.case.spec.get("mode", "check") == "run" and (
                "compilation failed" not in str(o.detail).lower()
            )

        transient_indices = [
            i for i, o in enumerate(outcomes)
            if o.status == "failed" and retryable(o)
        ]
        if not transient_indices:
            return outcomes

        tiers = [
            (f"{args.jobs} parallel", args.jobs),
            (f"{max(1, args.jobs // 4)} parallel", max(1, args.jobs // 4)),
            ("serial", 1),
        ]
        for tier_label, tier_jobs in tiers:
            failing_indices = [
                i for i in transient_indices
                if outcomes[i].status == "failed"
            ]
            if not failing_indices:
                break
            for i in failing_indices:
                wipe(outcomes[i].case)
            if not args.json:
                progress.message(
                    f"  retry  : {len(failing_indices)} transient failure(s) rerun with {tier_label}"
                )
            retry_progress = LiveProgress(enabled=progress.enabled)
            retry_progress.begin(f"retry-{tier_jobs}", len(failing_indices))
            select = [outcomes[i].case for i in failing_indices]
            try:
                if tier_jobs <= 1 or len(select) <= 1:
                    retried = run_as_ordinary_serial(select, retry_progress)
                else:
                    retried = run_as_ordinary_parallel(
                        select, retry_progress, jobs=tier_jobs)
            finally:
                retry_progress.finish()
            recovered = sum(1 for o in retried if o.status == "passed")
            if not args.json:
                progress.message(f"  retry  : {recovered}/{len(failing_indices)} recovered")
            for target, fresh in zip(failing_indices, retried):
                outcomes[target] = fresh
        return outcomes

    def evaluate_suite() -> list[Outcome]:
        progress.begin("corpus", len(ordinary_cases))
        try:
            outcomes = run_as_ordinary(ordinary_cases, progress)
        finally:
            progress.finish()
        outcomes = retry_transient_failures(outcomes)
        if args.strict_ambiguous:
            # Opt-in: markers run like any other case (pass, fail, or skip).
            return outcomes
        # Default: markers are discovered and reported, never asserted against.
        return [Outcome(c, "ambiguous", c.question) for c in ambiguous_cases] + outcomes

    def counts(outcomes: list[Outcome]) -> dict[str, int]:
        return {
            "passed": sum(1 for o in outcomes if o.status == "passed"),
            "failed": sum(1 for o in outcomes if o.status == "failed"),
            "skipped": sum(1 for o in outcomes if o.status == "skipped"),
            "ambiguous": sum(1 for o in outcomes if o.status == "ambiguous"),
        }

    def result_payload(outcomes: list[Outcome]) -> list[dict]:
        return [
            {
                "case": o.case.display,
                "status": o.status,
                "detail": o.detail,
                **({"question": o.case.question} if o.status == "ambiguous" else {}),
            }
            for o in outcomes
        ]

    if not args.json:
        print("cp3 test harness")
        print(f"  platform : {platform.system().lower()} ({os.name})")
        print(f"  compiler : {compiler if compiler else '(not found)'}")
        if compiler_missing:
            print("  preflight: FAILED - cp3c executable not found")
        elif preflight_ok:
            print("  preflight: ok (compiled and ran a console.log('Hello World') probe)")
        else:
            print(f"  preflight: FAILED - {preflight_detail}")
        if compiler_missing or not preflight_ok:
            print()
        print(f"  cases dir: {cases_dir}")
        print(f"  found    : {len(cases)} case(s)")
        if ambiguous_cases:
            print(f"  markers  : {len(ambiguous_cases)} ambiguous marker(s) "
                  f"(reported, not asserted)")
        for warning in warnings:
            print(f"  warning  : {warning}")
        print()

    if compiler_missing or not preflight_ok:
        print("error: the compiler failed the preflight probe; no cases were run.",
              file=sys.stderr)
        print("  build it: cmake --preset windows-release (or linux-release) "
              "&& cmake --build <preset>", file=sys.stderr)
        return 2

    try:
        outcomes = evaluate_suite()
    except KeyboardInterrupt:
        # Flush whatever outcomes already collected, so a user who Ctrl+C-s
        # mid-run can see which cases failed (and why) without waiting for the
        # rest. This intentionally bypasses the retry pass (there is no time
        # for it in a Ctrl+C path).
        latest: dict[str, Outcome] = {}
        for o in partial_outcomes:
            latest[o.case.display] = o
        fails = [o for o in latest.values() if o.status == "failed"]
        skips = [o for o in latest.values() if o.status == "skipped"]
        amb = [o for o in latest.values() if o.status == "ambiguous"]
        passes = [o for o in latest.values() if o.status == "passed"]
        print()
        print(f"interrupted: {len(latest)} case(s) evaluated; {len(passes)} passed, "
              f"{len(fails)} failed, {len(skips)} skipped, {len(amb)} ambiguous")
        if fails:
            print()
            for o in fails:
                print(f"  FAIL {o.case.display}: {o.detail}")
        return 130
    summary_counts = counts(outcomes)

    if args.json:
        payload = {
            "compiler": str(compiler) if compiler else None,
            "preflight": preflight_ok,
            "casesDir": str(cases_dir),
            "strictAmbiguous": args.strict_ambiguous,
            "found": len(cases),
            **summary_counts,
            "runnable": summary_counts["passed"] + summary_counts["failed"] > 0,
            "warnings": warnings,
            "results": result_payload(outcomes),
        }
        json.dump(payload, sys.stdout, indent=2)
        sys.stdout.write("\n")
        if not args.no_bench:
            print("note: bench pass skipped with --json (JSON output stays parseable)",
                  file=sys.stderr)
        return 0 if summary_counts["failed"] == 0 else 1

    for outcome in outcomes:
        c = outcome.case.display
        if outcome.status == "passed":
            if args.verbose:
                print(f"  ok   {c}")
        elif outcome.status == "failed":
            print(f"  FAIL {c}: {outcome.detail}")
        elif outcome.status == "ambiguous":
            # Always reported: this is the lead's worklist of open questions.
            print(f"  amb  {c}: {outcome.detail}")
        else:  # skipped
            if args.verbose or (
                summary_counts["passed"] + summary_counts["failed"] == 0
            ):
                print(f"  skip {c} ({outcome.detail})")

    print()
    summary = (
        f"{len(cases)} found, {summary_counts['passed']} passed, "
        f"{summary_counts['failed']} failed, {summary_counts['skipped']} skipped, "
        f"{summary_counts['ambiguous']} ambiguous"
    )
    if summary_counts["passed"] + summary_counts["failed"] == 0:
        print(f"{summary}; no cases were runnable.")
    else:
        print(f"{summary}.")

    exit_code = 0 if summary_counts["failed"] == 0 else 1
    if not args.no_bench:
        bench_exit = run_benchmarks(args.bench_args)
        exit_code = max(exit_code, bench_exit)
    if not args.no_package_tests:
        package_exit = run_package_tests(args.package_test_args)
        exit_code = max(exit_code, package_exit)
    return exit_code


if __name__ == "__main__":
    try:
        sys.exit(main())
    except KeyboardInterrupt:  # pragma: no cover
        sys.exit(130)
