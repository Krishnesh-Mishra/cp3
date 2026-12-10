---
title: "Map: labelled boxes"
---
A CP3 `Map` is a set of labelled boxes: each key labels one stored value, and a value is retrieved by its key without examining any other entry. This chapter treats construction, insertion and replacement, retrieval, presence tests, removal, ordered traversal, and grouping a list into a Map in one call.

## Definitions

1. **A key** is the label on a box. In CP3, a Map's keys must be simple, hashable values: numbers, strings, or booleans (in exact-width native code, the corresponding exact integer widths count here too). The box for a key is located directly by an internal matching process called **hashing**. Hash values are not exposed to programs. In other words, hashing determines where a label resides without a scan.
2. **A value** is what is stored under the key. Values may be numbers, strings, booleans, objects, class instances, arrays, other collections, or options — anything the runtime can hold and compare.
3. **`undefined`** is CP3's value meaning "there is no value here". `Map.get` returns `undefined` for a missing key. You must learn to expect it, because using a missing key's `undefined` as if it were a real number or string is the single most common Map mistake.
4. **Insertion order** is the order keys were first put in. Walking a Map visits entries in that order, always.

## Making an empty Map, and filling it: `set(key, value)`

**Why this exists.** Before you can look anything up, something must be stored. `set` is the only way in.

**How it works, step by step:**

1. Write `new Map<K, V>()` with your two type arguments. You now hold an empty warehouse: `size` is `0`.
2. Call `counts.set("apples", 3)`: store value `3` under key `"apples"`.
3. Call `set` again with the same key: the value is **replaced**, and — important — the entry **keeps its original position** in the order. Replacing is not re-inserting.
4. `set` returns `void`, meaning it hands back no useful value. In particular, CP3's `set` does **not** return the Map, so it cannot be chained like `m.set(a, 1).set(b, 2)`. (JavaScript's Map *does* return itself. CP3's does not. Write separate lines.)

```ts
import console from "std/console";
import { Map } from "std/collections";

const counts = new Map<string, number>();
console.log(counts.size); // prints: 0
counts.set("apples", 3);
counts.set("pears", 5);
counts.set("apples", 4); // replace: still two entries, 'apples' keeps first position
console.log(counts.size); // prints: 2
console.log(counts.keys().join(",")); // prints: apples,pears
console.log(counts.get("apples")); // prints: 4
```

Note the second line of output: replacing `"apples"` did not move it after `"pears"`. The order is first-insertion order, permanently, until you delete and re-add.

## Getting a value back: `get(key)` and the `undefined` promise

`get(key)` returns the stored value, or `undefined` when the key is absent. That second half is a promise you must design for.

```ts
const counts = new Map<string, number>();
counts.set("apples", 3);
const apples = counts.get("apples"); // the number 3
const plums = counts.get("plums"); // undefined — no such key
console.log(apples); // prints: 3
console.log(plums === undefined ? "missing" : "present"); // prints: missing
```

In other words, `get` answers the question "what is under this label?" and honestly answers "nothing" when the box does not exist. Use the answer accordingly:

1. If a missing key is a normal possibility, test with `has` first (next section), or test the `get` result against `undefined`.
2. If a stored value could itself legitimately be... be careful here. A `Map<string, number>` never stores `undefined` as a number, so for that type, `get` returning `undefined` reliably means "absent". For a Map whose value type itself includes `undefined` (an optional value type), `get` cannot distinguish "absent" from "stored undefined" — and that is exactly what `has` is for.

Common pitfall: calling `counts.get("plums") + 1` and expecting a number. You get a nonsense result derived from `undefined`, and the bug surfaces far from its cause. Ask `has` first whenever absence is possible.

## Asking without taking: `has(key)`

`has(key)` returns `true` when the key exists and `false` when it does not. It changes nothing. It tests presence without retrieving a value.

```ts
console.log(counts.has("apples") ? "yes" : "no"); // prints: yes
console.log(counts.has("plums") ? "yes" : "no"); // prints: no
```

**The `has`-then-`get` pattern** is the idiomatic safe lookup:

```ts
if (counts.has("apples")) {
  console.log(counts.get("apples")); // prints: 3
} else {
  console.log("apples not counted yet");
}
```

Two operations, one probe each — perfectly fine, and far clearer to a reader than juggling `undefined`. A fused spelling exists in the language for the common "count this word, starting from zero" pattern:

