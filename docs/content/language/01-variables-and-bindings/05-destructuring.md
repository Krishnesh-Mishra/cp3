---
title: Destructuring declarations
---
## What this lesson covers

**Destructuring** unpacks one value into several names in a single declaration: positions out of a list, fields out of an object, the rest into a leftover bundle. This lesson teaches array patterns, object patterns, renaming, defaults, rest (`...`), holes, computed literal keys, parameter patterns, and the assignment form (`[p, q] = [q, p];` for swaps). Destructuring is a readability feature, not a checking shortcut: every extracted name is type-checked against the source shape.

## The words in plain language

- A **pattern** is the shape written on the left of `=`: `[x, y]` or `{ name, age }`. It describes *where each new name's value comes from*.
- An **array pattern** takes values by **position**: the first name gets element 0, the second element 1, and so on.
- An **object pattern** takes values by **field name**: `{ name }` reads the source's `name` field.
- A **hole** is an empty slot in an array pattern (`[red, , blue]`): that position is skipped, deliberately.
- A **rest binding** (`...rest`) collects everything the pattern did not name: remaining positions for arrays, remaining fields for objects.
- A **default** in a pattern (`age = 18`) supplies a value when the extracted position/field is absent (`undefined`).
- **Renaming** (`name: displayName`) reads field `name` into a local called `displayName`. The source is never renamed or mutated by a pattern.

## The core pattern, combined

```ts
import console from "std/console";

const point: [number, number] = [12, 8];
const [x, y] = point;

const user = { name: "Ada", age: 36 };
const { name, age } = user;
const { name: displayName } = user;

const rgb: [number, number, number] = [30, 80, 120];
const [red, , blue] = rgb;
const [head, ...tail] = rgb;

console.log(`${x} ${y} ${name} ${displayName}`);
console.log(`${red} ${blue} ${head} ${tail.length} ${tail[1]}`);
```

Expected output:

```text
12 8 Ada Ada
30 120 30 2 80
```

The parts, in order:

1. `[x, y]` from a **tuple** `[number, number]`: positions have distinct kinds, so both names are `number`. From a general array (`number[]`) every extracted name shares the one element kind.
2. `{ name, age }` binds fields by name — shorthand for "read field `name`, call the local `name`".
3. `{ name: displayName }` separates the source field (`name`) from the local name (`displayName`).
4. `[red, , blue]` skips position 1 with a hole; `[head, ...tail]` puts the remaining positions (`80`, `120`) into a new tuple-typed `tail`.

Over a general array the same shapes apply, with the source's single element kind: `const [first, ...rest] = [1, 2, 3];` gives `first` the element kind and `rest` a list of it, `rest.length` value `2`.

## Defaults: absent positions and fields

```ts
import console from "std/console";

let fromShort: [number] = [1];
let [a, b = 2] = fromShort;

interface Person {
  name: string;
  age?: number;
}
let person: Person = { name: "Ada" };
let { name: n, age: a2 = 18 } = person;

console.log(`${a} ${b} ${n} ${a2}`);
```

Expected output:

```text
1 2 Ada 18
```

