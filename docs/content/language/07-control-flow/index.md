---
title: Control Flow
---
## What this chapter covers

A program that only runs top-to-bottom can do very little. **Control flow** is how a program stops being a straight line: it *chooses* which block to run, and it *repeats* work as many times as the job needs. This chapter gathers both halves — [Conditions](/language/07-control-flow/conditions), which choose a path, and [Loops](/language/07-control-flow/loops), which repeat a block — plus the one condition rule every one of them obeys.

## The words in plain language

- A **condition** is the question inside `if (...)`, `switch (...)`, or a loop test: an expression whose answer selects a path.
- A **branch** (or arm) is one of the paths a condition selects: the block that runs when the answer is yes, or the `else` block when it is no.
- **Narrowing** means: after a check, the compiler knows *more* about a value's kind than it did before. After `if (box === undefined) { return … }`, the compiler knows `box` is *not* `undefined` on the following lines — so `box.a` becomes legal. Narrowing is proof-carrying: the compiler only narrows where a supported guard actually proves something.
- An **iteration** is one pass through a loop body.
- A **label** (`outer:`) is a signpost that lets `break` or `continue` aim at an outer loop from inside nested ones.

```ts
import console from "std/console";

function grade(score: f64): string {
  if (score >= 90) {
    return "A";
  } else if (score >= 75) {
    return "B";
  } else if (score >= 60) {
    return "C";
  }
  return "retry";
}

const scores = [8, 10, 9];
let total = 0;
for (const score of scores) {
  total = total + score;
}

console.log(grade(88));
console.log(`${total}`);
```

Expected output:

```text
B
27
```

## The one rule every condition obeys

A **number** may not be used directly as a condition — `if (3)`, `if (count)` where `count` is a number, is a **compile error** (`CP3809`). Write the comparison out: `if (count > 0)`. The same rule applies to `while`, `do...while`, `for` tests, and the ternary condition; a `void` result there is likewise refused (`CP3415`). Everything else passes by truthiness, JavaScript-style: `bool` conditions, nullable guards such as `if (box)` or `if (box !== undefined)`, and even string, array, and object conditions are accepted and judged by whether a value is present. Note the split: condition *positions* ban numbers, while `!`/`&&`/`||` *operands* keep the older truthiness rules. And every loop pass must make progress toward stopping: a loop whose body changes nothing the test depends on runs forever.

## The map of this chapter

### Conditions

Choosing between paths, `else if` chains, guard clauses that narrow union values, and labelled `switch` cases with fall-through and `default`:

- [if, else if, and else](/language/07-control-flow/conditions/01-if-else-if-and-else)
- [The switch Statement](/language/07-control-flow/conditions/02-the-switch-statement)

### Loops

Repeating a block in the order you will reach for them — counted, condition-driven, item by item, key by key — plus leaving early with labels:

- [The for Loop](/language/07-control-flow/loops/01-the-for-loop)
- [while and do...while Loops](/language/07-control-flow/loops/02-while-and-do-while-loops)
- [for...of and for await Loops](/language/07-control-flow/loops/03-for-of-and-for-await-loops)
- [The for...in Loop](/language/07-control-flow/loops/04-the-for-in-loop)
- [Break, Continue, and Labels](/language/07-control-flow/loops/05-break-continue-and-labels)

## Recap

- Conditions select branches: `if` for forks, `switch` for labelled tables.
- Numbers are banned as bare conditions (`CP3809`); write comparisons. Other kinds pass by truthiness.
- A guard can narrow a union so the following lines may use the value safely.
- Counted `for` when the trip count is known; `while` when it is not; `for...of` for items; `for...in` for keys. `break` leaves now, `continue` starts the next pass, and a label can target an outer loop.

Next lesson: [if, else if, and else](/language/07-control-flow/conditions/01-if-else-if-and-else).
