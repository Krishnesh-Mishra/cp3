# CP3 industry benchmarks

These suites use different workloads and measurement rules. Run them by
their documented commands, and keep their reports separate. A passing
functional check is not a timing result, an upstream submission, or an
industry ranking. For a timing profile, use matched inputs and peer
builds on the same host, preserve the exact output oracle, and do not
turn failures or timeouts into measurements.

| Suite | Run from the repository root | Scope and evidence |
| --- | --- | --- |
| [TechEmpower-style HTTP](cases/tech-empower/plain/README.md) | `python3 benchmarks/industry/runner/run_benchmark.py --only tech-empower/plain`; see also [PostgreSQL](cases/tech-empower/postgres/README.md) and [cache](cases/tech-empower/cache/README.md) | Latest results are recorded by the framework-style runner. Plain uses no database; the other variants have their own fixture services. These are local framework-style cases, not official TechEmpower rankings. |
| [Native JSON Benchmark](cases/nativejson/README.md) | `python3 benchmarks/industry/runner/run_benchmark.py nativejson --upstream /path/to/pinned/nativejson --mode check` | Original RapidJSON-reference verification passed on all three corpora. The private CP3 runtime passed 126/136 conformance vectors; a separate public CP3 Canada typed-projection smoke passed. No timings/RSS; native SAX and standalone code size are unsupported. Known conformance and integer-precision differences gate optional timings. |
| [Computer Language Benchmarks Game](cases/benchmarks-game/README.md) | `python3 benchmarks/industry/runner/run_benchmark.py benchmarks-game --list`; the README shows the pinned small-check commands | All 10 current official small cases passed byte-exact with empty stderr; Binary Trees depth 21 also passed an independent analytical oracle. The archived directory inventory is not a set of runnable ports, and other large profiles or upstream-standard timings were not verified. |
| [Kostya's benchmarks](cases/kostya/README.md) | `python3 benchmarks/industry/runner/run_benchmark.py kostya --cp3c /path/to/cp3c --cp3-root /path/to/cp3`; follow the README for full pinned inputs | Six full reference workloads and six smoke checks passed. Public CP3 JSON is a typed streaming variant, not a DOM comparison. Functional receipts are not rankings or the upstream timing window. |
| [wrk2 local HTTP](cases/wrk2/README.md) | `bash benchmarks/industry/cases/wrk2/build-wrk2.sh /path/to/new/build`, then `python3 benchmarks/industry/runner/run_benchmark.py wrk2 --help` | One controlled CP3 loopback run completed the response and corrected-sample oracles. Go and Node entries are available, but no competitive result is claimed. P99/P99.9 is end-to-end at a fixed offered load, not maximum throughput or service time. Use the pinned load client, binary hash and selected peer build. |
| [Redis memtier](cases/memtier/README.md) | `python3 benchmarks/industry/runner/run_benchmark.py memtier --memtier-bin /path/to/memtier_benchmark --redis-server-bin /path/to/redis-server --out /path/to/new/run` | Standalone loopback RESP2 replay verified against isolated Redis, including command counts and final state. Pipeline 1 and 8 are separate smoke profiles. A separate CP3 incremental build using redis-cp3 passed the same pipeline-1 command and data oracle; optimized build was not verified. Do not compare the generator's internal latency to CP3 client time. |

Only the preexisting framework-style cases use CP3's common benchmark
conductor. The new upstream-oriented launchers are opt-in; they do not
join custom suite discovery. Each records its own latest case section in
[`results.md`](results.md). Run TechEmpower using `runner/run_benchmark.py`, or pass the upstream suite name to that runner followed by its documented arguments.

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
