---
title: Closures
---
## What this lesson covers

A **closure** is a function that remembers values from the scope where it was written — and can keep using (and, for `let`, updating) them after that scope's code has finished. This is the most powerful idea in the chapter, so it gets a careful, example-by-example treatment: what is captured, what is shared versus copied, how loop captures behave, and why two closures from one call see the same state while two calls stay independent.

## The words in plain language

- A **closure** is a function together with the surrounding bindings it refers to: the function retains those bindings from its defining scope.
- To **capture** a name is for a nested function to refer to a binding declared outside it. The function then keeps that binding reachable.
- A captured **`const`** is read-only forever: the closure may read it, never reassign it (the compiler rejects reassignment through the closure).
- A captured **`let`** is *shared state*: reads see the current value, writes are visible both inside the closure and in the enclosing scope. (Mechanically, a reassigned capture lives in a shared cell both sides point at; a never-reassigned capture may be copied into the closure. The observable rule is what matters here: `let` captures stay in sync, `const` captures never change.)
- **Per-iteration bindings**: in `for (let i = 0; ...)`, each iteration's `i` is its own binding, so closures created in different iterations remember different values.

## A counter closure

```ts
import console from "std/console";

function makeCounter(): () => f64 {
  let count = 0;
  return () => {
    count = count + 1;
    return count;
  };
}

let a = makeCounter();
let b = makeCounter();
a();
a();
console.log(`${a()} ${b()}`);
```

Expected output:

```text
3 1
```

Step by step:

1. `makeCounter` declares `count` and returns an arrow that mentions it. That arrow is a closure: it retains `count`.
2. `makeCounter()` returns the closure; `count` survives the function's return because the closure keeps it reachable.
3. Two calls to `makeCounter` create two closures with *independent* captured state — `a`'s count and `b`'s count never interact. `a()` runs three times (two bare calls, one inside the print) reaching `3`; `b()` runs once reaching `1`.

## Shared state: two closures, one captured binding

```ts
import console from "std/console";

function make(): { inc: () => undefined, get: () => f64 } {
  let v = 0;
  return { inc: () => { v = v + 1; }, get: () => v };
}

let o = make();
o.inc();
o.inc();
console.log(`${o.get()}`);
```

Expected output:

```text
2
```

`inc` and `get` were written in the same scope, so they share the *same* captured `v`: increments through `inc` are visible through `get`. This shared-cell behaviour for captured `let` is also visible without returning anything:

```ts
import console from "std/console";

function run(): f64 {
  let v = 1;
  let bump = () => { v = v + 10; };
  bump();
  return v;
}

console.log(`${run()}`);
```

Expected output:

```text
11
```

The closure's write reached the enclosing scope's binding. In other words: captured `let` is one state with two doors, not two copies that happen to agree.

## Captured `const`: read-only, sometimes copied

```ts
import console from "std/console";

function make(): () => f64 {
  const c = 5;
  return () => c;
}

let f = make();
console.log(`${f()}`);
```

Expected output:

```text
5
```

A captured `const` (or a `let` that is never reassigned) may be copied into the closure's representation, because its value can never change — copying and sharing are indistinguishable. What is *not* indistinguishable is reassignment: `c = 6;` inside the closure is a compile error, exactly as outside. Captured parameters behave the same way (`function adder(n: f64)` returning `(x) => x + n` remembers each call's own `n`: `adder(5)` applied to `2` yields `7`).

## Loop captures: per-iteration bindings

```ts
import console from "std/console";

let f0: () => f64 = (): f64 => -1;
let f1: () => f64 = (): f64 => -1;
let f2: () => f64 = (): f64 => -1;
for (let i = 0; i < 3; i++) {
  if (i === 0) { f0 = (): f64 => i; }
  else if (i === 1) { f1 = (): f64 => i; }
  else { f2 = (): f64 => i; }
}
console.log(`${f0()} ${f1()} ${f2()}`);
```

Expected output:

```text
0 1 2
```

Each iteration's `let i` is a fresh binding, so each closure remembers *its* iteration's value — not the final `3`. (This is a place where CP3's `let` loop behaves as modern JavaScript programmers expect; a single shared variable would print `3 3 3`.) The same per-iteration rule applies to closures collected into a list during the loop.

## Closures as values: passed, stored, returned

Closures are ordinary function values everywhere else in the language:

- **Passed in**: a function receiving a callback that closes over a counter sees the remembered state tick across calls.
- **Stored**: in variables, object fields (`{ inc: ..., get: ... }` above), and lists (`fns.push(() => i)`).
- **Returned**: counters, adders, and memo-style helpers are all manufactured this way — each call to the factory creates fresh captured state.

Storing a closure keeps its captures alive as long as the closure is reachable. That is a feature (state survives) and a responsibility (large captured values stay resident while the closure lives). Storage/lifetime machinery is the runtime's business — see [Closure storage](/internal-engineering/06-optimization-inventory/03-ownership-and-garbage-collection); the language-level rule is only: *reachable closure ⇒ live captures*.

## Mutating captured objects

Capturing a `const` name that points at an object still lets the closure mutate the object's fields (the [Mutability](/language/02-variables-and-constants/04-mutability-and-immutability) split applies unchanged): `const box = { v: 0 }; const fill = () => { box.v = box.v + 1; };` called three times leaves `box.v` at `3`. The label is locked; the contents are shared. Likewise a captured `var` behaves like a captured `let` (shared, updatable).

## Common pitfalls

- **Expecting a captured `let` to be a snapshot.** It is live shared state — later writes (inside or outside) change what reads see.
- **Expecting two factory calls to share state.** Each call mints fresh captures; only closures born in the *same* call share.
- **Reassigning a captured `const` through the closure.** Locked everywhere, always.
- **Assuming a loop closure sees the final counter value.** With `let` loop bindings, it sees its own iteration's value.
- **Capturing more than the closure needs.** Everything named inside stays alive with it; capture narrowly.

## Recap

- A closure is a function plus its captured surroundings, kept alive while the closure is reachable.
- Captured `const`: read-only (may be copied). Captured `let`/`var`: shared live state (one cell, every door sees updates).
- Same factory call ⇒ shared captures; different calls ⇒ independent captures.
- `let` loop variables are per-iteration, so loop-built closures remember their own iteration.

Next lesson: [Async Functions and await](/language/13-async-programming/promises/02-async-functions-and-await).
