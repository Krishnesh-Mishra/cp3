# iterators-generators - hand-written iterator objects

Three hand-written iterator objects, all consumed by explicit
`while (hasNext())` loops (no built-in iterator or generator mechanism is
the measured protocol in any entry). Every element, in this order, does
`consumed += 1` and folds into the running total with
`total = (total * 31 + (v % 65521)) % 65521`, starting from
`consumed = 0`, `total = 0`.

## Protocol

- `ArrayIter { arr, index, limit }` - `hasNext()` is `index < limit`;
  `next()` returns `arr[index]`, then increments `index`.
- `FibIter { a, b, left }` - `hasNext()` is `left > 0`. State starts at
  `a = 0`, `b = 1`, `left = COUNT`. `next()` returns the current `a`
  (first values `0, 1, 1, 2, 3, 5, ...`), then sets
  `(a, b) = (b, (a + b) % 1000003)` and decrements `left`.
- `RangeIter { cur, step, end }` - `hasNext()` is `cur < end`; `next()`
  returns `cur`, then adds `step` to `cur`.

## Workload

1. **Array** (`N = 500000`): fill an array from an xorshift64 stream seeded
   with `12345` (`x ^= x << 13; x ^= x >> 7; x ^= x << 17` on a 64-bit
   state), taking `value = next % 100000` per element. Consume it with an
   `ArrayIter` over the whole array.
2. **Fibonacci** (`COUNT = 100000`): consume a `FibIter` with
   `left = 100000`.
3. **Range** (`cur = 0`, `step = 7`, `end = 1000000`): consume a
   `RangeIter`; it yields `0, 7, ..., 999999` (142,858 values).

Constants shared by every entry: `MOD = 65521`, Fibonacci modulus
`1000003`, seed `12345`.

Expected stdout (2 lines):

```
742858
28501
```

Run: `python benchmarks/custom/runner/run_benchmark.py --only iterators-generators`

## Deviations

The workload, constants, iterator fields, `next`/`hasNext` logic, loops,
folds and output are identical in every entry. Only spellings forced by
each language differ:

- **Rust** spells the predicate `has_next` (snake_case). The iterators do
  not implement the `Iterator` trait and no iterator adapters are used.
- **Go** uses pointer-receiver methods and `for hasNext()` loops; no
  range-over-func.
- **Goose** has no classes or methods, so iterator state lives in plain
  structs and the protocol is free functions (`array_has_next`,
  `array_next`, `fib_has_next`, `fib_next`, `range_has_next`,
  `range_next`) taking a reference (`T&`) to the state. Goose also
  requires a resizable field to be a struct's final field, so its
  `ArrayIter` declares `arr` last (as a reference slice,
  `i64[>..]&`, bound by reference with no copy); the fields and logic
  are otherwise the same.
- **JavaScript** uses `BigInt` only inside the xorshift64 generation
  (64-bit shifts); iterator state, values and the fold are plain numbers,
  exact well below 2^53. No generator functions.
- **Java** keeps the xorshift state in a signed `long` bit pattern,
  using `>>>` and `Long.remainderUnsigned` for the generation step.
- **C++** stores `arr` as a pointer to the vector's data and **Rust** as
  a slice reference; both refer to the generated array without copying,
  as the slice/array references in the other entries do.
