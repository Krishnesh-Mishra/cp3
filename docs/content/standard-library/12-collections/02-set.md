---
title: "Set: a no-duplicates list"
---
A CP3 `Set` is a container without duplicates: an element is either present or absent, each element is stored at most once, and membership can be tested directly. This chapter treats membership, deduplication, and the algebra for combining sets — the four helpers that make a Set preferable to a hand-cleaned list for this purpose.

## Definitions

1. **An element** is one thing stored in a Set. Sets have no keys and no values — just elements that either are in, or are not in.
2. **Membership** means "is this element currently stored?". `has` is the membership question.
3. **Deduplication** means removing repeats so each element remains once. A Set deduplicates for free, as you add.
4. **Set algebra** means the standard combining questions about two sets: everyone on either list (**union**), everyone on both (**intersection**), everyone on mine but not yours (**difference**), and the yes-or-no "**is mine entirely inside yours?**" (**subset**). A *subset* is a set whose every element also lives in the other set.

## Making a Set and adding to it: `add(value)`

**Why this exists.** The core Set promise: an element is stored at most once. You state your intention with `add`, and the Set enforces uniqueness for you.

**How it works, step by step:**

1. `new Set<T>()` builds an empty guest list. One type argument: the element type.
2. `seen.add(value)` writes the name down — unless it is already there, in which case nothing changes. Adding a duplicate is not an error; it is a no-op that keeps the element's **first position**.
3. `add` returns `void` in CP3. Like Map's `set`, it does not hand back the Set, so no chaining. (JavaScript's `add` returns the Set itself; CP3's deliberately does not. Write separate lines.)

```ts
import console from "std/console";
import { Set } from "std/collections";

const seen = new Set<string>();
console.log(seen.size); // prints: 0
seen.add("request-42");
seen.add("request-42"); // already on the list: ignored, position kept
seen.add("request-43");
console.log(seen.size); // prints: 2
console.log(seen.values().join(",")); // prints: request-42,request-43
```

That second `add` demonstrates the defining property of the tool. A list accepts duplicates unless the program checks for them; a Set rejects duplicates by construction.

## Asking who is on the list: `has(value)`

`has` returns `true` or `false`, changes nothing, and is usually the entire reason a Set exists in a program: fast, honest membership tests.

```ts
if (seen.has("request-42")) {
  console.log("already processed");
} // prints: already processed
console.log(seen.has("request-99") ? "yes" : "no"); // prints: no
```

**The seen-before pattern** — the most common Set idiom in real programs — decides once whether to do work:

```ts
const processed = new Set<string>();
function handleOnce(id: string): boolean {
  if (processed.has(id)) {
    return false; // seen before: skip the work
  }
  processed.add(id);
  console.log("handling " + id);
  return true;
}
console.log(handleOnce("job-1") ? "ran" : "skipped"); // prints: handling job-1, then ran
console.log(handleOnce("job-1") ? "ran" : "skipped"); // prints: skipped
```

The pattern is: test with `has` first, and call `add` only when the element is genuinely new. Adding first and asking later destroys the information required. The order matters; ask, then add.

## Seeding with automatic deduplication: `new Set<T>(elements)`

**Why this exists.** You have a list that *probably* contains repeats — user input, file contents, merged logs — and you want the guests, once each, in first-seen order. Hand-cleaning a list into uniqueness is a chore everyone gets subtly wrong.

**How it works.** Pass an array to the constructor. Every element is added in order; repeats are absorbed silently, first positions kept. In other words, construction *is* deduplication.

```ts
const s = new Set<number>([1, 1, 2, 3, 3]);
console.log(s.size); // prints: 3
console.log(s.values().join(",")); // prints: 1,2,3
```

Common pitfall: constructing `new Set` from a list and then *also* filtering the list by hand "just in case". Trust the tool you just built. The constructor's deduplication is the feature.

## Removing names: `delete(value)` and `clear()`

`delete(value)` removes an element and returns `true` if it was present, `false` otherwise. Missing values are not errors; they answer `false`. `clear()` empties the whole list and returns nothing; the Set remains usable afterwards.

```ts
const s = new Set<string>(["a", "b", "c"]);
console.log(s.delete("b") ? "yes" : "no"); // prints: yes
console.log(s.delete("b") ? "yes" : "no"); // prints: no
console.log(s.values().join(",")); // prints: a,c
s.add("b"); // a fresh insertion: goes to the end
console.log(s.values().join(",")); // prints: a,c,b
s.clear();
console.log(s.size); // prints: 0
```

