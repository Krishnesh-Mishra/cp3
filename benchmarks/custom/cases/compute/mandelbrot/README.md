# mandelbrot - 600x600 escape-time grid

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
Run: `python benchmarks/custom/runner/run_benchmark.py --only mandelbrot`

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
