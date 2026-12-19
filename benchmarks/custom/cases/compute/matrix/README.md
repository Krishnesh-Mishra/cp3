# matrix - naive i-j-k multiply and transpose

Flat row-major `i64` matrices with `N = 128` (`N * N = 16384` elements),
index `i * N + j` everywhere:

```text
A[i*N+j] = ((i*31 + j*7  + 3)  % 10007) - 5000
B[i*N+j] = ((i*17 + j*13 + 11) % 10007) - 5000
```

Compute `C = A * B` with the naive triple loop in i-j-k order
(`i` outermost, then `j`, then `k` innermost), `C` starting at zero:

```text
for i in 0..N-1:
  for j in 0..N-1:
    for k in 0..N-1:
      C[i*N+j] += A[i*N+k] * B[k*N+j]
```

Then fold `C` in index order into `total` (starting at 0), transpose
(`CT[j*N+i] = C[i*N+j]`, loops `i` then `j`), and fold `CT` the same way
into the same running `total`:

```text
v = ((x % 65521) + 65521) % 65521
total = (total * 31 + v) % 65521
```

Every entry is this same naive loop: no blocking/tiling, no BLAS or
library multiply, and no per-language loop reordering, so the cache
behaviour of the identical i-j-k order (strided `B[k*N+j]` in the inner
loop) is measured as-is. Products and sums fit in `i64`
(|entries| <= 5006, so |C| <= 128 * 5006 * 5006), and the result
exceeds the `i32` range, so all entries use a 64-bit integer type.

Expected stdout (exactly 2 lines): `128` then `12922`.
Run: `python benchmarks/custom/runner/run_benchmark.py --only matrix`

## Language notes

- cpp: `std::vector<std::int64_t>`.
- rust: `Vec<i64>`; the `i64` loop counters are cast to `usize` only
  where used as indexes.
- go: `[]int64`.
- java: `long[]`.
- python: `array('q')` (stdlib signed 64-bit typed array).
- cp3: flat `i64[]` arrays with typed `i64` counters. `i64[]` grows by
  `push`, so the arrays are pre-filled with zeros by push and then
  assigned by index, exactly like the other entries.
- js: `BigInt64Array` (the 64-bit typed array) with a `BigInt` fold
  total; loop indexes are plain numbers. The final total is printed
  with `toString()` because Node's `console.log` on a `BigInt` appends
  an `n` suffix.
- goose: flat `i64[>..]` arrays pre-filled with zeros by `push`, then
  assigned by index `i * 128 + j` with the same formulas and loops;
  the constants `128`, `16384` and `65521` are written as literals.
