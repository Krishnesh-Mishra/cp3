---
title: "Function types and aliases"
---
Function types describe parameter types and a result type. They can appear in an interface or object shape:

```ts
interface Formatter {
  format(value: number): string;
}
```

Named type aliases, including generic aliases and tuple forms, name a type expression without creating a runtime wrapper:

```ts
type UserId = number;
type MaybeName = string | undefined;
type Pair<T> = [T, T];
```

## Function types

A function signature describes parameters and the result. Parameters and return values are checked at call sites and return statements. Optional parameters, rest parameters, generics, and async functions each have additional rules; use [Functions and closures](../../../02-functions/01-functions-and-closures.md) for those details.

A function value can be passed or stored where its function type is accepted. Closures can capture surrounding bindings; that affects lifetime, not the source-level rules for rebinding a captured name.

## Type aliases and generic aliases

A type alias names an existing type expression. It does not create a new runtime object or nominally distinct wrapper type:

```ts
type UserId = number;
type MaybeText = string | undefined;
```

Generic aliases can express reusable shapes where supported. Type parameters accept `extends` constraints and `=` defaults:

```ts
type Pair<T> = [T, T];
type WithDefault<T = number> = { value: T };
function identity<T extends { id: number }>(value: T): T { return value; }
```

The compiler checks substitutions at use sites (`CP3412` on a violated constraint), and fills missing type arguments from their declared defaults. See [Generics](../../../05-generics/01-generics.md) for the type-level queries the language supports on closed shapes (`typeof` in type position, `keyof`, `T[K]`, `as const`, and the built-in utility types).
