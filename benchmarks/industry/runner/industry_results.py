"""Publish the latest measured industry case in the suite's Markdown results."""
from datetime import datetime
from pathlib import Path
import json
import re
import tempfile

RESULTS = Path(__file__).resolve().parents[1] / "results.md"
FIELDS = ("language", "variant", "route", "path", "status", "rps", "requests", "errors",
          "p50_ms", "p95_ms", "boot_ms", "peak_rss_mb", "binary_kb", "build_ms",
          "attempts", "successful_runs")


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


def record_tech_empower(name, result, seconds, concurrency, *, destination=RESULTS):
    rows = []
    methods = set()
    for row in result.get("rows", []):
        route = {"plain": "plaintext", "cache": "cached-queries"}.get(name)
        if route is None:
            route = row["variant"].removeprefix("postgres-")
        path = f"/{route}" + ("?queries=20" if route in ("queries", "updates", "cached-queries") else "")
        ok = bool(row.get("rps")) and row.get("errors") == 0
        if ok:
            methods.add("k6" if "load=k6" in row.get("note", "") else "Python")
        rows.append({**row, "route": route, "path": path, "status": "ok" if ok else "failed",
                     "p50_ms": row.get("p50"), "p95_ms": row.get("p95")})
    if not rows:
        return False
    record_snapshot_case(name, rows, {"method": " and ".join(sorted(methods)) or "unavailable",
                       "duration_seconds": seconds, "concurrency": concurrency}, destination=destination)
    return True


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
