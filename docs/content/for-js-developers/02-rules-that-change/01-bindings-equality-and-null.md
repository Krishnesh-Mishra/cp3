---
title: "Bindings, equality, and null"
---
| JS | CP3 | Why |
| --- | --- | --- |
| `var y = 20;` | Same spelling works; prefer `let` / `const` | `var` exists and is hoisted, but scoped bindings are the norm |
| `const a = [1, 2]; a.push(3);` | Legal, same | `const` fixes the binding, not the contents; arrays stay mutable |
| `let b = a; b.push(3);` | `a` changes too | Assignment shares the same array/object, as in JS |
| `x == null` | Warning; `null == undefined` is **false** in CP3 | CP3 matches only the same nullish flavor; use `===` for a literal check |
| `==`, `!=` | Prefer `===`, `!==` | Loose equality does no JS-style coercion matching here |
| `"x" + 1`, `true + 1` | Compile error | `+` is number+number or string+string only; convert explicitly |
| `if (count)` | `if (count > 0)` | A numeric condition is banned (CP3809); the diagnostic says so |
| `arr.pop()` on empty | `undefined` | Returns `T \| undefined`; handle the empty case |

`null` and `undefined` are distinct values with distinct types. Annotate the union in use, for example `string | undefined`, and narrow with `=== undefined` or the `??` fallback (`req.query.get("a") ?? "0"`).

Non-numeric truthiness is JS-like: `""`, `null`, and `undefined` are falsy; `"0"` and `[]` are truthy. Only the numeric-condition shortcut is removed.

```ts
import console from "std/console";

const parts = [1, 2];
parts.push(3);                 // const binding, mutable contents
console.log(parts.length);     // 3
console.log("n=" + String(3)); // n=3 - explicit conversion, no coercion
const first = parts.pop();     // number | undefined
if (first === undefined) {
  console.log("empty");        // not taken here
}
```

**Recap:** prefer `let`/`const`, use `===`, convert explicitly, write boolean tests. **Next:** [Types: any, void, unknown](./02-types-any-void-unknown.md).