A default applies when the extracted value is absent. It also rescues the extreme case: `const [x = 7] = [];` binds `x` to `7` even though the source list is empty (the compiler uses the pattern's defaults to type the empty literal). When the position *is* present, the default is ignored: `[b = 7]` over `[5]` binds `5`.

For an *optional* source field with no default, the extracted local keeps the optional kind: from the `Person` above, `const { age } = person;` makes `age: number | undefined`, and it must be narrowed or defaulted before arithmetic (see [Type narrowing](./02-types/02-inference-and-unions/03-type-narrowing.md)).

## Rest, in both shapes

```ts
import console from "std/console";

const person = { name: "Ada", age: 36, city: "London" };
const { age, ...profile } = person;

const rgb: [number, number, number] = [30, 80, 120];
const [first, ...rest] = rgb;

console.log(`${age} ${profile.name} ${profile.city}`);
console.log(`${first} ${rest.length} ${rest[0]} ${rest[1]}`);
```

Expected output:

```text
36 Ada London
30 2 80 120
```

Object rest (`...profile`) is a *new* object-shaped value holding the fields the pattern did not name, with a shape derived from the source — writing to `profile` does not write back into `person`. Array/tuple rest keeps positional kinds where the source is a tuple: over `[7]` with `[only, ...none]`, `none` collects nothing (`none.length` is `0`).

## Patterns as parameters

Patterns may appear in parameter lists, where the annotation types the incoming value:

```ts
interface Person {
  name: string;
  age?: number;
}

function show({ name, ...rest }: Person): undefined {
  console.log(name);
  console.log(`${rest.age ?? 0}`);
}

function showPlain({ name, age }: { name: string, age: number }): string {
  return name + age.toString();
}

show({ name: "Ada", age: 36 });
console.log(showPlain({ name: "Ada", age: 36 }));
```

Expected output:

```text
Ada
36
Ada36
```

An annotation is what gives the pattern a known source shape; without one the extracted names have nothing to check against, as with an untyped ordinary parameter. Even the combined form — a rest parameter whose single argument is itself a pattern (`function f(...[a, b]: number[])`) — is accepted and tested; reach for it only when the call shape really is "one list argument, unpacked".

## The assignment form: swaps without a temporary type dance

Patterns are not only for declarations. Writing a pattern on the *left* of `=` against existing bindings reassigns them (object patterns need parentheses so the line is not read as a block):

```ts
import console from "std/console";

let p = 11;
let q = 22;
[p, q] = [q, p];

let name = "Ada";
let age = 36;
({ name, age } = { name: "Grace", age: 45 });

console.log(`${p} ${q} ${name} ${age}`);
```

Expected output:

```text
22 11 Grace 45
```

The keyword rules travel with the bindings: pattern assignment into `const` names is a const-reassignment error, exactly as with plain assignment.

## Computed literal keys

When the field name is a fixed literal, it may be written computed:

```ts
const record = { x: 7 };
const { ["x"]: value } = record;
```

`value` is `7`. The key must be a compile-time literal — a variable key (`let key = "x"; let { [key]: value } = record;`) is rejected (`CP3401`: computed destructuring keys must be literals). Use the ordinary named form whenever the key is statically known.

## The no-initializer corner (read carefully)

A destructuring declaration is normally required to have a source value, and inside a function that requirement is enforced: `let { a, b };` is error `CP3507` ("a destructuring declaration needs an initializer"). At *module top level*, one tested form slips through the other way: `let [a, b];` binds both names to `undefined` and prints `undefined`. The two behaviours are context-dependent, neither is a pattern to rely on: **always give a destructuring declaration an initializer.** The top-level accident exists in the suite as documentation of current lowering, not as an idiom to copy.

## Errors the checker catches

| Mistake | Diagnostic | Page/behaviour |
| --- | --- | --- |
| Requesting a field the shape does not have (`let { z } = { x: 1 };`) | `CP3305` (member not found) | Compile error naming the missing field |
| Array pattern over text (`let [first] = "hi";`) | `CP3401` | Array patterns need an array or tuple source; strings are not array sources |
| Variable computed key | `CP3401` | Only literal computed keys |

## Destructuring versus direct access — choosing

| Form | Good fit |
| --- | --- |
| `const { id } = item;` | A few named fields used repeatedly nearby |
| `item.id` | Keeping the origin of the value visible and obvious |
| `const [head, ...tail] = tuple;` | Position and tuple shape are the point of the operation |
| `item[key]` | Only where the key is dynamic at run time *and* the kind supports indexed access (a fixed shape will reject new keys) |

## Mutability of the extracted names

The pattern does not choose mutability; the keyword does: `const { name } = user;` makes `name` a non-reassignable binding, `let { age } = user;` allows reassignment. And as everywhere else, a `const` extracted list/object can still have its *contents* mutated — see [Mutability](./03-mutability.md).

## Recap

- Array patterns take positions (holes skip, `...rest` collects the tail); object patterns take fields (rename with `field: local`, `...rest` collects the leftovers).
- Defaults fill absent positions/fields; optional fields without defaults stay `number | undefined`-style unions.
- Parameter patterns need an annotation to type the source; assignment patterns swap existing bindings.
- Missing fields, string sources, and variable computed keys are compile errors — and destructuring declarations should always have an initializer (function-local omission is `CP3507`).

Next chapter: [Functions](../02-functions/01-functions-and-closures/index.md).