```ts
const tally = new Map<string, number>();
const words = ["apple", "pear", "apple"];
for (const w of words) {
  tally.set(w, (tally.get(w) ?? 0) + 1);
}
console.log(tally.get("apple")); // prints: 2
console.log(tally.get("pear")); // prints: 1
```

Here `?? 0` means "use the left side, unless it is `undefined`, in which case use `0`". First sight of `apple` therefore stores `0 + 1 = 1`; second sight stores `1 + 1 = 2`. This little pattern — get-or-default, then set — is half of all real-world Map code. Learn it now.

## Removing things: `delete(key)` and `clear()`

`delete(key)` removes the entry under a key and returns `true` if an entry really was removed, `false` if the key was absent. It never errors on a missing key; it simply reports `false`. (The name `delete` is a keyword-flavoured word borrowed from JavaScript; CP3 accepts it as the method name you call.)

`clear()` removes *every* entry and returns nothing. After `clear()`, `size` is `0` and the Map is empty but fully reusable — same warehouse, all boxes carted out.

```ts
const m = new Map<string, number>();
m.set("a", 1);
m.set("b", 2);
m.set("c", 3);
console.log(m.delete("b") ? "yes" : "no"); // prints: yes
console.log(m.delete("b") ? "yes" : "no"); // prints: no — already gone
console.log(m.keys().join(",")); // prints: a,c
m.set("b", 20); // re-adding after deletion is a NEW insertion: goes to the end
console.log(m.keys().join(",")); // prints: a,c,b
m.clear();
console.log(m.size); // prints: 0
console.log(m.entries().length); // prints: 0
```

Study the third and fifth lines together: delete-then-re-add moves `"b"` to the end. That is insertion order telling the truth: this is a new box, hung in a new place.

## Walking through everything: `keys()`, `values()`, `entries()`, and `forEach`

Four ways to visit every entry. They differ in what you receive and in what they cost.

### The list makers: `keys()`, `values()`, `entries()`

Each returns an ordinary **array** (a list) built at the moment you call it:

- `m.keys()` — `K[]`, the labels in insertion order.
- `m.values()` — `V[]`, the stored values in insertion order.
- `m.entries()` — `[K, V][]`, key–value pairs in insertion order.

Because they are plain arrays, everything you already know applies: `.length`, `.join(",")`, indexing, and `for...of` loops — including destructuring a pair into two variables with `[key, value]`.

```ts
const m = new Map<string, number>();
m.set("a", 1);
m.set("b", 2);
m.set("c", 3);
console.log(m.keys().join(",")); // prints: a,b,c
console.log(m.values().join(",")); // prints: 1,2,3
console.log(m.entries().length); // prints: 3
for (const [key, value] of m.entries()) {
  console.log(key + "=" + value); // prints: a=1, then b=2, then c=3
}
for (const v of m.values()) {
  console.log(v); // prints: 1, then 2, then 3
}
```

**Snapshots, in plain words.** The arrays above are photographs taken at call time. If you change the Map afterwards, the photograph does not change. That is usually exactly what a loop wants — a stable list to walk while the warehouse itself may be edited. Chapter 6 returns to snapshot-versus-live behaviour in depth. Lists from `keys`/`values`/`entries` do not change during a loop over them.

### The walker: `forEach(callback)`

`forEach` walks the entries itself and calls your **callback** — a function you supply — once per entry. A callback is simply "a function handed to another function to be called at the right moments". For a Map, the callback receives **(value, key)** in that order — value first, key second. This order is inherited from JavaScript and surprises many people once. Memorise it: **forEach hands you the value first.**

```ts
let sum = 0;
m.forEach((v, k) => { sum = sum + v; });
console.log(sum); // prints: 6

const parts: string[] = [];
m.forEach((v, k) => { parts.push(k + ":" + v); });
console.log(parts.join(",")); // prints: a:1,b:2,c:3
```

You may declare fewer parameters than the callback is offered: `(v) => { ... }` is fine, and a named function works too. Declaring *more* parameters than a Map offers (value, key — at most two) is an error.

**`forEach` versus the list makers — when to use which.** Use `forEach` when the walk is the whole job and you are accumulating or printing as you go: no intermediate list is built. Use `keys()`/`values()`/`entries()` when you need to keep, sort, index, or pass around the list itself. One more consideration: a `forEach` walk reads the Map as it goes, so mutating the Map *inside* its own `forEach` callback is asking for confusion. If your walk needs to change the Map, snapshot with `entries()` first, walk the photograph, and apply changes after. Chapter 6 teaches that pattern properly.

