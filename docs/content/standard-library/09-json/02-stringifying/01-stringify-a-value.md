---
title: "Stringifying a value"
---
## Definition

**Stringify** is the reverse door of parsing: take a CP3 value and produce JSON **text** — a string that can be written to a file, sent over a network, or stored. The catch, stated first because everything follows from it:

> JSON has a restricted data model: null, booleans, numbers, strings, arrays, and objects with string keys. Anything outside that model has no automatic JSON spelling.

So `JSON.stringify(value)` is not an "object dump" button. It is a *translation* with rules, and values that cannot be represented need deliberate conversion **before** you call it. This page teaches the basic translation; the next page teaches the two steering wheels (a `replacer` function and `space` indentation).

## Step 1: the basic call

```ts
const text = JSON.stringify({ name: "Ada", active: true });
console.log(text); // {"name":"Ada","active":true}
```

Step by step:

1. Objects serialize as `{"key":value,...}` with string keys; arrays as `[value,...]`; strings are quoted and escaped; numbers/booleans/null spell themselves.
2. No spaces or newlines are added by default — compact output, the wire/storage default. (Pretty printing is the `space` option, next page.)
3. The result is an ordinary CP3 `string` you can store or send.

Primitive values at the top level work the same way: `JSON.stringify(42)` is `"42"`, `JSON.stringify("hi")` is `"\"hi\""`, `JSON.stringify(true)` is `"true"`, `JSON.stringify(null)` is `"null"`.

## Step 2: what does *not* translate automatically

Handle these explicitly; do not assume they serialize into something useful:

- **Functions and closures** — behavior has no JSON spelling. A callback field is not data.
- **Class instances** — not automatically dumped field-by-field into a domain representation you would choose. If a class carries methods, caches, or internal handles, naive serialization exposes internals accidentally and unstably.
- **Maps, sets, buffers, dates-as-objects** — runtime structures with their own shapes. A `Map` must become a plain record or array of pairs (by your conversion code) to have a deliberate JSON form; a `Date` should travel via `toISOString()` strings (see [date](../../08-date/)).
- **`undefined`** — not a JSON value. Where it appears (object members), the serializer's runtime rules decide its fate; do not design a protocol that *depends* on undefined handling — convert first, deliberately.

The professional idiom, in plain words: **convert to an explicit JSON-compatible record first, then stringify.** Build the plain object/array/primitive tree that *is* your wire format, stringify that, and your stored format stays stable even as internal classes evolve. This also avoids leaking internal runtime details as an accidental wire protocol.

## Step 3: one combined example

```ts
import console from "std/console";
import JSON from "std/json";

interface User {
  id: string;
  name: string;
  active: boolean;
}

function toWire(user: User): unknown {
  // Deliberate conversion: exactly the fields the wire format promises.
  return { id: user.id, name: user.name, active: user.active };
}

const ada: User = { id: "u1", name: "Ada", active: true };
const text = JSON.stringify(toWire(ada));
console.log(text);

// And it parses back into the same shape (chapter 01):
const back = JSON.parse<User>(text);
console.log(back.id, back.name, back.active);
```

Expected output:

```text
{"id":"u1","name":"Ada","active":true}
u1 Ada true
```

## How it works underneath

The serializer walks the value tree: plain objects become member lists in their field order, arrays become element lists, strings are quoted with JSON escaping, numbers/booleans/null spell directly. There is no reflection-driven "dump everything reachable" mode — values outside the JSON-compatible model follow the runtime serializer's rules rather than an invented per-call mapping, which is exactly why the convert-first idiom exists. `stringify` accepts an optional type parameter in its signature spelling (`stringify<T>(value: T, ...)`) but takes **no type argument** from you — the value carries its shape.

## Stability and leakage

1. **Field order is your contract.** Objects serialize members in their definition/insertion order. If a consumer hashes the text or compares files byte-for-byte, order stability is a protocol decision — construct records in a fixed order deliberately.
2. **Numbers are text at the boundary.** Large integers and floats spell per the runtime's number-to-string rules; consumers parsing with other tools get IEEE-754 doubles. Money and exact big integers demand string-encoded values by design, not hope.
3. **Secrets leak through dumps.** Stringifying a whole config/object graph is the fastest way to publish tokens embedded in it. The convert-first idiom doubles as an allowlist: only named fields cross the wire. Treat "serialize the object" as a code-review smell until proven deliberate.
4. **Round-trip is a test, not a promise.** `parse<T>(stringify(v))` returning an equal `v` holds for JSON-compatible trees you converted deliberately. Add a round-trip test at your protocol boundary; it catches accidental shape drift the day someone adds a field.

## API summary

| Call | In one sentence |
| --- | --- |
| `JSON.stringify(value)` | CP3 value → compact JSON text; primitives included |
| Convert-first idiom | Build the plain record/array tree explicitly, then stringify — functions, class internals, maps, buffers, and dates do not translate themselves |

## Recap

1. `stringify` translates JSON-model values to compact text; it is not an object dump.
2. Functions, class instances, maps/sets/buffers, and date objects need deliberate conversion first (`toISOString()` for dates).
3. Convert-first keeps wire formats stable and secret-free.

Next: [Replacer and spacing options](./02-replacer-and-space-options.md) — steering the translation.
