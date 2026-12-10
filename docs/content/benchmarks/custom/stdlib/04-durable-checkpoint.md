---
title: "durable-checkpoint"
description: "The one case a plain compute trial cannot drive: the entry must survive being hard-killed halfway, then a fresh process must recover from the on-disk checkpoint and finish the..."
---
The one case a plain compute trial cannot drive: the entry must survive
being hard-killed halfway, then a fresh process must recover from the
on-disk checkpoint and finish the job. `benchlib.compute_case_main`
(run to completion, compare stdout) cannot express that, so this case
ships a custom `runner.py` driver (see "Runner" below).

## Protocol (identical in every language entry)

Constants: `TOTAL = 20000`, `COMMIT_FIRST = 10000`, prime `1000003`.
Log file `checkpoint.log` in the process cwd; scratch file
`checkpoint.log.tmp` beside it.

Record line: `seq,value,checksum\n`

```text
value    = (seq * 37 + 11) % 10007
checksum = (seq * 1009 + value * 917 + 13) % 1000003
fold     = sum(values over seq 0..TOTAL-1) % 1000003
```

The entry takes one mode argument:

- `write` - initialize the log (empty tmp file, synced, renamed over
  `checkpoint.log`), then commit records `0..COMMIT_FIRST-1`, one commit
  per record: append the line, flush, fsync. After exactly COMMIT_FIRST
  commits it prints `READY 10000` (stdout flushed) and blocks forever.
  Killing only after READY is what makes this deterministic: the writer
  blocks *before* commit 10001, so exactly 10000 records are durable.
- `recover` - read `checkpoint.log`, verify seqs are contiguous
  `0..k-1` and every value/checksum matches the formulas above, append
  records `k..TOTAL-1` with the same commit, then print two lines: the
  final count and the fold.

Expected final output (both lines, exactly):

```text
20000
993378
```

`993378` is re-derived directly from the formulas over `0..19999`.

## Runner

`runner.py` is a custom protocol driver. Per language it:

