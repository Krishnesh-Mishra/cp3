"""Small progress records from the suite's child processes and a plain-text table."""
import json
import os

PREFIX = "CP3_ROW "


def emit(case, row, *, trial=None):
    if os.getenv("CP3_INDUSTRY_ROWS") != "1":
        return
    metrics = row.get("measured") or row
    record = {
        "case": case, "language": row.get("language") or row.get("server"),
        "status": row.get("status"), "sample": trial or row.get("runs"),
        "median": metrics.get("median_ms", metrics.get("p50_ms")),
        "p95": metrics.get("p95_ms"), "rss": row.get("peak_rss_mb"),
        "rps": metrics.get("achieved_rps", metrics.get("rps")),
        "note": row.get("note") or row.get("invalid_reason"),
    }
    print(PREFIX + json.dumps(record), flush=True)


def number(value):
    return f"{value:.3f}" if isinstance(value, (int, float)) else "-"


class LiveResults:
    def __init__(self, stream):
        self.stream = stream
        self.count = 0

    def consume(self, line):
        if not line.startswith(PREFIX):
            return False
        try:
            row = json.loads(line[len(PREFIX):])
        except ValueError:
            return False
        if not isinstance(row, dict) or not row.get("case"):
            return False
        if not self.count:
            print(f"{'Case':<22} {'Language':<12} {'Status':<10} {'Runs':>5} {'Median ms':>10} "
                  f"{'P95 ms':>10} {'Req/s':>10} {'RSS MiB':>9}", file=self.stream)
        self.count += 1
        note = " ".join(str(row.get("note") or "").split())[:140]
        print(f"{row['case']:<22} {str(row.get('language') or '-'):<12} "
              f"{str(row.get('status') or '-'):<10} {str(row.get('sample') or '-'):>5} "
              f"{number(row.get('median')):>10} {number(row.get('p95')):>10} "
              f"{number(row.get('rps')):>10} {number(row.get('rss')):>9}  {note}".rstrip(),
              file=self.stream, flush=True)
        return True
