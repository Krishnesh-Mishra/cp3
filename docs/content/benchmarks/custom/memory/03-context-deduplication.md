---
title: "context-deduplication"
description: "4,000 conversation objects all assign the same 64 KiB prompt string. Whether that assignment shares one buffer or materializes 4,000 copies is decided entirely by each..."
---
4,000 conversation objects all assign the same 64 KiB prompt string.
Whether that assignment shares one buffer or materializes 4,000 copies
is decided entirely by each language's string semantics - which is the
measurement. The runner's external peak-RSS sampler (`benchlib`'s
`run_measured`/`RssSampler`, the latency-rss precedent) observes it; no
entry reports its own memory, and stdout is the checksum only.

## Workload (identical in every entry)

```text
PROMPT_LEN = 65536
CONVS      = 4000
MOD        = 1000003
```

1. `PROMPT` is a 65,536-character string, character `i` (0-based) is
   `chr(32 + ((i * 31) % 95))` - printable ASCII, so a byte value equals
   its character code everywhere. (The pattern has period 95, since
   `31 * 95` is a multiple of 95; the cp3 entry builds it by repeating
   one 95-char period and slicing, setup only, identical bytes.)
2. Create 4,000 conversation objects `{id, prompt}`, ids `0..3999`,
   each by assigning the single `PROMPT` variable:
   `prompt = PROMPT`. No per-object copy is spelled in the code; each
   language's assignment semantics decide sharing vs copying.
3. Mutate every 100th conversation (`id % 100 == 0`, ids
   0, 100, ..., 3900 - 40 conversations):
   `conv.prompt = PROMPT + "|suffix-" + decimal(id)`, e.g. id 3900 gets
   the suffix `|suffix-3900` appended. A new string is created and
   assigned to that object only.
4. Fold a rolling hash over the **full** prompt of every 50th
   conversation (indices 0, 50, 100, ..., 3950 - 80 conversations),
   starting from `h = 0`: `h = (h * 31 + code) % 1000003` for every
   character, in index order. Half of the sampled conversations are
   mutated ones (multiples of 100), half still hold the shared prompt.

Output is two lines: the mutated count, then the hash.

## Expected output

```text
40
696265
```

Derived mechanically from the pattern formula with no string material
at all (the same arithmetic, e.g.):

```python
P = bytes(32 + ((i * 31) % 95) for i in range(65536))
h = 0
for idx in range(0, 4000, 50):
    s = P + ("|suffix-" + str(idx)).encode() if idx % 100 == 0 else P
    for b in s:
        h = (h * 31 + b) % 1000003
# h == 696265; mutated count == 40
```

Run the tier with `python benchmarks/runner/run_benchmark.py --only
context-deduplication`.

## Final constants (audited vs the proposal)

The proposal was `PROMPT_LEN = 128 KiB`, `CONVS = 10000`. Both scale
risks were checked and the constants were reduced, identically in
every language, to `64 KiB / 4000`:

- **Copy-side materialization.** Languages whose string assignment
  copies (C++, Rust, cp3 - see table) hold `CONVS x PROMPT_LEN` bytes
  of prompt copies: ~1.28 GiB per run at the proposal scale vs
  256 MiB at the final constants. The proposal would fit this machine
  (25 GiB RAM), but it is re-materialized on every one of the suite's
  repetitions and is an OOM/swap hazard on smaller machines. 256 MiB
  keeps the measured contrast unambiguous (see the RSS table below)
  without the hazard.
- **Sampled-hash cost.** The proposal folds 200 prompts x 128 KiB =
  25.6M characters; the final constants fold 80 x 64 KiB = 5.24M.
  Python's per-character loop over the proposal scale measured
  multi-second (and worse under load); at the final scale every entry,
  Python included, finishes in well under a second standalone.

Fastest entries land under 100 ms (Go/Goose); no entry approaches the
~20 s/run ceiling, and none is near RAM limits at the final scale.

## Sharing vs copying, per language (the measured contrast)

| Language | `prompt = PROMPT` assignment | Mutation |
| --- | --- | --- |
| cpp | **Copies.** `std::string` value semantics: `Conversation{i, prompt}` allocates and copies the 64 KiB buffer per object. | `prompt + suffix` builds a new `std::string`, copy-assigned to that field. |
| rust | **Copies.** `String` owns its buffer; storing it in each struct is `prompt.clone()` - that spelled clone *is* Rust's assignment for an owned string. An `Rc<String>` would share and is deliberately not used. | `format!("{prompt}|suffix-{id}")` creates a new owned `String`. |
| cp3 | **Copies.** cp3 strings compile to `std::string` values; the constructor's `this.prompt = prompt` copies per object. | `prompt + "|suffix-" + id.toString()` creates a new string, assigned to that object's field. |
| go | **Shares.** A Go string is a (pointer, length) header over immutable bytes; assignment copies the header only. | Concatenation allocates a new string; only that conversation is repointed. |
| java | **Shares.** Reference assignment shares the immutable `String` (and its underlying bytes). | Concatenation creates a new `String` for that conversation. |
| js | **Shares.** Assignment shares the immutable string value. V8 may hold it as a rope/cons string or flatten it - a representation detail, observably shared. | Concatenation creates a new (possibly cons) string for that conversation. |
| python | **Shares.** Assignment binds the same `str` object (refcount only); the class is a plain object with no `__slots__`. | Concatenation creates a new `str` for that conversation. |
| goose | **Shares (by slice).** Goose has no owning string or object type: a Goose string is a `const u8[:]` slice into a longer-lived buffer (cf. `dsa-map/hash-string-int`), and conversations are pool structs (cf. `memory/cyclic-object-graph`). The entry stores each prompt as an `(off, len)` slice into one `bytes` pool in that pool-index idiom, so all 4,000 initially slice the single prompt region. | The mutated prompt's bytes are appended to the pool and only that conversation's slice is repointed; the pool grows by the 40 mutated prompts only (~2.5 MiB). |

