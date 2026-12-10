---
title: "Types: any, void, unknown"
---
CP3 checks types at compile time. Three annotations are prohibited.

| JS / TS | CP3 | Why |
| --- | --- | --- |
| `let x: any` | A concrete type, or `object` for a truly untyped value | `any` is banned; the diagnostic names the replacement |
| `function f(): void` | `function f(): undefined` | `void` is removed as an annotation; `undefined` means "returns nothing" |
| `let x: unknown` | A concrete type, or `object` | `unknown` is also removed as an annotation |
| `obj[key]` with runtime keys | `Map<K, V>` from `std/collections` | Plain-object keys are fixed at compile time; index access on one is an error |
| `Record<string, V>` | `Map<string, V>` | `Record<string, V>` canonicalizes to `Map<string, V>` |
| `for (const k in obj)` | Access fields by name, or iterate a `Map` | `for...in` over a plain object/class instance is banned |
| `delete obj.x` | No equivalent on objects; `map.delete(key)` on a `Map` | A fixed-shape object has no removable fields |
| `arguments` | A rest parameter: `(...nums: number[])` | The `arguments` object is banned |

```ts
import console from "std/console";
import { Map } from "std/collections";

const scores = new Map<string, number>();
scores.set("ada", 3);
console.log(`${scores.get("ada")}`); // 3

function total(...nums: number[]): number {
  let sum = 0;
  for (const n of nums) {
    sum = sum + n;
  }
  return sum;
}
console.log(total(1, 2, 3)); // 6
```

Common pitfalls:

- `scores.get("ada")` is `number | undefined` - a missing key is `undefined`, not an exception.
- Functions that return nothing are annotated `: undefined` (and `async` ones `Promise<undefined>`), never `: void`.
- Inferred types are enforced: reassigning a wrongly typed value is a compile error rather than a runtime error.

**Next:** [Arrays, strings, and sort](./03-arrays-strings-and-sort.md).
