# map-filter-reduce - hand-written map, filter, reduce stages

Base array: `N = 1000000` i64 values from xorshift64 with seed `12345`
(`y ^= y << 13; y ^= y >> 7; y ^= y << 17`), each value `next % 1000`.
Then repeat 4 passes, each pass running three separate stages:

- `mapped = mapArr(base, x => x * 3 + 1)`
- `filtered = filterArr(mapped, x => (x % 7) < 3)`
- `reduced = reduceArr(filtered, 0, (acc, x) => (acc * 31 + x) % 65521)`
- `total = (total * 31 + reduced) % 65521` (starting from `total = 0`)

`mapArr`, `filterArr` and `reduceArr` are hand-written in every entry as
plain explicit loops that call the callback once per element. Map and
filter each materialize a brand-new array; the stages are never fused
into one loop, and no library map/filter/reduce helper implements any
stage. The callbacks capture nothing and are passed as arguments at
every stage, with the same signatures everywhere.

Expected stdout (2 lines): `1000000` then `39277`.
Run: `python benchmarks/custom/runner/run_benchmark.py --only map-filter-reduce`

## Language notes / deviations

- The callback is passed in each language's ordinary function-value
  form: cp3 typed function parameters `(x: i64) => i64` /
  `(x: i64) => bool` / `(acc: i64, x: i64) => i64`; C++ template
  parameters; Rust generic `Fn` parameters; Go `func` values; Java
  `@FunctionalInterface` interfaces (`MapFn`/`FilterFn`/`ReduceFn`);
  JS/Python closures.
- Goose has no storable function values, so its three callbacks are
  named fns (`map_fn`, `keep_fn`, `reduce_fn`) bound compile-time to
  the generic `F` parameter of each hand-written helper. The helpers
  still take the callback at the call site and call it per element.
- xorshift64 is unsigned 64-bit everywhere it exists. Java has no
  unsigned `long`, so it keeps the same bit pattern in a signed
  `long` (`>>>` for the right shift) and takes the unsigned remainder;
  JS generates the base array with masked `BigInt` u64 arithmetic and
  stores plain numbers afterwards; Python masks to 64 bits after each
  left shift. The generated values are identical.
- Java arrays are fixed-size, so `filterArr` fills a full-size buffer
  and returns a new array trimmed to the survivor count; every other
  entry appends to a fresh growable array. Map allocates a new array
  of the input length everywhere a sized array is the idiom.
- cp3 index counters in the helpers are `usize` (the type of
  `.length`); the generation and pass counters are `i64`.