So the RSS column separates into two groups by construction: the
copying entries (cpp, rust, cp3) materialize ~256 MiB of prompt copies;
the sharing entries (go, java, js, python, goose) keep one prompt
buffer and differ only by runtime baseline.

## cp3 notes

Entry: `cp3/src/index.cp3`, built with the shipped
`build/windows-release/bin/cp3c.exe` (cp3c 0.3.1). The natural spelling
works standalone on that binary: a `Conversation` class with a `string`
field, an array of 4,000 objects each constructed from the one `prompt`
variable, direct field mutation `convs[m].prompt = ...` in the
every-100th loop, and a `charCodeAt` hash fold. No helper workaround
was needed. Per the case design, no in-entry RSS API is used (`cp3`'s
`memoryUsage().rss` surface is string-typed and clunky in sema); stdout
is the checksum only and memory is observed externally by the runner.

## Omissions

None (`omit: {}`); all eight entries are authored and
standalone-verified. The Goose row's deviation is its representation
(slice-into-pool instead of an owning string type), documented above;
the workload, mutation rule, sampled indices and checksum are
identical.

## Standalone verification (authoring pass)

Each entry was built and run once standalone on this machine (cp3 via
the shipped binary; rust with `--target x86_64-pc-windows-gnu`, the
target the runner itself selects on this box, since the host-default
MSVC link step has no `link.exe` here). Every entry printed exactly
`40` / `696265`. Single-run walls and peak RSS below are from one
sampling pass on a shared, loaded machine (informational only; the
suite takes medians):

| Language | Wall (ms) | Peak RSS (MiB) | Side |
| --- | --- | --- | --- |
| goose | ~74 | ~7 | shares |
| js | ~112 | ~50 | shares |
| java | ~159 | ~44 | shares |
| go | ~199 | ~9 | shares |
| rust | ~240 | ~259 | copies |
| cp3 | ~258 | ~290 | copies |
| python | ~430 | ~15 | shares |
| cpp | ~189 | ~259 | copies |

No language approached RAM limits at the final constants: the copying
side peaks at the expected ~256 MiB of materialized prompts plus
runtime baseline. (An earlier first-run Go wall spiked to ~4.3 s under
parallel machine load; a rerun took ~61 ms. The suite's median-of-reps
measurement is unaffected by such spikes.)

## Run one by hand

From each language's folder (cp3 from its folder, shipped binary):

```bash
# cpp
g++ -std=c++20 -O3 -o context-deduplication.exe main.cpp
./context-deduplication.exe

# rust
rustc -O main.rs -o context-deduplication.exe
./context-deduplication.exe

# go
go build -o context-deduplication.exe main.go
./context-deduplication.exe

# js
node main.mjs

# python
python main.py

# java
javac -d out Main.java && java -cp out Main

# goose
goose build -o context-deduplication.exe main.goose
./context-deduplication.exe

# cp3 (from this folder's cp3/ subdirectory, shipped binary)
../../../../../build/windows-release/bin/cp3c.exe build src/index.cp3
./.cp3/out/index.exe
```

The suite runs this case through `runner.py` (`compute_case_main` in
`benchmarks/runner/benchlib.py`) with `relpath`
`memory/context-deduplication`; the expected output above is the
`expected` string there.

## Results

_Updated 2026-12-10T09:21:28 by `python benchmarks/runner/run_benchmark.py --only sse-stream-parser,json-stream-incremental,http-client-concurrent,prompt-context-builder,tokenizer-bpe,json-schema-validation,tool-dispatch,context-deduplication,embedding-cosine-search,binary-serialization,async-task-density,async-task-churn,state-hibernate-resume,actor-mailbox,actor-ping-pong,actor-broadcast,recursive-task-spawn,dag-scheduler,worker-transfer,durable-checkpoint,subprocess-streaming,runtime-soak,promise-chain,async-frame-capture,refcount-churn,cyclic-object-graph,zero-copy-buffer-slice,bounded-async-queue,async-cancellation,timer-density --reps 1`._

```text
  * context-deduplication  expected = 40
696265 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms  CV%        vs cp3  RSS MiB  bin KiB
  -----------------------------------------------------------------------
  goose       236.4    236.4   236.4    -  2.15x faster      7.4       58
  cpp         313.4    313.4   313.4    -  1.62x faster    259.2       24
  go          417.5    417.5   417.5    -  1.22x faster      9.2     1752
  js          433.3    433.3   433.3    -  1.17x faster     50.5        -
  java        442.1    442.1   442.1    -  1.15x faster     41.0        2
  rust        505.3    505.3   505.3    -  1.01x faster    257.9      840
  cp3         508.2    508.2   508.2    -      baseline    289.9      548
  python      556.0    556.0   556.0    -  1.09x slower     14.1        -
    +  output verified: 8/8 match oracle '40\n696265'

gate: BIG WARN (fix this): context-deduplication: cp3 508 ms is 1.62x cpp (313 ms), tripwire 1.20x
gate: BIG WARN (fix this): context-deduplication: cp3 508 ms is 1.22x go (417 ms), tripwire 1.00x
gate: BIG WARN (fix this): context-deduplication: cp3 508 ms is 1.17x js (433 ms), tripwire 1.00x
gate: BIG WARN (fix this): context-deduplication: cp3 508 ms is 1.15x java (442 ms), tripwire 1.00x
```
