---
title: "Collections"
---
Lists store values in order. Plain objects store named fields. Programs also require two further shapes: lookup of a value by a label, and membership recording in which each element occurs once. CP3's `std/collections` provides both shapes, together with the specialised containers treated in this chapter family.

The chapters proceed in sequence: first `Map` and `Set`, then bounded and grouped containers, then queues, stacks, heaps, and rings, then bit flags and a thread-safe map, and finally iteration over every collection.

## Definitions

1. **A collection** is a container that holds many values, with rules about how you put values in, find them, and take them out. In other words, a collection is a specially shaped box system, not just a list.
2. **A key** is a label you use to find something. Imagine labelled boxes in a warehouse: each box has a label, and the label is the key. You walk in, read a label, and open the matching box.
3. **A value** is the thing stored under a key. The label is how you ask. The value is what you get back. A **key–value pair** is one label together with the thing under it, like `"apples" → 3` ("look up `apples`, find `3`").
4. **An element** is one stored thing when there is no label — just a member of the group. A Set stores elements; a Map stores pairs.
5. **Size** is how many entries the collection currently holds. In CP3 collections you read it as a property, `collection.size`, with no parentheses. Writing `size()` as if it were a method is a common slip. It is a property. No parentheses.
6. **Insertion order** means "the order things were first put in". CP3's Map and Set remember insertion order, and walking through them visits entries in that order. If you replace a value under an existing key, the entry keeps its original position. If you delete a key and later add it again, it counts as a brand-new insertion and goes to the end.
7. **Iteration** means walking through every entry, one at a time, usually in a loop. Every iteration method is treated in [Iterators and common patterns](./06-iterators-and-common-patterns.md). In summary, `keys()`, `values()`, and `entries()` return ordinary lists to loop over, and `forEach` performs the walk.
8. **A reference value** means the collection lives in one shared place, and names point at it. If you write `const alias = myMap;`, both names point at the *same* Map. Changing it through one name changes it for the other. This is true of every collection in this course. If you need an independent copy, build a new collection and put the entries in yourself.

## The import spelling

Every example in this course begins with an explicit import from the single module specifier `"std/collections"`:

```ts
import console from "std/console";
import { Map, Set } from "std/collections";
```

There are no per-type module specifiers. You never write a separate path for Queue, or for BitSet, or for any other tool in this course. One import door, `"std/collections"`, serves the whole family:

```ts
import { Map, Set, LRUCache, Queue, Stack, PriorityQueue, RingBuffer, BitSet, MultiMap, ConcurrentMap } from "std/collections";
```

That long line is awkward, so in real programs you import only the names you use. The examples in this course do exactly that: each chapter imports just what it teaches.

One special case: `Map` and `Set` are also **ambient** — the compiler already knows them without any import, the same way it knows `String` and `Array`. So `new Map()` works in a program that never imports it. Importing them anyway, as this course does, also works. The other tools in this chapter (Queue, LRUCache, and the rest) are ambient too — the compiler declares the whole family — but importing them from `"std/collections"` is equally valid and is the spelling this course uses in its examples.

Printing works the same way it did in the Buffer course: `import console from "std/console";` gives you `console.log(...)`, the real printing idiom used throughout the CP3 tests and examples. Comments like `// prints: a,b,c` show the exact screen text.

## Choosing your tool: the whole family at a glance

Ask yourself what shape your problem has, then pick the matching row. Every row is taught properly in its own chapter; this table is only the map.

| Your problem shape | Pick | One-line picture |
| --- | --- | --- |
| Look values up by a label (word counts, prices by name, settings by key) | `Map<K, V>` | Labelled boxes: one value per label. |
| Remember which things you have seen, each at most once (unique visitors, done tasks) | `Set<T>` | A guest list with no duplicate names. |
| A lookup map that must forget its least-recently-used entries to stay within a fixed budget | `LRUCache<K, V>` | A small desk: new papers push the oldest off. |
| One label must hold *many* values (tags per post, scores per player) | `MultiMap<K, V>` | Labelled boxes, each holding a whole list. |
| Things must be handled in the order they arrived (jobs, messages) | `Queue<T>` | A checkout line: first in, first out. |
| Things must be handled in reverse order (undo history, call nesting) | `Stack<T>` | A pile of plates: last on, first off. |
| The most urgent thing must come out first, whatever order it arrived in | `PriorityQueue<T>` | Triage: most urgent patient first. |
| Only the newest few things matter; older ones are simply overwritten | `RingBuffer<T>` | A fixed-size carousel of recent items. |
| Many on/off flags, addressed by number (permissions, feature switches) | `BitSet` | A row of light switches numbered 0, 1, 2... |
| Several threads must share one map safely | `ConcurrentMap<K, V>` | Labelled boxes with a lock on the warehouse door. |

