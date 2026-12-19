# cp3 benchmarks - one suite, many languages

Cross-language comparison suite: the same small tasks implemented side
by side in **cp3, C++, Rust, Go, JavaScript (Node), Python, Java and
Goose**, in near-identical readable sources, plus a dependency-free
suite that builds, starts, measures and stops everything on this
machine and prints comparison tables with per-row `cp3/cpp` and
`cp3/rust` ratios, measured peak memory, stripped binary size, and a
performance gate.

The suite itself knows nothing about how any individual benchmark
works. It discovers cases, runs each case's own runner, streams its
live status, and aggregates its final result. Everything is measured,
nothing is estimated: every number in every table came from a real
process the runner started and stopped itself. Toolchains that are not
on `PATH` are skipped with a printed note; cp3 entries whose compiler
features have not landed yet are attempted like everything else and
reported with the compiler's own `CP3xxx` diagnostic instead of a
timing; when a feature lands, the row fills in by itself, unchanged.

The recorded tables live in [`results.md`](results.md). A complete
default-scale full-suite run rewrites the latest block there
automatically; a single-case run (`--only ...`) only refreshes that
case's per-test section. The repository's root `README.md` links to the
same recorded results.

## Layout

```text
benchmarks/
  runner/      # suite conductor, shared engine library (benchlib.py),
               # load generator, oracle, vendored tools, setup scripts
    .cache/    # per-run caches (see below); gitignored
  custom/      # user cases: <category>/<case>/runner.py + per-language sources
  industry/    # independently specified industry benchmarks and results
  README.md
  results.md
```

See the [industry benchmark index](industry/README.md) for upstream-oriented
launchers, input and license requirements, and verification scope.
Standalone industry reports are separate from the custom suite.

A case is a folder `custom/<category>/<case>/` containing:

- `runner.py` — declares the case config (languages present, expected
  output, omissions) and calls the shared engine in
  `runner/benchlib.py`. Case-specific logic (extra arguments, file
  edits, wire contracts, load shapes) lives in this file or in helpers
  it imports from benchlib; the conductor never learns any of it.
- one subfolder per language (`cp3/`, `cpp/`, `rust/`, `go/`, `java/`,
  `js/`, `python/`, `goose/`, ...) with that language's entry source.
- `README.md` — the exact workload definition, constants, expected
  output, and any per-language deviations forced by the language.

To add a case: create the folder with a `runner.py` and per-language
entries. Discovery is automatic (see below) — no central registry edit
is needed anywhere.

## How cases are run

The conductor (`runner/run_suite.py`, reached through the thin
`runner/run_benchmark.py` wrapper) works as follows:

1. **Discovery.** It scans `custom/` and `industry/` for `runner.py`
   files (max depth: `<category>/<case>/runner.py`). A case is
   identified by its relative path (`<category>/<case>`); `--only`
   accepts that path or the bare case name.
2. **Per-run cache.** Each suite invocation creates
   `runner/.cache/<timestamp-random>/`, copies the resolved `cp3c`
   binary to `compiler/` inside it (so editing or rebuilding the
   compiler never disturbs a running suite), and seeds each case's
   cache copy from the previous run's directory (hardlinks), then syncs
   current sources over it: changed/new files are copied, stale files
   removed, previous build artifacts kept — so unchanged languages
   reuse their previous executables and changed ones rebuild. Older run
   directories are pruned at the end of the run (current + seed kept).
   Committed sources are never written to; all build artifacts live in
   the cache copy. Framework dependencies live persistently in
   `runner/.cache/deps/`.
