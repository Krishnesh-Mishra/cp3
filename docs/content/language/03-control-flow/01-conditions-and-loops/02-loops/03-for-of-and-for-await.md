---
title: "`for...of` and `for await`"
---
`for...of` is supported for the iterable shapes implemented by the front end: **arrays** (`T[]`, element by element) and **strings** (whole UTF-8 code points, not bytes). Anything else — a `Map`, a `Set`, a typed array, a custom class — is rejected with a type error. To iterate a collection, walk `values()`/`keys()`/`entries()` (they return arrays) or spread it into an array: `[...map]`, then `for...of`. A narrowed binding iterates correctly at sites such as `for (const x of narrowed) { x.length }`.

### `for await`

Prefixing the loop with `await` binds the awaited value instead of the raw element: a promise-typed element resolves to its value (a promise of nothing resolves to `undefined`), anything else is its own value. `for await` is legal only inside an `async` function or at the top level:

```ts
async function main(): Promise<undefined> {
  const lines: Promise<string>[] = [fetchLine()];
  for await (const line of lines) {
    console.log(line); // line is a string, with promises resolved
  }
}
```

This is not an async-iterator protocol; it is the ordinary `for...of` shape with the bound value awaited.
