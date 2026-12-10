---
title: "embedding-cosine-search"
description: "Fixed workload, identical in every language:"
---
Fixed workload, identical in every language:

```text
DIM = 128, N = 8000 corpus vectors, Q = 8 queries, TOPK = 10
```

Generation (one shared stream, corpus first in vector-major order, then
the 8 query vectors):

```text
state = 424242                                  (seed)
state = (1664525 * state + 1013904223) mod 2^32 (LCG32, one step per component)
component = top five bits of state, minus 16:   ((state >> 27) % 32) - 16
```

Components are integers in `-16..15`, stored as `f64` values (exact).
Per-vector `normSq = sum(c*c)` is an exact integer (`<= 32768`), computed
during generation. For each query the corpus is scanned in index order:

```text
dot   = sum_j corpus[idx][j] * query[q][j]      (f64 accumulation, j ascending)
score = dot / sqrt(normSq[idx] * normSq[q])     (f64)
```

Top-10 selection is a hand-written insertion into a sorted 10-list (no
library sort anywhere): `pos` is the first slot `p < count` with
`score > topScore[p]`, or `score == topScore[p]` and `idx < topIdx[p]`;
the entry is inserted at `pos`, shifting slots `pos..min(count,9)` down
one place, and `count` grows to at most 10. A later equal score never
displaces an earlier index (the tie clause cannot fire for a later `idx`,
so equal scores keep the lower index first and replacement requires a
strictly greater score once the list is full). After each query, fold
the ten indices in rank order, then the next query:

```text
h = (h * 31 + idx) % 1000000007        (q = 0..7, rank = 0..9)
```

Expected stdout (exactly one line): `479892159`.

## Component extraction note (deviation from a literal `(next() % 32)`)

The workload as first drafted used `component = (next() % 32) - 16` on
this LCG. That is degenerate for *every* seed: modulo 32 the recurrence
is `x -> 13x + 15 (mod 32)`, a single 32-cycle, and `DIM = 128` is a
multiple of 32, so every generated vector (corpus and queries alike) is
byte-identical, every cosine is 1.0, and the 10th/11th margin is exactly
0. Changing the common seed cannot fix this, so the top five bits
`((state >> 27) % 32) - 16` are used instead: same LCG, same seed, same
component range and exact-integer storage, but the bits an LCG is
known to mix well. (Entries without a 32-bit shift type take the same
value by dividing the `i64` state by `2^27 = 134217728`.)

## Margin check

10th-vs-11th best score gap per query (independent full-sort derivation
in Python, f64 scores as specified): q0 0.001874281751616691, q1
0.002097549605170612, q2 0.0012833044884900113, q3 0.0042003389154187665,
q4 0.0011694283843560194, q5 0.0005722697071094962, q6
0.008213921163089943, q7 0.0027179306790821034. Minimum gap across
queries: `0.0005722697071094962`, well above `1e-6` (and the `1e-9`
floor), so no top-10 boundary is a knife-edge tie and the
cross-language match of `479892159` is not floating-point luck. The
seed `424242` is unchanged.

## Scale

Inner operations: `8000 * 8 * 128 = 8,192,000` multiply-adds. The
workload was first authored at `N = 20000`, but the Python entry (plain
lists, hand loops) exceeded the ~20 s ceiling under parallel load
during standalone verification (35 s measured while other lanes were
running), so the common `N` was reduced to `8000` in every language,
as specified for this case. The seed, dimension, query count, and all
other constants are unchanged.

## Language notes

- cpp: flat `std::vector<double>`, `std::uint32_t` state (wraps mod 2^32),
  `std::sqrt`.
- rust: flat `Vec<f64>`, `u32` state with `wrapping_mul`/`wrapping_add`,
  `f64::sqrt`. Loop counters are `usize`, norm products cast to `f64`.
- go: flat `[]float64`, `uint32` state, `math.Sqrt`.
- java: flat `double[]`, `long` state masked with `& 0xffffffffL`,
  `Math.sqrt`.
