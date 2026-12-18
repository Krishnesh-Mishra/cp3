---
title: Creating and Indexing Arrays
---
## What this lesson covers

Before an array can be searched, sorted, or transformed, three operations are required: **creating** a row of boxes, **reading** one box by its number, and determining **how many boxes** there are. This lesson covers all three.

## First, the words in plain language

- A **value** is one piece of data: a number, a word of text, a yes/no answer.
- An **array** is a row of boxes. Each box holds one value.
- An **index** is a box's position number. The first box is index `0`, the next is `1`, and so on. Counting starts at `0` because an index means "steps from the start": the first box is zero steps away.
- The **length** is how many boxes are currently in use. A row with boxes at indexes `0`, `1`, `2` has length `3`.
- An **element type** is the kind of value every box must hold. In `f64[]`, the element type is `f64`. In `string[]`, it is `string`.

## Making an array

The most common way is the **array literal**: square brackets with values separated by commas.

```ts
import console from "std/console";

const scores: f64[] = [8, 10, 9]; // boxes: 8, then 10, then 9
const names = ["Ada", "Grace", "Linus"]; // element type inferred: string
const empty: string[] = []; // an empty row; the annotation says what may go in later
```

Two things to notice:

1. When the literal has at least one value, CP3 can usually *infer* (work out) the element type by itself, so `names` above is a `string[]` without an annotation.
2. An **empty** literal `[]` contains no values to learn from, so give it an annotation — `const empty: string[] = []` — to say what kind of values will be added later. Without that, the compiler does not know what you intend to store.

### Three more ways to create an array

| Spellling | Meaning | Example result |
| --- | --- | --- |
| `Array.of(2, 4, 6)` | A row holding exactly the arguments you pass, in order | `[2, 4, 6]` |
| `Array.from(someArray)` or `Array.from(someTypedArray)` | A copy of another array (or of a typed array, whose items become plain numbers) | a new, separate row with the same items |
| `new Array(n)` or `Array(n)` with one number | A row of length `n` whose boxes start at each element type's default value; usually followed at once by `.fill(...)` | `new Array(3).fill(0)` gives `[0, 0, 0]` |

```ts
import console from "std/console";

const direct = [2, 4, 6];
const fromArgs = Array.of(2, 4, 6);
const copy = Array.from(direct);
console.log(direct.join(",")); // 2,4,6
console.log(fromArgs.join(",")); // 2,4,6
console.log(copy.join(",")); // 2,4,6
console.log(`${Array.isArray(direct)}`); // true
console.log(`${Array.isArray("not an array")}`); // false
console.log(new Array(3).fill(0).join(",")); // 0,0,0
```

Notes that matter:

- `Array.from` accepts an ordinary array or a typed array. It does **not** accept every kind of iterable the way JavaScript does — passing a string, for instance, is a compile-time error, not a row of characters. Split the string first if that is what you want (see [Splitting and Replacing Strings](/language/05-values-and-objects/strings/06-splitting-and-replacing-strings)).
- `new Array(n)` fills each box with a *default* value (for numbers, `0`). It is most useful chained with `.fill(value)`, which sets every box at once. For element kinds that have no sensible default (a class instance, say), pass real values with `Array.of(...)` instead.
- `Array.isArray(x)` answers `true` or `false`. The answer is worked out when the program is checked, not while it runs — the compiler already knows each value's kind. Typed arrays (the fixed-width numeric kinds such as `Int8Array`) answer `false`; they are a different family, covered in [Native types](/language/04-numbers/).

## Reading one box: the index, `length`, and `at`

To read a box, write the array's name followed by `[index]`:

```ts
import console from "std/console";

const words = ["maple", "ash", "oak"];
console.log(words[0]); // maple — the first box
console.log(words[1]); // ash
console.log(words.length); // 3 — three boxes are in use
console.log(words[words.length - 1]); // oak — the last box (index length − 1)
```

