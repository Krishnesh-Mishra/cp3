---
title: Adding and Removing Array Elements
---
## What this lesson covers

An array is a growable row of boxes. Boxes can be **added** at either end, **removed** from either end, and **spliced** in or out of the middle. Every operation in this lesson *changes the row itself*; that property is the defining trait, and the common pitfall is assuming otherwise for a specific method.

## The words in plain language

- To **mutate** means "to change in place". A mutating operation edits the very row you already have, so every name pointing at that row sees the change.
- The **front** of the row is index `0`; the **back** (or *end*) is index `length - 1`.
- To **append** means to add at the back. To **prepend** means to add at the front.
- Each operation below specifies its **return value**: some operations return the new length, some return the removed item, and some return the row itself. The return value is part of each operation's definition.

## Adding at the back: `push` — and removing from the back: `pop`

These two operations form a pair: items are added to and removed from the same end of the row. This pattern is called a *stack*.

- `push(...items)` adds items at the back, in the order given, and returns the **new length**.
- `pop()` removes the last box and returns the **item that was in it**. On an empty row it returns `undefined` and changes nothing.

```ts
import console from "std/console";

const scores: f64[] = [8, 10];
console.log(`${scores.push(9)}`); // 3 — push returns the new length
console.log(scores.join(",")); // 8,10,9
console.log(`${scores.push(11, 12)}`); // 5 — several items at once, in order
console.log(`${scores.pop()}`); // 12 — pop returns the removed item
console.log(scores.join(",")); // 8,10,9,11
const empty: f64[] = [];
console.log(`${empty.pop()}`); // undefined — nothing to remove, no error
console.log(`${empty.length}`); // 0
```

## Adding at the front: `unshift` — and removing from the front: `shift`

`unshift(...items)` inserts items at the front and returns the **new length**. `shift()` removes the first box and returns its item (`undefined` on an empty row).

```ts
import console from "std/console";

const queue = ["Bo", "Cy"];
console.log(`${queue.unshift("Ada")}`); // 3
console.log(queue.join(",")); // Ada,Bo,Cy
console.log(`${queue.shift()}`); // Ada — the front item leaves
console.log(queue.join(",")); // Bo,Cy
```

> **Common pitfall — front operations cost more.** Adding or removing at the front shifts every other box one position. On a huge row that is noticeably slower than working at the back. If you mostly need front-to-back processing, consider a queue structure from the collections library instead (see [Choosing a container](/language/05-values-and-objects/objects/01-object-literals)).

## Inserting and removing in the middle: `splice(start, deleteCount, ...items)`

`splice` is the versatile tool: at position `start`, remove `deleteCount` boxes, then insert the given items there. It **returns a new array holding the removed items**, so you can see exactly what came out. A negative `start` counts back from the end.

```ts
import console from "std/console";

const row = [10, 20, 30, 40];
const removed = row.splice(1, 2, 99); // from index 1, remove 2, insert 99
console.log(removed.join(",")); // 20,30 — what was taken out
console.log(row.join(",")); // 10,99,40 — the row itself, changed
const tail = row.splice(-1, 1); // negative start: the last box
console.log(tail.join(",")); // 40
console.log(row.join(",")); // 10,99
```

Edge behaviour, all verified in the runtime:

- A `deleteCount` larger than what remains just removes what is there.
- A negative `deleteCount` counts as `0` (nothing removed).
- Omitting the extra items turns `splice` into a pure removal; asking to delete `0` turns it into a pure insertion.

## Setting every box in a range: `fill(value, start?, end?)`

`fill` writes one value into every box from `start` up to (but not including) `end`, and returns the row itself. Negative positions count from the end. It never changes the length.

```ts
import console from "std/console";

const marks = [1, 2, 3, 4];
console.log(marks.fill(9, 1, 3).join(",")); // 1,9,9,4 — boxes 1 and 2 rewritten
console.log(marks.fill(0, -2).join(",")); // 1,9,0,0 — last two boxes
const blank = new Array(3).fill("x"); // the classic use: give Array(n) real contents
console.log(blank.join(",")); // x,x,x
```

> **Common pitfall — `fill` shares object values.** `fill` writes the *same* value into each box. For numbers and text that is harmless. For an object or array value, every box ends up pointing at the *same* object — editing it through one box changes it through all of them. Fill with primitives freely; for objects, build each one separately (for example with `map`, next-but-one lesson).

## Copying a slice onto another place: `copyWithin(target, start, end?)`

`copyWithin` copies the boxes from `[start, end)` onto the boxes beginning at `target`, in place, and returns the row. The length never changes, and overlapping copies behave as if the source were snapshotted first — the copy you see is the row as it was *before* the operation.

```ts
import console from "std/console";

const a = [1, 2, 3, 4, 5];
a.copyWithin(1, 3); // copy boxes 3..end onto box 1
console.log(a.join(",")); // 1,4,5,4,5
const b = [1, 2, 3, 4, 5];
b.copyWithin(0, 3, 5); // copy boxes 3 and 4 onto boxes 0 and 1
console.log(b.join(",")); // 4,5,3,4,5
```

## One combined example

```ts
import console from "std/console";

const work: string[] = [];
work.push("email");
work.push("report", "call");
console.log(work.join(",")); // email,report,call
console.log(`${work.pop()}`); // call
console.log(`${work.shift()}`); // email
work.unshift("plan");
console.log(work.join(",")); // plan,report
const cut = work.splice(1, 1, "review", "send");
console.log(cut.join(",")); // report
console.log(work.join(",")); // plan,review,send
work.fill("done", 2);
console.log(work.join(",")); // plan,review,done
```

## How it works underneath

- `push` appends to the growable list; when the list runs out of spare capacity it grows, which is an internal detail you never observe except as speed.
- `pop` and `shift` return an **optional** result in the runtime: a value, or the empty option, which CP3 surfaces to you as `undefined`. That is why the return type is `T | undefined` — always. Writing `const x: f64 = row.pop()` fails to compile; you must handle the `undefined` possibility (see [Narrowing](/language/07-control-flow/conditions/01-if-else-if-and-else)).
- `splice` and `copyWithin` work with *relative* indexes: a negative position counts back from the end (`-1` is the last box), and positions are clamped into range rather than raising an error.

## Recap

1. `push`/`unshift` return the new length; `pop`/`shift` return the removed item, or `undefined` when the row is empty.
2. `splice(start, deleteCount, ...items)` removes and inserts in the middle and returns what it removed.
3. `fill(value, start?, end?)` rewrites a range in place; `copyWithin` copies a range onto another range. Neither changes the length.
4. Every method in this lesson changes the original row — including when called on a `const` name, because `const` protects the name, not the boxes.

Next lesson: [Searching Arrays](/language/05-values-and-objects/arrays/04-searching-arrays) — finding out whether an item is present, where it sits, and asking every box a yes/no question.
