---
title: "worker-transfer"
description: "Expected stdout (2 lines, in every entry):"
---
Expected stdout (2 lines, in every entry):

```
3200
117037
```

Run: `python benchmarks/runner/run_benchmark.py --only worker-transfer`

## Workload (identical in every entry)

Constants: `WORKERS = 4`, `ROUNDS = 800`, `MOD = 1000003` (prime).

- A pool of 4 persistent workers is created **once** at startup (no
  per-request spawn). Every round issues exactly one request per
  worker concurrently (all 4 requests are sent before any reply is
  awaited), then the replies are folded in worker order.
- Transfers: `800 rounds x 4 workers = 3200` transfers. Transfer index
  `t = round * 4 + worker` (`t = 0..3199`), payload kind `t % 3`:
  kind 0 occurs 1067 times, kind 1 occurs 1067 times, kind 2 occurs
  1066 times.
- Every message is the unified record
  `{id: t, kind, text, inner: {values}}`, and the worker echoes the
  whole record back unchanged; main folds the **reply**:
  - kind 0: `text` is a 65536-character string (64 KiB of ASCII),
    character `i` has code `97 + ((i*7 + t*13) % 26)` (`a`..`z`),
    `inner.values` is empty.
  - kind 1: `text` is empty, `inner.values` is a nested-record array
    of 1024 numbers, element `i` is `(i*37 + t*101) % 10007`.
  - kind 2: `text` is a 32768-character string (32 KiB byte-pattern
    payload), character `i` has code `33 + ((i*31 + t*17) % 94)`
    (printable ASCII), `inner.values` is empty.
- Payload (c) is a byte-pattern **string in every entry** (see the cp3
  CP3907 note below) - this is the workload definition, not a
  cp3-only rewrite of a byte payload.
- Fold, per reply in transfer order:
  `total = (total*31 + kind) % MOD`, then `(total*31 + length) % MOD`,
  `(total*31 + first) % MOD` (first element/character code),
  `(total*31 + last) % MOD`, `(total*31 + (sum % MOD)) % MOD`, where
  `length`/`first`/`last`/`sum` are over `inner.values` for kind 1 and
  over the character codes of `text` otherwise.
- Output: transfer count (3200), then the fold total (117037).
  `117037` was also re-derived by an independent Python simulation of
  the generation/fold formulas above.
- Termination: every entry terminates/joins/closes its workers after
  the last round (JS `worker.terminate()`, cp3 `w.terminate()`,
  Python pool context manager, Java/C++/Rust/Go/Goose sentinels and
  joins).

No constant adjustment was needed: the slowest standalone run below
is ~2.7 s including worker startup, well under the ~20 s band, and
the fastest is ~0.3 s, above noise scale.

## Per-language mechanisms

Only the worker mechanism differs; constants, generation, rotation,
fold and output are identical.

- **cp3**: 4 explicit `new Worker("./worker.cp3")` handles
  (`src/worker.cp3`, an echo handler on `Thread<Msg, Msg>`), created
  once. Per round: `w0.request(m0)` .. `w3.request(m3)` are all
  issued first (request sends immediately), then awaited and folded
  in worker order; all four are `terminate()`d at the end.
- **JavaScript**: 4 `node:worker_threads` workers running
  `js/worker.mjs` (echo via `parentPort`), created once; one
  outstanding request per worker, all 4 issued before awaiting;
  terminated in a `finally`.
- **Python**: `multiprocessing.Pool(4)` created once, top-level
  `echo()` worker function, `main()` behind the `__main__` guard
  (Windows spawn re-imports the module). `pool.map` per round
  submits the 4 transfers concurrently and returns replies in
  submission order. Text generation uses the formulas' periods
  (26 and 94 characters) to build the same strings without a
  105-million-iteration Python loop.
- **Go**: 4 long-lived goroutines, one buffered channel pair each -
  goroutines/channels are Go's worker mechanism (there is no
  separate worker-thread surface). A `kind = -1` sentinel plus
  channel close ends each goroutine.
- **Java**: 4 platform threads (`EchoWorker`), each with its own
  `LinkedBlockingQueue` inbox/outbox pair; a `kind = -1` sentinel
  ends each thread, joined in a `finally`.
- **C++**: 4 `std::thread`s with hand-rolled
  mutex/`condition_variable` queues (one inbox/outbox pair per
  worker). C++ std has no worker-message surface, so the queues are
  written out; this is documented here rather than omitting the row.
- **Rust**: 4 `std::thread`s with `std::sync::mpsc` channels as the
  hand-rolled queues (Rust std likewise has no worker messages).
- **Goose**: 4 persistent `thread_fn echo_worker`s over goose's typed
  thread queues (the `thread_spawn`/`qput`/`qget` pattern from
  bounded-async-queue): requests on a `Request` queue, echoes on a
  separate `Reply` queue (one queue per type), `kind = -1` sentinels
  plus `thread_wait` to finish. One goose adaptation: a resizable
  struct field must be the final field (`resizable field text of
  struct Request must be the final field`), so a goose struct cannot
  carry both `text` and a nested `values` vector; the single final
  `i64[>..]` field `data` therefore carries the character codes for
  kinds 0/2 and the number values for kind 1 - the same element
  sequences and the same fold. Replies arrive in completion order,
  so main slots them by `id` and folds in transfer order.

## cp3 CP3907: byte payloads (and native-mode records) cannot cross

Probe evidence (standalone `cp3c build src/index.cp3` probes run while
authoring this case, cp3c 0.3.1):

