---
title: "LRUCache and MultiMap"
---
A Map associates one value with each label and grows without limit. This chapter treats two specialised variants, each addressing a specific limitation of that behaviour.

An ordinary Map grows without bound. A cache that retains every label it has seen eventually retains more than the available budget permits. The `LRUCache` fixes a maximum size and removes the least recently used entry whenever room is required.

In some programs one label requires *many* values — all tags on a post, or all scores of a player. A plain Map requires a hand-managed list inside every box for this purpose. The `MultiMap` maintains that list.

## Definitions

1. **Capacity** is the maximum number of entries a bounded container may hold. An `LRUCache` is born with a fixed capacity and never exceeds it.
2. **Evict** means "throw out to make room". When an `LRUCache` at capacity must store a new key, it evicts one old entry. Evicted means gone: `get` on it returns `undefined` from then on, until stored again.
3. **Least recently used** (the words behind the name `LRU`) means "the entry that has gone the longest without being touched". Touching means a successful `set` or `get` on that key. The untouched-longest entry is always the eviction victim.
4. **Most recently used first** is the order `LRUCache.keys()` reports: the freshest key first, the stalest last. It is the exact reverse of a Map's insertion order, and it changes as you touch keys. Expect that; it is the point.

## Part one: `LRUCache<K, V>` — the map that forgets on purpose

### Building one, and the two properties

`new LRUCache<K, V>(capacity)` takes exactly one constructor argument: the capacity, a whole number of entries. It is one of only two containers in this course whose constructor *requires* an argument (the other is RingBuffer, Chapter 4) — an unbounded LRUCache would contradict its own purpose, so CP3 makes you state the budget up front.

Two read-only properties tell you the budget and the spend: `size` (entries currently held) and `capacity` (the maximum). Neither takes parentheses.

### Storing and fetching: `set` and `get` both count as touching

`set(key, value)` stores as you would expect from a Map — with one extra consequence. Whether the key is new or already present, `set` marks that key **most recently used**. If storing a new key pushes the count past capacity, the least recently used entry is evicted immediately, in the same call.

`get(key)` also marks the key most recently used, and returns the value or `undefined` for a missing (or evicted) key. That marking side-effect is the entire personality of the type: *reading refreshes*. A key you keep reading stays young; a key you ignore grows stale and eventually gets evicted.

```ts
import console from "std/console";
import { LRUCache } from "std/collections";

const cache = new LRUCache<string, number>(2);
console.log(cache.capacity); // prints: 2
console.log(cache.size); // prints: 0
cache.set("a", 1);
cache.set("b", 2);
console.log(cache.size); // prints: 2
console.log(cache.get("a")); // prints: 1 — and 'a' is now most recently used
cache.set("c", 3); // over capacity: evicts 'b', the least recently used
console.log(cache.has("b") ? "yes" : "no"); // prints: no
console.log(cache.has("a") ? "yes" : "no"); // prints: yes
console.log(cache.has("c") ? "yes" : "no"); // prints: yes
console.log(cache.keys().join(",")); // prints: c,a
```

Walk the eviction slowly, because it is the lesson: after `set("a")` then `set("b")`, the order from freshest is `b, a`. The `get("a")` touches `a`, promoting it ahead of `b`: order `a, b`. Storing `"c"` would make three entries in a two-entry cache, so the stalest (`b`) is evicted at once. Final order: `c` (just stored), then `a`. The `keys()` line proves it: `c,a`.

Common pitfall: forgetting that `get` refreshes. Programmers porting mental models from plain Maps assume reads are pure. Here reads are touches, and touches decide who survives. That is not a side-effect to fear; it is the mechanism to exploit — read the things you want kept alive.

### Asking without touching: `has`, and the removing pair

`has(key)` reports presence **without** affecting eviction order. Checking never refreshes. That asymmetry is deliberate and useful: you can inspect the cache freely without disturbing who is stale.

```ts
console.log(cache.has("a")); // prints: true (and 'a' is NOT refreshed by this)
```

`delete(key)` removes an entry and returns whether one was present. `clear()` empties the cache (size `0`), keeping the same capacity for future use. There is no `values()` or `entries()` on an LRUCache, and no `forEach` — the surface is exactly `set`, `get`, `has`, `delete`, `clear`, `keys`, `size`, `capacity`. If you need to dump every value, walk `keys()` and `get` each one — keeping in mind that the `get`s themselves reorder the cache as you go, so snapshot the key list first if the order matters to you.

