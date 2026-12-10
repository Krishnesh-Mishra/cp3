---
title: "Functions, classes, and this"
---
The spelling is largely the same as TS. Two differences affect class-based code during a port.

| JS / TS | CP3 |
| --- | --- |
| Arrow functions, closures over locals | Same spelling; closures capture and mutate enclosing locals |
| `class`, `extends`, `implements`, `this.field` | Same spelling and shape |
| Extract a method: `const f = obj.m; f()` | Works and **keeps the receiver**: `f()` still reads `obj` |
| Patch methods onto objects/prototypes at runtime | No prototype chain exists; define the method in a `class` body instead |
| `Object.getPrototypeOf(o)` | Always `null` |
| `Object.setPrototypeOf(o, proto)` | Rejected unless `proto` is `null` |

CP3 objects are plain static shapes: the fields are known at compile time, so there is no runtime prototype to patch or walk. If JS code adds methods at runtime, move that behavior into a class body or an interface.

```ts
import console from "std/console";

class Counter {
  n: number = 10;
  read(): number { return this.n; }
}

const c = new Counter();
const f = c.read;
console.log(f()); // 10 - CP3 keeps the receiver when a method is detached
```

Notes:

- `private` fields/methods and `#`-style private fields both appear in the test suite; retain the TS spelling already in use.
- Rest parameters replace `arguments` (previous page).
- A no-return function/method is annotated `: undefined`, not `: void`.

**Next:** [Numeric modes](./05-numeric-modes.md).
