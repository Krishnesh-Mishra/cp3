---
title: Break, Continue, and Labels
---
## What this lesson covers

Loops are most useful when they can stop early. **`break`** leaves a loop (or `switch`) immediately; **`continue`** skips the rest of the current pass and starts the next one; a **label** lets those jumps aim at an *outer* loop from inside nested ones. This lesson teaches all three, including the two restrictions to notice.

## The words in plain language

- A **statement** is one action in the code (`console.log(…);`, a loop, a block).
- A **label** is a name placed before a statement, like `outer:` — a target signpost other statements can jump to.
- The **nearest enclosing loop** is the closest loop whose body contains the jump.

## `break`: leave now

```ts
import console from "std/console";

for (let i = 0; i < 10; i = i + 1) {
  if (i === 3) {
    break; // leave the loop at once — i === 3 is never printed
  }
  console.log(i); // 0 1 2
}
```

`break` also ends a `switch` clause (see [Switch](/language/07-control-flow/conditions/02-the-switch-statement)). Without a label, it targets the nearest enclosing loop or switch.

## `continue`: skip to the next pass

```ts
import console from "std/console";

for (let i = 0; i < 5; i = i + 1) {
  if (i === 2) {
    continue; // skip the print for i === 2; the update still runs
  }
  console.log(i); // 0 1 3 4
}
```

What "next pass" means per loop kind — the step each loop takes after `continue`:

| Loop | After `continue` |
| --- | --- |
| counted `for` | the **update runs**, then the condition re-tests |
| `while` | the condition re-tests |
| `do...while` | the condition re-tests (body does *not* unconditionally re-run) |
| `for...of` / `for...in` | advance to the next item/key |

## Labels: aiming at an outer loop

With nested loops, an unlabelled `break` only escapes the *inner* one. A label names the target:

```ts
import console from "std/console";

outer:
for (let i = 0; i < 3; i = i + 1) {
  for (let j = 0; j < 3; j = j + 1) {
    if (i === 1 && j === 1) {
      break outer; // leave BOTH loops
    }
    console.log(`${i},${j}`); // 0,0  0,1  0,2  1,0 — then stops
  }
}
```

`continue outer;` is the labelled counterpart: skip to the next pass of the *outer* loop (running its update, for a counted `for`).

## The rules, exactly

- A label must name a **valid enclosing statement**. An unknown label is `CP3306` ("undefined label").
- A label on a plain **block** may only be **broken** out of: `continue` to a block label is rejected (`CP3508`, "does not denote an iteration statement") — there is no "next pass" of a block.
- `break`/`continue` outside any loop (and, for `continue`, outside any loop entirely) are `CP3502`/`CP3503`.
- Labels on loops are the supported targeting mechanism; there is no `goto`.

## One combined example

```ts
import console from "std/console";

const rows = [[1, 2], [3, 4], [5, 6]];
let found = -1;
search:
for (const row of rows) {
  for (const value of row) {
    if (value === 4) {
      found = value;
      break search; // done: leave both loops
    }
  }
}
console.log(`${found}`); // 4

let skipped = 0;
for (let i = 0; i < 6; i = i + 1) {
  if (i % 2 === 0) {
    skipped = skipped + 1;
    continue; // skip evens
  }
  console.log(`odd ${i}`); // odd 1, odd 3, odd 5
}
console.log(`skipped=${skipped}`); // skipped=3
```

## Common pitfalls

1. **Unlabelled `break` in nested loops escapes only the inner loop.** If you meant "stop everything", label the outer loop.
2. **`continue` to a block label** → `CP3508`. Blocks can be broken from, never continued to.
3. **Assuming `continue` skips the `for` update** — it does not; the update always runs, which is what keeps counted loops terminating.
4. **Dead code after `break`/`continue`** in the same block never runs — the checker may warn; restructure instead of leaving unreachable statements (see [Return Values and Early Returns](/language/08-functions-and-closures/03-return-values)).

## How it works underneath

The analyzer tracks, for each nesting level, the labels in scope and whether each denotes an iteration statement; jumps are resolved against that stack, which is exactly where `CP3306`/`CP3508` come from. Code generation lowers each labelled jump to a direct branch to the loop's exit/advance point — there is no run-time label lookup.

## Labelling a block

A labelled `break` out of a **block** (not a loop) is legal and occasionally useful for escaping deeply nested `if` pyramids inside a function — but reach for a small helper function with `return` first; named functions usually read better than labelled blocks. (Labels on blocks are break-only, never continue targets.)

## Recap

- `break` exits the nearest loop/`switch`; `continue` starts its next pass (counted `for` still runs its update).
- Labels (`name:`) target outer loops: `break name;` / `continue name;`.
- Unknown label → `CP3306`; `continue` to a block → `CP3508`; jumps outside loops → `CP3502`/`CP3503`.

Next: [Return Values and Early Returns](/language/08-functions-and-closures/03-return-values) — leaving a *function* with an answer, and the rules that keep every path honest.
