# tests/scale — scale / acceptance gates for the concurrency work

Standalone gate harness for the properties golden-output tests cannot
express: worker-count scaling, connection-count accounting against
real Redis/PostgreSQL, thread/socket leaks, HTTP hammering, per-sender
FIFO delivery, and exact cross-worker shared-counter totals.

Design and per-gate semantics: the header comment in
`run_scale_gates.py` (single source of truth). Python 3 stdlib only.

## Run

```sh
python tests/scale/run_scale_gates.py --gate all
python tests/scale/run_scale_gates.py --gate scale --workers 1,2,20,50
python tests/scale/run_scale_gates.py --gate msg --workers 1,2 --msg-per-worker 50
python tests/scale/run_scale_gates.py --gate hammer --hammer-url http://127.0.0.1:8080
python tests/scale/run_scale_gates.py --gate counts   # harness-started docker, unique names
python tests/scale/run_scale_gates.py --gate atomics --allow-blocked
```

Key flags: `--workers <list>` (default `1,2,20,50`; `scale`/`msg`/
`atomics` use every value, `leak`/`hammer`/`counts` use the second
value if present), `--cycles`, `--cp3c` (default
`build/windows-release/bin/cp3c.exe`), `--out <file>` (also write the
JSON evidence document there; it always goes to stdout, progress to
stderr).

Exit codes: `0` all executed gates PASS (BLOCKED tolerated only with
`--allow-blocked`), `1` any FAIL, `2` BLOCKED-only without
`--allow-blocked`.

## Gates

| Gate | What it proves | Fixture / target |
|---|---|---|
| `scale` | startup→load→shutdown per worker count x cycles; startup ms, tree RSS/worker; `/counter` distribution probe (monotonic sequence at N>1 = collapsed to one listener — honest FAIL until common-port distribution works) | `examples/server-multithreaded` reused as-is via `cp3c run ... -- N` |
| `hammer` | 20-way concurrent GETs for 10s x3, zero transport errors, ≥99% 200, latency percentiles/rps | `--hammer-url`/`$SCALE_HAMMER_URL` (default path `/cached-queries?queries=20`), else self-booted example on `/healthz` |
| `counts` | Redis `CLIENT LIST` / PG `pg_stat_activity`: baseline, +1 positive control, return-to-baseline after shutdown | `$SCALE_REDIS_URL`/`$SCALE_PG_URL`, else harness-started docker containers `cp3-scale-<runid>-{redis,pg}` (only those exact names are ever removed) |
| `leak` | process-tree thread + socket counts at ready vs after load+settle vs post-shutdown (ctypes Toolhelp/psapi/`GetExtendedTcpTable`, netstat fallback) | self-booted example |
| `msg` | per-sender FIFO: zero loss/dup/reorder across N file-workers, harness-recomputed totals | `cases/msg/` (existing Worker channel only) |
| `atomics` | exact mixed-op shared-counter total `N*(adds-subs)` across workers | `cases/atomics/` — expected **BLOCKED** until `SharedResource`/`Atomics` land in tree+binary; gate scans `src/std` (non-comment) and captures `cp3c check` evidence, then executes automatically |

Process safety: only harness-spawned pids (exact `taskkill /PID … /T`)
and harness-started uniquely-named containers are ever signalled or
removed. Every wait has a deadline.

## Layout

```text
run_scale_gates.py        harness (stdlib only)
cases/msg/supervisor.cp3  G-msg supervisor: spawnAndHold retention, per-sender verification
cases/msg/sender.cp3      G-msg file worker: sequenced postMessage bursts
cases/atomics/supervisor.cp3  G-atomics supervisor (EXPECTED-BLOCKED, design API)
cases/atomics/worker.cp3      G-atomics worker (EXPECTED-BLOCKED)
```

Note on `cases/msg`: argv is parsed with a manual `charCodeAt` decimal
parser instead of `parseTo<T>` — at time of writing `parseTo` type-checks
but codegens to nonexistent `checked::parseInt/parseFloat` in the
canonical build (even `examples/server-multithreaded` fails to build
that way; verified with probe programs 2026-12-16). Revisit when
`parseTo` codegen is repaired.
