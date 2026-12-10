---
title: "Queues, stacks, heaps and rings"
---
The preceding chapters treated labels and membership. This chapter treats **order**: when several elements are waiting, which element is removed first?

Four containers provide four distinct answers:

- A **Queue** removes the first element to arrive.
- A **Stack** removes the last element placed on top.
- A **PriorityQueue** removes the most urgent element, regardless of arrival order.
- A **RingBuffer** retains only the newest elements; the oldest is overwritten when the ring is full.

Each container is treated in turn. Selecting among them requires identifying which removal rule a given problem specifies.

## Definitions

1. **Enqueue** means "join the back of the line". (Pronounced roughly "en-queue".) The front of the line is served first.
2. **Dequeue** means "leave from the front of the line, taken".
3. **Push** and **pop** are the Stack's verbs: push places a thing on top of the pile; pop takes the top thing off.
4. **Peek** means "look at the thing that would come out next, without taking it". Every container in this chapter offers a peek — except, as one will see, none of them lets you peek in the middle.
5. **`undefined` on empty.** Queue, Stack, and RingBuffer answer `undefined` when you dequeue, pop, or peek an empty container. No error, no crash — just `undefined`, which you must check for. The PriorityQueue is the exception: it *throws* on empty. That contrast is a design decision stated in detail below.
6. **A comparator** is a function you supply that answers one question: "of these two things, which outranks the other?" For PriorityQueue it returns `true` when its first argument should come out before its second.

## Part one: `Queue<T>` — first in, first out

Picture a checkout line at a shop. New customers join the back. The cashier serves the front. Nobody jumps the line, and nobody is served twice.

**Construction:** `new Queue<T>()` — no arguments, one type argument for the element type.

**The verbs:**

- `enqueue(value)` — join the back. Returns nothing.
- `dequeue()` — take the front element out and return it, or `undefined` when empty.
- `peek()` — return the front element *without* taking it, or `undefined` when empty.
- `clear()` — empty the line.
- `isEmpty()` — a method (with parentheses) answering whether the line holds nothing. Note the contrast with `size`, which is a property without parentheses. Confusing these two spellings is common and should be checked.
- `size` — property: how many elements are waiting.

```ts
import console from "std/console";
import { Queue } from "std/collections";

const q = new Queue<number>();
console.log(q.isEmpty()); // prints: true
q.enqueue(10);
q.enqueue(20);
q.enqueue(30);
console.log(q.size); // prints: 3
console.log(q.peek()); // prints: 10
console.log(q.peek()); // prints: 10 — peeking took nothing
console.log(q.dequeue()); // prints: 10
console.log(q.dequeue()); // prints: 20
console.log(q.size); // prints: 1
console.log(q.peek()); // prints: 30
q.clear();
console.log(q.isEmpty()); // prints: true
console.log(q.dequeue() === undefined ? "empty" : "not-empty"); // prints: empty
console.log(q.peek() === undefined ? "empty" : "not-empty"); // prints: empty
q.enqueue(40);
console.log(q.peek()); // prints: 40
console.log(q.dequeue()); // prints: 40
console.log(q.isEmpty()); // prints: true
```

Walk the middle lines slowly: two peeks both say `10` because peeking never removes. Two dequeues remove `10` then `20`, in arrival order. After `clear()`, both dequeue and peek honestly answer `undefined` — and the queue is immediately reusable, as the final three lines prove.

**When to reach for Queue.** Whenever "in the order they arrived" is the requirement: jobs waiting for a worker, messages waiting to be processed, requests waiting for answers. If your code contains a list used as "take from the beginning, append at the end", a Queue is that list grown up, with both operations stated honestly in their names.

## Part two: `Stack<T>` — last in, first out

Picture a pile of plates in a cupboard. You set each new plate on top. When you need a plate, you take the top one — the last one placed. The bottom plate waits longest of all.

**Construction:** `new Stack<T>()` — no arguments.

**The verbs** (note: `push`/`pop` here belong to the Stack, whatever habits arrays taught you):

- `push(value)` — place on top. Returns nothing.
- `pop()` — take the top element off and return it, or `undefined` when empty.
- `peek()` — look at the top without taking it, or `undefined` when empty.
- `clear()`, `isEmpty()`, `size` — exactly as on Queue.

