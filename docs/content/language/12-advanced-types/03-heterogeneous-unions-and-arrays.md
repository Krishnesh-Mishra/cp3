---
title: Heterogeneous Unions and Arrays
---
## What this lesson covers

Most unions in CP3 mix one value kind with an absence (`f64 | undefined`, `string | null`) or stay inside the long-standing value family (`f64 | string`). Those are **homogeneous** in the sense that matters here: one plain payload, no extra bookkeeping. This lesson covers the other case — a union whose alternatives are different scalar kinds or widths (`i32 | string`, `i64 | u32`), and arrays built from such unions. Those are **heterogeneous**: legal, fast enough to use deliberately, but never free, so CP3 makes you say so out loud. You will learn the acknowledgement syntax, the package configuration, the exact `typeof` names that guard these unions, which array literals count as explicitly typed, and how narrowing behaves around assignments (including field assignments), branches, loops, and calls.

## The words in plain language

- A **homogeneous union** holds one payload kind plus at most an absence: `u32 | undefined`, `i64 | null`, a literal union (`"a" | "b"`), or one of the existing value unions (`f64 | string`, `string | bool`). It needs no acknowledgement and stores no tag.
- A **heterogeneous union** has multiple non-nullish alternatives from the native scalar kinds — different widths (`i64 | u32`) or a native kind beside text or truth (`i32 | string`, `u8 | bool`). It is stored as an **inline tagged value**: a tag saying which alternative is present, beside the payload itself. Primitives are not boxed and nothing is allocated per value — but the value is wider than any single alternative, and reading it as one kind costs a tag check.
- An **acknowledgement** is the programmer stating, in writing, "I know this declaration pays that cost." It takes two forms: a directive above one declaration, or a package-wide setting in `package.json`. The two categories — `"heterogeneous-union"` and `"heterogeneous-array"` — are independent: each covers only its own shape.
- A **tagged native-import union** (a tagged C union returned across the interop boundary) is grandfathered: it works with no acknowledgement, exactly as the existing value unions do.

```ts
import console from "std/console";

// @allowPerfCost("heterogeneous-union")
let cell: i32 | string = 7;

console.log(`${typeof cell}`);

cell = "seven";
if (typeof cell === "string") {
  console.log(`${cell.length}`);
}
```

Expected output:

```text
i32
5
```

## Why fast by default

A homogeneous value is a plain payload: no tag word, no branch before use, nothing to check besides the compiler's ordinary kind enforcement. If heterogeneous unions were simply allowed everywhere, every union-like value in every program would quietly grow a tag, and the tax would be invisible — paid by code that never asked for it, in places nobody thought to look.

So CP3 splits the decision. The fast representation is the default and needs no paperwork. The tagged, wider representation is available the moment you ask for it, but the asking is explicit and local: a directive naming the one declaration that contains the union, or a package setting naming the whole package. The cost is never silent, and a reader can find every declaration that pays it by searching for one word.

Acknowledged scalar unions and arrays of them then work normally — assignments, guards, and arithmetic all behave as the narrowed kind promises — with the tag stored inline. No per-value boxing is involved: an `i32` inside the union is still a plain integer payload next to its tag.

## The directive

The directive is a line comment on the line **immediately above** the declaration containing the union — no blank line between, and no other form counts:

```ts
// @allowPerfCost("heterogeneous-union")
let cell: i32 | string = 7;
```

It acknowledges that one declaration. A second declaration containing another heterogeneous union needs its own directive (or the package setting below). Leaving a blank line, trailing the comment at the end of the line, or naming the wrong category does not acknowledge anything: without a valid acknowledgement the declaration is `CP3422` (heterogeneous union) or `CP3423` (heterogeneous array).

Two placement rules cover most real code:

- **Aliases carry their acknowledgement.** Acknowledge the alias once, and every use of the alias is covered:

  ```ts
  // @allowPerfCost("heterogeneous-union")
  type Cell = i32 | string;

  let a: Cell = 1;
  let b: Cell = "two";
  ```

- **Generics are checked where the union is created.** Passing a type parameter through creates nothing new. But an instantiation that itself forms a heterogeneous union creates that union at the use site, so the acknowledgement belongs on the declaration performing the instantiation:

  ```ts
  type Maybe<T> = T | undefined;

  // @allowPerfCost("heterogeneous-union")
  const reading: Maybe<i32 | string> = 3;
  ```

