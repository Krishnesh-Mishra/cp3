---
title: "`if`/`else` and narrowing"
---
## `if` and `else`

```ts
import console from "std/console";

if (count > 0) {
  console.log("items available");
} else {
  console.log("empty");
}
```

A condition must be a `boolean` (or `bool` in a native package). Numeric conditions are banned JavaScript syntax in **both** type modes: `if (3)` is a compile error (`CP3809`) — write `if (x > 0)` instead. The `!`, `&&`, and `||` operators keep JavaScript truthiness for their operands; it is only the condition position of `if`/`while`/`do-while`/`for`/the ternary test that must be boolean.

A boolean condition is also a narrowing operation: `if (x)` narrows `x` to its `true` subset in the true branch, and `if (!x)` narrows it in the false branch (for a nullable `x`, the true branch reads through the held value).

## Narrowing in branches

A union may be used more precisely after a supported guard establishes which alternative is present. The supported guards include:

- `typeof x === "number"` / `"string"` (and the `!=` forms), including `typeof x === "object"` (which narrows to the object-like members of the union, `null` included);
- `x === undefined` / `x !== undefined` / `x === null` / `x !== null` (and the loose `==` forms, which match only the same flavor);
- `if (x)` / `if (!x)` for a `boolean` value (and, for a nullable `x`, to narrow to the held-value subset);
- assignment narrowing: after `v = 4`, a later read of `v` is `number`;
- member, `this.x`, and nested-chain receivers: `if (node.next !== null) { node.next.value }`;
- `bus.isValidEventName(name)`, which narrows a `string` name to the Events map's declared event keys (see [Global builtins](../../../99-global-builtins.md)).

```ts
function firstPresent(box: { a: number } | undefined): number {
  if (box === undefined) {
    return -1;
  }
  return box.a; // box is { a: number } here
}
```

The two arms of an `if` are merged the way TypeScript merges them: after the `if`, the compiler sees the union of what the arms concluded; an arm that returns, throws, breaks, or continues never reaches the merge point. CP3 does not implement literal-tag discriminated-union narrowing (there is no implicit partition of a union of object shapes on `x.kind === "a"`).
