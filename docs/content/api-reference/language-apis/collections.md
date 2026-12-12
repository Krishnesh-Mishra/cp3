---
title: Collections
---
The collection types store values with key-based or membership-based access. `Map<K, V>` associates keys with values for later lookup by key. `Set<T>` contains each element at most once and supports membership tests and set operations. The extended classes (`LRUCache`, `Queue`, `Stack`, `PriorityQueue`, `RingBuffer`, `BitSet`, `MultiMap`, `ConcurrentMap`) provide bounded, ordered and concurrent variants.

All of these types are available without an import, following TypeScript practice. `import { Map, Set } from "std/collections"` remains valid and is equivalent. Collections are reference values: assigning a binding copies the handle, not the contents. Except for `ConcurrentMap`, collections are not thread-safe synchronization primitives. The full treatment is in the [collections guide](/standard-library/12-collections); this page is a lookup table.

## `Map<K, V>` — the lookup table

| Name | Signature | Parameters | Returns | What it does |
| --- | --- | --- | --- | --- |
| `new Map()` | `new Map<K, V>(): Map<K, V>` | Both kinds in `<>` are required | `Map<K, V>` | An empty lookup table. The two kinds are the key kind and the value kind. |
| `new Map(entries)` | `new Map<K, V>(entries: [K, V][]): Map<K, V>` | A list of `[key, value]` pairs | `Map<K, V>` | A table pre-filled from pairs (for example from `Object.entries(...)` or another map's `.entries()`). General iterables are not accepted. |
| `set` | `set(key: K, value: V): void` | A key and its value | `void` | Stores the value under the key, replacing any old one. A replaced key keeps its original place in the order. |
| `get` | `get(key: K): V \| undefined` | A key | `V \| undefined` | The stored value, or `undefined` if the key is missing. Use `has` when "missing" must be told apart from a stored `undefined`. |
| `has` | `has(key: K): boolean` | A key | `boolean` | Yes if the key is in the table. |
| `delete` | `delete(key: K): boolean` | A key | `boolean` | Removes the key; answers yes if it was there. |
| `clear` | `clear(): void` | — | `void` | Removes everything. |
| `size` | `size: number` | — | `number` | How many keys are stored (an exact `usize` count in `"native"` projects). Read-only. |
| `keys` | `keys(): K[]` | — | `K[]` | All keys as a fresh list, in the order they were first added. |
| `values` | `values(): V[]` | — | `V[]` | All values as a fresh list, same order. |
| `entries` | `entries(): [K, V][]` | — | `[K, V][]` | All `[key, value]` pairs as a fresh list — handy for loops and spreading. |
| `forEach` | `forEach(callback: (value: V, key: K) => void): void` | A function to run per entry | `void` | Runs the callback for every entry. Argument order: the **value comes first**, then the key. |
| `Map.groupBy` | `Map.groupBy(list: T[], callback: (item: T, index: number, array: T[]) => K): Map<K, T[]>` | A list, and a function picking a label (any kind) per item (it may declare the item, its index, and/or the whole list) | `Map<K, T[]>` | Sorts items into piles by label and returns a table of piles. Label order is first-seen; items keep their input order inside each pile. For text labels only, `Object.groupBy` builds the record form (see [Object](./object.md)). |
| `map[key]` | read → `V \| undefined`; write → `V` | A text key | `V \| undefined` / `V` | The `Record<string, V>` spelling: `map["name"]` reads like `get("name")` (missing reads `undefined`), writing stores. Text keys only. |

```ts
const counts = new Map<string, number>();
counts.set("apples", 3);
counts.get("apples"); // 3, or undefined when missing
```

## `Set<T>` — the no-duplicates list

| Name | Signature | Parameters | Returns | What it does |
| --- | --- | --- | --- | --- |
| `new Set()` | `new Set<T>(): Set<T>` | The item kind in `<>` is required | `Set<T>` | An empty set. |
| `new Set(elements)` | `new Set<T>(elements: T[]): Set<T>` | A list of items | `Set<T>` | A set pre-filled from the list (duplicates merge into one). |
| `add` | `add(value: T): Set<T>` | An item | `Set<T>` | Puts the item in the set if it is not already there (a duplicate keeps its first position) and returns the set itself, so calls chain (`s.add(1).add(2)`). |
| `has` | `has(value: T): boolean` | An item | `boolean` | Yes if the item is in the set. |
| `delete` | `delete(value: T): boolean` | An item | `boolean` | Removes the item; answers yes if it was there. |
| `clear` | `clear(): void` | — | `void` | Empties the set. |
| `size` | `size: number` | — | `number` | How many items are in the set. Read-only. |
| `values` | `values(): T[]` | — | `T[]` | All items as a fresh list, in the order they were first added. |
| `keys` | `keys(): T[]` | — | `T[]` | Same as `values()` (the JavaScript alias): all items as a fresh list, in insertion order. |
| `entries` | `entries(): [T, T][]` | — | `[T, T][]` | All `[value, value]` pairs as a fresh list, in insertion order. |
| `forEach` | `forEach(callback: (value: T) => void): void` | A function to run per item | `void` | Runs the callback once per item, in insertion order. |
| `union` | `union(other: Set<T>): Set<T>` | Another set | `Set<T>` | A **new** set: everything in this set, then anything new from the other. Originals unchanged. |
| `intersection` | `intersection(other: Set<T>): Set<T>` | Another set | `Set<T>` | A new set with only the items present in both. |
| `difference` | `difference(other: Set<T>): Set<T>` | Another set | `Set<T>` | A new set with items that are in this set but not the other. |
| `symmetricDifference` | `symmetricDifference(other: Set<T>): Set<T>` | Another set | `Set<T>` | A new set with the items present in exactly one of the two sets: this set's items first, then the other's, each in insertion order. Originals unchanged. |
| `isSubsetOf` | `isSubsetOf(other: Set<T>): boolean` | Another set | `boolean` | Yes if every item here is also in the other set. |
| `isSupersetOf` | `isSupersetOf(other: Set<T>): boolean` | Another set | `boolean` | Yes if every item of the other set is also in this set. |
| `isDisjointFrom` | `isDisjointFrom(other: Set<T>): boolean` | Another set | `boolean` | Yes if the two sets share no items. |

## Looking through collections

- `[...set]` spreads a set into a list of its items; `[...map]` spreads a map into `[key, value]` pairs.
- `for...of` walks lists and text directly — **not** a bare map or set. Loop over the snapshot lists instead: `for (const v of set.values())`, `for (const [k, v] of map.entries())`.
- Order is insertion order. Deleting then re-adding a key moves it to the end; changing a value does not move its key. For value-based order, sort a copied list.
- The type `Record<string, V>` (a plain text-keyed record) is really a `Map<string, V>` underneath — `Object.fromEntries` builds one, `Object.groupBy` groups into one. See [Object](./object.md).
- Map keys must be simple hashable values: numbers, strings, or booleans (in `"native"` projects, the exact-width integer kinds count too); object-valued keys are refused at the type level — derive a primitive key (such as an id string) instead. Keys compare by SameValueZero: `NaN` matches itself as a key, and `+0`/`-0` are the same key. Set elements are more permissive: objects and class instances may be elements, held by identity (the same reference counts once; two look-alike distinct references count twice), while primitive elements compare by value under the same SameValueZero rule.

## The extended family (also no import needed)

| Name | Signature | Parameters | Returns | What it does |
| --- | --- | --- | --- | --- |
| `LRUCache` | `new LRUCache<K, V>(capacity: number): LRUCache<K, V>` | The maximum number of entries | `LRUCache<K, V>` | A lookup table with a size cap: `set`/`get` mark a key as recently used, and when the table overflows, the least-recently-used entry is thrown out. Handy for caches. Members: `set(key, value): void`, `get(key): V \| undefined`, `has(key): boolean` (does not refresh recency), `delete(key): boolean`, `clear(): void`, `keys(): K[]` (most-recently-used first), read-only `size` and `capacity`. |
| `Queue` | `new Queue<T>(): Queue<T>` | The item kind | `Queue<T>` | A first-in-first-out queue: `enqueue(value: T): void` joins the back, `dequeue(): T \| undefined` takes from the front, `peek(): T \| undefined` looks at the front without taking, `clear(): void`, `isEmpty(): boolean`, read-only `size`. "Empty" answers are `undefined`. |
| `Stack` | `new Stack<T>(): Stack<T>` | The item kind | `Stack<T>` | A last-in-first-out pile, like plates: `push(value: T): void` puts on top, `pop(): T \| undefined` takes from the top, `peek(): T \| undefined` looks at the top, `clear(): void`, `isEmpty(): boolean`, read-only `size`. |
| `PriorityQueue` | `new PriorityQueue<T>(comparator?): PriorityQueue<T>` | Optional "who outranks whom" rule | `PriorityQueue<T>` | A heap that returns the most urgent item first: `push(value: T): void`, `pop(): T`, `peek(): T`. By default the smallest item (by `<`) is most urgent; a comparator `(a, b) => boolean` says "a outranks b". Unlike the queue/stack, `pop`/`peek` on an empty heap **throw** instead of answering `undefined`. Items of equal urgency come out in no particular order. |
| `RingBuffer` | `new RingBuffer<T>(capacity: number): RingBuffer<T>` | The fixed capacity | `RingBuffer<T>` | A circular buffer of exactly `capacity` slots: `push(value: T): void` overwrites the oldest item when full, `pop(): T \| undefined` takes the oldest, `peek(): T \| undefined` looks at the oldest, `clear(): void`, read-only `size`, `capacity`, `isFull`. |
| `BitSet` | `new BitSet(): BitSet` / `new BitSet(size: number): BitSet` | Optional starting size (in bits) | `BitSet` | A set of bits addressed by numeric index: `set(index): void` switches on (growing as needed), `clear(index): void` switches off, `get(index): boolean` reads one, `count(): number` counts the on-switches, and `and(other)`, `or(other)`, `xor(other)` combine two sets into fresh ones. No type arguments; positions are plain numbers. |
| `MultiMap` | `new MultiMap<K, V>(): MultiMap<K, V>` | Key and value kinds | `MultiMap<K, V>` | A lookup table where each key holds a *list* of values: `add(key, value): void`, `get(key): V[]` (empty list when absent), `has(key): boolean`, `delete(key): boolean` (removes the key and its list), `clear(): void`, read-only `size` (number of distinct keys). |
| `ConcurrentMap` | `new ConcurrentMap<K, V>(): ConcurrentMap<K, V>` | Key and value kinds | `ConcurrentMap<K, V>` | A lookup table that several threads may use at once: each single operation (`set`, `get`, `has`, `delete`, `size`) is atomic, but a `has` followed by a `get` is two operations and another thread can slip in between. No ordering guarantee across threads. Its surface is deliberately only those five members — there is no `clear`, `keys`/`values`/`entries`, or `forEach`. |

Sizes (`size`, `capacity`, and `BitSet` indexes/counts) are exact `usize` counts in `"native"` projects and plain `number` in `"typescript"` projects.

## Related pages

- [Collections guide](/standard-library/12-collections)
- [Object](./object.md) — `Object.fromEntries`, `Object.groupBy`
- [Array](./array.md) — spreading collections into lists