Arrays are separate. An array whose element type is a heterogeneous union needs the `"heterogeneous-array"` acknowledgement on the array's declaration — even when the element union itself was already acknowledged through an alias:

```ts
// @allowPerfCost("heterogeneous-union")
type Cell = i32 | string;

// @allowPerfCost("heterogeneous-array")
const row: Cell[] = [1, "two", 3];
```

The categories are independent in both directions: a union acknowledgement does not cover arrays, and an array acknowledgement does not cover the union.

The `Array<T>` spelling creates the same array representation, not a cheaper one. `Array<i32 | string>` needs the `"heterogeneous-array"` acknowledgement exactly as `(i32 | string)[]` does:

```ts
// @allowPerfCost("heterogeneous-array")
const row: Array<i32 | string> = [1, "two", 3];
```

**A typed context can supply the element annotation.** Returning, passing, or assigning a mixed array literal where a heterogeneous array type is already expected counts as explicit typing — the expected type comes from a function's return type, a parameter type, or an existing variable's declared type, so the literal itself needs no fresh element annotation:

```ts
// @allowPerfCost("heterogeneous-array")
function makeRow(): (i32 | string)[] {
  return [1, "two"];
}

// @allowPerfCost("heterogeneous-array")
function consume(row: (i32 | string)[]): undefined {
  return undefined;
}

consume([1, "two"]);

// @allowPerfCost("heterogeneous-array")
let row: (i32 | string)[] = [1];
row = [1, "two", 3];
```

The acknowledgement does not move to the literal: it stays at the governing declaration — the function declaration for a return or parameter type, the variable declaration for an assignment target. Without that acknowledgement the governing declaration is still an error. And a literal with no typed context at all — `let inferred = [1, "two"];` — remains an error: nothing declares its element type, and acknowledgement alone never makes inference guess.

## The package setting

A package may acknowledge categories for all of its own code in `package.json`:

```json
{
  "compiler": {
    "allowPerfCost": ["heterogeneous-union", "heterogeneous-array"]
  }
}
```

Each category is optional and listed independently; list only the shapes your package actually declares. The setting is **per package**: a dependency's declarations are governed by the dependency's own `package.json`, never by yours — and yours are not governed by its. An unknown category name is `CP3424`, reported with a did-you-mean suggestion naming the closest known category, so a typo like `"heterogeneous-unions"` is caught and corrected rather than silently ignored.

## `typeof` names the exact kind

Value-position `typeof` returns the exact declared kind name of the value it reads — never a generic category. A guard therefore spells the full name of the alternative it is proving:

| Value kind | `typeof` result |
| --- | --- |
| `i8` | `"i8"` |
| `i16` | `"i16"` |
| `i32` | `"i32"` |
| `i64` | `"i64"` |
| `i128` | `"i128"` |
| `isize` | `"isize"` |
| `u8` | `"u8"` |
| `u16` | `"u16"` |
| `u32` | `"u32"` |
| `u64` | `"u64"` |
| `u128` | `"u128"` |
| `usize` | `"usize"` |
| `f32` | `"f32"` |
| `f64` | `"f64"` |
| `string` | `"string"` |
| `bool` | `"bool"` |
| `null` | `"null"` |
| `undefined` | `"undefined"` |
| class instance, array, `Buffer`, `Map`, plain object | `"object"` |
| function | `"function"` |

There is no `"number"` and no `"boolean"` result. `typeof v === "f64"` proves an `f64`; `typeof v === "i32"` proves an `i32`; each width is its own name.

One related correction: a plain declaration with no initializer default-initializes to its kind's zero value — `let x: i32;` holds `0`, and `typeof x` is `"i32"`. `undefined` is never injected into a plain declaration; it appears only where the annotation includes it, or in an optional parameter or field left absent.

## Both absences in one union

A heterogeneous union may carry **both** absences alongside its value alternatives — `i32 | string | null | undefined` — once acknowledged. The inline tagged payload distinguishes `null` from `undefined`, so the two flavours never blur together, and `typeof` reports each exactly (`"null"` and `"undefined"`, as in the table above):

```ts
import console from "std/console";

// @allowPerfCost("heterogeneous-union")
let maybe: i32 | string | null | undefined = null;

console.log(`${typeof maybe}`);

maybe = undefined;
console.log(`${typeof maybe}`);

maybe = "text";
if (typeof maybe === "string") {
  console.log(`${maybe.length}`);
}
```