### Edge cases, learned once

1. **Replacement also refreshes.** `set` on an existing key updates its value *and* promotes it to most-recently-used, without evicting anyone (the count did not grow).
2. **Capacity zero holds nothing.** Every store immediately evicts itself, so `size` stays `0` and every `get` misses. A zero-capacity cache is a valid, if useless, configuration — treat it as "caching disabled".
3. **Evicted keys are simply absent.** No tombstones, no errors: `has` says `false`, `get` says `undefined`, exactly as if never stored.
4. **`keys()` order is alive.** It shows most-recently-used first *at the moment you call it*, and your own `get` calls during a walk will reorder later entries. Snapshot first when that matters.

**When to reach for LRUCache.** Reach for it when the data is a cache by nature: fetched pages, computed results, session lookups — anything where "recently used" predicts "will be used again", and where forgetting the stalest entry is harmless because it can be recomputed or re-fetched. Do not reach for it when losing an entry would lose *data* you cannot recreate; that is what an ordinary Map is for.

## Part two: `MultiMap<K, V>` — one label, many values

### The problem it solves, in a picture

A plain Map box holds one thing. Suppose the box labelled `"a"` must hold every score belonging to player `a`: `1`, then `2`, then more. With a Map you would store a hand-managed list in the box, fetch the list on every update, append, and put it back — ceremony, and a fresh chance to forget the put-back. A MultiMap is the warehouse where each labelled box is *already* a tray that collects every item handed to it under that label.

### `add(key, value)` — appending to the tray

`add` appends a value to the list under a key, creating the tray on first use. Values under one key keep **add order**: first added, first in the returned list. (Across *different* keys there is no promised order — see the pitfalls below.)

```ts
import console from "std/console";
import { MultiMap } from "std/collections";

const grouped = new MultiMap<string, number>();
grouped.add("a", 1);
grouped.add("a", 2);
grouped.add("b", 3);
console.log(grouped.size); // prints: 2 — distinct KEYS, not pairs
console.log(grouped.get("a").join(",")); // prints: 1,2
console.log(grouped.get("b").join(",")); // prints: 3
```

Notice `size` is `2`, counting keys (`a` and `b`), not the three pairs stored. That is the MultiMap's definition of size, and forgetting it produces confident wrong arithmetic. If you need the pair count, you must count the lists yourself.

### `get(key)` — always a list, never `undefined`

Here is the MultiMap's friendliest difference from Map. `get(key)` returns **all** values under the key as an array — and for an absent key, an **empty array**. Never `undefined`. You can always call `.length`, `.join(",")`, or loop over the result without a single guard:

```ts
console.log(grouped.get("missing").length); // prints: 0
console.log(grouped.get("missing").join(",")); // prints: (nothing — empty text)
for (const v of grouped.get("a")) {
  console.log(v); // prints: 1, then 2
}
```

The returned array is a **copy** of the tray's contents. Pushing onto it does not add to the MultiMap. To add, use `add` — the only door in. That copy discipline is what keeps the internal tray safe from outside hands.

### `has`, `delete`, `clear`, and `size`

- `has(key)` — `true` when the key has a tray (that is, at least one value was added and none removed since).
- `delete(key)` — removes the key and **all** its values at once; returns `true` if the key existed. There is no remove-one-value operation; the tray goes whole.
- `clear()` — removes every key and every value.
- `size` — the number of distinct keys currently present.

```ts
console.log(grouped.has("a")); // prints: true
console.log(grouped.has("missing")); // prints: false
console.log(grouped.delete("a")); // prints: true
console.log(grouped.has("a")); // prints: false
console.log(grouped.get("a").length); // prints: 0
console.log(grouped.size); // prints: 1 — only 'b' remains
grouped.clear();
console.log(grouped.size); // prints: 0
```

**When to reach for MultiMap.** Reach for it when grouping-by is the natural shape of your data and the groups grow incrementally: tags accumulating on posts, attempts accumulating per student, events accumulating per user. Compare `Map.groupBy` from Chapter 1, which builds all groups in one pass from a finished list; MultiMap is for groups that accrete over time, one `add` at a time. If you find yourself hand-managing a list inside every Map value, replace that pattern with a MultiMap and delete the ceremony.

