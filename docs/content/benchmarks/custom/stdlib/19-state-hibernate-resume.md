---
title: "state-hibernate-resume"
description: "Each entry holds 40,000 state records in memory, then repeats 3 cycles of:"
---
Each entry holds 40,000 state records in memory, then repeats 3 cycles of:

1. serialize every record as one compact JSON line (NDJSON),
2. write the whole file to the fixed working-directory file
   `state-hibernate.tmp`,
3. drop the in-memory records,
4. read the file back and parse each line into a fresh record,
5. advance the state machine (below) and keep the reloaded records,
6. unlink the tmpfile.

After the 3rd cycle every entry prints one line: the sum of all 40,000 state
states modulo 1,000,000,007.

## Constants and formulas (identical in every entry)

```text
RECORDS  = 40000
HIST_N  = 24        (hist[i64][24])
PEND_N  = 6         (pending[i64][6])
CYCLES  = 3
MOD     = 1000000007
FILE    = state-hibernate.tmp      (working directory, unlinked each cycle)
```

Record `i` (0-based) is generated identically everywhere:

```text
id           = i
state        = (i * 31 + 7) % MOD
hist[j]      = ((i + 1) * (j + 3) + 17 * j + 5) % 100        j = 0..23
pending[k]   = ((i + 1) * (k + 7) + 29 * k + 3) % 50         k = 0..5
```

After each reload the record advances by

```text
state = (state * 31 + sum(hist) + len(pending)) % MOD
```

`hist` and `pending` never change across cycles, so the same advance is
applied 3 times to the reloaded values. All arithmetic is on non-negative
values well inside i64, and the modulo keeps `state` below 1,000,000,007 in
every language, so there is no overflow divergence.

The NDJSON line format is fixed and identical in every entry - compact, keys
in this order, one object per line, `\n`-terminated. The first line is:

```json
{"id":0,"state":7,"hist":[8,26,44,62,80,98,16,34,52,70,88,6,24,42,60,78,96,14,32,50,68,86,4,22],"pending":[10,40,20,0,30,10]}
```

Final output:

```text
91568022
```

Re-derived independently of every entry (plain Python, no file I/O):

```python
MOD = 1000000007
total = 0
for i in range(40000):
    hist = [((i + 1) * (j + 3) + 17 * j + 5) % 100 for j in range(24)]
    state = (i * 31 + 7) % MOD
    for _ in range(3):
        state = (state * 31 + sum(hist) + 6) % MOD
    total = (total + state) % MOD
print(total)  # 91568022
```

## Entrants and mechanisms

All eight compute languages are entered; the runner omits none (`omit: {}`):
cpp, rust, go, js, python, java, cp3, goose.

- go: `encoding/json` `Marshal`/`Unmarshal` per line (struct, field order
  `id,state,hist,pending`), `os.WriteFile`/`os.ReadFile`/`os.Remove`.
- js: `JSON.stringify` of an object literal / `JSON.parse` per line,
  `fs.writeFileSync`/`readFileSync`/`unlinkSync`.
- python: plain dicts, `json.dumps(..., separators=(",", ":"))` /
  `json.loads` per line, `open` + `os.remove`.
- cp3: `std/json` `JSON.stringify` of an object literal per record, lines
  collected in a string array and `join`ed once per cycle, `std/fs`
  `writeFileSync`/`readFileSync`/`unlinkSync`, `split("\n")` and
  `JSON.parse<Rec>` per line (an array-of-records parse, `JSON.parse<Rec[]>`,
  is deliberately not used - per-line NDJSON is the workload in every
  language). The trailing empty line after the final `\n` is skipped.
