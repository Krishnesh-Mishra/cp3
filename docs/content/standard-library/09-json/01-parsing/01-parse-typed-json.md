---
title: "Parsing typed JSON"
---
## Definition

JSON text arriving from a file, a network, or a user is an *untrusted claim* about data. It might be malformed (not JSON at all), or well-formed JSON of the wrong shape (a string where your code needs a number, a missing field your code will dereference). `JSON.parse<T>(text)` is the customs check: it decodes the text **and validates the decoded value against the structural shape `T` you name**, throwing a catchable error when the claim and the shape disagree.

The `<T>` is a **type argument** — read it as "demand this shape". Unlike a mere annotation, it is enforced **at runtime**: the checker walks the decoded value and compares it member by member against `T`.

## Step 1: the mandatory type argument

```ts
interface Settings {
  retries: number;
  endpoint: string;
}

const settings = JSON.parse<Settings>(text);
```

1. **The type argument is required.** Bare `JSON.parse(text)` is a compile error (`CP3208`). There is no untyped parse in this module — "just give me whatever it is" is deliberately not an option, because downstream code would then trust an unchecked shape.
2. `T` may be an **interface you declared**, an **inline object shape**, a primitive (`string`, `number`, `boolean`), or a primitive array — the same rules as the file entry points (chapter 03).
3. Parse against a shape that matches the *actual* payload. Widening `T` to dodge checks ("everything is `unknown`-shaped") defeats the module and reintroduces runtime crashes downstream.

## Step 2: what validation actually checks

Step by step, for `JSON.parse<Job>(input)` where `Job` is `{ id: string; priority: number }`:

1. **Syntax**: the text must be well-formed JSON. Malformed text fails immediately.
2. **Required members**: every non-optional member of `T` must be present. A missing required field is a shape mismatch (throw), including in `parseFileSync` and in `verify` (where it becomes `false`).
3. **Member types**: present members must match `T`'s member types — `priority: "high"` (a string) against `priority: number` fails.
4. **Optional members**: members declared optional may be absent; when present they must still match their declared type.
5. **Extra members**: extra keys in the text beyond `T`'s shape are **ignored** (the streaming chapter restates this for its path targets). Validation is structural — it checks what `T` demands, not that nothing else exists.
6. **Duplicate keys** anywhere in the text make the check fail: a document that says `{"id":1,"id":2}` is rejected, because "which id?" has no honest answer.
7. **Keys are case-sensitive**: `Endpoint` does not satisfy `endpoint`.

And the boundary of what validation *cannot* check — it does not validate application rules: numeric ranges ("priority must be ≥ 0"), URL reachability, authorization, or relationships *between* fields. Those are yours, immediately after parsing (next step). A successful parse establishes exactly two things: syntactic validity and the requested structural shape.

## Step 3: parse at the boundary, then validate your rules

```ts
interface Job {
  id: string;
  priority: number;
}

const job = JSON.parse<Job>(input);
if (job.priority < 0) {
  throw new Error("priority cannot be negative");
}
```

The idiom, in plain words: **parse at the system boundary** (the moment external text enters your program), in one place, against the tightest honest shape; then run your domain checks on the now-trusted value; then pass the typed value inward. Failures (malformed text, shape mismatch) are runtime exceptions — catch them where input enters, attach context naming the source, and do not silently substitute plausible defaults for invalid input. Only after structural trust is established do business rules (ranges, cross-field invariants) make sense to evaluate.

## Step 4: one combined example

```ts
import console from "std/console";
import JSON from "std/json";

interface Job {
  id: string;
  priority: number;
}

const good = JSON.parse<Job>('{"id":"j1","priority":2,"extra":true}');
console.log(good.id, good.priority); // j1 2 — extra key ignored

try {
  JSON.parse<Job>('{"id":"j2"}'); // missing required priority
  console.log("unexpectedly accepted");
} catch (e) {
  console.log("missing field rejected");
}

try {
  JSON.parse<Job>('{"id":"j3","priority":"high"}'); // wrong member type
  console.log("unexpectedly accepted");
} catch (e) {
  console.log("wrong type rejected");
}

console.log(JSON.parse<number>("42")); // 42 — primitive T
```

Expected output:

```text
j1 2
missing field rejected
wrong type rejected
42
```

## How it works underneath

`parse<T>` runs the text through the simdjson-backed decoder (the same engine the streaming parser's per-value conversion uses), then walks the decoded tree against a shape descriptor compiled from `T`: presence and type of required/optional members, duplicate-key detection during decoding, case-sensitive key lookup. The type argument is inspected by the checker (missing `T` is `CP3208` before runtime ever runs), compiled into the validation walk, and never trusted as a mere assertion. `verify<T>` runs the identical walk and folds the outcome into a boolean (next page).

## Shape honesty

1. **Structural, not nominal.** Validation shares TypeScript-style structural typing: any object carrying the required members with the right types satisfies `T`, regardless of how it was declared. Extra members pass; missing/mistyped required members fail.
2. **Optional ≠ nullable.** An optional member may be absent; when present, it must match its declared type. Code that needs "present but maybe null" must declare the member type accordingly — validation will not invent the distinction for you.
3. **Duplicate-key rejection is load-bearing.** JSON texts with repeated keys are ambiguous by construction; several real-world exploits come from parsers disagreeing on "first wins vs last wins". CP3 refuses the ambiguity everywhere (parse, files, streaming, verify).
4. **Shape at the boundary, narrowest honest `T`.** Over-wide shapes move failures from parse time (caught, contextual) to use time (crashes deep in your code). The tightest truthful `T` is a security and debugging feature, not pedantry.

## Recap

1. `JSON.parse<T>(text)` decodes **and runtime-validates** against `T`; bare `parse(text)` is `CP3208`.
2. Required members must be present and correctly typed; optional members may be absent; extras ignored; case-sensitive keys; duplicate keys rejected.
3. Parse at the boundary, then enforce application rules yourself — validation knows structure, not meaning.
4. Failures are catchable runtime errors with source context as *your* job to add.

Next: [Verifying and validating](./02-verify-and-validate.md).
