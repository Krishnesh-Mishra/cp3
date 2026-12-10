---
title: "Verifying and validating"
---
## Definition

Sometimes you do not want the parsed value, and you do not want an exception either — you want a **verdict**: "is this text acceptable JSON of shape `T`: yes or no?" That is `JSON.verify<T>(text)`. It runs the *exact same checker* as `JSON.parse<T>` — same type-argument rules, same required/optional/extra-key semantics, same duplicate-key and malformed-text handling — and folds the result into a `boolean`. Parse keeps the value and throws on failure; verify keeps only the verdict and never throws.

The second half of this page is the discipline that surrounds both functions: **structural validation is not application validation**, and confusing them is how bad data sails through checked parsers into trusted code.

## Step 1: `JSON.verify<T>(text)` — the boolean twin

```ts
interface Settings {
  retries: number;
  endpoint: string;
}

JSON.verify<Settings>('{"retries":3,"endpoint":"x"}'); // true
JSON.verify<Settings>('{"retries":"three"}');          // false — mistyped required member
JSON.verify<Settings>('{"endpoint":"x"}');             // false — missing required member
JSON.verify<Settings>('not json at all');              // false — malformed
JSON.verify<Settings>('{"retries":3,"retries":4,"endpoint":"x"}'); // false — duplicate key
```

Step by step:

1. The type argument is required exactly as for `parse` (bare `verify(text)` is `CP3208`).
2. Extra keys are ignored, keys match case-sensitively, and **every** duplicate key fails the check — identical semantics to `parse`, because it *is* the same checker.
3. A missing or mistyped required field is a `false`, not an exception. Malformed text is a `false`. **Verify never throws.**

When to reach for `verify`: probing untrusted text before deciding to parse it (a gate that logs-and-drops bad payloads instead of unwinding), feature/shape detection ("does this document have the new shape yet?"), and test fixtures. When to reach for `parse` instead: whenever you actually need the value — verify-then-parse pays the decode twice for the same answer, and the two calls can even disagree if the text source is live (username-level race). Pick one door per decision.

## Step 2: application validation is yours alone

After a successful parse (or a `true` from verify), the text is *structurally* sound and *semantically* unchecked. Rules like these live entirely in your code:

```ts
const settings = JSON.parse<Settings>(text);
if (settings.retries < 0) {
  throw new Error("retries must not be negative");
}
if (!settings.endpoint.startsWith("https://")) {
  throw new Error("endpoint must be https");
}
```

In plain words: the checker answers "does it have the right *shape*?"; only you can answer "is this *sensible*?" — ranges, formats, cross-field invariants ("end before start is invalid"), allowlists, reachability. Treat external JSON as untrusted input even after it parses: a successful parse establishes syntactic validity and the supported requested shape, nothing about intent or safety.

Common pitfall: writing `if (JSON.verify<Settings>(text)) { use(text); }` and believing the data is now application-valid. Verify bought you shape-trust only. The range/format checks above still belong before use — do them right after the parse, at the same boundary, so "trusted" has one meaning in your codebase.

## Step 3: failure handling, honestly compared

| Situation | `parse<T>` | `verify<T>` |
| --- | --- | --- |
| Malformed JSON | throws catchable error | `false` |
| Missing/mistyped required field | throws | `false` |
| Duplicate key | throws | `false` |
| Valid shape | returns the `T` value | `true` |

Failure-handling guidance, once for both: catch parse failures where external input enters the program; attach context that identifies the source (which file, which request, which field); do not silently replace invalid input with plausible defaults (a default that hides corruption is a second bug, quieter than the first). After parsing, validate the constraints that are not part of structural typing — in the same boundary function, so the two checks read as one gate.

## Step 4: one combined example

```ts
import console from "std/console";
import JSON from "std/json";

interface Settings {
  retries: number;
  endpoint: string;
}

const candidates = [
  '{"retries":3,"endpoint":"https://api.example.com"}',
  '{"retries":-1,"endpoint":"https://api.example.com"}',
  '{"retries":3}',
];

for (const text of candidates) {
  if (!JSON.verify<Settings>(text)) {
    console.log("shape rejected");
    continue;
  }
  const settings = JSON.parse<Settings>(text);
  if (settings.retries < 0) {
    console.log("shape ok, application rule rejected: negative retries");
  } else {
    console.log("accepted:", settings.endpoint);
  }
}
```

Expected output:

```text
accepted: https://api.example.com
shape ok, application rule rejected: negative retries
shape rejected
```

The middle line is the lesson: `-1` is a perfectly good `number` structurally, and only the application rule catches it.

## How it works underneath

`verify<T>` invokes the identical decode-plus-shape-walk as `parse<T>` (same inline-`T` and interface rules, same required/optional and extra-key semantics, duplicate keys and malformed text included) and converts the throw-or-value outcome into `true`/`false` at the boundary. No separate, weaker checker exists — which is why the two functions can never disagree about shape on the same text. Application rules are not represented in the shape descriptor at all, so nothing in the runtime can evaluate them; they are ordinary code after the boundary.

## Choosing the door

1. **Verify-then-parse double-decodes.** For hot paths or live sources, parse once and branch on the exception — same verdict, half the work, no race between the two reads.
2. **Verify is a gate for *shape probes*, not a sanitizer.** It does not strip, fix, or normalize anything; a `true` leaves the text exactly as untrusted in content as before, merely shape-conformant.
3. **Never-throws cuts both ways.** `verify` cannot leak parse exceptions into your control flow — and also cannot tell you *why* a text failed. When diagnostics matter ("which field, which offset"), that is `parse`'s catchable error, enriched with your context at the boundary.
4. **Duplicate keys fail verify too.** Probing legacy producers that emit duplicates will show uniform `false`s; the cure is fixing the producer, not relaxing the checker — ambiguity tolerance is where parser-differential exploits live.

## Recap

1. `verify<T>` = `parse<T>`'s checker, boolean-shaped, never throwing; type argument still mandatory (`CP3208`).
2. Missing/mistyped required fields and duplicate keys are `false`, not exceptions; extras ignored; keys case-sensitive.
3. Structural validity ≠ application validity. Ranges, formats, and invariants are your code, right after the boundary.
4. Prefer parse-once in hot/live paths; reserve verify for probes and gates where the verdict alone is the product.

Next (section order): [Stringifying a value](../02-stringifying/01-stringify-a-value.md).