- js: flat `Float64Array`, `Math.imul(...) >>> 0` for the mod-2^32 step,
  `>>> 27` for the top bits, `Math.sqrt`. Norms are exact integers held
  in `Float64Array` (all values far below 2^53).
- python: plain lists of floats/ints, `& 0xFFFFFFFF` mask, `math.sqrt`;
  no `array`, classes, or library vector calls.
- cp3: flat `f64[]` pre-filled by `push` in generation order with typed
  `i64` counters (the `spectral-norm` pattern, chosen over the
  `Float64Array`/`DataView` typed-array-sum pattern after standalone
  verification: plain `f64[]` runtime-index reads are clean numbers);
  `i64` state modulo 2^32, top bits by division by 134217728,
  `Math.sqrt`, `parseTo<f64>` for the norm product and components.
- goose: flat `f64[>..]` arrays filled by `push`, `i64` state modulo 2^32
  with the same division form as cp3, `sqrt` from `import math;`;
  constants written as literals, following the spectral-norm goose entry.

Omits: none. All eight entries (cpp, rust, go, js, python, java, cp3,
goose) are present and verified standalone.

## Run one by hand

```bash
# cpp
g++ -std=c++20 -O2 -o embedding-cosine-search.exe main.cpp
./embedding-cosine-search.exe

# rust
rustc -O main.rs -o embedding-cosine-search.exe
./embedding-cosine-search.exe

# go
go build -o embedding-cosine-search.exe main.go
./embedding-cosine-search.exe

# java
javac Main.java && java Main

# js
node main.mjs

# python
python main.py

# cp3 (from this case's cp3/ folder, with cp3c on PATH)
cp3c build src/index.cp3

# goose
goose build -o embedding-cosine-search.exe main.goose
./embedding-cosine-search.exe
```

Rerun the row with `python benchmarks/runner/run_benchmark.py --only embedding-cosine-search`.

## Results

_Updated 2026-12-10T09:22:12 by `python benchmarks/runner/run_benchmark.py --only sse-stream-parser,json-stream-incremental,http-client-concurrent,prompt-context-builder,tokenizer-bpe,json-schema-validation,tool-dispatch,context-deduplication,embedding-cosine-search,binary-serialization,async-task-density,async-task-churn,state-hibernate-resume,actor-mailbox,actor-ping-pong,actor-broadcast,recursive-task-spawn,dag-scheduler,worker-transfer,durable-checkpoint,subprocess-streaming,runtime-soak,promise-chain,async-frame-capture,refcount-churn,cyclic-object-graph,zero-copy-buffer-slice,bounded-async-queue,async-cancellation,timer-density --reps 1`._

```text
  * embedding-cosine-search  expected = 479892159 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms  CV%        vs cp3  RSS MiB  bin KiB
  -----------------------------------------------------------------------
  cpp         94.39    94.39   94.39    -  3.89x faster     12.6       21
  rust        148.5    148.5   148.5    -  2.47x faster     12.5      841
  goose       298.9    298.9   298.9    -  1.23x faster     12.6       58
  js          326.2    326.2   326.2    -  1.13x faster     55.9        -
  cp3         367.3    367.3   367.3    -      baseline     23.3      536
  go          379.5    379.5   379.5    -  1.03x slower     14.7     1751
  java        487.6    487.6   487.6    -  1.33x slower     49.0        2
  python     1402.1   1402.1  1402.1    -  3.82x slower     50.6        -
    +  output verified: 8/8 match oracle '479892159'

gate: BIG WARN (fix this): embedding-cosine-search: cp3 367 ms is 3.89x cpp (94 ms), tripwire 1.20x
gate: BIG WARN (fix this): embedding-cosine-search: cp3 367 ms is 2.47x rust (148 ms), tripwire 1.20x
gate: BIG WARN (fix this): embedding-cosine-search: cp3 367 ms is 1.13x js (326 ms), tripwire 1.00x
```
