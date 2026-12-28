# memtier_benchmark: Redis loopback smoke

[memtier_benchmark](https://github.com/redis/memtier_benchmark) is Redis's
standalone C++ load generator, not a CP3 program. This case checks its
[2.6.2 release](https://github.com/redis/memtier_benchmark/releases/tag/2.6.2)
(commit `ffcaed71e557d033b7c798577198025cbffd3ae5`) on Redis-compatible
RESP2 over loopback. The upstream tool is GPL-2.0-only; this folder does not
vendor or distribute its source or binary.

## Portable RESP2 comparison

Run the same sequential workload on Windows or Linux with a local Redis executable. The runner restores the Redis release in `resp2/cp3/lock.json` in a copy under the output directory. To test a local package, supply `--redis-package` with a checkout or a `.cp3pak` file.

```sh
python benchmarks/industry/cases/memtier/run.py --portable --cp3c path/to/cp3c --cp3-root . --redis-server-bin path/to/redis-server --out build/redis-portable
```

The implementations in `resp2/` run with a fresh loopback fixture for every sample. The results record process elapsed time and, when available, peak resident memory. The upstream CLI profiles below have their own result sections.

## Fixed workload

Each profile launches its own temporary, empty Redis instance on
`127.0.0.1` and an OS-selected port. The harness verifies the new server PID
before sending the workload. Persistence is off, protected mode is on,
and no existing server or remote endpoint is accepted.

- One client and one load thread, plaintext RESP2. Exactly 256 requests:
  64 `SET` and 192 `GET` (set:get = 1:3).
- For keys `cp3:memtier:1` through `cp3:memtier:64`, the trace sets one fixed
  32-byte ASCII value and reads that same key three times before the next
  key. The driver generates a synthetic MONITOR-format trace, not a
  production capture. The upstream CLI replays it in order using
  `--monitor-input`, `--monitor-pattern=S`, and
  `--command=__monitor_line@__`.
- `--pipeline=1` is sequential. An optional `--pipeline=8` is a separate
  memtier-only smoke with at most eight outstanding requests on the same
  connection; it does not increase the 256-request budget. Do not compare
  it to the sequential CP3 client. No time-based or unbounded load mode.
- Compare the server's `INFO commandstats` deltas and final 64 key/value
  pairs with the oracle. Checks are outside the two clients' workload
  counters. The fresh server is reaped even on failure. The main run
  budget is ten minutes, with shorter per-command timeouts.

See the [versioned memtier manual](https://github.com/redis/memtier_benchmark/blob/2.6.2/memtier_benchmark.1)
for the CLI. Use a locally installed or externally provisioned trusted
`memtier_benchmark` 2.6.2 and Redis server binary. This harness does not
download tools, alter global Redis config, or install a background service.

```sh
python3 benchmarks/industry/cases/memtier/run.py \
  --memtier-bin "$(command -v memtier_benchmark)" \
  --redis-server-bin "$(command -v redis-server)" \
  --out /tmp/cp3-memtier-smoke
```

The output directory must be new. `run.json` records the observed requests,
checks, exact binaries and versions; `memtier-raw.json` is the upstream
tool's output. Treat measurements from this small smoke as diagnostic:
the standalone generator and Redis are distinct processes, and memtier
latency/throughput is not a CP3 compiler, client, or language score. The
helper is opt-in and not included in default CP3 benchmark suite runs.

## Optional CP3 client control

The CP3 application uses the actual [redis-cp3 v0.3.0](https://github.com/Krishnesh-Mishra/redis-cp3/tree/v0.3.0)
client (commit `27425c0c2b2a7a95113737bfde461275059ab17b`), with one
connection and sequential commands. It checks every GET result. Restore
the locked dependency and build the client from the repository root.

```sh
cd benchmarks/industry/cases/memtier/resp2/cp3
cp3c install
cp3c build src/index.cp3 --release
```

Run the same driver with `--cp3-bin /absolute/path/to/cp3/.cp3/out/index`
and `--pipeline 1` to add the CP3 row. Both profiles execute the same Redis
application commands, logical keys, payload and final state on separate
fresh servers; their connection handshake, scheduling, implementation
and timing boundaries differ. The only shared measurement here is an
external spawn-to-exit smoke duration, not a leaderboard or a comparison
to memtier's internal latency statistics.

### Integration verification

The pinned memtier 2.6.2 source build passed both pipeline profiles against Redis 8.0.5 on Linux. The optimized CP3 client using redis-cp3 v0.3.0 also passed the pipeline-1 oracle. Each client executed 64 SET and 192 GET commands, verified all 64 final keys, and completed cleanup. The CP3 client checked every GET reply. The latest verification results are recorded in the industry results file.
