---
title: Collections
---
The collection types store values with key-based or membership-based access. `Map<K, V>` associates keys with values for lookup by key. `Set<T>` contains each element at most once and supports membership tests and set operations. The extended classes provide bounded caches, queues, stacks, heaps, ring buffers, bit sets, multi-valued maps and a concurrent map.

`Map` and `Set` are available without an import, following TypeScript practice, and `import { Map, Set } from "std/collections"` remains valid and equivalent. The other types (`LRUCache`, `Queue`, `Stack`, `PriorityQueue`, `RingBuffer`, `BitSet`, `MultiMap`, `ConcurrentMap`) are reached only through the one named-import door `std/collections`. There are no per-type submodules and no `std/collections/types` facade. Collections are reference values: assigning a binding shares the collection. Except for `ConcurrentMap`, collections are not thread-safe synchronization primitives.

The full treatment is in the [collections guide](/standard-library/12-collections); this page is a lookup table. The [language collections page](../language-apis/collections.md) lists the same surface; this page adds the import note and the full member tables in one place.

Number widths: a `"typescript"` project keeps `number`; a `"native"` project uses `usize` for `size` and the cache `capacity`, and `isize` for search-style results. Keys compare by content for plain values and by identity for objects; stable text or number keys are preferred over mutable objects.

## `Map<K, V>` — look values up by key

| Name | Signature | Parameters | Returns | What it does |
| --- | --- | --- | --- | --- |
| `new Map()` | `new Map<K, V>(): Map<K, V>` | Both kinds in `<>` are required | `Map<K, V>` | An empty lookup table (key kind, then value kind). |
| `new Map(entries)` | `new Map<K, V>(entries: [K, V][]): Map<K, V>` | A list of `[key, value]` pairs | `Map<K, V>` | A table pre-filled from pairs (for example `Object.entries(...)`). Not a general iterable. |
| `set` | `set(key: K, value: V): void` | A key and its value | `void` | Stores the value under the key, replacing any old one. A replaced key keeps its original place in the order. |
| `get` | `get(key: K): V \| undefined` | A key | `V \| undefined` | The stored value, or `undefined` when the key is missing (use `has` to tell "missing" from a stored `undefined`). |
| `has` | `has(key: K): boolean` | A key | `boolean` | Yes if the key is in the table. |
| `delete` | `delete(key: K): boolean` | A key | `boolean` | Removes the key; answers yes if it was there. |
| `clear` | `clear(): void` | — | `void` | Removes everything. |
| `keys` | `keys(): K[]` | — | `K[]` | All keys as a fresh list, in insertion order. |
| `values` | `values(): V[]` | — | `V[]` | All values as a fresh list, same order. |
| `entries` | `entries(): [K, V][]` | — | `[K, V][]` | All `[key, value]` pairs as a fresh list — storable, iterable and spreadable. |
| `forEach` | `forEach(callback: (value: V, key: K) => void): void` | A function to run per entry | `void` | Runs the callback for every entry. Argument order: **value first, then key**. |
| `Map.groupBy` | `Map.groupBy(list: T[], callback: (item: T, index: number) => K): Map<K, T[]>` | A list and a labelling function | `Map<K, T[]>` | Sorts items into piles by the function's label (any kind, not just text) and returns a table of piles: labels in first-seen order, items in input order inside each pile. |
| `size` | `size: number` | — | `number` | How many keys are stored. Read-only. |

## `Set<T>` — a list with no duplicates