```ts
import console from "std/console";
import { Stack } from "std/collections";

const s = new Stack<number>();
console.log(s.isEmpty()); // prints: true
s.push(10);
s.push(20);
s.push(30);
console.log(s.size); // prints: 3
console.log(s.peek()); // prints: 30 — the top is the LAST pushed
console.log(s.pop()); // prints: 30
console.log(s.pop()); // prints: 20
console.log(s.size); // prints: 1
console.log(s.peek()); // prints: 10
s.clear();
console.log(s.isEmpty()); // prints: true
console.log(s.pop() === undefined ? "empty" : "not-empty"); // prints: empty
console.log(s.peek() === undefined ? "empty" : "not-empty"); // prints: empty
```

Same numbers as the Queue example, opposite story: `10, 20, 30` went in, and `30, 20` came straight back out. That reversal is not a bug; it is the definition. Callees nest: a function calls another, which calls another, and returns unwind in reverse — a Stack. Undo history works the same way moments reverse themselves.

**When to reach for Stack.** When the most recent thing must be handled first: undo stacks, nested parsing, depth-first walks, "back" navigation. If your problem says "the last thing I touched is the next thing I need", stop simulating it with a list's end operations and name it a Stack.

## Part three: `PriorityQueue<T>` — most urgent first

Picture a hospital triage desk. Patients arrive all day. The next patient seen is not the longest-waiting, and not the newest: it is the most urgent. Severity, not arrival, decides.

**Construction:** `new PriorityQueue<T>()` for the default rule, or `new PriorityQueue<T>(comparator)` to supply your own rule.

**The default rule** is a *min-heap on `<`*: the **smallest** element (by the ordinary less-than comparison) comes out first. Min-heap is the jargon word; in plain words it just means "smallest first".

**A comparator** is a function `(a, b) => boolean` returning `true` exactly when `a` outranks `b` — when `a` should come out first. The famous consequence: `(a, b) => a > b` flips the queue into a *max-heap*, largest first, because each comparison crowns the bigger contender.

**The verbs:**

- `push(value)` — insert, keeping the highest-priority element at the front. Returns nothing.
- `pop()` — remove and return the highest-priority element. **Throws an `Error` when empty.**
- `peek()` — look at the highest-priority element without removing it. **Throws an `Error` when empty.**

And that throw is the design rebel of this chapter, so learn it as a bright line: Queue, Stack, and RingBuffer answer `undefined` on empty and never throw. PriorityQueue throws a catchable `Error` on empty `pop`/`peek`, because silently inventing a value for "the most urgent thing in an empty queue" would be a lie with consequences. If emptiness is possible in your program, guard it — and note that PriorityQueue offers no `size`, `isEmpty`, or `clear` to guard *with*: its entire surface is `push`, `pop`, `peek`. Track the count yourself, or structure the code so emptiness cannot occur at the call site.

```ts
import console from "std/console";
import { PriorityQueue } from "std/collections";

const pq = new PriorityQueue<number>();
pq.push(5);
pq.push(1);
pq.push(3);
console.log(pq.peek()); // prints: 1 — smallest first, by default
console.log(pq.pop()); // prints: 1
console.log(pq.pop()); // prints: 3
console.log(pq.pop()); // prints: 5

const urgent = new PriorityQueue<number>((a, b) => a > b);
urgent.push(5);
urgent.push(1);
urgent.push(3);
console.log(urgent.peek()); // prints: 5 — largest first, by comparator
console.log(urgent.pop()); // prints: 5
console.log(urgent.pop()); // prints: 3
console.log(urgent.pop()); // prints: 1
```

Verify the comparator line by hand once: `(a, b) => a > b` says "`a` outranks `b` when `a` is greater". The heap therefore keeps the greatest value at the front. Change the operator, change the urgency. That one character is the whole customisation.

**Two honest limits.** First, among elements where neither outranks the other, pop order is **unspecified** — a heap is not a stable sort, and equal-priority elements may emerge in any order. If ties must keep arrival order, carry the arrival order inside your elements (push pairs of priority and sequence number, comparing priority first) — that composition is yours to write. Second, the element type must support the default `<` ordering (number, string, boolean, or a native numeric type); the compiler refuses element types it cannot order, with a message saying so. Objects, arrays, and class instances cannot use the default rule, and building a custom comparator over them runs into the same representability wall — order your primitives, or order by a primitive key you extract.

