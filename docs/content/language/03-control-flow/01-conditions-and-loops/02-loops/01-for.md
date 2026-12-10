---
title: "Counted `for`"
---
```ts
for (let index = 0; index < 10; index = index + 1) {
  console.log(index);
}
```

The initializer, condition, and update run in that order. The condition must be boolean (`CP3809`). `let` loop bindings are scoped to the loop, and a fresh one is created per iteration — a closure created inside the loop body captures that iteration's binding. Do not enumerate an ordinary object with JavaScript's `for...in` over plain objects: CP3 rejects that pattern (`CP3805`). Use a typed array, a `Map`, or a supported collection operation instead.