Expected output:

```text
null
undefined
4
```

Guard each absence by its own name, as with any other alternative: `typeof maybe === "null"` proves the `null` case and eliminates it in the false arm, and `typeof maybe === "undefined"` does the same for `undefined`. One guard does not cover both.

## Narrowing heterogeneous unions

The ordinary narrowing rules apply, with exact-name `typeof` guards. These patterns cover nearly every use.

**Assignment narrows.** Reading a variable after an assignment sees the assigned alternative's kind:

```ts
import console from "std/console";

// @allowPerfCost("heterogeneous-union")
let v: i32 | string = "start";

v = 41;
const n: i32 = v;
console.log(`${n}`);
```

**Assigning a field narrows later reads of that field.** Inside a method, `this.v = 10;` proves the next reads of `this.v` in the same method are `i32`, because the field's declared union is `i32 | string` and the assignment supplied the `i32` alternative:

```ts
import console from "std/console";

// @allowPerfCost("heterogeneous-union")
type Cell = i32 | string;

class Holder {
  v: Cell;
  constructor(value: Cell) {
    this.v = value;
  }
  read(): i32 {
    this.v = 10;
    return this.v;
  }
}

console.log(`${new Holder("start").read()}`);
```

Expected output:

```text
10
```

**An `if` guard narrows both arms.** `typeof v === "i32"` proves the `i32` case in the true arm and eliminates it in the false arm:

```ts
import console from "std/console";

// @allowPerfCost("heterogeneous-union")
function show(v: i32 | string): undefined {
  if (typeof v === "i32") {
    console.log(`${v + 1}`);
  } else {
    console.log(`${v.length}`);
  }
}

show(1);
show("two");
```

Expected output:

```text
2
3
```

**After an `if` joins, guard again.** When both arms fall through, the compiler merges what each arm concluded — which is the full union again:

```ts
import console from "std/console";

// @allowPerfCost("heterogeneous-union")
function pick(flag: bool): undefined {
  let v: i32 | string = 0;
  if (flag) {
    v = 1;
  } else {
    v = "two";
  }
  if (typeof v === "string") {
    console.log(`${v.length}`);
  } else {
    console.log(`${v}`);
  }
}

pick(true);
pick(false);
```

Expected output:

```text
1
3
```

**Snapshot array elements before guarding.** An element read is not a stable narrowing target — the element can be rewritten through the array — so snapshot it into a `const` local first (a `for...of` loop variable is already such a snapshot):

```ts
import console from "std/console";

// @allowPerfCost("heterogeneous-array")
const row: (i32 | string)[] = [1, "two", 3];

for (const item of row) {
  if (typeof item === "i32") {
    console.log(`${item}`);
  } else {
    console.log(`${item.length}`);
  }
}
```

Expected output:

```text
1
3
3
```

Loops widen at the head: entering each iteration, a mutable variable is known only as its declared union, and assignments inside the body re-narrow it from there. Index reads deserve the same discipline — `const item = row[i];` then guard `item`.

## Calls, awaits, and losing narrowing

Narrowing is a local proof, and a call can break it: any function call or `await` invalidates the narrowing of a **mutable** variable — and likewise a member narrowing such as the `this.v` proof above — because the callee could have rewritten it through a closure or an alias. After the call, re-guard before use:

```ts
// @allowPerfCost("heterogeneous-union")
let v: i32 | string = 1;

touch(); // may rewrite v through a shared reference
const n: i32 = v; // error: narrowing was invalidated by the call
```

A `const` snapshot taken while the variable was narrowed keeps its narrowed kind across calls — the snapshot is a different binding, and calls cannot rewrite it:

```ts
// @allowPerfCost("heterogeneous-union")
let v: i32 | string = 1;

v = 41;
const snapshot: i32 = v;

touch(); // v may change now; snapshot cannot
console.log(`${snapshot}`); // still i32, still legal
```

## Representation, cost, and limits

