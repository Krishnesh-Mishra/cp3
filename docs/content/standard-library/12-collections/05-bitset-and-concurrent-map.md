---
title: "BitSet and ConcurrentMap"
---
The preceding chapters treated order and labels. This chapter treats two specialised containers that fit neither pattern.

A `BitSet` stores many yes-or-no flags addressed purely by number — permissions, feature switches, or records of which items among many occurred — and combines whole rows of flags in one call.

A `ConcurrentMap` has the surface of an ordinary Map but is designed to be accessed by several threads concurrently. That single difference changes the surrounding engineering rules completely, so this chapter states both the guarantees provided and the guarantees not provided.

## Definitions

1. **A flag** is one yes-or-no fact: set (on, true) or clear (off, false). In a BitSet each flag has a number called its **index**: flag `0`, flag `1`, flag `2`, and so on.
2. **A bit** is the single binary digit (one `0` or one `1`) that physically stores a flag. Sixty-four flags pack into one machine word of 64 bits — that packing is an implementation detail, but it explains why bulk operations are fast.
3. **Popcount** (in the jargon) means "count the set flags". CP3 exposes it as `count()`. In plain words: how many switches are on?
4. **A thread** is a separate line of execution inside one program — imagine several workers sharing one warehouse, each able to act at overlapping moments. CP3 programs can run work in parallel across threads.
5. **Atomic** (per operation) means an operation happens as one indivisible step with respect to other operations on the same object: nobody observes it half-done. A lock (a **mutex**, a mutual-exclusion guard) is the standard mechanism: only one thread holds it at a time, so each operation runs whole.
6. **Race** is the jargon word for trouble caused by overlapping timing: two threads act on shared state so interleaved that the result depends on scheduling luck. A race is what atomic operations exist to prevent — per operation. Sequences of operations are a different matter, as you are about to see.

## Part one: `BitSet` — numbered switches

### Building one

`new BitSet()` starts with zero addressable flags. `new BitSet(size)` starts with room for `size` flags, all off. There are no type arguments — a BitSet's elements are flags, always, so there is nothing to parameterise. That makes BitSet the odd one out in a course where every other constructor demands its angle brackets.

### Setting, asking, clearing: `set(i)`, `get(i)`, `clear(i)`

- `set(index)` turns the flag at `index` on. If `index` is at or beyond the current size, the set **grows** to include it — grow-on-demand, no error, no preallocation ceremony.
- `get(index)` answers whether the flag is on. Beyond the current size, the honest answer is `false` (a flag that was never given room is off). Never an error.
- `clear(index)` turns the flag at `index` off. Beyond the current size, it is a harmless no-op.

Common pitfall: **`BitSet.clear(index)` takes an index; Map/Set/LRUCache `clear()` takes nothing.** Same method name, opposite signatures, different containers. `flags.clear(2)` extinguishes flag `2`. `flags.clear()` with no argument is an arity error. The distinction should be noted permanently.

```ts
import console from "std/console";
import { BitSet } from "std/collections";

const flags = new BitSet();
flags.set(0);
flags.set(2);
flags.set(5);
console.log(flags.get(0)); // prints: true
console.log(flags.get(1)); // prints: false
console.log(flags.get(5)); // prints: true
console.log(flags.count()); // prints: 3
flags.clear(2);
console.log(flags.get(2)); // prints: false
console.log(flags.count()); // prints: 2
console.log(flags.get(999)); // prints: false — beyond size, simply off
flags.clear(999); // prints: (nothing — a no-op beyond size)
console.log(flags.count()); // prints: 2
```

Note that `count()` takes parentheses — it is a method, not a property, unlike `size` elsewhere. After the example above, flags `0` and `5` are on: count `2`. The `get(999)` line teaches the beyond-the-end contract: `false`, never an error, never `undefined`.

### Combining whole rows: `and`, `or`, `xor`

Bulk logic answers "combine these two rows of switches at once":

- `a.and(b)` — flags on in **both** rows are on; everywhere else off. (Think: permissions both teams granted.)
- `a.or(b)` — flags on in **either** row are on. (Everyone on either guest list.)
- `a.xor(b)` — flags on in **exactly one** row are on. (Xor is pronounced "ex-or"; it is the flags where the two rows disagree.)

Each returns a **fresh BitSet sized to the larger operand**, and neither operand changes. Combining never mutates — the same courtesy the Set algebra helpers extend, and for the same reason: surprising your operands is how shared-flag bugs are born.

```ts
import console from "std/console";
import { BitSet } from "std/collections";

const a = new BitSet();
a.set(0);
a.set(2);
a.set(5);
a.clear(2); // a now has flags {0, 5} on

const b = new BitSet();
b.set(2);
b.set(5);
b.set(7); // b has flags {2, 5, 7} on

const both = a.and(b);
console.log(both.get(5)); // prints: true — on in both
console.log(both.get(0)); // prints: false — only in a
console.log(both.count()); // prints: 1

const either = a.or(b);
console.log(either.count()); // prints: 4 — {0, 2, 5, 7}

const exactlyOne = a.xor(b);
console.log(exactlyOne.count()); // prints: 3 — {0, 2, 7}; 5 cancels out
console.log(exactlyOne.get(5)); // prints: false
console.log(exactlyOne.get(0)); // prints: true
console.log(exactlyOne.get(2)); // prints: true

console.log(a.count()); // prints: 2 — unchanged
console.log(b.count()); // prints: 3 — unchanged
```