1. builds with the benchlib helpers (`compute_build_spec` /
   `compute_run_argv`, builds cached in `benchlib.BUILD` under the
   suite's `BENCH_CASE_DIR` copy; cp3 via `try_cp3_build`),
2. spawns `write` in a fresh temp workdir, reads stdout on a thread
   until `READY 10000` (180 s deadline),
3. hard-kills the process tree (`benchlib.kill_process_tree`) - in a
   `finally` block, so the write child never outlives a failure - and
   checks the log holds exactly 10000 records,
4. runs `recover` in the same workdir, times write+kill+recover as the
   single `runs_ms` sample, deletes the workdir.

It emits the compute payload shape the suite printer already renders:
state lines (`state:started`, `state:running-lang:<lang>`,
`state:omit-lang:...`, `state:skip-lang:...`, `state:done`) and one
final `RESULT <json>` with `task=stdlib/durable-checkpoint`,
`table=compute`, `header`, `expected`, `rows`, `omits`. Rows mirror
`run_compute_trial` exactly (`language`, `build_ms`, `runs_ms`,
`output`, `note`, `peak_rss_mb`, `binary_kb`, plus `output_error` on a
mismatch), including the cp3 failure row
(`note="not runnable yet: <diagnostic>"`, `runs_ms=[]`) - cp3 is never
omitted. This shape was verified by feeding a full-run RESULT into
`benchlib.print_compute_table`: 7/7 runnable rows match the oracle.

Standalone single-language verification (also used to author this case):

```bash
PYTHONPATH=benchmarks/runner python benchmarks/custom/stdlib/durable-checkpoint/runner.py --selftest --lang python
```

## Per-language commit mechanism

| language | append commit | log initialization |
| --- | --- | --- |
| python | `flush` + `os.fsync(fd)` | empty tmp, `os.fsync`, `os.replace` over log |
| js | `fs.writeSync` + `fs.fsyncSync(fd)` | tmp `fsyncSync`, `fs.renameSync` over log |
| go | `File.WriteString` + `File.Sync` | tmp `Sync`, `os.Rename` over log |
| rust | `write_all` + `File::sync_all` | tmp `sync_all`, `std::fs::rename` over log |
| java | `FileOutputStream.write/flush` + `FileChannel.force(true)` | tmp `force(true)`, `Files.move(REPLACE_EXISTING)` |
| cpp | `fwrite` + `fflush`, plus `::_commit` on Windows | tmp synced, `std::filesystem::rename` over log |
| goose | `append_file` (open/append/close per record) | `write_file_atomic` (flushed + renamed over) |
| cp3 | intended: tmp write + `fsyncSync` + `renameSync` per checkpoint | (build fails, see below) |

Deviations, honestly:

- **cpp**: the C++ standard library has no fsync. The entry uses
  `std::FILE*` with `fflush` per commit and, on Windows only,
  `::_commit(_fileno(f))` (CRT, no external dependency; compiled and
  ran under MinGW g++). Non-Windows builds flush only. The tmp+rename
  step is pure `std::filesystem`.
- **goose**: implemented and verified. The vendored goose `os` module
  (`benchmarks/runner/goose/stdlib/os.goose`) has no fsync, no open
  handle and no rename-by-name surface for the caller, but it has
  `append_file`, `write_file_atomic` ("a new file beside path, flushed
  to disk and renamed over it"), `read_file`, `rename_file`, `args()`,
  `sleep_ms`, `flush_stdout`. `import os;` brings these in unqualified
  (bare `args()`, not `os.args()` - the qualified spelling is what the
  failed goose network attempts use). Per-record close gives
  process-kill durability, which is what this case exercises;
  power-loss durability would need an fsync goose does not expose yet.
  Goose is therefore **not** omitted.

## cp3: expected honest failure (verdict B)

`std/fs` (`src/std/fs/sema.cpp`) exposes `readFileSync`, `writeFileSync`,
`appendFileSync`, `existsSync`, `statSync`, `unlinkSync` - and no
fsync, no rename, no open handle. `writeFileSync` flushes only. The cp3
entry is therefore written the natural atomic-checkpoint way, mirroring
the others' tmp+rename plus an fsync before `READY`: each commit writes
the whole checkpoint to `checkpoint.log.tmp`, calls `fs.fsyncSync(tmp)`,
then `fs.renameSync(tmp, LOG)`; `recover` verifies the log and commits
the remaining records the same way. It is *not* redesigned as an
append-only log to work around the missing primitives - that would
change the transactional mechanism being tested.

`cp3c build src/index.cp3` (build/windows-release/bin/cp3c.exe) fails
verbatim:

```text
src/index.cp3:48:1: error: CP3305: 'fs' has no member 'fsyncSync'; did you mean 'statSync'?
src/index.cp3:49:1: error: CP3305: 'fs' has no member 'renameSync'
```

(The only other diagnostics are CP3521 warnings on the recovery parse;
nothing else in the entry is wrong.) The custom runner turns this into
a failed cp3 row, exactly like `run_compute_trial`:

```text
not runnable yet: src/index.cp3:48:1: error: CP3305: 'fs' has no member 'fsyncSync'; did you mean 'statSync'?
```

When `std/fs` gains `fsyncSync`/`renameSync`, the entry should build
and run unchanged in mechanism.

## Verification (standalone, this machine)

Each language was run through the full write -> READY -> hard-kill
process tree -> recover sequence via `runner.py --selftest --lang
<lang>` (fresh temp log per run, no orphan processes afterwards),
then one full all-language runner invocation whose RESULT was fed to
`benchlib.print_compute_table` (7/7 match, cp3 row failed as above,
`omits=[]`).

First standalone `runs_ms` (write+kill+recover, whole run):

| language | runs_ms | output |
| --- | --- | --- |
| python | 9964 | `20000\n993378` |
| js | 9638 | `20000\n993378` |
| go | 15823 | `20000\n993378` |
| rust | 9112 | `20000\n993378` |
| cpp | 8564 | `20000\n993378` |
| java | 9499 | `20000\n993378` |
| goose | 4760 | `20000\n993378` |
| cp3 | - (build fails) | CP3305 above |

All fsync-per-record runs stay well under ~20 s, so the common
constants keep the designed `TOTAL=20000` / `COMMIT_FIRST=10000` in
every language; no proportional reduction was needed.

## Run one by hand

```bash
# from any entry folder, in a scratch directory:
<entry-binary-or-interpreter> ... write   # blocks after READY 10000; kill it hard
<entry-binary-or-interpreter> ... recover # prints 20000 / 993378
```

## Results

_Updated 2026-12-10T09:40:09 by `python benchmarks/runner/run_benchmark.py --only sse-stream-parser,json-stream-incremental,http-client-concurrent,prompt-context-builder,tokenizer-bpe,json-schema-validation,tool-dispatch,context-deduplication,embedding-cosine-search,binary-serialization,async-task-density,async-task-churn,state-hibernate-resume,actor-mailbox,actor-ping-pong,actor-broadcast,recursive-task-spawn,dag-scheduler,worker-transfer,durable-checkpoint,subprocess-streaming,runtime-soak,promise-chain,async-frame-capture,refcount-churn,cyclic-object-graph,zero-copy-buffer-slice,bounded-async-queue,async-cancellation,timer-density --reps 1`._

```text
  * durable-checkpoint  expected = 20000
993378 | kill-and-recover checkpoint: 10000 fsync commits, hard-kill, recover to 20000..
  lang    median ms  best ms   p95 ms  CV%  vs cp3  RSS MiB  bin KiB
  ------------------------------------------------------------------
  goose      6720.6   6720.6   6720.6    -       -        -       59
  rust       7949.0   7949.0   7949.0    -       -        -      849
  cpp        8081.8   8081.8   8081.8    -       -        -       42
  js         8744.1   8744.1   8744.1    -       -        -        -
  python    10369.5  10369.5  10369.5    -       -        -        -
  java      10507.9  10507.9  10507.9    -       -        -        5
  go        17036.4  17036.4  17036.4    -       -        -     1915
  cp3             -        -        -    -       -        -     1682
    x cp3  run failed: write child never printed 'READY 10000': failed
    +  output verified: 7/7 match oracle '20000\n993378'
```
