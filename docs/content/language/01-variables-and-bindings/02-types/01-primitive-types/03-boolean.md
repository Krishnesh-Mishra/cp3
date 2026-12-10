---
title: "`boolean`"
---
`boolean` contains `true` or `false`. A condition must be `boolean`: numeric conditions are banned JavaScript syntax in both type modes (`if (3)` is a compile error, `CP3809` — write `if (x > 0)`). The `!`, `&&`, and `||` operators keep JavaScript truthiness for their operands, and `if (x)` / `if (!x)` narrow a nullable `x` at the branch. See [Conditions and loops](../../../03-control-flow/01-conditions-and-loops/index.md).

```ts
let connected: boolean = false;
if (connected) {
  // ...
}
```
