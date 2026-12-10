---
title: "`while` and `do...while`"
---
## `while`

```ts
import console from "std/console";

let index = 0;
while (index < items.length) {
  process(items[index]);
  index = index + 1;
}
```

A `while` loop reevaluates its condition before each iteration. Make the progress update visible and ensure the loop can terminate. `break` exits the nearest loop; `continue` begins the next iteration. A `while` condition is a narrowing site: `while (node !== undefined)` narrows `node` inside the loop body.

## `do...while`

```ts
let attempts = 0;
do {
  attempts = attempts + 1;
} while (!ready());
```

A `do...while` loop executes its body once before checking the condition, then re-evaluates it after each iteration. `break` exits the loop; `continue` skips to the condition check. Like `if`, the condition must be boolean (`CP3809`).
