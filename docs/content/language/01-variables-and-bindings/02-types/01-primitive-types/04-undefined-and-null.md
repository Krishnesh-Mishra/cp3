---
title: "`undefined` and `null`"
---
## `undefined` and `null`

`undefined` represents an absent value, commonly a missing optional argument or an optional result. `null` is a separate explicit null value. CP3 does not merge them into one nullish type; a variable annotated as `string | undefined` does not accept `null`.

Use the union that matches the API contract:

```ts
let absent: number | undefined = undefined;
let explicitlyCleared: string | null = null;
```

Optional parameters use `?` and can be omitted by the caller. In the function body, the parameter can be undefined. `??` provides a default for nullish values, whereas `||` follows boolean/falsey behavior only where the operator and operand types allow it.

```ts
function displayName(name?: string): string {
  return name ?? "guest";
}
```

Do not mark a value optional simply to avoid fixing a missing initialization. Optionality should represent a real state in the program.

## A result with no useful value

Annotate a function that produces no useful value as `undefined`:

```ts
function announce(message: string): undefined {
  console.log(message);
}
```

A bare `return;` is accepted in such a function. A promise that produces no useful value is spelled `Promise<undefined>`. The `void` keyword is not part of the annotation surface; writing it is `CP3420`.
