---
title: Other Collections
---
## What this lesson covers

`Map` and `Set` ([Maps and Sets](./08-maps-and-sets.md)) are the everyday collections. CP3 also declares eight more, all **ambient** like them — usable with `new` and as annotation spellings with no import, and equally importable from `"std/collections"`. Each answers a different shape of question: bounded lookup, many values per key, arrival order, reverse order, urgency order, newest-few-kept, numbered flags, and one thread-safe map.

This page is the map of the family: what each type is for, its type arguments, and its empty-container behaviour. Member lists are taught in the standard library's [Collections chapter](/standard-library/12-collections).

## The family at a glance

| Type | Type arguments | Your question | Picture |
| --- | --- | --- | --- |
| `LRUCache<K, V>` | key, value | A lookup map that must forget its least-recently-used entries to stay within a fixed budget | A small desk: new papers push the oldest off |
| `MultiMap<K, V>` | key, value | One label must hold *many* values (tags per post, scores per player) | Labelled boxes, each holding a whole list |
| `ConcurrentMap<K, V>` | key, value | Several threads must share one map safely | Labelled boxes with a lock on the warehouse door |
| `Queue<T>` | element | Things must be handled in the order they arrived (jobs, messages) | A checkout line: first in, first out |
| `Stack<T>` | element | Things must be handled in reverse order (undo history, call nesting) | A pile of plates: last on, first off |
| `PriorityQueue<T>` | element | The most urgent thing must come out first, whatever order it arrived in | Triage: most urgent patient first |
| `RingBuffer<T>` | element | Only the newest few things matter; older ones are simply overwritten | A fixed-size carousel of recent items |
| `BitSet` | none | Many on/off flags, addressed by number (permissions, feature switches) | A row of light switches numbered 0, 1, 2… |

Type arguments are required at construction exactly as for `Map` (`new Queue<f64>()`, never bare `new Queue()`): two for the key–value maps, one for the element containers, none for `BitSet`. Every collection here exposes `size` as a property (count of entries, no parentheses), and assignment aliases the same underlying collection — two names for one Queue see each other's changes, like arrays.

## Empty behaviour: `undefined` or a throw

The four order containers disagree about emptiness, by design:

- `Queue`, `Stack`, and `RingBuffer` answer **`undefined`** when you take from or peek at an empty container. No error — but you must check for the `undefined` before using the result.
- `PriorityQueue` **throws** when you pop or peek an empty queue. If emptiness is a normal state in your program, check `size` (or an emptiness test) first.

```ts
import console from "std/console";

const q = new Queue<f64>();
q.enqueue(10);
q.enqueue(20);
console.log(q.size);            // 2
console.log(q.dequeue());       // 10 — first in, first out
console.log(q.dequeue());       // 20
console.log(q.dequeue());       // undefined — empty, no throw
```

## One thread-safe exception

Collections are shared mutable state, and ordinary ones must not be mutated from several threads at once. `ConcurrentMap` is the single exception: each individual operation is atomic (thread-safe on its own), though a *sequence* of operations is not. It is the map to reach for when workers share lookup data; teach yourself its rules in the standard library's [Collections chapter](/standard-library/12-collections) before relying on it.

## Recap

- Eight more ambient collections answer ordered, bounded, grouped, flagged, and thread-safe questions; all are also importable from `"std/collections"`.
- Supply type arguments at construction: two for `LRUCache`/`MultiMap`/`ConcurrentMap`, one for `Queue`/`Stack`/`PriorityQueue`/`RingBuffer`, none for `BitSet`.
- `Queue`/`Stack`/`RingBuffer` answer `undefined` when empty; `PriorityQueue` throws. Check before you pop.
- Full member lists, ordering rules, and worked examples live in the standard library's [Collections chapter](/standard-library/12-collections).
