---
title: "tool-dispatch"
description: "Dynamic-dispatch workload, identical in every language: 1,000 tools named tool0 .. tool999 are registered in a string-keyed map (name -> callable/tool-object). 600,000 calls..."
---
Dynamic-dispatch workload, identical in every language: 1,000 tools named
`tool_0` .. `tool_999` are registered in a string-keyed map
(name -> callable/tool-object). 600,000 calls are drawn from a pinned LCG;
each call names a tool by string, looks it up in the map, invokes it on an
integer argument, serializes the result by hand-built concatenation, and
folds the serialized bytes into one checksum. This contrasts with
`interface-dispatch` / `megamorphic-calls`, where dispatch is static-type
virtual/interface dispatch: here there is no interface at all, only a
string-keyed registry of 1,000 distinct callables, so every call pays a
hash-map lookup plus an indirect (closure/function-object) invocation.

Output (three lines, identical in every entry): validated-success count,
validation-fail count, fold checksum `h`:

```
569382
30618
891420
```

`successCount + failCount = 600000` in every entry.

## Tool table

Tool `i` (`0 <= i < 1000`, registered under the name `"tool_" + i`) has:

| field | value |
| --- | --- |
| `kind` | `i % 8` |
| `p` | `i % 97` |
| `q` | `i % 53` |

Kind operations on integer argument `x`. Every result is taken `% 1000003`
(`MOD`) so no entry can overflow-diverge; kind 5 adds `MOD` before the
modulus so the intermediate is never negative:

| kind | result formula (then `% MOD`) |
| --- | --- |
| 0 | `x + p` |
| 1 | `x * p + q` |
| 2 | `x + q * 31` |
| 3 | `x * x + p` |
| 4 | `x * 3 + q` |
| 5 | `x - p + MOD` |
| 6 | `x + q * q` |
| 7 | `(x + p) * (q + 1)` |

## LCG32 call stream

32-bit LCG, identical in every entry:

```
state = 123456789                                  (seed)
next(): state = (state * 1664525 + 1013904223) mod 2^32; return state
```

Per call, draws are consumed in exactly this order:

1. name index: `idx = next() % 1000`
2. argument: `arg = next() % 100000`   (0..99999)
3. validity: `next() % 100`

If draw 3 is `< 5` (validation fail), one extra draw computes the
out-of-range requested name `tool_{1000 + (next() % 500)}`; the fail count
is incremented and the call is skipped entirely (no invoke, no serialize,
no fold). Otherwise the name `"tool_" + idx` is looked up in the map, the
tool is invoked on `arg`, and the result is serialized and folded.

## Serialization and fold

Successful result `R` for tool name `tool_N` is serialized by identical
hand-built concatenation (compact, no spaces):

```
{"t":"tool_N","r":R}
```

Every character/code of that string is folded in order:

```
h = (h * 31 + code) % 1000003
```

starting from `h = 0`. Because the folded string contains the tool name
and the result, a match on `h` proves per-tool parameter correctness
(kind/p/q per tool) as well as lookup, invoke, and serialization
correctness in that entry.

## Expected values (mechanically derived)

Derived independently of every entry by a standalone script implementing
only the tool table above, the kind formulas, and the LCG draw order
(no maps, no callables): 569382 successes, 30618 validation fails,
`h = 891420`. `569382 + 30618 = 600000`. `CALLS = 600000` is used
unchanged in every language (no entry needed a scale adjustment).

## Language mechanisms

All entries use the same registration shape: a factory `makeTool(i)`
(or `make_tool(i)`) captures `kind`/`p`/`q` per tool and returns the
callable stored under `"tool_" + i`; the call loop forms the name
string, looks it up, invokes it, hand-builds the serialized string, and
folds its codes.

- **C++:** `std::unordered_map<std::string, std::function<long long(long long)>>`;
  `makeTool(i)` returns a lambda capturing `kind`/`p`/`q` by value.
  LCG state is `uint32_t` (wrapping arithmetic).
- **Rust:** `std::collections::HashMap<String, Box<dyn Fn(i64) -> i64>>`
  (std only); `make_tool(i)` returns a `move` closure capturing
  `kind`/`p`/`q`. The invalid-name branch performs the same `get`
  (miss) before counting the fail.
- **Go:** `map[string]func(int64) int64`; `makeTool(i)` returns a
  closure capturing `kind`/`p`/`q`.
- **Java:** `HashMap<String, Tool>` where `Tool` is a functional
  interface; `makeTool(i)` returns a lambda capturing the
  effectively-final `kind`/`p`/`q` locals. LCG state is a
  `long` masked to 32 bits (`& 0xFFFFFFFF`).
- **JS:** `Map`; `makeTool(i)` returns an arrow closure capturing
  `const kind`/`p`/`q` from its own factory frame (per-tool capture is
  exact in JS). LCG uses `Math.imul(...) >>> 0` for true 32-bit wrap.
- **Python:** `dict`; `make_tool(i)` returns a callable `Tool` object
  (plain class, no `__slots__`) holding `kind`/`p`/`q` as fields and
  implementing `__call__(x)`.
- **cp3:** `Map<string, Tool>` with a `Tool` class wrapper (below);
  lookup by name string, then the class method `invoke(arg)`.

## cp3 wrapper and capture notes

