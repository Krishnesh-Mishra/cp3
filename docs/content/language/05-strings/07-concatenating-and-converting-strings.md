---
title: Concatenating and Converting Strings
---
## What this lesson covers

How strings join together and how other kinds of values become text: the `+` operator, **template literals** (text with `${...}` holes in it), explicit conversion with `String(value)`, and the `String.raw` helper. Several JavaScript habits require adjustment in this area, because CP3 is stricter here.

## The words in plain language

- To **concatenate** means to glue pieces end to end into one longer string: `"CP" + "3"` gives `"CP3"`.
- A **template literal** is text written in backticks (`` ` ``) with holes — `${expression}` — where values are converted to text and dropped in: `` `count: ${n}` ``.
- To **convert** a value to text means to render it the way a person would read it: the number `42` becomes the text `"42"`, the boolean `true` becomes `"true"`.

## Gluing with `+`

`string + string` concatenates. That is the **only** mixed use of `+` that CP3 allows: adding a string to a number, or a number to a string, is a **compile error** (`"a" + 1` and `1 + "a"` are both rejected). There is no silent "convert the other side to text" behaviour to rely on.

```ts
import console from "std/console";

console.log("CP" + "3"); // CP3
const first = "Ada";
const last = "Lovelace";
console.log(first + " " + last); // Ada Lovelace
// console.log("count: " + 3); // compile error — string + f64 is banned here
```

Why so strict? Because silent conversion hides bugs: `"5" + 3` becoming `"53"` is a classic source of wrong output. CP3 makes you convert on purpose, where the reader can see the intent.

## Templates: `${...}` holes convert for you

Inside a template literal, each `${expression}` **is** converted to text automatically. This is the sanctioned way to mix numbers and booleans into a message.

```ts
import console from "std/console";

const items = 3;
const ready = true;
console.log(`${items} items ready: ${ready}`); // 3 items ready: true
console.log(`sum=${1 + 2}`); // sum=3 — full expressions allowed in holes
const name = "Ada";
console.log(`Hello, ${name}!`); // Hello, Ada!
```

Templates and `+` build the same new string; pick templates when pieces of different kinds are being woven into a sentence, and `+` for straightforward string-to-string gluing.

## Explicit conversion: `String(value)`

When you need text outside a template — to store, compare, or pass to an API that takes a `string` — convert openly with `String(value)`:

```ts
import console from "std/console";

const n: f64 = 3;
console.log("count: " + String(n)); // count: 3
console.log(String(true)); // true
console.log(String(2.5)); // 2.5
const text = String(n);
console.log(`${text.length}`); // 1
```

`String(x)` renders numbers the way they print (whole numbers without a decimal point), booleans as `true`/`false`, and strings as themselves. It is the same rendering templates and `console.log` use.

> **Common pitfall:** writing `"" + x` to force a conversion. Use `` `${x}` `` or `String(x)` instead. The empty-string trick is a JavaScript idiom; in CP3 `"" + x` with a non-string `x` is a compile error, and the explicit forms say what you meant.

## `String.raw(...)`: text without escape processing

In source code, sequences like `\n` (newline) and `\\` (one backslash) are **escapes** — the compiler translates them while reading the file. Sometimes you want the backslashes themselves, for example a Windows path written exactly as typed. `String.raw` hands you the unprocessed text. CP3 has no tagged templates, so `String.raw` is an ordinary call:

- `String.raw(chunk)` returns the chunk **unchanged**.
- `String.raw(parts, sub0, sub1, …)` joins a `string[]` of chunks with the substitutions interleaved between them. Substitutions must be **strings** — a number substitution is a compile error (`CP3401`), unlike template-literal holes, which convert automatically. Substitutions beyond the number of gaps are ignored.

```ts
import console from "std/console";

console.log(String.raw("C:\\new\\tmp")); // C:\new\tmp — backslashes kept
console.log(String.raw(["a", "b"], "x")); // axb
console.log(String.raw(["n=", "!"], "42")); // n=42!
console.log(String.raw(["only"])); // only
```

Note what `String.raw` does **not** do: it does not add escape processing to anything. The one-argument form is the identity on purpose — its value shows when the input text was produced by a template/`raw` context rather than typed by hand. In practice you will reach for the two-argument form, or simply write the backslashes escaped in a normal string.

## One combined example

```ts
import console from "std/console";

const qty = 4;
const item = "apples";
console.log(`${qty} x ${item}`); // 4 x apples
console.log("total: " + String(qty * 3)); // total: 12
const label = "  " + item + "  ";
console.log(`[${label.trim()}]`); // [apples]
console.log("C:\\data\\" + item); // C:\data\apples
console.log(String.raw(["path=", ""], "C:\\data")); // path=C:\data
```

## How it works underneath

- Concatenation builds one fresh string holding all the pieces. A chain `a + b + c` is assembled into a single result buffer sized from the parts, rather than by repeatedly copying — same bytes, less copying. Cost is proportional to the output length.
- Numbers render through the runtime's number-to-text conversion (shortest round-trip decimal), which is why `3` prints as `3` and `2.5` as `2.5`, in templates, in `String(x)`, and in `console.log` alike.
- Remember the chapter rule once more: none of this modifies the strings being glued. Concatenation always produces a new string value.

## `concat`: many pieces at once

`text.concat(...pieces)` appends any number of string pieces in one call and returns the joined **new** string (the original is unchanged, like every string operation). Every piece must be a `string`. It is `+` without the chain of intermediates — use whichever reads better:

```ts
import console from "std/console";

console.log("foo".concat("bar", "baz")); // foobarbaz
console.log("ab".concat("cd"));          // abcd
const parts = ["y", "z"];
console.log("x".concat(...parts));       // xyz — spread works too
```

## Comparing the three spelling choices

| You have… | Natural spelling |
| --- | --- |
| string + string | `"a" + "b"` |
| numbers/booleans inside a sentence | a template literal with `${…}` |
| a value that must become text to store/pass on | `String(value)` |

## Repeated concatenation in loops

Building a big string by `s = s + piece` in a loop re-copies the accumulated prefix on every step — quadratic total copying for very long results. The compiler fuses a single `a + b + c` expression, but a loop accumulator is rebuilt each iteration by design. For large-scale building, collect pieces in an array and finish with `array.join("")` (see [Slicing, Copying, and Joining Arrays](/language/06-arrays-and-collections/07-slicing-copying-and-joining-arrays)), or use the standard library's text builders.

## `String(value)`: text as a value

`String(value): string` converts a supported value to text. A template literal already interpolates a value into a sentence while the sentence is being built; `String(value)` is for when you need the converted text itself -- stored in a `string` variable, printed on its own, or passed on as text:

```ts
import console from "std/console";

const count: f64 = 42;
const label: string = String(count);
console.log(`count=${count}`);
console.log(label);
```

Expected output:

```text
count=42
42
```

- The template literal `` `count=${count}` `` builds the sentence at print time, converting `count` as part of the interpolation.
- `String(count)` performs the same conversion ahead of time and binds the resulting text `"42"` to `label`, which is then printed on its own line.
- Use the template when the text is part of a larger message; use `String(value)` when a `string` value is what the code needs next.

## `Boolean(value)`: truthiness, recalled

`Boolean(value): bool` converts a supported value using truthiness. The full lesson is [Booleans](/language/03-data-types/01-booleans); the recap that matters here is that truthiness answers "is there a value here?", not "what does this text spell?":

```ts
import console from "std/console";

console.log(`${Boolean("")} ${Boolean("x")} ${Boolean(0)}`);
console.log(`${Boolean("false")} ${parseTo<bool>("false")}`);
```

Expected output:

```text
false true false
true false
```

- Empty text is falsy, non-empty text is truthy, and `0` is falsy: `false true false`.
- `Boolean("false")` is `true`, because the text is non-empty -- truthiness does not read the spelling. `parseTo<bool>("false")` is `false`, because `parseTo` parses and checks the text. To read `"true"`/`"false"` text, use `parseTo<bool>`.
- A bare numeric condition such as `if (count)` remains a compile error (`CP3809`); `Boolean(value)` is the explicit conversion, and comparisons such as `count > 0` are how numeric questions are asked. See [Booleans](/language/03-data-types/01-booleans) and [Logical Operators](/language/07-operators/03-logical-operators).

## Recap

1. `+` glues string to string only; mixing in a number is a compile error by design.
2. Template literals convert `${…}` holes automatically — the normal way to build sentences with values.
3. `String(value)` is the explicit conversion when text must be stored or passed on.
4. `String.raw(chunk | parts, …subs)` gives unescaped text in call form; there are no tagged templates in CP3.
5. `Boolean(value)` applies truthiness and never parses spelling — use `parseTo<bool>` to read `"true"`/`"false"` text (see [Parsing and Formatting Numbers](/language/04-numbers/06-parsing-and-formatting-numbers)).

Next chapter: [Objects and Custom Types](/language/11-objects-and-custom-types) — bundling data and behaviour into your own kinds of objects.
