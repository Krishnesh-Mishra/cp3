---
title: "Break, `continue`, and labels"
---
CP3 supports the labeled `break`/`continue` forms accepted by the parser and semantic checker:

```ts
outer:
for (let i = 0; i < 3; i++) {
  for (let j = 0; j < 3; j++) {
    if (i === 1 && j === 1) break outer;
  }
}
```

A label must identify a valid enclosing statement. A label on a `block` may only be broken out of — `continue` to a block label is rejected with `CP3508` ("does not denote an iteration statement") — and an unresolved label is `CP3306`. A `break` or `continue` outside a loop is `CP3502`/`CP3503`.