Notice the same insertion-order story as Maps: delete-then-re-add is a new arrival at the end of the queue, not a resurrection in the old chair.

## Walking the list: `values()` and `forEach`

`values()` returns the elements as an ordinary array in insertion order — a snapshot, taken at call time. `forEach(callback)` walks the Set itself, calling your callback once per element with the element as its single argument, in insertion order.

```ts
const s = new Set<number>([3, 1, 2]);
console.log(s.values().join(",")); // prints: 3,1,2
let total = 0;
s.forEach((v) => { total = total + v; });
console.log(total); // prints: 6
for (const v of s.values()) {
  console.log(v); // prints: 3, then 1, then 2
}
```

Honest notes, same as for Maps: the array from `values()` is a photograph; it will not shift if you later edit the Set. And do not edit a Set from inside its own `forEach` callback — if the walk must change membership, walk the snapshot from `values()` and apply changes after the loop. Chapter 6 develops the full iteration story, including the spread form `[...s]` that yields the same elements as an array literal.

Set elements, unlike Map keys, may be objects, class instances, and arrays, held by identity: the *same* object reference counts as the same element, while two look-alike but distinct objects count as two. Use primitive elements when value equality is what you mean; use identity elements only when sameness-of-object is genuinely your rule.

## Combining lists: `union`, `intersection`, `difference`, `isSubsetOf`

**Why these exist.** Membership questions compose. "Everyone invited to either party", "guests on both lists", "my guests whom you did not invite" — checking each name by hand with `has` works, but four named helpers say the intent out loud and keep the original lists untouched.

**How each works, precisely.** All three combining helpers return a **fresh** Set and leave both operands exactly as they were. Order always follows the **receiver** (the Set the method is called on):

- `a.union(b)` — every element of `a`, in `a`'s order, followed by elements of `b` that `a` did not already have, in `b`'s order.
- `a.intersection(b)` — elements of `a` that are also in `b`, in `a`'s order.
- `a.difference(b)` — elements of `a` that are *not* in `b`, in `a`'s order.
- `a.isSubsetOf(b)` — `true` exactly when every element of `a` is also in `b`. (Subset means "entirely contained". An empty Set is a subset of every Set, because it makes no promise it can break.)

```ts
import console from "std/console";
import { Set } from "std/collections";

const a = new Set<number>([1, 2, 3]);
const b = new Set<number>([2, 3, 4]);
console.log(a.union(b).values().join(",")); // prints: 1,2,3,4
console.log(a.intersection(b).values().join(",")); // prints: 2,3
console.log(a.difference(b).values().join(",")); // prints: 1
console.log(a.isSubsetOf(b) ? "yes" : "no"); // prints: no
console.log(new Set<number>([1, 2]).isSubsetOf(new Set<number>([1, 2, 3, 4])) ? "yes" : "no"); // prints: yes
console.log(a.values().join(",")); // prints: 1,2,3 — unchanged
console.log(b.values().join(",")); // prints: 2,3,4 — unchanged
```

Verify the union order by hand, because the order is often guessed backwards: start with my list `1,2,3`. Walk your list `2,3,4`: `2` and `3` are already written down, `4` is new, so it is appended: `1,2,3,4`. Receiver order first, genuinely-new elements after. Intersection and difference never leave the receiver's order at all.

**What CP3 does not give you.** There are exactly these four algebra helpers. In particular, CP3 has **no** `symmetricDifference` (elements in exactly one of the two sets), **no** `isSupersetOf`, and **no** `isDisjointFrom`. Do not write calls to them expecting JavaScript's newer Set methods; CP3 will reject the unknown member. Build the missing questions from the four you have:

```ts
// Elements in exactly one set (symmetric difference), built from parts:
const onlyOne = a.difference(b).union(b.difference(a));
console.log(onlyOne.values().join(",")); // prints: 1,4

// No element in common (disjoint)?  Equivalent to an empty intersection:
console.log(a.intersection(b).size === 0 ? "disjoint" : "overlap"); // prints: overlap

// Is mine a superset of yours?  Equivalent to the subset question, swapped:
console.log(b.isSubsetOf(a) ? "yes" : "no"); // prints: no
```

Each workaround is two honest operations whose meaning you can state in one breath. That beats memorising a longer API that does not exist here.

