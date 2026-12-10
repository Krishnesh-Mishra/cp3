---
title: "Replacer and spacing options"
---
## Definition

Plain `JSON.stringify(value)` (previous page) translates a value with default manners: compact, everything included. Two optional arguments steer it:

1. **`replacer`** — a gatekeeper consulted for every member during serialization. It can *rewrite* a value, *omit* a member, or (as a name list) *allowlist* which members may appear at all.
2. **`space`** — pretty-printing: indent nested levels so humans can read the output, trading compactness for legibility.

A signature note first: the checker spells the call as `stringify<T>(value: T, replacer?, space?)` where `replacer` is `((key: string, value: unknown) => unknown) | string[] | number` and `space` is `number | string`. You do not supply `<T>` — the value carries its type. (The `number` in the replacer slot is the legacy form explained in Step 4.)

## Step 1: the callback replacer — rewrite or omit per member

```ts
const text = JSON.stringify(user, (key: string, value: unknown): unknown => {
  if (key === "passwordHash") {
    return undefined; // omit this member entirely
  }
  return value;
});
```

Step by step:

1. The serializer walks the tree; for each member it calls your callback with `(key, value)` — the member's name (the root value arrives with key `""`) and its current value.
2. **Return a replacement** to substitute that member's serialized value (convert a `Date` to its ISO string, a `Map` to a record, a number to a formatted string — the callback is where deliberate conversion lives when it is needed *inside* the tree).
3. **Return `undefined`** to **omit** the member (for object members; in arrays, omission follows the ECMAScript replacer convention — prefer object-member omissions in protocol design and verify array behavior with a test if you rely on it).
4. Return `value` unchanged for pass-through.

The security-flavored use above — stripping secret fields at the serialization boundary — is the canonical one: the allowlist-by-omission makes "secrets never cross the wire" structural instead of remembered. Warning: the replacer runs *per member*, frequently; keep it cheap and side-effect-light (no IO, no mutation of the source value — return replacements instead).

## Step 2: the allowlist replacer — `string[]` of names

```ts
const text = JSON.stringify(user, ["id", "name", "active"]);
```

Passing an array of strings instead of a callback turns the replacer into an **allowlist**: only members whose names appear in the list are serialized, at every level. This is the blunt, auditable option — the wire format is literally the list in your code. Use it when the protocol is fixed-shape and you want reviewers to see the contract at a glance. (Nested objects are subject to the same allowlist by name — design names accordingly.)

## Step 3: `space` — pretty printing for human eyes

```ts
JSON.stringify(user, undefined, 2);
// {
//   "id": "u1",
//   "name": "Ada",
//   "active": true
// }
```

1. `space` as a **number** indents that many spaces per nesting level.
2. `space` as a **string** uses that string as the indent unit (e.g. `"\t"`).
3. Default (omitted/`undefined`) is compact single-line output.

Use pretty output for files humans will read (configs, golden test fixtures, debug dumps) and compact output for wires and storage where bytes matter. Pretty-or-not changes nothing semantically: `parse<T>` accepts both identically — which is why the file twins (next chapter) offer no spacing options: persist compact, pretty-format only at display time if needed.

## Step 4: the legacy number form (back-compat)

`stringify(value, indentNumber)` — a bare number as the *second* argument — is still accepted as spacing, for back-compatibility with older call sites. Prefer the explicit three-argument spelling `stringify(value, replacer, space)` in new code: the two-argument number form reads like a replacer to every future maintainer and invites confusion. (A reviver callback for parsing is **not** exposed anywhere in this module — conversion on the way in is your code after `parse<T>`, exactly as application validation is.)

## Step 5: one combined example

```ts
import console from "std/console";
import JSON from "std/json";

const account = { id: "u1", name: "Ada", passwordHash: "secret", active: true };

const safe = JSON.stringify(account, ["id", "name", "active"]);
console.log("allowlist:", safe);

const pretty = JSON.stringify(
  account,
  (key: string, value: unknown): unknown => (key === "passwordHash" ? undefined : value),
  2,
);
console.log(pretty);
```

Expected output:

```text
allowlist: {"id":"u1","name":"Ada","active":true}
{
  "id": "u1",
  "name": "Ada",
  "active": true
}
```

## How it works underneath

With a callback replacer, the serializer invokes your function for the root (key `""`) and then per member, substituting returned values into the walk (and skipping members whose replacement is `undefined`). With a `string[]` replacer, membership in the list gates each member name. `space` switches the writer from compact separators to newline-plus-indent separators using the given unit. The legacy two-argument number is detected as spacing with the replacer slot left empty. Everything else about value translation is identical to plain `stringify` (previous page).

## Steering without surprises

1. **Replacer closures capture the source tree.** Replacements are computed during the walk; mutating shared state inside the callback makes output order-dependent. Pure callbacks (key, value) → replacement are replayable and testable; side-effecting ones are not.
2. **Allowlist vs omission, chosen by audit.** Allowlists fail closed (new fields stay out until listed) — preferable for secrets-bearing records. Omission lists fail open (new fields flow until blacklisted). Pick by which failure you can afford.
3. **Pretty is not safer.** Spacing changes only layout; parse behavior is identical. Do not let "it looks structured" substitute for shape validation on the receiving side.
4. **No reviver is a feature.** Parsing-side conversion staying in explicit post-parse code (defaults, `Date` revival from ISO strings, numeric coercion decisions) keeps the trusted boundary inspectable in one place.

## API summary

| Form | In one sentence |
| --- | --- |
| `stringify(value, (key, value) => replacement)` | Per-member rewrite; return `undefined` to omit (root key is `""`) |
| `stringify(value, ["id", ...])` | Allowlist: only listed member names serialize |
| `stringify(value, replacer?, space)` | `space` number = that many spaces/level; string = indent unit; omitted = compact |
| `stringify(value, indentNumber)` | Legacy back-compat spacing; prefer the explicit three-argument form |

## Recap

1. Callback replacer rewrites or omits per member (`undefined` omits) — the boundary-conversion and secret-stripping tool.
2. `string[]` replacer is a fail-closed allowlist of member names.
3. `space` (number or string) pretty-prints; default compact. Legacy number-as-second-argument still works; prefer explicit.
4. No reviver exists — parsing-side conversion is explicit post-`parse` code.

Next: [Parsing a file](../03-files/01-parse-a-file.md).
