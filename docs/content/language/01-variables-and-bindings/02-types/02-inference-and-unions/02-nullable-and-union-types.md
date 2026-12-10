---
title: "Nullable and union types"
---
## What this lesson covers

A **union** type says a value may be *one of several kinds*: a number or nothing, text or a number, a result or an error. This lesson teaches how to spell unions, the special nullable unions (`T | undefined`, `T | null`), optional parameters, and the two operators built for absent values: optional chaining (`?.`) and the nullish fallback (`??`).

## The words in plain language

- A **union** is written with `|`, pronounced "or": `number | string` means "a number, or a string". At any moment the value holds exactly one of them; the type records the possibilities.
- A **nullable union** is a union containing a nothing value: `number | undefined` ("a number, or not yet") or `string | null` ("text, or deliberately empty"). The two nothings are different kinds (see [undefined and null](../01-primitive-types/04-undefined-and-null.md)); a union includes only the nothings written in it.
- An **optional parameter** is a function parameter marked `?` (`name?: string`). Callers may omit it; inside the function it arrives as `undefined` when omitted.
- **Optional chaining** `?.` reads through a possibly-absent value safely: `maybeText?.length` is `undefined` when `maybeText` is nullish, and the length when it is present. No crash, no field access on nothing.
- The **nullish fallback** `??` supplies a substitute exactly when the left side is `null` or `undefined` — and for no other values. Chains such as `a ?? b ?? 42` are accepted and read left to right.

## The core pattern

```ts
import console from "std/console";

let id: number | undefined = undefined;
let response: string | null = null;
let both: number | string = "text";

console.log(`${id} ${response} ${both}`);

function greet(name?: string): string {
  return name ?? "guest";
}

console.log(greet());
console.log(greet("Ada"));
```

Expected output:

```text
undefined null text
guest
Ada
```

1. Each binding declares its possibilities once; assignments must stay inside them. `id = null;` would be rejected: `null` is not one of `number | undefined`'s members.
2. `greet()` omits the optional parameter, so `name` is `undefined` inside, and `name ?? "guest"` picks `"guest"`. `greet("Ada")` passes text, which `??` keeps.
3. Passing `null` to `greet` would be a type error — the parameter's kind is `string | undefined`, and `null` is a different nothing. (Optional parameters *and* defaults are covered in depth in [Functions](../../../02-functions/01-functions-and-closures/02-parameters.md).)

## Fallbacks and chains, compared

```ts
import console from "std/console";

let maybeText: string | null = null;
let length = maybeText?.length ?? 0;
let plain = maybeText ?? "fallback";

console.log(`${length}`);
console.log(plain);
```

Expected output:

```text
0
fallback
```

- `maybeText?.length` — the `?.` notices `maybeText` is `null` and yields `undefined` without touching `.length` on nothing.
- `?? 0` — the fallback adopts `0` for that `undefined`. Note `??` reacts to absence only: a present `0` or `""` would pass through untouched, where `||` would have replaced them.

Choose `??` when the fallback means "if there is no value". Choose `||` only where "if there is no *truthy* value" is truly meant (`0`, `""`, `false` included). A habitual `||` replaces `0` unexpectedly; `??` states exactly the absence case.

## The loose-equality warning (CP3520)

JavaScript programmers often write `x == null` to mean "x is either nothing". In CP3 that pattern still works as a *warning*, not as equality: loose `==` against a nullish literal matches only the same flavour, so `null == undefined` evaluates to `false`, and the compiler flags the comparison with warning `CP3520`. Write the intended flavour instead:

```ts
if (value === undefined) { /* not set yet */ }
if (value === null) { /* deliberately empty */ }
```

## Operating on a union directly

A union value cannot be used as if it were one of its members until a check proves which member it currently is. That proof process is **narrowing** — the next lesson teaches every supported guard (`typeof`, `=== undefined`, truthiness, assignment, and more). Until then, remember the shape: declare the union → prove the case with a guard → use the narrowed kind inside that branch.

One more spelling worth knowing here: in a `"native"` package a nullable union over a native numeric kind (`u32 | undefined`, `i64 | null`) is supported and backed by an optional value — but a union with *two* non-nullish native alternatives (`i64 | u32`) is rejected, because there is no defined conversion between the widths. The [Native limitations page](../../../07-native-types/04-limitations.md) explains the rule and the `parseTo` fix.

## Common pitfalls

- **Including an unintended nothing.** `number | undefined` does not accept `null`, however reasonable that may seem. Write the union that matches the API contract.
- **Using `||` for absence fallbacks.** `0 || 42` is `42`; `0 ?? 42` is `0`. Absence is `??`.
- **Testing both nothings with one loose `==`.** CP3 matches flavours separately (`CP3520` warns). Use `===` per flavour.
- **Omitting a required argument because the parameter is nullable.** Nullable (`T | undefined` *required*) and optional (`name?: T`, *omittable*) are different contracts; only the `?` form may be left out.

## Recap

- `A | B` means "one of these kinds, I do not yet know which".
- Nullable unions add exactly the nothings written in them; the two nothings never substitute for each other.
- `?.` reads through a maybe-absent value to `undefined`; `??` replaces absence (only absence) with a fallback.
- Optional parameters (`?`) arrive as `undefined` when omitted; `null` is never silently accepted for them.

Next lesson: [Type narrowing](./03-type-narrowing.md).
