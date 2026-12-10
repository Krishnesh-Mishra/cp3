---
title: Parameters in depth
---
## What this lesson covers

Parameters are where a function contract meets its callers, and CP3 provides four shaping tools: **optional** parameters (`?`), **defaults** (`=`), a **rest** parameter (`...`), and **spread** calls (`f(...args)`) — plus `ref` parameters and overloads. This lesson teaches each tool with running output, the exact difference between `?` and `=`, and when each choice is the honest one.

## The words in plain language

- An **optional parameter** (`name?: string`) may be omitted at the call. When omitted, the parameter holds `undefined` inside the body. Passing `null` instead is a type error — `null` is a different nothing.
- A **default value** (`name: string = "World"`) is used when the argument is omitted **or passed as `undefined`**. Inside the body, that parameter is never `undefined` from omission.
- A **rest parameter** (`...nums: number[]`) collects every remaining argument into one list. It must be the last parameter. Callers may pass any number of trailing arguments, including none.
- A **spread call** (`sum(...args)`) unpacks a list's elements as individual arguments, in order.
- A **`ref` parameter** (`ref x: number`) binds the parameter directly to the caller's variable, so assignments inside the function change the caller's variable. This is the one parameter kind that aliases a caller's binding.
- An **overload set** is several declarations of one function name with different signatures; the call picks the matching one.

## Optional (`?`) versus default (`=`): the exact difference

```ts
import console from "std/console";

function greetOpt(name?: string): string {
  return name ?? "anon";
}

function greetDef(name: string = "World"): string {
  return "Hi " + name;
}

function showOpt(a?: number): undefined {
  console.log(a);
}

console.log(greetOpt());
console.log(greetDef());
console.log(greetDef(undefined));
showOpt();
```

Expected output:

```text
anon
Hi World
Hi World
undefined
```

- `greetOpt()` omits `name`; inside, `name` is `undefined`, and the `??` fallback supplies `"anon"`. The *caller* contract (`?`) and the *body* handling (`??`) are separate decisions — `?` alone does not manufacture a value.
- `greetDef()` and `greetDef(undefined)` both use the default `"World"`: omission and explicit `undefined` are the same case for a defaulted parameter.
- `showOpt()` prints the raw `undefined`, proving an optional parameter left alone really is absent inside.

Defaults may also lead the parameter list: `function f(a: number = 1, b: number = 2): number` called as `f()` yields `12` (1×10+2) and `f(3)` yields `32` — each omitted *trailing-or-present* parameter takes its default per position. Keep required parameters before defaulted ones in the common case; the checker accepts leading defaults, and callers handle them positionally.

## Rest parameters and spread calls

```ts
import console from "std/console";

function sum(...nums: number[]): number {
  let t = 0;
  for (let n of nums) {
    t = t + n;
  }
  return t;
}

function firstPlus(a: number, ...rest: number[]): string {
  return `${a}:${rest.length}:${rest[0]}`;
}

let args = [1, 2, 3];
console.log(`${sum(1, 2, 3, 4)}`);
console.log(`${sum()}`);
console.log(`${sum(...args)}`);
console.log(firstPlus(1, 2, 3));
```

Expected output:

```text
10
0
6
1:2:2
```

1. `...nums: number[]` collects *all* arguments into the list `nums`. Zero arguments give an empty list (`sum()` is `0`), never an error.
2. After fixed parameters, rest collects only the trailing ones: `firstPlus(1, 2, 3)` binds `a` to `1` and `rest` to `[2, 3]`.
3. `sum(...args)` spreads the list `[1, 2, 3]` into three arguments. Spread also works into fixed parameters (`f(...args)` where `f` takes two numbers) and into another rest parameter.

Rest parameters may also be unannotated in the permissive style (`function countAll(...items): number` counts whatever arrives) — same warning as unannotated parameters generally: kind checking at that boundary is given up. Prefer the annotated element kind.

## Destructured parameters (pointer)

A parameter may be a pattern instead of a name: `function show({ name, age }: Person): undefined { ... }` unpacks the incoming object immediately, and `function f(...[a, b]: number[])` combines rest with an array pattern. The patterns themselves (rename, defaults, rest fields) are taught in [Destructuring](../../01-variables-and-bindings/05-destructuring.md); the parameter-position rules are what that lesson states: annotate the source kind so the checker can type each extracted name.

## `ref` parameters

```ts
import console from "std/console";

function addTen(ref x: number): undefined {
  x = x + 10;
}

let a = 5;
addTen(a);
console.log(`${a}`);
```

Expected output:

```text
15
```

`ref x` makes `x` an alias for the caller's variable `a`: the assignment inside writes through to `a`. Passing a value of the wrong kind (`addTen("s")`) is a type mismatch error, and the argument must be a variable (a binding), not a computed expression — there is nothing to write back to otherwise. Reach for `ref` only when the function's whole job is "update this one variable in place" (swap helpers, out-parameters); returning the new value is clearer in almost every other case, and reader-visible.

## Overloads

```ts
import console from "std/console";

function f(a: number): string { return "one"; }
function f(a: number, b: number): string { return "two"; }
function g(a: number): string { return "num"; }
function g(a: string): string { return "str"; }

console.log(f(1));
console.log(f(1, 2));
console.log(g(1));
console.log(g("x"));
```

Expected output:

```text
one
two
num
str
```

Same name, different signatures: calls resolve by argument count and kinds. A call matching no overload is an error (`CP3416`, no matching overload — e.g. `f(true)` above with neither candidate accepting a boolean). An *identical* signature declared twice is instead a duplicate-declaration error: overloads must differ. Prefer one function with optional/defaulted parameters when the variants differ only by omission; reserve overloads for different argument shapes (the numeric-width story in the [Native types chapter](../../07-native-types/00-overview.md) is the canonical case).

## Common pitfalls

- **Confusing `?` with `=`.** `?` permits omission and leaves `undefined` inside; `=` supplies a value for omission *and* explicit `undefined`. Choose by what the body should observe.
- **Passing `null` to an optional parameter.** Kinds: optional means `T | undefined`. `null` needs `| null` in the kind.
- **Putting parameters after a rest parameter.** Rest collects the tail; it is last by definition.
- **Rebuilding `arguments` by hand.** There is no `arguments` object in CP3 (`CP3804` banned) — that is precisely what rest parameters replace.
- **Using `ref` where a return value would be clearer.** Aliasing a caller's variable is invisible at the call site unless the declaration is known.

## Recap

- `?` = may be omitted, arrives as `undefined`. `=` = omitted-or-`undefined` uses the default. They compose the caller contract and the body value separately.
- `...rest: T[]` collects the tail (possibly empty); `f(...args)` spreads a list into arguments.
- `ref` parameters alias a caller's binding — powerful; use them only where aliasing is the point.
- Overloads resolve by count and kinds; identical signatures duplicate-error, unmatched calls are `CP3416`.

Next lesson: [Arrow functions and function values](./03-arrow-functions.md).
