---
title: "megamorphic-calls"
description: "Mono vs megamorphic dispatch workload, identical in every language. It extends the idea of interface-dispatch (virtual area() vs a direct-call control loop) to two shared call..."
---
Mono vs megamorphic dispatch workload, identical in every language. It
extends the idea of `interface-dispatch` (virtual `area()` vs a direct-call
control loop) to two shared call sites: the first loop sees one concrete
shape type, the second sees four. `N = 200000` in both phases, and both
phases fold into the same running `total`:

```
total = (total * 31 + (area(shape) % 65521)) % 65521
```

where `shape` is a base/interface-typed variable holding `array[i]` in
every entry, so each `area()` call goes through the language's
virtual/interface mechanism.

## The exact workload

Mono phase: `arrayMono` holds `N` Circles only, built for `i` in
`0..N-1` with radius `(i % 97) + 1`. The loop above folds all `N` of them
into `total` through the monomorphic call site, then continues into the
mega phase without resetting.

Mega phase: `arrayMega` mixes four shape kinds, `kind = i % 4`, with all
fields `i64` integers and integer-exact `area()` formulas (Circle ignores
pi):

| `i % 4` | type | dimensions | `area()` |
| --- | --- | --- | --- |
| 0 | Circle | `r = (i % 97) + 1` | `r * r` |
| 1 | Square | `s = (i % 89) + 1` | `s * s` |
| 2 | Rect | `w = (i % 83) + 1`, `h = (i % 79) + 1` | `w * h` |
| 3 | Triangle | `b = (i % 73) + 1`, `h = (i % 71) + 1` | `(b * h) / 2` (integer division; floor for these positive values) |

The same fold loop then runs over `arrayMega` into the same `total`.
Construction order, dimensions, formulas, loops and output are identical
in every entry; no entry special-cases or optimizes its dispatch mechanism.

Expected stdout (2 lines):

```
200000
6693
```

Run: `python benchmarks/runner/run_benchmark.py --only megamorphic-calls`

## Language notes / deviations

- C++: abstract `Shape` base with virtual `area() const`, held as
  `std::unique_ptr<Shape>` in both arrays; the loop variable is a
  `Shape*` obtained from the array element.
- Rust: `trait Shape` with `Vec<Box<dyn Shape>>` in both phases (trait
  objects, not an enum match, so the call really is a virtual call); the
  loop variable is an `&dyn Shape`.
- Go: `interface Shape` slice; the loop variable is a `Shape` interface
  value.
- Java: `interface Shape` array; the loop variable is a `Shape`.
- JS: classes with an `area()` method; the mono call site is monomorphic
  for the JIT (one map), the mega call site megamorphic (four maps).
  `Math.floor((base * height) / 2)` is the integer division.
- Python: classes with an `area()` method (duck-typed shared call site);
  `// 2` is the integer division.
- cp3: `interface Shape` with four implementing classes, mirroring the
  `interface-dispatch` cp3 entry; the stored loop variable is typed
  `Shape`. Fields are typed `i64`.
- Goose (forced deviation): Goose has no OOP and no virtual/interface
  dispatch, so there are no per-kind methods to dispatch to. Shapes are a
  kind-tagged struct (`kind` 0-3, dimensions in `a`/`b`) and a single
  `area(shape)` function selects the formula on `kind`. Everything else
  (construction order, dimensions, formulas, loops, fold, output) is
  identical. This is the only mechanism deviation in the set.

## Results

_Updated 2026-12-09T14:37:42 by `python benchmarks/runner/run_benchmark.py --only megamorphic-calls --reps 3`._

```text
  * megamorphic-calls  expected = 200000
6693 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms    CV%        vs cp3  RSS MiB  bin KiB
  -------------------------------------------------------------------------
  goose       20.18    17.82   113.6  108.1  8.79x faster     10.2       58
  go          26.20    23.85   444.9  146.9  6.77x faster     13.4     1756
  rust        38.11    35.55   292.6  121.0  4.65x faster     18.2      841
  cpp         40.24    37.99   166.0   90.0  4.41x faster     19.6       23
  java        93.26    92.17   93.86    0.9  1.90x faster     48.4        1
  js          138.8    128.8   150.2    7.7  1.28x faster     69.8        -
  cp3         177.3    95.31   193.8   33.9      baseline     35.8      532
  python      299.1    244.4   319.5   13.5  1.69x slower     48.1        -
    +  output verified: 8/8 match oracle '200000\n6693'

gate: BIG WARN (fix this): megamorphic-calls: cp3 177 ms is 4.41x cpp (40 ms), tripwire 1.20x
gate: BIG WARN (fix this): megamorphic-calls: cp3 177 ms is 4.65x rust (38 ms), tripwire 1.20x
gate: BIG WARN (fix this): megamorphic-calls: cp3 177 ms is 6.77x go (26 ms), tripwire 1.00x
gate: BIG WARN (fix this): megamorphic-calls: cp3 177 ms is 1.28x js (139 ms), tripwire 1.00x
gate: BIG WARN (fix this): megamorphic-calls: cp3 177 ms is 1.90x java (93 ms), tripwire 1.00x
```