## One combined example: the whole Set surface

Everything from this chapter in one program. Predict before peeking.

```ts
import console from "std/console";
import { Set } from "std/collections";

const seen = new Set<string>(["a", "b", "a", "c", "b"]);
console.log(seen.size); // prints: 3
console.log(seen.values().join(",")); // prints: a,b,c
console.log(seen.has("b") ? "yes" : "no"); // prints: yes
seen.add("d");
console.log(seen.values().join(",")); // prints: a,b,c,d
console.log(seen.delete("a") ? "yes" : "no"); // prints: yes
console.log(seen.delete("a") ? "yes" : "no"); // prints: no
let count = 0;
seen.forEach((v) => { count = count + 1; });
console.log(count); // prints: 3

const mine = new Set<number>([1, 2, 3]);
const yours = new Set<number>([2, 3, 4]);
console.log(mine.union(yours).values().join(",")); // prints: 1,2,3,4
console.log(mine.intersection(yours).values().join(",")); // prints: 2,3
console.log(mine.difference(yours).values().join(",")); // prints: 1
console.log(mine.isSubsetOf(yours) ? "yes" : "no"); // prints: no
console.log(seen.size); // prints: 3 — algebra never touched the operands
seen.clear();
console.log(seen.size); // prints: 0
```

## Common pitfalls

1. **`add` returns nothing in CP3.** No chaining, unlike JavaScript. Separate statements.
2. **Ask, then add.** The seen-before pattern fails if you `add` before you `has`.
3. **Duplicates are absorbed, keeping first position.** Re-adding never duplicates and never moves an element.
4. **Delete-then-re-add goes to the end.** Insertion order is about arrival, not history.
5. **Algebra helpers return fresh Sets and spare the operands.** If you need the combined result kept, assign it: `const all = a.union(b);`.
6. **Only four algebra helpers exist.** `symmetricDifference`, `isSupersetOf`, and `isDisjointFrom` are not in CP3; compose them from the four that are.
7. **Union order is receiver-first.** `a.union(b)` and `b.union(a)` contain the same elements in different orders. If order matters to you, choose the receiver deliberately.
8. **`size` is a property.** `s.size`, never `s.size()`.

## When a Set is preferable to a list with `includes`

A list answers "is it in here?" by scanning — fine at five elements, sluggish at five thousand, because every question re-walks the whole list. A Set answers by direct lookup. The rule of thumb: if you ask membership more than once, or the collection grows past "quaint", the Set is not a premature optimisation; it is the correct data structure saying so. And deduplication, which by hand is a loop-and-filter ritual everyone writes slightly differently, becomes a constructor call whose meaning a reader grasps instantly.

## How the Set stores presence

A Set is implemented as an ordered hash table with an empty payload — the same insertion-ordered machinery as Map, storing presence instead of a value. Equality is SameValueZero: `NaN` deduplicates with itself, and `+0`/`-0` unify, exactly as in JavaScript. Handle-valued elements (objects, arrays, class instances) fall back to salted identity hashing: same reference, same element; look-alike distinct references, different elements. The algebra helpers build their fresh result by walking the receiver (and, for union, then the argument), which is why receiver order is preserved without any sorting. As with Maps, `size` speaks the project count width — `number` in a `"typescript"` package, an exact unsigned integer in a `"native"` one.

## Recap

1. `new Set<T>()` / `new Set<T>(elements)` builds a no-duplicates container; the seeded form deduplicates in first-seen order.
2. `add(value)` inserts once and returns nothing in CP3. `has(value)` answers membership. Ask, then add.
3. `delete(value)` reports whether anything was removed; `clear()` empties. Delete-then-re-add arrives at the end.
4. `values()` snapshots elements into an array in insertion order; `forEach` walks with the element as its single argument.
5. `union`, `intersection`, `difference` return fresh Sets in receiver order, operands untouched. `isSubsetOf` answers containment. Nothing else exists — compose the rest.
6. Object elements are identity-based. Primitive elements compare by value.

## Next step

Maps look values up by label. Sets remember who has appeared. The next two tools combine those ideas at the edges: a Map that forgets its stalest entries to stay small, and a Map whose labels each hold a whole list. In [LRUCache and MultiMap](./03-lru-cache-and-multimap.md) one will learn bounded memory and one-to-many labels — two shapes real programs reach for weekly.