- `Thread<Buffer, Buffer>` worker (typescript-mode package):

  ```
  src\./worker_probe.cp3:2:16: error: CP3907: worker channel payloads must be copyable value types (numbers, strings, booleans, arrays, records, enums, or unions/options of those)
  ```

- `Thread<Uint8Array, Uint8Array>` worker (typescript-mode package):

  ```
  src\./worker_probe.cp3:1:16: error: CP3907: worker channel payloads must be copyable value types (numbers, strings, booleans, arrays, records, enums, or unions/options of those)
  ```

- The unified record channel in a **native**-mode package also fails
  the same way (`Thread<{kind: i64, text: string, inner: {values:
  i64[]}}, ...>`, `src\./worker.cp3:1:16: error: CP3907: ...`), while
  the identical record channel in a **typescript**-mode package
  compiles and runs (the mode the `worker_string_payload` /
  `worker_nested_record_copy` test cases use, e.g.
  `Thread<{ inner: { x: number } }, number>`).

Consequences, all reflected above: (1) payload (c) is defined as a
32 KiB byte-pattern **string in all entries**, since `Buffer`/
`Uint8Array` worker payloads are rejected with CP3907 in both package
modes; (2) the cp3 entry's `package.json` uses
`"typeSystem": "typescript"` so the nested-record channel is legal -
in that mode numbers are `number` (f64), and every fold intermediate
stays far below 2^53, so the integer fold is exact. No other cp3
diagnostic was hit; the entry builds clean and prints the expected
output.

## Omissions

None: every language in the compute set has an entry (`omit` is empty
in `runner.py`), including goose and the C++/Rust hand-rolled-queue
entries.

## Standalone verification (authoring check)

One direct build+run per language (spawn-inclusive run wall time;
worker startup included). All eight printed exactly
`3200\n117037`:

| language | run wall time |
| --- | --- |
| cpp | 299 ms |
| rust | 424 ms |
| go | 2687 ms |
| js | 1586 ms |
| python | 1491 ms |
| java | 1280 ms |
| cp3 | 1616 ms |
| goose | 1534 ms |

Notes: rustc on this machine has no MSVC `link.exe`, so the rust
entry was built with `--target x86_64-pc-windows-gnu` (the same
fallback `benchlib.rust_target_args()` selects). cp3 was built with
`cp3c build src/index.cp3` from the `cp3/` folder and run from
`.cp3/out/index.exe`. After the runs, a process scan for any
node/python/java command line containing `worker-transfer` found no
orphan worker processes. Build artifacts (`.cp3/`) were removed from
the case folder afterwards.

## Run one by hand

From each language's folder:

```bash
# cpp
g++ -std=c++20 -O2 -o worker-transfer.exe main.cpp && ./worker-transfer.exe

# rust
rustc -O -o worker-transfer.exe main.rs && ./worker-transfer.exe

# go
go build -o worker-transfer.exe main.go && ./worker-transfer.exe

# js
node main.mjs

# python
python main.py

# java
javac -d . Main.java && java -cp . Main

# cp3 (from this folder's parent: the cp3 entry folder)
cd cp3 && cp3c build src/index.cp3 && ./.cp3/out/index.exe

# goose
goose build -o worker-transfer.exe main.goose && ./worker-transfer.exe
```

## Results

_Updated 2026-12-10T09:35:14 by `python benchmarks/runner/run_benchmark.py --only sse-stream-parser,json-stream-incremental,http-client-concurrent,prompt-context-builder,tokenizer-bpe,json-schema-validation,tool-dispatch,context-deduplication,embedding-cosine-search,binary-serialization,async-task-density,async-task-churn,state-hibernate-resume,actor-mailbox,actor-ping-pong,actor-broadcast,recursive-task-spawn,dag-scheduler,worker-transfer,durable-checkpoint,subprocess-streaming,runtime-soak,promise-chain,async-frame-capture,refcount-churn,cyclic-object-graph,zero-copy-buffer-slice,bounded-async-queue,async-cancellation,timer-density --reps 1`._

```text
  * worker-transfer  expected = 3200
117037 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms  CV%        vs cp3  RSS MiB  bin KiB
  -----------------------------------------------------------------------
  cpp         375.8    375.8   375.8    -  4.12x faster      5.4       34
  rust        461.8    461.8   461.8    -  3.35x faster      5.1      891
  goose       745.2    745.2   745.2    -  2.08x faster     14.9       61
  java        768.3    768.3   768.3    -  2.01x faster    177.0        3
  go          806.9    806.9   806.9    -  1.92x faster     12.4     1766
  cp3        1547.0   1547.0  1547.0    -      baseline      9.0      612
  python     1802.6   1802.6  1802.6    -  1.17x slower     20.6        -
  js         2294.9   2294.9  2294.9    -  1.48x slower    157.3        -
    +  output verified: 8/8 match oracle '3200\n117037'

gate: BIG WARN (fix this): worker-transfer: cp3 1547 ms is 4.12x cpp (376 ms), tripwire 1.20x
gate: BIG WARN (fix this): worker-transfer: cp3 1547 ms is 3.35x rust (462 ms), tripwire 1.20x
gate: BIG WARN (fix this): worker-transfer: cp3 1547 ms is 1.92x go (807 ms), tripwire 1.00x
gate: BIG WARN (fix this): worker-transfer: cp3 1547 ms is 2.01x java (768 ms), tripwire 1.00x
```