- **Inline tagged payload.** A heterogeneous value stores its tag beside its payload, in place. Primitives inside it are not boxed and no allocation happens per value. The price is width (the tag travels with every copy) and a tag check wherever the kind must be known — which is precisely what each narrowing guard pays once.
- **Homogeneous values are unchanged.** Nullable unions, literal unions, homogeneous arrays, the grandfathered value unions (`f64 | string` family), and tagged native-import unions keep their existing representations and need no acknowledgement of either category.
- **Both absences are supported when acknowledged.** A heterogeneous union containing both `null` and `undefined` (for example `i32 | string | null | undefined`) works with the `"heterogeneous-union"` acknowledgement: the inline tag distinguishes the two flavours and `typeof` gives `"null"` / `"undefined"` exactly (see "Both absences in one union" above).
- **Mixed literals need a typed context.** Acknowledgement does not make inference guess, but a returned, passed, or assigned literal takes its element type from the context it converts into — a return type, a parameter type, or an existing variable's type — so no annotation at the literal itself is needed in those positions. The array acknowledgement still belongs at the governing declaration. A standalone literal with no typed context (`let inferred = [1, "two"];`) remains an error.
- **Ambiguous integer literals are an error.** An integer literal that fits more than one alternative is ambiguous wherever it converts into a union: a declaration (`let a: i64 | u32 = 5;`), an assignment, an array element, or a `push` onto such an array. The compiler will not guess the width — route the value through a variable of one exact kind first (for example `const n: i64 = 5;` then push `n`), so the intended alternative is written down.
- **Unknown categories are `CP3424`.** Only `"heterogeneous-union"` and `"heterogeneous-array"` exist; anything else — in `compiler.allowPerfCost` or in a directive — is an error with a did-you-mean suggestion.

## Common pitfalls

- **Blank line after the directive.** The comment must sit immediately above the declaration it acknowledges.
- **One category covering both shapes.** `"heterogeneous-union"` never covers an array declaration, and vice versa — including arrays of an acknowledged alias.
- **Guarding with `"number"` or `"boolean"`.** Those names are never `typeof` results; spell the exact kind (`"f64"`, `"i32"`, `"bool"`).
- **Using the value after a join, loop head, or call.** In each case the proof is gone — re-guard, or snapshot into a `const` while the proof holds.
- **Expecting a standalone mixed literal to infer.** `[1, "two"]` with no element annotation and no typed context is an error by design, acknowledgement or not. In a typed context (return type, parameter type, existing variable's type) the literal needs no annotation of its own — but the array acknowledgement still belongs at the governing declaration.
- **Assuming `Array<T>` skips the acknowledgement.** `Array<i32 | string>` creates the same array representation as `(i32 | string)[]` and needs `"heterogeneous-array"` just the same.
- **Pushing an ambiguous integer literal.** `5` fits both `i64` and `u32`, so it is an ambiguous-literal error wherever it converts into such a union — declaration, assignment, array element, or `push`. Give the value an exact kind first (for example `const n: i64 = 5;`).

## Recap

- Homogeneous unions and arrays are the fast default: plain payload, no tag, no acknowledgement.
- Heterogeneous unions and arrays work with an inline tagged representation once acknowledged — per declaration with `// @allowPerfCost(...)`, or per package in `package.json`; the two categories are independent, and each package uses its own config.
- An acknowledged alias carries its permission to use sites; a generic instantiation that creates a new union needs acknowledgement at the use site; an array of an acknowledged alias still needs the array acknowledgement.
- `typeof` returns exact kind names (`"i32"`, `"f64"`, `"bool"`, `"object"`, `"function"`, …); guards narrow with those names.
- Assignment narrows; `if` guards narrow both arms; joins, loop heads, and calls restore the declared union for mutable variables (and for member narrowings) — snapshot into `const` locals (including `for...of` variables) to keep a proof.
- Assigning a field narrows subsequent reads of that field in the same method, via the field's declared union (`this.v = 10;` then reading `this.v` as `i32`).
- A mixed array literal in a typed context (return type, parameter type, existing variable's type) counts as explicitly typed and needs no annotation of its own — the array acknowledgement stays at the governing declaration, and a standalone unannotated mixed literal remains an error. `Array<i32 | string>` needs `"heterogeneous-array"` exactly like `(i32 | string)[]`.
- An acknowledged heterogeneous union may carry both `null` and `undefined`; the tag distinguishes them and `typeof` gives `"null"` / `"undefined"` exactly.
- An integer literal fitting multiple alternatives is an ambiguous-literal error wherever it converts into a union — declaration, assignment, array element, or `push`.

Next lesson: [Arrays and tuples](/language/06-arrays-and-collections/01-arrays-and-tuples).
