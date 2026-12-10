---
title: "linked-list"
description: "Build a singly linked list of 500,000 nodes in order, with node value ((i 31 + 7) % 10007) + 1 for position i (0-based). Then repeat 4 passes: traverse the whole list folding..."
---
Build a singly linked list of 500,000 nodes in order, with node value
`((i * 31 + 7) % 10007) + 1` for position `i` (0-based). Then repeat
4 passes: traverse the whole list folding `hash = (hash * 31 + value) % 65521`,
reverse the list in place (re wiring `next` pointers), traverse and fold
again. Each fold is folded into the running total the same way, so the
total only matches if both traversal orders are correct.

Every entry uses the same plain structure: one heap node per element
linked by `next`, appended at the tail in `build()`, walked in `fold()`,
and rewired in `reverse()`. Rust and cp3 dismantle their chains link by
link before exiting, because destroying a deep chain in one drop
recurses. No arrays
or pools back the list in cp3,
C++, Rust, Go, Java, JavaScript or Python. Goose has no pointer or
reference type, so its nodes live in a pool array linked by index
(`next` holds the next pool index, `-1` ends the list); the build,
traverse and reverse operations are otherwise the same.

Expected stdout (2 lines): `500000` then `922`.
Run: `python benchmarks/runner/run_benchmark.py --only linked-list`

## Results

_Updated 2026-12-07T08:51:45 by `python benchmarks/runner/run_benchmark.py --only linked-list --reps 3`._

```text
  * linked-list  expected = 500000
922 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms   CV%        vs cp3  RSS MiB  bin KiB
  ------------------------------------------------------------------------
  goose       63.85    63.22   105.0  31.0  6.07x faster      9.6       57
  go          95.99    75.12   115.4  21.1  4.04x faster     14.8     1751
  cpp         103.5    90.42   105.5   8.2  3.74x faster     19.6       20
  rust        104.7    102.8   136.5  16.5  3.70x faster     19.7      839
  java        174.1    151.3   187.1  10.6  2.23x faster     50.7        1
  js          203.1    192.5   329.7  31.6  1.91x faster     70.9        -
  cp3         387.6    155.6   438.8  46.1      baseline     60.4      518
  python      679.2    659.0   727.9   5.1  1.75x slower     74.7        -
    +  output verified: 8/8 match oracle '500000\n922'

gate: BIG WARN (fix this): linked-list: cp3 388 ms is 3.74x cpp (104 ms), tripwire 1.20x
gate: BIG WARN (fix this): linked-list: cp3 388 ms is 3.70x rust (105 ms), tripwire 1.20x
gate: BIG WARN (fix this): linked-list: cp3 388 ms is 4.04x go (96 ms), tripwire 1.00x
gate: BIG WARN (fix this): linked-list: cp3 388 ms is 1.91x js (203 ms), tripwire 1.00x
gate: BIG WARN (fix this): linked-list: cp3 388 ms is 2.23x java (174 ms), tripwire 1.00x
```