### Reading a box that is not there

What happens with `words[3]` when the length is only `3`? In CP3 this is **not** a quiet `undefined`. Reading outside the row is a runtime **Error** — a catchable one, with a message naming the index and the length:

```ts
import console from "std/console";

const words = ["maple", "ash", "oak"];
try {
  console.log(words[3]);
} catch (e) {
  console.log(e.message); // index 3 out of range for length 3
}
```

(Writing to a missing box, `words[3] = "pine"`, fails the same way. See [Adding and Removing Array Elements](/language/05-values-and-objects/arrays/03-adding-and-removing-array-elements) for how CP3 expects you to grow a row.)

### The safe reader: `at(index)`

`at(index)` reads a box the polite way: if the box is missing, it answers with the special value `undefined` — meaning "no value there" — instead of raising an error. It also understands **negative** indexes, which count backwards from the end:

```ts
import console from "std/console";

const words = ["maple", "ash", "oak"];
console.log(words.at(0)); // maple
console.log(words.at(-1)); // oak — last box
console.log(words.at(-2)); // ash — second from the end
console.log(`${words.at(3)}`); // undefined — past the end, no error
console.log(`${words.at(-4)}`); // undefined — before the start, no error
```

One combined example, putting creation, length, index reads, the error, and `at` together:

```ts
import console from "std/console";

const scores: f64[] = [8, 10, 9];
console.log(`${scores.length}`); // 3
console.log(`${scores[0]} ${scores[1]} ${scores[2]}`); // 8 10 9
console.log(`${scores.at(-1)}`); // 9
console.log(`${scores.at(99)}`); // undefined
try {
  console.log(`${scores[99]}`);
} catch (e) {
  console.log(e.message); // index 99 out of range for length 3
}
console.log(Array.of("a", "b").join(",")); // a,b
console.log(Array.from(scores).join(",")); // 8,10,9 (a separate row)
```

## How it works underneath

- An array is a growable list stored behind a reference. The name you write (`scores`) is a *handle* to that list. `Array.from(scores)` builds a new list and copies the values across, so the copy and the original evolve independently afterwards. Copying the *name* (`const alias = scores`) just copies the handle — both names steer the same list.
- `length` is simply the current count of boxes. `push` and `pop` (next lesson) change it; it is never a "capacity" figure you can set.
- Index reads are checked at run time against the current length, because the length is only known while the program runs. (A *literal* index past the end of a *literal* array — `[1, 2][5]` — is caught even earlier, at compile time, in every package.)

## When to use which reader

| Situation | Use | Why |
| --- | --- | --- |
| You know the box exists (you just checked `length`, or you are looping by index) | `arr[i]` | Direct and checked; a bug surfaces loudly as an Error |
| The index comes from outside data and might be missing | `arr.at(i)` | Returns `undefined`; you can branch on that instead of catching |
| You want the last box | `arr.at(-1)` | Reads clearly; no `length - 1` arithmetic to get wrong on an empty row |

## Package modes

Array lengths use `usize`. Indices must have an integer type. A floating-point variable used as an index is a compile error. Negative relative positions are supported by `at()`; ordinary indexed reads use a nonnegative position. See [Numeric rules](/language/04-numbers/03-numeric-rules).

## Recap

1. Literals `[a, b, c]`, `Array.of(...)`, `Array.from(...)`, and `new Array(n)` (usually with `.fill`) are the creation tools.
2. `length` counts the boxes in use right now; indexes run from `0` to `length - 1`.
3. `arr[i]` outside the row throws a catchable Error — never a silent `undefined`.
4. `arr.at(i)` never throws for a missing box: it returns `undefined`, and negative values count from the end.

Next lesson: [Adding and Removing Array Elements](/language/05-values-and-objects/arrays/03-adding-and-removing-array-elements) — `push`, `pop`, and friends, and how to grow and shrink the row without breaking its rules.