Two comparisons require separate treatment, because they are often confused.

**Map versus a plain object.** A plain object with named fields is perfect when the field names are fixed in your code — a `Settings` object with `retries` and `endpoint` will never grow surprise fields. A Map wins when the keys themselves are data: counted words from a file, prices for products you have not invented yet, results keyed by identifiers that arrive at run time. With a Map, keys can be numbers and booleans as well as strings, `size` tells you the entry count directly, and insertion order is guaranteed when you walk the entries. With an object, none of those three is a Map's clean promise. In other words: fixed shape, use an object; data-shaped keys, use a Map.

**Map versus Set.** A Set is like a Map whose values you threw away — only the question "is it in there?" remains. If you ever need to *retrieve* something by label, you need a Map. If you only need membership and uniqueness, a Set says exactly that and nothing more, and its set-algebra helpers (union, intersection, difference) exist precisely because membership questions compose. Reach for Set when duplicates are the bug you are preventing.

Common pitfall: reaching for a list and searching it by hand (`if (list.includes(x))`) when the real question is membership or lookup. A five-element list forgives that habit; a five-thousand-element list does not. The collections in this course exist so the container does the searching for you.

## Type arguments: the angle brackets you must supply

Constructions of the following forms occur throughout:

```ts
const counts = new Map<string, f64>();
const seen = new Set<string>();
const scores = new Map<string, f64>([["apples", 3], ["pears", 5]]);
```

The part in angle brackets — `<string, f64>` — is called **type arguments**: you telling CP3 "keys will be strings, values will be numbers". Supply them when you construct. A Map or LRUCache or MultiMap or ConcurrentMap needs two (key type, value type). A Set, Queue, Stack, PriorityQueue, or RingBuffer needs one (element type). A BitSet needs none. If you omit them, CP3 cannot lower your construction and reports an error explaining what to write. The type arguments are not decoration: every later `set`, `get`, and `add` call is checked against them, so a type slip is caught while you type, not while your users run it.

## The learning map for this course

Read in order. Each chapter builds on the last.

1. [Map: labelled boxes](./01-map.md) — make a Map, store and replace values, handle missing keys safely, walk entries, and group a list with `Map.groupBy`.
2. [Set: a no-duplicates list](./02-set.md) — membership tests, duplicate-proof storage, and the four set-algebra helpers.
3. [LRUCache and MultiMap](./03-lru-cache-and-multimap.md) — a self-forgetting bounded map, and a map whose labels hold whole lists.
4. [Queues, stacks, heaps and rings](./04-queues-stacks-heaps-and-rings.md) — first-in-first-out, last-in-first-out, most-urgent-first, and newest-few-kept containers.
5. [BitSet and ConcurrentMap](./05-bitset-and-concurrent-map.md) — numbered on/off flags with bulk logic, and the one thread-safe map.
6. [Iterators and common patterns](./06-iterators-and-common-patterns.md) — every way to walk a collection, spread syntax, snapshot-versus-live cautions, and the patterns in daily use.

## Two safety rules for the whole course

**Rule one: every collection is shared mutable state.** Mutating a Map through one name mutates it for every name. That is usually the point — you *want* the warehouse contents to change — but it means a careless alias can rewrite data another part of your program still trusts. Pass collections deliberately.

**Rule two: apart from `ConcurrentMap`, collections in this chapter family are not synchronisation tools.** An ordinary Map must not be mutated from several threads concurrently. `ConcurrentMap` (Chapter 5) is the single mutex-guarded exception, and it makes each individual operation atomic, not sequences of operations. The precise boundary is stated in Chapter 5.

## Recap

1. A collection is a shaped container. A key is a label; a value is what lives under the label; an element is a member with no label.
2. Import everything from the one door: `"std/collections"`. Print with `console.log` after importing `"std/console"`.
3. `size` is a property, no parentheses. Map and Set walk in insertion order; replacing keeps position, deleting and re-adding goes to the end.
4. Fixed field shape: plain object. Data-shaped keys: Map. Membership and uniqueness only: Set.
5. Always supply type arguments at construction: two for key–value maps, one for element containers, none for BitSet.
6. Assignment aliases the same collection. Copies must be built deliberately.

## Next step

The shape of the toolbox is now established. The first and most-used tool is the labelled boxes of a `Map`. [Map: labelled boxes](./01-map.md) treats storing values, handling missing keys, and why `get` returning `undefined` must be respected with `has`.