```ts
// The empty-queue throw, caught like any other error:
import console from "std/console";
import { PriorityQueue } from "std/collections";

const empty = new PriorityQueue<number>();
try {
  console.log(empty.pop());
} catch (e) {
  console.log("caught: pop on an empty PriorityQueue");
} // prints: caught: pop on an empty PriorityQueue
```

**When to reach for PriorityQueue.** Scheduling by urgency, repeatedly taking the best-known candidate (cheapest route so far, highest score so far), merging streams by their next value. The tell-tale shape: one will pop many times, and each pop needs the current champion, not the oldest arrival.

## Part four: `RingBuffer<T>` — the newest few, always

Picture a carousel with a fixed number of seats — say three. Riders board in order. When a fourth person arrives and the carousel is full, the person who has ridden longest is quietly helped off to make a seat. The carousel never grows a fourth seat. It just keeps turning.

That is a RingBuffer: a **fixed-capacity** circular store in **overwrite mode**.

**Construction:** `new RingBuffer<T>(capacity)` — exactly one argument, the capacity, like LRUCache. There is no argument-free form; the seat count is the point.

**The verbs and properties:**

- `push(value)` — append as newest. When full, the oldest element is overwritten (the head seat is reused). The ring never grows and push never fails.
- `pop()` — remove and return the **oldest** element, or `undefined` when empty.
- `peek()` — return the oldest without removing, or `undefined` when empty.
- `clear()` — empty the ring (capacity unchanged).
- `size` — elements currently held (never above capacity).
- `capacity` — the fixed maximum, set at construction.
- `isFull` — a read-only boolean property (no parentheses): `true` when `size` equals `capacity`, meaning the next push will overwrite the oldest.

```ts
import console from "std/console";
import { RingBuffer } from "std/collections";

const r = new RingBuffer<number>(3);
console.log(r.capacity); // prints: 3
console.log(r.size); // prints: 0
console.log(r.isFull); // prints: false
r.push(1);
r.push(2);
r.push(3);
console.log(r.isFull); // prints: true
console.log(r.size); // prints: 3
console.log(r.peek()); // prints: 1 — oldest is 1
r.push(4); // overwrites 1; the ring still holds 3
console.log(r.size); // prints: 3
console.log(r.pop()); // prints: 2
console.log(r.pop()); // prints: 3
console.log(r.pop()); // prints: 4
console.log(r.pop() === undefined ? "empty" : "not-empty"); // prints: empty
console.log(r.isFull); // prints: false
```

Trace the overwrite with your finger: `[1,2,3]` fills the ring. `push(4)` reuses the seat of `1`, leaving `[2,3,4]` in arrival order. Three pops then yield `2, 3, 4`. The `1` is not queued anywhere; it is gone, overwritten, exactly as advertised.

Edge case worth knowing: **capacity zero** is a legal degenerate ring. It holds nothing, `isFull` is `true` (zero held equals zero capacity), and `push` is a no-op. Same "disabled" meaning as a zero LRUCache.

**When to reach for RingBuffer.** Recent-history buffers: the last N log lines, the newest sensor readings, a rolling window of samples. The tell-tale shape: you only ever care about the newest few, and the oldest may be forgotten without ceremony or error. If forgetting must be a conscious decision, you want a Queue with manual dequeue, not a Ring.

## Choosing among the four: the one-question test

Ask: *"When something leaves, which end's story matters?"*

| If the rule is... | Use | Leaving element |
| --- | --- | --- |
| First arrived, first served | `Queue<T>` | The oldest arrival |
| Last placed, first taken | `Stack<T>` | The newest arrival |
| Most urgent/smallest by value | `PriorityQueue<T>` | The highest-priority element |
| Only the newest few survive | `RingBuffer<T>` | The oldest, overwritten or popped |

Common pitfall: using a Queue where a Stack was meant (or vice versa) because both "store things in order". Order is not one idea; it is four different promises about which end leaves. Name the promise your problem makes, then pick the container that makes exactly that promise.

## One combined example: all four orderings

