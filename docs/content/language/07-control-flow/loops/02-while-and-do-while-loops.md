---
title: while and do...while Loops
---
## What this lesson covers

When the number of iterations is not known in advance — for example, reading until the input ends, or retrying until an operation succeeds — the loop continues **while** a condition holds. `while` tests the condition first; `do...while` runs the body once and tests afterwards. The two forms differ only in the timing of the test.

## The words in plain language

- A **condition** is the `bool` question the loop asks.
- An **iteration** is one pass through the body.
- A loop makes **progress** when each pass moves the condition closer to `false` (for `while`) — without progress, the loop never ends.
- `break` leaves the loop immediately; `continue` skips to the next test (full treatment in [Break, continue, and labels](/language/07-control-flow/loops/05-break-continue-and-labels)).

## `while`: test, then maybe run

```ts
import console from "std/console";

let index = 0;
const items = ["a", "b", "c"];
while (index < items.length) {
  console.log(items[index]); // a b c
  index = index + 1; // the progress step — without it, this loops forever
}
```

The body may run **zero** times: if the condition is false at the first test, the loop is skipped entirely.

A `while` condition is also a **narrowing site**: `while (node !== undefined)` narrows `node` inside the body, the same way an `if` guard does (see [Narrowing](/language/07-control-flow/conditions/01-if-else-if-and-else)).

```ts
import console from "std/console";

interface Node {
  value: f64;
  next: Node | undefined;
}
let node: Node | undefined = { value: 1, next: { value: 2, next: undefined } };
while (node !== undefined) {
  console.log(`${node.value}`); // 1, then 2
  node = node.next;
}
```

## `do...while`: run, then test

The body runs **at least once**, because the test comes after:

```ts
import console from "std/console";

let i = 0;
do {
  console.log(i); // 0 — printed even though the condition is already false
  i = i + 1;
} while (i < 0);
```

Use `do...while` when exactly one attempt is always required before judging — showing a menu once before asking whether to continue, making a first attempt before deciding to retry:

```ts
import console from "std/console";

let attempts = 0;
let ready = false;
do {
  attempts = attempts + 1;
  ready = attempts >= 2; // pretend the work succeeds on the second try
} while (!ready);
console.log(`${attempts}`); // 2
```

`break` exits either loop form; `continue` in `do...while` jumps straight to the condition test (the body does *not* re-run unconditionally).

## One combined example

```ts
import console from "std/console";

// Count trailing steps down to zero — unknown count, pure condition:
let fuel = 3;
while (fuel > 0) {
  console.log(`burn ${fuel}`);
  fuel = fuel - 1;
}
// burn 3 / burn 2 / burn 1

// At-least-once: make the first attempt, then keep retrying while it fails:
let tries = 0;
do {
  tries = tries + 1;
} while (tries < 3);
console.log(`tries=${tries}`); // tries=3
```

## Common pitfalls

1. **No progress step** (`while (i < 10)` with nothing changing `i`) → infinite loop. Every `while` needs a visible path to `false`.
2. **`while` vs `do...while` confusion**: need zero-or-more runs → `while`; need at-least-once → `do...while`. Choosing wrong runs the body once too often or never.
3. **Numeric condition** (`while (count)`) → `CP3809`. Write `while (count > 0)` (unless the value is a nullable guard, as in the `node` example).
4. **Mutating the thing you test through an alias** — the loop re-reads the condition each pass, including changes made through other references to the same object.

## How it works underneath

- `while` is test-first: `test → body → test → body …`. `do...while` is body-first: `body → test → body → test …`.
- The condition is re-evaluated (and re-narrowed) on every pass, so values changed by the body — or by callees mutating shared objects — are seen fresh each iteration.
- Both forms are recognisable to the compiler's loop optimisations (e.g. a counted `while` that only pushes and increments), without changing observable behaviour.

## Early exit with `return`

Early `return` from inside a `while` body is a perfectly ordinary way to leave: the loop-search pattern "scan until found, then return the prize" relies on it, and the return-path checker understands loops whose bodies always exit on the searched-for condition combined with a return after the loop (see [Return Values and Early Returns](/language/08-functions-and-closures/03-return-values)).

## Recap

- `while`: test before each pass — the body may run zero times.
- `do...while`: body first, test after — the body runs at least once; `continue` goes to the test.
- Both need a progress path to termination, and a navigating `break`/`return` for the "stop when found" pattern.
- `while` conditions narrow inside the body.

Next lesson: [for...of and for await Loops](/language/07-control-flow/loops/03-for-of-and-for-await-loops) — visiting every item without counting.
