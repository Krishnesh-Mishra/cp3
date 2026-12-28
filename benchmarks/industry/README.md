# CP3 industry benchmarks

Run all 23 local cases from the repository root. Use a fresh results directory.
The default is three repetitions. Each suite keeps its own units and validation rules.

```sh
python benchmarks/industry/runner/run_benchmark.py --list
python benchmarks/industry/runner/run_benchmark.py --reps 3 --results build/industry-run
python benchmarks/industry/runner/run_benchmark.py --only benchmarks-game/fasta,kostya,tech-empower/cache --reps 3
```

The default profiles use official small Benchmarks Game inputs, Kostya smoke inputs,
NativeJSON DOM checks plus the public Canada projection, portable fixed-rate HTTP
and portable sequential RESP2, and the three local TechEmpower-style servers.
Supply `--fixtures` or explicitly use `--fetch-small`, `--nativejson` for the pinned
checkout including RapidJSON. Memtier restores the Redis version in its CP3
project lock. Use `--redis-package` to test a local checkout or archive.
Use a matching `--cp3c` and this checkout's runtime. GMP is needed for pidigits.
The portable RESP2 profile accepts `--redis-server-bin` or uses Docker. Database
HTTP profiles require Docker. See `--help` for driver settings. The positional
suite commands below retain the specialized upstream profiles.

A nonzero exit means at least one job failed. Read the per-job logs and run.json
before citing the results. The Markdown file contains historical sections with
their own timestamps, so use the current run receipts to establish coverage.

## Interpreting measurements

- Treat small inputs as correctness and process-startup checks. Wall time includes
  output. Compare only identical inputs, versions, host, flags and validation rules.
  The portable HTTP and RESP2 profiles use local drivers, not upstream binaries.
  No local profile establishes an official ranking.
- HTTP uses the same k6 driver for all entries. Each trial starts a new server.
  An untimed warmup precedes each route. Each measured request gets one check
  for status, media type and route-specific body. Redirects are disabled.
  HTTP failures, failed checks, missing samples, nonzero k6 exits and failed
  verification invalidate that trial. All scheduled trials must pass for a score.
  RPS is k6's request rate over actual elapsed time. Reported p50 and p95 are
  medians of the per-trial k6 HTTP duration percentiles. They exclude connection
  establishment. A zero can reflect timer resolution. Server peak working set
  covers the server process across routes and does not sum child processes.
- Cache trials exercise misses before seeding all keys. The measured workload
  checks values and requires exactly 20 Redis hits per response and no misses.
  CP3 and Express reuse per-worker Redis clients. The other entries retain up to
  16 idle Redis connections and borrow one exclusively for each request. Compare these implementations as deployed, not language speed.
  PostgreSQL trials restore the seed before boot to isolate previous updates.
- Fixed concurrency is a single operating point. For capacity studies repeat with
  different concurrency levels, longer durations and independent runs. Keep failed
  attempts and disclose driver saturation, host contention and fixture versions.

## Specialized launchers

| Suite | Run from the repository root | Scope and evidence |
| --- | --- | --- |
| [TechEmpower-style HTTP](cases/tech-empower/plain/README.md) | `python3 benchmarks/industry/runner/run_benchmark.py --only tech-empower/plain`; see also [PostgreSQL](cases/tech-empower/postgres/README.md) and [cache](cases/tech-empower/cache/README.md) | Latest results are recorded by the framework-style runner. Plain uses no database; the other variants have their own fixture services. These are local framework-style cases, not official TechEmpower rankings. |
| [Native JSON Benchmark](cases/nativejson/README.md) | `python3 benchmarks/industry/runner/run_benchmark.py nativejson --upstream /path/to/pinned/nativejson --mode check` | Original RapidJSON-reference verification passed on all three corpora. The private CP3 runtime passed 126/136 conformance vectors; a separate public CP3 Canada typed-projection smoke passed. No timings/RSS; native SAX and standalone code size are unsupported. Known conformance and integer-precision differences gate optional timings. |
| [Computer Language Benchmarks Game](cases/benchmarks-game/README.md) | `python3 benchmarks/industry/runner/run_benchmark.py benchmarks-game --list`; the README shows the pinned small-check commands | All 10 current official small cases passed byte-exact with empty stderr; Binary Trees depth 21 also passed an independent analytical oracle. The archived directory inventory is not a set of runnable ports, and other large profiles or upstream-standard timings were not verified. |
| [Kostya's benchmarks](cases/kostya/README.md) | `python3 benchmarks/industry/runner/run_benchmark.py kostya --cp3c /path/to/cp3c --cp3-root /path/to/cp3`; follow the README for full pinned inputs | Six full reference workloads and six smoke checks passed. Public CP3 JSON is a typed streaming variant, not a DOM comparison. Functional receipts are not rankings or the upstream timing window. |
| [wrk2 local HTTP](cases/wrk2/README.md) | `bash benchmarks/industry/cases/wrk2/build-wrk2.sh /path/to/new/build`, then `python3 benchmarks/industry/runner/run_benchmark.py wrk2 --help` | One controlled CP3 loopback run completed the response and corrected-sample oracles. Go and Node entries are available, but no competitive result is claimed. P99/P99.9 is end-to-end at a fixed offered load, not maximum throughput or service time. Use the pinned load client, binary hash and selected peer build. |
| [Redis memtier](cases/memtier/README.md) | `python3 benchmarks/industry/runner/run_benchmark.py memtier --memtier-bin /path/to/memtier_benchmark --redis-server-bin /path/to/redis-server --out /path/to/new/run` | Standalone loopback RESP2 replay verified against isolated Redis, including command counts and final state. Pipeline 1 and 8 are separate smoke profiles. An optimized CP3 build using redis-cp3 passed the pipeline-1 command and data oracle. Do not compare the generator's internal latency to CP3 client time. |

## Inputs, licensing, and repeatability

Each suite README states the pinned upstream revisions, fixture checksums,
source/license notices and dependencies. Obtain third-party fixtures from
the authorized upstream checkout. Native JSON corpora without independent
redistribution grants are not redistributed. GPL memtier and Apache-2.0
wrk2 source/build artifacts are not vendored. Keep downloaded data, binaries,
generated reports and caches outside the checkout. Send benchmark traffic
only to the launcher's documented local services.

Similar names do not establish the same workload. Existing custom cases
remain in place with their historical results; compare algorithm, exact
input, output oracle and measurement scope before calling anything a
duplicate.