```ts
import console from "std/console";
import { Queue, Stack, PriorityQueue, RingBuffer } from "std/collections";

const q = new Queue<string>();
q.enqueue("first");
q.enqueue("second");
console.log(q.dequeue()); // prints: first
console.log(q.peek()); // prints: second

const st = new Stack<string>();
st.push("first");
st.push("second");
console.log(st.pop()); // prints: second
console.log(st.peek()); // prints: first

const pq = new PriorityQueue<number>();
pq.push(9);
pq.push(2);
pq.push(7);
console.log(pq.pop()); // prints: 2
console.log(pq.peek()); // prints: 7

const ring = new RingBuffer<string>(2);
ring.push("old");
ring.push("mid");
ring.push("new"); // overwrites "old"
console.log(ring.size); // prints: 2
console.log(ring.pop()); // prints: mid
console.log(ring.pop()); // prints: new
console.log(ring.isFull); // prints: false
```

## Common pitfalls

1. **`isEmpty()` has parentheses; `size`, `capacity`, `isFull` do not.** `isEmpty` is a method; the rest are properties. This chapter contains both spellings on purpose, because that is what CP3 chose.
2. **Empty behaviour splits the family.** Queue/Stack/RingBuffer peek/pop/dequeue answer `undefined`. PriorityQueue `pop`/`peek` throw an `Error`. Code written for one family breaks on the other.
3. **PriorityQueue has no `size`, `isEmpty`, or `clear`.** Its whole surface is `push`, `pop`, `peek`. Count yourself if you must know.
4. **PriorityQueue ties are unspecified.** Equal-priority elements may pop in any order. Carry a sequence number inside elements if tie order matters.
5. **PriorityQueue elements must be orderable primitives** (number, string, boolean, native numeric). The compiler refuses the rest.
6. **RingBuffer capacity is required and fixed.** Exactly one constructor argument. It never grows.
7. **RingBuffer `push` on full overwrites silently.** That silence is the feature; do not discover it by accident.
8. **Queue and Stack constructors take no arguments.** Passing one is an arity error, not a capacity setting. (RingBuffer is the one that takes capacity among these four.)

## Why peek exists in every container

Look at the pattern across Map, Set, Queue, Stack, Heap, and Ring: every container offers a way to *ask* that does not *take*. `has` asks without taking; `get` on a Map asks without removing (and, in LRUCache, with a refreshing twist you now know); `peek` asks without removing. Programs are mostly questions with occasional removals. The asking operations are what let your code decide before it commits — check `isEmpty()` before dequeue is the same instinct as check `has` before `get`. One habit, many costumes.

## How the order containers work

Underneath, Queue sits on a lock-free multi-producer queue with an exact atomic counter and a one-slot head cache so `peek` can show the front without removing it; sequential `size`/`isEmpty` reads are exact, and cross-thread enqueue is safe with per-producer FIFO order (Chapter 5's ConcurrentMap remains the tool for shared *maps* — do not conflate the two). Stack is a plain vector whose back is the top. PriorityQueue is a binary heap in one contiguous vector: children of `i` at `2i+1` and `2i+2`, parent at `(i-1)/2`, sift-up on push, sift-down on pop — logarithmic per operation, no per-element allocation. RingBuffer is one fixed vector with a head index and a live count; push on a full ring writes at the head and advances it, which is why overwriting is O(1) with no shifting. These details never change the promises above; they explain why the promises are cheap to keep.

## Recap

1. `Queue<T>`: `enqueue` joins the back; `dequeue`/`peek` serve the front (or `undefined`); `clear`, `isEmpty()`, `size`. First in, first out.
2. `Stack<T>`: `push` goes on top; `pop`/`peek` take the top (or `undefined`); `clear`, `isEmpty()`, `size`. Last in, first out.
3. `PriorityQueue<T>`: smallest-first by default; `(a, b) => a > b` makes largest-first; `push`, `pop`, `peek` only; empty pop/peek **throw**; ties unspecified; orderable primitive elements only.
4. `RingBuffer<T>(capacity)`: fixed seats; `push` overwrites the oldest when full; `pop`/`peek` serve the oldest (or `undefined`); `size`, `capacity`, `isFull`. Capacity zero holds nothing.
5. `isEmpty()` is a method; `size`/`capacity`/`isFull` are properties.

## Next step

Order containers done. Two specialists remain: numbered on/off flags manipulated in bulk, and the one map several threads may share safely. In [BitSet and ConcurrentMap](./05-bitset-and-concurrent-map.md) one will flip flags by index, combine whole flag-rows at once, and learn exactly what "thread-safe" does and does not promise.