Verify `xor` by hand once and you own it forever: flag `0` is a-only (on), flag `2` is b-only (on), flag `5` is in both (off — agreement cancels), flag `7` is b-only (on). Three flags on: `0, 2, 7`. That "agreement cancels" is the entire xor idea.

**When to reach for BitSet.** When your data is genuinely a crowd of yes-or-no facts indexed by number: which permissions does this user hold, which features are enabled, which of ten thousand sensors fired. A boolean array *can* hold those facts, but it cannot combine two rows in one honest call, and `count()` on an array is a loop you write (and rewrite) yourself. The BitSet’s bulk operations think in whole words at a time underneath, because 64 flags share one machine word.

## Part two: `ConcurrentMap<K, V>` — the map threads may share

### The problem it solves

An ordinary Map mutated by two threads at once can corrupt its own structure: two workers inserting simultaneously can interleave their internal steps disastrously. The `ConcurrentMap` wraps the same key–value idea behind a lock so that *each individual operation* — one `set`, one `get`, one `has`, one `delete`, one `size` — executes atomically with respect to all others on the same instance. One thread's operation always runs whole before another's begins.

### The surface — deliberately smaller than Map

Construction: `new ConcurrentMap<K, V>()`, no arguments, two type arguments like a Map.

Members — and the list is short on purpose:

- `set(key, value)` — insert or replace. Returns nothing, like Map's `set`.
- `get(key)` — the stored value, or `undefined` when absent. The returned value is a **copy** taken while holding the lock, so it never aliases live map state.
- `has(key)` — presence, thread-safe.
- `delete(key)` — remove; returns whether a key was actually removed, thread-safe.
- `size` — entry count, thread-safe as a point-in-time reading.

Notice what is **absent**, because these members are often expected by habit: there is **no `clear()`**, no `keys()`/`values()`/`entries()`, and no `forEach`. There is no snapshot iteration at all. A locked table whose contents could be walked without the lock would be a lock in name only. If your design needs to enumerate a shared map, collect the keys you need into your own structure under your own synchronisation — the ConcurrentMap will not do that part for you, on purpose.

```ts
import console from "std/console";
import { ConcurrentMap } from "std/collections";

const shared = new ConcurrentMap<string, number>();
shared.set("hits", 1);
console.log(shared.get("hits")); // prints: 1
console.log(shared.has("hits")); // prints: true
console.log(shared.has("misses")); // prints: false
console.log(shared.delete("hits")); // prints: true
console.log(shared.size); // prints: 0
```

Single-threaded, that behaves exactly like Map, minus the walking helpers. The difference only matters when threads overlap — which is the entire point.

### The guarantee, stated precisely — and its boundary

Here is the contract, word by word, because "thread-safe" is the most abused phrase in programming:

1. **Every member is atomic with respect to the others on the same instance.** While one thread is inside `set`, no other thread's operation on that map is part-way through. The lock sees to that.
2. **`has` followed by `get` is two separate atomic steps, not one.** Another thread may delete the key between your two calls, so the `get` can legitimately answer `undefined` even though `has` just said `true` a moment ago. This is not a bug; it is the contract announcing itself. Code that needs the pair to be indivisible must synchronise externally — with a lock of your own that wraps both calls — because the map cannot know they belong together.
3. **There is no cross-thread ordering guarantee.** Iteration order is bucket order and unspecified (unlike insertion-ordered Map), and the relative order of two threads' operations is scheduling luck. Never build logic that assumes thread A's `set` happens before thread B's `get` unless you established that ordering yourself (for example, by joining thread A before starting thread B).
4. **`size` is a point-in-time reading.** It was exact at the instant it was taken. Racing inserts may make it stale by the time you read the number — an inherent property of any concurrent counter, not a defect.

Common pitfall: treating "each operation atomic" as "my sequence of operations atomic" is expensive. Incrementing a counter as `set(k, get(k) + 1)` from two threads loses updates — both threads can read the same old value and write the same new one, and one increment vanishes. That classic lost-update race is exactly what per-operation atomicity does *not* fix. Fix it by holding your own lock across the read-modify-write, or by giving each thread its own key and combining afterwards. The ConcurrentMap's job is to keep its own house structurally sound while threads come and go; your job is to make your multi-step logic sound. Both jobs matter. Neither does the other's.

### When to reach for it — and when not to

Reach for `ConcurrentMap` when genuinely parallel threads must read and write one shared key–value store, each doing single operations whose outcomes do not depend on multi-step sequences — shared configuration lookups, per-key latest values, presence registries.

