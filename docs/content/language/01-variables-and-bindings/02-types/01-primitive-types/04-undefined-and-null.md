---
title: "`undefined` and `null`"
---
## What this lesson covers

CP3 has *two* different "nothing" values, and keeping them apart matters. This lesson explains what each one means, when a program should use which, and how functions that produce no useful answer are spelled.

## The words in plain language

- **`undefined`** means *no value (yet)*. It is what a `let x;` binding starts with, what an omitted optional function argument arrives as, and what a function that returns nothing produces. Think: "the box is still empty because nothing was put in."
- **`null`** means *deliberately empty*. The program looked at the situation and chose: "there is no value here." Think: "the box was emptied on purpose, and the label says so."
- A **union** such as `number | undefined` means "a number, or the absent value". The two nothings never substitute for each other: `number | undefined` refuses `null`, and `number | null` refuses `undefined`. Writing the union that matches the API is how the compiler learns the intent.
- `??` is the **nullish fallback operator**: `value ?? fallback` yields `fallback` when `value` is `null` *or* `undefined`, and `value` otherwise. It ignores every other falsy value (`0`, `""`, `false` pass through untouched) — unlike `||`, which falls back for all falsy values.

## The core pattern

```ts
import console from "std/console";

let absent: number | undefined = undefined;
let cleared: string | null = null;

let maybe: number | null = null;
let withFallback = maybe ?? 0;

console.log(`${absent} ${cleared}`);
console.log(`${withFallback}`);
console.log(`${absent === undefined} ${cleared === null}`);
```

Expected output:

```text
undefined null
0
true true
```

Notes:

1. `let a: undefined = undefined;` and `let a: null = null;` are both legal — each nothing is its own kind and may be named as an annotation.
2. `absent === undefined` is `true`, `cleared === null` is `true`. Strict equality (`===`) compares kind and value together.
3. Loose equality (`==`) against a nullish literal only ever matches the *same* flavour in CP3: `null == undefined` is `false` (it prints `false`), and the compiler warns about the pattern (`CP3520`) because JavaScript programmers expect the opposite. Prefer `===` for literal checks. The [union lesson](../02-inference-and-unions/02-nullable-and-union-types.md) returns to this.

## Optional parameters produce `undefined`

A parameter marked with `?` may be omitted by the caller. Inside the function it arrives as `undefined` when omitted — never as `null`:

```ts
import console from "std/console";

function greet(name?: string): string {
  return name ?? "guest";
}

console.log(greet());
console.log(greet("Bob"));
```

Expected output:

```text
guest
Bob
```

Passing `null` to that parameter is a type mismatch error: the parameter's kind is `string | undefined`, which does not include `null`. Optional parameters in full — including defaults with `=` — are taught in [Functions](../../../02-functions/01-functions-and-closures/02-parameters.md). (The two mechanisms differ: `?` means "may be omitted, arrives as `undefined`"; `= value` means "omitted *or passed `undefined`* uses this default".)

## "Produces nothing" is spelled `undefined`, never `void`

A function whose whole job is an effect (printing, saving, notifying) and which hands back nothing useful is annotated with the return kind `undefined`:

```ts
function announce(message: string): undefined {
  console.log(message);
}
```

(The full, runnable form with the import is in the [Functions chapter](../../../02-functions/01-functions-and-closures/01-declaring-and-calling.md).) A bare `return;` is accepted inside such a function. The TypeScript spelling `void` is rejected (`CP3420`) — see [Retired type names](../04-retired-type-names.md). A promise that produces nothing is spelled `Promise<undefined>`.

## Optional chaining, previewed

When a value *might* be absent, `?.` reads a field only if the value is present, and yields `undefined` otherwise:

```ts
const length = maybeText?.length ?? 0;
```

Here `maybeText?.length` is `undefined` when `maybeText` is nullish, and the `?? 0` turns exactly that case into `0`. The full optional-chaining story (including `?.` on calls) is in [Nullable and union types](../02-inference-and-unions/02-nullable-and-union-types.md) and the values chapter.

## Choosing between the two nothings

| Situation | Use |
| --- | --- |
| "Not set yet" — a binding or parameter whose value arrives later or never | `undefined` (usually via a union: `T \| undefined`, or an optional `?` parameter) |
| "Deliberately cleared" — the program actively says *no value here* | `null` (usually via `T \| null`) |
| A function/method that hands back nothing useful | Return kind `undefined` |
| Both flavours can arrive from an API outside the program's control | Union with both: `T \| null \| undefined`; handle each explicitly |

Do not mark a value optional merely to avoid giving it an initial value. Optionality in a type is a statement to every reader (and to the compiler): "this may legitimately be absent here." If the value must exist, give it one — or make the type say it must.

## Common pitfalls

- **Assigning `null` to a `T | undefined` binding** (or vice versa). They are different kinds; pick per the table above.
- **Writing `void` for a no-result function.** Rejected (`CP3420`); write `undefined`.
- **Using `==` to test both nothings at once.** In CP3 `null == undefined` is `false`, with a `CP3520` warning. Test each flavour, or use `??`/guards.
- **Using `||` where `??` is meant.** `0 || 42` is `42` (0 is falsy); `0 ?? 42` is `0`. Fallbacks for *absence* are `??`.

## Recap

- `undefined` = no value (yet); `null` = deliberately empty. Different kinds, never interchangeable.
- Unions name exactly which nothings a value may hold; `??` supplies a fallback for either nothing and nothing else.
- No-result functions return `undefined` (never `void`); omitted optional arguments arrive as `undefined`.

Next lesson: [Inference and annotation](../02-inference-and-unions/01-inference-and-annotation.md).