3. **Spawn.** Each case runner runs as a subprocess with its cache copy
   as the working directory and this environment: `BENCH_RUN_ID`,
   `BENCH_CACHE_DIR` (the run's cache root), `BENCH_CASE_DIR` /
   `BENCH_CASE_CACHE` (the case's cache copy), `BENCH_CP3C` (the
   snapshot), `BENCH_GOOSE`, `BENCH_DEPS`, plus `PYTHONPATH` pointing
   at `benchmarks/runner/` so runners can `import benchlib`.
   Suite flags (`--reps`, `--seconds`, `--concurrency`, `--latency`,
   `--warmup`, `--clients`, `--single-clients`, `--hello-reps`,
   `--churn-scale`) are forwarded to the case runner.
4. **Protocol.** The runner prints live status lines on stdout —
   `state:started`, `state:running-lang:<lang>`,
   `state:omit-lang:<lang>:<reason>`, `state:skip-lang:<lang>`,
   `state:done` — which the conductor echoes as progress, and finishes
   with exactly one `RESULT <one-line JSON>` line carrying the case
   rows (timings, outputs, notes) for the conductor to gate, render,
   and record. The conductor owns the gate and `results.md`; runners
   own everything about their own benchmark.

## How to run

Single entry point (Python 3 only, stdlib, no packages):

```bash
python benchmarks/runner/run_benchmark.py                  # everything, defaults
python benchmarks/runner/run_benchmark.py --only <category>/<case>
python benchmarks/runner/run_benchmark.py --only <case-name>[,<case-name>...]
python benchmarks/runner/run_benchmark.py --reps 10        # compute and HTTP trials
python benchmarks/runner/run_benchmark.py --cp3c <path-to-cp3c>
python benchmarks/runner/run_benchmark.py --strict         # exit 1 on any performance WARN or BIG WARN (CP3002 always fails)
python benchmarks/runner/run_benchmark.py --results DIR    # tee raw output to DIR
```

From `benchmarks/runner` in PowerShell, `.\run.ps1 --only <case>` does
the same. The test harness also runs the suite for you automatically
(D67): after the conformance corpus pass it invokes
`benchmarks/runner/run_benchmark.py`, streams its output, and
re-prints the performance-gate `WARN` and `BIG WARN` lines at the end.

```bash
python tests/runner/run_tests.py                    # corpus, then the full suite
python tests/runner/run_tests.py --bench-args "--only <case>"
python tests/runner/run_tests.py --no-bench         # corpus only
```

`--bench` is still accepted as an explicit (now redundant) request;
`--no-bench` skips the bench pass; `--json` skips it with a note so
machine output stays parseable. The harness exit code stays
`max(corpus, bench)`.

Servers are launched with `subprocess.Popen` by the case runners,
measured, and stopped by exact process id together with the process
tree they created; no unrelated process is touched.

| flag | meaning |
| --- | --- |
| `--only T[,T...]` | run a subset of cases, by relative path or bare case name (an unknown name prints the known list) |
| `--except T[,T...]` | skip a subset (same names as `--only`) |
| `--reps N` | independent compute and HTTP trials per entry (default 15); long trials (mass-connection and sustained-soak cases) run once per language by design |
| `--hello-reps N` | repetition override for spawn-to-exit timing cases; otherwise `--reps` |
| `--churn-scale V` | scale override for cases that declare a churn scale: `default`, `stress`, or a positive integer |
| `--cp3c PATH` | cp3 compiler (default: the platform's canonical build tree, auto-built if missing); the binary is snapshotted into the run cache |
| `--strict` | exit code 1 on performance warnings. CP3002 blockers and output mismatches always exit 1 |
| `--results DIR` | tee the raw output to `DIR/run.txt` plus `DIR/meta.txt` (provenance, incl. the cp3c SHA-256) |
| `--seconds S`, `--concurrency C`, `--latency N`, `--warmup N` | server load phases (defaults 10 s, 8 connections, 300 latency requests, 100 warmup) |
| `--clients N` | client OS processes for multicore server cases (default 4); each owns `--concurrency` connections |
| `--single-clients N` | client OS processes for single-core server cases (default 2); each owns `--concurrency` sessions |
| `--show-runs` | also show raw repetitions, build details and variants |

## Reading the tables

Compute tables:

| column | meaning |
| --- | --- |
| `build_ms` | fresh compile where the case needed one; `-` = no build step, or the binary was already up to date |
| `median_ms` / `best_ms` / `p95_ms` | median, best and p95 wall-clock of the `--reps` runs |
| `all_runs_ms` | each run, in order, so the noise is visible |
| `output` | stdout, stripped |
| `match` (in the verified line) | every language's output compared against the case's expected output and against each other; a mismatch is a red flag, never a rounding artifact: workloads are integer-exact by construction unless the case documents otherwise |
| `vs cp3` | time ratio of each language against cp3 on the same case (server rows: throughput ratios); lower is better for cp3 |
| `RSS MiB` | kernel peak working set sampled while the process ran (Windows); `-` when the process exits before a sample lands, and on other platforms |
| `bin KiB` | size of the built executable after stripping a **copy** where the toolchain `strip` applies; the binary that ran is never modified |
| `note` | build cache state, failures, omissions, and any diagnostic standing in for a timing |

Server tables add `variant` (which stack actually ran), `boot ms`
(process start to first ready response), `p50 ms`/`p95 ms` (per-request
round trips on persistent keep-alive connections; sustained-soak cases
also report p99/p99.9), `req/s` (successful requests over the load
window at fixed concurrency) and `errors` (probe, latency and load
failures counted separately from missing rows). Cases declare their
own wire contracts and probes in their folder README; the conductor
only renders what the case runner returns.

## The performance gate

Every runnable case row is gated against the reference languages.
Ratios are time ratios (server rows: inverse throughput ratios), lower
is better for cp3:

| tier | when it fires |
| --- | --- |
| CP3002 blocker | any cp3 row fails to build with CP3002; always exits 1 |
| BIG WARN | cp3 is over 1.20x the C++ or Rust reference, or slower than Go/JS/Python/Java at all |
| WARN | cp3 is over 1.05x the C++ or Rust reference |
| multi-core | a multi-core case row is not faster than the C++ reference |

`--strict` makes the suite exit 1 when any WARN or BIG WARN fired.
Noise floor: compute rows whose reference best is under 10 ms are not
gated, because spawn jitter at that scale can exceed the ratio itself;
the runner prints a `note:` line saying the ratio is noise-scale
instead. The gate deliberately fires on rows where the compiler is
genuinely behind: those lines are the performance work checklist, and
they should only ever become shorter and quieter.

## The fairness contract

- One entry per language per case, in the most optimized idiomatic
  form that does the same work. No per-language hand-tuning beyond
  idiomatic style; sources are near-identical by construction (same
  constants, same generation, same algorithm structure, same
  floating-point operation order where floats are involved), and the
  shared expected output makes equality mechanical. Standard-library
  packages may be used for basic auxiliaries (arrays, lists, I/O);
  external third-party packages are not used in cases. If a case
  measures an algorithm that also exists in a standard library, the
  case hand-writes it identically in every language instead — the
  comparison must be of languages, not of libraries.
- Pinned release configurations per language (optimized builds only,
  no debug builds anywhere); the exact configurations are documented
  in `runner/benchlib.py` and each case's README where they differ.
- The conductor never scales a workload behind a language's back:
  sizes live in the case sources as constants and are stated in each
  case's README. Any scale substitution a case performs happens in
  its cache copy, never in the committed sources.
- A case may omit a language whose standard library genuinely lacks
  the surface being measured (no JSON, no timers, no exceptions, ...).
  The omission, with its reason, is declared in the case's
  `runner.py` config, printed live, recorded in its result, and the
  gate still applies to the remaining languages. Case READMEs state
  the exact rationale.
- Server cases use only platform standard-library HTTP stacks unless
  the case README documents otherwise (framework-variant cases exist
  for ecosystem comparisons and print which variant ran).

## Honest methodology caveats

* **One machine, loopback only.** These numbers compare implementation
  shapes on this machine; they are not a review of the languages in
  the abstract.
* **Persistent keep-alive connections, not fresh connections per
  request.** Real load generators (wrk, ab, hey) do the same by
  default. This is also self-defense: fresh-connection load can drive
  Windows to exhaust ephemeral ports (TIME_WAIT), after which new
  connections fail even when the server is perfectly healthy. The
  runner prints a warning when TIME_WAIT is high; if you ran another
  fresh-connection tool a minute ago, wait a bit and rerun.
* **JIT warmup and process startup.** Server cases warm up before
  measuring; compute entries are fresh processes per rep, so best and
  median-of-reps smooth over JIT/loader noise, and wall time includes
  process startup everywhere. Fresh starts can also run through
  antivirus real-time scans, which is why first runs spike.
* **Client overhead is in every latency number** (one request at a
  time, no pipelining), so read percentiles as an upper bound on
  server think time plus one loopback round trip. Compare rows to
  each other, not to absolute expectations.
* **Memory numbers are sampled.** Peak RSS is a true kernel peak but
  sampled while the process lives; if a process exits before a sample
  lands, the row honestly says `-`. Sustained-soak cases additionally
  report sampled start/steady/end/growth series.
* **Binary size measures a stripped copy**, never the artifact that
  ran. When `strip` is missing or rejects the file, the as-built size
  is reported.
* **Versions are pinned per run.** The header prints the exact
  toolchain versions used, and every full run records them again in
  `results.md`. The compiler actually used is snapshotted into the
  run cache, so rebuilding the compiler mid-run cannot change a
  running suite.

## Results and refresh policy

The recorded benchmark tables live in [`results.md`](results.md).

* **Numbers are refreshed by rerunning the suite, never hand-edited.**
  A complete default-scale full-suite run rewrites the generated
  latest block in `results.md` automatically and refreshes each
  measured case's per-test section. A single-case run (`--only ...`)
  refreshes only that case's section; a non-default-scale run never
  touches the latest block.
* After any performance wave (any change that could move codegen),
  run the full suite once. Each run uses a fresh cache directory
  seeded from the previous one, so unchanged cases rebuild nothing
  while changed sources are recopied and rebuilt.
* The historical labeled runs in `results.md` are kept as recorded.
* Raw output can additionally be kept with `--results DIR`
  (`run.txt` + `meta.txt` provenance, incl. the cp3c SHA-256).
  Per-run caches under `runner/.cache/` are machine state and
  gitignored; only the newest two run directories are kept.
* The root `README.md` links to `results.md` for the recorded
  numbers. Update its short headline prose only when the headline
  result changes.
* The collaboration rule for the gate: a wave that lands performance
  work should reduce the number of gate lines or the ratios behind
  them. If a wave makes a WARN or BIG WARN worse, that is the
  regression the gate exists to catch.