Do not reach for it as a general synchronisation device, and do not reach for it in single-threaded code hoping for magic: an ordinary Map is more direct, ordered, and walkable. An ordinary Map must never be mutated from several threads on the assumption that a ConcurrentMap elsewhere provides protection; the lock guards only its own instance. Every other collection in this course — Map, Set, Queue, Stack, and the rest — is ordinary shared mutable state from a threading point of view. (One nuance: Queue's underlying storage is built for multi-producer enqueueing; the user-visible behaviour remains sequential in normal use. See Chapter 4.)

## One combined example: flags and locks

```ts
import console from "std/console";
import { BitSet, ConcurrentMap } from "std/collections";

const rights = new BitSet();
rights.set(1); // READ
rights.set(3); // EXECUTE
console.log(rights.get(1)); // prints: true
console.log(rights.get(2)); // prints: false
console.log(rights.count()); // prints: 2

const admin = new BitSet();
admin.set(1);
admin.set(2); // WRITE
console.log(rights.and(admin).count()); // prints: 1 — READ only
console.log(rights.or(admin).count()); // prints: 3 — READ, WRITE, EXECUTE
console.log(rights.xor(admin).count()); // prints: 2 — WRITE, EXECUTE
console.log(rights.count()); // prints: 2 — operands unchanged

const shared = new ConcurrentMap<string, number>();
shared.set("worker-1-done", 1);
shared.set("worker-2-done", 1);
console.log(shared.size); // prints: 2
console.log(shared.get("worker-1-done")); // prints: 1
console.log(shared.has("worker-3-done")); // prints: false
console.log(shared.delete("worker-1-done")); // prints: true
console.log(shared.size); // prints: 1
```

## Common pitfalls

1. **`BitSet.clear(index)` takes an index; Map-style `clear()` takes none.** Same name, different containers, different signatures. The compiler will catch a bare `flags.clear()` at compile time.
2. **`BitSet.count()` takes parentheses; `size` elsewhere does not.** One method among properties. Read it as "counting is work; sizes are stored facts".
3. **BitSet `get` beyond the size is `false`, `clear` beyond the size is a no-op, `set` beyond the size grows.** No errors at the edges, by design.
4. **`and`/`or`/`xor` return fresh sets sized to the larger operand.** Operands never change.
5. **ConcurrentMap has no `clear`, no iteration helpers, no `forEach`.** Its surface is `set`, `get`, `has`, `delete`, `size` — deliberately.
6. **Atomic per operation is not atomic per sequence.** `has`-then-`get` and read-modify-write patterns race unless you add your own lock.
7. **ConcurrentMap order is unspecified** — bucket order, not insertion order. Do not build on it.
8. **Only ConcurrentMap is mutex-guarded.** Every other collection in this course is unsafe to mutate concurrently. Guard them yourself or keep them single-threaded.

## Why the surface shrinks under concurrency

The pattern is worth naming because it recurs everywhere in concurrent design: **the more a container promises about threading, the less it can promise about shape.** Iteration, ordering, and bulk clearing all require either holding the lock for long stretches (stalling every other thread) or exposing live internals (breaking atomicity). ConcurrentMap trades those away to keep each operation short, whole, and lock-held. When you meet a concurrent structure in any language, ask what it gave up — the answer is always visible in its method list.

## Locking and word-level flag storage

Underneath, ConcurrentMap is a plain hash map (the same SameValueZero seeded hashing as Map) behind one mutex; every public member locks exactly once and does its whole lookup-or-update inside, and `get` copies the value out under the lock so the caller never aliases mutable state. There is deliberately no atomic get-or-insert and no snapshot iteration. The BitSet, for its part, stores flags as 64-bit words: `set` grows the word vector on demand, `get`/`clear` beyond the size short-circuit, `count()` is a word-parallel popcount over all words, and `and`/`or`/`xor` combine word by word into a fresh set sized to the larger operand — which is why whole-row logic costs one pass over words, not one step per flag.

## Recap

1. `BitSet`: `new BitSet()` or `new BitSet(size)`; `set(i)` grows on demand, `get(i)` answers `false` beyond the size, `clear(i)` is a no-op beyond it; `count()` counts on-flags.
2. `and`/`or`/`xor` combine whole rows into fresh sets (both-on, either-on, exactly-one-on), operands unchanged, result sized to the larger operand.
3. `ConcurrentMap<K, V>`: `set`, `get`, `has`, `delete`, `size` — each atomic under one mutex; no `clear`, no iteration, no ordering promise.
4. Per-operation atomicity does not make sequences atomic. `has`-then-`get` can miss; read-modify-write needs your own lock.
5. Every other collection in this course is single-threaded mutable state. Only ConcurrentMap guards itself.

## Next step

Every container in `std/collections` has now been treated. One skill remains, and it is the one used daily: **walking through collections safely** — snapshots versus live walks, spread syntax, `for...of` over the returned lists, and the mutate-after-the-loop pattern that keeps iterations honest. That is [Iterators and common patterns](./06-iterators-and-common-patterns.md), the final chapter of this course.
