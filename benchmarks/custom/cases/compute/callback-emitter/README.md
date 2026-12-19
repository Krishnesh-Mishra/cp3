# callback-emitter - hand-written emitter with capturing listeners

Register 20,000 listeners on a hand-written emitter, then emit 1,000
rounds of events through it. Every entry has the same structure: an
`Emitter` holding `lists`, an array of 4 listener arrays indexed by
event code `0..3`; `on(code, fn)` appends a listener to `lists[code]`;
`emit(code, payload)` invokes that code's listeners synchronously in
registration order. No event library is used anywhere - the emitter is
written out in each entry, and the standard library is used only for
basic arrays/lists and I/O.

Workload, identical in every entry:

- Constants: `LISTENERS = 20000`, `ROUNDS = 1000`, modulus `65521`.
- Registration: for `k` in `0..19999`, in order, register
  `makeListener(k)` on code `k % 4`. `makeListener(k)` is a factory
  returning a real callback/closure that captures its own `k` and folds
  into the one shared mutable `total`:
  `total = (total * 31 + (payload + k)) % 65521`.
- Emit rounds: for `r` in `0..999`, for `code` in `0..3`, in order,
  `emit(code, r)`.

Because the fold is sequential, the final total only matches if the
registration order, the per-code listener order and the emit order are
all correct. Each code ends up with 5,000 listeners.

Expected stdout (2 lines): `20000` then `30895`.
Run: `python benchmarks/custom/runner/run_benchmark.py --only callback-emitter`

## Deviations and language notes

The emitter shape, registration order, emit rounds, callback semantics,
fold and output are identical in all 8 entries. Only the spelling of
"a closure capturing `k` and a shared mutable `total`" differs by
language:

- Goose (forced deviation): Goose has no closures, so there are no
  callback values to register. Each registration stores a `Listener`
  struct `{code, k}` - `k` is the would-be captured sequence number -
  in the per-event array for its code (`list0`..`list3`), and the
  single `emit(code, payload)` select function picks the array for
  `code` and folds each struct's `k` in registration order with the
  same body. Semantics and order are unchanged.
- Rust: listeners are `Vec<Box<dyn FnMut(i64)>>` per event. The shared
  total is an `Rc<Cell<i64>>`; `make_listener(k, total)` moves `k` into
  the boxed closure and captures a clone of the `Rc`, folding through
  `Cell::get`/`Cell::set`.
- C++: listeners are `std::function<void(long long)>`; the factory
  lambda captures `k` by value and `total` by reference (`[k, &total]`).
- Go: the factory closure captures `k` by value and the total through
  an `*int64` pointing at `main`'s `total` variable.
- Java: listeners are lambdas implementing the `Listener` functional
  interface. Lambdas capture only effectively-final values, so the
  shared total is a `Cell` object and each lambda captures the same
  `Cell` reference plus its own `k`.
- cp3: mirrors the closure-capture entry - typed `i64` counters and
  the shared `total` is a module-level `let` mutated by the factory
  closures, with a length-bounded `usize` walk in `emit`.
- JavaScript and Python capture the shared variable directly (Python
  via `nonlocal total` in the nested listener).