- cpp, rust, java, goose: these standard libraries have no JSON surface the
  entry uses (C++ and Rust std ship none at all; Java's JDK ships none;
  the Goose entry follows the other Goose entries' hand-scan of JSON text -
  see `network/json-post-route/goose` - rather than its `json` module
  reader). Each formats the fixed int-only line above directly and scans
  the 32 integers back in field order (`id`, `state`, `hist[0..24)`,
  `pending[0..6)`); every emitted value is `>= 0` and the keys contain no
  digits, so the scan is unambiguous. The bytes written and the values
  parsed are byte-for-byte the lines the JSON-library entries produce.
  This is the same arrangement as the Java entry of `stdlib/json-roundtrip`,
  which carries a hand-written parser for the same reason. (That case omits
  cpp/rust because its payload needs a general nested-JSON parser; this
  case's record is a fixed int-only shape defined by the case itself, so
  formatting and scanning it *is* the serialization step under test.)

The in-memory drop is literal: each cycle builds a fresh record list from
the parsed lines and discards the previous one. The tmpfile is written and
read whole (about 7.6 MB per cycle) and removed before the next cycle, so
no `state-hibernate.tmp` remains after a run.

## Run one by hand

From each language's folder:

```bash
# cpp
g++ -std=c++20 -O3 -o state-hibernate-resume.exe main.cpp
./state-hibernate-resume.exe

# rust
rustc -O main.rs -o state-hibernate-resume.exe
./state-hibernate-resume.exe

# go
go build -o state-hibernate-resume.exe main.go
./state-hibernate-resume.exe

# js
node main.mjs

# python
python main.py

# java
javac Main.java
java Main

# cp3 (build/windows-release/bin/cp3c.exe is the compiler at the repo root;
# run inside cp3/, i.e. `cp3c build src/index.cp3` there)
../../../../../build/windows-release/bin/cp3c.exe build src/index.cp3
./.cp3/out/index.exe

# goose (vendored compiler under benchmarks/runner/goose/)
../../../../../benchmarks/runner/goose/goose.exe build -o state-hibernate-resume.exe main.goose
./state-hibernate-resume.exe
```

Every entry prints `91568022`.

## Results

_Updated 2026-12-10T09:32:23 by `python benchmarks/runner/run_benchmark.py --only sse-stream-parser,json-stream-incremental,http-client-concurrent,prompt-context-builder,tokenizer-bpe,json-schema-validation,tool-dispatch,context-deduplication,embedding-cosine-search,binary-serialization,async-task-density,async-task-churn,state-hibernate-resume,actor-mailbox,actor-ping-pong,actor-broadcast,recursive-task-spawn,dag-scheduler,worker-transfer,durable-checkpoint,subprocess-streaming,runtime-soak,promise-chain,async-frame-capture,refcount-churn,cyclic-object-graph,zero-copy-buffer-slice,bounded-async-queue,async-cancellation,timer-density --reps 1`._

```text
  * state-hibernate-resume  expected = 91568022 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms  CV%        vs cp3  RSS MiB  bin KiB
  -----------------------------------------------------------------------
  goose       160.3    160.3   160.3    -  6.02x faster     34.7       60
  cpp         352.4    352.4   352.4    -  2.74x faster     35.5       41
  java        385.6    385.6   385.6    -  2.50x faster    154.4        4
  rust        396.6    396.6   396.6    -  2.43x faster     34.7      849
  js          420.6    420.6   420.6    -  2.30x faster    189.2        -
  cp3         965.4    965.4   965.4    -      baseline    125.7     1740
  go         1047.8   1047.8  1047.8    -  1.09x slower     67.6     2322
  python     2156.1   2156.1  2156.1    -  2.23x slower     70.3        -
    +  output verified: 8/8 match oracle '91568022'

gate: BIG WARN (fix this): state-hibernate-resume: cp3 965 ms is 2.74x cpp (352 ms), tripwire 1.20x
gate: BIG WARN (fix this): state-hibernate-resume: cp3 965 ms is 2.43x rust (397 ms), tripwire 1.20x
gate: BIG WARN (fix this): state-hibernate-resume: cp3 965 ms is 2.30x js (421 ms), tripwire 1.00x
gate: BIG WARN (fix this): state-hibernate-resume: cp3 965 ms is 2.50x java (386 ms), tripwire 1.00x
```
