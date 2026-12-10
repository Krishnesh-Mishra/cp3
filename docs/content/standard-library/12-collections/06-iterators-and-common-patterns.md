---
title: "Iterators and common patterns"
---
You know every container in `std/collections` now. This final chapter teaches the skill that ties them together: **walking through the entries** — visiting each one exactly once, in a predictable order, without the walk itself changing underneath you.

This chapter covers the three traversal styles CP3 collections offer (snapshot lists, `forEach` walks, and spread), the `for...of` loop forms used in CP3 programs, the insertion-order contract restated as one rule, and the mutate-safely pattern that prevents the most common iteration error.

## Definitions

1. **Iteration** means visiting every entry of a collection, one at a time, in some stated order. A **loop** is the code shape that repeats a body once per visit.
2. **An iterator-shaped list** in this course means the plain arrays returned by `keys()`, `values()`, and `entries()`: ordinary lists you can loop over with `for...of`, index, join, or hand to other functions. CP3 collections hand you arrays, not live cursor objects. That single fact explains most of this chapter.
3. **A snapshot** is a copy taken at one moment. The arrays from `keys()`/`values()`/`entries()` are snapshots: later edits to the collection do not rewrite a snapshot already taken.
4. **Spread syntax** is the `...` operator in an array literal — `[...s]` means "take everything from `s` and lay it out as array elements, in order". It is a snapshot-making shorthand with a long pedigree in CP3 code.
5. **Destructuring** means unpacking a pair into named variables in the loop header itself: `for (const [key, value] of m.entries())` pulls each `[key, value]` pair apart into two variables named `key` and `value`, for free, every lap.

## The order contract, restated once and for all

For Map and Set (the two containers whose order this chapter chiefly concerns):

1. Entries are visited in **first-insertion order**.
2. Replacing a Map value or re-adding a present Set element does **not** move the entry.
3. Deleting an entry and adding it again makes it a **new insertion at the end**.
4. Nothing is ever sorted. If you need sorted output, sort a snapshot array yourself.

LRUCache is the deliberate exception (`keys()` reports most-recently-used first, and touches reorder — Chapter 3). MultiMap promises value order within a key, not key order across keys. ConcurrentMap promises no order at all. Every other container here keeps the contract above. When in doubt, the contract for *your* container was stated in its own chapter; this chapter's walking techniques apply everywhere, the order promise applies where stated.

## Style one: snapshot lists with `for...of` — the everyday default

The arrays from `keys()`, `values()`, and `entries()` are the workhorses. Loop over them with `for...of`, which visits each element of an array in order and binds it to your loop variable:

```ts
import console from "std/console";
import { Map, Set } from "std/collections";

const counts = new Map<string, number>([["apples", 3], ["pears", 5]]);
for (const key of counts.keys()) {
  console.log(key); // prints: apples, then pears
}
for (const value of counts.values()) {
  console.log(value); // prints: 3, then 5
}
for (const [key, value] of counts.entries()) {
  console.log(key + "=" + value); // prints: apples=3, then pears=5
}

const seen = new Set<string>(["a", "b"]);
for (const item of seen.values()) {
  console.log(item); // prints: a, then b
}
```

Three reading notes. First, **loop over the returned lists, not over the collection itself**: `for (const x of counts)` is not the CP3 idiom — `for (const x of counts.entries())` is. The returned array is what `for...of` knows how to walk. Second, destructuring in the header (`[key, value]`) is doing quiet work each lap: take the pair, name its two halves. Third, because these are snapshots, the loop's list is frozen even if the body edits the collection. That frozen-ness is a feature — next section turns it into a pattern.