## One combined example: bounded memory and grouped trays

```ts
import console from "std/console";
import { LRUCache, MultiMap } from "std/collections";

const cache = new LRUCache<string, number>(2);
cache.set("a", 1);
cache.set("b", 2);
console.log(cache.get("a")); // prints: 1 (touches 'a')
cache.set("c", 3); // evicts 'b'
console.log(cache.has("b") ? "yes" : "no"); // prints: no
console.log(cache.keys().join(",")); // prints: c,a
console.log(cache.size); // prints: 2
console.log(cache.capacity); // prints: 2
cache.delete("a");
console.log(cache.keys().join(",")); // prints: c

const scores = new MultiMap<string, number>();
scores.add("amy", 10);
scores.add("amy", 15);
scores.add("bo", 7);
console.log(scores.get("amy").join(",")); // prints: 10,15
console.log(scores.get("nobody").length); // prints: 0
console.log(scores.size); // prints: 2
scores.delete("amy");
console.log(scores.has("amy")); // prints: false
scores.clear();
console.log(scores.size); // prints: 0
```

## Common pitfalls

1. **LRUCache `get` refreshes.** Reads decide survival. If you did not want that, you wanted a Map.
2. **LRUCache `has` does not refresh.** Inspecting is free; touching is `get`/`set` only.
3. **Capacity is fixed at construction and required.** `new LRUCache<K, V>(capacity)` — exactly one argument, always.
4. **LRUCache has no `values()`, `entries()`, or `forEach`.** Its surface is deliberately small: `set`, `get`, `has`, `delete`, `clear`, `keys`, `size`, `capacity`.
5. **MultiMap `size` counts keys, not pairs.** Three adds under two keys give `size` `2`.
6. **MultiMap `get` never returns `undefined`.** Absent keys give an empty array. Programming against `undefined` here is a leftover Map habit; drop it.
7. **MultiMap key order across different keys is not promised.** Value order *within* one key is add order; do not depend on the order trays are visited.
8. **MultiMap `get` returns a copy.** Mutating the returned list does not change the MultiMap. Use `add`.
9. **MultiMap `delete` removes the whole tray.** There is no single-value removal.

## Two kinds of forgetting

Notice the philosophical split between this chapter's pair. The LRUCache forgets *automatically*, by recency, because its contents are disposable by definition. The MultiMap forgets *never*, until told — its contents are records. Choosing between them is really answering one question: **if this entry vanished, would that be a shrug or a disaster?** Shrug: bound it with an LRUCache. Disaster: store it in a Map or MultiMap that only forgets on your explicit instruction.

## How the cache and tray tables work

Underneath, the LRUCache keeps a flat hash map from key to entry slot plus a doubly-linked list threaded through the slots by index — head is most-recently-used, tail is least — with evicted slots recycled through a free list, so a long-lived cache does not retain every key it ever held. `get` and `set` unlink and re-link at the head; eviction unlinks the tail. The MultiMap uses a power-of-two open-addressed table with one small inline vector per key (first value inline, spills only when a second value arrives), reusing the same SameValueZero hashing as Map. Both speak the project count width for `size` and `capacity`: `number` in a `"typescript"` package, an exact unsigned integer in a `"native"` one — so a capacity above the 32-bit range is preserved rather than truncated in native code.

## Recap

1. `LRUCache<K, V>(capacity)` bounds a Map: `set`/`get` mark most-recently-used, overflow evicts least-recently-used, `has` never refreshes, `keys()` reports freshest first.
2. LRUCache surface: `set`, `get`, `has`, `delete`, `clear`, `keys`, read-only `size` and `capacity`. Capacity `0` holds nothing.
3. `MultiMap<K, V>` collects a list per key: `add` appends, `get` always returns an array (empty when absent, never `undefined`), `delete` removes the whole tray, `size` counts distinct keys.
4. Within-key order is add order; across-key order is not promised. Returned lists are copies.

## Next step

Maps and caches answer "what is under this label?". The next family answers a temporal question instead: *in what order should things come out?* In [Queues, stacks, heaps and rings](./04-queues-stacks-heaps-and-rings.md) one will meet the checkout line, the plate pile, the triage desk, and the carousel — four orderings, each honest about which end things leave from.
