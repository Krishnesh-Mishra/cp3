---
title: "Logical Operators: &&, ||, !, and ??"
---
## What this lesson covers

Four operators combine and invert yes/no answers: `&&` (and), `||` (or), `!` (not), and `??` (nullish coalescing — "or else, but only for *absent* values"). Two ideas carry the whole lesson: **short-circuiting** (the right side may never run) and CP3's exact equality rules for `null`/`undefined`.

## The words in plain language

- A **boolean** is a `true`/`false` value.
- An operand is **truthy** if it counts as true in a boolean context, **falsy** if it counts as false. In JavaScript's rules (which CP3 keeps for these operators' *operands*), `false`, `0`, `""`, `null`, `undefined`, and `NaN` are falsy; everything else is truthy.
- A value is **nullish** if it is `null` or `undefined` — the two "absent" flavours.
- To **short-circuit** is to stop evaluating once the answer is already decided.

## `&&` and `||`: combine, with early exit

- `a && b`: if `a` is falsy, the result is decided — `b` is **not evaluated**. Otherwise the result is `b`'s value.
- `a || b`: if `a` is truthy, `b` is **not evaluated**. Otherwise the result is `b`.

The result is the deciding operand's *value*, not necessarily a boolean — which is why `x || "default"` works as a fallback idiom. A common pitfall involving these operators is described below.

```ts
import console from "std/console";

let calls = 0;
function check(): bool {
  calls = calls + 1;
  return true;
}

const a = false && check(); // calls stays 0 — right side never ran
const b = true || check(); // calls stays 0 — decided by the left side
const c = true && check(); // calls becomes 1
console.log(`${calls}`); // 1
console.log(`${a} ${b}`); // false true
```

The guard idiom — "only touch the dangerous right side when the left side is safe" — depends on this:

```ts
import console from "std/console";

function nameLength(v: string | undefined): f64 {
  return v !== undefined && v.length > 3 ? v.length : -1;
}
console.log(`${nameLength("maple")}`); // 5
console.log(`${nameLength(undefined)}`); // -1 — right side skipped, no error
```

## `!`: negation

`!x` is `true` exactly when `x` is falsy:

```ts
import console from "std/console";

console.log(`${!ready}`); // true when ready is false
console.log(`${!!name}`); // booleanise: truthiness of name as a true/false
```

Like `&&`/`||`, `!` accepts any operand and applies JS truthiness. None of the three operators is subject to the condition-position boolean rule — that rule (`CP3809`) applies only where a condition is *required* (`if`, `while`, …). See [Narrowing](/language/07-control-flow/conditions/01-if-else-if-and-else).

## `??`: fallback for absent values only

`a ?? b` returns `a` when `a` is present (not nullish), and `b` when `a` is `null` or `undefined`. Crucially, `??` does **not** fall back for other falsy values: `0`, `""`, and `false` are real answers and are kept. Chains such as `a ?? b ?? 42` are accepted and read left to right.

```ts
import console from "std/console";

const missing: string | undefined = undefined;
console.log(missing ?? "fallback"); // fallback
console.log("" ?? "fallback"); // (empty line) — "" is present, kept
console.log(`${0 ?? 42}`); // 0 — zero is present, kept
console.log(`${false ?? true}`); // false — false is present, kept

let a: f64 | undefined = undefined;
let b: f64 | undefined = undefined;
console.log(`${a ?? b ?? 42}`); // 42 — first present value wins
```

| Expression | Result | Why |
| --- | --- | --- |
| `"" \|\| "fallback"` | `"fallback"` | `||` treats `""` as falsy |
| `"" ?? "fallback"` | `""` | `??` only replaces absent values |
| `0 \|\| 42` | `42` | `0` is falsy |
| `0 ?? 42` | `0` | `0` is present |

> **Common pitfall:** using `||` where `??` is intended. If `0` or `""` are legitimate values in your data, `value || default` silently replaces them. Use `??` for "absent" fallbacks and `||` only when every falsy value really should fall back.

## Equality with `null`/`undefined`: CP3's stricter rule

Loose equality (`==`) against a `null`/`undefined` literal matches **only the same flavour** in CP3: `null == undefined` is `false` — unlike JavaScript, where it is `true`. The compiler also warns on the pattern (`CP3520`): comparing nullish values loosely is flagged. Prefer the strict forms:

```ts
import console from "std/console";

console.log(`${null === undefined}`); // false
console.log(`${null == undefined}`); // false in CP3 (true in JavaScript!) — and CP3520 warns
let v: string | null | undefined = null;
console.log(`${v === null}`); // true — strict checks are the house style
console.log(`${v === undefined}`); // false
```

## One combined example

```ts
import console from "std/console";

const displayName = "" ?? "anon"; // "" — present, kept (the ?? vs || lesson)
const nickname = undefined ?? "ace"; // ace
console.log(displayName === "" && nickname === "ace"); // true
const score: f64 | undefined = undefined;
console.log(`${(score ?? 0) > 0}`); // false — fallback 0 is not > 0
console.log(`${!(score === undefined)}`); // false
```

## How it works underneath

- `&&`/`||` evaluate left-to-right and stop as soon as the outcome is fixed; the untouched side's expressions (including function calls and their side effects) simply do not happen. The type checker accounts for this in guard patterns such as `v !== undefined && v.length`.
- `??` compiles to a nullish test on the left operand only; its result type drops the nullish members from the left when the right side provides the fallback.
- The `CP3520` warning exists because loose nullish comparison is almost always a JavaScript habit being carried over — and in CP3 the semantics underneath it changed.

## Recap

1. `&&`/`||` short-circuit: the right side runs only when the left side has not decided the result.
2. `!` negates by truthiness; `!!x` booleanises.
3. `??` falls back only for `null`/`undefined` — `0`, `""`, `false` survive. Do not confuse it with `||`.
4. `null == undefined` is `false` in CP3 (with warning `CP3520`); use `===`.

Next: the [Loops](/language/07-control-flow/loops/01-the-for-loop) — repeating blocks, starting with the counted `for`.
