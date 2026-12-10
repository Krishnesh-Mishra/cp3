---
title: "Nullable and union types"
---
Use `|` to describe a value that may have more than one supported type:

```ts
let id: number | undefined = undefined;
let response: string | null = null;
```

Optional parameters use `?` after the parameter name. A missing optional argument is represented by `undefined`, not by an arbitrary default value:

```ts
function greet(name?: string): string {
  return name ?? "guest";
}
```

Optional chaining and nullish coalescing are available for supported nullable receivers:

```ts
const length = maybeText?.length ?? 0;
```

`??` handles nullish values (`null` and `undefined`); it does not replace every false-like value as `||` does. Chains such as `a ?? b ?? 42` are accepted. Loose `==` against a `null`/`undefined` literal matches only the same flavor (`null == undefined` is `false`), and the compiler flags the pattern with a warning (`CP3520`); use `===` for a literal check.
