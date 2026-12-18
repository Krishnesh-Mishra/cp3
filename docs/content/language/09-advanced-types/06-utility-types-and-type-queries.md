---
title: "Utility types and type-level queries"
---
## What this lesson covers

This lesson covers the remaining generics features: **built-in utility types** that transform shapes (`Partial`, `Pick`, `Record`, …), **type-level queries** that extract pieces of types (`keyof`, `T[K]`, type-position `typeof`), function/constructor questions (`Parameters`, `ReturnType`, `Awaited`), and `as const`. Every feature here is resolved entirely during semantic analysis — they emit no code and cost nothing at run time.

## The words in plain language

- A **shape** is a known set of named fields (an interface, a class's instance side, a type alias, an exact object literal).
- A **closed shape** has a complete, known member set. `keyof` and friends work only on closed shapes — the compiler never guesses a member list for an open one.
- A **utility type** is a ready-made transformation with a name: given a shape, produce a related shape.
- A **literal type** is a type that is one exact value: `"id"`, not any string.
- **Type position** means "where a type is written" (annotations, aliases) as opposed to **value position** (expressions that run). `typeof` means different things in the two positions — see below.

## The eleven built-in utility types

| Utility | Meaning |
| --- | --- |
| `Partial<T>` | Every field of the shape becomes optional |
| `Required<T>` | Every field of the shape becomes required |
| `Readonly<T>` | Every field becomes read-only (a distinct but mutually assignable type) |
| `Pick<T, K>` | Keeps only the fields named by the literal union `K` |
| `Omit<T, K>` | Drops the fields named by `K` |
| `Record<K, V>` | `Record<string, V>` is `Map<string, V>`; the closed form `Record<"a" \| "b", V>` is the exact object shape with those fields |
| `Parameters<F>` | A tuple of `F`'s parameter types |
| `ReturnType<F>` | `F`'s return type |
| `ConstructorParameters<C>` | A tuple of the constructor's parameter types |
| `InstanceType<C>` | The instance type a constructor produces |
| `Awaited<T>` | Recursively unwraps `Promise<…>`; non-promises pass through |

```ts
import console from "std/console";
import { Map } from "std/collections";

interface Point {
  x: f64;
  y: f64;
}

const p: Partial<Point> = { x: 1 }; // y may be omitted
const move: Pick<Point, "x"> = { x: 3 }; // only x survives
const both: Omit<Point, "x"> = { y: 2 }; // only y survives
const scores: Record<string, f64> = new Map<string, f64>();
console.log(`${p.x} ${move.x} ${both.y}`); // 1 3 2
```

Rules and limits (all checker-verified):

- `Pick`/`Omit` keys must be string (or integral-number) **literal** unions — a bare `string` is rejected. `Record`'s open form requires a string key (`Record<f64, V>` is rejected, with a pointer to `Map`); its closed form accepts literal unions. A *single* literal key is not closed form — it canonicalises to `Map<string, V>`.
- `Partial`/`Required`/`Readonly` over a **tuple** do not add per-element optionality; `Pick`/`Omit` over a tuple or an open shape have no field set to select from.
- A user-declared `Partial` (alias, interface, or class) **shadows** the built-in, exactly like any other type name — the same rule covers all eleven.

## Function and constructor queries

```ts
import console from "std/console";

function connect(host: string, port: f64): undefined {
  console.log(host, port);
}

type ConnectArgs = Parameters<typeof connect>; // [string, f64]
type ConnectResult = ReturnType<typeof connect>; // undefined

class Request {
  url: string;
  retries: f64;

  constructor(url: string, retries: f64) {
    this.url = url;
    this.retries = retries;
  }
}

type RequestArgs = ConstructorParameters<typeof Request>; // [string, f64]
type RequestShape = InstanceType<typeof Request>; // Request (a class named in value position stands for its constructor)

async function fetchLabel(id: f64): Promise<string> {
  return `label-${id}`;
}

type LabelAwaited = Awaited<ReturnType<typeof fetchLabel>>; // string
type DeepAwaited = Awaited<Promise<Promise<f64>>>; // f64 — unwraps recursively
type PassThrough = Awaited<string>; // string — non-promises pass through
```

## `keyof T` and `T[K]`: asking a shape for its names and value kinds

`keyof T` resolves to a union of string literal types naming the exact keys of a closed shape. `T[K]` (an **indexed access type**) resolves to the property type — or a union of property types when `K` is a union. `K` must be a subtype of `keyof T`.

```ts
import console from "std/console";

interface User {
  id: f64;
  name: string;
  active: bool;
}

type UserKey = keyof User; // "id" | "name" | "active"
type UserName = User["name"]; // string
type UserValue = User[keyof User]; // f64 | string | bool

const key: UserKey = "id"; // ok: a real key
console.log(switchKey(key));

function switchKey(k: UserKey): string {
  switch (k) {
    case "id":
      return "identifier";
    case "name":
      return "display name";
    case "active":
      return "on/off";
  }
}
```

> **The closed-shape rule:** `keyof` / `T[K]` resolve only over a statically known, closed shape — an interface, a class, a type alias, or an exact object literal. Over `object`, `unknown`, or a shape with an open index signature they fail with a `CP3620`–`CP3629` diagnostic whose message carries the word *closed*. There is no `any` fallback; the compiler never guesses a member set. An indexed access whose `K` is not a subtype of `keyof T` is likewise a diagnostic, not a fallback type.

## `typeof` in type position

In a type annotation, `typeof value` is a **type query**: it resolves to the inferred type of the expression. In value position, `typeof x` remains the run-time operator producing the exact kind name (`"f64"`, `"i32"`, `"string"`, `"bool"`, …) — position decides, and the two never overlap:

```ts
import console from "std/console";

const config = { host: "localhost", port: 8080 };
type Config = typeof config; // { host: string, port: f64 }

function connect(host: string, port: f64): undefined {
  console.log(host, port);
}
type ConnectFn = typeof connect; // (host: string, port: f64) => undefined

console.log(`${typeof config.port}`); // f64 — value position, unchanged
```

## `as const`: keeping literal types

`expr as const` asserts the **literal type** of an object/array literal: properties keep their exact literal kinds instead of widening to the base primitive, and the shape becomes readonly-like. Without it, `let message = "ok"` infers `string`; with it, the exact literal is preserved. There is no run-time wrapper — the assertion is erased. Combine it with `keyof typeof` to name a literal shape's keys:

```ts
import console from "std/console";

const route = { method: "GET", path: "/health" } as const;
// method is "GET" (not string); path is "/health" (not string)
// route.method = "POST"; // compile error — the shape is readonly-like

type RouteKey = keyof typeof route; // "method" | "path"
const key: RouteKey = "method";
console.log(`${route.method} ${route.path} ${key}`); // GET /health method
```

## One combined example

```ts
import console from "std/console";

interface User {
  id: f64;
  name: string;
  active: bool;
}

type UserDraft = Partial<Omit<User, "id">>; // name/active optional, id gone
const draft: UserDraft = { name: "Ada" };
type IdKind = User["id"]; // f64
console.log(`${draft.name}`); // Ada
```

## Common pitfalls

1. **`keyof`/`T[K]` on open shapes** (`object`, `unknown`, index signatures) → `CP3620`–`CP3629` "closed" diagnostics. There is no fallback.
2. **`Pick`/`Omit`/`Record` with non-literal keys** — bare `string` is rejected where literals are required.
3. **Assuming `Partial<T>` over a tuple** adds optionality — it does not; tuples pass through unchanged.
4. **Forgetting shadowing**: your own `Partial` declaration wins over the built-in.
5. **Confusing the two `typeof`s** — position decides; type-position `typeof` produces a type, value-position produces a string.

## Limits of the type-level toolbox

Everything here is erased before code generation, so these features cannot express run-time behaviour at all — no conditional types, no mapped-type syntax, no higher-kinded types exist to reach for in CP3. The fixed utility set plus `keyof`/`T[K]`/`typeof`/`as const` is the whole type-level toolbox, by design: finite, checkable, and total (every well-formed query either resolves or diagnoses — never guesses).

## Recap

1. Eleven built-ins transform shapes or query signatures; a user declaration shadows any of them.
2. `keyof T` names a closed shape's keys; `T[K]` reads their value kinds; open shapes diagnose (`CP3620`–`CP3629`).
3. Type-position `typeof` queries a value's type; `Parameters`/`ReturnType`/`ConstructorParameters`/`InstanceType`/`Awaited` query signatures and promises.
4. `as const` preserves literal types and makes the shape readonly-like, at zero run-time cost.

Next chapter: [Modules and errors](/language/12-modules-and-imports/01-importing-and-exporting-modules) — splitting programs into files, and handling failure honestly.