**Choosing among the three lists.** `keys()` when labels alone suffice (building a sorted key list, checking coverage). `values()` when only the stored things matter (summing a Set, totalling a Map's values). `entries()` when you need the pairing — which is most of the time, because real work almost always wants "this label, with its value".

## Style two: `forEach` — the collection walks itself

`forEach(callback)` visits entries in insertion order and calls your callback per entry: `(value, key)` for Map — value first, a permanent quirk to memorise — and `(value)` for Set. Use it when the walk is the whole job and no list needs to survive the loop: accumulating sums, printing as you go, building formatted strings.

```ts
const m = new Map<string, number>([["a", 1], ["b", 2], ["c", 3]]);
let sum = 0;
m.forEach((v, k) => { sum = sum + v; });
console.log(sum); // prints: 6

const names: string[] = [];
m.forEach((v, k) => { names.push(k); });
console.log(names.join(",")); // prints: a,b,c
```

A callback may declare fewer parameters than offered — `(v) => ...` alone is legal for both Map and Set — and a named function works in place of an arrow. Declaring more than offered is an error the compiler reports.

**`forEach` versus snapshot loops, decided by one question:** *must the list itself outlive the walk?* If yes (one will sort it, index it, or pass it on), take the snapshot. If no, `forEach` walks without building anything you throw away. Both visit in insertion order. Neither is "more correct"; they are two spellings of the same walk with different leftovers.

## Style three: spread — `[...s]` and `[...m]`

Spread lays a collection's contents out as array elements in one expression. Spreading a Set yields its elements in insertion order; spreading a Map yields its `[key, value]` pairs — the same contents `values()` and `entries()` would give you, spelled as an expression instead of a method call:

```ts
const s = new Set<number>([3, 1, 2]);
console.log([...s].join(",")); // prints: 3,1,2

const one = new Map<string, number>([["x", 1]]);
console.log([...one].length); // prints: 1
console.log([...one].length === 1 ? "map-ok" : "map-bad"); // prints: map-ok
```

Spread produces a fresh array — a snapshot, like the list makers. Reach for it when you are already building an array (packing arguments, merging lists: `[...a, ...b]`-style compositions over spread results) or when the expression reads more naturally than a method call. Reach for `entries()`/`values()` when the snapshot is the purpose rather than a by-product. They agree on contents and order; choose by readability at the call site.

## The golden pattern: walk the snapshot, then mutate

Now the most valuable lesson in this chapter. The bug shape: a loop that **removes entries from a collection while walking that same collection**. The collection changes during the walk; entries are skipped or visited twice depending on the timing of the edits, and the failure appears nondeterministic.

The cure is always the same two-step, whatever the container:

1. **Snapshot first.** Take `entries()` (or `values()`/`keys()`) into a list *before* the loop. The list is frozen; the collection may now change freely.
2. **Walk the photograph; apply changes to the collection.** Collect decisions during the walk (keys to delete, values to update), then apply them inside the same loop body to the live collection — or after it, if you prefer the decisions in a separate list first.

```ts
import console from "std/console";
import { Map } from "std/collections";

// Goal: remove every entry whose value is zero.
const stock = new Map<string, number>([["pens", 0], ["pads", 4], ["clips", 0], ["tape", 2]]);
for (const [key, value] of stock.entries()) { // snapshot: stable ground
  if (value === 0) {
    stock.delete(key); // safe: we are walking the photograph, not the warehouse
  }
}
console.log(stock.keys().join(",")); // prints: pads,tape
console.log(stock.size); // prints: 2
```

And the accumulation variant — transform values during a walk, storing decisions first when the new values depend on neighbours:

```ts
const prices = new Map<string, number>([["pen", 3], ["pad", 10]]);
const discounted: [string, number][] = [];
for (const [name, price] of prices.entries()) {
  discounted.push([name, price - 1]);
}
console.log(discounted.length); // prints: 2
console.log(prices.get("pad")); // prints: 10 — the original Map is untouched until you say so
```

In the first example the snapshot does double duty: it is both the loop's ground *and* the record of what was decided. In the second, the snapshot lets you build a brand-new collection (or list) from the old one's contents, which is also CP3's deliberate-copy recipe from Chapter 1: `new Map(m.entries())`. One pattern, three uses. Apply it consistently: **snapshot, walk, mutate.**

The same pattern protects `forEach` walks and LRUCache key walks (where `get` itself reorders — snapshot `keys()` before touching anything). Whenever a loop body contains `set`, `add`, `delete`, `clear`, `push` onto the walked container, or a refreshing `get` on an LRUCache, determine whether the walk is over a snapshot or over the live collection. If it is over the live collection, take a snapshot first.

## Common patterns, collected

Each pattern below is short, complete, and built only from operations earlier chapters proved. Learn to recognise the shapes; one will write them weekly.

**Counting occurrences** (the Map tally, from Chapter 1):

```ts
const tally = new Map<string, number>();
for (const word of ["red", "blue", "red"]) {
  tally.set(word, (tally.get(word) ?? 0) + 1);
}
console.log(tally.get("red")); // prints: 2
console.log(tally.size); // prints: 2
```

**Deduplicating a list** (the Set constructor, Chapter 2):

```ts
const unique = new Set<string>(["a", "b", "a", "c", "b"]);
console.log(unique.values().join(",")); // prints: a,b,c
```

**Removing zeroes / filtering a Map** (snapshot-then-delete, above):

```ts
const stock = new Map<string, number>([["pens", 0], ["pads", 4]]);
for (const [k, v] of stock.entries()) {
  if (v === 0) stock.delete(k);
}
console.log(stock.keys().join(",")); // prints: pads
```

**Sorting by key** (sort the snapshot, never the Map):

```ts
const m = new Map<string, number>([["pear", 2], ["apple", 9], ["fig", 5]]);
const sortedKeys = m.keys();
sortedKeys.sort();
console.log(sortedKeys.join(",")); // prints: apple,fig,pear
for (const k of sortedKeys) {
  console.log(k + ":" + m.get(k)); // prints: apple:9, fig:5, pear:2
}
```

Note the honesty of that pattern: the Map's insertion order is untouched (`pear, apple, fig` if you walk `m` directly). The sorted view is a separate array you built for display. Collections keep their contract; your views keep theirs.

**Merging two Sets' contents for display** (union preserves receiver-first order, Chapter 2):

```ts
const a = new Set<string>(["x", "y"]);
const b = new Set<string>(["y", "z"]);
console.log(a.union(b).values().join(",")); // prints: x,y,z
```

**Processing a Queue until empty** (the drain loop):

```ts
import { Queue } from "std/collections";
const q = new Queue<number>();
q.enqueue(1);
q.enqueue(2);
while (!q.isEmpty()) {
  console.log(q.dequeue()); // prints: 1, then 2
}
```

**Grouping finished data in one pass** (`Map.groupBy`, Chapter 1):

```ts
import { Map } from "std/collections";
const words = ["apple", "avocado", "banana"];
const byFirst = Map.groupBy(words, (w) => w.charAt(0));
console.log(byFirst.get("a").join(",")); // prints: apple,avocado
```

## Common pitfalls

1. **Loop over returned lists, not the collection.** `for (const [k, v] of m.entries())` is the idiom; `m` itself is not the loop target.
2. **Walking live state while mutating it skips entries.** Snapshot with `entries()`/`values()`/`keys()` (or spread) first; mutate during or after the walk over the photograph.
3. **Map `forEach` hands you (value, key).** Value first. The compiler catches most swaps; your attention catches the rest.
4. **Snapshot lists are photographs.** They do not see later edits — by design. If you need fresh contents, call the list maker again.
5. **Insertion order is not sorted order.** Sort a snapshot array when display order must be alphabetical or numeric; leave the collection's own order alone.
6. **Delete-then-re-add moves an entry to the end; replace keeps its place.** Output-order surprises almost always trace back to a delete in the history.
7. **Spread is a snapshot too.** `[...s]` freezes contents at evaluation time, in insertion order (Set elements; Map pairs).
8. **LRUCache walks reorder as you touch.** Snapshot `keys()` before a refreshing walk, or the ground moves by your own footsteps.

## Why CP3 returns arrays instead of cursors

Many languages offer a live iterator object that steps through a collection on demand. CP3's collections instead materialise ordinary arrays at call time. That choice provides three properties. The photograph cannot be invalidated by edits made during the walk. The list is a first-class value: you can sort it, slice it, count it, pass it to functions, or throw it away, with array skills you already own. And the cost is honest and visible — a list is built when you ask for one, never secretly on every lap. When programs grow large, `forEach` remains the zero-leftover spelling for walks that need no keepsake. Snapshots for decisions, `forEach` for pure visits: that is the whole philosophy.

## Snapshot costs and tombstone compaction

Underneath, `keys()`/`values()`/`entries()` walk the insertion-order vector and materialise a fresh array per call — which is why they are snapshots, and why their cost is linear in the entry count. `forEach` walks the same order vector without materialising anything. Spread lowers to the same materialisation in expression form. The Map's order vector uses tombstone slots for deletions, compacted lazily only when tombstones outnumber live entries, so delete-heavy workloads stay amortised-cheap without disturbing the visible order. None of this is observable except through the contracts above — by design. The one observable consequence worth remembering: repeated `entries()` calls in a hot loop allocate repeatedly; if you walk often, walk with `forEach`, and if you snapshot often, keep the snapshot and reuse it deliberately.

## Recap

1. Walk Map/Set entries in **first-insertion order**; replacement keeps place, delete-plus-re-add goes to the end, nothing sorts itself.
2. The everyday idiom loops over snapshot arrays: `for (const [k, v] of m.entries())`, `for (const v of s.values())`. Destructuring unpacks pairs in the header.
3. `forEach` walks without leftovers — Map callback `(value, key)`, Set callback `(value)`. Fewer declared parameters are fine.
4. Spread `[...s]` / `[...m]` snapshots elements/pairs as an expression, same order, same contents as `values()`/`entries()`.
5. **Snapshot, walk, mutate.** Never edit a collection from a walk over its live self; walk the photograph and apply changes to the live collection.
6. Sort snapshot arrays for sorted views; the collection keeps insertion order regardless.

## Course complete — where to go next

The collections course is complete: labelled boxes, guest lists, bounded caches, grouped trays, lines, piles, triage desks, carousels, flag rows, and the one lockable warehouse — plus the walking discipline that keeps every one of them honest. Pair this chapter family with the neighbouring [std/data course](/standard-library/11-buffer/) when your programs need to organise values *and* move their bytes. The labelled boxes, the sealed parcels, and the rows of byte boxes are the three shapes under almost every program. They should be used deliberately.
