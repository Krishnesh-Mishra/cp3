---
title: "mandelbrot"
description: "A 600 x 600 Mandelbrot grid (SIZE = 600, 360000 pixels, rows y = 0..SIZE-1, columns x = 0..SIZE-1) in f64, folded per row. No image is produced and no pixel grid is stored;..."
---
A `600 x 600` Mandelbrot grid (`SIZE = 600`, `360000` pixels, rows
`y = 0..SIZE-1`, columns `x = 0..SIZE-1`) in `f64`, folded per row.
No image is produced and no pixel grid is stored; only the per-row
inside count is kept. No image or external libraries are used (stdlib
io only).

Pixel mapping (same operation order in every entry):

```text
ci = (2.0 * y / SIZE) - 1.0
cr = (1.5 * x / SIZE) - 1.5
```

Escape iteration per pixel, `MAX_ITER = 50`, starting from
`zr = 0.0`, `zi = 0.0`, `iter = 0`, while `iter < 50` and
`zr * zr + zi * zi <= 4.0`. The update uses the old `zr` through a
temporary, in this exact form in every entry:

```text
tmp = zr
zr = zr * zr - zi * zi + cr
zi = 2.0 * tmp * zi + ci
iter = iter + 1
```

A pixel is inside when `iter == 50` after the loop. After each row,
with `rowInside` the inside count in that row, the running total is
folded the same way in every entry (`MOD = 65521`):

```text
total = (total * 31 + (rowInside % 65521)) % 65521
```

Total inside pixels over the whole grid (sanity figure only; it is
not printed): `139274`.

Expected stdout (exactly 2 lines): `600` then `3284`.
Run: `python benchmarks/runner/run_benchmark.py --only mandelbrot`

## Language notes

- cp3: `f64` pixel coordinates from the `i64` counters and `SIZE` via
  `parseTo<f64>(...)`; totals and counts are `i64`.
- cpp: `double` coordinates, `std::int64_t` totals and counts.
- rust: `f64` coordinates, `i64` totals and counts.
- go: `float64` coordinates, `int64` total and row count.
- java: `double` coordinates, `int` totals and counts.
- js: plain numbers (`f64`) throughout.
- python: plain floats (`f64`) throughout.
- goose: `f64` coordinates, `i64` total and row count; the constants
  `600`, `50` and `65521` are written as literals, following the
  other goose entries.

No deviations: every entry uses the same pixel mapping, the same
temporary-based iteration, the same per-row fold and the same output.

## Results

_Updated 2026-12-09T15:26:14 by `python benchmarks/runner/run_benchmark.py --only mandelbrot --reps 3`._

```text
  * mandelbrot  expected = 600
3284 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms    CV%        vs cp3  RSS MiB  bin KiB
  -------------------------------------------------------------------------
  goose       38.20    37.83   201.9  102.1  4.57x faster      4.3       57
  rust        38.34    36.61   382.8  130.7  4.55x faster      4.7      838
  cpp         40.03    37.60   195.7   99.4  4.36x faster      4.7       19
  go          55.87    34.66   697.3  143.4  3.12x faster      6.0     1750
  js          114.3    106.6   119.0    5.5  1.53x faster     40.1        -
  java        121.1    110.6   136.9   10.8  1.44x faster     39.2        1
  cp3         174.5    37.53   219.5   65.9      baseline      6.3      522
  python     1126.6   1115.9  1150.2    1.6  6.46x slower     11.0        -
    +  output verified: 8/8 match oracle '600\n3284'

gate: BIG WARN (fix this): mandelbrot: cp3 174 ms is 4.36x cpp (40 ms), tripwire 1.20x
gate: BIG WARN (fix this): mandelbrot: cp3 174 ms is 4.55x rust (38 ms), tripwire 1.20x
gate: BIG WARN (fix this): mandelbrot: cp3 174 ms is 3.12x go (56 ms), tripwire 1.00x
gate: BIG WARN (fix this): mandelbrot: cp3 174 ms is 1.53x js (114 ms), tripwire 1.00x
gate: BIG WARN (fix this): mandelbrot: cp3 174 ms is 1.44x java (121 ms), tripwire 1.00x
```