| Name | Signature | Parameters | Returns | What it does |
| --- | --- | --- | --- | --- |
| `new Set()` | `new Set<T>(): Set<T>` | The item kind in `<>` is required | `Set<T>` | An empty set. |
| `new Set(elements)` | `new Set<T>(elements: T[]): Set<T>` | A list of items | `Set<T>` | A set pre-filled from the list (duplicates merge). |
| `add` | `add(value: T): Set<T>` | An item | `Set<T>` (itself) | Puts the item in if it is not already there (a duplicate keeps its first position) and returns the set, so calls chain (`s.add(1).add(2)`). |
| `has` | `has(value: T): boolean` | An item | `boolean` | Yes if the item is in the set. |
| `delete` | `delete(value: T): boolean` | An item | `boolean` | Removes the item; answers yes if it was there. |
| `clear` | `clear(): void` | — | `void` | Empties the set. |
| `values` | `values(): T[]` | — | `T[]` | All items as a fresh list, in insertion order. |
| `keys` | `keys(): T[]` | — | `T[]` | Same list as `values()` (an alias, as in JS). |
| `entries` | `entries(): [T, T][]` | — | `[T, T][]` | `[value, value]` pairs as a fresh list, in insertion order. |
| `forEach` | `forEach(callback: (value: T) => void): void` | A function to run per item | `void` | Runs the callback once per item, in insertion order. |
| `union` | `union(other: Set<T>): Set<T>` | Another set | `Set<T>` | A **new** set: this set's items, then anything new from the other. Originals unchanged. |
| `intersection` | `intersection(other: Set<T>): Set<T>` | Another set | `Set<T>` | A new set with only the items present in both. |
| `difference` | `difference(other: Set<T>): Set<T>` | Another set | `Set<T>` | A new set with this set's items that are not in the other. |
| `symmetricDifference` | `symmetricDifference(other: Set<T>): Set<T>` | Another set | `Set<T>` | A new set with the items present in exactly one of the two sets: this set's items first, then the other's, each in insertion order. |
| `isSubsetOf` | `isSubsetOf(other: Set<T>): boolean` | Another set | `boolean` | Yes if every item here is also in the other set. |
| `isSupersetOf` | `isSupersetOf(other: Set<T>): boolean` | Another set | `boolean` | Yes if every item of the other set is also here. |
| `isDisjointFrom` | `isDisjointFrom(other: Set<T>): boolean` | Another set | `boolean` | Yes if the two sets share no items. |
| `size` | `size: number` | — | `number` | How many items the set holds. Read-only. |

`for...of` walks lists and text, not bare collections — loop over `values()`/`entries()` instead. The type `Record<string, V>` is a `Map<string, V>` underneath (see [Object](../language-apis/object.md)); order is insertion order everywhere, and replacing a map value does not move its key.

## The extended family

| Name | Constructor | Members (what each does) |
| --- | --- | --- |
| `LRUCache<K, V>` | `new LRUCache<K, V>(capacity: number)` | A size-capped lookup table that throws out the least-recently-used entry when full: `set(key, value): void` and `get(key): V \| undefined` mark a key most-recently-used; `has(key): boolean` does not refresh recency; `delete(key): boolean`; `clear(): void`; `keys(): K[]` (most-recently-used first); read-only `size` and `capacity`. |
| `Queue<T>` | `new Queue<T>()` | A first-in-first-out line: `enqueue(value): void` joins the back; `dequeue(): T \| undefined` takes from the front; `peek(): T \| undefined` looks without taking; `clear(): void`; `isEmpty(): boolean`; read-only `size`. |
| `Stack<T>` | `new Stack<T>()` | A last-in-first-out pile: `push(value): void` puts on top; `pop(): T \| undefined` takes from the top; `peek(): T \| undefined` looks at the top; `clear(): void`; `isEmpty(): boolean`; read-only `size`. |
| `PriorityQueue<T>` | `new PriorityQueue<T>()` or `new PriorityQueue<T>(comparator)` | Always hands out the most urgent item next: `push(value): void`; `pop(): T`; `peek(): T` (both **throw** when empty). Default urgency is smallest-first (by `<`); a comparator `(a, b) => boolean` saying "a outranks b" replaces it. Equal-urgency items come out in no particular order. |
| `RingBuffer<T>` | `new RingBuffer<T>(capacity: number)` | A fixed-size circular buffer: `push(value): void` overwrites the oldest item when full; `pop(): T \| undefined` takes the oldest; `peek(): T \| undefined`; `clear(): void`; read-only `size`, `capacity`, `isFull`. |
| `BitSet` | `new BitSet()` or `new BitSet(size: number)` | A set of bits addressed by numeric index (no type arguments): `set(index): void` switches on (growing as needed); `clear(index): void`; `get(index): boolean`; `count(): number` counts the on-switches; `and(other)`, `or(other)`, `xor(other)` combine two sets into fresh ones. |
| `MultiMap<K, V>` | `new MultiMap<K, V>()` | Each key holds a *list* of values: `add(key, value): void`; `get(key): V[]` (in add order; empty list when absent); `has(key): boolean`; `delete(key): boolean`; `clear(): void`; read-only `size` (distinct keys). |
| `ConcurrentMap<K, V>` | `new ConcurrentMap<K, V>()` | A thread-safe lookup table: every single operation (`set`/`get`/`has`/`delete`/`size`) is atomic, but a `has` followed by a `get` can be interrupted by another thread. No cross-thread ordering guarantee. |

Collections are not sorted; a copied list must be sorted for value-based order. A map or set does not have plain-object field semantics; the methods above (and the `Object.*` helpers) must be used instead.

Behavior details: [collections guide](/standard-library/12-collections/)
