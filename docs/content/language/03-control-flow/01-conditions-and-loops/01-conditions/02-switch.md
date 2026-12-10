---
title: "`switch`"
---
```ts
switch (mode) {
  case "safe":
    mode = "fast";
    break;
  case "fast":
    console.log("fast mode");
    break;
  default:
    console.log("unknown mode");
}
```

The discriminant is evaluated once; each `case` expression is checked against it. A clause with no statements falls through into the next clause (JavaScript fall-through). Use `break` to stop at the end of a clause. Each clause runs in its own lexical scope, so a `let` declared in one clause is not visible in another. A `switch` with a `default` whose remaining clauses all terminate every path counts as a terminating statement for return-path checking.
