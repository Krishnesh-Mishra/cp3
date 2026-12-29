"""Publish the latest measured industry case in the suite's Markdown results."""
from datetime import datetime
from pathlib import Path
import json
import math
import os
import statistics
import re
import tempfile
from live_results import emit

RESULTS = Path(os.environ.get("CP3DEV_RESULTS_MD", Path(__file__).resolve().parents[3] / "benchmarks/industry/results.md"))
FIELDS = ("language", "variant", "route", "path", "status", "rps", "requests", "errors",
          "p50_ms", "p95_ms", "boot_ms", "peak_rss_mb", "binary_kb", "build_ms",
          "attempts", "successful_runs", "best_rps", "worst_rps")


def record_section(name, body, *, destination=RESULTS, stamp=None):
    stamp = stamp or datetime.now().isoformat(timespec="seconds")
    section = f"<!-- test:{name}:start -->\n### {name}\n_Updated {stamp}._\n\n{body}\n<!-- test:{name}:end -->"
    text = destination.read_text(encoding="utf-8") if destination.exists() else (
        "# Industry benchmark results\n\n## Latest results by test\n\n"
        "<!-- latest-by-test:start -->\n<!-- latest-by-test:end -->\n")
    pattern = rf"<!-- test:{re.escape(name)}:start -->.*?<!-- test:{re.escape(name)}:end -->"
    if re.search(pattern, text, re.S):
        text = re.sub(pattern, lambda _: section, text, count=1, flags=re.S)
    else:
        text = text.replace("<!-- latest-by-test:end -->", section + "\n\n<!-- latest-by-test:end -->")
    with tempfile.NamedTemporaryFile(mode="w", encoding="utf-8", newline="\n",
                                     dir=destination.parent, delete=False) as output:
        output.write(text)
        temporary = Path(output.name)
    try:
        temporary.replace(destination)
    finally:
        temporary.unlink(missing_ok=True)


def table(rows, fields=FIELDS):
    def cell(value):
        if isinstance(value, float):
            return f"{value:.3f}"
        return "-" if value is None else str(value).replace("|", "&#124;").replace("\n", " ")
    return "\n".join([
        "| " + " | ".join(fields) + " |",
        "| " + " | ".join("---" for _ in fields) + " |",
        *["| " + " | ".join(cell(row.get(field)) for field in fields) + " |" for row in rows],
    ])


def record_snapshot_case(name, rows, load, *, destination=RESULTS, stamp=None):
    metadata = (f"Load: {load['method']}; duration: {load['duration_seconds']}s; "
                f"concurrency: {load['concurrency']}\n\n")
    record_section(f"tech-empower-{name}", metadata + table(rows), destination=destination, stamp=stamp)


def verified_trials(row, reps):
    """Recompute the published figures independently from the route samples."""
    trials = row.get("trials", [])
    if not reps or len(trials) != reps or row.get("attempts") != reps:
        return False
    if any(t.get("language") != row["language"] or t.get("variant") != row["variant"]
           or t.get("errors") != 0 or t.get("successful_runs") != 1
           or not t.get("requests") or "load=k6" not in t.get("note", "") for t in trials):
        return False
    if sum(t["requests"] for t in trials) != row.get("requests"):
        return False
    for key in ("rps", "p50", "p95"):
        values = [t.get(key) for t in trials]
        if not all(isinstance(v, (int, float)) and math.isfinite(v) and v >= 0 for v in values):
            return False
        if statistics.median(values) != row.get(key):
            return False
    return all(t["rps"] > 0 and t["p95"] >= t["p50"] for t in trials)


def record_tech_empower(name, result, seconds, concurrency, *, destination=RESULTS, reps=None):
    rows = []
    methods = set()
    for row in result.get("rows", []):
        route = row.get("route") or {"plain": "plaintext", "cache": "cached-queries"}.get(name)
        if route is None:
            route = row["variant"].removeprefix("postgres-")
        path = f"/{route}" + ("?queries=20" if route in ("queries", "updates", "cached-queries") else "")
        ok = (bool(row.get("rps")) and row.get("errors") == 0 and
              row.get("successful_runs") == row.get("attempts") and row.get("attempts", 0) > 0)
        if reps is not None:
            ok = ok and verified_trials(row, reps)
        if ok:
            methods.add("k6" if "load=k6" in row.get("note", "") else "Python")
        # The Express primary's working set excludes its worker processes.
        rss = None if row["language"] == "js-express" else row.get("peak_rss_mb")
        rates = []
        if ok and (reps is not None or verified_trials(row, row.get("attempts"))):
            rates = [t["rps"] for t in row["trials"]]
        rows.append({**row, "best_rps": max(rates, default=None), "worst_rps": min(rates, default=None),
                     "peak_rss_mb": rss if ok else None, "route": route, "path": path, "status": "ok" if ok else "failed",
                     "rps": row["rps"] if ok else None,
                     "p50_ms": row.get("p50") if ok else None, "p95_ms": row.get("p95") if ok else None})
    if not rows:
        return False
    for omission in result.get("omits", []):
        rows.append(dict(language=omission["language"], status="skipped"))
    for row in rows:
        emit(row.get("route") or name, row, trial=row.get("attempts"))
    record_snapshot_case(name, rows, {"method": " and ".join(sorted(methods)) or "unavailable",
                       "duration_seconds": seconds, "concurrency": concurrency}, destination=destination)
    return all(row["status"] == "ok" for row in rows) and not result.get("omits")


def receipt_table(data):
    rows = []

    def visit(value, name):
        if isinstance(value, dict):
            for key, child in value.items():
                visit(child, f"{name} / {key}" if name else key)
        else:
            if isinstance(value, list):
                value = json.dumps(value, ensure_ascii=False)
            rows.append({"metric": name, "value": value})

    visit(data, "")
    return table(rows, ("metric", "value"))


def record_receipt(name, data):
    """Save a suite observation with its original units and scope."""
    record_section(name, receipt_table(data))