`Map<string,fn>` is rejected in cp3 (CP3401 - fn values are excluded in
collections codegen), so the cp3 entry stores a `Tool` class object in
`Map<string,Tool>`: fields `kind`/`p`/`q`, constructor taking the three
per-tool values, and a **class method** `invoke(x)` that reads
`this.kind`/`this.p`/`this.q` and applies the kind formula. Lookup +
method invoke on the stored object is the probe-proven spelling.
`Map.get` returns `Tool | undefined`, so the valid-path lookup is
spelled `tools.get(name) ?? fallbackTool`; validated names are always
registered, so the fallback dummy is never invoked.

The method (not a field-arrow closure) is deliberate. Known cp3 codegen
defect, documented in `benchmarks/custom/compute/timer-density/README.md`
(cp3 sync-arrow capture bug), verbatim:

> A **sync** arrow callback captures the loop variable **by reference** in cp3
> codegen: by the time a sync timer callback runs, the loop variable no longer
> holds timer `n`, so the callback reads a dangling capture. **Async** arrow
> callbacks capture by value and are exact.

A field-arrow of the form `invoke = (x) => ... this`-capturing or
loop-variable-capturing per-tool state would risk exactly this
by-reference capture of the registration loop variable (wrong per-tool
`p`/`q`/`kind` at call time). The class-method spelling sidesteps
capture entirely: each `Tool` instance carries its own fields, and
`invoke` reads instance state, so per-tool correctness follows from
construction and is proven by the checksum match.

## Goose decision: included, with a documented mechanism deviation

Goose **is** included (not omitted). The vendored goose has no closures
and no fn values / maps of callables - the `callback-emitter` goose entry
records the same constraint ("Goose has no closures, so a listener is not
a callback value") - and goose strings are not usable as dynamic
string-keyed callable-map keys here. The goose entry therefore uses the
closest faithful mechanism, following the `megamorphic-calls` goose
precedent:

- tools are a `Tool{kind,p,q}` struct array; the LCG tool index `idx`
  is the name->index lookup (`"tool_N"` -> `N` -> `tools[N]`),
- one `invoke(tool, x)` function selects the formula on `tool.kind`,
- the serialized bytes `{"t":"tool_N","r":R}` are folded code-by-code
  (literal prefix codes, decimal digits of `N` and `R`, suffix codes)
  without materializing a dynamic string.

Tool generation, kind formulas, LCG stream, validation counts, fold
arithmetic, and output are otherwise identical. This is the only
mechanism deviation in the set; all other entries use a genuine
string-keyed callable map.

## Omissions

None. All eight entries are authored: cpp, rust, go, js, python, java,
cp3, goose.

## Run one by hand

From each language's folder:

```bash
# cpp
g++ -std=c++20 -O3 -o tool-dispatch.exe main.cpp
./tool-dispatch.exe

# rust
rustc -C opt-level=3 main.rs -o tool-dispatch.exe
./tool-dispatch.exe

# go
go build -o tool-dispatch.exe main.go
./tool-dispatch.exe

# js
node main.mjs

# python
python main.py

# java
javac -d . Main.java
java -cp . Main

# goose
../../runner/goose/goose.exe build -o tool-dispatch.exe main.goose
./tool-dispatch.exe

# cp3 (in cp3/)
cp3c build src/index.cp3
```

Every entry must print exactly:

```
569382
30618
891420
```

## Results

_Updated 2026-12-10T09:20:57 by `python benchmarks/runner/run_benchmark.py --only sse-stream-parser,json-stream-incremental,http-client-concurrent,prompt-context-builder,tokenizer-bpe,json-schema-validation,tool-dispatch,context-deduplication,embedding-cosine-search,binary-serialization,async-task-density,async-task-churn,state-hibernate-resume,actor-mailbox,actor-ping-pong,actor-broadcast,recursive-task-spawn,dag-scheduler,worker-transfer,durable-checkpoint,subprocess-streaming,runtime-soak,promise-chain,async-frame-capture,refcount-churn,cyclic-object-graph,zero-copy-buffer-slice,bounded-async-queue,async-cancellation,timer-density --reps 1`._

```text
  * tool-dispatch  expected = 569382
30618
891420 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms  CV%        vs cp3  RSS MiB  bin KiB
  -----------------------------------------------------------------------
  cpp         289.0    289.0   289.0    -  4.64x faster      4.6       30
  goose       306.3    306.3   306.3    -  4.37x faster      3.8       58
  rust        388.5    388.5   388.5    -  3.45x faster      4.3      847
  go          605.1    605.1   605.1    -  2.21x faster     10.8     1754
  js          766.1    766.1   766.1    -  1.75x faster     62.7        -
  java        781.2    781.2   781.2    -  1.72x faster     75.4        3
  cp3        1340.0   1340.0  1340.0    -      baseline      7.0      826
  python     2768.0   2768.0  2768.0    -  2.07x slower     11.3        -
    +  output verified: 8/8 match oracle '569382\n30618\n891420'

gate: BIG WARN (fix this): tool-dispatch: cp3 1340 ms is 4.64x cpp (289 ms), tripwire 1.20x
gate: BIG WARN (fix this): tool-dispatch: cp3 1340 ms is 3.45x rust (389 ms), tripwire 1.20x
gate: BIG WARN (fix this): tool-dispatch: cp3 1340 ms is 2.21x go (605 ms), tripwire 1.00x
gate: BIG WARN (fix this): tool-dispatch: cp3 1340 ms is 1.75x js (766 ms), tripwire 1.00x
gate: BIG WARN (fix this): tool-dispatch: cp3 1340 ms is 1.72x java (781 ms), tripwire 1.00x
```