## Seeding a Map at birth: `new Map<K, V>(entries)`

**Why this exists.** Rebuilding the same starting contents with a dozen `set` calls is noise. The constructor accepts a list of `[key, value]` pairs and puts them all in, in list order (later pairs for a repeated key replace earlier values, keeping the first position — exactly as if you had called `set` in sequence).

```ts
const seeded = new Map<string, number>([["apples", 3], ["pears", 5]]);
console.log(seeded.size); // prints: 2
console.log(seeded.get("pears")); // prints: 5

const rebuilt = new Map<string, number>(seeded.entries());
console.log(rebuilt.keys().join(",")); // prints: apples,pears
```

The second construction is the practical one: `entries()` of one Map seeds a brand-new, independent Map with identical contents. That is also your deliberate-copy recipe for Maps: `new Map(m.entries())` makes a new warehouse with the same boxes' contents, and the two warehouses then live separate lives. (Remember: plain assignment only aliases.)

## Grouping a list in one call: `Map.groupBy(list, callback)`

**Why this exists.** A daily chore: take a list of things and sort them into piles by some shared trait — words by first letter, orders by city, readings by day. Doing it by hand means a Map, a loop, and much ceremony. `Map.groupBy` does the ceremony for you.

**How to call it.** `Map.groupBy(list, callback)` is a **static** — a helper belonging to the `Map` name itself, called on the name, not on an instance. The callback receives each item (and may also declare the item's index and the whole list, in that order — declare any prefix you need) and returns the **key** for that item's pile. The result is a fresh `Map<K, T[]>`: each key maps to the list of items that chose it.

```ts
import console from "std/console";
import { Map } from "std/collections";

const words = ["apple", "avocado", "banana", "berry"];
const byFirst = Map.groupBy(words, (w) => w.charAt(0));
console.log(byFirst.size); // prints: 2
console.log(byFirst.get("a").length); // prints: 2
console.log(byFirst.get("b").join(",")); // prints: banana,berry
console.log(byFirst.keys().join(",")); // prints: a,b
```

Step by step:

1. The callback takes each word and returns its first character: `"a"` for both apple-words, `"b"` for both banana-words.
2. Keys appear in **first-seen order**: `"a"` is seen first, then `"b"`, so `keys()` reads `a,b`.
3. Each pile preserves **input order**: `banana` before `berry`, because that is how they arrived.

**Rules worth knowing cold:**

- The first argument must be an **array**. `groupBy` does not accept a general iterable or a Set.
- The callback must return a key — returning nothing (`void`) is a compile-time error.
- The key type `K` is whatever the callback returns. It is not restricted to strings (numbers and booleans work too, subject to the same primitive-key rule as any Map), which is exactly why this returns a Map rather than a plain record. There is a sibling, `Object.groupBy`, for the string-keyed record form; it lives with the global object helpers, outside this course.
- The result groups are ordinary arrays. `byFirst.get("a")` returns the pile list; because a pile is created for every key present, a `get` for a *seen* key never yields `undefined` — but a `get` for an unseen key still can. Keep the `has` habit.

## Key equality: what counts as "the same label"?

Two keys are the same label when they are equal under CP3's **SameValueZero** rule — JavaScript's Map rule, which you can learn as three plain facts:

1. Ordinary values compare by value: `"a"` equals `"a"`, `2` equals `2`, `true` equals `true`.
2. `NaN` (not-a-number) equals itself as a key, even though `NaN == NaN` is `false` as a numeric comparison. Without this rule, a `NaN`-keyed entry could be inserted but never found again. With it, lookup works sanely.
3. `+0` and `-0` are the same key.

In other words, one will never be surprised by a key you stored and cannot retrieve — for the primitive key types Maps accept. That restriction is itself the lesson: **Map keys must be numbers, strings, or booleans.** Object-valued keys, however tempting for "look up by this record", are refused at the type level for Maps. If your natural key is an object, derive a primitive key from it (an `id` string, say) and use that.

## One combined example: the whole Map surface

Everything from this chapter in one program. Predict each line before peeking.

```ts
import console from "std/console";
import { Map } from "std/collections";

const counts = new Map<string, number>([["apples", 3], ["pears", 5]]);
counts.set("apples", 4);
console.log(counts.size); // prints: 2
console.log(counts.get("apples")); // prints: 4
console.log(counts.has("plums") ? "yes" : "no"); // prints: no
console.log(counts.get("plums") === undefined ? "missing" : "found"); // prints: missing
console.log(counts.keys().join(",")); // prints: apples,pears
console.log(counts.values().join(",")); // prints: 4,5
console.log(counts.entries().length); // prints: 2
let total = 0;
counts.forEach((v, k) => { total = total + v; });
console.log(total); // prints: 9
console.log(counts.delete("pears") ? "yes" : "no"); // prints: yes
console.log(counts.delete("pears") ? "yes" : "no"); // prints: no
counts.clear();
console.log(counts.size); // prints: 0

const tally = new Map<string, number>();
for (const w of ["a", "b", "a"]) {
  tally.set(w, (tally.get(w) ?? 0) + 1);
}
console.log(tally.get("a")); // prints: 2

const grouped = Map.groupBy(["apple", "avocado", "banana"], (w) => w.charAt(0));
console.log(grouped.get("a").join(",")); // prints: apple,avocado
console.log(grouped.keys().join(",")); // prints: a,b
```

## Common pitfalls

1. **`get` on a missing key is `undefined`.** Ask `has` first, or test for `undefined`, before using the result as a real value.
2. **`set` returns nothing in CP3.** No chaining. One `set` per line (or per loop body).
3. **`forEach` gives (value, key), value first.** Swapping them is the classic bug; the types usually catch it, which is a benefit — let them.
4. **Replacing keeps position; delete-plus-re-add moves to the end.** If your output order suddenly changed, look for a delete in the history.
5. **Keys must be numbers, strings, or booleans.** Derive a primitive key from objects; do not expect object keys to work.
6. **Assignment aliases.** `const alias = m;` is the same warehouse. For an independent copy, seed a new Map from `m.entries()`.
7. **Do not mutate a Map inside its own `forEach`.** Snapshot with `entries()` first, walk the photograph, then change the Map.
8. **`groupBy` takes an array and a key-returning callback**, and returns `Map<K, T[]>`. A callback returning nothing is a compile error.
9. **Type arguments are required.** `new Map()` with no `<K, V>` cannot be built; CP3 tells you exactly what to write.

## Why the order guarantee matters

Insertion order is not a cosmetic feature. It is a contract: code that walks a Map in insertion order today walks it the same way tomorrow, after replacements, after deletions and re-additions you can reason about. Programs that log, diff, or replay Map contents lean on that contract. When you genuinely need sorted output, sort a *copy*: take `keys()` into an array, sort the array, then look values up by the sorted keys. The Map keeps insertion order; your sorted view is a separate, honest artefact.

## How the Map stays fast

Underneath, a Map pairs a dense hash index (key to entry) with an insertion-order list — one hash probe per lookup, values stored inline rather than per-entry allocations. That is why `set`/`get`/`has` feel constant-time even as the Map grows, and why the order list can be walked without touching the hash table. Two consequences are worth knowing. First, the hash is seeded per process (a denial-of-service defence borrowed into the runtime's bucket hashing), so bucket placement varies between runs — which is precisely why this course never lets you depend on anything but insertion order. Second, `size` and friends speak the project's count width: `number` in a `"typescript"` package, an exact unsigned integer (`usize`) in a `"native"` package. Counts never pass through floating point in native code; in practice you just read `size` and use it.

## Recap

1. `new Map<K, V>()` builds an empty warehouse; `new Map<K, V>(entries)` seeds it from pairs. Type arguments are required.
2. `set(key, value)` inserts or replaces (returns nothing in CP3); replacing keeps the entry's position.
3. `get(key)` returns the value or `undefined`. Use `has(key)` to ask without taking, and the `get`-or-default pattern `(m.get(k) ?? fallback)` for counting.
4. `delete(key)` reports whether anything was removed; `clear()` empties the Map.
5. `keys()`, `values()`, `entries()` return snapshot arrays in insertion order. `forEach` walks live, callback parameters in (value, key) order.
6. `Map.groupBy(list, callback)` groups an array into `Map<K, T[]>` with first-seen key order and input-order piles.
7. Keys are primitives compared by SameValueZero (`NaN` matches itself; `+0`/`-0` unify). Assignment aliases; `new Map(m.entries())` copies.

## Next step

A Map answers "what is under this label?". Its sibling answers a different daily question: "have I seen this before?" — with duplicates impossible by construction. In [Set: a no-duplicates list](./02-set.md) one will learn membership, deduplication, and the four set-algebra helpers for combining guest lists without double-counting anyone.
