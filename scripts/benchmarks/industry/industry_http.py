"""One validated k6 workload and one eligibility rule for all HTTP entries."""
import json
import math
from pathlib import Path
import statistics
import subprocess
import sys


def parse(metrics):
    requests = metrics["http_reqs"]["values"]
    checks = metrics["checks"]["values"]
    duration = metrics["http_req_duration"]["values"]
    count, good, bad = requests["count"], checks["passes"], checks["fails"]
    if not all(isinstance(v, int) and v >= 0 for v in (count, good, bad)) or not count or good + bad != count:
        raise ValueError("incomplete response accounting")
    rate, median, p95 = requests["rate"], duration["med"], duration["p(95)"]
    if not all(math.isfinite(v) and v >= 0 for v in (rate, median, p95)) or not rate or p95 < median:
        raise ValueError("invalid k6 timing")
    if metrics["http_req_failed"]["values"]["rate"] != 0 and not bad:
        raise ValueError("HTTP errors without failed checks")
    return dict(requests=good, errors=bad, rps=None if bad else rate, p50=median, p95=p95)


def redis_stats(name):
    data = subprocess.check_output(["docker", "exec", name, "redis-cli", "INFO", "stats"],
                                   text=True, timeout=15)
    fields = dict(line.split(":", 1) for line in data.splitlines() if ":" in line)
    return (int(fields["keyspace_hits"]), int(fields["keyspace_misses"]),
            int(fields["total_connections_received"]))


def seed_cache(name):
    # All keys correspond to the same deterministic PostgreSQL fixture.
    commands = "".join(f"SET world:{i} {1 + (i * 7919 + 37) % 10000}\r\n" for i in range(1, 10001))
    subprocess.run(["docker", "exec", "-i", name, "redis-cli", "--pipe"],
                   input=commands.encode(), timeout=30, check=True, capture_output=True)


def measure(row, k6, port, args, route, verification, redis=None):
    row.update(attempts=1, successful_runs=0, errors=0, requests=0, rps=None,
               note=f"load=k6 route={route} warmup={args.warmup}")
    try:
        if verification:
            raise ValueError("; ".join(verification[:3]))
        if not k6:
            raise ValueError("k6 required")
        if redis:
            seed_cache(redis)
        for warmup in ([args.warmup, 0] if args.warmup else [0]):
            phase = "warmup" if warmup else "measurement"
            print(f"{phase}: {route} VUs={args.concurrency}", file=sys.stderr, flush=True)
            before = redis_stats(redis) if redis and not warmup else None
            cmd = [k6, "run", "--quiet", "--no-usage-report", "--include-system-env-vars=false"]
            for key, value in dict(BASE_URL=f"http://127.0.0.1:{port}", ROUTE=route,
                                   VUS=args.concurrency, WARMUP=warmup,
                                   DURATION=f"{round(args.seconds * 1000)}ms").items():
                cmd.extend(["-e", f"{key}={value}"])
            result = subprocess.run([*cmd, str(Path(__file__).with_name("http_load.js"))],
                                    capture_output=True, text=True, stdin=subprocess.DEVNULL,
                                    timeout=100 if warmup else args.seconds + 40)
            if not result.stdout.strip():
                raise ValueError(result.stderr[-500:] or "missing k6 summary")
            data = parse(json.loads(result.stdout))
            if not warmup:
                row.update(data)
            if data["errors"] or result.returncode or (warmup and data["requests"] != warmup):
                raise ValueError(f"{phase}: {data['errors']} invalid responses, k6 exit {result.returncode}: {result.stderr[-300:]}")
            if before:
                hits, misses, connections = redis_stats(redis)
                # The second INFO probe itself opens one connection.
                row.update(redis_hits=hits-before[0], redis_misses=misses-before[1],
                           redis_connections=connections-before[2]-1)
                if misses != before[1] or hits - before[0] != 20 * data["requests"]:
                    raise ValueError(f"Redis workload mismatch: hits={hits-before[0]}, misses={misses-before[1]}")
        row["successful_runs"] = 1
    except (OSError, subprocess.SubprocessError, ValueError, TypeError, KeyError) as error:
        row.update(rps=None, errors=max(1, row["errors"]))
        row["note"] += f" failed: {error}"
    print(f"{row['note']} requests={row['requests']} errors={row['errors']} rps={row['rps']}",
          file=sys.stderr, flush=True)
    return row


def summarize(trials, reps):
    valid = [r for r in trials if r["rps"] and not r["errors"] and r["successful_runs"] == 1]
    complete = len(valid) == len(trials) == reps
    result = {k: v for k, v in trials[0].items() if not k.startswith("redis_")}
    result.update(attempts=len(trials), successful_runs=len(valid),
                  requests=sum(r["requests"] for r in trials), errors=sum(r["errors"] for r in trials),
                  runs_rps=[r["rps"] for r in valid], runs_boot_ms=[r["boot_ms"] for r in valid],
                  trials=trials, note=" | ".join(dict.fromkeys(r["note"] for r in trials)))
    for field in ("rps", "p50", "p95", "boot_ms", "peak_rss_mb"):
        values = [r.get(field) for r in valid]
        result[field] = statistics.median(values) if complete and None not in values else None
    # Express forks workers. Its primary process alone is not comparable.
    if result.get("language") == "js-express":
        result["peak_rss_mb"] = None
    return result


def rounds(entries, reps):
    grouped = {}
    for index in range(reps):
        offset = index * len(entries) // reps
        for language, run in entries[offset:] + entries[:offset]:
            print(f"state:running-lang:{language}", flush=True)
            print(f"trial: {index+1}/{reps}", file=sys.stderr, flush=True)
            for row in run():
                grouped.setdefault((language, row["variant"]), []).append(row)
    return [summarize(group, reps) for group in grouped.values()]
